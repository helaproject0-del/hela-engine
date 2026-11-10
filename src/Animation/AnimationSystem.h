#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <functional>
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
