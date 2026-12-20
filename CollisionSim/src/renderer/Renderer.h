#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cctype>
#include "../core/SharedBuffer.h"
#include "../camera/Camera.h"
#include "ShaderUtil.h"
#include "ShadowMap.h"

// ── 정사면체(Tetrahedron) 메시 생성 ──────────────────────
// 3D 입체로 가능한 최소 폴리곤(정점 4개/삼각형 4개). 큐브 꼭짓점 8개 중
// 4개(교대로 선택)를 써서 기존 큐브와 동일한 바운딩 박스(-0.5~0.5)를 유지.
// 노멀 attribute는 없음 — 프래그먼트 셰이더가 화면공간 미분으로 면 노멀을 계산.
// 설명: 정사면체 메시(정점/인덱스 버퍼 + VAO)를 생성
// input: 없음 (내부에 정점/인덱스 상수 내장)
// output: vao/vbo/ebo(생성된 GL 버퍼 핸들), idxCount(인덱스 개수) - 모두 참조로 반환
inline void buildTetraMesh(GLuint& vao, GLuint& vbo, GLuint& ebo, int& idxCount) {
    float vertices[] = {
         0.5f,  0.5f,  0.5f,
         0.5f, -0.5f, -0.5f,
        -0.5f,  0.5f, -0.5f,
        -0.5f, -0.5f,  0.5f,
    };
    // CCW-외향으로 검증된 4개 면
    unsigned int indices[] = {
        0, 1, 2,
        0, 3, 1,
        0, 2, 3,
        1, 3, 2,
    };
    idxCount = 12;

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    // location 0: position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3*sizeof(float), (void*)0);

    glBindVertexArray(0);
}

// ── 화면 오버레이 텍스트용 5x7 비트맵 폰트 ─────────────────
// 외부 폰트 라이브러리(FreeType 등) 없이 자체 내장 — 필요한 글자만
// (숫자, 일부 대문자, ':', '.') 코드에 픽셀 패턴으로 직접 박아넣는다.
// 각 원소는 한 글리프의 7행, 각 행의 하위 5비트가 좌→우 픽셀.
static const uint8_t FONT5X7[31][7] = {
    {0b01110,0b10001,0b10011,0b10101,0b11001,0b10001,0b01110}, // 0
    {0b00100,0b01100,0b00100,0b00100,0b00100,0b00100,0b01110}, // 1
    {0b01110,0b10001,0b00001,0b00010,0b00100,0b01000,0b11111}, // 2
    {0b11111,0b00010,0b00100,0b00010,0b00001,0b10001,0b01110}, // 3
    {0b00010,0b00110,0b01010,0b10010,0b11111,0b00010,0b00010}, // 4
    {0b11111,0b10000,0b11110,0b00001,0b00001,0b10001,0b01110}, // 5
    {0b00110,0b01000,0b10000,0b11110,0b10001,0b10001,0b01110}, // 6
    {0b11111,0b00001,0b00010,0b00100,0b01000,0b01000,0b01000}, // 7
    {0b01110,0b10001,0b10001,0b01110,0b10001,0b10001,0b01110}, // 8
    {0b01110,0b10001,0b10001,0b01111,0b00001,0b00010,0b01100}, // 9
    {0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b10000}, // F
    {0b11110,0b10001,0b10001,0b11110,0b10000,0b10000,0b10000}, // P
    {0b01111,0b10000,0b10000,0b01110,0b00001,0b00001,0b11110}, // S
    {0b01110,0b10001,0b10001,0b10001,0b10001,0b10001,0b01110}, // O
    {0b11111,0b00100,0b00100,0b00100,0b00100,0b00100,0b00100}, // T
    {0b01110,0b10001,0b10001,0b11111,0b10001,0b10001,0b10001}, // A
    {0b10000,0b10000,0b10000,0b10000,0b10000,0b10000,0b11111}, // L
    {0b10001,0b10001,0b10001,0b10001,0b10001,0b01010,0b00100}, // V
    {0b11111,0b00100,0b00100,0b00100,0b00100,0b00100,0b11111}, // I
    {0b11110,0b10001,0b10001,0b11110,0b10001,0b10001,0b11110}, // B
    {0b11111,0b10000,0b10000,0b11110,0b10000,0b10000,0b11111}, // E
    {0b00000,0b00100,0b00000,0b00000,0b00100,0b00000,0b00000}, // :
    {0b00000,0b00000,0b00000,0b00000,0b00000,0b01100,0b01100}, // .
    {0b10001,0b10010,0b10100,0b11000,0b10100,0b10010,0b10001}, // K
    {0b10001,0b11011,0b10101,0b10101,0b10001,0b10001,0b10001}, // M
    {0b10001,0b10001,0b01010,0b00100,0b00100,0b00100,0b00100}, // Y
    {0b00000,0b00000,0b00000,0b00000,0b00000,0b00000,0b00000}, // (space)
    {0b00100,0b01000,0b10000,0b10000,0b10000,0b01000,0b00100}, // (
    {0b00100,0b00010,0b00001,0b00001,0b00001,0b00010,0b00100}, // )
    {0b10001,0b10001,0b10001,0b11111,0b10001,0b10001,0b10001}, // H
    {0b01111,0b10000,0b10000,0b10000,0b10000,0b10000,0b01111}, // C
};
constexpr int FONT_GLYPH_COUNT = 31;
constexpr int FONT_GLYPH_W = 5;
constexpr int FONT_GLYPH_H = 7;

// 문자 -> FONT5X7 인덱스. 지원하지 않는 문자는 공백(마지막 인덱스) 취급.
// 설명: 문자를 FONT5X7 비트맵 배열의 글리프 인덱스로 변환
// input: c(변환할 문자 하나)
// output: FONT5X7 배열 인덱스 (미지원 문자는 공백 인덱스)
inline int glyphIndex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    switch (std::toupper((unsigned char)c)) {
        case 'F': return 10;
        case 'P': return 11;
        case 'S': return 12;
        case 'O': return 13;
        case 'T': return 14;
        case 'A': return 15;
        case 'L': return 16;
        case 'V': return 17;
        case 'I': return 18;
        case 'B': return 19;
        case 'E': return 20;
        case ':': return 21;
        case '.': return 22;
        case 'K': return 23;
        case 'M': return 24;
        case 'Y': return 25;
        case '(': return 27;
        case ')': return 28;
        case 'H': return 29;
        case 'C': return 30;
        default:  return 26; // space 및 미지원 문자
    }
}

// 텍스트 오버레이 per-instance 데이터
struct TextInstance {
    glm::vec4 posSize; // xy = 화면 픽셀 좌표(좌상단), zw = 글자 크기(px)
    glm::vec4 uvRect;  // xy = 아틀라스 UV 시작, zw = UV 끝
};

// ── Renderer ─────────────────────────────────────────────
// 오브젝트가 전부 "위치+반지름만 다른 구체"라서 mat4 대신 vec4로 충분
// (mat4 64B -> 16B, CPU 행렬곱도 제거됨)
struct InstanceData {
    glm::vec4 posRadius; // xyz = world pos, w = radius
    glm::vec3 color;
    float     _pad;
};

class Renderer {
public:
    GLuint shader  = 0;
    GLuint vao     = 0, vbo = 0, ebo = 0;
    GLuint instVBO = 0;
    int    idxCount = 0;

    // Persistent mapping 포인터 — 제로카피 업로드 (미지원 환경에선 nullptr로 남고
    // uploadInstances()가 glBufferSubData 경로로 폴백함)
    InstanceData* gpuPtr = nullptr;
    bool persistentMapping = false;

    // Frustum culling 결과 (CPU side)
    std::vector<InstanceData> visible;

    // 월드 경계 와이어프레임
    GLuint lineShader = 0;
    GLuint boundVAO = 0, boundVBO = 0, boundEBO = 0;

    // 바닥 사각형(월드 경계 하단면) — 그림자를 받는 용도
    GLuint floorShader = 0;
    GLuint floorVAO = 0, floorVBO = 0, floorEBO = 0;

    // 화면 오버레이 텍스트
    GLuint textShader = 0;
    GLuint textVAO = 0, textVBO = 0, textEBO = 0, textInstVBO = 0;
    GLuint fontAtlasTex = 0;
    std::vector<TextInstance> textInstances;
    static constexpr int MAX_TEXT_CHARS = 128;

    // ── Shadow mapping (고정 방향광/태양광 기준) ──
    // false로 두면 draw()에서 그림자 관련 uniform 바인딩을 건너뛰어 기존 렌더링과 동일해짐
    // 기본값 off — 숫자키 6으로 런타임 토글 (main.cpp)
    bool         shadowsEnabled = false;
    ShadowMap    shadowMap;
    glm::vec3    sunDirection{ 0.4f, -1.0f, 0.3f }; // 빛이 나아가는 방향(광원 -> 씬)
    glm::mat4    lightVP{ 1.0f };                   // 월드 경계 고정이라 초기화 시 한 번만 계산

    // 설명: 오브젝트 렌더링용 셰이더/메시/인스턴스 버퍼를 초기화 (persistent mapping 우선, 미지원 시 폴백)
    // input: shaderDir(object.vert/frag가 위치한 셰이더 폴더 경로)
    // output: 없음 (shader/vao/vbo/ebo/instVBO/gpuPtr 등 멤버 변수가 채워짐)
    void init(const std::string& shaderDir) {
        shader = compileShader(shaderDir + "/object.vert",
                               shaderDir + "/object.frag");

        buildTetraMesh(vao, vbo, ebo, idxCount);

        // ── Instance VBO ──
        glBindVertexArray(vao);
        glGenBuffers(1, &instVBO);
        glBindBuffer(GL_ARRAY_BUFFER, instVBO);

        // glBufferStorage/persistent mapping은 OpenGL 4.4(GL_ARB_buffer_storage) 필요.
        // 미지원 GPU/드라이버에서는 GLAD가 함수 포인터를 채우지 못해 null인 채로 남고,
        // 그대로 호출하면 널 포인터 점프로 즉시 크래시한다 — 반드시 지원 여부를 먼저 확인.
        if (GLAD_GL_VERSION_4_4 && glBufferStorage) {
            GLbitfield flags = GL_MAP_WRITE_BIT |
                               GL_MAP_PERSISTENT_BIT |
                               GL_MAP_COHERENT_BIT;
            glBufferStorage(GL_ARRAY_BUFFER,
                            sizeof(InstanceData) * MAX_OBJECTS,
                            nullptr, flags);
            gpuPtr = (InstanceData*)glMapBufferRange(
                GL_ARRAY_BUFFER, 0,
                sizeof(InstanceData) * MAX_OBJECTS, flags);
            persistentMapping = (gpuPtr != nullptr);
        }

        if (!persistentMapping) {
            fprintf(stderr,
                "[Renderer] Persistent buffer mapping unsupported "
                "(OpenGL %s, needs 4.4+) - falling back to glBufferSubData.\n",
                (const char*)glGetString(GL_VERSION));
            glBufferData(GL_ARRAY_BUFFER,
                         sizeof(InstanceData) * MAX_OBJECTS,
                         nullptr, GL_DYNAMIC_DRAW);
            gpuPtr = nullptr;
        }

        // location 1: posRadius (vec4)
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE,
            sizeof(InstanceData),
            (void*)offsetof(InstanceData, posRadius));
        glVertexAttribDivisor(1, 1);
        // location 2: color
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE,
            sizeof(InstanceData),
            (void*)offsetof(InstanceData, color));
        glVertexAttribDivisor(2, 1);

        glBindVertexArray(0);
        visible.reserve(MAX_OBJECTS);
    }

    // 설명: 공유 버퍼의 오브젝트를 프러스텀 컬링한 뒤 살아남은 것만 GPU 인스턴스 버퍼에 업로드
    // input: sb(Physics가 채운 공유 버퍼), cam(컬링 기준이 되는 카메라)
    // output: 없음 (visible 벡터와 GPU 인스턴스 버퍼가 갱신됨)
    void uploadInstances(const SharedBuffer& sb, const Camera& cam) {
        const auto* rb = sb.readBuffer();
        int total = sb.readCount();
        visible.clear();

        for (int i = 0; i < total; i++) {
            if (!rb[i].alive) continue;
            if (!cam.inFrustum(rb[i].pos, rb[i].radius)) continue;

            InstanceData d;
            d.posRadius = glm::vec4(rb[i].pos, rb[i].radius);
            d.color     = rb[i].color;
            d._pad      = 0.0f;
            visible.push_back(d);
        }

        int n = (int)visible.size();
        if (persistentMapping) {
            // Persistent map → 직접 씀 (memcpy 없음)
            for (int i = 0; i < n; i++)
                gpuPtr[i] = visible[i];
        } else if (n > 0) {
            glBindBuffer(GL_ARRAY_BUFFER, instVBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                             sizeof(InstanceData) * n, visible.data());
        }
    }

    // 월드 경계(정육면체) 와이어프레임 생성 — 한 번만 호출
    // 설명: 월드 경계선(라인 셰이더 + 큐브 와이어프레임 메시)을 초기화
    // input: shaderDir(line.vert/frag 경로), mn/mx(월드 경계 최소/최대값)
    // output: 없음 (lineShader/boundVAO/boundVBO/boundEBO가 채워짐)
    void initBounds(const std::string& shaderDir, float mn, float mx) {
        lineShader = compileShader(shaderDir + "/line.vert", shaderDir + "/line.frag");

        float vertices[] = {
            mn, mn, mn,  mx, mn, mn,  mx, mx, mn,  mn, mx, mn, // 아래 4개
            mn, mn, mx,  mx, mn, mx,  mx, mx, mx,  mn, mx, mx, // 위 4개
        };
        unsigned int indices[] = {
            0,1, 1,2, 2,3, 3,0, // 아래 테두리
            4,5, 5,6, 6,7, 7,4, // 위 테두리
            0,4, 1,5, 2,6, 3,7, // 수직 기둥
        };

        glGenVertexArrays(1, &boundVAO);
        glGenBuffers(1, &boundVBO);
        glGenBuffers(1, &boundEBO);

        glBindVertexArray(boundVAO);
        glBindBuffer(GL_ARRAY_BUFFER, boundVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, boundEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glBindVertexArray(0);
    }

    // 설명: 월드 경계 와이어프레임을 그림
    // input: cam(뷰/프로젝션 행렬 계산용 카메라)
    // output: 없음 (현재 바인딩된 프레임버퍼에 라인이 그려짐)
    void drawBounds(const Camera& cam) {
        glUseProgram(lineShader);
        glm::mat4 vp = cam.projection() * cam.view();
        glUniformMatrix4fv(glGetUniformLocation(lineShader, "uVP"), 1, GL_FALSE, &vp[0][0]);
        glUniform3f(glGetUniformLocation(lineShader, "uColor"), 0.15f, 0.15f, 0.15f);

        glBindVertexArray(boundVAO);
        glDrawElements(GL_LINES, 24, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
    }

    // 바닥 사각형 생성 — 월드 경계 하단면(y = mn)에 정확히 맞춤, 한 번만 호출
    // 설명: 그림자를 받는 바닥 사각형(셰이더 + 메시)을 초기화
    // input: shaderDir(floor.vert/frag 경로), mn/mx(월드 경계 최소/최대값)
    // output: 없음 (floorShader/floorVAO/floorVBO/floorEBO가 채워짐)
    void initFloor(const std::string& shaderDir, float mn, float mx) {
        floorShader = compileShader(shaderDir + "/floor.vert", shaderDir + "/floor.frag");

        float y = mn;
        float vertices[] = {
            mn, y, mn,  mx, y, mn,  mx, y, mx,  mn, y, mx,
        };
        unsigned int indices[] = { 0, 1, 2,  2, 3, 0 };

        glGenVertexArrays(1, &floorVAO);
        glGenBuffers(1, &floorVBO);
        glGenBuffers(1, &floorEBO);

        glBindVertexArray(floorVAO);
        glBindBuffer(GL_ARRAY_BUFFER, floorVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, floorEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glBindVertexArray(0);
    }

    // 바닥 렌더 — 컬링 방향을 신경 쓰지 않도록 그리는 동안만 backface culling을 끔
    // (drawText()와 동일한 패턴), object.draw()와 같은 셰이딩/그림자 uniform 세트 사용
    // 설명: 바닥 사각형을 그림자 uniform과 함께 그림
    // input: cam(뷰/프로젝션 행렬 및 라이트 위치 계산용 카메라)
    // output: 없음 (현재 바인딩된 프레임버퍼에 바닥이 그려짐)
    void drawFloor(const Camera& cam) {
        glUseProgram(floorShader);
        glm::mat4 vp = cam.projection() * cam.view();
        glUniformMatrix4fv(glGetUniformLocation(floorShader, "uVP"), 1, GL_FALSE, &vp[0][0]);
        glm::vec3 light = cam.pos + glm::vec3(10, 20, 10);
        glUniform3fv(glGetUniformLocation(floorShader, "uLightPos"), 1, &light[0]);
        glUniform3fv(glGetUniformLocation(floorShader, "uViewPos"),  1, &cam.pos[0]);

        glUniform1i(glGetUniformLocation(floorShader, "uShadowsEnabled"), shadowsEnabled ? 1 : 0);
        if (shadowsEnabled) {
            glUniformMatrix4fv(glGetUniformLocation(floorShader, "uLightVP"), 1, GL_FALSE, &lightVP[0][0]);
            glUniform3fv(glGetUniformLocation(floorShader, "uSunDir"), 1, &sunDirection[0]);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, shadowMap.depthTex);
            glUniform1i(glGetUniformLocation(floorShader, "uShadowMap"), 1);
        }

        glDisable(GL_CULL_FACE);
        glBindVertexArray(floorVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
    }

    // Shadow map 초기화 — 월드 경계가 고정이라 light-space 행렬도 여기서 한 번만 계산해 캐싱
    // 설명: Shadow map FBO를 초기화하고 고정 light-space View*Proj 행렬을 미리 계산
    // input: shaderDir(depth 셰이더 경로), boundMin/boundMax(월드 경계), mapSize(그림자맵 해상도, 기본 2048)
    // output: 없음 (shadowMap, lightVP 멤버가 채워짐)
    void initShadows(const std::string& shaderDir, float boundMin, float boundMax, int mapSize = 2048) {
        shadowMap.init(shaderDir, mapSize);
        lightVP = shadowMap.lightSpaceVP(sunDirection, boundMin, boundMax);
    }

    // Shadow depth 패스 — uploadInstances()가 채운 visible/instVBO를 그대로 재사용
    // (카메라 프러스텀 밖 오브젝트는 그림자도 드리우지 않음 — 성능과의 트레이드오프)
    // 반드시 uploadInstances() 이후, draw() 이전에 호출
    // 설명: 그림자 활성 시 visible 인스턴스를 shadow map FBO에 depth-only로 렌더링
    // input: 없음 (shadowsEnabled, visible, lightVP 등 멤버 상태를 사용)
    // output: 없음 (shadowsEnabled=false면 즉시 반환, 아니면 shadowMap.depthTex가 갱신됨)
    void renderShadowPass() {
        if (!shadowsEnabled) return;

        shadowMap.begin();
        glUniformMatrix4fv(glGetUniformLocation(shadowMap.depthShader, "uLightVP"),
                            1, GL_FALSE, &lightVP[0][0]);
        glBindVertexArray(vao);
        glDrawElementsInstanced(GL_TRIANGLES, idxCount,
                                GL_UNSIGNED_INT, 0, (int)visible.size());
        glBindVertexArray(0);
        shadowMap.end();
    }

    // 텍스트 오버레이 초기화 — 폰트 아틀라스 텍스처 생성 + 단위 쿼드 메시 준비
    // 설명: 텍스트 셰이더/폰트 아틀라스 텍스처/글자 단위 쿼드 메시를 초기화
    // input: shaderDir(text.vert/frag 경로)
    // output: 없음 (textShader/fontAtlasTex/textVAO 등 멤버가 채워짐)
    void initText(const std::string& shaderDir) {
        textShader = compileShader(shaderDir + "/text.vert", shaderDir + "/text.frag");

        // ── 폰트 아틀라스: 글리프를 가로로 한 줄에 이어붙인 R8 텍스처 ──
        int atlasW = FONT_GLYPH_COUNT * FONT_GLYPH_W;
        int atlasH = FONT_GLYPH_H;
        std::vector<unsigned char> pixels(atlasW * atlasH, 0);
        for (int g = 0; g < FONT_GLYPH_COUNT; g++) {
            for (int r = 0; r < FONT_GLYPH_H; r++) {
                uint8_t row = FONT5X7[g][r];
                for (int c = 0; c < FONT_GLYPH_W; c++) {
                    if ((row >> (FONT_GLYPH_W - 1 - c)) & 1)
                        pixels[r * atlasW + g * FONT_GLYPH_W + c] = 255;
                }
            }
        }
        glGenTextures(1, &fontAtlasTex);
        glBindTexture(GL_TEXTURE_2D, fontAtlasTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasW, atlasH, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);

        // ── 단위 쿼드 메시 (0,0)~(1,1), y는 아래로 증가 ──
        float quad[] = { 0,0,  1,0,  1,1,  0,1 };
        unsigned int quadIdx[] = { 0,1,2, 2,3,0 };

        glGenVertexArrays(1, &textVAO);
        glGenBuffers(1, &textVBO);
        glGenBuffers(1, &textEBO);
        glBindVertexArray(textVAO);
        glBindBuffer(GL_ARRAY_BUFFER, textVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, textEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(quadIdx), quadIdx, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

        // ── 글자별 인스턴스 VBO ──
        glGenBuffers(1, &textInstVBO);
        glBindBuffer(GL_ARRAY_BUFFER, textInstVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(TextInstance) * MAX_TEXT_CHARS, nullptr, GL_DYNAMIC_DRAW);

        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(TextInstance),
            (void*)offsetof(TextInstance, posSize));
        glVertexAttribDivisor(1, 1);

        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(TextInstance),
            (void*)offsetof(TextInstance, uvRect));
        glVertexAttribDivisor(2, 1);

        glBindVertexArray(0);
        textInstances.reserve(MAX_TEXT_CHARS);
    }

    // 화면 좌상단 기준 픽셀 좌표 (x,y)에 문자열 렌더링 (깊이 테스트 무시하고 항상 위에 그려짐)
    // 설명: 문자열을 글리프 인스턴스로 변환해 화면 오버레이 텍스트로 그림
    // input: text(그릴 문자열), x/y(좌상단 픽셀 좌표), scale(글자 크기 배율), color(글자 색), screenW/screenH(화면 크기)
    // output: 없음 (현재 프레임버퍼 위에 텍스트가 오버레이로 그려짐)
    void drawText(const std::string& text, float x, float y, float scale,
                  glm::vec3 color, int screenW, int screenH) {
        textInstances.clear();
        float atlasW = (float)(FONT_GLYPH_COUNT * FONT_GLYPH_W);
        float advance = (FONT_GLYPH_W + 1) * scale;
        float cx = x;
        for (char c : text) {
            int g = glyphIndex(c);
            TextInstance ti;
            ti.posSize = glm::vec4(cx, y, FONT_GLYPH_W * scale, FONT_GLYPH_H * scale);
            float u0 = (g * FONT_GLYPH_W) / atlasW;
            float u1 = ((g + 1) * FONT_GLYPH_W) / atlasW;
            ti.uvRect = glm::vec4(u0, 0.0f, u1, 1.0f);
            if ((int)textInstances.size() < MAX_TEXT_CHARS)
                textInstances.push_back(ti);
            cx += advance;
        }
        if (textInstances.empty()) return;

        glBindBuffer(GL_ARRAY_BUFFER, textInstVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                         sizeof(TextInstance) * textInstances.size(), textInstances.data());

        // HUD 오버레이 — 항상 위에 그려지고 깊이버퍼를 건드리지 않음.
        // 쿼드 와인딩이 화면공간(Y-up NDC)에서는 CW라 기본 back-face 컬링에
        // 걸려 안 보이므로 컬링도 잠깐 꺼야 함.
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(textShader);
        glUniform2f(glGetUniformLocation(textShader, "uScreenSize"), (float)screenW, (float)screenH);
        glUniform3fv(glGetUniformLocation(textShader, "uColor"), 1, &color[0]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fontAtlasTex);
        glUniform1i(glGetUniformLocation(textShader, "uAtlas"), 0);

        glBindVertexArray(textVAO);
        glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0, (int)textInstances.size());
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
    }

    // 설명: uploadInstances()가 채운 visible 인스턴스를 실제 오브젝트(정사면체)로 렌더링
    // input: cam(뷰/프로젝션 행렬 및 라이트 위치 계산용 카메라)
    // output: 없음 (현재 바인딩된 프레임버퍼에 오브젝트들이 그려짐)
    void draw(const Camera& cam) {
        glUseProgram(shader);

        glm::mat4 vp = cam.projection() * cam.view();
        glUniformMatrix4fv(glGetUniformLocation(shader, "uVP"),
                           1, GL_FALSE, &vp[0][0]);
        glm::vec3 light = cam.pos + glm::vec3(10, 20, 10);
        glUniform3fv(glGetUniformLocation(shader, "uLightPos"), 1, &light[0]);
        glUniform3fv(glGetUniformLocation(shader, "uViewPos"),  1, &cam.pos[0]);

        // ── Shadow mapping uniforms (shadowsEnabled=false면 uShadowsEnabled=0으로
        //    셰이더 내부 분기만 꺼짐 — 나머지 라이팅 수식은 기존과 동일) ──
        glUniform1i(glGetUniformLocation(shader, "uShadowsEnabled"), shadowsEnabled ? 1 : 0);
        if (shadowsEnabled) {
            glUniformMatrix4fv(glGetUniformLocation(shader, "uLightVP"), 1, GL_FALSE, &lightVP[0][0]);
            glUniform3fv(glGetUniformLocation(shader, "uSunDir"), 1, &sunDirection[0]);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, shadowMap.depthTex);
            glUniform1i(glGetUniformLocation(shader, "uShadowMap"), 1);
        }

        glBindVertexArray(vao);
        glDrawElementsInstanced(GL_TRIANGLES, idxCount,
                                GL_UNSIGNED_INT, 0, (int)visible.size());
        glBindVertexArray(0);
    }

    // 설명: 마지막 uploadInstances() 호출에서 프러스텀 컬링을 통과한 오브젝트 수를 반환
    // input: 없음
    // output: 컬링 통과 오브젝트 개수
    int visibleCount() const { return (int)visible.size(); }
};
