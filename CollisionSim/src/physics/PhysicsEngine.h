#pragma once
#include <atomic>
#include <random>
#include <chrono>
#include <thread>
#include <cstdio>
#include <vector>
#include <utility>
#include <immintrin.h>   // AVX2 SIMD
#include <windows.h>     // 고정밀 waitable timer (CreateWaitableTimerExW)
#include "../core/ObjectPool.h"
#include "../core/SharedBuffer.h"
#include "../core/JobSystem.h"
#include "UniformGrid.h"

class PhysicsEngine {
public:
    ObjectPool   pool;
    UniformGrid  broadphase;
    std::mt19937 rng{ 1234 };
    // 격자 재구성/충돌 탐색을 병렬화하는 워커풀. Main thread(렌더링)와 Physics
    // 디스패치 스레드 자신을 위해 2코어는 남겨둔다.
    JobSystem   jobSystem{ std::thread::hardware_concurrency() > 2
                            ? std::thread::hardware_concurrency() - 2
                            : 1u };

    // 실제로 1초에 몇 번 갱신되는지(sleep 포함, 1초 창에서 실제 완료된 틱 수 / 실제 경과시간) —
    // FPS(frames/acc)와 동일한 방식으로 계산해서 화면에 보이는 "실제 갱신 빈도"와 일치시킴
    std::atomic<double> actualHz{ 0.0 };

    // 설명: 지정한 개수만큼 오브젝트 풀을 초기화
    // input: numObjects(생성할 오브젝트 수)
    // output: 없음 (pool이 초기화됨)
    void init(int numObjects) {
        pool.init(numObjects);
    }

    // Physics thread 루프 — std::thread로 실행
    // 설명: 격자 재구성 -> 충돌 탐색 -> 충돌 반응 -> 적분 -> 공유 버퍼 복사를 60Hz 고정 스텝으로 반복
    // input: sb(결과를 쓸 공유 버퍼), running(false가 되면 루프 종료하는 플래그)
    // output: 없음 (running이 false가 될 때까지 블록, sb와 actualHz가 매 틱 갱신됨)
    void run(SharedBuffer& sb, std::atomic<bool>& running) {
        using namespace std::chrono;
        constexpr float DT   = 1.0f / 60.0f;
        constexpr auto  STEP = duration<float>(DT);

        // [PROFILE] 단계별 누적 시간(ms) — 1초마다 평균 출력, 측정 끝나면 제거 예정
        double accBvh = 0, accQuery = 0, accResolve = 0, accInt = 0, accCopy = 0, accTotal = 0;
        int    accN = 0, accPairs = 0;
        auto   profT0 = steady_clock::now();

        std::vector<std::pair<int, int>> pairs;

        // 고정밀 waitable timer — 시스템 전역 타이머 해상도(timeBeginPeriod)를 건드리지 않고도
        // sleep_for()의 ~15.6ms 해상도 한계 없이 ms 이하 정밀도로 대기 가능 (Windows 10 1803+).
        // 생성 실패 시(구버전 Windows) nullptr로 남아 sleep_for로 자동 폴백.
        HANDLE hiResTimer = CreateWaitableTimerExW(
            nullptr, nullptr,
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
            TIMER_ALL_ACCESS);

        while (running.load(std::memory_order_relaxed)) {
            auto t0 = steady_clock::now();

            // ① 균일 격자 재구성 (Job System으로 병렬 빌드)
            broadphase.rebuildParallel(pool, jobSystem);
            auto t1 = steady_clock::now();

            // ② 충돌 후보 쌍 탐색 (병렬, 순수 read-only) — 격자가 i<j 보장하므로 중복 없음
            broadphase.queryCollisionsParallel(pool, jobSystem, pairs);
            auto t2 = steady_clock::now();

            // ③ 충돌 반응 (직렬) — 같은 오브젝트가 여러 쌍에 동시에 등장할 수 있어
            //    병렬화하지 않음 (pos/vel을 두 오브젝트가 서로 mutate하는 구간이라 레이스 위험)
            for (auto& [i, j] : pairs)
                if (pool.alive[i] && pool.alive[j])
                    resolveCollision(i, j);
            auto t3 = steady_clock::now();

            // ④ 위치 적분 + 경계 충돌(패턴 A/B)
            pool.integrate(DT, rng);
            auto t4 = steady_clock::now();

            // ⑤ Render buffer에 복사 후 atomic swap
            pool.copyToShared(sb);
            sb.swap();
            auto t5 = steady_clock::now();

            // [PROFILE] 누적
            accBvh     += duration<double, std::milli>(t1 - t0).count();
            accQuery   += duration<double, std::milli>(t2 - t1).count();
            accResolve += duration<double, std::milli>(t3 - t2).count();
            accInt     += duration<double, std::milli>(t4 - t3).count();
            accCopy    += duration<double, std::milli>(t5 - t4).count();
            accTotal   += duration<double, std::milli>(t5 - t0).count();
            accPairs   += (int)pairs.size();
            accN++;
            // "경과시간이 1.0초를 넘는 순간(>=1.0)" 기준으로 자르면 창이 항상 1.0초보다
            // 살짝 길어져서(예: 1.01초) 60틱을 다 채워도 60/1.01≈59.4로 낮게 나오는 구조적
            // 편향이 생김. 대신 "정확히 60틱마다" 잘라서 그 60틱이 실제로 걸린 시간으로
            // 나누면 이 편향이 사라짐.
            if (accN >= 60) {
                double windowSec = duration<double>(t5 - profT0).count();
                double avgTickMs = accTotal / accN;
                // 실제 갱신 빈도 = 이 창 안에 진짜로 끝난 틱 개수 / 실제 경과시간
                // — FPS의 frames/acc와 같은 방식. sleep 포함이라 화면에 보이는 숫자와 일치함.
                actualHz.store(windowSec > 0.0 ? accN / windowSec : 0.0, std::memory_order_relaxed);
                printf("[Physics] tick=%.2fms (Grid=%.2f Query=%.2f Resolve=%.2f Int=%.2f Copy=%.2f) pairs=%d n=%d/s\n",
                       avgTickMs, accBvh / accN, accQuery / accN, accResolve / accN,
                       accInt / accN, accCopy / accN, accPairs / accN, accN);
                fflush(stdout);
                accBvh = accQuery = accResolve = accInt = accCopy = accTotal = 0; accN = 0; accPairs = 0;
                profT0 = t5;
            }

            // ⑥ 남은 시간 sleep (16ms 고정 스텝 유지)
            auto elapsed = steady_clock::now() - t0;
            auto remain  = duration_cast<nanoseconds>(STEP) - elapsed;
            if (remain > nanoseconds(0)) {
                if (hiResTimer) {
                    LARGE_INTEGER dueTime; // 음수 = 상대시간, 단위 100ns
                    dueTime.QuadPart = -(LONGLONG)(remain.count() / 100);
                    SetWaitableTimerEx(hiResTimer, &dueTime, 0, nullptr, nullptr, nullptr, 0);
                    WaitForSingleObject(hiResTimer, INFINITE);
                } else {
                    std::this_thread::sleep_for(remain);
                }
            }
        }

        if (hiResTimer) CloseHandle(hiResTimer);
    }

private:
    // Narrowphase: Sphere-Sphere 충돌 판정 + 반응
    // 설명: 두 구가 실제로 겹치고 서로 다가가는 중이면 반발(패턴 A) 또는 재배치(패턴 B)로 반응
    // input: i, j(충돌 후보 오브젝트 인덱스, pool.px/py/pz/vx/vy/vz/radius 참조)
    // output: 없음 (겹치지 않거나 멀어지는 중이면 아무 변화 없이 반환, 아니면 pool의 위치/속도가 갱신됨)
    void resolveCollision(int i, int j) {
        float dx = pool.px[i] - pool.px[j];
        float dy = pool.py[i] - pool.py[j];
        float dz = pool.pz[i] - pool.pz[j];
        float dist2 = dx*dx + dy*dy + dz*dz;
        float rsum  = pool.radius[i] + pool.radius[j];

        if (dist2 >= rsum * rsum || dist2 < 1e-8f) return;

        float dist = std::sqrt(dist2);
        // 법선 벡터
        float nx = dx / dist;
        float ny = dy / dist;
        float nz = dz / dist;

        // 상대 속도 내적 — 멀어지는 중이면 스킵
        float relVx = pool.vx[i] - pool.vx[j];
        float relVy = pool.vy[i] - pool.vy[j];
        float relVz = pool.vz[i] - pool.vz[j];
        float relVn = relVx*nx + relVy*ny + relVz*nz;
        if (relVn > 0.0f) return;

        // 패턴 A / B 50:50
        std::uniform_int_distribution<int> coin(0, 1);
        if (coin(rng) == 0) {
            // 패턴 A: 반발 (glm::reflect 수동 계산)
            float dot2i = 2.0f * (pool.vx[i]*nx + pool.vy[i]*ny + pool.vz[i]*nz);
            float dot2j = 2.0f * (pool.vx[j]*nx + pool.vy[j]*ny + pool.vz[j]*nz);
            pool.vx[i] -= dot2i * nx;  pool.vy[i] -= dot2i * ny;  pool.vz[i] -= dot2i * nz;
            pool.vx[j] -= dot2j * nx;  pool.vy[j] -= dot2j * ny;  pool.vz[j] -= dot2j * nz;

            // 관통 보정
            float overlap = rsum - dist;
            pool.px[i] += nx * overlap * 0.5f;
            pool.py[i] += ny * overlap * 0.5f;
            pool.pz[i] += nz * overlap * 0.5f;
            pool.px[j] -= nx * overlap * 0.5f;
            pool.py[j] -= ny * overlap * 0.5f;
            pool.pz[j] -= nz * overlap * 0.5f;
        } else {
            // 패턴 B: 위치만 무작위로 변경 (속도 유지, 삭제 아님)
            pool.respawn(i, rng);
            pool.respawn(j, rng);
        }
    }
};
