#pragma once
#include <array>

struct InputManager {
    std::array<bool, 512> keys{};
    float mouseDX = 0.0f, mouseDY = 0.0f;
    float lastX = 0.0f, lastY = 0.0f;
    bool  firstMouse = true;
    bool  captureMouse = true;

    // 설명: GLFW 키 콜백에서 전달받은 눌림/뗌 상태를 keys 배열에 반영
    // input: key(GLFW 키코드), action(1=PRESS, 0=RELEASE, 그 외 REPEAT 등은 무시)
    // output: 없음 (keys[key]가 갱신됨)
    void onKey(int key, int action) {
        if (key >= 0 && key < 512) {
            if (action == 1 /*PRESS*/)   keys[key] = true;
            if (action == 0 /*RELEASE*/) keys[key] = false;
        }
    }

    // 설명: GLFW 마우스 콜백에서 전달받은 커서 좌표로 프레임간 이동량(델타)을 누적
    // input: x, y(현재 프레임의 커서 화면 좌표)
    // output: 없음 (captureMouse가 true면 mouseDX/DY 갱신, lastX/lastY는 항상 갱신)
    void onMouse(float x, float y) {
        if (firstMouse) {
            lastX = x; lastY = y;
            firstMouse = false;
        }
        if (captureMouse) {
            mouseDX = x - lastX;
            mouseDY = y - lastY;
        }
        lastX = x; lastY = y;
    }

    // 설명: 카메라가 이번 프레임 마우스 델타를 소비한 뒤 다음 프레임을 위해 델타를 초기화
    // input: 없음
    // output: 없음 (mouseDX/DY가 0으로 리셋됨)
    void resetMouseDelta() { mouseDX = 0.0f; mouseDY = 0.0f; }

    bool w()     const { return keys[87]; }

    bool s()     const { return keys[83]; }

    bool a()     const { return keys[65]; }

    bool d()     const { return keys[68]; }

    bool space() const { return keys[32]; }

    bool lctrl() const { return keys[341]; }

    bool esc()   const { return keys[256]; }

    // 숫자 키 1-5 (키코드 49-53)
    bool num1()  const { return keys[49]; }

    bool num2()  const { return keys[50]; }

    bool num3()  const { return keys[51]; }

    bool num4()  const { return keys[52]; }

    bool num5()  const { return keys[53]; }

    bool num6()  const { return keys[54]; } // 그림자 on/off 토글
};
