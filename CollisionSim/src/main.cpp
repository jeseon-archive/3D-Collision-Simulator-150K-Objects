#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <thread>
#include <atomic>
#include <string>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <windows.h>
#include <cmath>

// 오브젝트 개수 (배열 크기는 최대값으로 설정)
constexpr int MAX_OBJECTS = 500000;   // 배열 크기: 50만

constexpr int OBJECT_PRESETS[] = {
    1000,      // 1: 천
    10000,     // 2: 만
    150000,    // 3: 15만 (기본값)
    300000,    // 4: 30만
    500000     // 5: 50만
};

#include "core/SharedBuffer.h"
#include "core/ObjectPool.h"
#include "physics/PhysicsEngine.h"
#include "renderer/Renderer.h"
#include "camera/Camera.h"
#include "input/InputManager.h"

// ── 전역 상태 (콜백에서 접근) ──────────────────────────
static InputManager gInput;
static int gWinW = 1280, gWinH = 720;
static SharedBuffer gSharedBuf;
static PhysicsEngine gPhysics;

// 설명: GLFW 키 입력 콜백 - 눌림/뗌 상태를 InputManager에 반영
// input: key(GLFW 키코드), action(GLFW_PRESS/RELEASE/REPEAT)
// output: 없음 (gInput.keys[] 갱신)
void keyCallback(GLFWwindow*, int key, int, int action, int) {
    gInput.onKey(key, action);
}

// 설명: GLFW 마우스 이동 콜백 - 프레임 간 마우스 델타를 누적
// input: x, y(현재 커서의 화면 좌표)
// output: 없음 (gInput.mouseDX/DY 갱신)
void cursorCallback(GLFWwindow*, double x, double y) {
    gInput.onMouse((float)x, (float)y);
}

// 설명: 창 크기 변경 콜백 - 뷰포트와 전역 창 크기를 동기화
// input: w, h(새 프레임버퍼 크기, 픽셀 단위)
// output: 없음 (glViewport 적용, gWinW/gWinH 갱신)
void framebufferCallback(GLFWwindow*, int w, int h) {
    glViewport(0, 0, w, h);
    gWinW = w; gWinH = h;
}

// 작업 디렉터리(CWD)는 실행 방식(VS 디버거 vs exe 더블클릭)에 따라 달라지므로,
// 항상 exe 자신의 경로를 기준으로 shaders 폴더를 찾는다.
// shaders 폴더는 빌드 시 post-build event로 exe와 같은 폴더에 복사되므로
// (CollisionSim.vcxproj 참고), 배포 시에도 exe + shaders 폴더만 통째로 옮기면 그대로 동작한다.
// 설명: exe 파일 경로를 기준으로 shaders 폴더의 절대 경로를 계산
// input: 없음 (Win32 API로 현재 프로세스의 exe 경로를 조회)
// output: "<exe가 위치한 폴더>/shaders" 문자열
static std::string shaderDirFromExePath() {
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string exePath(buf, len);
    size_t pos = exePath.find_last_of("\\/");
    std::string exeDir = (pos == std::string::npos) ? "." : exePath.substr(0, pos);
    return exeDir + "/shaders";
}

// ── FPS / 객체 수 오버레이 (타이틀 바) — 최근 계산된 FPS를 반환해서
//    화면 텍스트 오버레이도 같은 값을 재사용할 수 있게 함
// 설명: 0.5초마다 FPS를 재계산해 창 제목표시줄과 콘솔에 출력
// input: win(대상 창), dt(이번 프레임 델타 타임), total/visible(전체/화면표시 오브젝트 수)
// output: 최근에 계산된 FPS 값 (재계산 주기가 아니면 직전 값 유지)
static double updateTitle(GLFWwindow* win, double dt,
                          int total, int visible) {
    static double acc = 0; static int frames = 0; static double lastFps = 0.0;
    acc += dt; frames++;
    if (acc >= 0.5) {
        lastFps = frames / acc;
        char buf[128];
        snprintf(buf, sizeof(buf),
                 "CollisionSim | FPS: %.1f | Total: %d | Visible: %d",
                 lastFps, total, visible);
        glfwSetWindowTitle(win, buf);
        printf("%s\n", buf);
        fflush(stdout);
        acc = 0; frames = 0;
    }
    return lastFps;
}

// 설명: GLFW 초기화 + 창 생성 + 콜백/커서 모드 등록까지 한 번에 처리
// input: width, height(초기 창 크기)
// output: 생성된 GLFWwindow 포인터 (초기화/생성 실패 시 nullptr)
static GLFWwindow* createWindow(int width, int height) {
    if (!glfwInit()) return nullptr;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(width, height, "CollisionSim", nullptr, nullptr);
    if (!window) { glfwTerminate(); return nullptr; }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // vsync OFF

    glfwSetKeyCallback(window,             keyCallback);
    glfwSetCursorPosCallback(window,       cursorCallback);
    glfwSetFramebufferSizeCallback(window, framebufferCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    return window;
}

// 설명: GLAD로 OpenGL 함수 포인터를 로드하고 기본 렌더 상태(depth test/cull face)를 켬
// input: 없음 (glfwGetProcAddress를 통해 현재 컨텍스트에서 로드)
// output: 성공 여부 (true = 로드 성공)
static bool initOpenGL() {
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return false;
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    return true;
}

// 설명: 지정한 오브젝트 수로 Physics 엔진을 (재)초기화하고 첫 프레임 렌더 버퍼를 채움
// input: objectCount(생성할 오브젝트 수)
// output: 없음 (gPhysics.pool / gSharedBuf가 갱신됨)
static void initSimulation(int objectCount) {
    gPhysics.init(objectCount);
    gPhysics.pool.copyToShared(gSharedBuf);
    gSharedBuf.swap();
}

// 설명: Renderer가 필요로 하는 모든 GPU 리소스(오브젝트/경계선/텍스트/그림자/바닥)를 초기화
// input: renderer(초기화 대상)
// output: 없음 (renderer 내부 GL 핸들들이 채워짐)
static void initRenderer(Renderer& renderer) {
    std::string shaderDir = shaderDirFromExePath();
    renderer.init(shaderDir);
    renderer.initBounds(shaderDir, gPhysics.pool.boundMin, gPhysics.pool.boundMax);
    renderer.initText(shaderDir);
    renderer.initShadows(shaderDir, gPhysics.pool.boundMin, gPhysics.pool.boundMax);
    renderer.initFloor(shaderDir, gPhysics.pool.boundMin, gPhysics.pool.boundMax);
}

// 설명: ESC 종료, Tab 마우스 캡처 토글, 6번 키 그림자 on/off 토글을 프레임마다 처리
// input: window(종료/커서모드를 적용할 대상 창), renderer(그림자 on/off 상태 보유)
// output: 없음 (glfwSetWindowShouldClose 호출, renderer.shadowsEnabled/커서 모드 갱신)
static void handleToggleKeys(GLFWwindow* window, Renderer& renderer) {
    if (gInput.esc()) glfwSetWindowShouldClose(window, true);

    static bool tabPrev = false;
    bool tabNow = gInput.keys[258];
    if (tabNow && !tabPrev) {
        gInput.captureMouse = !gInput.captureMouse;
        glfwSetInputMode(window, GLFW_CURSOR,
            gInput.captureMouse ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }
    tabPrev = tabNow;

    static bool key6Prev = false;
    bool key6Now = gInput.num6();
    if (key6Now && !key6Prev) {
        renderer.shadowsEnabled = !renderer.shadowsEnabled;
        printf("[Shadows] %s\n", renderer.shadowsEnabled ? "ON" : "OFF");
        fflush(stdout);
    }
    key6Prev = key6Now;
}

// 설명: 숫자 키 1~5 입력을 감지해 오브젝트 수 프리셋으로 시뮬레이션을 재초기화
// input: 없음 (gInput의 숫자 키 상태를 읽음)
// output: 없음 (눌림이 감지되면 gPhysics/gSharedBuf가 재초기화됨)
static void handleObjectCountHotkeys() {
    static bool numKeysPrev[5] = { false };
    bool numKeysNow[5] = {
        gInput.num1(), gInput.num2(), gInput.num3(),
        gInput.num4(), gInput.num5()
    };
    for (int i = 0; i < 5; i++) {
        if (numKeysNow[i] && !numKeysPrev[i]) {
            int newObjectCount = OBJECT_PRESETS[i];
            printf("\n[REINIT] Changing object count to %d...\n", newObjectCount);
            fflush(stdout);

            // Physics thread가 접근 중이 아닐 때까지 약간 대기
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            initSimulation(newObjectCount);

            printf("[REINIT] Object count changed to %d\n\n", newObjectCount);
            fflush(stdout);
        }
        numKeysPrev[i] = numKeysNow[i];
    }
}

// 설명: 매 프레임 카메라 종횡비/이동/회전/프러스텀을 갱신하고 마우스 델타를 리셋
// input: camera(갱신 대상), dt(이번 프레임 델타 타임)
// output: 없음 (camera 내부 상태가 갱신됨)
static void updateCamera(Camera& camera, float dt) {
    camera.aspectRatio = (float)gWinW / (float)gWinH;
    camera.move(gInput.w(), gInput.s(), gInput.a(), gInput.d(),
                gInput.space(), gInput.lctrl(), dt);
    camera.rotate(gInput.mouseDX, gInput.mouseDY);
    camera.updateFrustum();
    gInput.resetMouseDelta();
}

// 설명: Physics 스레드가 새로 쓴 프레임이 있으면 프러스텀 컬링 후 GPU에 업로드
// input: renderer(업로드 대상), camera(프러스텀 컬링 기준)
// output: 이번 프레임에 실제로 업로드했는지 여부 (프로파일링용)
static bool uploadIfNewFrame(Renderer& renderer, const Camera& camera) {
    bool didUpload = gSharedBuf.newFrame.exchange(false);
    if (didUpload) {
        renderer.uploadInstances(gSharedBuf, camera);
    }
    return didUpload;
}

// 설명: 그림자 패스 + 배경/바닥/경계/오브젝트를 그려 한 프레임을 그린다
// input: renderer(드로우 대상), camera(뷰/프로젝션 기준)
// output: 없음 (프레임버퍼에 렌더링됨, SwapBuffers는 호출하지 않음)
static void renderScene(Renderer& renderer, const Camera& camera) {
    // Shadow depth 패스 — uploadInstances()가 채운 visible을 재사용해
    // 별도 FBO에 그리고, 끝나면 자동으로 원래 프레임버퍼/뷰포트로 복귀함
    renderer.renderShadowPass();

    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer.drawFloor(camera);
    renderer.drawBounds(camera);
    renderer.draw(camera);
}

// 설명: 1초에 한 번만 HUD 문자열(FPS/Total/Visible)을 갱신해 깜빡임 없이 화면에 그림
// input: renderer(텍스트 드로우 대상), fps(타이틀바와 동일한 최근 FPS 값), dt(이번 프레임 델타 타임)
// output: 없음 (화면 좌상단에 텍스트 오버레이가 그려짐)
static void drawHud(Renderer& renderer, double fps, float dt) {
    static double hudAcc = 0.0;
    static char   hudFpsBuf[64]     = "FPS: 0.0 (PHYSICS : 0.0)";
    static char   hudTotalBuf[32]   = "TOTAL: 0";
    static char   hudVisibleBuf[32] = "VISIBLE: 0";
    hudAcc += dt;
    if (hudAcc >= 1.0) {
        double physActualHz = std::ceil(gPhysics.actualHz.load(std::memory_order_relaxed));
        snprintf(hudFpsBuf, sizeof(hudFpsBuf), "FPS: %.0f (PHYSICS : %.0f)", std::ceil(fps), std::ceil(physActualHz));
        snprintf(hudTotalBuf, sizeof(hudTotalBuf), "TOTAL: %d", gSharedBuf.readCount());
        snprintf(hudVisibleBuf, sizeof(hudVisibleBuf), "VISIBLE: %d", renderer.visibleCount());
        hudAcc = 0.0;
    }

    glm::vec3 hudColor(0.0f, 0.0f, 0.0f);
    renderer.drawText("KAKAO MOBILITY", 10, 10, 3.0f, hudColor, gWinW, gWinH);
    renderer.drawText(hudFpsBuf,     10, 34, 3.0f, hudColor, gWinW, gWinH);
    renderer.drawText(hudTotalBuf,   10, 58, 3.0f, hudColor, gWinW, gWinH);
    renderer.drawText(hudVisibleBuf, 10, 82, 3.0f, hudColor, gWinW, gWinH);
}

// 설명: 업로드/드로우/스왑 단계별 소요시간을 누적하고 1초마다 평균을 콘솔에 출력 (측정 끝나면 제거 예정)
// input: pu0~pu3(업로드 시작/종료, 드로우 종료, 스왑 종료 시각), didUpload(이번 프레임 업로드 여부)
// output: 없음 (콘솔에 [Main] 프로파일 로그 출력, 1초마다 누적값 리셋)
static void profileFrame(std::chrono::steady_clock::time_point pu0,
                          std::chrono::steady_clock::time_point pu1,
                          std::chrono::steady_clock::time_point pu2,
                          std::chrono::steady_clock::time_point pu3,
                          bool didUpload) {
    using clk = std::chrono::steady_clock;
    static double pAccUpload = 0, pAccDraw = 0, pAccSwap = 0;
    static int    pAccN = 0, pAccUploads = 0;
    static auto   pProfT0 = clk::now();

    pAccUpload += std::chrono::duration<double, std::milli>(pu1 - pu0).count();
    pAccDraw   += std::chrono::duration<double, std::milli>(pu2 - pu1).count();
    pAccSwap   += std::chrono::duration<double, std::milli>(pu3 - pu2).count();
    pAccN++;
    if (didUpload) pAccUploads++;
    if (std::chrono::duration<double>(pu3 - pProfT0).count() >= 1.0) {
        printf("[Main]    frame=%.2fms (Upload=%.2f Draw=%.2f Swap=%.2f) uploads=%d/s frames=%d/s\n",
               (pAccUpload + pAccDraw + pAccSwap) / pAccN,
               pAccUpload / pAccN, pAccDraw / pAccN, pAccSwap / pAccN,
               pAccUploads, pAccN);
        fflush(stdout);
        pAccUpload = pAccDraw = pAccSwap = 0; pAccN = 0; pAccUploads = 0;
        pProfT0 = pu3;
    }
}

// 설명: 프로그램 진입점 - 창/GL/시뮬레이션/렌더러를 초기화하고 Physics 스레드를 띄운 뒤 메인 렌더 루프를 실행
// input: 없음 (커맨드라인 인자 사용 안 함)
// output: 종료 코드 (0 = 정상 종료, -1 = 창/GL 초기화 실패)
int main() {
    GLFWwindow* window = createWindow(gWinW, gWinH);
    if (!window) return -1;

    if (!initOpenGL()) return -1;

    // ── 공유 버퍼 / Physics 엔진 ───────────────────────
    initSimulation(OBJECT_PRESETS[2]);  // 기본값: 15만 (인덱스 2)

    std::atomic<bool> running{ true };

    // ── Physics thread 기동 ────────────────────────────
    std::thread physThread([&]() {
        gPhysics.run(gSharedBuf, running);
    });

    // ── Renderer / Camera 초기화 ───────────────────────
    Renderer renderer;
    initRenderer(renderer);

    Camera camera;
    camera.aspectRatio = (float)gWinW / (float)gWinH;

    double prevTime = glfwGetTime();

    // ── Main Loop ──────────────────────────────────────
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float  dt  = (float)(now - prevTime);
        prevTime   = now;
        dt = glm::clamp(dt, 0.0001f, 0.05f); // 스파이크 방지

        // ① Input 처리
        glfwPollEvents();
        handleToggleKeys(window, renderer);
        handleObjectCountHotkeys();

        // ② Camera 업데이트 (Main thread 전담)
        updateCamera(camera, dt);

        // ③ Physics 결과 읽기 + Frustum culling + GPU 업로드
        using clk = std::chrono::steady_clock;
        auto pu0 = clk::now();
        bool didUpload = uploadIfNewFrame(renderer, camera);
        auto pu1 = clk::now();

        // ④ 렌더링 + 화면 텍스트 오버레이 (swap 전에 그려야 반영됨)
        renderScene(renderer, camera);
        double fps = updateTitle(window, dt, gSharedBuf.readCount(), renderer.visibleCount());
        drawHud(renderer, fps, dt);
        auto pu2 = clk::now();

        // ⑤ SwapBuffers
        glfwSwapBuffers(window);
        auto pu3 = clk::now();

        // [PROFILE] 단계별 CPU 시간 측정 — 1초마다 평균 출력
        profileFrame(pu0, pu1, pu2, pu3, didUpload);
    }

    // ── 종료 ───────────────────────────────────────────
    running = false;
    physThread.join();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
