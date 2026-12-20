#version 430 core

in vec2 vUV;

uniform sampler2D uAtlas;
uniform vec3 uColor;

out vec4 FragColor;

void main() {
    float a = texture(uAtlas, vUV).r;
    if (a < 0.5) discard; // 픽셀 폰트라 블렌딩 대신 하드컷으로 선명하게
    FragColor = vec4(uColor, 1.0);
}
