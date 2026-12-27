#pragma once

#include "../Math/HelaMath.h"
#include "AnimationSystem.h"
#include "../Renderer/Model.h"
#include <vector>
#include <cmath>

namespace Hela {

// =============================================================================
// Pose Warping (Unreal 5.3+ / TLOU2 style)
// Adjusts animation root position/rotation to hit targets precisely
// Critical for climbing, vaulting, and interaction animations
// =============================================================================

struct PoseWarpTarget {
    Vec3 TargetPosition = {0.0f, 0.0f, 0.0f};
    Vec3 TargetDirection = {0.0f, 0.0f, -1.0f}; // Facing direction at target
    float Weight = 1.0f;
    bool Enabled = false;
};

enum class WarpMode {
    None = 0,
    Translation,     // Adjust root position only
    Rotation,        // Adjust root rotation only
    Full,            // Adjust both position and rotation
    Scale,           // Scale animation to fit target distance
};

class PoseWarper {
private:
    PoseWarpTarget m_Target;
    WarpMode m_Mode = WarpMode::None;
    float m_WarpWeight = 0.0f;
    float m_WarpWeightTarget = 0.0f;
    float m_WarpSpeed = 8.0f; // How fast warp weight ramps up

    // Original animation root transform (before warping)
    Vec3 m_OriginalRootPos = {0.0f, 0.0f, 0.0f};
    Quat m_OriginalRootRot = Quat::Identity();
    Vec3 m_OriginalRootScale = {1.0f, 1.0f, 1.0f};

    // Warped root transform
    Vec3 m_WarpedRootPos = {0.0f, 0.0f, 0.0f};
    Quat m_WarpedRootRot = Quat::Identity();
    Vec3 m_WarpedRootScale = {1.0f, 1.0f, 1.0f};

    // Distance-based warping limits
    float m_MaxTranslationWarp = 0.5f;  // Max meters to warp position
    float m_MaxRotationWarp = 45.0f;    // Max degrees to warp rotation
    float m_MinWarpDistance = 0.05f;    // Don't warp if within this distance

public:
    PoseWarper() = default;

    // Set the target for warping
    void SetTarget(const PoseWarpTarget& target) noexcept {
        m_Target = target;
        m_WarpWeightTarget = target.Enabled ? target.Weight : 0.0f;
    }

    // Clear the warp target
    void ClearTarget() noexcept {
        m_Target.Enabled = false;
        m_WarpWeightTarget = 0.0f;
    }

    // Set warp mode
    void SetMode(WarpMode mode) noexcept { m_Mode = mode; }
    [[nodiscard]] WarpMode GetMode() const noexcept { return m_Mode; }

    // Set warp limits
    void SetMaxTranslationWarp(float meters) noexcept { m_MaxTranslationWarp = meters; }
    void SetMaxRotationWarp(float degrees) noexcept { m_MaxRotationWarp = degrees; }

    // Capture original root transform before warping
    void CaptureOriginalRoot(const Vec3& pos, const Quat& rot, const Vec3& scale) noexcept {
        m_OriginalRootPos = pos;
        m_OriginalRootRot = rot;
        m_OriginalRootScale = scale;
        m_WarpedRootPos = pos;
        m_WarpedRootRot = rot;
        m_WarpedRootScale = scale;
    }

    // Update warp weight (smooth ramp up/down)
    void Update(float deltaTime) noexcept {
        const float speed = m_WarpWeightTarget > m_WarpWeight ? m_WarpSpeed : m_WarpSpeed * 2.0f;
        const float diff = m_WarpWeightTarget - m_WarpWeight;
        m_WarpWeight += diff * (1.0f - std::exp(-speed * deltaTime));
        m_WarpWeight = std::clamp(m_WarpWeight, 0.0f, 1.0f);

        if (m_WarpWeight < 1e-4f || !m_Target.Enabled || m_Mode == WarpMode::None) {
            // Blend back to original
            m_WarpedRootPos = Vec3::Lerp(m_WarpedRootPos, m_OriginalRootPos, 1.0f - m_WarpWeight);
            m_WarpedRootRot = Quat::Slerp(m_WarpedRootRot, m_OriginalRootRot, 1.0f - m_WarpWeight);
            return;
        }

        // Compute desired warp
        Vec3 desiredPos = m_OriginalRootPos;
        Quat desiredRot = m_OriginalRootRot;

        if (m_Mode == WarpMode::Translation || m_Mode == WarpMode::Full || m_Mode == WarpMode::Scale) {
            // Warp position toward target
            Vec3 toTarget = m_Target.TargetPosition - m_OriginalRootPos;
            float dist = toTarget.Length();
            if (dist > m_MinWarpDistance) {
                Vec3 warpDir = toTarget.Normalized();
                float warpAmount = std::min(dist, m_MaxTranslationWarp);
                desiredPos = m_OriginalRootPos + warpDir * (warpAmount * m_WarpWeight * m_Target.Weight);
            }
        }

        if (m_Mode == WarpMode::Rotation || m_Mode == WarpMode::Full) {
            // Warp rotation toward target direction
            float targetYaw = std::atan2(-m_Target.TargetDirection.x, -m_Target.TargetDirection.z);
            float originalYaw = std::atan2(-m_OriginalRootRot.z, m_OriginalRootRot.w); // approximate
            // Use proper quaternion slerp toward target
            Quat targetRot = Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, targetYaw);
            float maxRotRad = ToRadians(m_MaxRotationWarp);
            // Clamp rotation difference
            float dot = Quat::Dot(m_OriginalRootRot, targetRot);
            if (dot < 0.0f) { targetRot = {-targetRot.x, -targetRot.y, -targetRot.z, -targetRot.w}; dot = -dot; }
            float angle = std::acos(std::clamp(dot, -1.0f, 1.0f));
            if (angle > maxRotRad) {
                float t = maxRotRad / std::max(angle, 1e-6f);
                targetRot = Quat::Slerp(m_OriginalRootRot, targetRot, t);
            }
            desiredRot = Quat::Slerp(m_OriginalRootRot, targetRot, m_WarpWeight * m_Target.Weight);
        }

        if (m_Mode == WarpMode::Scale) {
            // Scale animation to fit target distance
            Vec3 toTarget = m_Target.TargetPosition - m_OriginalRootPos;
            float dist = toTarget.Length();
            if (dist > m_MinWarpDistance) {
                float scale = std::clamp(dist / std::max(m_OriginalRootPos.Length(), 0.1f), 0.5f, 2.0f);
                m_WarpedRootScale = m_OriginalRootScale * (1.0f + (scale - 1.0f) * m_WarpWeight * m_Target.Weight);
            }
        }

        // Smooth blend to desired
        m_WarpedRootPos = Vec3::Lerp(m_WarpedRootPos, desiredPos, 1.0f - std::exp(-m_WarpSpeed * deltaTime));
        m_WarpedRootRot = Quat::Slerp(m_WarpedRootRot, desiredRot, 1.0f - std::exp(-m_WarpSpeed * deltaTime));
    }

    // Get warped root transform
    [[nodiscard]] const Vec3& GetWarpedPosition() const noexcept { return m_WarpedRootPos; }
    [[nodiscard]] const Quat& GetWarpedRotation() const noexcept { return m_WarpedRootRot; }
    [[nodiscard]] const Vec3& GetWarpedScale() const noexcept { return m_WarpedRootScale; }
    [[nodiscard]] float GetWarpWeight() const noexcept { return m_WarpWeight; }
    [[nodiscard]] bool IsActive() const noexcept { return m_WarpWeight > 1e-4f; }

    // Apply warp to a pose (adjusts root bone position/rotation)
    void ApplyToPose(AnimPose& pose, int rootBoneIdx, float weight) const noexcept {
        if (!pose.Valid() || rootBoneIdx < 0 || weight <= 1e-4f) return;
        const float w = std::clamp(weight * m_WarpWeight, 0.0f, 1.0f);
        if (w <= 1e-4f) return;

        Vec3 curPos = Model::GetPoseNodeTranslation(pose, rootBoneIdx);
        Quat curRot = Model::GetPoseNodeRotation(pose, rootBoneIdx);

        Vec3 newPos = Vec3::Lerp(curPos, m_WarpedRootPos, w);
        Quat newRot = Quat::Slerp(curRot, m_WarpedRootRot, w);

        Model::SetPoseNodeTranslation(pose, rootBoneIdx, newPos);
        Model::SetPoseNodeRotation(pose, rootBoneIdx, newRot);
    }
};

} // namespace Hela