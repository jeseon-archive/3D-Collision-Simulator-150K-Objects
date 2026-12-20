#pragma once
#include <glm/glm.hpp>
#include <random>
#include <algorithm>
#include <cmath>
#include "SharedBuffer.h"

// SoA (Structure of Arrays) 레이아웃
// AoS 대신 SoA를 쓰는 이유:
//   - 위치 루프 시 pos[]만 캐시 라인에 올라옴
//   - AVX2 SIMD로 8개 float 동시 처리 가능
struct ObjectPool {
    // 위치 / 속도 — SIMD를 위해 32바이트 정렬
    alignas(32) float px[MAX_OBJECTS];
    alignas(32) float py[MAX_OBJECTS];
    alignas(32) float pz[MAX_OBJECTS];

    alignas(32) float vx[MAX_OBJECTS];
    alignas(32) float vy[MAX_OBJECTS];
    alignas(32) float vz[MAX_OBJECTS];

    alignas(32) float radius[MAX_OBJECTS];

    float colorR[MAX_OBJECTS];
    float colorG[MAX_OBJECTS];
    float colorB[MAX_OBJECTS];

    bool alive[MAX_OBJECTS];

    int count    = 0;   // 전체 슬롯 수 (alive 포함)

    // 월드 경계
    float boundMin = -50.0f;
    float boundMax =  50.0f;

    // 설명: 오브젝트 수만큼 위치/속도/색/반지름을 무작위로 채워 풀을 초기화
    // input: numObjects(생성할 오브젝트 수)
    // output: 없음 (px/py/pz/vx/vy/vz/radius/color*/alive 배열과 count가 채워짐)
    void init(int numObjects) {
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> posD(boundMin + 1.0f, boundMax - 1.0f);
        std::uniform_real_distribution<float> velD(-10.0f, 10.0f);
        std::uniform_real_distribution<float> colD(0.3f, 1.0f);
        std::uniform_real_distribution<float> radD(0.3f, 0.6f);

        count = numObjects;

        for (int i = 0; i < numObjects; i++) {
            px[i] = posD(rng); py[i] = posD(rng); pz[i] = posD(rng);
            vx[i] = velD(rng); vy[i] = velD(rng); vz[i] = velD(rng);
            radius[i] = radD(rng);
            colorR[i] = colD(rng);
            colorG[i] = colD(rng);
            colorB[i] = colD(rng);
            alive[i]  = true;
        }
    }

    // 패턴B: 실제로 삭제/재생성하지 않고 위치만 무작위로 변경 (속도는 그대로 유지)
    // 설명: 오브젝트 i의 위치를 경계 안 무작위 좌표로 재배치
    // input: i(대상 오브젝트 인덱스), rng(난수 생성기)
    // output: 없음 (px/py/pz[i]가 갱신됨, 속도는 유지)
    void respawn(int i, std::mt19937& rng) {
        std::uniform_real_distribution<float> posD(boundMin + 1.0f, boundMax - 1.0f);
        px[i] = posD(rng); py[i] = posD(rng); pz[i] = posD(rng);
    }

    // 위치 적분 + 경계 충돌(패턴 A/B 50:50)
    // 설명: 모든 생존 오브젝트의 위치를 속도로 적분하고, 경계를 벗어나면 반사 또는 재배치로 처리
    // input: dt(적분 시간 간격), rng(경계 충돌 패턴 선택 및 재배치용 난수 생성기)
    // output: 없음 (px/py/pz, 경계에 부딪힌 경우 vx/vy/vz까지 갱신됨)
    void integrate(float dt, std::mt19937& rng) {
        std::uniform_int_distribution<int> coin(0, 1);
        for (int i = 0; i < count; i++) {
            if (!alive[i]) continue;
            px[i] += vx[i] * dt;
            py[i] += vy[i] * dt;
            pz[i] += vz[i] * dt;

            bool hit = px[i] - radius[i] < boundMin || px[i] + radius[i] > boundMax ||
                       py[i] - radius[i] < boundMin || py[i] + radius[i] > boundMax ||
                       pz[i] - radius[i] < boundMin || pz[i] + radius[i] > boundMax;
            if (!hit) continue;

            if (coin(rng) == 0) {
                // 패턴 A: 경계에서 반사
                auto reflect = [](float& p, float& v, float r, float mn, float mx) {
                    if (p - r < mn) { p = mn + r; v = std::abs(v); }
                    if (p + r > mx) { p = mx - r; v = -std::abs(v); }
                };
                reflect(px[i], vx[i], radius[i], boundMin, boundMax);
                reflect(py[i], vy[i], radius[i], boundMin, boundMax);
                reflect(pz[i], vz[i], radius[i], boundMin, boundMax);
            } else {
                // 패턴 B: 위치만 무작위로 변경 (속도 유지, 삭제 아님)
                respawn(i, rng);
            }
        }
    }

    // render buffer에 복사
    // 설명: 생존 오브젝트만 골라 SharedBuffer의 쓰기 버퍼에 렌더용 데이터로 복사
    // input: sb(복사 대상 공유 버퍼)
    // output: 없음 (sb.writeBuffer()/writeCount()가 채워짐, swap()은 호출하지 않음)
    void copyToShared(SharedBuffer& sb) const {
        auto* wb = sb.writeBuffer();
        int n = 0;
        for (int i = 0; i < count; i++) {
            if (!alive[i]) continue;
            wb[n].pos    = { px[i], py[i], pz[i] };
            wb[n].radius = radius[i];
            wb[n].color  = { colorR[i], colorG[i], colorB[i] };
            wb[n].alive  = true;
            n++;
        }
        sb.writeCount() = n;
    }
};
