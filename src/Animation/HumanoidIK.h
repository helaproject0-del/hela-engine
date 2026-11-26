#pragma once

#include "../Math/HelaMath.h"
#include "../Renderer/Model.h"
#include <functional>
#include <string>
#include <vector>

namespace Hela {

class PhysicsEngine;

// Semantic bone mapping spanning Mixamo, UE5 Manny/Quinn, Quaternius UAL, and custom sci-fi rigs.
struct HumanoidBoneMap {
    int Pelvis = -1;
    int Spine01 = -1;
    int Spine02 = -1;
    int Spine03 = -1;
    int Neck = -1;
    int Head = -1;

    int ClavicleL = -1;
    int UpperArmL = -1;
    int LowerArmL = -1;
    int HandL = -1;

    int ClavicleR = -1;
    int UpperArmR = -1;
    int LowerArmR = -1;
    int HandR = -1;

    int ThighL = -1;
    int CalfL = -1;
    int FootL = -1;
    int BallL = -1;

    int ThighR = -1;
    int CalfR = -1;
    int FootR = -1;
    int BallR = -1;

    std::vector<float> UpperBodyMask;

    // Resolves canonical bone indices and computes per-node upper-body mask weights [0..1].
    void Resolve(const Model& model);
    void Clear() noexcept;

    [[nodiscard]] bool HasPelvis() const noexcept { return Pelvis >= 0; }
    [[nodiscard]] bool HasSpineChain() const noexcept { return Spine01 >= 0 || Spine02 >= 0 || Spine03 >= 0; }
    [[nodiscard]] bool HasArmChainL() const noexcept { return UpperArmL >= 0 && LowerArmL >= 0 && HandL >= 0; }
    [[nodiscard]] bool HasArmChainR() const noexcept { return UpperArmR >= 0 && LowerArmR >= 0 && HandR >= 0; }
    [[nodiscard]] bool HasLeftLegChain() const noexcept { return ThighL >= 0 && CalfL >= 0 && FootL >= 0; }
    [[nodiscard]] bool HasRightLegChain() const noexcept { return ThighR >= 0 && CalfR >= 0 && FootR >= 0; }
};

// Analytical 3D Two-Bone IK solver using Law of Cosines + pole vector constraint.
struct TwoBoneIKOutput {
    Quat UpperDeltaWorld = Quat::Identity();
    Quat LowerDeltaWorld = Quat::Identity();
    Vec3 SolvedMidPos;
    Vec3 SolvedEndPos;
    bool Solved = false;
};

// Computes world/model-space delta rotations for a 2-bone chain (root -> mid -> end).
TwoBoneIKOutput SolveTwoBoneLimbIK(
    const Vec3& rootPos,
    const Vec3& midPos,
    const Vec3& endPos,
    const Vec3& targetPos,
    const Vec3& poleDir,
    float minReachFrac = 0.08f,
    float maxReachFrac = 0.996f) noexcept;

// Applies a 2-bone IK target directly into a Model's AnimPose in model space.
bool ApplyTwoBoneChainToPose(
    const Model& model,
    AnimPose& ioPose,
    int rootNodeIdx,
    int midNodeIdx,
    int endNodeIdx,
    const Vec3& targetModelPos,
    const Vec3& poleDirModel,
    float weight = 1.0f);

// Blends upper-body bones from upperPose onto basePose while locking lower body & pelvis.
void BlendUpperBodyMasked(
    const Model& model,
    const HumanoidBoneMap& boneMap,
    AnimPose& ioBasePose,
    const AnimPose& upperPose,
    float weight);

// Distributes aim pitch and yaw across spine, neck, and head bones cleanly in model space.
void ApplyMultiBoneAimOffset(
    const Model& model,
    const HumanoidBoneMap& boneMap,
    AnimPose& ioPose,
    float pitchRad,
    float yawRad,
    float weight = 1.0f);

// Critically damped spring inertializer eliminating crossfade pops across skeletal pose switches.
class AnimPoseInertializer {
private:
    struct BoneOffsetState {
        Vec3 PosOffset{0.0f, 0.0f, 0.0f};
        Vec3 PosVel{0.0f, 0.0f, 0.0f};
        Vec3 RotAxis{0.0f, 1.0f, 0.0f};
        float RotAngle = 0.0f;
        float RotAngVel = 0.0f;
    };

    std::vector<BoneOffsetState> m_States;
    float m_Omega = 18.0f;
    bool m_Active = false;

public:
    void Reset() noexcept;
    void TriggerTransition(const AnimPose& fromPose, const AnimPose& toPose, float halfLifeSeconds = 0.14f);
    void Apply(AnimPose& ioPose, float deltaTime);
    [[nodiscard]] bool IsActive() const noexcept { return m_Active; }
};

// Jolt-backed raycast Foot IK + pelvis compensation + slope normal alignment.
class HumanoidFootIKSolver {
private:
    float m_PelvisOffset = 0.0f;
    float m_LeftFootOffset = 0.0f;
    float m_RightFootOffset = 0.0f;
    Vec3 m_LeftNormal{0.0f, 1.0f, 0.0f};
    Vec3 m_RightNormal{0.0f, 1.0f, 0.0f};

    bool ApplyFootToLeg(
        const Model& model,
        AnimPose& ioPose,
        int thighIdx,
        int calfIdx,
        int footIdx,
        const Vec3& kneePoleModel,
        float netModelLift,
        const Vec3& worldSurfaceNormal,
        const Mat4& worldToModel);

public:
    void Reset() noexcept;

    void Apply(
        const Model& model,
        const HumanoidBoneMap& boneMap,
        const Mat4& modelToWorld,
        PhysicsEngine* physics,
        float charGroundY,
        const Vec3& modelForwardDir,
        const std::function<float(float, float)>& fallbackGroundHeight,
        float deltaTime,
        float blendWeight,
        AnimPose& ioPose);

    [[nodiscard]] float GetPelvisOffset() const noexcept { return m_PelvisOffset; }
    [[nodiscard]] float GetLeftFootOffset() const noexcept { return m_LeftFootOffset; }
    [[nodiscard]] float GetRightFootOffset() const noexcept { return m_RightFootOffset; }
};

} // namespace Hela
