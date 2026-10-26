#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include "../Math/HelaMath.h"

namespace Hela {

enum class CameraMovement {
    Forward,
    Backward,
    Left,
    Right,
    Up,
    Down
};

// 3D Axis-Aligned Bounding Box for Real-time Collision Detection
struct AABB {
    Vec3 min;
    Vec3 max;

    [[nodiscard]] constexpr bool Intersects(const AABB& o) const noexcept {
        return (min.x <= o.max.x && max.x >= o.min.x) &&
               (min.y <= o.max.y && max.y >= o.min.y) &&
               (min.z <= o.max.z && max.z >= o.min.z);
    }
};

class Camera3D {
private:
    Vec3 m_Position;
    Vec3 m_Front;
    Vec3 m_Up;
    Vec3 m_Right;
    Vec3 m_WorldUp;

    float m_Yaw = -90.0f;
    float m_Pitch = 0.0f;

    float m_MouseSensitivity = 0.12f;

    // Player Physics & Kinematics
    bool m_FlyMode = false;       // Default is Walk Mode with Gravity & Physics!
    bool m_IsGrounded = true;
    float m_VelocityY = 0.0f;

    const float GRAVITY = -24.0f;
    const float JUMP_FORCE = 8.6f;
    const float WALK_SPEED = 5.2f;
    const float SPRINT_SPEED = 9.8f;
    const float EYE_HEIGHT = 1.6f;        // Human eye level
    const float PLAYER_RADIUS = 0.35f;

    // Subtle realistic head bobbing while walking
    float m_HeadBobTimer = 0.0f;
    float m_HeadBobOffset = 0.0f;

    // 3rd Person Over-the-Shoulder Spring-Arm System
    bool m_ThirdPerson = true; // Default is AAA 3rd-Person Over-the-Shoulder!
    float m_TargetArmLength = 2.85f;
    float m_CurrentArmLength = 2.85f;
    Vec3 m_ShoulderOffset = {0.45f, 0.20f, 0.0f}; // Over the right shoulder
    Vec3 m_CameraEyePos = {0.0f, 1.1f, 7.0f};
    bool m_IsMoving = false;
    bool m_IsSprinting = false;
    float m_CurrentSpeed = 0.0f;

    // Cinematic Trauma-based Camera Screen Shake
    float m_Trauma = 0.0f;
    float m_ShakeTimer = 0.0f;
    Vec3 m_ShakeOffset = {0.0f, 0.0f, 0.0f};

    // Obstacle collision boxes (Pillars, Relic, Benches)
    std::vector<AABB> m_SceneColliders;

    float RaycastAABB(const Vec3& rayOrigin, const Vec3& rayDir, float maxDist, const AABB& box) const noexcept {
        float tmin = 0.0f;
        float tmax = maxDist;

        Vec3 bMin = box.min - Vec3(0.25f, 0.25f, 0.25f);
        Vec3 bMax = box.max + Vec3(0.25f, 0.25f, 0.25f);

        for (int i = 0; i < 3; ++i) {
            float o = (i == 0) ? rayOrigin.x : ((i == 1) ? rayOrigin.y : rayOrigin.z);
            float d = (i == 0) ? rayDir.x    : ((i == 1) ? rayDir.y    : rayDir.z);
            float mn = (i == 0) ? bMin.x     : ((i == 1) ? bMin.y     : bMin.z);
            float mx = (i == 0) ? bMax.x     : ((i == 1) ? bMax.y     : bMax.z);

            if (std::abs(d) < 1e-6f) {
                if (o < mn || o > mx) return maxDist;
            } else {
                float invD = 1.0f / d;
                float t1 = (mn - o) * invD;
                float t2 = (mx - o) * invD;
                if (t1 > t2) std::swap(t1, t2);
                tmin = std::max(tmin, t1);
                tmax = std::min(tmax, t2);
                if (tmin > tmax) return maxDist;
            }
        }
        return (tmin >= 0.0f && tmin < maxDist) ? tmin : maxDist;
    }

    void BuildSceneColliders() {
        m_SceneColliders.clear();

        // 1. Temple Imperial Columns (10 pillars, open central processional axis)
        Vec3 pillarPositions[] = {
            {-7.0f, 1.6f, -7.0f},
            { 7.0f, 1.6f, -7.0f},
            {-7.0f, 1.6f,  7.0f},
            { 7.0f, 1.6f,  7.0f},
            {-7.0f, 1.6f,  0.0f},
            { 7.0f, 1.6f,  0.0f},
            {-3.5f, 1.6f, -7.0f},
            { 3.5f, 1.6f, -7.0f},
            {-3.5f, 1.6f,  7.0f},
            { 3.5f, 1.6f,  7.0f},
        };
        Vec3 pillarHalf = {0.65f, 2.2f, 0.65f};
        for (const auto& pos : pillarPositions) {
            m_SceneColliders.push_back({pos - pillarHalf, pos + pillarHalf});
        }

        // 2. 4 Fire Braziers at Altar Corners
        Vec3 brazierPositions[] = {
            {-3.6f, 0.45f, -3.6f},
            { 3.6f, 0.45f, -3.6f},
            {-3.6f, 0.45f,  3.6f},
            { 3.6f, 0.45f,  3.6f},
        };
        Vec3 bHalf = {0.55f, 0.6f, 0.55f};
        for (const auto& pos : brazierPositions) {
            m_SceneColliders.push_back({pos - bHalf, pos + bHalf});
        }

        // 3. Wooden Benches
        Vec3 benchPositions[] = {
            { 0.0f, -0.3f,  4.5f},
            { 0.0f, -0.3f, -4.5f},
            { 4.5f, -0.3f,  0.0f},
            {-4.5f, -0.3f,  0.0f},
        };
        Vec3 benchHalf = {0.95f, 0.25f, 0.55f};
        for (const auto& pos : benchPositions) {
            m_SceneColliders.push_back({pos - benchHalf, pos + benchHalf});
        }

        // 4. Perimeter Courtyard Walls
        m_SceneColliders.push_back({{-14.0f, -0.5f, -14.1f}, { 14.0f, 0.8f, -13.5f}}); // North
        m_SceneColliders.push_back({{ 13.5f, -0.5f, -14.0f}, { 14.1f, 0.8f,  14.0f}}); // East
        m_SceneColliders.push_back({{-14.1f, -0.5f, -14.0f}, {-13.5f, 0.8f,  14.0f}}); // West
        m_SceneColliders.push_back({{-14.0f, -0.5f,  13.5f}, { -3.0f, 0.8f,  14.1f}}); // South West
        m_SceneColliders.push_back({{  3.0f, -0.5f,  13.5f}, { 14.0f, 0.8f,  14.1f}}); // South East
    }

    [[nodiscard]] AABB GetPlayerAABB(const Vec3& pos) const noexcept {
        return {
            {pos.x - PLAYER_RADIUS, pos.y - EYE_HEIGHT, pos.z - PLAYER_RADIUS},
            {pos.x + PLAYER_RADIUS, pos.y + 0.15f,      pos.z + PLAYER_RADIUS}
        };
    }

    [[nodiscard]] bool CheckCollision(const Vec3& pos) const noexcept {
        AABB playerBox = GetPlayerAABB(pos);
        for (const auto& col : m_SceneColliders) {
            if (playerBox.Intersects(col)) {
                return true;
            }
        }
        return false;
    }

    void UpdateCameraVectors() {
        Vec3 front;
        float radYaw = ToRadians(m_Yaw);
        float radPitch = ToRadians(m_Pitch);

        front.x = std::cos(radYaw) * std::cos(radPitch);
        front.y = std::sin(radPitch);
        front.z = std::sin(radYaw) * std::cos(radPitch);

        m_Front = front.Normalized();
        m_Right = Vec3::Cross(m_Front, m_WorldUp).Normalized();
        m_Up = Vec3::Cross(m_Right, m_Front).Normalized();
    }

public:
    Camera3D(Vec3 position = {0.0f, 1.1f, 5.5f}, Vec3 up = {0.0f, 1.0f, 0.0f})
        : m_Position(position), m_WorldUp(up), m_Front({0.0f, 0.0f, -1.0f}) {
        UpdateCameraVectors();
        BuildSceneColliders();
        m_CameraEyePos = m_Position;
    }

    [[nodiscard]] Mat4 GetViewMatrix() const noexcept {
        Vec3 eye = m_CameraEyePos + m_ShakeOffset;
        return Mat4::LookAt(eye, eye + m_Front, m_Up);
    }

    void AddScreenShake(float trauma) noexcept {
        m_Trauma = std::clamp(m_Trauma + trauma, 0.0f, 1.0f);
    }
    [[nodiscard]] float GetTrauma() const noexcept { return m_Trauma; }

    [[nodiscard]] const Vec3& GetPosition() const noexcept { return m_CameraEyePos; }
    [[nodiscard]] Vec3 GetPlayerPosition() const noexcept {
        return {m_Position.x, m_Position.y - EYE_HEIGHT, m_Position.z};
    }
    [[nodiscard]] const Vec3& GetPlayerHeadPosition() const noexcept { return m_Position; }
    [[nodiscard]] const Vec3& GetFront() const noexcept { return m_Front; }
    [[nodiscard]] const Vec3& GetRight() const noexcept { return m_Right; }
    [[nodiscard]] const Vec3& GetUp() const noexcept { return m_Up; }
    [[nodiscard]] float GetYaw() const noexcept { return m_Yaw; }
    [[nodiscard]] float GetPitch() const noexcept { return m_Pitch; }
    [[nodiscard]] bool IsGrounded() const noexcept { return m_IsGrounded; }
    [[nodiscard]] bool IsFlyMode() const noexcept { return m_FlyMode; }
    [[nodiscard]] bool IsThirdPerson() const noexcept { return m_ThirdPerson; }
    [[nodiscard]] bool IsMoving() const noexcept { return m_IsMoving; }
    [[nodiscard]] bool IsSprinting() const noexcept { return m_IsSprinting; }
    [[nodiscard]] float GetMovementSpeed() const noexcept { return m_CurrentSpeed; }

    void ToggleViewMode() {
        m_ThirdPerson = !m_ThirdPerson;
        m_HeadBobOffset = 0.0f;
    }

    void ToggleFlyMode() {
        m_FlyMode = !m_FlyMode;
        m_VelocityY = 0.0f;
        m_HeadBobOffset = 0.0f;
    }

    void SetFlyMode(bool fly) {
        m_FlyMode = fly;
        m_VelocityY = 0.0f;
        m_HeadBobOffset = 0.0f;
    }

    void Jump() {
        if (!m_FlyMode && m_IsGrounded) {
            m_VelocityY = JUMP_FORCE;
            m_IsGrounded = false;
        }
    }

    // Kinematic Player Update with Gravity, Jumping, and Wall-Sliding Collision
    void Update(float forwardInput, float rightInput, bool isSprinting, bool flyUp, bool flyDown, float deltaTime) {
        if (m_FlyMode) {
            // Free 6-DOF Spectator Flight
            float speed = isSprinting ? 12.0f : 6.0f;
            float vel = speed * deltaTime;

            if (forwardInput > 0.0f) m_Position = m_Position + m_Front * vel;
            if (forwardInput < 0.0f) m_Position = m_Position - m_Front * vel;
            if (rightInput > 0.0f)   m_Position = m_Position + m_Right * vel;
            if (rightInput < 0.0f)   m_Position = m_Position - m_Right * vel;
            if (flyUp)               m_Position.y += vel;
            if (flyDown)             m_Position.y -= vel;
            m_HeadBobOffset = 0.0f;
            return;
        }

        // ---------------------------------------------------------------------
        // WALK MODE (PHYSICS, GRAVITY & AABB COLLISION)
        // ---------------------------------------------------------------------
        float speed = isSprinting ? SPRINT_SPEED : WALK_SPEED;

        // Flat horizontal movement vectors (no flying when looking up/down)
        Vec3 flatFront = {m_Front.x, 0.0f, m_Front.z};
        flatFront = flatFront.Normalized();
        Vec3 flatRight = {m_Right.x, 0.0f, m_Right.z};
        flatRight = flatRight.Normalized();

        Vec3 moveDir = flatFront * forwardInput + flatRight * rightInput;
        bool isMoving = moveDir.Length() > 0.001f;
        if (isMoving) {
            moveDir = moveDir.Normalized();
        }

        Vec3 horizontalVelocity = moveDir * (speed * deltaTime);

        // 1. Horizontal Movement & Wall-Sliding Collision Resolution
        // Move along X
        Vec3 newPosX = m_Position;
        newPosX.x += horizontalVelocity.x;
        if (!CheckCollision(newPosX)) {
            m_Position.x = newPosX.x;
        }

        // Move along Z
        Vec3 newPosZ = m_Position;
        newPosZ.z += horizontalVelocity.z;
        if (!CheckCollision(newPosZ)) {
            m_Position.z = newPosZ.z;
        }

        // 2. Vertical Physics & Gravity
        m_VelocityY += GRAVITY * deltaTime;
        m_Position.y += m_VelocityY * deltaTime;

        // 3. Ground Clamping (Courtyard Platform & 3-Tier Stepped Altar)
        float floorY = -0.5f;
        float absX = std::abs(m_Position.x);
        float absZ = std::abs(m_Position.z);

        if (absX <= 2.4f && absZ <= 2.4f) {
            floorY = 0.27f;  // Top Altar Platform
        } else if (absX <= 3.6f && absZ <= 3.6f) {
            floorY = -0.025f; // Middle Step
        } else if (absX <= 4.75f && absZ <= 4.75f) {
            floorY = -0.25f;  // Base Step
        }

        float standingEyeY = floorY + EYE_HEIGHT;

        bool overCourtyard = (absX <= 13.8f && absZ <= 13.8f);

        if (overCourtyard && m_Position.y <= standingEyeY) {
            m_Position.y = standingEyeY;
            m_VelocityY = 0.0f;
            m_IsGrounded = true;
        } else if (!overCourtyard) {
            m_IsGrounded = false;
        }

        // 4. Void Fall Respawn (If player jumps off the floating courtyard edge)
        if (m_Position.y < -15.0f) {
            m_Position = {0.0f, standingEyeY + 0.2f, 5.5f};
            m_VelocityY = 0.0f;
            m_IsGrounded = true;
        }

        // 5. Subtle Head Bobbing when walking on the ground
        if (m_IsGrounded && isMoving) {
            m_HeadBobTimer += deltaTime * (isSprinting ? 14.0f : 10.0f);
            m_HeadBobOffset = std::sin(m_HeadBobTimer) * (isSprinting ? 0.045f : 0.025f);
        } else {
            m_HeadBobTimer = 0.0f;
            m_HeadBobOffset *= 0.85f; // Smooth return
        }

        m_IsMoving = isMoving;
        m_IsSprinting = isSprinting;
        m_CurrentSpeed = isMoving ? speed : 0.0f;

        // 6. Spring-Arm Position Calculation & Obstacle Collision Clamping
        if (m_ThirdPerson && !m_FlyMode) {
            Vec3 socketPos = m_Position + m_Right * m_ShoulderOffset.x + m_WorldUp * m_ShoulderOffset.y;
            Vec3 rayDir = (m_Front * -1.0f).Normalized();
            float minHitDist = m_TargetArmLength;

            for (const auto& col : m_SceneColliders) {
                float hit = RaycastAABB(socketPos, rayDir, minHitDist, col);
                if (hit < minHitDist) {
                    minHitDist = hit;
                }
            }

            float safeTargetLength = std::max(minHitDist - 0.25f, 0.40f);
            m_CurrentArmLength += (safeTargetLength - m_CurrentArmLength) * std::min(deltaTime * 14.0f, 1.0f);
            m_CameraEyePos = socketPos + rayDir * m_CurrentArmLength;
        } else {
            m_CameraEyePos = m_Position + Vec3(0.0f, m_HeadBobOffset, 0.0f);
        }

        // Update Cinematic Trauma-based Screen Shake
        if (m_Trauma > 0.001f) {
            m_ShakeTimer += deltaTime * 48.0f;
            float shake = m_Trauma * m_Trauma; // Quadratic trauma curve
            float yawOff = std::sin(m_ShakeTimer * 1.15f) * shake * 0.055f;
            float pitchOff = std::cos(m_ShakeTimer * 1.55f) * shake * 0.045f;
            m_ShakeOffset = m_Right * yawOff + m_Up * pitchOff;
            m_Trauma = std::max(0.0f, m_Trauma - deltaTime * 2.4f);
        } else {
            m_ShakeOffset = {0.0f, 0.0f, 0.0f};
            m_Trauma = 0.0f;
        }
    }

    void ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch = true) {
        xoffset *= m_MouseSensitivity;
        yoffset *= m_MouseSensitivity;

        m_Yaw += xoffset;
        m_Pitch += yoffset;

        if (constrainPitch) {
            if (m_Pitch > 89.0f) m_Pitch = 89.0f;
            if (m_Pitch < -89.0f) m_Pitch = -89.0f;
        }

        UpdateCameraVectors();
    }
};

} // namespace Hela
