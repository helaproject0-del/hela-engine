#include "AnimationSystem.h"
#include <iostream>
#include <cmath>
#include <algorithm>

namespace Hela {

// =============================================================================
// Skeleton Implementation
// =============================================================================
int Skeleton::AddBone(const std::string& name, int parentID, const Mat4& offsetMatrix) {
    int id = static_cast<int>(Bones.size());
    Bone b;
    b.ID = id;
    b.Name = name;
    b.ParentID = parentID;
    b.OffsetMatrix = offsetMatrix;
    b.LocalTransform = Mat4::Identity();
    b.ModelTransform = Mat4::Identity();
    b.FinalTransform = Mat4::Identity();

    Bones.push_back(b);
    BoneMapping[name] = id;
    return id;
}

int Skeleton::FindBoneIndex(const std::string& name) const noexcept {
    auto it = BoneMapping.find(name);
    return it != BoneMapping.end() ? it->second : -1;
}

void Skeleton::ComputeTransforms() {
    for (size_t i = 0; i < Bones.size(); ++i) {
        Bone& b = Bones[i];
        if (b.ParentID < 0 || static_cast<size_t>(b.ParentID) >= Bones.size()) {
            b.ModelTransform = b.LocalTransform;
        } else {
            b.ModelTransform = Bones[b.ParentID].ModelTransform * b.LocalTransform;
        }
        b.FinalTransform = b.ModelTransform * b.OffsetMatrix;
    }
}

std::vector<Mat4> Skeleton::GetSkinningMatrices() const {
    std::vector<Mat4> matrices(Bones.size());
    for (size_t i = 0; i < Bones.size(); ++i) {
        matrices[i] = Bones[i].FinalTransform;
    }
    return matrices;
}

// =============================================================================
// Keyframe Sampling
// =============================================================================
Vec3 BoneTrack::SamplePosition(float time) const noexcept {
    if (PositionKeys.empty()) return {0.0f, 0.0f, 0.0f};
    if (PositionKeys.size() == 1 || time <= PositionKeys.front().Time) return PositionKeys.front().Value;
    if (time >= PositionKeys.back().Time) return PositionKeys.back().Value;

    for (size_t i = 0; i < PositionKeys.size() - 1; ++i) {
        if (time >= PositionKeys[i].Time && time <= PositionKeys[i + 1].Time) {
            float dt = PositionKeys[i + 1].Time - PositionKeys[i].Time;
            float factor = dt > 1e-5f ? (time - PositionKeys[i].Time) / dt : 0.0f;
            return Vec3::Lerp(PositionKeys[i].Value, PositionKeys[i + 1].Value, factor);
        }
    }
    return PositionKeys.back().Value;
}

Quat BoneTrack::SampleRotation(float time) const noexcept {
    if (RotationKeys.empty()) return Quat::Identity();
    if (RotationKeys.size() == 1 || time <= RotationKeys.front().Time) return RotationKeys.front().Value;
    if (time >= RotationKeys.back().Time) return RotationKeys.back().Value;

    for (size_t i = 0; i < RotationKeys.size() - 1; ++i) {
        if (time >= RotationKeys[i].Time && time <= RotationKeys[i + 1].Time) {
            float dt = RotationKeys[i + 1].Time - RotationKeys[i].Time;
            float factor = dt > 1e-5f ? (time - RotationKeys[i].Time) / dt : 0.0f;
            return Quat::Slerp(RotationKeys[i].Value, RotationKeys[i + 1].Value, factor);
        }
    }
    return RotationKeys.back().Value;
}

Vec3 BoneTrack::SampleScale(float time) const noexcept {
    if (ScaleKeys.empty()) return {1.0f, 1.0f, 1.0f};
    if (ScaleKeys.size() == 1 || time <= ScaleKeys.front().Time) return ScaleKeys.front().Value;
    if (time >= ScaleKeys.back().Time) return ScaleKeys.back().Value;

    for (size_t i = 0; i < ScaleKeys.size() - 1; ++i) {
        if (time >= ScaleKeys[i].Time && time <= ScaleKeys[i + 1].Time) {
            float dt = ScaleKeys[i + 1].Time - ScaleKeys[i].Time;
            float factor = dt > 1e-5f ? (time - ScaleKeys[i].Time) / dt : 0.0f;
            return Vec3::Lerp(ScaleKeys[i].Value, ScaleKeys[i + 1].Value, factor);
        }
    }
    return ScaleKeys.back().Value;
}

void AnimationClip::SamplePose(float time, Skeleton& skeleton) const {
    for (const auto& track : Tracks) {
        int idx = track.BoneIndex >= 0 ? track.BoneIndex : skeleton.FindBoneIndex(track.BoneName);
        if (idx >= 0 && static_cast<size_t>(idx) < skeleton.Bones.size()) {
            Vec3 pos = track.SamplePosition(time);
            Quat rot = track.SampleRotation(time);
            Vec3 scale = track.SampleScale(time);

            skeleton.Bones[idx].LocalTranslation = pos;
            skeleton.Bones[idx].LocalRotation = rot;
            skeleton.Bones[idx].LocalScale = scale;
            skeleton.Bones[idx].LocalTransform = Mat4::Translation(pos) * rot.ToMat4() * Mat4::Scale(scale);
        }
    }
}

// =============================================================================
// BlendSpace 1D Implementation
// =============================================================================
void BlendSpace1D::AddSample(float paramValue, std::shared_ptr<AnimationClip> clip, float playRate) {
    if (!clip) return;
    Samples.push_back({paramValue, std::move(clip), playRate});
    std::sort(Samples.begin(), Samples.end(), [](const BlendSpaceSample& a, const BlendSpaceSample& b) {
        return a.ParameterValue < b.ParameterValue;
    });
}

void BlendSpace1D::Evaluate(float paramValue, float time, Skeleton& skeleton) const {
    if (Samples.empty()) return;
    float clampedParam = std::clamp(paramValue, MinParameter, MaxParameter);

    if (Samples.size() == 1 || clampedParam <= Samples.front().ParameterValue) {
        if (Samples.front().Clip) {
            float dur = Samples.front().Clip->Duration;
            float t = dur > 0.001f ? std::fmod(time * Samples.front().PlayRate, dur) : 0.0f;
            Samples.front().Clip->SamplePose(t, skeleton);
            skeleton.ComputeTransforms();
        }
        return;
    }

    if (clampedParam >= Samples.back().ParameterValue) {
        if (Samples.back().Clip) {
            float dur = Samples.back().Clip->Duration;
            float t = dur > 0.001f ? std::fmod(time * Samples.back().PlayRate, dur) : 0.0f;
            Samples.back().Clip->SamplePose(t, skeleton);
            skeleton.ComputeTransforms();
        }
        return;
    }

    size_t idxA = 0;
    for (size_t i = 0; i < Samples.size() - 1; ++i) {
        if (clampedParam >= Samples[i].ParameterValue && clampedParam <= Samples[i + 1].ParameterValue) {
            idxA = i;
            break;
        }
    }
    size_t idxB = idxA + 1;
    const auto& sA = Samples[idxA];
    const auto& sB = Samples[idxB];
    if (!sA.Clip || !sB.Clip) return;

    float range = sB.ParameterValue - sA.ParameterValue;
    float alpha = range > 1e-5f ? (clampedParam - sA.ParameterValue) / range : 0.0f;
    alpha = std::clamp(alpha, 0.0f, 1.0f);

    float durA = sA.Clip->Duration > 0.001f ? sA.Clip->Duration : 1.0f;
    float durB = sB.Clip->Duration > 0.001f ? sB.Clip->Duration : 1.0f;
    float tA = std::fmod(time * sA.PlayRate, durA);
    float tB = std::fmod(time * sB.PlayRate, durB);

    Skeleton skelA = skeleton;
    Skeleton skelB = skeleton;
    sA.Clip->SamplePose(tA, skelA);
    sB.Clip->SamplePose(tB, skelB);

    for (size_t i = 0; i < skeleton.Bones.size(); ++i) {
        Mat4 matA = skelA.Bones[i].LocalTransform;
        Mat4 matB = skelB.Bones[i].LocalTransform;

        Vec3 posA(matA.m[12], matA.m[13], matA.m[14]);
        Vec3 posB(matB.m[12], matB.m[13], matB.m[14]);
        Vec3 blendedPos = Vec3::Lerp(posA, posB, alpha);

        Mat4 blendedMat;
        for (int k = 0; k < 16; ++k) {
            blendedMat.m[k] = matA.m[k] + alpha * (matB.m[k] - matA.m[k]);
        }
        blendedMat.m[12] = blendedPos.x;
        blendedMat.m[13] = blendedPos.y;
        blendedMat.m[14] = blendedPos.z;

        skeleton.Bones[i].LocalTranslation = blendedPos;
        skeleton.Bones[i].LocalRotation = Quat::Slerp(skelA.Bones[i].LocalRotation, skelB.Bones[i].LocalRotation, alpha);
        skeleton.Bones[i].LocalScale = Vec3::Lerp(skelA.Bones[i].LocalScale, skelB.Bones[i].LocalScale, alpha);
        skeleton.Bones[i].LocalTransform = blendedMat;
    }
    skeleton.ComputeTransforms();
}

// =============================================================================
// Humanoid Rig & Built-in High-Fidelity MoCap Clips
// =============================================================================
void AnimationController::InitializeDefaultHumanoidRig() {
    m_Skeleton.Bones.clear();
    m_Skeleton.BoneMapping.clear();

    // Standard 17-Bone Humanoid Hierarchy
    int pelvis   = m_Skeleton.AddBone("Pelvis", -1, Mat4::Translation({0.0f, -0.95f, 0.0f}));
    int spine    = m_Skeleton.AddBone("Spine", pelvis, Mat4::Translation({0.0f, -0.22f, 0.0f}));
    int chest    = m_Skeleton.AddBone("Chest", spine, Mat4::Translation({0.0f, -0.32f, 0.0f}));
    int neck     = m_Skeleton.AddBone("Neck", chest, Mat4::Translation({0.0f, -0.22f, 0.0f}));
    int head     = m_Skeleton.AddBone("Head", neck, Mat4::Translation({0.0f, -0.16f, 0.0f}));

    // Left Arm
    int clavL    = m_Skeleton.AddBone("Clavicle_L", chest, Mat4::Translation({-0.18f, -0.05f, 0.0f}));
    int armL     = m_Skeleton.AddBone("UpperArm_L", clavL, Mat4::Translation({-0.28f, 0.0f, 0.0f}));
    int foreL    = m_Skeleton.AddBone("LowerArm_L", armL, Mat4::Translation({-0.28f, 0.0f, 0.0f}));
    int handL    = m_Skeleton.AddBone("Hand_L", foreL, Mat4::Translation({-0.12f, 0.0f, 0.0f}));

    // Right Arm
    int clavR    = m_Skeleton.AddBone("Clavicle_R", chest, Mat4::Translation({0.18f, -0.05f, 0.0f}));
    int armR     = m_Skeleton.AddBone("UpperArm_R", clavR, Mat4::Translation({0.28f, 0.0f, 0.0f}));
    int foreR    = m_Skeleton.AddBone("LowerArm_R", armR, Mat4::Translation({0.28f, 0.0f, 0.0f}));
    int handR    = m_Skeleton.AddBone("Hand_R", foreR, Mat4::Translation({0.12f, 0.0f, 0.0f}));

    // Left Leg
    int thighL   = m_Skeleton.AddBone("Thigh_L", pelvis, Mat4::Translation({-0.14f, 0.0f, 0.0f}));
    int calfL    = m_Skeleton.AddBone("Calf_L", thighL, Mat4::Translation({0.0f, -0.42f, 0.0f}));
    int footL    = m_Skeleton.AddBone("Foot_L", calfL, Mat4::Translation({0.0f, -0.40f, 0.0f}));

    // Right Leg
    int thighR   = m_Skeleton.AddBone("Thigh_R", pelvis, Mat4::Translation({0.14f, 0.0f, 0.0f}));
    int calfR    = m_Skeleton.AddBone("Calf_R", thighR, Mat4::Translation({0.0f, -0.42f, 0.0f}));
    int footR    = m_Skeleton.AddBone("Foot_R", calfR, Mat4::Translation({0.0f, -0.40f, 0.0f}));

    BuildBuiltInClips();
    std::cout << "[HELA ANIMATION] 17-Bone Humanoid Skeletal Rig and MoCap Clip Engine Initialized!" << std::endl;
}

void AnimationController::BuildBuiltInClips() {
    m_Clips.clear();
    m_ClipIndices.clear();

    // -------------------------------------------------------------------------
    // 1. Hero_Idle: Organic Breathing & Weight Shifts (2.0s Loop)
    // -------------------------------------------------------------------------
    auto clipIdle = std::make_shared<AnimationClip>("Hero_Idle", 2.0f);
    {
        // Pelvis slight breathing bob
        BoneTrack trPelvis;
        trPelvis.BoneName = "Pelvis";
        trPelvis.PositionKeys = {{0.0f, {0.0f, 0.95f, 0.0f}}, {1.0f, {0.0f, 0.965f, 0.0f}}, {2.0f, {0.0f, 0.95f, 0.0f}}};
        trPelvis.RotationKeys = {{0.0f, Quat::Identity()}, {1.0f, Quat::FromEuler(0.015f, 0.0f, 0.01f)}, {2.0f, Quat::Identity()}};
        clipIdle->Tracks.push_back(trPelvis);

        // Chest breathing expansion
        BoneTrack trChest;
        trChest.BoneName = "Chest";
        trChest.RotationKeys = {{0.0f, Quat::FromEuler(-0.02f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.035f, 0.0f, 0.0f)}, {2.0f, Quat::FromEuler(-0.02f, 0.0f, 0.0f)}};
        clipIdle->Tracks.push_back(trChest);

        // Arms natural relaxed rest
        BoneTrack trArmL, trArmR;
        trArmL.BoneName = "UpperArm_L";
        trArmL.RotationKeys = {{0.0f, Quat::FromEuler(0.08f, 0.0f, -0.05f)}, {1.0f, Quat::FromEuler(0.06f, 0.0f, -0.07f)}, {2.0f, Quat::FromEuler(0.08f, 0.0f, -0.05f)}};
        trArmR.BoneName = "UpperArm_R";
        trArmR.RotationKeys = {{0.0f, Quat::FromEuler(0.08f, 0.0f, 0.05f)}, {1.0f, Quat::FromEuler(0.06f, 0.0f, 0.07f)}, {2.0f, Quat::FromEuler(0.08f, 0.0f, 0.05f)}};
        clipIdle->Tracks.push_back(trArmL);
        clipIdle->Tracks.push_back(trArmR);
    }
    AddClip(clipIdle);

    // -------------------------------------------------------------------------
    // 2. Hero_Walk: Natural Human Gait Cycle (1.0s Loop)
    // -------------------------------------------------------------------------
    auto clipWalk = std::make_shared<AnimationClip>("Hero_Walk", 1.0f);
    {
        // Pelvis bounce and yaw swing
        BoneTrack trPelvis;
        trPelvis.BoneName = "Pelvis";
        trPelvis.PositionKeys = {{0.0f, {0.0f, 0.95f, 0.0f}}, {0.25f, {0.0f, 0.97f, 0.0f}}, {0.5f, {0.0f, 0.95f, 0.0f}}, {0.75f, {0.0f, 0.97f, 0.0f}}, {1.0f, {0.0f, 0.95f, 0.0f}}};
        trPelvis.RotationKeys = {{0.0f, Quat::FromEuler(0.0f, -0.06f, 0.02f)}, {0.5f, Quat::FromEuler(0.0f, 0.06f, -0.02f)}, {1.0f, Quat::FromEuler(0.0f, -0.06f, 0.02f)}};
        clipWalk->Tracks.push_back(trPelvis);

        // Legs opposing swing
        BoneTrack trThighL, trThighR, trCalfL, trCalfR;
        trThighL.BoneName = "Thigh_L";
        trThighL.RotationKeys = {{0.0f, Quat::FromEuler(0.45f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(-0.40f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.45f, 0.0f, 0.0f)}};
        trCalfL.BoneName = "Calf_L";
        trCalfL.RotationKeys = {{0.0f, Quat::FromEuler(0.12f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(0.65f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.12f, 0.0f, 0.0f)}};

        trThighR.BoneName = "Thigh_R";
        trThighR.RotationKeys = {{0.0f, Quat::FromEuler(-0.40f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(0.45f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(-0.40f, 0.0f, 0.0f)}};
        trCalfR.BoneName = "Calf_R";
        trCalfR.RotationKeys = {{0.0f, Quat::FromEuler(0.65f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(0.12f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.65f, 0.0f, 0.0f)}};

        clipWalk->Tracks.push_back(trThighL);
        clipWalk->Tracks.push_back(trCalfL);
        clipWalk->Tracks.push_back(trThighR);
        clipWalk->Tracks.push_back(trCalfR);

        // Arms counter-swing
        BoneTrack trArmL, trArmR;
        trArmL.BoneName = "UpperArm_L";
        trArmL.RotationKeys = {{0.0f, Quat::FromEuler(-0.35f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(0.40f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(-0.35f, 0.0f, 0.0f)}};
        trArmR.BoneName = "UpperArm_R";
        trArmR.RotationKeys = {{0.0f, Quat::FromEuler(0.40f, 0.0f, 0.0f)}, {0.5f, Quat::FromEuler(-0.35f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.40f, 0.0f, 0.0f)}};

        clipWalk->Tracks.push_back(trArmL);
        clipWalk->Tracks.push_back(trArmR);
    }
    clipWalk->AddNotify("Footstep_R", 0.50f);
    clipWalk->AddNotify("Footstep_L", 0.95f);
    AddClip(clipWalk);

    // -------------------------------------------------------------------------
    // 3. Hero_Sprint: High Velocity Kinetic Run (0.65s Loop)
    // -------------------------------------------------------------------------
    auto clipSprint = std::make_shared<AnimationClip>("Hero_Sprint", 0.65f);
    {
        BoneTrack trPelvis;
        trPelvis.BoneName = "Pelvis";
        trPelvis.RotationKeys = {{0.0f, Quat::FromEuler(0.22f, -0.12f, 0.0f)}, {0.325f, Quat::FromEuler(0.22f, 0.12f, 0.0f)}, {0.65f, Quat::FromEuler(0.22f, -0.12f, 0.0f)}};
        clipSprint->Tracks.push_back(trPelvis);

        BoneTrack trThighL, trThighR;
        trThighL.BoneName = "Thigh_L";
        trThighL.RotationKeys = {{0.0f, Quat::FromEuler(0.85f, 0.0f, 0.0f)}, {0.325f, Quat::FromEuler(-0.65f, 0.0f, 0.0f)}, {0.65f, Quat::FromEuler(0.85f, 0.0f, 0.0f)}};
        trThighR.BoneName = "Thigh_R";
        trThighR.RotationKeys = {{0.0f, Quat::FromEuler(-0.65f, 0.0f, 0.0f)}, {0.325f, Quat::FromEuler(0.85f, 0.0f, 0.0f)}, {0.65f, Quat::FromEuler(-0.65f, 0.0f, 0.0f)}};
        clipSprint->Tracks.push_back(trThighL);
        clipSprint->Tracks.push_back(trThighR);
    }
    clipSprint->AddNotify("Footstep_R", 0.48f);
    clipSprint->AddNotify("Footstep_L", 0.96f);
    AddClip(clipSprint);

    // -------------------------------------------------------------------------
    // 4. Hero_AttackSlash: Sword Melee Combo Strike (0.8s Single-Shot)
    // -------------------------------------------------------------------------
    auto clipAttack = std::make_shared<AnimationClip>("Hero_AttackSlash", 0.8f);
    {
        BoneTrack trSpine;
        trSpine.BoneName = "Spine";
        trSpine.RotationKeys = {
            {0.0f, Quat::FromEuler(0.0f, -0.55f, 0.0f)},   // Wind-up torso twist
            {0.25f, Quat::FromEuler(0.1f, 0.65f, 0.0f)},   // Explosive forward slash
            {0.5f,  Quat::FromEuler(0.05f, 0.40f, 0.0f)},  // Follow-through
            {0.8f,  Quat::Identity()}                       // Recovery to neutral
        };
        clipAttack->Tracks.push_back(trSpine);

        BoneTrack trArmR, trForeR;
        trArmR.BoneName = "UpperArm_R";
        trArmR.RotationKeys = {
            {0.0f,  Quat::FromEuler(-0.85f, 0.45f, 0.35f)},
            {0.25f, Quat::FromEuler(0.95f, -0.65f, -0.25f)},
            {0.8f,  Quat::Identity()}
        };
        clipAttack->Tracks.push_back(trArmR);
    }
    clipAttack->AddNotify("HitFrame", 0.42f);
    AddClip(clipAttack);

    // Default start with Idle
    Play("Hero_Idle", 0.0f);
}

void AnimationController::AddClip(std::shared_ptr<AnimationClip> clip) {
    if (!clip) return;
    size_t idx = m_Clips.size();
    m_ClipIndices[clip->Name] = idx;
    m_Clips.push_back(clip);
}

AnimationClip* AnimationController::GetClip(const std::string& name) {
    auto it = m_ClipIndices.find(name);
    return it != m_ClipIndices.end() ? m_Clips[it->second].get() : nullptr;
}

void AnimationController::Play(const std::string& name, float fadeDuration) {
    auto it = m_ClipIndices.find(name);
    if (it == m_ClipIndices.end()) return;

    int newIdx = static_cast<int>(it->second);
    if (newIdx == m_CurrentClipIndex && !m_IsTransitioning) return;

    if (m_IsPlayingMontage && name != m_ActiveMontageClip) {
        m_IsPlayingMontage = false;
        m_ActiveMontageClip = "";
        m_Loop = true;
    }

    if (fadeDuration <= 0.001f || m_CurrentClipIndex < 0) {
        m_CurrentClipIndex = newIdx;
        m_TargetClipIndex = -1;
        m_CurrentTime = 0.0f;
        m_IsTransitioning = false;
    } else {
        m_TargetClipIndex = newIdx;
        m_TargetTime = 0.0f;
        m_TransitionDuration = fadeDuration;
        m_TransitionTimer = 0.0f;
        m_IsTransitioning = true;
    }
}

void AnimationController::PlayMontage(const std::string& name, float blendIn, float blendOut, float playRate) {
    auto it = m_ClipIndices.find(name);
    if (it == m_ClipIndices.end()) return;

    if (!m_IsPlayingMontage) {
        m_PreviousBaseClip = GetCurrentClipName();
    }
    m_IsPlayingMontage = true;
    m_ActiveMontageClip = name;
    m_MontageBlendOut = blendOut;
    m_Loop = false;
    m_PlaybackSpeed = playRate;

    if (it->second < m_Clips.size()) {
        for (auto& n : m_Clips[it->second]->Notifies) {
            n.Triggered = false;
        }
    }

    Play(name, blendIn);
}

void AnimationController::StopMontage(float blendOut) {
    if (!m_IsPlayingMontage) return;
    std::string montageName = m_ActiveMontageClip;
    m_IsPlayingMontage = false;
    m_ActiveMontageClip = "";
    m_Loop = true;
    m_PlaybackSpeed = 1.0f;

    if (m_MontageCompleteCallback) {
        m_MontageCompleteCallback(montageName);
    }
    if (!m_PreviousBaseClip.empty() && m_PreviousBaseClip != "None" && m_PreviousBaseClip != montageName) {
        Play(m_PreviousBaseClip, blendOut);
    }
}

void AnimationController::Update(float deltaTime) {
    if (!m_IsPlaying) return;

    if (m_ActiveBlendSpace && !m_IsPlayingMontage) {
        m_BlendSpaceTime += deltaTime * m_PlaybackSpeed;
        m_ActiveBlendSpace->Evaluate(m_BlendSpaceParameter, m_BlendSpaceTime, m_Skeleton);
        return;
    }

    if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Clips.size()) return;

    float dt = deltaTime * m_PlaybackSpeed;
    auto currentClip = m_Clips[m_CurrentClipIndex];

    m_CurrentTime += dt;

    // Trigger Anim Notifies
    float normTime = currentClip->Duration > 0.001f ? (m_CurrentTime / currentClip->Duration) : 0.0f;
    for (auto& notify : currentClip->Notifies) {
        if (!notify.Triggered && normTime >= notify.NormalizedTime) {
            notify.Triggered = true;
            if (m_NotifyCallback) {
                m_NotifyCallback(currentClip->Name, notify.Name);
            }
        }
    }

    if (m_CurrentTime > currentClip->Duration) {
        if (m_IsPlayingMontage) {
            StopMontage(m_MontageBlendOut);
            return;
        } else if (m_Loop) {
            m_CurrentTime = std::fmod(m_CurrentTime, currentClip->Duration);
            for (auto& notify : currentClip->Notifies) notify.Triggered = false;
        } else {
            m_CurrentTime = currentClip->Duration;
        }
    }

    if (m_IsTransitioning && m_TargetClipIndex >= 0 && static_cast<size_t>(m_TargetClipIndex) < m_Clips.size()) {
        auto targetClip = m_Clips[m_TargetClipIndex];
        m_TargetTime += dt;
        m_TransitionTimer += dt;

        // Trigger Anim Notifies on the transitioning target clip as it plays
        float targetNormTime = targetClip->Duration > 0.001f ? (m_TargetTime / targetClip->Duration) : 0.0f;
        for (auto& notify : targetClip->Notifies) {
            if (!notify.Triggered && targetNormTime >= notify.NormalizedTime) {
                notify.Triggered = true;
                if (m_NotifyCallback) {
                    m_NotifyCallback(targetClip->Name, notify.Name);
                }
            }
        }

        float alpha = std::clamp(m_TransitionTimer / m_TransitionDuration, 0.0f, 1.0f);

        // Sample current pose into temporary skeleton
        Skeleton skelA = m_Skeleton;
        Skeleton skelB = m_Skeleton;

        currentClip->SamplePose(m_CurrentTime, skelA);
        targetClip->SamplePose(m_TargetTime, skelB);

        // Slerp blend between pose A and pose B for all joints
        for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i) {
            Mat4 matA = skelA.Bones[i].LocalTransform;
            Mat4 matB = skelB.Bones[i].LocalTransform;

            // Extract translations
            Vec3 posA(matA.m[12], matA.m[13], matA.m[14]);
            Vec3 posB(matB.m[12], matB.m[13], matB.m[14]);
            Vec3 blendedPos = Vec3::Lerp(posA, posB, alpha);

            // Matrix interpolation
            Mat4 blendedMat;
            for (int k = 0; k < 16; ++k) {
                blendedMat.m[k] = matA.m[k] + alpha * (matB.m[k] - matA.m[k]);
            }
            blendedMat.m[12] = blendedPos.x;
            blendedMat.m[13] = blendedPos.y;
            blendedMat.m[14] = blendedPos.z;

            m_Skeleton.Bones[i].LocalTransform = blendedMat;
        }

        if (alpha >= 1.0f) {
            m_CurrentClipIndex = m_TargetClipIndex;
            m_CurrentTime = m_TargetTime;
            m_TargetClipIndex = -1;
            m_IsTransitioning = false;
        }
    } else {
        currentClip->SamplePose(m_CurrentTime, m_Skeleton);
    }

    m_Skeleton.ComputeTransforms();
}

const std::string& AnimationController::GetCurrentClipName() const {
    static const std::string none = "None";
    if (m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Clips.size()) {
        return m_Clips[m_CurrentClipIndex]->Name;
    }
    return none;
}

} // namespace Hela
