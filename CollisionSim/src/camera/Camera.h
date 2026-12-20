#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <array>

struct FrustumPlane {
    glm::vec3 normal;
    float     d;
};

class Camera {
public:
    glm::vec3 pos   { 0.0f, 0.0f, 150.0f };
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };  // 항등 쿼터니언
    glm::vec3 front { 0.0f, 0.0f, -1.0f };
    glm::vec3 up    { 0.0f, 1.0f,  0.0f };

    float yaw   = -90.0f;  // 추적용
    float pitch =   0.0f;  // 제한 체크용
    float speed =  20.0f;
    float sensitivity = 0.08f;
    float fov   =  60.0f;

    float aspectRatio = 16.0f / 9.0f;
    float nearPlane   = 0.1f;
    float farPlane    = 300.0f;

    std::array<FrustumPlane, 6> frustum;

    // 설명: WASD/Space/Ctrl 입력에 따라 카메라 위치를 프레임 시간만큼 이동
    // input: fwd/back/left/right/up_/down_(각 방향 눌림 여부), dt(이번 프레임 델타 타임)
    // output: 없음 (pos가 갱신됨)
    void move(bool fwd, bool back, bool left, bool right,
              bool up_, bool down_, float dt) {
        glm::vec3 r = glm::normalize(glm::cross(front, up));
        if (fwd)   pos += front * speed * dt;
        if (back)  pos -= front * speed * dt;
        if (left)  pos -= r     * speed * dt;
        if (right) pos += r     * speed * dt;
        if (up_)   pos += up    * speed * dt;
        if (down_) pos -= up    * speed * dt;
    }

    // 설명: 마우스 델타로 yaw/pitch를 갱신하고 회전 쿼터니언 및 front 벡터를 재계산
    // input: dx, dy(이번 프레임 마우스 이동량, 픽셀 단위)
    // output: 없음 (yaw/pitch/rotation/front가 갱신됨)
    void rotate(float dx, float dy) {
        yaw   += dx * sensitivity;
        pitch  = glm::clamp(pitch - dy * sensitivity, -89.0f, 89.0f);

        float yawRad = glm::radians(yaw);
        float pitchRad = glm::radians(pitch);

        // 쿼터니언으로 회전 저장 (원래 방식과 동일한 결과)
        glm::quat qPitch = glm::angleAxis(pitchRad, glm::vec3(1.0f, 0.0f, 0.0f));
        glm::quat qYaw = glm::angleAxis(yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
        rotation = glm::normalize(qYaw * qPitch);

        // front, up 벡터 계산 (원래 오일러 각도 방식 유지)
        glm::vec3 f;
        f.x = cos(yawRad) * cos(pitchRad);
        f.y = sin(pitchRad);
        f.z = sin(yawRad) * cos(pitchRad);
        front = glm::normalize(f);
    }

    // 설명: 현재 위치/방향으로부터 뷰 행렬을 계산
    // input: 없음 (pos/front/up 멤버 사용)
    // output: 뷰 행렬(glm::mat4)
    glm::mat4 view() const {
        return glm::lookAt(pos, pos + front, up);
    }

    // 설명: 현재 FOV/종횡비/near-far로 원근 투영 행렬을 계산
    // input: 없음 (fov/aspectRatio/nearPlane/farPlane 멤버 사용)
    // output: 투영 행렬(glm::mat4)
    glm::mat4 projection() const {
        return glm::perspective(glm::radians(fov), aspectRatio, nearPlane, farPlane);
    }

    // Frustum 평면 6개 추출 (Gribb-Hartmann 방법)
    // 설명: 현재 view*projection 행렬로부터 프러스텀 6개 평면을 추출해 캐싱
    // input: 없음 (view()/projection() 결과 사용)
    // output: 없음 (frustum 배열이 갱신됨)
    void updateFrustum() {
        glm::mat4 vp = projection() * view();
        // Left / Right / Bottom / Top / Near / Far
        auto row = [&](int r) {
            return glm::vec4(vp[0][r], vp[1][r], vp[2][r], vp[3][r]);
        };
        glm::vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
        auto setPlane = [&](int idx, glm::vec4 p) {
            float len = glm::length(glm::vec3(p));
            frustum[idx] = { glm::vec3(p) / len, p.w / len };
        };
        setPlane(0, r3 + r0); // Left
        setPlane(1, r3 - r0); // Right
        setPlane(2, r3 + r1); // Bottom
        setPlane(3, r3 - r1); // Top
        setPlane(4, r3 + r2); // Near
        setPlane(5, r3 - r2); // Far
    }

    // Sphere vs Frustum
    // 설명: 구가 카메라 프러스텀과 겹치는지(=화면에 보일 가능성이 있는지) 판정
    // input: p(구의 중심 월드 좌표), r(구의 반지름)
    // output: 6개 평면 중 하나라도 완전히 벗어나면 false, 아니면 true
    bool inFrustum(glm::vec3 p, float r) const {
        for (auto& pl : frustum)
            if (glm::dot(pl.normal, p) + pl.d < -r) return false;
        return true;
    }
};
