#version 430 core

// object.vert과 동일한 인스턴스 변환(위치+반지름) — 그림자 depth-only 패스 전용.
// 컬러 등 셰이딩에 필요한 attribute는 받지 않음.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aPosRadius; // xyz = world pos, w = radius

uniform mat4 uLightVP; // Light View * Projection (Ortho)

void main() {
    vec3 worldPos = aPos * (aPosRadius.w * 2.0) + aPosRadius.xyz;
    gl_Position   = uLightVP * vec4(worldPos, 1.0);
}
