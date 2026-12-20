#pragma once
#include <thread>
#include <vector>
#include <queue>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <algorithm>

// 범용 fork-join 스레드풀. Physics thread(호출자)가 submit()으로 작업을 던지고
// wait()으로 전부 끝날 때까지 블록한다.
//
// 워커 스레드 안에서 다시 submit()해도(예: 균일 격자 재귀 분할) 데드락이 없다 —
// 부모 job이 자식 job들을 submit()하는 시점(=완료 카운트 증가)이 항상
// 부모 자신의 완료(카운트 감소)보다 먼저 일어나므로, wait()를 호출하는
// Physics thread는 워커가 아니라 순수 호출자로만 남고 절대 블록되는  워커가 없다.
class JobSystem {
public:
    // 설명: 지정한 개수의 워커 스레드를 생성해 대기 상태로 기동
    // input: numThreads(생성할 워커 스레드 수, 0이어도 최소 1개 보장)
    // output: 없음 (workers가 채워지고 각 스레드가 workerLoop()에서 대기 시작)
    explicit JobSystem(unsigned numThreads) {
        unsigned n = std::max(1u, numThreads);
        workers.reserve(n);
        for (unsigned i = 0; i < n; i++)
            workers.emplace_back([this] { workerLoop(); });
    }

    // 설명: 정지 플래그를 세우고 모든 워커 스레드를 깨워 join
    // input: 없음
    // output: 없음 (모든 워커 스레드가 종료된 뒤 반환)
    ~JobSystem() {
        {
            std::lock_guard<std::mutex> lk(queueMutex);
            stopFlag = true;
        }
        cv.notify_all();
        for (auto& t : workers)
            if (t.joinable()) t.join();
    }

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // pending++ 후 큐에 push. 워커 스레드에서 호출해도 안전.
    // 설명: 작업을 대기 큐에 추가하고 워커 하나를 깨움
    // input: job(실행할 작업 콜러블)
    // output: 없음 (jobs 큐에 추가되고 pending 카운트가 증가함)
    void submit(std::function<void()> job) {
        pending.fetch_add(1, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> lk(queueMutex);
            jobs.push(std::move(job));
        }
        cv.notify_one();
    }

    // pending == 0 될 때까지 블록. 호출자 스레드 자체는 job을 실행하지 않는다 —
    // 워커가 아닌 스레드(Physics 디스패치 스레드)에서만 호출해야 한다.
    // 설명: 제출된 모든 작업(pending == 0)이 끝날 때까지 호출 스레드를 블록
    // input: 없음
    // output: 없음 (모든 제출된 job이 완료된 뒤 반환)
    void wait() {
        std::unique_lock<std::mutex> lk(doneMutex);
        doneCv.wait(lk, [this] { return pending.load(std::memory_order_acquire) == 0; });
    }

private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> jobs;
    std::mutex queueMutex;
    std::condition_variable cv;
    std::atomic<int> pending{ 0 };
    std::condition_variable doneCv;
    std::mutex doneMutex;
    bool stopFlag = false;

    // 설명: 워커 스레드 본체 - 큐에서 job을 꺼내 실행하고, 마지막 job이면 wait() 대기자를 깨움
    // input: 없음 (this로 큐/조건변수/pending 카운터에 접근)
    // output: 없음 (stopFlag가 세워지고 큐가 비면 루프를 빠져나와 반환)
    void workerLoop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(queueMutex);
                cv.wait(lk, [this] { return stopFlag || !jobs.empty(); });
                if (stopFlag && jobs.empty()) return;
                job = std::move(jobs.front());
                jobs.pop();
            }
            job();
            if (pending.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                // 마지막 job이 막 끝남 → wait() 중인 호출자를 깨움
                std::lock_guard<std::mutex> lk(doneMutex);
                doneCv.notify_all();
            }
        }
    }
};
