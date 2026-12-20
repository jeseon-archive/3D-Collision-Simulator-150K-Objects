#version 430 core

in vec3 vFragPos;
in vec4 vLightSpacePos;

uniform vec3 uLightPos;
uniform vec3 uViewPos;

// ── Shadow mapping (object.frag와 동일한 PCF 로직 — 평면이라 셰이더가 작아 별도 유지) ──
uniform bool      uShadowsEnabled;
uniform sampler2D uShadowMap;
uniform vec3      uSunDir;

out vec4 FragColor;

float shadowFactor(vec3 norm) {
    vec3 proj = vLightSpacePos.xyz / vLightSpacePos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0) return 0.0;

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
    vec3 norm     = vec3(0.0, 1.0, 0.0); // 평면 고정 노멀
    vec3 viewDir  = normalize(uViewPos - vFragPos);
    vec3 lightDir = normalize(uLightPos - vFragPos);
    vec3 halfDir  = normalize(lightDir + viewDir);

    float ambient = 0.4;
    float diff    = max(dot(norm, lightDir), 0.0);
    float spec    = pow(max(dot(norm, halfDir), 0.0), 16.0);

    float shadow  = uShadowsEnabled ? shadowFactor(norm) : 0.0;

    vec3 baseColor = vec3(0.997, 0.918, 0.2); // 카카오 옐로우를 더 밝게(화이트 혼합)
    vec3 result    = baseColor * ambient + (baseColor * diff * 0.6 + vec3(spec * 0.15)) * (1.0 - shadow);
    FragColor      = vec4(result, 1.0);
}
