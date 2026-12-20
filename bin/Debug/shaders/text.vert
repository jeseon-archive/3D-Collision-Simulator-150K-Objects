#version 430 core

layout(location = 0) in vec2 aPos;      // 단위 쿼드 로컬좌표 (0,0)~(1,1), y는 아래로 증가
layout(location = 1) in vec4 aPosSize;  // xy = 화면 픽셀 좌표(좌상단), zw = 글자 크기(px)
layout(location = 2) in vec4 aUVRect;   // xy = 아틀라스 UV 시작, zw = UV 끝

uniform vec2 uScreenSize;

out vec2 vUV;

void main() {
    vec2 pixelPos = aPosSize.xy + aPos * aPosSize.zw;

    vec2 ndc;
    ndc.x =  (pixelPos.x / uScreenSize.x) * 2.0 - 1.0;
    ndc.y = 1.0 - (pixelPos.y / uScreenSize.y) * 2.0; // 픽셀좌표(위=0)를 NDC(위=+1)로

    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = mix(aUVRect.xy, aUVRect.zw, aPos);
}
