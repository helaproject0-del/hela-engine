#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <functional>
#include <limits>
#include "../Math/HelaMath.h"

namespace Hela {

// =============================================================================
// Animation Notify & Montage System
// =============================================================================
struct AnimNotify {
    std::string Name;            // e.g. "HitFrame", "Footstep_R", "SpellCast"
    float NormalizedTime = 0.5f; // 0.0 to 1.0 within clip
    bool Triggered = false;
};

// =============================================================================
// Skeletal Bone & Joint Representation
// =============================================================================
struct Bone {
    int ID = -1;
    std::string Name;
    int ParentID = -1;
    Mat4 OffsetMatrix = Mat4::Identity(); // Inverse Bind Pose
    Vec3 LocalTranslation = {0.0f, 0.0f, 0.0f};
    Quat LocalRotation = Quat::Identity();
    Vec3 LocalScale = {1.0f, 1.0f, 1.0f};
    Mat4 LocalTransform = Mat4::Identity();
    Mat4 ModelTransform = Mat4::Identity();
    Mat4 FinalTransform = Mat4::Identity(); // ModelTransform * OffsetMatrix (Skinning Matrix)
};

class Skeleton {
public:
    std::vector<Bone> Bones;
    std::unordered_map<std::string, int> BoneMapping;

    int AddBone(const std::string& name, int parentID, const Mat4& offsetMatrix = Mat4::Identity());
    [[nodiscard]] int FindBoneIndex(const std::string& name) const noexcept;
    void ComputeTransforms();
    [[nodiscard]] std::vector<Mat4> GetSkinningMatrices() const;
    [[nodiscard]] size_t GetBoneCount() const noexcept { return Bones.size(); }

    // O3DE EMotion FX Bone Hierarchy & Masking Utilities
    void GetDescendantBones(int boneIndex, std::vector<int>& outDescendants) const;
    void BuildBoneMask(const std::string& rootBoneName, std::vector<float>& outWeights) const;
};

// =============================================================================
// O3DE EMotion FX Inertializer (Critically Damped Spring Decay for Skeletons)
// =============================================================================
struct BoneInertialOffset {
    Vec3 PosOffset = {0.0f, 0.0f, 0.0f};
    Vec3 PosVel = {0.0f, 0.0f, 0.0f};
    Vec3 RotAxis = {0.0f, 1.0f, 0.0f};
    float RotAngle = 0.0f;
    float RotAngVel = 0.0f;
    Vec3 ScaleOffset = {0.0f, 0.0f, 0.0f};
    Vec3 ScaleVel = {0.0f, 0.0f, 0.0f};
};

class SkeletonInertializer {
private:
    std::vector<BoneInertialOffset> m_States;
    float m_Omega = 18.0f; // natural frequency (rad/s), ~0.12s halflife
    bool m_Active = false;

public:
    void Reset() noexcept;
    void TriggerTransition(const Skeleton& fromPose, const Skeleton& toPose, float halfLifeSeconds = 0.14f);
    void Apply(Skeleton& targetSkeleton, float deltaTime);
    [[nodiscard]] bool IsActive() const noexcept { return m_Active; }
    [[nodiscard]] float GetOmega() const noexcept { return m_Omega; }
    void SetOmega(float omega) noexcept { m_Omega = std::max(omega, 1.0f); }
};

// =============================================================================
// O3DE EMotion FX Layered Montage & Active Ragdoll Blending States
// =============================================================================
struct LayeredMontageState {
    int ClipIndex = -1;
    std::string ClipName;
    std::string RootBoneName = "Spine";
    float CurrentTime = 0.0f;
    float BlendIn = 0.1f;
    float BlendOut = 0.15f;
    float Weight = 0.0f;
    float PlayRate = 1.0f;
    bool IsPlaying = false;
    std::vector<float> BoneMask; // 1.0 for masked bones, 0.0 otherwise
};

struct ActiveRagdollState {
    float GlobalWeight = 0.0f;            // 0 = full animation, 1 = full physics
    std::vector<float> PerBoneWeights;    // per-bone physics weight
    std::vector<float> RecoveryTimers;    // recovery timer in seconds
    std::vector<float> RecoveryDurations; // total recovery duration
    bool IsActive = false;
};

// =============================================================================
// Keyframes & Animation Channels
// =============================================================================
struct VecKey {
    float Time = 0.0f;
    Vec3 Value = {0.0f, 0.0f, 0.0f};
};

struct QuatKey {
    float Time = 0.0f;
    Quat Value = Quat::Identity();
};

struct BoneTrack {
    int BoneIndex = -1;
    std::string BoneName;
    std::vector<VecKey> PositionKeys;
    std::vector<QuatKey> RotationKeys;
    std::vector<VecKey> ScaleKeys;

    [[nodiscard]] Vec3 SamplePosition(float time) const noexcept;
    [[nodiscard]] Quat SampleRotation(float time) const noexcept;
    [[nodiscard]] Vec3 SampleScale(float time) const noexcept;
};

// =============================================================================
// Animation Clip
// =============================================================================
class AnimationClip {
public:
    std::string Name;
    float Duration = 1.0f;        // in seconds
    float TicksPerSecond = 30.0f;
    std::vector<BoneTrack> Tracks;
    std::vector<AnimNotify> Notifies;

    AnimationClip() = default;
    AnimationClip(const std::string& name, float duration, float tps = 30.0f)
        : Name(name), Duration(duration), TicksPerSecond(tps) {}

    void AddNotify(const std::string& name, float normalizedTime) {
        Notifies.push_back({name, std::clamp(normalizedTime, 0.0f, 1.0f), false});
    }

    void SamplePose(float time, Skeleton& skeleton) const;
};

// =============================================================================
// BlendSpace 1D (Parameter-Driven Continuous Locomotion Blending)
// =============================================================================
struct BlendSpaceSample {
    float ParameterValue = 0.0f; // e.g. 0.0 (Idle), 2.5 (Walk), 6.0 (Sprint)
    std::shared_ptr<AnimationClip> Clip;
    float PlayRate = 1.0f;
};

class BlendSpace1D {
public:
    std::string Name = "Locomotion_BS";
    std::string ParameterName = "Speed";
    float MinParameter = 0.0f;
    float MaxParameter = 6.0f;
    std::vector<BlendSpaceSample> Samples;

    BlendSpace1D() = default;
    BlendSpace1D(const std::string& name, const std::string& paramName = "Speed", float minVal = 0.0f, float maxVal = 6.0f)
        : Name(name), ParameterName(paramName), MinParameter(minVal), MaxParameter(maxVal) {}

    void AddSample(float paramValue, std::shared_ptr<AnimationClip> clip, float playRate = 1.0f);
    void Evaluate(float paramValue, float time, Skeleton& skeleton) const;
    [[nodiscard]] size_t GetSampleCount() const noexcept { return Samples.size(); }
};

struct BlendSpace2DSample {
    float Speed = 0.0f;           // m/s (0 = Idle, ~1.8 = Walk, ~3.8 = Jog, ~6.0 = Sprint)
    float AngleDeg = 0.0f;        // degrees in [-180, 180] (0=Fwd, +90=Right, -90=Left, +-180=Bwd)
    std::shared_ptr<AnimationClip> Clip;
    size_t ClipIndex = std::numeric_limits<size_t>::max();
    float NominalSpeed = 0.0f;    // intrinsic locomotion speed of clip (defaults to Speed)
    float PlayRate = 1.0f;
};

struct BlendSpace2DWeight {
    size_t SampleIndex = 0;
    float Weight = 0.0f;
};

// Polar 2D locomotion blend space (Speed x AngleDeg) with seamless +-180 wrap and cadence warping.
class BlendSpace2D {
public:
    std::string Name = "Locomotion_BS2D";
    float MaxSpeed = 6.5f;
    std::vector<BlendSpace2DSample> Samples;

    BlendSpace2D() = default;
    explicit BlendSpace2D(const std::string& name, float maxSpeed = 6.5f)
        : Name(name), MaxSpeed(maxSpeed) {}

    void Clear() noexcept { Samples.clear(); }
    void AddSample(float speed, float angleDeg, std::shared_ptr<AnimationClip> clip,
                   float nominalSpeed = -1.0f, float playRate = 1.0f);
    void AddIndexedSample(float speed, float angleDeg, size_t clipIndex,
                          float nominalSpeed = -1.0f, float playRate = 1.0f);

    void ComputeWeights(float speed, float angleDeg,
                        std::vector<BlendSpace2DWeight>& outWeights,
                        float& outCadencePlayRate) const;

    // Evaluates synchronized Skeleton pose across active samples with cadence-warped phase step.
    void Evaluate(float speed, float angleDeg, float& ioNormalizedPhase,
                  float deltaTime, Skeleton& skeleton) const;

    [[nodiscard]] size_t GetSampleCount() const noexcept { return Samples.size(); }
};

// =============================================================================
// Animation Controller & Cross-Fading State Machine
// =============================================================================
class AnimationController {
private:
    Skeleton m_Skeleton;
    std::vector<std::shared_ptr<AnimationClip>> m_Clips;
    std::unordered_map<std::string, size_t> m_ClipIndices;

    std::shared_ptr<BlendSpace1D> m_ActiveBlendSpace = nullptr;
    float m_BlendSpaceParameter = 0.0f;
    float m_BlendSpaceTime = 0.0f;

    int m_CurrentClipIndex = -1;
    int m_TargetClipIndex = -1;
    float m_CurrentTime = 0.0f;
    float m_TargetTime = 0.0f;
    float m_TransitionDuration = 0.25f;
    float m_TransitionTimer = 0.0f;
    bool m_IsTransitioning = false;

    float m_PlaybackSpeed = 1.0f;
    bool m_IsPlaying = true;
    bool m_Loop = true;

    // Montage & Anim Notifies
    bool m_IsPlayingMontage = false;
    std::string m_ActiveMontageClip;
    std::string m_PreviousBaseClip;
    float m_MontageBlendOut = 0.15f;
    std::function<void(const std::string&, const std::string&)> m_NotifyCallback;
    std::function<void(const std::string&)> m_MontageCompleteCallback;

    // O3DE EMotion FX Architecture Integration
    bool m_UseInertialBlending = true;
    SkeletonInertializer m_Inertializer;
    LayeredMontageState m_LayeredMontage;
    ActiveRagdollState m_ActiveRagdoll;

public:
    using NotifyCallback = std::function<void(const std::string& clipName, const std::string& notifyName)>;
    using MontageCallback = std::function<void(const std::string& montageName)>;

    AnimationController() = default;

    void InitializeDefaultHumanoidRig();
    void BuildBuiltInClips();

    void AddClip(std::shared_ptr<AnimationClip> clip);
    [[nodiscard]] AnimationClip* GetClip(const std::string& name);
    [[nodiscard]] const std::vector<std::shared_ptr<AnimationClip>>& GetClips() const noexcept { return m_Clips; }

    void Play(const std::string& name, float fadeDuration = 0.25f);
    void PlayMontage(const std::string& name, float blendIn = 0.1f, float blendOut = 0.15f, float playRate = 1.0f);
    void StopMontage(float blendOut = 0.15f);
    [[nodiscard]] bool IsPlayingMontage() const noexcept { return m_IsPlayingMontage; }
    [[nodiscard]] const std::string& GetActiveMontageName() const noexcept { return m_ActiveMontageClip; }

    // O3DE EMotion FX Inertialization
    void SetUseInertialBlending(bool enable) noexcept { m_UseInertialBlending = enable; }
    [[nodiscard]] bool GetUseInertialBlending() const noexcept { return m_UseInertialBlending; }
    SkeletonInertializer& GetInertializer() noexcept { return m_Inertializer; }
    [[nodiscard]] const SkeletonInertializer& GetInertializer() const noexcept { return m_Inertializer; }

    // O3DE EMotion FX Layered Skeletal Blending (Per-Bone Masked Montages)
    void PlayLayeredMontage(const std::string& name, const std::string& rootBoneName = "Spine", float blendIn = 0.1f, float blendOut = 0.15f, float playRate = 1.0f);
    void StopLayeredMontage(float blendOut = 0.15f);
    [[nodiscard]] bool IsPlayingLayeredMontage() const noexcept { return m_LayeredMontage.IsPlaying; }
    [[nodiscard]] const std::string& GetActiveLayeredMontageName() const noexcept { return m_LayeredMontage.ClipName; }
    [[nodiscard]] float GetLayeredMontageWeight() const noexcept { return m_LayeredMontage.Weight; }

    // O3DE EMotion FX Active Ragdoll Blending & Physical Hit Reactions
    void ApplyActiveRagdoll(const std::vector<Mat4>& ragdollWorldMatrices, const Mat4& modelToWorld, float globalWeight = 1.0f);
    void TriggerLimbHitReaction(int boneIndex, float hitWeight = 1.0f, float recoveryDuration = 0.4f);
    void TriggerLimbHitReaction(const std::string& boneName, float hitWeight = 1.0f, float recoveryDuration = 0.4f);
    void SetRagdollWeight(float weight) noexcept;
    [[nodiscard]] float GetRagdollWeight() const noexcept { return m_ActiveRagdoll.GlobalWeight; }
    [[nodiscard]] bool IsRagdollActive() const noexcept { return m_ActiveRagdoll.IsActive; }
    void UpdateRagdollBlending(float deltaTime);

    void SetNotifyCallback(NotifyCallback cb) { m_NotifyCallback = std::move(cb); }
    void SetMontageCompleteCallback(MontageCallback cb) { m_MontageCompleteCallback = std::move(cb); }

    void SetBlendSpace(std::shared_ptr<BlendSpace1D> bs) { m_ActiveBlendSpace = std::move(bs); }
    [[nodiscard]] std::shared_ptr<BlendSpace1D> GetBlendSpace() const noexcept { return m_ActiveBlendSpace; }
    void SetBlendSpaceParameter(float val) noexcept { m_BlendSpaceParameter = val; }
    [[nodiscard]] float GetBlendSpaceParameter() const noexcept { return m_BlendSpaceParameter; }

    void Update(float deltaTime);

    void SetPlaybackSpeed(float speed) noexcept { m_PlaybackSpeed = speed; }
    [[nodiscard]] float GetPlaybackSpeed() const noexcept { return m_PlaybackSpeed; }
    void SetPlaying(bool playing) noexcept { m_IsPlaying = playing; }
    [[nodiscard]] bool IsPlaying() const noexcept { return m_IsPlaying; }
    void SetTime(float time) noexcept { m_CurrentTime = time; }
    [[nodiscard]] float GetTime() const noexcept { return m_CurrentTime; }
    [[nodiscard]] const std::string& GetCurrentClipName() const;

    Skeleton& GetSkeleton() noexcept { return m_Skeleton; }
    [[nodiscard]] const Skeleton& GetSkeleton() const noexcept { return m_Skeleton; }
    [[nodiscard]] std::vector<Mat4> GetSkinningMatrices() const { return m_Skeleton.GetSkinningMatrices(); }
};

} // namespace Hela
