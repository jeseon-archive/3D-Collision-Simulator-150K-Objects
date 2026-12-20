#pragma once
#include <glad/glad.h>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <string>
#include <cstdio>
#include "ShaderUtil.h"

// ── Directional Light Shadow Map ────────────────────────────
// 고정 방향광(태양광) 기준 depth-only FBO. 씬 전체가 원점 대칭 경계
// 큐브([-bound, +bound]) 안에 있다는 전제로 Orthographic 투영을 그 큐브에
// 딱 맞춰 계산하므로, 매 프레임 재계산할 필요 없이 초기화 시 한 번만 구하면 됨.
class ShadowMap {
public:
    GLuint depthShader = 0;
    GLuint fbo         = 0;
    GLuint depthTex    = 0;
    int    size        = 2048;

    // 설명: depth 셰이더와 depth 텍스처/FBO를 생성해 그림자맵을 초기화
    // input: shaderDir(shadow_depth.vert/frag 경로), mapSize(그림자맵 한 변 해상도, 기본 2048)
    // output: 없음 (depthShader/fbo/depthTex가 채워짐, FBO incomplete 시 stderr 경고)
    void init(const std::string& shaderDir, int mapSize = 2048) {
        size = mapSize;
        depthShader = compileShader(shaderDir + "/shadow_depth.vert",
                                     shaderDir + "/shadow_depth.frag");

        glGenTextures(1, &depthTex);
        glBindTexture(GL_TEXTURE_2D, depthTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size,
                     0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        // 라이트 프러스텀 밖(경계 바깥) 샘플은 항상 "가장 먼 깊이(1.0)"로 취급해
        // 그림자가 잘못 새어나오는 것을 방지
        float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
        glBindTexture(GL_TEXTURE_2D, 0);

        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                GL_TEXTURE_2D, depthTex, 0);
        glDrawBuffer(GL_NONE); // color attachment 없음 — depth만 기록
        glReadBuffer(GL_NONE);

        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "[ShadowMap] FBO incomplete: 0x%x\n", status);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 월드 경계 큐브 [boundMin, boundMax]^3 전체를 덮는 light-space View*Proj 계산.
    // lightDir: 빛이 "나아가는" 방향(광원 -> 씬). 내부에서 정규화.
    // 설명: 월드 경계 큐브 전체를 덮는 light-space View*Proj(Orthographic) 행렬을 계산
    // input: lightDir(빛이 나아가는 방향), boundMin/boundMax(월드 경계)
    // output: light-space View*Proj 행렬(glm::mat4)
    glm::mat4 lightSpaceVP(glm::vec3 lightDir, float boundMin, float boundMax) const {
        glm::vec3 center = glm::vec3(0.0f); // 경계가 원점 대칭이므로 중심 = 원점
        float halfExtent = (boundMax - boundMin) * 0.5f;
        float radius = halfExtent * 1.7321f; // 큐브 대각선 절반(sqrt(3)) 여유

        glm::vec3 dir = glm::normalize(lightDir);
        glm::vec3 eye = center - dir * radius * 2.0f;
        glm::vec3 up  = (glm::abs(dir.y) > 0.99f) ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);

        glm::mat4 view = glm::lookAt(eye, center, up);
        glm::mat4 proj = glm::ortho(-radius, radius, -radius, radius,
                                     0.0f, radius * 4.0f);
        return proj * view;
    }

    GLint prevViewport[4] = { 0, 0, 0, 0 };

    // Depth-only 패스 시작 — FBO/뷰포트 전환 + 앞면 컬링(acne 완화)
    // 설명: 현재 뷰포트를 저장하고 그림자맵 FBO/뷰포트/depth 셰이더로 전환
    // input: 없음
    // output: 없음 (prevViewport에 이전 뷰포트 저장, GL 상태가 그림자 패스용으로 전환됨)
    void begin() {
        glGetIntegerv(GL_VIEWPORT, prevViewport);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, size, size);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(depthShader);
        glCullFace(GL_FRONT); // 뒷면 depth 기준으로 기록 -> shadow acne 완화
    }

    // 원래 FBO/뷰포트/컬링 모드로 복원
    // 설명: begin()에서 저장해둔 FBO/뷰포트/컬링 모드로 되돌림
    // input: 없음 (prevViewport 멤버 사용)
    // output: 없음 (GL 상태가 그림자 패스 이전으로 복원됨)
    void end() {
        glCullFace(GL_BACK);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    }
};
