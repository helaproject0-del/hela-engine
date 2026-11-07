#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <algorithm>
#include "../Math/HelaMath.h"
#include "AnimationSystem.h"
#include "MotoricaSystem.h"

namespace Hela {

class PhysicsEngine;

// =============================================================================
// Trajectory & Future Kinematics
// =============================================================================
struct TrajectoryPoint {
    Vec2 Position = {0.0f, 0.0f};  // Character local-space 2D offset (X=right, Y=forward)
    Vec2 Direction = {0.0f, 1.0f}; // Facing direction unit vector (X=right, Y=forward)
    float Speed = 0.0f;            // Scalar speed at this horizon
};

struct MotionTrajectory {
    // 3 Future sample horizons: +0.2s, +0.5s, +1.0s
    TrajectoryPoint Future[3];
    // 2 Past history horizons: -0.2s, -0.4s
    TrajectoryPoint History[2];
};

struct TrajectoryPrediction {
    std::vector<Vec3> LocalPos; // Character local space (X=right, Z=forward)
    std::vector<Vec3> LocalDir; // Character local facing direction unit vectors
};

// Simulates a critically-damped velocity & facing response forward in time
inline TrajectoryPrediction PredictTrajectory(const Vec3& currentVel, float currentYaw,
                                             const Vec3& desiredVel, float desiredYaw,
                                             const std::vector<float>& times,
                                             float velResponse = 5.5f, float turnResponse = 6.5f) {
    TrajectoryPrediction out;
    Vec3 p = {0.0f, 0.0f, 0.0f};
    Vec3 v = currentVel;
    float y = currentYaw;
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;
    size_t k = 0;
    float maxT = times.empty() ? 0.0f : times.back();

    while (k < times.size() && t <= maxT + dt) {
        if (t + dt * 0.5f >= times[k]) {
            out.LocalPos.push_back(RotateY(p, -currentYaw));
            out.LocalDir.push_back(YawForward(WrapAngle(y - currentYaw)));
            k++;
            continue;
        }
        float av = 1.0f - std::exp(-velResponse * dt);
        float ay = 1.0f - std::exp(-turnResponse * dt);
        v += (desiredVel - v) * av;
        p += v * dt;
        y += WrapAngle(desiredYaw - y) * ay;
        t += dt;
    }
    while (out.LocalPos.size() < times.size()) {
        out.LocalPos.push_back(RotateY(p, -currentYaw));
        out.LocalDir.push_back(YawForward(WrapAngle(y - currentYaw)));
    }
    return out;
}

// =============================================================================
// Pose Feature Vector for Distance Metric Comparison
// =============================================================================
struct MotionPoseFeature {
    Vec3 LeftFootPos = {0.0f, 0.0f, 0.0f};
    Vec3 LeftFootVel = {0.0f, 0.0f, 0.0f};
    Vec3 RightFootPos = {0.0f, 0.0f, 0.0f};
    Vec3 RightFootVel = {0.0f, 0.0f, 0.0f};
    Vec3 LeftKneePos = {0.0f, 0.0f, 0.0f};
    Vec3 RightKneePos = {0.0f, 0.0f, 0.0f};
    Vec3 PelvisVel = {0.0f, 0.0f, 0.0f};
    float PelvisAngVel = 0.0f;
    bool LeftFootPlanted = false;
    bool RightFootPlanted = false;
};

// =============================================================================
// Discrete Sample Frame in the Motion Database
// =============================================================================
struct MotionSample {
    int SampleIndex = 0;
    int ClipIndex = 0;
    std::string ClipName;
    float Time = 0.0f;
    MotionTrajectory Trajectory;
    MotionPoseFeature Pose;
    float RootLinearSpeed = 0.0f;
    float RootAngularSpeed = 0.0f;
    int GaitPhase = 0; // 0=Left Stance, 1=Right Swing, 2=Right Stance, 3=Left Swing
};

// =============================================================================
// Two-Bone Analytic IK Solver (Anti-Foot-Slide & Knee/Elbow Flexion)
// =============================================================================
struct TwoBoneIKSolver {
    // Law-of-Cosines Triangle Solver (rootPos to targetPos with poleVector)
    static bool Solve(const Vec3& rootPos, const Vec3& targetPos, const Vec3& poleVector,
                      float length1, float length2,
                      Vec3& outMidPos, Quat& outRootRot, Quat& outMidRot);

    // Analytic World-Space Two-Bone IK with Pole Vector Normalization (Ember/AAA standard)
    static bool Solve(const Vec3& root, const Vec3& mid, const Vec3& end, const Vec3& target,
                      const Vec3& poleHint, Vec3& outMid, Vec3& outEnd);

    // Solves bone rotation adjustments for a standard two-bone limb
    static bool SolveRotations(const Vec3& root, const Vec3& mid, const Vec3& end,
                               const Vec3& target, const Vec3& poleHint,
                               Quat& outUpperRotOffset, Quat& outLowerRotOffset);
};

// =============================================================================
// Masked Layer Blending (Upper-Body Aim/Combat Overlay)
// =============================================================================
inline void BlendMasked(Skeleton& baseSkeleton, const Skeleton& layerSkeleton,
                        const std::vector<float>& mask, float weight) {
    size_t count = std::min(baseSkeleton.Bones.size(), layerSkeleton.Bones.size());
    for (size_t i = 0; i < count; ++i) {
        float m = (i < mask.size() ? mask[i] : 0.0f) * weight;
        if (m <= 0.0001f) continue;
        baseSkeleton.Bones[i].LocalTranslation = Vec3::Lerp(baseSkeleton.Bones[i].LocalTranslation, layerSkeleton.Bones[i].LocalTranslation, m);
        baseSkeleton.Bones[i].LocalRotation = Quat::Slerp(baseSkeleton.Bones[i].LocalRotation, layerSkeleton.Bones[i].LocalRotation, m);
        baseSkeleton.Bones[i].LocalScale = Vec3::Lerp(baseSkeleton.Bones[i].LocalScale, layerSkeleton.Bones[i].LocalScale, m);
        baseSkeleton.Bones[i].LocalTransform = Mat4::Translation(baseSkeleton.Bones[i].LocalTranslation) *
                                              baseSkeleton.Bones[i].LocalRotation.ToMat4() *
                                              Mat4::Scale(baseSkeleton.Bones[i].LocalScale);
    }
}

// Generates an upper-body mask (0.0 for hips/legs, 1.0 for spine/chest/arms/head)
inline std::vector<float> CreateHumanoidUpperBodyMask(const Skeleton& skeleton) {
    std::vector<float> mask(skeleton.Bones.size(), 0.0f);
    for (size_t i = 0; i < skeleton.Bones.size(); ++i) {
        const std::string& name = skeleton.Bones[i].Name;
        if (name == "Spine" || name == "Chest" || name == "Neck" || name == "Head" ||
            name == "Clavicle_L" || name == "UpperArm_L" || name == "LowerArm_L" || name == "Hand_L" ||
            name == "Clavicle_R" || name == "UpperArm_R" || name == "LowerArm_R" || name == "Hand_R") {
            mask[i] = 1.0f;
        }
    }
    return mask;
}

// =============================================================================
// Inertialization Blend State (True Spring-Damper with Angular Momentum)
// =============================================================================
struct BoneInertialState {
    Vec3 PosOffset = {0.0f, 0.0f, 0.0f};
    Vec3 VelOffset = {0.0f, 0.0f, 0.0f};
    Vec3 RotVecOffset = {0.0f, 0.0f, 0.0f};
    Vec3 AngVelOffset = {0.0f, 0.0f, 0.0f};
};

class Inertializer {
private:
    std::vector<BoneInertialState> m_BoneStates;
    float m_HalfLife = 0.12f;      // Halflife in seconds for exponential spring decay
    float m_BlendDuration = 0.18f; // Backward compatibility fallback timer
    float m_BlendTimer = 0.0f;
    bool m_IsActive = false;

    static void SpringDecay(Vec3& x, Vec3& v, float y, float eq, float dt) {
        auto one = [&](float& xs, float& vs) {
            float j0 = xs;
            float j1 = vs + j0 * y;
            xs = (j0 + j1 * dt) * eq;
            vs = eq * (vs - j1 * y * dt);
        };
        one(x.x, v.x);
        one(x.y, v.y);
        one(x.z, v.z);
    }

public:
    void Reset() {
        m_BoneStates.clear();
        m_IsActive = false;
        m_BlendTimer = 0.0f;
    }

    // AAA True Spring Inertialization Transition (Positions, Rotations, Velocities & Angular Momentum)
    void TriggerTransition(const Skeleton& oldPose, const Skeleton& newPose,
                           const std::vector<Vec3>& oldVelP, const std::vector<Vec3>& newVelP,
                           const std::vector<Vec3>& oldVelR, const std::vector<Vec3>& newVelR,
                           float halfLife = 0.12f);

    // Overload for backward compatibility
    void TriggerTransition(const Skeleton& oldPose, const Skeleton& newPose,
                           const std::vector<Vec3>& oldVelocities, const std::vector<Vec3>& newVelocities,
                           float duration = 0.18f);

    void Evaluate(Skeleton& targetSkeleton, float deltaTime);

    [[nodiscard]] bool IsActive() const noexcept { return m_IsActive; }
    [[nodiscard]] float GetBlendProgress() const noexcept {
        return m_BlendDuration > 0.001f ? std::clamp(m_BlendTimer / m_BlendDuration, 0.0f, 1.0f) : 1.0f;
    }
    [[nodiscard]] float GetHalfLife() const noexcept { return m_HalfLife; }
    void SetHalfLife(float hl) noexcept { m_HalfLife = std::max(hl, 0.01f); }
};

// =============================================================================
// Motion Matching Database Configuration & Search Engine
// =============================================================================
struct MMConfig {
    int RootJoint = 0;
    int HipJoint = 1;
    int LeftFoot = 15;
    int RightFoot = 18;
    float SampleRate = 30.0f;
    std::vector<float> TrajTimes = {0.20f, 0.50f, 1.00f};

    // Feature Weights
    float WeightFootPos = 0.75f;
    float WeightFootVel = 0.50f;
    float WeightHipVel = 0.50f;
    float WeightTrajPos = 2.50f;
    float WeightTrajDir = 1.50f;
    float WeightContinuityPenalty = 0.35f;

    // Search & Blending parameters
    float SearchInterval = 0.10f;   // 100ms
    float TransitionMargin = 0.10f; // New match must beat current continuation cost by this much
    float IgnoreRangeSec = 0.25f;   // Don't jump to frames this close in the same clip
    float InertHalflife = 0.12f;    // Blend halflife (s)
    int BlockSize = 16;             // Frames per bounding-box block for AABB early-out pruning
};

class MotionDatabase {
private:
    MMConfig m_Config;
    std::vector<MotionSample> m_Samples;
    std::vector<std::shared_ptr<AnimationClip>> m_Clips;
    Skeleton m_ReferenceSkeleton;

    int m_FeatureDim = 27;
    std::vector<float> m_Features;    // Normalized & weighted features (samples * dim)
    std::vector<float> m_Mean;        // Group-wise z-score normalization mean
    std::vector<float> m_Scale;       // Group-wise z-score normalization scale (std dev)
    std::vector<float> m_Weights;     // Dimension weights
    std::vector<std::vector<Vec3>> m_VelP; // Per-sample linear velocities for inertialization
    std::vector<std::vector<Vec3>> m_VelR; // Per-sample angular velocities for inertialization

    // AABB Block-pruned bounding boxes
    std::vector<float> m_Bmin;
    std::vector<float> m_Bmax;
    size_t m_ExternalSampleCount = 0;

public:
    MotionDatabase() = default;

    void BuildStandardLocomotionLibrary(Skeleton& skeleton);
    void AddSample(const MotionSample& sample) { m_Samples.push_back(sample); }
    void SetExternalSampleCount(size_t count) noexcept { m_ExternalSampleCount = count; }

    [[nodiscard]] const std::vector<MotionSample>& GetSamples() const noexcept { return m_Samples; }
    [[nodiscard]] size_t GetSampleCount() const noexcept { return m_ExternalSampleCount > 0 ? m_ExternalSampleCount : m_Samples.size(); }
    [[nodiscard]] const std::vector<std::shared_ptr<AnimationClip>>& GetClips() const noexcept { return m_Clips; }
    [[nodiscard]] AnimationClip* GetClip(size_t index) {
        return index < m_Clips.size() ? m_Clips[index].get() : nullptr;
    }

    [[nodiscard]] const std::vector<Vec3>& GetVelP(size_t frame) const {
        static const std::vector<Vec3> empty;
        return frame < m_VelP.size() ? m_VelP[frame] : empty;
    }
    [[nodiscard]] const std::vector<Vec3>& GetVelR(size_t frame) const {
        static const std::vector<Vec3> empty;
        return frame < m_VelR.size() ? m_VelR[frame] : empty;
    }

    // KD-Tree / AABB Block-Pruned Nearest-Neighbour Search
    int SearchBestMatch(const MotionTrajectory& desiredTrajectory, const MotionPoseFeature& currentPose,
                        int currentClipIndex, float currentTime, float& outCost, float& outTrajCost, float& outPoseCost) const;

    // Weight and Configuration accessors
    [[nodiscard]] const MMConfig& GetConfig() const noexcept { return m_Config; }
    MMConfig& GetConfig() noexcept { return m_Config; }

    float& GetWeightTrajPos() noexcept { return m_Config.WeightTrajPos; }
    float& GetWeightTrajDir() noexcept { return m_Config.WeightTrajDir; }
    float& GetWeightFootPos() noexcept { return m_Config.WeightFootPos; }
    float& GetWeightFootVel() noexcept { return m_Config.WeightFootVel; }
    float& GetWeightContinuity() noexcept { return m_Config.WeightContinuityPenalty; }
};

// =============================================================================
// Trajectory Generator (Simulates Future Desired Path & Heading)
// =============================================================================
class TrajectoryGenerator {
private:
    Vec3 m_CurrentWorldPos = {0.0f, 0.0f, 0.0f};
    Vec3 m_CurrentWorldVelocity = {0.0f, 0.0f, 0.0f};
    float m_CurrentFacingYaw = 0.0f;
    float m_TargetFacingYaw = 0.0f;

    // Spring-damper responsiveness
    float m_Responsiveness = 12.0f;
    float m_Deceleration = 10.0f;

    MotionTrajectory m_Trajectory;

public:
    TrajectoryGenerator() = default;

    void Update(float deltaTime, const Vec3& worldPos, const Vec3& worldVelocity,
                const Vec3& inputStickDir, float desiredMaxSpeed, float currentFacingYaw);

    [[nodiscard]] const MotionTrajectory& GetTrajectory() const noexcept { return m_Trajectory; }
    [[nodiscard]] float GetResponsiveness() const noexcept { return m_Responsiveness; }
    void SetResponsiveness(float r) noexcept { m_Responsiveness = r; }
};

// =============================================================================
// Foot Lock & Ground Contact Tracker
// =============================================================================
struct FootLockState {
    bool IsPlanted = false;
    Vec3 PlantedWorldPos = {0.0f, 0.0f, 0.0f};
    float LockTimer = 0.0f;
    float LockWeight = 0.0f;
};

// =============================================================================
// Complete Motion Matching Controller
// =============================================================================
class MotionMatchingController {
private:
    MotionDatabase m_Database;
    TrajectoryGenerator m_TrajectoryGen;
    Inertializer m_Inertializer;

    Skeleton m_Skeleton;
    std::vector<Vec3> m_BoneVelocitiesP;
    std::vector<Vec3> m_BoneVelocitiesR;
    std::vector<Vec3> m_PreviousBonePositions;
    std::vector<Quat> m_PreviousBoneRotations;

    FootLockState m_LeftFootLock;
    FootLockState m_RightFootLock;
    bool m_FootLockEnabled = true;

    // Live search state
    int m_CurrentSampleIndex = 0;
    int m_CurrentClipIndex = 0;
    std::string m_CurrentClipName = "Hero_Idle";
    float m_CurrentClipTime = 0.0f;
    float m_SearchInterval = 0.10f; // Search every 100ms
    float m_SearchTimer = 0.0f;
    float m_LastMatchCost = 0.0f;
    float m_LastTrajCost = 0.0f;
    float m_LastPoseCost = 0.0f;

    // Root motion delta accumulator
    Vec3 m_RootMotionDelta = {0.0f, 0.0f, 0.0f};
    float m_RootMotionYawDelta = 0.0f;

    bool m_IsEnabled = true;
    bool m_DebugDrawTrajectory = false; // release default; flip in editor/debug session only

    // Ember Engine + Motorica MM Dataset v1 + UE5 Manny Retargeter
    Motorica::MotionPack m_MotoricaPack;
    Motorica::MMConfig m_MotoricaCfg;
    Motorica::MotionDatabase m_MotoricaDB;
    Motorica::MotionMatcher m_MotoricaMatcher;
    Motorica::FootIKSolver m_MotoricaFootIK;
    Motorica::SkinnedModel m_MannySkinnedModel;
    Motorica::MannyRetarget m_MannyRetarget;
    std::unordered_map<std::string, std::unique_ptr<Motorica::MannyActionAnimation>> m_MannyActions;
    std::unordered_map<std::string, std::string> m_MannyActionFiles;
    std::string m_ActiveActionName;
    float m_ActionTimer = 0.0f;
    float m_ActionWeight = 0.0f;
    float m_ActionDuration = 0.0f;
    bool m_ActionLoop = false;
    bool m_ActionIsUpperBody = false;
    bool m_ActionFadingOut = false;
    float m_ActionFadeOutRate = 5.0f;
    float m_ActionCrossfadeTimer = 0.0f;
    float m_ActionCrossfadeDuration = 0.18f;
    std::vector<Motorica::Vec3> m_PrevActionPos;
    std::vector<Motorica::Quat> m_PrevActionRot;
    std::vector<Motorica::Vec3> m_ActionPos;
    std::vector<Motorica::Quat> m_ActionRot;
    Motorica::Pose m_MotoricaRenderPose;
    std::vector<Mat4> m_MannySkinPalette;
    std::unordered_map<std::string, Mat4> m_MannyBoneGlobals;
    bool m_HasMotorica = false;
    bool m_MotoricaSteppedThisFrame = false;
    float m_MotoricaWalkSpeed = 1.5f;
    float m_MotoricaRunSpeed = 3.8f;
    float m_MotoricaSprintSpeed = 6.0f;
    float m_MotoricaDesiredYaw = 0.0f;
    float m_SmoothedVisualYaw = 0.0f;
    Vec3 m_SmoothedDesiredVel = {0.0f, 0.0f, 0.0f};
    Vec3 m_SmoothedRootVel = {0.0f, 0.0f, 0.0f};
    float m_AirBlend = 0.0f;
    float m_LandTimer = 0.0f;
    float m_VerticalVel = 0.0f;
    bool m_IsGrounded = true;
    bool m_WasGrounded = true;

public:
    MotionMatchingController();
    ~MotionMatchingController() = default;

    void Initialize();
    void Update(float deltaTime, const Vec3& worldPos, const Vec3& worldVelocity,
                const Vec3& inputDir, float desiredSpeed, float currentFacingYaw);

    void TeleportMotorica(const Vec3& feetPos) noexcept;
    Vec3 StepMotoricaGrounded(float deltaTime, const Vec3& desiredVel, float desiredYaw);
    void SteerMotoricaAirborne(float deltaTime, float desiredYaw, bool hasSteering) noexcept;
    void FinalizeMotoricaStep(float deltaTime, const Vec3& newFeetPos, bool isGrounded, float velY,
                              const Vec3& inputDir, float targetSpeed, PhysicsEngine* physics = nullptr);

    void SetVerticalState(bool isGrounded, float velY) noexcept {
        m_IsGrounded = isGrounded;
        m_VerticalVel = velY;
    }
    [[nodiscard]] bool HasMotorica() const noexcept { return m_HasMotorica; }
    [[nodiscard]] float GetMotoricaWalkSpeed() const noexcept { return m_MotoricaWalkSpeed; }
    [[nodiscard]] float GetMotoricaRunSpeed() const noexcept { return m_MotoricaRunSpeed; }
    [[nodiscard]] float GetMotoricaSprintSpeed() const noexcept { return m_MotoricaSprintSpeed; }
    [[nodiscard]] float GetMotoricaDesiredYaw() const noexcept { return m_MotoricaDesiredYaw; }
    void SetMotoricaDesiredYaw(float yaw) noexcept { m_MotoricaDesiredYaw = yaw; }
    [[nodiscard]] const std::vector<Mat4>& GetMannySkinPalette() const noexcept { return m_MannySkinPalette; }
    [[nodiscard]] const std::unordered_map<std::string, Mat4>& GetMannyBoneGlobals() const noexcept { return m_MannyBoneGlobals; }
    [[nodiscard]] float GetMotoricaCharacterYawRad() const noexcept { return m_SmoothedVisualYaw; }
    [[nodiscard]] float GetMotoricaCharacterYawDeg() const noexcept { return ToDegrees(m_SmoothedVisualYaw) + 180.0f; }
    [[nodiscard]] size_t GetMotoricaClipCount() const noexcept { return m_MotoricaPack.owned.size(); }
    [[nodiscard]] float GetMotoricaAirBlend() const noexcept { return m_AirBlend; }
    [[nodiscard]] float GetMotoricaLandTimer() const noexcept { return m_LandTimer; }
    [[nodiscard]] bool IsMotoricaGrounded() const noexcept { return m_IsGrounded; }
    [[nodiscard]] float GetMotoricaVerticalVelocity() const noexcept { return m_VerticalVel; }
    [[nodiscard]] const Motorica::Vec3& GetMotoricaPosition() const noexcept { return m_MotoricaMatcher.position; }
    [[nodiscard]] const Motorica::Pose& GetMotoricaRenderPose() const noexcept { return m_MotoricaRenderPose; }
    [[nodiscard]] Motorica::MMConfig& GetMotoricaConfig() noexcept { return m_MotoricaCfg; }
    [[nodiscard]] const Motorica::MMConfig& GetMotoricaConfig() const noexcept { return m_MotoricaCfg; }
    [[nodiscard]] const Motorica::MotionMatcher& GetMotoricaMatcher() const noexcept { return m_MotoricaMatcher; }
    [[nodiscard]] Motorica::MotionMatcher& GetMotoricaMatcher() noexcept { return m_MotoricaMatcher; }
    [[nodiscard]] size_t GetMotoricaFrameCount() const noexcept { return m_MotoricaDB.frames.size(); }
    [[nodiscard]] int GetMotoricaCurrentClip() const noexcept { return m_MotoricaMatcher.currentClip; }
    [[nodiscard]] int GetTransitionsDone() const noexcept { return m_MotoricaMatcher.transitionsDone; }
    [[nodiscard]] float GetMotoricaClipDuration() const noexcept {
        if (m_MotoricaMatcher.currentClip >= 0 && m_MotoricaMatcher.currentClip < static_cast<int>(m_MotoricaPack.owned.size())) {
            return m_MotoricaPack.owned[m_MotoricaMatcher.currentClip]->duration;
        }
        return 1.0f;
    }

    // Direct Mocap Action Animation API
    bool PlayMannyAction(const std::string& actionName, bool loop = false);
    void StopMannyAction(float fadeOutTime = 0.2f);
    [[nodiscard]] bool IsPlayingMannyAction() const noexcept { return m_ActionWeight > 0.001f; }
    [[nodiscard]] const std::string& GetActiveMannyAction() const noexcept { return m_ActiveActionName; }
    [[nodiscard]] float GetMannyActionTime() const noexcept { return m_ActionTimer; }
    [[nodiscard]] float GetMannyActionDuration() const noexcept { return m_ActionDuration; }
    [[nodiscard]] float GetMannyActionWeight() const noexcept { return m_ActionWeight; }
    [[nodiscard]] bool IsMannyActionLooping() const noexcept { return m_ActionLoop; }
    [[nodiscard]] const std::unordered_map<std::string, std::string>& GetMannyActionFiles() const noexcept { return m_MannyActionFiles; }

    // Skeleton and Skinning
    Skeleton& GetSkeleton() noexcept { return m_Skeleton; }
    [[nodiscard]] const Skeleton& GetSkeleton() const noexcept { return m_Skeleton; }
    [[nodiscard]] std::vector<Mat4> GetSkinningMatrices() const { return m_Skeleton.GetSkinningMatrices(); }

    // Root Motion Deltas
    [[nodiscard]] Vec3 GetRootMotionDelta() const noexcept { return m_RootMotionDelta; }
    [[nodiscard]] float GetRootMotionYawDelta() const noexcept { return m_RootMotionYawDelta; }

    // Diagnostics & Tuning
    [[nodiscard]] bool IsEnabled() const noexcept { return m_IsEnabled; }
    void SetEnabled(bool enabled) noexcept { m_IsEnabled = enabled; }

    [[nodiscard]] const std::string& GetCurrentClipName() const noexcept { return m_CurrentClipName; }
    [[nodiscard]] float GetSampleTime() const noexcept { return m_CurrentClipTime; }
    [[nodiscard]] float GetMatchCost() const noexcept { return m_LastMatchCost; }
    [[nodiscard]] float GetTrajCost() const noexcept { return m_LastTrajCost; }
    [[nodiscard]] float GetPoseCost() const noexcept { return m_LastPoseCost; }

    [[nodiscard]] const MotionTrajectory& GetTrajectory() const noexcept { return m_TrajectoryGen.GetTrajectory(); }
    TrajectoryGenerator& GetTrajectoryGen() noexcept { return m_TrajectoryGen; }
    MotionDatabase& GetDatabase() noexcept { return m_Database; }
    Inertializer& GetInertializer() noexcept { return m_Inertializer; }

    [[nodiscard]] bool IsLeftFootPlanted() const noexcept { return m_LeftFootLock.IsPlanted; }
    [[nodiscard]] bool IsRightFootPlanted() const noexcept { return m_RightFootLock.IsPlanted; }
    [[nodiscard]] bool IsFootLockEnabled() const noexcept { return m_FootLockEnabled; }
    void SetFootLockEnabled(bool enable) noexcept { m_FootLockEnabled = enable; }

    [[nodiscard]] bool GetDebugDrawTrajectory() const noexcept { return m_DebugDrawTrajectory; }
    void SetDebugDrawTrajectory(bool draw) noexcept { m_DebugDrawTrajectory = draw; }
};

} // namespace Hela
