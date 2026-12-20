#version 430 core

// 월드 경계 하단면(y = boundMin)에 딱 맞춘 바닥 사각형 — 정점 4개, 정적 메시
layout(location = 0) in vec3 aPos;

uniform mat4 uVP;
uniform mat4 uLightVP; // shadow mapping — 그림자 비활성 시 미사용

out vec3 vFragPos;
out vec4 vLightSpacePos;

void main() {
    gl_Position    = uVP * vec4(aPos, 1.0);
    vFragPos       = aPos;
    vLightSpacePos = uLightVP * vec4(aPos, 1.0);
}
