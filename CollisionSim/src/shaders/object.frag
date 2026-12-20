#version 430 core

in vec3 vFragPos;
in vec3 vColor;
in vec4 vLightSpacePos;

uniform vec3 uLightPos;
uniform vec3 uViewPos;

// ── Shadow mapping (고정 방향광 기준, off일 때 기존 셰이딩과 완전히 동일해짐) ──
uniform bool      uShadowsEnabled;
uniform sampler2D uShadowMap;
uniform vec3      uSunDir; // 빛이 나아가는 방향(광원 -> 씬)

out vec4 FragColor;

// PCF 3x3 + slope-scaled bias 로 shadow acne/aliasing 완화
float shadowFactor(vec3 norm) {
    vec3 proj = vLightSpacePos.xyz / vLightSpacePos.w; // clip -> NDC [-1,1]
    proj = proj * 0.5 + 0.5;                            // [0,1]
    if (proj.z > 1.0) return 0.0; // 라이트 far plane 밖 -> 그림자 없음

    vec3  toLight = normalize(-uSunDir);
    float slope   = clamp(1.0 - dot(norm, toLight), 0.0, 1.0);
    float bias    = mix(0.0006, 0.004, slope);

    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float shadow = 0.0;
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closest = texture(uShadowMap, proj.xy + vec2(x, y) * texel).r;
            shadow += (proj.z - bias > closest) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    // 저폴리 메시에 노멀 attribute가 없으므로 화면공간 미분으로 평면 노멀을 구함
    // (삼각형 내부에서 vFragPos가 선형 보간되므로 삼각형당 상수 노멀이 나옴 — flat shading)
    vec3 norm = normalize(cross(dFdx(vFragPos), dFdy(vFragPos)));
    vec3 viewDir  = normalize(uViewPos  - vFragPos);
    if (dot(norm, viewDir) < 0.0) norm = -norm; // 항상 카메라 쪽을 향하도록
    vec3 lightDir = normalize(uLightPos - vFragPos);
    vec3 halfDir  = normalize(lightDir + viewDir);

    // Ambient
    float ambient = 0.15;

    // Diffuse
    float diff    = max(dot(norm, lightDir), 0.0);

    // Specular (Blinn-Phong)
    float spec    = pow(max(dot(norm, halfDir), 0.0), 32.0);

    float shadow  = uShadowsEnabled ? shadowFactor(norm) : 0.0;

    vec3 result   = vColor * ambient + (vColor * diff * 0.75 + vec3(spec * 0.3)) * (1.0 - shadow);
    FragColor     = vec4(result, 1.0);
}
