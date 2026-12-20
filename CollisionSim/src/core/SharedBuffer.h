#pragma once
#include <atomic>
#include <vector>
#include <glm/glm.hpp>

// MAX_OBJECTS는 main.cpp 최상단에서 단일 정의됨 (오브젝트 개수 변경은 그곳에서만)

// Physics thread가 쓰고 Render thread가 읽는 구조체
struct ObjectRenderState {
    glm::vec3 pos;
    float     radius;
    glm::vec3 color;
    bool      alive;
};

// Lock-free 더블 버퍼
// Physics  → writeBuffer() 에 씀
// Render   → readBuffer()  에서 읽음
// swap()   → atomic으로 인덱스만 교체 (mutex 없음)
struct SharedBuffer {
    // 고정 크기 배열(ObjectRenderState[2][MAX_OBJECTS])로 두면 MAX_OBJECTS가
    // 커질 때 (예: 10만) MSVC Debug 컴파일러가 힙 부족(C1060)으로 죽어서
    // 힙 할당 벡터로 대체 — 런타임 동작은 동일
    std::vector<ObjectRenderState> bufs[2] = {
        std::vector<ObjectRenderState>(MAX_OBJECTS),
        std::vector<ObjectRenderState>(MAX_OBJECTS)
    };
    int               counts[2]{ 0, 0 };

    std::atomic<int>  readIdx{ 0 };   // Render가 읽는 버퍼 인덱스
    std::atomic<bool> newFrame{ false };

    // Physics 전용 — write 버퍼 반환
    // 설명: 현재 Render가 읽고 있지 않은 쪽(쓰기용) 버퍼 포인터를 반환
    // input: 없음
    // output: Physics가 써도 되는 ObjectRenderState 배열 포인터
    ObjectRenderState* writeBuffer() {
        return bufs[1 - readIdx.load(std::memory_order_relaxed)].data();
    }

    // 설명: 쓰기용 버퍼의 오브젝트 개수 슬롯에 대한 참조를 반환
    // input: 없음
    // output: 쓰기용 buf의 count에 대한 int 참조 (호출자가 직접 대입해 갱신)
    int& writeCount() {
        return counts[1 - readIdx.load(std::memory_order_relaxed)];
    }

    // Render 전용 — read 버퍼 반환
    // 설명: 현재 유효한(마지막 swap된) 읽기 버퍼 포인터를 반환
    // input: 없음
    // output: Render가 읽어야 할 ObjectRenderState 배열 포인터 (const)
    const ObjectRenderState* readBuffer() const {
        return bufs[readIdx.load(std::memory_order_acquire)].data();
    }

    // 설명: 읽기 버퍼에 유효한 오브젝트 개수를 반환
    // input: 없음
    // output: 읽기 버퍼의 오브젝트 개수
    int readCount() const {
        return counts[readIdx.load(std::memory_order_acquire)];
    }

    // Physics 호출 — write↔read 교체
    // 설명: 방금 쓴 버퍼를 읽기 버퍼로 원자적으로 전환하고 newFrame 플래그를 세움
    // input: 없음
    // output: 없음 (readIdx가 반전되고 newFrame=true로 설정됨)
    void swap() {
        int w = 1 - readIdx.load(std::memory_order_relaxed);
        readIdx.store(w, std::memory_order_release);
        newFrame.store(true, std::memory_order_release);
    }
};
