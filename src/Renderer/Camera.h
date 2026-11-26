#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include "../Math/HelaMath.h"
#include "../Gameplay/ThirdPersonConfig.h"

namespace Hela {

enum class CameraMovement {
    Forward,
    Backward,
    Left,
    Right,
    Up,
    Down
};

// Physical Surface Material Types for Procedural Audio & Particle Dust FX
enum class SurfaceMaterial {
    Cobblestone = 0,
    Marble,
    Wood,
    Grass,
    Metal,
    Water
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

    // All tunable gameplay/camera values come from ThirdPersonConfig (data-driven, hot-reloadable)
    ThirdPersonConfig m_Cfg;
    ThirdPersonConfigFile m_CfgFile;
    bool m_CfgLoaded = false;

    // Player Physics & Kinematics
    bool m_FlyMode = false;       // Default is Walk Mode with Gravity & Physics!
    bool m_IsGrounded = true;
    float m_VelocityY = 0.0f;
    Vec3 m_MovementVelocity = {0.0f, 0.0f, 0.0f};

    // AAA camera feel state
    Vec3 m_SmoothedPivot = {0.0f, 0.0f, 0.0f};
    bool m_PivotValid = false;
    bool m_Aiming = false;
    float m_AimBlend = 0.0f;
    float m_ShoulderSide = 1.0f;   // +1 right shoulder, -1 left shoulder
    float m_ShoulderBlend = 1.0f;  // smoothed shoulder side
    float m_CurrentFov = 65.0f;
    bool m_CutsceneFovOverride = false;
    float m_CutsceneFovDeg = 48.0f;
    bool m_CutsceneCameraActive = false;
    bool m_InputFrozen = false;
    bool m_IsCrouching = false;
    float m_CrouchBlend = 0.0f;    // 0 = standing, 1 = fully crouched (-0.52m eye drop)

    // Subtle realistic head bobbing while walking
    float m_HeadBobTimer = 0.0f;
    float m_HeadBobOffset = 0.0f;
    float m_HeadBobScale = 1.0f;
    float m_CameraShakeScale = 1.0f;
    float m_AimFovDeltaOverride = 0.0f; // 0 = use m_Cfg.FovAimDelta; negative = custom ADS zoom delta

    // 3rd Person Over-the-Shoulder Spring-Arm System
    bool m_ThirdPerson = true; // Default is AAA 3rd-Person Over-the-Shoulder!
    float m_CurrentArmLength = 2.85f;
    Vec3 m_CameraEyePos = {0.0f, 1.1f, 7.0f};
    bool m_IsMoving = false;
    bool m_TeleportPending = true;
    Vec3 m_PendingImpulse = {0.0f, 0.0f, 0.0f};
    bool m_IsSprinting = false;
    float m_CurrentSpeed = 0.0f;
    Vec3 m_MoveDirection = {0.0f, 0.0f, 0.0f};

    // Cinematic Trauma-based Camera Screen Shake & Critically-Damped Landing Cushion
    float m_Trauma = 0.0f;
    float m_ShakeTimer = 0.0f;
    Vec3 m_ShakeOffset = {0.0f, 0.0f, 0.0f};
    float m_LandingDipPos = 0.0f;
    float m_LandingDipVel = 0.0f;
    float m_LastLandingImpactSpeed = 0.0f;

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
    }

    [[nodiscard]] AABB GetPlayerAABB(const Vec3& pos) const noexcept {
        // Body collision box begins 0.12m above feet to avoid false floor collisions while walking
        return {
            {pos.x - m_Cfg.PlayerRadius, (pos.y - m_Cfg.EyeHeight) + 0.12f, pos.z - m_Cfg.PlayerRadius},
            {pos.x + m_Cfg.PlayerRadius, pos.y + 0.15f,                pos.z + m_Cfg.PlayerRadius}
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
    void ClearSceneColliders() noexcept { m_SceneColliders.clear(); }
    void SetSceneColliders(const std::vector<AABB>& colliders) { m_SceneColliders = colliders; }
    void AddSceneCollider(const AABB& box) { m_SceneColliders.push_back(box); }
    [[nodiscard]] const std::vector<AABB>& GetSceneColliders() const noexcept { return m_SceneColliders; }
    using TerrainElevationCallback = float (*)(float x, float z, void* userData);
    using SurfaceMaterialCallback = SurfaceMaterial (*)(float x, float feetY, float z, void* userData);
    using SpringArmSweepCallback = float (*)(const Vec3& origin, const Vec3& dir, float maxDist, void* userData);
    TerrainElevationCallback m_TerrainElevationFunc = nullptr;
    void* m_TerrainUserData = nullptr;
    SurfaceMaterialCallback m_SurfaceMaterialFunc = nullptr;
    void* m_SurfaceMaterialUserData = nullptr;
    SpringArmSweepCallback m_SpringArmSweepFunc = nullptr;
    void* m_SpringArmSweepUserData = nullptr;
    void SetSpringArmSweepCallback(SpringArmSweepCallback cb, void* userData) noexcept {
        m_SpringArmSweepFunc = cb;
        m_SpringArmSweepUserData = userData;
    }

    void SetTerrainCallback(TerrainElevationCallback func, void* userData) noexcept {
        m_TerrainElevationFunc = func;
        m_TerrainUserData = userData;
    }

    void SetSurfaceMaterialCallback(SurfaceMaterialCallback func, void* userData) noexcept {
        m_SurfaceMaterialFunc = func;
        m_SurfaceMaterialUserData = userData;
    }

    [[nodiscard]] float GetGroundElevation(float x, float z, float currentFeetY = -0.5f) const noexcept {
        if (m_TerrainElevationFunc) {
            return m_TerrainElevationFunc(x, z, m_TerrainUserData);
        }

        float highestGround = -0.5f;

        // Sample walkable ground surfaces from dynamic scene colliders
        for (const auto& col : m_SceneColliders) {
            if (x >= col.min.x && x <= col.max.x && z >= col.min.z && z <= col.max.z) {
                // If top of this collider is step-on-able (at or below feet + step-up threshold)
                if (col.max.y <= currentFeetY + 0.38f) {
                    if (col.max.y > highestGround) {
                        highestGround = col.max.y;
                    }
                }
            }
        }

        return highestGround;
    }

    [[nodiscard]] SurfaceMaterial GetSurfaceMaterial(float x, float z, float feetY) const noexcept {
        if (m_SurfaceMaterialFunc) {
            return m_SurfaceMaterialFunc(x, feetY, z, m_SurfaceMaterialUserData);
        }
        return SurfaceMaterial::Cobblestone;
    }
    Camera3D(Vec3 position = {0.0f, 2.7f, 9.0f}, float yaw = -90.0f, float pitch = -14.0f, Vec3 up = {0.0f, 1.0f, 0.0f})
        : m_Position(position), m_WorldUp(up), m_Front({0.0f, 0.0f, -1.0f}), m_Yaw(yaw), m_Pitch(pitch) {
        UpdateCameraVectors();
        BuildSceneColliders();
        m_CameraEyePos = m_Position;
    }

    [[nodiscard]] Mat4 GetViewMatrix() const noexcept {
        Vec3 eye = m_CameraEyePos + m_ShakeOffset;
        return Mat4::LookAt(eye, eye + m_Front, m_Up);
    }

    [[nodiscard]] Mat4 GetProjectionMatrix(float aspect, float fovDeg = -1.0f, float zNear = 0.1f, float zFar = 1000.0f) const noexcept {
        if (fovDeg <= 0.0f) fovDeg = m_CurrentFov; // default: dynamic, data-driven FOV
        float fov = ToRadians(fovDeg);
        Mat4 proj;
        float tanHalfFov = std::tan(fov / 2.0f);
        proj.m[0] = 1.0f / (aspect * tanHalfFov);
        proj.m[5] = 1.0f / tanHalfFov;
        proj.m[10] = -(zFar + zNear) / (zFar - zNear);
        proj.m[11] = -1.0f;
        proj.m[14] = -(2.0f * zFar * zNear) / (zFar - zNear);
        proj.m[15] = 0.0f;
        return proj;
    }

    void AddTrauma(float trauma) noexcept {
        AddScreenShake(trauma);
    }

    void AddScreenShake(float trauma) noexcept {
        m_Trauma = std::clamp(m_Trauma + trauma * m_CameraShakeScale, 0.0f, 1.0f);
    }
    [[nodiscard]] float GetTrauma() const noexcept { return m_Trauma; }

    void TriggerLandingDip(float impactSpeed) noexcept {
        m_LastLandingImpactSpeed = std::max(0.0f, impactSpeed);
        if (m_FlyMode || m_CutsceneCameraActive) return;
        const float normImpact = std::clamp((impactSpeed - 1.6f) / 10.0f, 0.08f, 1.35f);
        // Critically-damped downward velocity impulse (C0/C1 continuous at touchdown: zero frame-0 pop!)
        m_LandingDipVel = std::min(m_LandingDipVel - normImpact * 1.55f, -0.20f);
        if (impactSpeed > 8.2f) {
            const float heavyTrauma = std::clamp((impactSpeed - 8.2f) / 15.0f, 0.0f, 0.34f);
            AddScreenShake(heavyTrauma);
        }
    }
    [[nodiscard]] float GetLastLandingImpactSpeed() const noexcept { return m_LastLandingImpactSpeed; }

    [[nodiscard]] const Vec3& GetPosition() const noexcept { return m_CameraEyePos; }
    [[nodiscard]] Vec3 GetPlayerPosition() const noexcept {
        return {m_Position.x, m_Position.y - m_Cfg.EyeHeight, m_Position.z};
    }
    [[nodiscard]] Vec3 GetMovementVelocity() const noexcept { return m_MovementVelocity; }
    [[nodiscard]] const Vec3& GetPlayerHeadPosition() const noexcept { return m_Position; }
    [[nodiscard]] const Vec3& GetFront() const noexcept { return m_Front; }
    [[nodiscard]] const Vec3& GetRight() const noexcept { return m_Right; }
    [[nodiscard]] const Vec3& GetUp() const noexcept { return m_Up; }
    [[nodiscard]] float GetYaw() const noexcept { return m_Yaw; }
    [[nodiscard]] float GetPitch() const noexcept { return m_Pitch; }
    [[nodiscard]] bool IsGrounded() const noexcept { return m_IsGrounded; }
    [[nodiscard]] float GetVelocityY() const noexcept { return m_VelocityY; }
    [[nodiscard]] bool IsFlyMode() const noexcept { return m_FlyMode; }
    [[nodiscard]] bool IsThirdPerson() const noexcept { return m_ThirdPerson; }
    [[nodiscard]] bool IsMoving() const noexcept { return m_IsMoving; }
    [[nodiscard]] bool IsSprinting() const noexcept { return m_IsSprinting; }
    [[nodiscard]] float GetMovementSpeed() const noexcept { return m_CurrentSpeed; }
    [[nodiscard]] const Vec3& GetMoveDirection() const noexcept { return m_MoveDirection; }

    void SetCrouching(bool crouching) noexcept { m_IsCrouching = crouching; }
    [[nodiscard]] bool IsCrouching() const noexcept { return m_IsCrouching; }
    [[nodiscard]] float GetCrouchBlend() const noexcept { return m_CrouchBlend; }
    [[nodiscard]] float GetCrouchEyeDrop() const noexcept { return m_CrouchBlend * 0.52f; }

    void SetInputFrozen(bool frozen) noexcept { m_InputFrozen = frozen; }
    [[nodiscard]] bool IsInputFrozen() const noexcept { return m_InputFrozen; }

    void SetCutsceneCamera(bool active, const Vec3& eyePos = {0.0f, 1.6f, 0.0f}, float yaw = -90.0f, float pitch = 0.0f, float fovDeg = 52.0f) noexcept {
        m_CutsceneCameraActive = active;
        if (active) {
            m_CameraEyePos = eyePos;
            m_Yaw = yaw;
            m_Pitch = std::clamp(pitch, -89.0f, 89.0f);
            m_CutsceneFovOverride = true;
            m_CutsceneFovDeg = std::clamp(fovDeg, 18.0f, 110.0f);
            UpdateCameraVectors();
        } else {
            m_CutsceneFovOverride = false;
        }
    }
    [[nodiscard]] bool IsCutsceneCameraActive() const noexcept { return m_CutsceneCameraActive; }

    // ---------------------------------------------------------------------
    // Data-driven configuration (assets/config/third_person.cfg)
    // ---------------------------------------------------------------------
    void LoadConfig(const std::string& path = "assets/config/third_person.cfg") {
        m_CfgFile = ThirdPersonConfigFile(path);
        m_Cfg = m_CfgFile.Load();
        m_CfgLoaded = true;
        m_CurrentFov = m_Cfg.FovBase;
        m_CurrentArmLength = m_Cfg.ArmLength;
    }

    // Call once per frame: applies edits made to the .cfg file while the game runs.
    void PollConfigReload(float deltaTime) {
        if (!m_CfgLoaded) return;
        ThirdPersonConfig fresh;
        if (m_CfgFile.PollChanged(deltaTime, fresh)) m_Cfg = fresh;
    }

    [[nodiscard]] const ThirdPersonConfig& GetConfig() const noexcept { return m_Cfg; }
    [[nodiscard]] ThirdPersonConfig& GetConfig() noexcept { return m_Cfg; }

    // Aim-down-sights style camera: shorter arm, tighter shoulder, narrower FOV
    void SetAiming(bool aiming) noexcept { m_Aiming = aiming; }
    [[nodiscard]] bool IsAiming() const noexcept { return m_Aiming; }
    [[nodiscard]] float GetAimBlend() const noexcept { return m_AimBlend; }
    void SwapShoulder() noexcept { m_ShoulderSide = -m_ShoulderSide; }
    void SetShoulderSide(float side) noexcept { m_ShoulderSide = (side < 0.0f) ? -1.0f : 1.0f; }
    [[nodiscard]] float GetShoulderSide() const noexcept { return m_ShoulderSide; }
    void SetBaseFov(float fovDeg) noexcept {
        m_Cfg.FovBase = std::clamp(fovDeg, 50.0f, 115.0f);
        m_CurrentFov = m_Cfg.FovBase;
    }
    [[nodiscard]] float GetBaseFov() const noexcept { return m_Cfg.FovBase; }
    void SetAimFovDelta(float deltaDeg) noexcept { m_AimFovDeltaOverride = std::clamp(deltaDeg, -45.0f, 0.0f); }
    void SetHeadBobScale(float s) noexcept { m_HeadBobScale = std::clamp(s, 0.0f, 2.0f); }
    [[nodiscard]] float GetHeadBobScale() const noexcept { return m_HeadBobScale; }
    void SetCameraShakeScale(float s) noexcept { m_CameraShakeScale = std::clamp(s, 0.0f, 2.0f); }
    [[nodiscard]] float GetCameraShakeScale() const noexcept { return m_CameraShakeScale; }
    void SetThirdPersonDistance(float dist) noexcept { m_Cfg.ArmLength = std::clamp(dist, 1.4f, 4.2f); }
    [[nodiscard]] float GetThirdPersonDistance() const noexcept { return m_Cfg.ArmLength; }
    [[nodiscard]] float GetCurrentArmLength() const noexcept { return m_CurrentArmLength; }
    [[nodiscard]] float GetCurrentFov() const noexcept { return m_CurrentFov; }
    void SetCutsceneFovOverride(bool active, float fovDeg = 48.0f) noexcept {
        m_CutsceneFovOverride = active;
        m_CutsceneFovDeg = std::clamp(fovDeg, 18.0f, 110.0f);
    }
    [[nodiscard]] bool IsCutsceneFovOverride() const noexcept { return m_CutsceneFovOverride; }
    // FOV the scene renderer should use: cutscene override -> dynamic gameplay FOV (both 1P & 3P!) -> editor default
    [[nodiscard]] float GetRenderFovDeg() const noexcept {
        if (m_CutsceneFovOverride) return m_CutsceneFovDeg;
        return (!m_FlyMode) ? m_CurrentFov : 55.0f;
    }

    // Smooth pivot follow, shoulder blend, aim blend, dynamic FOV and dual-stage collision-safe spring arm
    void UpdateCameraFeel(float dt, float headBob) {
        const float crouchTarget = (m_IsCrouching && !m_FlyMode) ? 1.0f : 0.0f;
        m_CrouchBlend += (crouchTarget - m_CrouchBlend) * std::min(dt * 10.5f, 1.0f);

        const float aimTarget = m_Aiming ? 1.0f : 0.0f;
        const float blendK = std::min(dt * m_Cfg.AimBlendSpeed, 1.0f);
        m_AimBlend += (aimTarget - m_AimBlend) * blendK;
        m_ShoulderBlend += (m_ShoulderSide - m_ShoulderBlend) * blendK;

        const float effectiveAimDelta = (m_AimFovDeltaOverride < -0.1f) ? m_AimFovDeltaOverride : m_Cfg.FovAimDelta;
        const float targetFov = std::clamp(
            m_Cfg.FovBase + (m_IsSprinting ? m_Cfg.FovSprintKick : 0.0f) + effectiveAimDelta * m_AimBlend,
            24.0f, 120.0f);
        m_CurrentFov += (targetFov - m_CurrentFov) * std::min(dt * m_Cfg.FovBlendSpeed, 1.0f);

        if (m_CutsceneCameraActive) {
            return;
        }

        const float crouchDrop = GetCrouchEyeDrop();

        // Exact critically-damped mass-spring landing cushion (smooth knee-compression camera dip & rebound)
        {
            const float sdt = std::clamp(dt, 0.0f, 0.05f);
            constexpr float kDipOmega = 13.5f;
            const float e = std::exp(-kDipOmega * sdt);
            const float j = m_LandingDipVel + kDipOmega * m_LandingDipPos;
            m_LandingDipPos = std::clamp((m_LandingDipPos + j * sdt) * e, -0.18f, 0.04f);
            m_LandingDipVel = (m_LandingDipVel - j * kDipOmega * sdt) * e;
            if (std::abs(m_LandingDipPos) < 1e-4f && std::abs(m_LandingDipVel) < 1e-4f) {
                m_LandingDipPos = 0.0f;
                m_LandingDipVel = 0.0f;
            }
        }

        if (!(m_ThirdPerson && !m_FlyMode)) {
            m_PivotValid = false;
            m_CameraEyePos = m_Position + Vec3(0.0f, headBob * m_HeadBobScale - crouchDrop + m_LandingDipPos * 1.10f, 0.0f);
            return;
        }

        // Camera lag: horizontal follows tightly, vertical softens upward takeoff & tightens on fast descent (UE5 SpringArm)
        if (!m_PivotValid || (m_Position - m_SmoothedPivot).Length() > 4.0f) {
            m_SmoothedPivot = m_Position;
            m_PivotValid = true;
        }
        const float fallBoost = (!m_IsGrounded && m_VelocityY < -1.5f)
            ? std::clamp((-m_VelocityY - 1.5f) * 0.55f, 0.0f, 5.5f)
            : 0.0f;
        const float kh = 1.0f - std::exp(-m_Cfg.PivotLagHorizontal * dt);
        const float kv = 1.0f - std::exp(-(m_Cfg.PivotLagVertical + fallBoost) * dt);
        m_SmoothedPivot.x += (m_Position.x - m_SmoothedPivot.x) * kh;
        m_SmoothedPivot.z += (m_Position.z - m_SmoothedPivot.z) * kh;
        m_SmoothedPivot.y += (m_Position.y - m_SmoothedPivot.y) * kv;

        Vec3 pivotOrigin = m_SmoothedPivot + m_WorldUp * (m_Cfg.ShoulderOffset.y - crouchDrop * 0.85f + m_LandingDipPos);

        // Stage 1: Anti-clip lateral shoulder check (prevents shoulder socket entering walls in tight corridors!)
        const float desiredShoulderX = (m_Cfg.ShoulderOffset.x + (m_Cfg.AimShoulderX - m_Cfg.ShoulderOffset.x) * m_AimBlend) * m_ShoulderBlend;
        float safeShoulderDist = std::abs(desiredShoulderX);
        if (safeShoulderDist > 0.01f) {
            Vec3 latDir = (desiredShoulderX >= 0.0f) ? m_Right : (m_Right * -1.0f);
            float minLatHit = safeShoulderDist + 0.16f;
            for (const auto& col : m_SceneColliders) {
                float hit = RaycastAABB(pivotOrigin, latDir, minLatHit, col);
                if (hit < minLatHit) minLatHit = hit;
            }
            if (m_SpringArmSweepFunc) {
                float hit = m_SpringArmSweepFunc(pivotOrigin, latDir, minLatHit, m_SpringArmSweepUserData);
                if (hit < minLatHit) minLatHit = hit;
            }
            safeShoulderDist = std::max(0.0f, std::min(safeShoulderDist, minLatHit - 0.16f));
        }
        const float signedSafeShoulder = (desiredShoulderX >= 0.0f) ? safeShoulderDist : -safeShoulderDist;
        Vec3 socketPos = pivotOrigin + m_Right * signedSafeShoulder;

        // Stage 2: Collision-safe backward spring-arm sweep against all walls, closed doors, exact meshes & ceilings
        const float desiredArm = m_Cfg.ArmLength + (m_Cfg.AimArmLength - m_Cfg.ArmLength) * m_AimBlend;
        Vec3 rayDir = (m_Front * -1.0f).Normalized();
        float minHitDist = desiredArm;
        for (const auto& col : m_SceneColliders) {
            float hit = RaycastAABB(socketPos, rayDir, minHitDist, col);
            if (hit < minHitDist) minHitDist = hit;
        }
        if (m_SpringArmSweepFunc) {
            float hit = m_SpringArmSweepFunc(socketPos, rayDir, minHitDist, m_SpringArmSweepUserData);
            if (hit < minHitDist) minHitDist = hit;
        }
        // Also check from center head origin to target eye to catch oblique wall corners cleanly
        {
            Vec3 proposedEye = socketPos + rayDir * minHitDist;
            Vec3 headToEye = proposedEye - pivotOrigin;
            float headToEyeLen = headToEye.Length();
            if (headToEyeLen > 0.05f) {
                Vec3 hDir = headToEye * (1.0f / headToEyeLen);
                float minCornerHit = headToEyeLen;
                for (const auto& col : m_SceneColliders) {
                    float hit = RaycastAABB(pivotOrigin, hDir, minCornerHit, col);
                    if (hit < minCornerHit) minCornerHit = hit;
                }
                if (m_SpringArmSweepFunc) {
                    float hit = m_SpringArmSweepFunc(pivotOrigin, hDir, minCornerHit, m_SpringArmSweepUserData);
                    if (hit < minCornerHit) minCornerHit = hit;
                }
                if (minCornerHit < headToEyeLen) {
                    float frac = std::clamp((minCornerHit - 0.18f) / headToEyeLen, 0.0f, 1.0f);
                    minHitDist = std::min(minHitDist, minHitDist * frac);
                }
            }
        }

        const float safeLength = std::max(minHitDist - m_Cfg.CollisionPadding, 0.15f);
        // Pull in instantaneously when obstructed so camera NEVER clips through walls; ease back out gently
        const float speed = (safeLength < m_CurrentArmLength) ? 45.0f : m_Cfg.ArmRecoverSpeed;
        m_CurrentArmLength += (safeLength - m_CurrentArmLength) * std::min(dt * speed, 1.0f);
        m_CameraEyePos = socketPos + rayDir * m_CurrentArmLength;
    }

    void ToggleViewMode() {
        m_ThirdPerson = !m_ThirdPerson;
        m_HeadBobOffset = 0.0f;
    }

    void SetThirdPerson(bool tp) noexcept {
        m_ThirdPerson = tp;
        m_HeadBobOffset = 0.0f;
        if (m_ThirdPerson) {
            m_FlyMode = false;
        }
    }

    void ToggleFlyMode() {
        SetFlyMode(!m_FlyMode);
    }

    void SetFlyMode(bool fly) noexcept {
        if (m_FlyMode != fly && !fly) {
            m_TeleportPending = true;
        }
        m_FlyMode = fly;
        m_VelocityY = 0.0f;
        m_MovementVelocity = {0.0f, 0.0f, 0.0f};
        m_CurrentSpeed = 0.0f;
        m_HeadBobOffset = 0.0f;
        if (m_FlyMode) {
            m_Position = m_CameraEyePos;
            m_ThirdPerson = false;
            m_IsCrouching = false;
            m_CrouchBlend = 0.0f;
            m_InputFrozen = false;
            m_CutsceneCameraActive = false;
            m_CutsceneFovOverride = false;
        }
    }

    void SetPosition(const Vec3& pos) noexcept {
        m_Position = pos;
        m_CameraEyePos = pos;
        m_VelocityY = 0.0f;
        m_TeleportPending = true;
    }

    void SetPlayerFeetPosition(const Vec3& feetPos) noexcept {
        m_Position = {feetPos.x, feetPos.y + m_Cfg.EyeHeight, feetPos.z};
        m_CameraEyePos = m_Position;
        m_VelocityY = 0.0f;
        m_TeleportPending = true;
    }

    [[nodiscard]] bool ConsumeTeleportPending() noexcept {
        bool p = m_TeleportPending;
        m_TeleportPending = false;
        return p;
    }

    [[nodiscard]] Vec3 ConsumePendingImpulse() noexcept {
        Vec3 imp = m_PendingImpulse;
        m_PendingImpulse = {0.0f, 0.0f, 0.0f};
        return imp;
    }

    void SetRotation(float yaw, float pitch) noexcept {
        m_Yaw = yaw;
        m_Pitch = std::clamp(pitch, -89.0f, 89.0f);
        UpdateCameraVectors();
    }

    void ApplyKnockback(const Vec3& impulse) noexcept {
        m_Position = m_Position + impulse;
        m_PendingImpulse = m_PendingImpulse + impulse * 3.0f;
    }

    void AddPlayerImpulse(const Vec3& velocityImpulse) noexcept {
        m_PendingImpulse = m_PendingImpulse + velocityImpulse;
    }

    void Jump() {
        if (!m_FlyMode && m_IsGrounded) {
            m_VelocityY = m_Cfg.JumpForce;
            m_IsGrounded = false;
        }
    }

    void SetGrounded(bool grounded) noexcept { m_IsGrounded = grounded; }

    // Jolt Physics Driven Character Controller Update (AAA Spring-Arm & Kinematics)
    void UpdateThirdPersonFromPhysics(const Vec3& newFeetPos, const Vec3& physicsVelocity, bool isGrounded, bool isSprinting, float deltaTime) {
        m_Position = {newFeetPos.x, newFeetPos.y + m_Cfg.EyeHeight, newFeetPos.z};
        m_IsGrounded = isGrounded;
        m_MovementVelocity = physicsVelocity;
        m_VelocityY = physicsVelocity.y;

        const float horizSpeed = std::sqrt(physicsVelocity.x * physicsVelocity.x + physicsVelocity.z * physicsVelocity.z);
        const bool actuallyMoving = horizSpeed > 0.05f;
        m_IsMoving = actuallyMoving;
        m_IsSprinting = isSprinting && actuallyMoving;
        m_CurrentSpeed = horizSpeed;
        if (actuallyMoving) {
            m_MoveDirection = Vec3(physicsVelocity.x / horizSpeed, 0.0f, physicsVelocity.z / horizSpeed);
        } else {
            m_MoveDirection = {0.0f, 0.0f, 0.0f};
        }

        // Subtle first-person head bobbing when walking/crouching on the ground
        if (!m_ThirdPerson && isGrounded && actuallyMoving && !m_CutsceneCameraActive) {
            float bobRate = m_IsSprinting ? 12.5f : (m_IsCrouching ? 6.2f : 8.8f);
            float bobAmp  = m_IsSprinting ? 0.040f : (m_IsCrouching ? 0.014f : 0.024f);
            m_HeadBobTimer += deltaTime * bobRate;
            m_HeadBobOffset = std::sin(m_HeadBobTimer) * bobAmp;
        } else {
            m_HeadBobOffset *= std::max(0.0f, 1.0f - deltaTime * 10.0f);
        }

        UpdateCameraFeel(deltaTime, m_ThirdPerson ? 0.0f : m_HeadBobOffset);

        // Update Cinematic Trauma-based Screen Shake (thunder, padlock smash, jumpscare)
        if (m_Trauma > 0.001f) {
            m_ShakeTimer += deltaTime * m_Cfg.ShakeFrequency;
            float shake = m_Trauma * m_Trauma;
            float yawOff = std::sin(m_ShakeTimer * 1.15f) * shake * m_Cfg.ShakeMaxYaw;
            float pitchOff = std::cos(m_ShakeTimer * 1.55f) * shake * m_Cfg.ShakeMaxPitch;
            m_ShakeOffset = m_Right * yawOff + m_Up * pitchOff;
            m_Trauma = std::max(0.0f, m_Trauma - deltaTime * m_Cfg.ShakeDecay);
        } else {
            m_ShakeOffset = {0.0f, 0.0f, 0.0f};
            m_Trauma = 0.0f;
        }
    }

    // Kinematic Player Update with Gravity, Jumping, and Wall-Sliding Collision (Industry Standard)
    void Update(float forwardInput, float rightInput, bool isSprinting, bool flyUp, bool flyDown, float deltaTime, bool isSlowDown = false) {
        if (m_FlyMode) {
            // Free 6-DOF Spectator Flight
            // Dynamic Speed Scaling: Base 8.0 m/s, Shift = Boost (2.5x), Ctrl = Precision Creep (0.25x)
            float baseSpeed = 8.0f;
            float modifier = isSprinting ? 2.5f : (isSlowDown ? 0.25f : 1.0f);
            float vel = baseSpeed * modifier * deltaTime;

            if (forwardInput > 0.0f) m_Position = m_Position + m_Front * vel;
            if (forwardInput < 0.0f) m_Position = m_Position - m_Front * vel;
            if (rightInput > 0.0f)   m_Position = m_Position + m_Right * vel;
            if (rightInput < 0.0f)   m_Position = m_Position - m_Right * vel;
            if (flyUp)               m_Position.y += vel;
            if (flyDown)             m_Position.y -= vel;
            m_CameraEyePos = m_Position;
            m_HeadBobOffset = 0.0f;
            m_IsMoving = (forwardInput != 0.0f || rightInput != 0.0f || flyUp || flyDown);
            m_IsSprinting = isSprinting;
            m_MovementVelocity = {0.0f, 0.0f, 0.0f};
            m_CurrentSpeed = 0.0f;
            return;
        }

        // ---------------------------------------------------------------------
        // WALK MODE (PHYSICS, m_Cfg.Gravity & AABB COLLISION)
        // ---------------------------------------------------------------------
        float speed = isSprinting ? m_Cfg.SprintSpeed : (isSlowDown ? (m_Cfg.WalkSpeed * m_Cfg.CrouchFactor) : m_Cfg.WalkSpeed);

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
        m_MovementVelocity = moveDir * speed;

        // 1. Horizontal Movement & Step-Up Wall-Sliding Collision Resolution
        const float startX = m_Position.x;
        const float startZ = m_Position.z;
        float currentFeetY = m_Position.y - m_Cfg.EyeHeight;

        // Move along X with Step-Up Kinematic Smoothing
        Vec3 newPosX = m_Position;
        newPosX.x += horizontalVelocity.x;
        float targetFloorX = GetGroundElevation(newPosX.x, newPosX.z, currentFeetY);
        float stepDiffX = targetFloorX - currentFeetY;

        if (stepDiffX > 0.001f && stepDiffX <= 0.38f && m_IsGrounded) {
            newPosX.y = targetFloorX + m_Cfg.EyeHeight;
            if (!CheckCollision(newPosX)) {
                m_Position = newPosX;
            }
        } else if (!CheckCollision(newPosX)) {
            m_Position.x = newPosX.x;
        }

        // Move along Z with Step-Up Kinematic Smoothing
        Vec3 newPosZ = m_Position;
        newPosZ.z += horizontalVelocity.z;
        float currentFeetZ = m_Position.y - m_Cfg.EyeHeight;
        float targetFloorZ = GetGroundElevation(newPosZ.x, newPosZ.z, currentFeetZ);
        float stepDiffZ = targetFloorZ - currentFeetZ;

        if (stepDiffZ > 0.001f && stepDiffZ <= 0.38f && m_IsGrounded) {
            newPosZ.y = targetFloorZ + m_Cfg.EyeHeight;
            if (!CheckCollision(newPosZ)) {
                m_Position = newPosZ;
            }
        } else if (!CheckCollision(newPosZ)) {
            m_Position.z = newPosZ.z;
        }

        // Base gait state on movement that survived collision resolution.
        // This prevents the character from walking in place while pressed into a wall.
        const float actualDeltaX = m_Position.x - startX;
        const float actualDeltaZ = m_Position.z - startZ;
        const float actualDistance = std::sqrt(actualDeltaX * actualDeltaX + actualDeltaZ * actualDeltaZ);
        const float actualSpeed = (deltaTime > 1e-6f) ? (actualDistance / deltaTime) : 0.0f;
        const bool actuallyMoving = actualSpeed > 0.05f;
        Vec3 actualMoveDirection = actuallyMoving
            ? Vec3(actualDeltaX / actualDistance, 0.0f, actualDeltaZ / actualDistance)
            : Vec3(0.0f, 0.0f, 0.0f);
        m_MovementVelocity = actualMoveDirection * actualSpeed;

        // 2. Vertical Physics & Gravity (UE5 apex hang + weighted fall curve)
        const bool wasGroundedKin = m_IsGrounded;
        const float prevVelYKin = m_VelocityY;
        float gravScale = 1.0f;
        if (!m_IsGrounded) {
            if (std::abs(m_VelocityY) < 1.35f) gravScale = m_Cfg.ApexGravityScale;
            else if (m_VelocityY < -0.25f)     gravScale = m_Cfg.FallingGravityScale;
        }
        m_VelocityY = std::max(m_VelocityY + m_Cfg.Gravity * gravScale * deltaTime, -24.0f);
        m_Position.y += m_VelocityY * deltaTime;

        // 3. Multi-Level Dynamic Ground Clamping (Ground, Steps, Stairs & Balcony)
        float floorY = GetGroundElevation(m_Position.x, m_Position.z, m_Position.y - m_Cfg.EyeHeight);
        float standingEyeY = floorY + m_Cfg.EyeHeight;

        float absX = std::abs(m_Position.x);
        float absZ = std::abs(m_Position.z);
        bool overPlayArea = (absX <= 500.0f && absZ <= 500.0f); // Wide open world boundary to eliminate accidental falls & resets

        if (overPlayArea && m_Position.y <= standingEyeY) {
            m_Position.y = standingEyeY;
            if (!wasGroundedKin && prevVelYKin < -0.5f) {
                TriggerLandingDip(-prevVelYKin);
            }
            m_VelocityY = 0.0f;
            m_IsGrounded = true;
        } else if (!overPlayArea) {
            m_IsGrounded = false;
        }

        // 4. Void Fall Respawn (Only if player truly falls into deep infinite void abyss)
        if (m_Position.y < -120.0f) {
            m_Position = {0.0f, standingEyeY + 0.2f, 5.5f};
            m_VelocityY = 0.0f;
            m_IsGrounded = true;
        }

        // 5. Subtle Head Bobbing when walking on the ground
        if (m_IsGrounded && actuallyMoving) {
            m_HeadBobTimer += deltaTime * (isSprinting ? 14.0f : 10.0f);
            m_HeadBobOffset = std::sin(m_HeadBobTimer) * (isSprinting ? 0.045f : 0.025f);
        } else {
            m_HeadBobTimer = 0.0f;
            m_HeadBobOffset *= 0.85f; // Smooth return
        }

        m_IsMoving = actuallyMoving;
        m_IsSprinting = isSprinting && actuallyMoving;
        m_CurrentSpeed = actualSpeed;
        m_MoveDirection = actualMoveDirection;

        UpdateCameraFeel(deltaTime, m_HeadBobOffset);

        // Update Cinematic Trauma-based Screen Shake
        if (m_Trauma > 0.001f) {
            m_ShakeTimer += deltaTime * m_Cfg.ShakeFrequency;
            float shake = m_Trauma * m_Trauma; // Quadratic trauma curve
            float yawOff = std::sin(m_ShakeTimer * 1.15f) * shake * m_Cfg.ShakeMaxYaw;
            float pitchOff = std::cos(m_ShakeTimer * 1.55f) * shake * m_Cfg.ShakeMaxPitch;
            m_ShakeOffset = m_Right * yawOff + m_Up * pitchOff;
            m_Trauma = std::max(0.0f, m_Trauma - deltaTime * m_Cfg.ShakeDecay);
        } else {
            m_ShakeOffset = {0.0f, 0.0f, 0.0f};
            m_Trauma = 0.0f;
        }
    }

    bool m_InvertY = false;

    void ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch = true) {
        xoffset *= m_Cfg.MouseSensitivity;
        yoffset *= (m_InvertY ? -m_Cfg.MouseSensitivity : m_Cfg.MouseSensitivity);

        m_Yaw += xoffset;
        m_Pitch += yoffset;

        if (constrainPitch) {
            if (m_Pitch > m_Cfg.PitchMax) m_Pitch = m_Cfg.PitchMax;
            if (m_Pitch < m_Cfg.PitchMin) m_Pitch = m_Cfg.PitchMin;
        }

        UpdateCameraVectors();
    }

    [[nodiscard]] float GetSensitivity() const noexcept { return m_Cfg.MouseSensitivity; }
    void SetSensitivity(float s) noexcept { m_Cfg.MouseSensitivity = s; }
    [[nodiscard]] bool GetInvertY() const noexcept { return m_InvertY; }
    void SetInvertY(bool inv) noexcept { m_InvertY = inv; }
    [[nodiscard]] float GetFOV() const noexcept { return m_CutsceneFovOverride ? m_CutsceneFovDeg : m_CurrentFov; }
    void SetPositionAndOrientation(const Vec3& pos, float yaw, float pitch) noexcept {
        m_CameraEyePos = pos;
        m_Yaw = yaw;
        m_Pitch = std::clamp(pitch, -89.0f, 89.0f);
        UpdateCameraVectors();
    }

    void ApplyRecoilKick(float pitchKick, float yawKick) noexcept {
        m_Pitch = std::clamp(m_Pitch + pitchKick, -89.0f, 89.0f);
        m_Yaw += yawKick;
        UpdateCameraVectors();
    }
};

} // namespace Hela
