#version 430 core

// 메시 버텍스 (per-vertex) — 위치만, 노멀 없음(프래그먼트에서 미분으로 계산)
layout(location = 0) in vec3 aPos;

// Instance 데이터 (per-instance)
layout(location = 1) in vec4 aPosRadius; // xyz = world pos, w = radius
layout(location = 2) in vec3 aColor;

uniform mat4 uVP;   // View * Projection
uniform mat4 uLightVP; // Light View * Projection (shadow mapping, Ortho) — 그림자 비활성 시 미사용

out vec3 vFragPos;
out vec3 vColor;
out vec4 vLightSpacePos;

void main() {
    // 회전이 없는 이동+균등스케일뿐이라 mat4 대신 스칼라 연산으로 충분
    vec3 worldPos = aPos * (aPosRadius.w * 2.0) + aPosRadius.xyz;
    gl_Position   = uVP * vec4(worldPos, 1.0);
    vFragPos  = worldPos;
    vColor    = aColor;
    vLightSpacePos = uLightVP * vec4(worldPos, 1.0);
}
