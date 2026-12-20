#pragma once
#include <vector>
#include <mutex>
#include <utility>
#include <algorithm>
#include <cmath>
#include "../core/ObjectPool.h"
#include "../core/JobSystem.h"

// 균일 격자(Uniform Grid) 기반 broad-phase — BVH 대체.
// BVH는 매 틱 nth_element로 인덱스를 비교-정렬해 트리를 다시 지었는데, 이 과정이
// 뒤섞인 인덱스로 pool.px/py/pz를 랜덤 접근해서 캐시 미스가 병목이었다(실측: 틱의 85~90%).
// Uniform Grid는 좌표 → 셀 번호를 산술 계산 한 번으로 끝내고(비교 정렬 없음),
// 카운팅 정렬로 O(n) 구성 + 순차 접근 위주라 이 문제를 구조적으로 피한다.
// 인터페이스(rebuildParallel/queryCollisionsParallel)는 기존 BVH와 동일하게 맞춰
// PhysicsEngine 쪽 교체를 최소화했다.
class UniformGrid {
public:
    // 설명: 오브젝트를 셀 인덱스 기준으로 카운팅 정렬해 균일 격자를 재구성 (매 틱 호출)
    // input: pool(오브젝트 위치/생존 데이터), js(셀 인덱스 계산을 병렬화할 잡 시스템)
    // output: 없음 (cellStart/sorted/occupiedCells 등 내부 격자 상태가 갱신됨)
    void rebuildParallel(const ObjectPool& pool, JobSystem& js) {
        ensureGridParams(pool);

        int n = pool.count;
        cellIdxOf.resize(n);

        // ① 셀 인덱스 계산 — 오브젝트별 완전 독립, 병렬
        parallelForRange(js, n, [&](int begin, int end) {
            for (int i = begin; i < end; i++)
                cellIdxOf[i] = pool.alive[i]
                    ? cellIndexOf(pool.px[i], pool.py[i], pool.pz[i])
                    : -1;
        });

        // ② 셀별 개수 세기 (직렬, O(n) 단순 증가 — 셀 수는 고정 상수라 가벼움)
        std::fill(cellCount.begin(), cellCount.end(), 0);
        for (int i = 0; i < n; i++)
            if (cellIdxOf[i] >= 0) cellCount[cellIdxOf[i]]++;

        // ③ 누적합 → 셀 시작 오프셋 + 점유된 셀만 따로 모음(쿼리에서 빈 셀 순회 방지)
        cellStart.resize(numCells + 1);
        occupiedCells.clear();
        cellStart[0] = 0;
        for (int c = 0; c < numCells; c++) {
            if (cellCount[c] > 0) occupiedCells.push_back(c);
            cellStart[c + 1] = cellStart[c] + cellCount[c];
        }

        // ④ scatter — cellStart를 복사해 커서로 쓰며 오브젝트를 셀 순서로 채워 넣음.
        // 오브젝트마다 목적지 셀이 달라 쓰기 자체는 흩어질 수밖에 없어 병렬화 이득이
        // 적고(게다가 커서 공유 시 원자 연산 필요) — 그냥 직렬로 처리. O(n) 단순 대입이라
        // BVH의 O(n log n) 비교-정렬(nth_element)보다는 여전히 훨씬 가볍다.
        writeCursor = cellStart;
        sorted.resize(cellStart[numCells]);
        for (int i = 0; i < n; i++) {
            int c = cellIdxOf[i];
            if (c < 0) continue;
            sorted[writeCursor[c]++] = i;
        }
    }

    // 충돌 후보 쌍을 outPairs에 모은다 (i<j, 중복 없음)
    // 설명: 점유된 셀들을 청크로 나눠 병렬로 순회하며 인접 셀 간 AABB 겹침 후보 쌍을 수집
    // input: pool(오브젝트 위치/반지름 데이터), js(청크 병렬 실행용 잡 시스템)
    // output: outPairs(충돌 후보 (i,j) 쌍 목록, i<j) - 참조로 반환
    void queryCollisionsParallel(const ObjectPool& pool, JobSystem& js, std::vector<std::pair<int, int>>& outPairs) const {
        outPairs.clear();
        if (occupiedCells.empty()) return;

        std::mutex mergeMutex;
        int total = (int)occupiedCells.size();
        int chunks = std::min(64, std::max(1, total / 256));
        int base = total / chunks, rem = total % chunks;
        int start = 0;
        for (int c = 0; c < chunks; c++) {
            int len = base + (c < rem ? 1 : 0);
            int begin = start, end = start + len;
            start = end;
            if (begin >= end) continue;
            js.submit([this, &pool, begin, end, &mergeMutex, &outPairs] {
                std::vector<std::pair<int, int>> local;
                for (int k = begin; k < end; k++)
                    collectCellPairs(pool, occupiedCells[k], local);
                if (!local.empty()) {
                    std::lock_guard<std::mutex> lk(mergeMutex);
                    outPairs.insert(outPairs.end(), local.begin(), local.end());
                }
            });
        }
        js.wait();
    }

private:
    // 격자 파라미터 — 첫 rebuild에서 한 번만 계산(이후 고정: 월드 경계/반지름 분포가 안 변함)
    bool  initialized = false;
    float cellSize = 1.3f;
    float origin   = 0.0f; // boundMin
    int   gridDim  = 1;    // 축당 셀 수 (정육면체 월드라 3축 동일)
    int   numCells = 1;

    // 카운팅 정렬용 임시 버퍼 — 매 틱 재사용 (재할당 방지)
    std::vector<int>              cellIdxOf;     // 오브젝트별 셀 번호 (-1 = 비활성)
    std::vector<int>              cellCount;     // 셀별 오브젝트 수
    std::vector<int>              cellStart;     // 셀 시작 오프셋 (numCells+1)
    std::vector<int>              writeCursor;   // scatter용 커서 (cellStart를 복사해서 씀)
    std::vector<int>              sorted;        // 셀 순서로 정렬된 오브젝트 인덱스
    std::vector<int>              occupiedCells; // 비어있지 않은 셀 목록(쿼리 시 빈 셀 스킵용)

    // 설명: 첫 rebuild에서 한 번만 셀 크기/격자 차원 등 격자 파라미터를 계산
    // input: pool(최대 반지름/월드 경계를 읽기 위한 오브젝트 풀)
    // output: 없음 (이미 초기화됐으면 즉시 반환, 아니면 cellSize/origin/gridDim/numCells가 채워짐)
    void ensureGridParams(const ObjectPool& pool) {
        if (initialized) return;
        float maxR = 0.0f;
        for (int i = 0; i < pool.count; i++) maxR = std::max(maxR, pool.radius[i]);
        // 셀 크기 >= 최대 지름이어야 "내 셀 + 인접 셀"만 봐도 겹침을 놓치지 않음
        cellSize = std::max(0.01f, maxR * 2.0f + 0.05f);
        origin   = pool.boundMin;
        float span = pool.boundMax - pool.boundMin;
        gridDim  = std::max(1, (int)std::ceil(span / cellSize));
        numCells = gridDim * gridDim * gridDim;
        cellCount.resize(numCells);
        initialized = true;
    }

    // 설명: 월드 좌표를 1차원 셀 인덱스로 변환
    // input: x, y, z(월드 좌표)
    // output: 해당 좌표가 속한 셀의 1차원 인덱스
    int cellIndexOf(float x, float y, float z) const {
        int cx = clampCell((int)((x - origin) / cellSize));
        int cy = clampCell((int)((y - origin) / cellSize));
        int cz = clampCell((int)((z - origin) / cellSize));
        return (cz * gridDim + cy) * gridDim + cx;
    }

    // 설명: 셀 좌표를 격자 범위([0, gridDim-1]) 안으로 잘라냄
    // input: v(한 축의 셀 좌표)
    // output: 범위로 clamp된 셀 좌표
    int clampCell(int v) const {
        if (v < 0) return 0;
        if (v >= gridDim) return gridDim - 1;
        return v;
    }

    // 두 오브젝트의 실제 AABB(구를 감싸는 박스)가 겹치는지 검사 — 셀이 인접하다는 것만으로는
    // 최대 ~2×cellSize(≈2.5)까지 떨어져 있을 수 있어(실제 충돌 가능 거리는 최대 반지름 합
    // ≈1.2) 후보가 과도하게 많아짐. BVH가 리프끼리 AABB를 비교하던 것과 동일한 정밀도로
    // 맞추기 위한 필터.
    // 설명: 두 오브젝트를 감싸는 AABB(반지름 기준 정육면체)가 실제로 겹치는지 검사
    // input: pool(위치/반지름 데이터), i, j(비교할 오브젝트 인덱스)
    // output: 세 축 모두 겹치면 true
    bool aabbOverlaps(const ObjectPool& pool, int i, int j) const {
        float ri = pool.radius[i], rj = pool.radius[j];
        return std::abs(pool.px[i] - pool.px[j]) <= ri + rj &&
               std::abs(pool.py[i] - pool.py[j]) <= ri + rj &&
               std::abs(pool.pz[i] - pool.pz[j]) <= ri + rj;
    }

    // 26개 이웃 중 절반(13개) + 자기 자신만 검사 — 오프셋이 "사전순으로 뒤"인 것만 채택해서
    // 각 셀 쌍이 정확히 한 번씩만 검사되게 함 (표준 기법, 대칭 쌍 중복 방지)
    // 설명: 한 셀과 그 이웃(절반 + 자기 자신)에 속한 오브젝트들 사이의 AABB 겹침 후보 쌍을 모음
    // input: pool(위치/반지름 데이터), cell(기준 셀 인덱스), local(결과를 담을 로컬 버퍼)
    // output: 없음 (local에 겹치는 (i,j) 쌍이 추가됨, i<j)
    void collectCellPairs(const ObjectPool& pool, int cell, std::vector<std::pair<int, int>>& local) const {
        int cz  = cell / (gridDim * gridDim);
        int rem = cell % (gridDim * gridDim);
        int cy  = rem / gridDim;
        int cx  = rem % gridDim;

        static constexpr int offsets[14][3] = {
            {0,0,0},
            {1,0,0}, {-1,1,0}, {0,1,0}, {1,1,0},
            {-1,-1,1}, {0,-1,1}, {1,-1,1},
            {-1,0,1},  {0,0,1},  {1,0,1},
            {-1,1,1},  {0,1,1},  {1,1,1},
        };

        int aStart = cellStart[cell], aEnd = cellStart[cell + 1];

        for (auto& off : offsets) {
            int nx = cx + off[0], ny = cy + off[1], nz = cz + off[2];
            if (nx < 0 || nx >= gridDim || ny < 0 || ny >= gridDim || nz < 0 || nz >= gridDim) continue;
            int ncell = (nz * gridDim + ny) * gridDim + nx;
            int bStart = cellStart[ncell], bEnd = cellStart[ncell + 1];
            if (bStart == bEnd) continue;

            if (ncell == cell) {
                for (int ii = aStart; ii < aEnd; ii++)
                    for (int jj = ii + 1; jj < aEnd; jj++) {
                        int oi = sorted[ii], oj = sorted[jj];
                        if (aabbOverlaps(pool, oi, oj))
                            local.emplace_back(std::min(oi, oj), std::max(oi, oj));
                    }
            } else {
                for (int ii = aStart; ii < aEnd; ii++)
                    for (int jj = bStart; jj < bEnd; jj++) {
                        int oi = sorted[ii], oj = sorted[jj];
                        if (aabbOverlaps(pool, oi, oj))
                            local.emplace_back(std::min(oi, oj), std::max(oi, oj));
                    }
            }
        }
    }

    // [0,n)을 고정 개수 청크로 나눠 병렬 실행 후 대기 (워커 수를 몰라도 되도록 큐가 알아서 분배)
    // 설명: 범위 [0,n)을 청크로 나눠 각 청크를 잡 시스템에 제출하고 전부 끝날 때까지 대기
    // input: js(작업을 제출할 잡 시스템), n(전체 범위 크기), fn(청크 [begin,end)를 처리하는 콜러블)
    // output: 없음 (fn이 모든 청크에 대해 실행 완료된 뒤 반환)
    template <class Fn>
    static void parallelForRange(JobSystem& js, int n, Fn&& fn) {
        if (n <= 0) return;
        int chunks = std::min(64, std::max(1, n / 2000));
        int base = n / chunks, rem = n % chunks;
        int start = 0;
        for (int c = 0; c < chunks; c++) {
            int len = base + (c < rem ? 1 : 0);
            int begin = start, end = start + len;
            start = end;
            if (begin >= end) continue;
            js.submit([begin, end, &fn] { fn(begin, end); });
        }
        js.wait();
    }
};
