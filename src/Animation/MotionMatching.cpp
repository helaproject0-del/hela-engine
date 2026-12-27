#include "MotionMatching.h"
#include "../Physics/PhysicsEngine.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <limits>
#include <filesystem>
#include <cstdlib>
#include <chrono>

namespace Hela {

// =============================================================================
// Two-Bone IK Solver Implementation
// =============================================================================
bool TwoBoneIKSolver::Solve(const Vec3& rootPos, const Vec3& targetPos, const Vec3& poleVector,
                           float length1, float length2,
                           Vec3& outMidPos, Quat& outRootRot, Quat& outMidRot) {
    Vec3 toTarget = targetPos - rootPos;
    float dist = toTarget.Length();
    if (dist < 1e-4f) return false;

    // Clamp target within reach
    float maxDist = (length1 + length2) * 0.999f;
    float minDist = std::abs(length1 - length2) * 1.001f;
    float clampedDist = std::clamp(dist, minDist, maxDist);

    // Law of cosines for triangle
    float cosAngle1 = (length1 * length1 + clampedDist * clampedDist - length2 * length2) / (2.0f * length1 * clampedDist);
    cosAngle1 = std::clamp(cosAngle1, -1.0f, 1.0f);
    float angle1 = std::acos(cosAngle1);

    float cosAngle2 = (length1 * length1 + length2 * length2 - clampedDist * clampedDist) / (2.0f * length1 * length2);
    cosAngle2 = std::clamp(cosAngle2, -1.0f, 1.0f);
    float angle2 = std::acos(cosAngle2);

    // Compute plane normal using pole vector
    Vec3 dir = toTarget.Normalized();
    Vec3 poleDir = (poleVector - rootPos).Normalized();
    Vec3 normal = Vec3::Cross(dir, poleDir).Normalized();
    if (normal.LengthSquared() < 1e-4f) {
        normal = Vec3(0.0f, 1.0f, 0.0f);
    }
    Vec3 bendDir = Vec3::Cross(normal, dir).Normalized();

    outMidPos = rootPos + dir * (std::cos(angle1) * length1) + bendDir * (std::sin(angle1) * length1);
    outRootRot = Quat::FromAxisAngle(normal, angle1);
    outMidRot = Quat::FromAxisAngle(normal, -(PI - angle2));
    return true;
}

bool TwoBoneIKSolver::Solve(const Vec3& root, const Vec3& mid, const Vec3& end, const Vec3& target,
                           const Vec3& poleHint, Vec3& outMid, Vec3& outEnd) {
    float l1 = (mid - root).Length();
    float l2 = (end - mid).Length();
    Vec3 toT = target - root;
    float d = std::clamp(toT.Length(), 0.001f, l1 + l2 - 0.001f);
    Vec3 dir = toT.Normalized();

    float cosA = std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
    float a = std::acos(cosA);

    Vec3 pole = poleHint - dir * Vec3::Dot(poleHint, dir);
    pole = pole.Normalized();
    if (pole.LengthSquared() < 1e-6f) return false;

    outMid = root + (dir * std::cos(a) + pole * std::sin(a)) * l1;
    outEnd = root + dir * d;
    return true;
}

bool TwoBoneIKSolver::SolveRotations(const Vec3& root, const Vec3& mid, const Vec3& end,
                                    const Vec3& target, const Vec3& poleHint,
                                    Quat& outUpperRotOffset, Quat& outLowerRotOffset) {
    Vec3 ikMid, ikEnd;
    if (!Solve(root, mid, end, target, poleHint, ikMid, ikEnd)) {
        outUpperRotOffset = Quat::Identity();
        outLowerRotOffset = Quat::Identity();
        return false;
    }

    Vec3 origUpper = (mid - root).Normalized();
    Vec3 ikUpper = (ikMid - root).Normalized();
    Vec3 origLower = (end - mid).Normalized();
    Vec3 ikLower = (ikEnd - ikMid).Normalized();

    auto rotBetween = [](const Vec3& u, const Vec3& v) -> Quat {
        float dot = Vec3::Dot(u, v);
        if (dot >= 0.9999f) return Quat::Identity();
        if (dot <= -0.9999f) {
            Vec3 axis = Vec3::Cross({1.0f, 0.0f, 0.0f}, u);
            if (axis.LengthSquared() < 0.01f) axis = Vec3::Cross({0.0f, 1.0f, 0.0f}, u);
            return Quat::FromAxisAngle(axis.Normalized(), PI);
        }
        Vec3 axis = Vec3::Cross(u, v);
        float s = std::sqrt((1.0f + dot) * 2.0f);
        float invS = 1.0f / s;
        return Quat(s * 0.5f, axis.x * invS, axis.y * invS, axis.z * invS).Normalized();
    };

    outUpperRotOffset = rotBetween(origUpper, ikUpper);
    outLowerRotOffset = rotBetween(origLower, ikLower);
    return true;
}

// =============================================================================
// Inertializer Implementation (Critically Damped Exponential Spring-Damper)
// =============================================================================
void Inertializer::TriggerTransition(const Skeleton& oldPose, const Skeleton& newPose,
                                     const std::vector<Vec3>& oldVelP, const std::vector<Vec3>& newVelP,
                                     const std::vector<Vec3>& oldVelR, const std::vector<Vec3>& newVelR,
                                     float halfLife) {
    m_HalfLife = std::max(halfLife, 0.01f);
    m_BlendDuration = m_HalfLife * 2.5f;
    m_BlendTimer = 0.0f;
    m_IsActive = true;

    size_t count = std::min(oldPose.Bones.size(), newPose.Bones.size());
    m_BoneStates.resize(count);

    for (size_t i = 0; i < count; ++i) {
        // Translation & Linear Velocity Offsets
        m_BoneStates[i].PosOffset = oldPose.Bones[i].LocalTranslation - newPose.Bones[i].LocalTranslation;
        Vec3 vpOld = (i < oldVelP.size()) ? oldVelP[i] : Vec3{0.0f, 0.0f, 0.0f};
        Vec3 vpNew = (i < newVelP.size()) ? newVelP[i] : Vec3{0.0f, 0.0f, 0.0f};
        m_BoneStates[i].VelOffset = vpOld - vpNew;

        // Rotation & Angular Velocity Offsets (using rotation vectors on SO3)
        Quat qRel = oldPose.Bones[i].LocalRotation * newPose.Bones[i].LocalRotation.Conjugate();
        m_BoneStates[i].RotVecOffset = QuatToRotVec(qRel);
        Vec3 vrOld = (i < oldVelR.size()) ? oldVelR[i] : Vec3{0.0f, 0.0f, 0.0f};
        Vec3 vrNew = (i < newVelR.size()) ? newVelR[i] : Vec3{0.0f, 0.0f, 0.0f};
        m_BoneStates[i].AngVelOffset = vrOld - vrNew;

        // Prevent unnatural snapping from extreme pops
        const float maxPosOffset = 0.65f;
        if (m_BoneStates[i].PosOffset.Length() > maxPosOffset) {
            m_BoneStates[i].PosOffset = m_BoneStates[i].PosOffset.Normalized() * maxPosOffset;
        }
    }
}

void Inertializer::TriggerTransition(const Skeleton& oldPose, const Skeleton& newPose,
                                     const std::vector<Vec3>& oldVelocities, const std::vector<Vec3>& newVelocities,
                                     float duration) {
    std::vector<Vec3> emptyR(oldPose.Bones.size(), Vec3{0.0f, 0.0f, 0.0f});
    TriggerTransition(oldPose, newPose, oldVelocities, newVelocities, emptyR, emptyR, duration * 0.6f);
}

void Inertializer::Evaluate(Skeleton& targetSkeleton, float deltaTime) {
    if (!m_IsActive) return;

    m_BlendTimer += deltaTime;
    float y = 2.0f * 0.69314718f / std::max(m_HalfLife, 1e-4f);
    float eq = std::exp(-y * deltaTime);

    float maxResidual = 0.0f;
    size_t count = std::min(targetSkeleton.Bones.size(), m_BoneStates.size());

    for (size_t i = 0; i < count; ++i) {
        BoneInertialState& state = m_BoneStates[i];

        // Second-order critically damped spring decay for translation
        SpringDecay(state.PosOffset, state.VelOffset, y, eq, deltaTime);
        // Second-order critically damped spring decay for rotation vector
        SpringDecay(state.RotVecOffset, state.AngVelOffset, y, eq, deltaTime);

        targetSkeleton.Bones[i].LocalTranslation += state.PosOffset;
        targetSkeleton.Bones[i].LocalRotation = (QuatFromRotVec(state.RotVecOffset) * targetSkeleton.Bones[i].LocalRotation).Normalized();
        targetSkeleton.Bones[i].LocalTransform = Mat4::Translation(targetSkeleton.Bones[i].LocalTranslation) *
                                                targetSkeleton.Bones[i].LocalRotation.ToMat4() *
                                                Mat4::Scale(targetSkeleton.Bones[i].LocalScale);

        float residual = state.PosOffset.Length() + state.RotVecOffset.Length();
        if (residual > maxResidual) maxResidual = residual;
    }

    if (maxResidual < 1e-4f || m_BlendTimer > m_BlendDuration * 2.0f) {
        m_IsActive = false;
        m_BlendTimer = 0.0f;
    }
}

// =============================================================================
// Trajectory Generator Implementation
// =============================================================================
void TrajectoryGenerator::Update(float deltaTime, const Vec3& worldPos, const Vec3& worldVelocity,
                                 const Vec3& inputStickDir, float desiredMaxSpeed, float currentFacingYaw) {
    m_CurrentWorldPos = worldPos;
    m_CurrentWorldVelocity = worldVelocity;
    m_CurrentFacingYaw = currentFacingYaw;

    float stickMag = inputStickDir.Length();
    Vec3 desiredVelocity = (stickMag > 0.05f) ? (inputStickDir.Normalized() * (stickMag * desiredMaxSpeed)) : Vec3(0.0f, 0.0f, 0.0f);

    float desiredFacingYaw = currentFacingYaw;
    if (stickMag > 0.05f) {
        desiredFacingYaw = ToDegrees(std::atan2(inputStickDir.x, -inputStickDir.z));
    }

    // Critically damped simulation forward in time (0.2s, 0.5s, 1.0s)
    std::vector<float> horizons = {0.20f, 0.50f, 1.00f};
    auto pred = PredictTrajectory(worldVelocity, ToRadians(currentFacingYaw),
                                  desiredVelocity, ToRadians(desiredFacingYaw),
                                  horizons, m_Responsiveness, m_Responsiveness * 1.15f);

    for (int h = 0; h < 3; ++h) {
        m_Trajectory.Future[h].Position = {pred.LocalPos[h].x, -pred.LocalPos[h].z};
        m_Trajectory.Future[h].Direction = {pred.LocalDir[h].x, -pred.LocalDir[h].z};
        m_Trajectory.Future[h].Speed = desiredVelocity.Length();
    }

    // Past history horizons: t = -0.2s, -0.4s
    static const float histTimes[2] = { -0.20f, -0.40f };
    float rad = ToRadians(currentFacingYaw);
    float cosY = std::cos(-rad), sinY = std::sin(-rad);
    auto worldToLocal2D = [cosY, sinY](const Vec3& v) -> Vec2 {
        return { v.x * cosY - v.z * sinY, v.x * sinY + v.z * cosY };
    };

    for (int h = 0; h < 2; ++h) {
        Vec3 histPos = worldPos + worldVelocity * histTimes[h];
        Vec3 relHist = histPos - worldPos;
        m_Trajectory.History[h].Position = worldToLocal2D(relHist);
        m_Trajectory.History[h].Direction = {0.0f, 1.0f};
        m_Trajectory.History[h].Speed = worldVelocity.Length();
    }
}

// =============================================================================
// Motion Database & Search Engine Implementation
// =============================================================================
void MotionDatabase::BuildStandardLocomotionLibrary(Skeleton& skeleton) {
    m_Samples.clear();
    m_Clips.clear();
    m_ReferenceSkeleton = skeleton;

    // Helper to generate rich procedural locomotion clip with authentic root motion arcs
    auto makeGaitClip = [&](const std::string& name, float speed, float cycleTime,
                            float stride, float lift, float yawRate = 0.0f,
                            bool loop = true, float duration = 0.0f) -> std::shared_ptr<AnimationClip> {
        float dur = duration > 0.0f ? duration : cycleTime;
        auto clip = std::make_shared<AnimationClip>(name, dur, m_Config.SampleRate);

        std::unordered_map<std::string, BoneTrack> tracks;
        for (const auto& b : skeleton.Bones) {
            BoneTrack tr;
            tr.BoneName = b.Name;
            tr.BoneIndex = b.ID;
            tracks[b.Name] = tr;
        }

        const float rate = m_Config.SampleRate;
        int n = std::max(2, static_cast<int>(std::round(dur * rate))) + 1;

        for (int i = 0; i < n; ++i) {
            float t = std::min(dur, static_cast<float>(i) / rate);
            float ph = (t / cycleTime) * 2.0f * PI;
            float moving = stride > 0.0f ? 1.0f : 0.0f;
            float s = std::sin(ph);
            float cph = std::cos(ph);

            // 1. Pelvis Root (Height bounce, lateral sway, yaw arc)
            Vec3 pelvisPos = {0.0f, 0.95f - 0.032f * moving * std::abs(cph), 0.0f};
            Quat pelvisRot = Quat::FromEuler(0.04f * moving, -0.06f * s * moving, 0.02f * cph * moving);

            // Circular Yaw Arc integration for curved turns
            if (std::abs(yawRate) > 1e-4f) {
                pelvisRot = Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, yawRate * t) * pelvisRot;
            }

            tracks["Pelvis"].PositionKeys.push_back({t, pelvisPos});
            tracks["Pelvis"].RotationKeys.push_back({t, pelvisRot});

            // 2. Spine & Chest (Thoracic counter-twist)
            tracks["Spine"].RotationKeys.push_back({t, Quat::FromEuler(-0.02f * moving, 0.04f * s * moving, 0.0f)});
            tracks["Chest"].RotationKeys.push_back({t, Quat::FromEuler(0.03f * moving, 0.05f * s * moving, 0.0f)});
            tracks["Neck"].RotationKeys.push_back({t, Quat::Identity()});
            tracks["Head"].RotationKeys.push_back({t, Quat::FromEuler(-0.02f * moving, -0.03f * s * moving, 0.0f)});

            // 3. Lower Body Leg Cadence (Thigh pitch, Calf flexion, Foot plantar/dorsiflexion)
            float hipScale = stride > 0.01f ? (stride / 0.28f) : 1.0f;
            float liftScale = lift > 0.01f ? (lift / 0.10f) : 1.0f;

            tracks["Thigh_L"].RotationKeys.push_back({t, Quat::FromEuler(0.42f * s * hipScale, 0.0f, 0.0f)});
            tracks["Thigh_R"].RotationKeys.push_back({t, Quat::FromEuler(-0.42f * s * hipScale, 0.0f, 0.0f)});

            float calfBendL = (s > 0.0f ? (0.60f * s * liftScale) : 0.08f);
            float calfBendR = (s < 0.0f ? (0.60f * (-s) * liftScale) : 0.08f);
            tracks["Calf_L"].RotationKeys.push_back({t, Quat::FromEuler(calfBendL, 0.0f, 0.0f)});
            tracks["Calf_R"].RotationKeys.push_back({t, Quat::FromEuler(calfBendR, 0.0f, 0.0f)});

            tracks["Foot_L"].RotationKeys.push_back({t, Quat::FromEuler(-0.16f * s * moving, 0.0f, 0.0f)});
            tracks["Foot_R"].RotationKeys.push_back({t, Quat::FromEuler(0.16f * s * moving, 0.0f, 0.0f)});

            // 4. Upper Body Arm Swing (Natural arm opposition to leg motion)
            tracks["Clavicle_L"].RotationKeys.push_back({t, Quat::Identity()});
            tracks["Clavicle_R"].RotationKeys.push_back({t, Quat::Identity()});

            tracks["UpperArm_L"].RotationKeys.push_back({t, Quat::FromEuler(-0.38f * s * hipScale, 0.0f, -0.08f)});
            tracks["UpperArm_R"].RotationKeys.push_back({t, Quat::FromEuler(0.38f * s * hipScale, 0.0f, 0.08f)});

            tracks["LowerArm_L"].RotationKeys.push_back({t, Quat::FromEuler(-0.32f, 0.0f, 0.0f)});
            tracks["LowerArm_R"].RotationKeys.push_back({t, Quat::FromEuler(-0.32f, 0.0f, 0.0f)});

            tracks["Hand_L"].RotationKeys.push_back({t, Quat::Identity()});
            tracks["Hand_R"].RotationKeys.push_back({t, Quat::Identity()});
        }

        for (auto& pair : tracks) {
            clip->Tracks.push_back(std::move(pair.second));
        }
        return clip;
    };

    // -------------------------------------------------------------------------
    // Compile Procedural Locomotion Library Clips
    // -------------------------------------------------------------------------
    m_Clips.push_back(makeGaitClip("Hero_Idle", 0.0f, 2.0f, 0.0f, 0.0f));
    m_Clips.push_back(makeGaitClip("Hero_Walk", 1.4f, 1.0f, 0.28f, 0.10f));
    m_Clips.push_back(makeGaitClip("Hero_Run", 4.0f, 0.70f, 0.55f, 0.22f));
    m_Clips.push_back(makeGaitClip("Hero_WalkTurn_L", 1.4f, 1.0f, 0.28f, 0.10f, 1.20f, false, 1.50f));
    m_Clips.push_back(makeGaitClip("Hero_WalkTurn_R", 1.4f, 1.0f, 0.28f, 0.10f, -1.20f, false, 1.50f));
    m_Clips.push_back(makeGaitClip("Hero_RunTurn_L", 4.0f, 0.70f, 0.55f, 0.22f, 1.00f, false, 1.40f));
    m_Clips.push_back(makeGaitClip("Hero_RunTurn_R", 4.0f, 0.70f, 0.55f, 0.22f, -1.00f, false, 1.40f));

    // Dynamic Turnaround & Braking Clips
    m_Clips.push_back(makeGaitClip("Hero_Pivot_180", -1.5f, 0.45f, 0.40f, 0.15f, 0.0f, false, 0.45f));
    m_Clips.push_back(makeGaitClip("Hero_Plant_Stop", 0.2f, 0.40f, 0.10f, 0.05f, 0.0f, false, 0.40f));

    // =========================================================================
    // Dense Feature Extraction across all Locomotion Clips at 30 Hz
    // =========================================================================
    const float sampleRate = m_Config.SampleRate;
    const float dt = 1.0f / sampleRate;
    std::vector<float> rawFeatures;
    m_VelP.clear();
    m_VelR.clear();

    int footLIdx = skeleton.FindBoneIndex("Foot_L");
    int footRIdx = skeleton.FindBoneIndex("Foot_R");
    int kneeLIdx = skeleton.FindBoneIndex("Calf_L");
    int kneeRIdx = skeleton.FindBoneIndex("Calf_R");
    int hipIdx   = skeleton.FindBoneIndex("Pelvis");

    m_FeatureDim = 15 + 4 * static_cast<int>(m_Config.TrajTimes.size());

    int sampleCounter = 0;
    for (size_t ci = 0; ci < m_Clips.size(); ++ci) {
        const auto& clip = m_Clips[ci];
        int frameCount = std::max(2, static_cast<int>(std::floor(clip->Duration * sampleRate)));

        std::vector<Skeleton> frames(frameCount, skeleton);
        for (int f = 0; f < frameCount; ++f) {
            clip->SamplePose(static_cast<float>(f) * dt, frames[f]);
            frames[f].ComputeTransforms();
        }

        auto getIdx = [frameCount](int f) {
            return std::clamp(f, 0, frameCount - 1);
        };

        float speed = 0.0f;
        if (clip->Name.find("Walk") != std::string::npos) speed = 1.4f;
        else if (clip->Name.find("Run") != std::string::npos) speed = 4.0f;
        else if (clip->Name.find("Pivot") != std::string::npos) speed = -1.5f;
        else if (clip->Name.find("Stop") != std::string::npos) speed = 0.2f;

        float yawRate = 0.0f;
        if (clip->Name.find("Turn_L") != std::string::npos) yawRate = 1.1f;
        else if (clip->Name.find("Turn_R") != std::string::npos) yawRate = -1.1f;

        for (int f = 0; f < frameCount; ++f) {
            float time = static_cast<float>(f) * dt;
            int fn = getIdx(f + 1);
            int fp = getIdx(f - 1);

            MotionSample s;
            s.SampleIndex = sampleCounter++;
            s.ClipIndex = static_cast<int>(ci);
            s.ClipName = clip->Name;
            s.Time = time;
            s.RootLinearSpeed = speed;
            s.RootAngularSpeed = yawRate;

            // Extract Foot & Knee Kinematics
            auto getBonePos = [&](const Skeleton& skel, int idx) -> Vec3 {
                if (idx >= 0 && idx < static_cast<int>(skel.Bones.size())) {
                    const Mat4& m = skel.Bones[idx].ModelTransform;
                    return {m.m[12], m.m[13], m.m[14]};
                }
                return {0.0f, 0.0f, 0.0f};
            };

            s.Pose.LeftFootPos = getBonePos(frames[f], footLIdx);
            s.Pose.RightFootPos = getBonePos(frames[f], footRIdx);
            s.Pose.LeftKneePos = getBonePos(frames[f], kneeLIdx);
            s.Pose.RightKneePos = getBonePos(frames[f], kneeRIdx);

            s.Pose.LeftFootVel = (getBonePos(frames[fn], footLIdx) - getBonePos(frames[fp], footLIdx)) * (sampleRate * 0.5f);
            s.Pose.RightFootVel = (getBonePos(frames[fn], footRIdx) - getBonePos(frames[fp], footRIdx)) * (sampleRate * 0.5f);
            s.Pose.PelvisVel = (getBonePos(frames[fn], hipIdx) - getBonePos(frames[fp], hipIdx)) * (sampleRate * 0.5f);

            s.Pose.LeftFootPlanted = (s.Pose.LeftFootPos.y < 0.12f && s.Pose.LeftFootVel.Length() < 1.0f);
            s.Pose.RightFootPlanted = (s.Pose.RightFootPos.y < 0.12f && s.Pose.RightFootVel.Length() < 1.0f);

            // Compute Predicted Trajectory Horizons
            for (size_t h = 0; h < m_Config.TrajTimes.size(); ++h) {
                float th = m_Config.TrajTimes[h];
                if (std::abs(yawRate) > 1e-4f) {
                    float turnAngle = yawRate * th;
                    s.Trajectory.Future[h].Position = {
                        speed * (std::cos(turnAngle) - 1.0f) / yawRate,
                        speed * std::sin(turnAngle) / yawRate
                    };
                    s.Trajectory.Future[h].Direction = { -std::sin(turnAngle), std::cos(turnAngle) };
                } else {
                    s.Trajectory.Future[h].Position = { 0.0f, speed * th };
                    s.Trajectory.Future[h].Direction = { 0.0f, speed >= 0.0f ? 1.0f : -1.0f };
                }
                s.Trajectory.Future[h].Speed = std::abs(speed);
            }

            // Assemble Raw Feature Vector (27 dimensions)
            std::vector<float> v;
            v.reserve(m_FeatureDim);
            auto push3 = [&](const Vec3& a) { v.push_back(a.x); v.push_back(a.y); v.push_back(a.z); };
            push3(s.Pose.LeftFootPos);
            push3(s.Pose.RightFootPos);
            push3(s.Pose.LeftFootVel);
            push3(s.Pose.RightFootVel);
            push3(s.Pose.PelvisVel);
            for (size_t h = 0; h < m_Config.TrajTimes.size(); ++h) {
                v.push_back(s.Trajectory.Future[h].Position.x);
                v.push_back(s.Trajectory.Future[h].Position.y);
            }
            for (size_t h = 0; h < m_Config.TrajTimes.size(); ++h) {
                v.push_back(s.Trajectory.Future[h].Direction.x);
                v.push_back(s.Trajectory.Future[h].Direction.y);
            }

            rawFeatures.insert(rawFeatures.end(), v.begin(), v.end());
            m_Samples.push_back(s);

            // Calculate joint linear and angular velocities for inertialization
            std::vector<Vec3> vp(skeleton.Bones.size()), vr(skeleton.Bones.size());
            for (size_t j = 0; j < skeleton.Bones.size(); ++j) {
                vp[j] = (frames[fn].Bones[j].LocalTranslation - frames[fp].Bones[j].LocalTranslation) * (sampleRate * 0.5f);
                Quat qRel = frames[fn].Bones[j].LocalRotation * frames[fp].Bones[j].LocalRotation.Conjugate();
                vr[j] = QuatToRotVec(qRel) * (sampleRate * 0.5f);
            }
            m_VelP.push_back(std::move(vp));
            m_VelR.push_back(std::move(vr));
        }
    }

    // =========================================================================
    // Normalization & Metric Weights
    // =========================================================================
    size_t N = m_Samples.size();
    m_Mean.assign(m_FeatureDim, 0.0f);
    m_Scale.assign(m_FeatureDim, 1.0f);
    m_Weights.assign(m_FeatureDim, 1.0f);

    for (int d = 0; d < m_FeatureDim; ++d) {
        double sum = 0.0;
        for (size_t i = 0; i < N; ++i) sum += rawFeatures[i * m_FeatureDim + d];
        m_Mean[d] = static_cast<float>(sum / std::max<size_t>(N, 1));
    }

    auto groupScale = [&](int begin, int end) {
        double sumSq = 0.0;
        size_t cnt = 0;
        for (int d = begin; d < end; ++d) {
            for (size_t i = 0; i < N; ++i) {
                float diff = rawFeatures[i * m_FeatureDim + d] - m_Mean[d];
                sumSq += diff * diff;
                cnt++;
            }
        }
        float sd = static_cast<float>(std::sqrt(sumSq / std::max<size_t>(cnt, 1)));
        if (sd < 1e-4f) sd = 1.0f;
        for (int d = begin; d < end; ++d) m_Scale[d] = sd;
    };

    int nT = static_cast<int>(m_Config.TrajTimes.size());
    groupScale(0, 6);                       // Foot Positions
    groupScale(6, 12);                      // Foot Velocities
    groupScale(12, 15);                     // Pelvis Velocity
    groupScale(15, 15 + 2 * nT);            // Trajectory Positions
    groupScale(15 + 2 * nT, 15 + 4 * nT);   // Trajectory Directions

    for (int d = 0; d < 6; ++d) m_Weights[d] = m_Config.WeightFootPos;
    for (int d = 6; d < 12; ++d) m_Weights[d] = m_Config.WeightFootVel;
    for (int d = 12; d < 15; ++d) m_Weights[d] = m_Config.WeightHipVel;
    for (int d = 15; d < 15 + 2 * nT; ++d) m_Weights[d] = m_Config.WeightTrajPos;
    for (int d = 15 + 2 * nT; d < m_FeatureDim; ++d) m_Weights[d] = m_Config.WeightTrajDir;

    m_Features.resize(rawFeatures.size());
    for (size_t i = 0; i < N; ++i) {
        for (int d = 0; d < m_FeatureDim; ++d) {
            m_Features[i * m_FeatureDim + d] = (rawFeatures[i * m_FeatureDim + d] - m_Mean[d]) / m_Scale[d];
        }
    }

    // =========================================================================
    // Compute AABB Block Bounds for Fast Nearest-Neighbour Pruning
    // =========================================================================
    int B = m_Config.BlockSize;
    size_t numBlocks = (N + B - 1) / B;
    m_Bmin.assign(numBlocks * m_FeatureDim, 1e30f);
    m_Bmax.assign(numBlocks * m_FeatureDim, -1e30f);

    for (size_t i = 0; i < N; ++i) {
        size_t b = i / B;
        for (int d = 0; d < m_FeatureDim; ++d) {
            float val = m_Features[i * m_FeatureDim + d];
            m_Bmin[b * m_FeatureDim + d] = std::min(m_Bmin[b * m_FeatureDim + d], val);
            m_Bmax[b * m_FeatureDim + d] = std::max(m_Bmax[b * m_FeatureDim + d], val);
        }
    }

    std::cout << "[HELA MOTION MATCHING] Locomotion Database compiled: " << m_Samples.size()
              << " frames across " << m_Clips.size() << " clips (" << numBlocks << " AABB pruned blocks)!" << std::endl;
}

int MotionDatabase::SearchBestMatch(const MotionTrajectory& desiredTrajectory, const MotionPoseFeature& currentPose,
                                    int currentClipIndex, float currentTime,
                                    float& outCost, float& outTrajCost, float& outPoseCost) const {
    if (m_Samples.empty()) {
        outCost = outTrajCost = outPoseCost = 0.0f;
        return 0;
    }

    // Assemble raw query vector
    std::vector<float> qRaw;
    qRaw.reserve(m_FeatureDim);
    auto push3 = [&](const Vec3& a) { qRaw.push_back(a.x); qRaw.push_back(a.y); qRaw.push_back(a.z); };
    push3(currentPose.LeftFootPos);
    push3(currentPose.RightFootPos);
    push3(currentPose.LeftFootVel);
    push3(currentPose.RightFootVel);
    push3(currentPose.PelvisVel);
    for (size_t h = 0; h < m_Config.TrajTimes.size(); ++h) {
        qRaw.push_back(desiredTrajectory.Future[h].Position.x);
        qRaw.push_back(desiredTrajectory.Future[h].Position.y);
    }
    for (size_t h = 0; h < m_Config.TrajTimes.size(); ++h) {
        qRaw.push_back(desiredTrajectory.Future[h].Direction.x);
        qRaw.push_back(desiredTrajectory.Future[h].Direction.y);
    }

    // Preserve planted-foot continuity during matching. The pose vector already
    // carries foot positions/velocities, but an explicit contact penalty prevents
    // a numerically close frame from switching support legs and causing foot pops.
    auto footContactPenalty = [&](const MotionSample& sample) {
        float penalty = 0.0f;
        if (sample.Pose.LeftFootPlanted != currentPose.LeftFootPlanted) penalty += m_Config.WeightContactMismatch;
        if (sample.Pose.RightFootPlanted != currentPose.RightFootPlanted) penalty += m_Config.WeightContactMismatch;
        return penalty;
    };

    // Keep the selected frame in the same locomotion regime as the query. A
    // pose can be geometrically close while still being the wrong speed or turn
    // direction, which is a common source of braking pops and foot skating.
    auto locomotionConsistencyPenalty = [&](const MotionSample& sample) {
        const float desiredSpeed = desiredTrajectory.Future[0].Speed;
        const float speedError = std::abs(std::abs(sample.RootLinearSpeed) - desiredSpeed);
        const float desiredTurn = desiredTrajectory.Future[2].Direction.x;
        const float sampleTurn = std::sin(sample.RootAngularSpeed *
                                          (m_Config.TrajTimes.empty() ? 1.0f : m_Config.TrajTimes.back()));
        const float turnError = std::abs(sampleTurn - desiredTurn);
        return m_Config.WeightSpeedMismatch * speedError * speedError +
               m_Config.WeightTurnMismatch * turnError * turnError;
    };

    // Normalize query vector
    std::vector<float> q(m_FeatureDim);
    for (int d = 0; d < m_FeatureDim; ++d) {
        q[d] = (qRaw[d] - m_Mean[d]) / m_Scale[d];
    }

    // Find current frame continuation cost
    int curFrame = -1;
    float bestCurDist = 1e30f;
    for (size_t i = 0; i < m_Samples.size(); ++i) {
        if (m_Samples[i].ClipIndex == currentClipIndex) {
            float dist = std::abs(m_Samples[i].Time - currentTime);
            if (dist < bestCurDist) {
                bestCurDist = dist;
                curFrame = static_cast<int>(i);
            }
        }
    }

    float continuationCost = std::numeric_limits<float>::max();
    if (curFrame >= 0) {
        continuationCost = 0.0f;
        const float* f = &m_Features[curFrame * m_FeatureDim];
        for (int d = 0; d < m_FeatureDim; ++d) {
            float diff = q[d] - f[d];
            continuationCost += m_Weights[d] * diff * diff;
        }
        continuationCost += footContactPenalty(m_Samples[curFrame]);
        continuationCost += locomotionConsistencyPenalty(m_Samples[curFrame]);
    }

    // AABB Block-Pruned Search
    float bestCost = std::numeric_limits<float>::max();
    int bestIdx = curFrame >= 0 ? curFrame : 0;
    size_t N = m_Samples.size();
    int B = m_Config.BlockSize;
    size_t numBlocks = (N + B - 1) / B;

    for (size_t b = 0; b < numBlocks; ++b) {
        // Lower bound distance to bounding box
        float lb = 0.0f;
        for (int d = 0; d < m_FeatureDim; ++d) {
            float lo = m_Bmin[b * m_FeatureDim + d];
            float hi = m_Bmax[b * m_FeatureDim + d];
            float e = 0.0f;
            if (q[d] < lo) e = lo - q[d];
            else if (q[d] > hi) e = q[d] - hi;
            lb += m_Weights[d] * e * e;
            if (lb >= bestCost) break;
        }
        if (lb >= bestCost) continue; // Skip entire block!

        size_t start = b * B;
        size_t end = std::min(N, start + B);
        for (size_t i = start; i < end; ++i) {
            const auto& s = m_Samples[i];
            if (s.ClipIndex == currentClipIndex && std::abs(s.Time - currentTime) < m_Config.IgnoreRangeSec) {
                continue; // Ignore frames close to current playback time in same clip
            }

            float c = 0.0f;
            const float* f = &m_Features[i * m_FeatureDim];
            for (int d = 0; d < m_FeatureDim; ++d) {
                float diff = q[d] - f[d];
                c += m_Weights[d] * diff * diff;
            }
            c += footContactPenalty(s);
            c += locomotionConsistencyPenalty(s);

            if (c < bestCost) {
                bestCost = c;
                bestIdx = static_cast<int>(i);
            }
        }
    }

    // Apply Transition Margin Hysteresis: new match must beat current continuation cost
    if (curFrame >= 0 && (bestCost + m_Config.TransitionMargin >= continuationCost)) {
        bestIdx = curFrame;
        bestCost = continuationCost;
    }

    // Break down costs for ImGui HUD
    float trajCost = 0.0f, poseCost = 0.0f;
    const float* fBest = &m_Features[bestIdx * m_FeatureDim];
    for (int d = 0; d < 15; ++d) {
        float diff = q[d] - fBest[d];
        poseCost += m_Weights[d] * diff * diff;
    }
    for (int d = 15; d < m_FeatureDim; ++d) {
        float diff = q[d] - fBest[d];
        trajCost += m_Weights[d] * diff * diff;
    }

    outCost = bestCost;
    outTrajCost = trajCost;
    outPoseCost = poseCost;
    return bestIdx;
}

// =============================================================================
// Motion Matching Controller Implementation
// =============================================================================
MotionMatchingController::MotionMatchingController() {
    Initialize();
}

void MotionMatchingController::Initialize() {
    m_Skeleton.Bones.clear();
    m_Skeleton.BoneMapping.clear();

    // Standard Humanoid 19-Bone Skeletal Rig
    int pelvis   = m_Skeleton.AddBone("Pelvis", -1, Mat4::Translation({0.0f, -0.95f, 0.0f}));
    int spine    = m_Skeleton.AddBone("Spine", pelvis, Mat4::Translation({0.0f, -0.22f, 0.0f}));
    int chest    = m_Skeleton.AddBone("Chest", spine, Mat4::Translation({0.0f, -0.32f, 0.0f}));
    int neck     = m_Skeleton.AddBone("Neck", chest, Mat4::Translation({0.0f, -0.22f, 0.0f}));
    int head     = m_Skeleton.AddBone("Head", neck, Mat4::Translation({0.0f, -0.16f, 0.0f}));

    int clavL    = m_Skeleton.AddBone("Clavicle_L", chest, Mat4::Translation({-0.18f, -0.05f, 0.0f}));
    int armL     = m_Skeleton.AddBone("UpperArm_L", clavL, Mat4::Translation({-0.28f, 0.0f, 0.0f}));
    int foreL    = m_Skeleton.AddBone("LowerArm_L", armL, Mat4::Translation({-0.28f, 0.0f, 0.0f}));
    int handL    = m_Skeleton.AddBone("Hand_L", foreL, Mat4::Translation({-0.12f, 0.0f, 0.0f}));

    int clavR    = m_Skeleton.AddBone("Clavicle_R", chest, Mat4::Translation({0.18f, -0.05f, 0.0f}));
    int armR     = m_Skeleton.AddBone("UpperArm_R", clavR, Mat4::Translation({0.28f, 0.0f, 0.0f}));
    int foreR    = m_Skeleton.AddBone("LowerArm_R", armR, Mat4::Translation({0.28f, 0.0f, 0.0f}));
    int handR    = m_Skeleton.AddBone("Hand_R", foreR, Mat4::Translation({0.12f, 0.0f, 0.0f}));

    int thighL   = m_Skeleton.AddBone("Thigh_L", pelvis, Mat4::Translation({-0.14f, 0.0f, 0.0f}));
    int calfL    = m_Skeleton.AddBone("Calf_L", thighL, Mat4::Translation({0.0f, -0.42f, 0.0f}));
    int footL    = m_Skeleton.AddBone("Foot_L", calfL, Mat4::Translation({0.0f, -0.40f, 0.0f}));

    int thighR   = m_Skeleton.AddBone("Thigh_R", pelvis, Mat4::Translation({0.14f, 0.0f, 0.0f}));
    int calfR    = m_Skeleton.AddBone("Calf_R", thighR, Mat4::Translation({0.0f, -0.42f, 0.0f}));
    int footR    = m_Skeleton.AddBone("Foot_R", calfR, Mat4::Translation({0.0f, -0.40f, 0.0f}));

    // The procedural "Ember" locomotion library is expensive to synthesize and is only
    // used as a fallback when the Motorica dataset is unavailable, so defer it until we
    // know whether Motorica loaded successfully.
    m_BoneVelocitiesP.resize(m_Skeleton.Bones.size(), Vec3(0.0f, 0.0f, 0.0f));
    m_BoneVelocitiesR.resize(m_Skeleton.Bones.size(), Vec3(0.0f, 0.0f, 0.0f));
    m_PreviousBonePositions.resize(m_Skeleton.Bones.size(), Vec3(0.0f, 0.0f, 0.0f));
    m_PreviousBoneRotations.resize(m_Skeleton.Bones.size(), Quat::Identity());

    m_CurrentClipIndex = 0;
    m_CurrentClipName = "Hero_Idle";
    m_CurrentClipTime = 0.0f;

    // -------------------------------------------------------------------------
    // Load Ember Engine / Motorica MM Dataset v1 + UE5 Manny Retargeter
    // -------------------------------------------------------------------------
    std::string empPath = "assets/motion/motorica.emp";
    std::string emmPath = std::filesystem::exists("assets/models/player/ue5_manny/manny.emm")
                              ? "assets/models/player/ue5_manny/manny.emm"
                              : "assets/models/manny.emm";

    if (std::filesystem::exists(empPath) && std::filesystem::exists(emmPath)) {
        if (m_MotoricaPack.load(empPath.c_str()) && m_MannySkinnedModel.load(emmPath.c_str())) {
            // Keep Motion Matching strictly single-performer continuous (motorica.emp, 252 clips)
            // so locomotion strides never cut awkwardly across unrelated mocap actors.
            m_HasParkourPack = false;
            m_MotoricaCfg.rootJoint = 0;
            m_MotoricaCfg.hipJoint = std::max(0, m_MotoricaPack.joint("Hips"));
            m_MotoricaCfg.leftFoot = std::max(0, m_MotoricaPack.joint("LeftFoot"));
            m_MotoricaCfg.rightFoot = std::max(0, m_MotoricaPack.joint("RightFoot"));
            m_MotoricaCfg.sampleRate = 30.0f;
            m_MotoricaCfg.wFootPos = 1.15f;
            m_MotoricaCfg.wFootVel = 0.85f;
            m_MotoricaCfg.wHipVel  = 0.70f;
            m_MotoricaCfg.wTrajPos = 1.85f;
            m_MotoricaCfg.wTrajDir = 1.35f;
            m_MotoricaCfg.wContactMismatch = 1.85f;
            m_MotoricaCfg.searchInterval = 0.08f;
            m_MotoricaCfg.transitionMargin = 0.26f;
            m_MotoricaCfg.ignoreRangeSec = 0.30f;
            m_MotoricaCfg.inertHalflife = 0.18f;
            m_MotoricaCfg.warpMinRate = 0.88f;
            m_MotoricaCfg.warpMaxRate = 1.15f;
            m_MotoricaCfg.warpResponse = 5.0f;
            m_MotoricaDB.build(m_MotoricaPack.skeleton, m_MotoricaPack.ptrs, m_MotoricaCfg);
            int idleClip = m_MotoricaPack.clip("idle/idle_loop/Idle_Loop");
            if (idleClip < 0) idleClip = std::max(0, m_MotoricaPack.clip("idle/idle1"));
            m_MotoricaMatcher.init(&m_MotoricaPack.skeleton, &m_MotoricaDB, idleClip);
            m_SmoothedVisualYaw = m_MotoricaMatcher.yaw;
            m_MotoricaFootIK.init(m_MotoricaPack.skeleton);
            m_MannyRetarget.init(m_MannySkinnedModel, m_MotoricaPack.skeleton);
            {
                std::vector<Mat4> tposePalette;
                m_MannyRetarget.evaluate(Motorica::bindPose(m_MotoricaPack.skeleton), tposePalette, &m_MannyTPoseGlobals);
            }
            auto rootSpeed = [&](const char* name, float fallback) {
                int c = m_MotoricaPack.clip(name);
                if (c < 0) return fallback;
                const Motorica::AnimClip& a = *m_MotoricaPack.owned[c];
                const auto& v = a.channels[0].pos.values;
                if (v.size() < 2) return fallback;
                Motorica::Vec3 d = v.back() - v.front();
                d.y = 0.0f;
                return d.length() / std::max(a.duration, 1e-3f);
            };
            m_MotoricaWalkSpeed   = 1.30f;
            m_MotoricaRunSpeed    = 4.00f;
            m_MotoricaSprintSpeed = 6.00f;

            // Measure exact Motorica raw skeleton leg length (UpLeg -> Leg -> Foot) for 1:1 stride-ratio matching
            {
                const Motorica::Pose bp = Motorica::bindPose(m_MotoricaPack.skeleton);
                std::vector<Motorica::Mat4> bg;
                Motorica::computeSkinMatrices(m_MotoricaPack.skeleton, bp, &bg);
                auto findJ = [&](const char* a, const char* b) {
                    int idx = m_MotoricaPack.joint(a);
                    return (idx >= 0) ? idx : m_MotoricaPack.joint(b);
                };
                const int iUL = findJ("LeftUpLeg", "left_upleg");
                const int iLL = findJ("LeftLeg", "left_leg");
                const int iFL = findJ("LeftFoot", "left_foot");
                const int iUR = findJ("RightUpLeg", "right_upleg");
                const int iLR = findJ("RightLeg", "right_leg");
                const int iFR = findJ("RightFoot", "right_foot");
                float sumL = 0.0f;
                int cntL = 0;
                if (iUL >= 0 && iLL >= 0 && iFL >= 0) {
                    const Motorica::Vec3 pU = Motorica::jointPos(bg[iUL]);
                    const Motorica::Vec3 pK = Motorica::jointPos(bg[iLL]);
                    const Motorica::Vec3 pF = Motorica::jointPos(bg[iFL]);
                    sumL += (pK - pU).length() + (pF - pK).length();
                    ++cntL;
                }
                if (iUR >= 0 && iLR >= 0 && iFR >= 0) {
                    const Motorica::Vec3 pU = Motorica::jointPos(bg[iUR]);
                    const Motorica::Vec3 pK = Motorica::jointPos(bg[iLR]);
                    const Motorica::Vec3 pF = Motorica::jointPos(bg[iFR]);
                    sumL += (pK - pU).length() + (pF - pK).length();
                    ++cntL;
                }
                if (cntL > 0 && (sumL / static_cast<float>(cntL)) > 0.25f) {
                    m_MotoricaLegLength = sumL / static_cast<float>(cntL);
                }
            }

            m_MotoricaRenderPose = m_MotoricaMatcher.pose;
            m_MannyRetarget.evaluate(m_MotoricaRenderPose, m_MannySkinPalette, &m_MannyBoneGlobals);
            m_Database.SetExternalSampleCount(m_MotoricaDB.frames.size());
            m_HasMotorica = true;

            // Optional offline audit of the motion database (HELA_MM_DEBUG=1).
            // Prints the root/trajectory convention of representative clips so a
            // coordinate-frame mismatch can be spotted in the log.
            if (const char* mmDebugEnv = std::getenv("HELA_MM_DEBUG")) {
                if (mmDebugEnv[0] != '\0' && mmDebugEnv[0] != '0') {
                    auto dumpClip = [&](const char* name) {
                        int c = m_MotoricaPack.clip(name);
                        if (c < 0) {
                            std::cout << "[HELA MMDBG] missing clip '" << name << "'" << std::endl;
                            return;
                        }
                        const Motorica::AnimClip& clip = *m_MotoricaPack.owned[c];
                        auto rootAt = [&](float t, Motorica::Vec3& p, float& y) {
                            Motorica::Pose tmp = Motorica::bindPose(m_MotoricaPack.skeleton);
                            clip.sample(t, tmp);
                            p = tmp.t[m_MotoricaCfg.rootJoint];
                            y = Motorica::quatYaw(tmp.r[m_MotoricaCfg.rootJoint]);
                        };
                        Motorica::Vec3 p0{}, p1{};
                        float y0 = 0.0f, y1 = 0.0f;
                        rootAt(0.0f, p0, y0);
                        const float mid = clip.duration * 0.5f;
                        rootAt(mid, p1, y1);
                        const Motorica::Vec3 d = Motorica::rotateY(p1 - p0, -y0);
                        std::cout << "[HELA MMDBG] clip='" << name << "' dur=" << clip.duration
                                  << " rootYawDeg=" << (y0 * 57.29578f)
                                  << " yawDeltaDeg=" << (Motorica::wrapAngle(y1 - y0) * 57.29578f)
                                  << " localDisp=(" << d.x << "," << d.z << ")"
                                  << " worldDisp=(" << (p1.x - p0.x) << "," << (p1.z - p0.z) << ")"
                                  << std::endl;
                        int fr = m_MotoricaDB.frameIndexFor(c, mid);
                        if (fr >= 0 && fr < static_cast<int>(m_MotoricaDB.frames.size())) {
                            const int dim = m_MotoricaDB.dim;
                            const float* f = &m_MotoricaDB.features[static_cast<size_t>(fr) * dim];
                            auto denorm = [&](int d) { return f[d] * m_MotoricaDB.scale[d] + m_MotoricaDB.mean[d]; };
                            const int nT = static_cast<int>(m_MotoricaCfg.trajTimes.size());
                            std::cout << "[HELA MMDBG]   dbTrajPos=";
                            for (int k = 0; k < nT; ++k)
                                std::cout << "(" << denorm(15 + 2 * k) << "," << denorm(16 + 2 * k) << ")";
                            std::cout << " dbTrajDir=";
                            for (int k = 0; k < nT; ++k)
                                std::cout << "(" << denorm(15 + 2 * nT + 2 * k) << ","
                                          << denorm(16 + 2 * nT + 2 * k) << ")";
                            std::cout << " footL=(" << denorm(0) << "," << denorm(1) << "," << denorm(2) << ")"
                                      << " footR=(" << denorm(3) << "," << denorm(4) << "," << denorm(5) << ")"
                                      << std::endl;
                        }
                    };
                    dumpClip("walking/loops/Walk_Fwd_Loop");
                    dumpClip("running/loops/Run_Fwd_Loop");
                    dumpClip("walking/strafe/Walk_Strafe_Square_StartStop_Shuffles_CW");
                    dumpClip("running/strafe/Run_Strafe_Square_StartStop_Shuffles_CCW");
                    dumpClip("idle/idle_loop/Idle_Loop");

                    // Straight-forward probe: which clips does the database consider best?
                    const int nT = static_cast<int>(m_MotoricaCfg.trajTimes.size());
                    auto probe = [&](const char* label, Motorica::Vec3 desiredVel) {
                        std::vector<float> raw(m_MotoricaDB.dim, 0.0f);
                        for (int d = 0; d < 15; ++d) raw[d] = m_MotoricaDB.mean[d];
                        auto traj = Motorica::predictTrajectory({0.0f, 0.0f, 0.0f}, 0.0f, desiredVel, 0.0f,
                                                               m_MotoricaCfg.trajTimes, 9.0f, 9.0f);
                        for (int k = 0; k < nT; ++k) {
                            raw[15 + 2 * k] = traj.localPos[k].x;
                            raw[15 + 2 * k + 1] = traj.localPos[k].z;
                            raw[15 + 2 * nT + 2 * k] = traj.localDir[k].x;
                            raw[15 + 2 * nT + 2 * k + 1] = traj.localDir[k].z;
                        }
                        auto q = m_MotoricaDB.normalizeQuery(raw);
                        int bestIdx[3] = {-1, -1, -1};
                        float bestCost[3] = {1e30f, 1e30f, 1e30f};
                        for (size_t i = 0; i < m_MotoricaDB.frames.size(); ++i) {
                            float c = m_MotoricaDB.cost(q, i);
                            if (c < bestCost[0]) {
                                bestCost[2] = bestCost[1]; bestIdx[2] = bestIdx[1];
                                bestCost[1] = bestCost[0]; bestIdx[1] = bestIdx[0];
                                bestCost[0] = c; bestIdx[0] = static_cast<int>(i);
                            } else if (c < bestCost[1]) {
                                bestCost[2] = bestCost[1]; bestIdx[2] = bestIdx[1];
                                bestCost[1] = c; bestIdx[1] = static_cast<int>(i);
                            } else if (c < bestCost[2]) {
                                bestCost[2] = c; bestIdx[2] = static_cast<int>(i);
                            }
                        }
                        std::cout << "[HELA MMDBG] probe '" << label << "' vel=(" << desiredVel.x << ","
                                  << desiredVel.z << ")";
                        for (int k = 0; k < 3; ++k) {
                            if (bestIdx[k] < 0) continue;
                            const auto& fr = m_MotoricaDB.frames[bestIdx[k]];
                            std::cout << " [" << k << "] " << m_MotoricaDB.clips[fr.clip]->name
                                      << " cost=" << bestCost[k];
                        }
                        std::cout << std::endl;
                    };
                    probe("idle", {0.0f, 0.0f, 0.0f});
                    probe("walk_fwd", {0.0f, 0.0f, -1.3f});
                    probe("run_fwd", {0.0f, 0.0f, -4.0f});
                    probe("sprint_fwd", {0.0f, 0.0f, -6.0f});
                    probe("walk_left", {-1.3f, 0.0f, 0.0f});
                }
            }
            if (m_MotoricaMatcher.currentClip >= 0 && m_MotoricaMatcher.currentClip < static_cast<int>(m_MotoricaPack.owned.size())) {
                m_CurrentClipName = m_MotoricaPack.owned[m_MotoricaMatcher.currentClip]->name;
            }

            // Index available UE5 mocap action animations from assets/animations/mocap_ue5
            const std::string mocapDir = "assets/animations/mocap_ue5";
            if (std::filesystem::exists(mocapDir)) {
                for (const auto& entry : std::filesystem::directory_iterator(mocapDir)) {
                    if (entry.is_regular_file() && entry.path().extension() == ".fbx") {
                        std::string stem = entry.path().stem().string();
                        m_MannyActionFiles[stem] = entry.path().string();
                    }
                }
            }

            // Index Universal Animation Library [Standard] packs (UAL1, UAL2, UAL1_RM) for UE5 Manny
            size_t ualClipCount = 0;
            const char* ualPacks[] = {
                "assets/animations/quaternius/UAL1_Standard.fbx",
                "assets/animations/quaternius/UAL2_Standard.fbx"
            };
            for (const char* packPath : ualPacks) {
                if (std::filesystem::exists(packPath)) {
                    auto stacks = Motorica::MannyActionAnimation::listAnimationStacks(packPath);
                    for (const auto& clipName : stacks) {
                        m_MannyActionFiles[clipName] = std::string(packPath) + "|" + clipName;
                        ++ualClipCount;
                    }
                }
            }
            const char* ualRmPath = "assets/animations/quaternius/UAL1_Standard_RM.fbx";
            if (std::filesystem::exists(ualRmPath)) {
                auto rmStacks = Motorica::MannyActionAnimation::listAnimationStacks(ualRmPath);
                for (const auto& clipName : rmStacks) {
                    std::string rmKey = clipName + "_RM";
                    m_MannyActionFiles[rmKey] = std::string(ualRmPath) + "|" + clipName;
                    if (m_MannyActionFiles.find(clipName) == m_MannyActionFiles.end()) {
                        m_MannyActionFiles[clipName] = std::string(ualRmPath) + "|" + clipName;
                    }
                }
            }

            std::cout << "[HELA MOCAP] Indexed " << m_MannyActionFiles.size()
                      << " AAA action animations for HELA Manny (" << ualClipCount
                      << " from Universal Animation Library [Standard])!" << std::endl;
            Motorica::MannyActionAnimation::clearSceneCache();

            std::cout << "[HELA MOTORICA] Loaded Motorica MM Dataset v1 ("
                      << m_MotoricaPack.owned.size() << " clips, "
                      << m_MotoricaDB.frames.size() << " frames, speeds walk="
                      << m_MotoricaWalkSpeed << " run=" << m_MotoricaRunSpeed
                      << " sprint=" << m_MotoricaSprintSpeed << " m/s) + HELA Manny Retargeter ("
                      << m_MannySkinnedModel.bones.size() << " bones)!" << std::endl;
        }
    }

    // Motorica missing or failed -> loud warning + procedural fallback (with a build-time log).
    if (!m_HasMotorica) {
        if (!std::filesystem::exists(empPath)) {
            std::cerr << "[HELA ANIM] WARNING: Motorica dataset NOT found at " << empPath << std::endl;
        } else if (!std::filesystem::exists(emmPath)) {
            std::cerr << "[HELA ANIM] WARNING: Manny model NOT found at " << emmPath << std::endl;
        } else {
            std::cerr << "[HELA ANIM] WARNING: Motorica dataset/model failed to load (corrupt EMP/EMM?)" << std::endl;
        }
        const auto t0 = std::chrono::steady_clock::now();
        m_Database.BuildStandardLocomotionLibrary(m_Skeleton);
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::cout << "[HELA ANIM] Procedural locomotion fallback ready: "
                  << m_Database.GetSampleCount() << " samples in " << ms << " ms" << std::endl;
    }
}

bool MotionMatchingController::PlayMannyAction(const std::string& actionName, bool loop) {
    // Vault/climb actions were bound to V and lunged the player forward using pure
    // animation. They are refused here so no input path, script or editor preview can
    // start that animation again.
    {
        std::string lowerAction = actionName;
        std::transform(lowerAction.begin(), lowerAction.end(), lowerAction.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lowerAction.find("climb") != std::string::npos || lowerAction.find("vault") != std::string::npos) {
            return false;
        }
    }
    return PlayMannyActionInternal(actionName, loop, true, 0.0f);
}

bool MotionMatchingController::PlayMannyActionInternal(const std::string& actionName, bool loop, bool isManual, float minLockSec) {
    if (!m_HasMotorica || m_MannyActionFiles.empty()) return false;

    std::string key = actionName;
    auto fileIt = m_MannyActionFiles.find(key);
    if (fileIt == m_MannyActionFiles.end()) {
        std::string target = actionName;
        std::transform(target.begin(), target.end(), target.begin(), ::tolower);
        for (const auto& [name, path] : m_MannyActionFiles) {
            std::string n = name;
            std::transform(n.begin(), n.end(), n.begin(), ::tolower);
            if (n == target) {
                key = name;
                fileIt = m_MannyActionFiles.find(name);
                break;
            }
        }
        if (fileIt == m_MannyActionFiles.end()) {
            for (const auto& [name, path] : m_MannyActionFiles) {
                std::string n = name;
                std::transform(n.begin(), n.end(), n.begin(), ::tolower);
                if (n.find(target) != std::string::npos) {
                    key = name;
                    fileIt = m_MannyActionFiles.find(name);
                    break;
                }
            }
        }
    }
    if (fileIt == m_MannyActionFiles.end()) return false;

    // If already playing this exact action and not fading out, keep playing seamlessly
    if (m_ActiveActionName == key && !m_ActionFadingOut) {
        m_ActionLoop = loop;
        return true;
    }

    // Lazy bake action on first playback
    auto actIt = m_MannyActions.find(key);
    if (actIt == m_MannyActions.end() || !actIt->second) {
        auto action = std::make_unique<Motorica::MannyActionAnimation>();
        if (!action->load(fileIt->second.c_str(), m_MannySkinnedModel)) {
            return false;
        }
        actIt = m_MannyActions.emplace(key, std::move(action)).first;
    }

    if (!actIt->second || actIt->second->frames.empty()) return false;

    // Smooth action-to-action crossfading: capture previous pose to blend seamlessly without popping
    if (m_ActionWeight > 0.05f && !m_ActionPos.empty()) {
        m_PrevActionPos = m_ActionPos;
        m_PrevActionRot = m_ActionRot;
        m_ActionCrossfadeTimer = 0.0f;
        m_ActionCrossfadeDuration = 0.18f;
    } else {
        m_PrevActionPos.clear();
        m_PrevActionRot.clear();
        m_ActionCrossfadeTimer = 1.0f;
        m_ActionWeight = 0.0f;
    }

    m_ActiveActionName = key;
    m_ActionTimer = 0.0f;
    m_ActionFadingOut = false;
    m_ActionDuration = actIt->second->duration;
    m_ActionLoop = loop;
    m_ActionIsUpperBody = actIt->second->isUpperBodyOnly;
    m_ActionIsManual = isManual;
    m_ActionMinLockSec = minLockSec;
    if (isManual) {
        std::cout << "[HELA ANIM ACTION] " << key
                  << " (duration=" << m_ActionDuration
                  << "s loop=" << (m_ActionLoop ? 1 : 0)
                  << " upperBody=" << (m_ActionIsUpperBody ? 1 : 0) << ")" << std::endl;
    }
    return true;
}

void MotionMatchingController::StopMannyAction(float fadeOutTime) {
    if (m_ActiveActionName.empty() || m_ActionWeight <= 0.001f) {
        m_ActiveActionName.clear();
        m_ActionWeight = 0.0f;
        m_ActionFadingOut = false;
        m_ActionIsManual = false;
        return;
    }
    m_ActionLoop = false;
    m_ActionFadingOut = true;
    m_ActionFadeOutRate = 1.0f / std::max(0.04f, fadeOutTime);
    // Never jump action timer; continue forward naturally while fading down weight
}

void MotionMatchingController::TeleportMotorica(const Vec3& feetPos) noexcept {
    if (!m_HasMotorica) return;
    m_MotoricaMatcher.setPosition({feetPos.x, feetPos.y, feetPos.z});
    m_MotoricaMatcher.resetVelocity();
    m_MotoricaFootIK.resetLocks();
    m_Traversal.Reset();
    m_ActiveSteering = {};
    m_ActiveTraversalState = {};
    m_SmoothedDesiredVel = {0.0f, 0.0f, 0.0f};
    m_SmoothedRootVel = {0.0f, 0.0f, 0.0f};
    m_PrevHorizVel = {0.0f, 0.0f, 0.0f};
    m_SmoothedLocalAccel = {0.0f, 0.0f, 0.0f};
    m_SmoothedYawRate = 0.0f;
    m_SmoothedOrientWarpRad = 0.0f;
    m_SmoothedVisualYaw = m_MotoricaMatcher.yaw;
    m_PrevMatcherYaw = m_MotoricaMatcher.yaw;
    m_TakeoffGroundY = feetPos.y;
    m_ObstacleClearanceTuck = 0.0f;
    m_FootIKBlend = 1.0f;
}

SteeringResult MotionMatchingController::EvaluateObstacleAvoidanceAndBrace(
    float deltaTime,
    const Vec3& inputDirXZ,
    float desiredSpeed,
    float desiredYawRad,
    PhysicsEngine* physics) {

    const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
    m_Traversal.UpdateCooldown(dt);
    if (!m_HasMotorica || m_Traversal.IsTraversing()) {
        m_ActiveSteering = {};
        m_ActiveSteering.SteeredDir = (inputDirXZ.LengthSquared() > 1e-4f)
            ? inputDirXZ.Normalized()
            : Vec3{-std::sin(m_MotoricaMatcher.yaw), 0.0f, -std::cos(m_MotoricaMatcher.yaw)};
        m_ActiveSteering.SteeredSpeed = desiredSpeed;
        m_ActiveSteering.SteeredYawRad = desiredYawRad;
        m_ActiveSteering.LookYawRad = desiredYawRad;
        return m_ActiveSteering;
    }

    const Vec3 feetPos{m_MotoricaMatcher.position.x, m_MotoricaMatcher.position.y, m_MotoricaMatcher.position.z};
    m_ActiveSteering = m_Traversal.EvaluateAvoidanceAndBrace(
        dt, feetPos, m_MotoricaMatcher.yaw, inputDirXZ, desiredSpeed, desiredYawRad, m_TraversalCfg, physics);
    return m_ActiveSteering;
}

bool MotionMatchingController::TryStartOrStepTraversal(
    float deltaTime,
    const Vec3& inputDirXZ,
    float desiredSpeed,
    bool jumpPressed,
    PhysicsEngine* physics,
    Vec3& outFeetPos,
    Vec3& outApproxVel,
    TraversalRenderState& outState) {

    outState = {};
    if (!m_HasMotorica || !physics) return false;
    const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
    m_Traversal.UpdateCooldown(dt);

    if (jumpPressed) {
        m_Traversal.NotifyJumpPressed();
    }

    if (!m_Traversal.IsTraversing()) {
        const bool airborneLedgeWindow = (!m_IsGrounded && m_AirTime < 0.28f && m_VerticalVel > -1.2f &&
                                          m_Traversal.GetJumpBufferRemaining() > 0.0f);
        const bool triggerAllowed = jumpPressed || airborneLedgeWindow || m_TraversalCfg.AutoClimbLedges;
        if (!triggerAllowed) return false;

        const Vec3 feetPos{m_MotoricaMatcher.position.x, m_MotoricaMatcher.position.y, m_MotoricaMatcher.position.z};
        if (!m_Traversal.TryStartTraversal(feetPos, m_MotoricaMatcher.yaw, inputDirXZ, desiredSpeed,
                                           m_IsGrounded, jumpPressed || airborneLedgeWindow, m_TraversalCfg, physics, m_ModelScale)) {
            return false;
        }
        if (!m_MotoricaRenderPose.t.empty()) {
            m_MotoricaMatcher.onTakeoff(m_MotoricaRenderPose);
        }
        m_MotoricaFootIK.resetLocks();
        if (m_ActionWeight > 0.001f) StopMannyAction(0.18f);
        m_WasGrounded = true;
        m_IsGrounded = true;
        m_AirBlend = 0.0f;
        m_AirTime = 0.0f;
        m_LandTimer = 0.0f;
    }

    const TraversalMode prevMode = m_Traversal.GetMode();
    float newYaw = m_MotoricaMatcher.yaw;
    const bool stillActive = m_Traversal.StepActiveTraversal(dt, physics, outFeetPos, outApproxVel, newYaw, outState);
    m_MotoricaMatcher.yaw = newYaw;
    m_MotoricaMatcher.setPosition({outFeetPos.x, outFeetPos.y, outFeetPos.z});
    m_ActiveSteering = {};
    m_ActiveTraversalState = outState;

    if (!stillActive) {
        if (!m_MotoricaRenderPose.t.empty()) {
            const Motorica::Vec3 exitHoriz = (prevMode == TraversalMode::VaultOver)
                ? Motorica::Vec3{outApproxVel.x, 0.0f, outApproxVel.z}
                : Motorica::Vec3{0.0f, 0.0f, 0.0f};
            m_MotoricaMatcher.onLanded(m_MotoricaRenderPose, exitHoriz, (prevMode == TraversalMode::VaultOver) ? 5.2f : 2.5f);
        }
        m_MotoricaFootIK.resetLocks();
        m_WasGrounded = true;
        m_IsGrounded = true;
        m_AirBlend = 0.0f;
        m_AirTime = 0.0f;
        m_ObstacleClearanceTuck = 0.0f;
        m_FootIKBlend = 0.35f;
        m_LandedHandoffDone = true;
        if (prevMode == TraversalMode::VaultOver) {
            m_LandTimer = 0.16f;
            m_LandDuration = 0.16f;
            m_LandImpactStrength = 0.45f;
        } else {
            m_LandTimer = 0.0f;
        }
    }
    return true;
}

Vec3 MotionMatchingController::StepMotoricaGrounded(float deltaTime, const Vec3& desiredVel, float desiredYaw) {
    if (!m_HasMotorica || m_MotoricaDB.frames.empty()) return desiredVel;
    const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
    m_MotoricaDesiredYaw = desiredYaw;

    if (!m_WasGrounded && !m_LandedHandoffDone && !m_MotoricaRenderPose.t.empty()) {
        m_MotoricaMatcher.onLanded(m_MotoricaRenderPose, {desiredVel.x, 0.0f, desiredVel.z});
        m_LandedHandoffDone = true;
    }

    // Standing still: keep the capsule pinned but still run the matcher so it
    // transitions to (and keeps sampling) Idle_Loop. Previously this only advanced
    // whichever clip was current, so after running the character stood in place
    // playing the run cycle.
    auto stepIdle = [&]() {
        const Motorica::Vec3 before = m_MotoricaMatcher.position;
        m_MotoricaMatcher.update(dt, {0.0f, 0.0f, 0.0f}, m_MotoricaDesiredYaw, 8.5f, 8.5f);
        m_MotoricaMatcher.position = before;
        m_RootMotionDelta = {0.0f, 0.0f, 0.0f};
        m_SmoothedRootVel = {0.0f, 0.0f, 0.0f};
    };

    const bool hasInput = (desiredVel.x * desiredVel.x + desiredVel.z * desiredVel.z) > 1e-4f;

    // Landing lock: for the whole landing recovery window a standing player stays put,
    // so no clip root motion can creep the capsule forward while it stands back up.
    if (!hasInput && m_LandTimer > 0.0f) {
        m_SmoothedDesiredVel = {0.0f, 0.0f, 0.0f};
        stepIdle();
        return {0.0f, 0.0f, 0.0f};
    }

    // UE5 GASP Crisp Intent Coupling:
    // - On key release (!hasInput), drop desired velocity to 0 IMMEDIATELY so MotionMatcher sees
    //   wantGait == 0 + isBraking == true on Frame 1 and triggers an authentic Plant-and-Stop clip
    //   instead of falsely stepping down Sprint -> Run -> Walk -> Idle!
    // - On active input, use a fast low-latency filter (26/s) so diagonal WASD chord presses merge cleanly.
    if (!hasInput) {
        m_SmoothedDesiredVel = {0.0f, 0.0f, 0.0f};
    } else {
        // Weighty TLOU2 / UE5 GASP input acceleration curve (eliminates robotic 1-frame snaps on WASD changes)
        const float kIn = 1.0f - std::exp(-14.0f * dt);
        m_SmoothedDesiredVel.x += (desiredVel.x - m_SmoothedDesiredVel.x) * kIn;
        m_SmoothedDesiredVel.z += (desiredVel.z - m_SmoothedDesiredVel.z) * kIn;
    }

    // Settle to Idle once the stop clip has handed off to an idle clip (gait == 0).
    const int settledGait = m_MotoricaDB.gaitOfClip(m_MotoricaMatcher.currentClip);
    if (!hasInput && settledGait == 0) {
        stepIdle();
        return {0.0f, 0.0f, 0.0f};
    }

    // Exact 1:1 leg-ratio stride matching with weighty TLOU2 / UE5 Spring Character Trajectory response
    const float strideScale = std::clamp(m_MotoricaStrideScale, 0.35f, 3.0f);
    const float velResp  = hasInput ? 5.8f : 7.5f;
    const float turnResp = 6.2f;
    Motorica::Vec3 before = m_MotoricaMatcher.position;
    m_MotoricaMatcher.update(dt, {m_SmoothedDesiredVel.x, 0.0f, m_SmoothedDesiredVel.z},
                             m_MotoricaDesiredYaw, velResp, turnResp);
    Motorica::Vec3 rootDelta = m_MotoricaMatcher.position - before;
    rootDelta.x *= strideScale;
    rootDelta.y *= strideScale;
    rootDelta.z *= strideScale;
    m_MotoricaMatcher.setPosition(before + rootDelta);
    m_RootMotionDelta = {rootDelta.x, 0.0f, rootDelta.z};

    // Return exact root motion velocity to ensure 100% stride distance matching (zero foot-sliding)
    Vec3 rawRootVel = (dt > 1e-5f) ? Vec3{rootDelta.x / dt, 0.0f, rootDelta.z / dt} : Vec3{0.0f, 0.0f, 0.0f};
    const float rvAlpha = 1.0f - std::exp(-20.0f * dt);
    m_SmoothedRootVel.x += (rawRootVel.x - m_SmoothedRootVel.x) * rvAlpha;
    m_SmoothedRootVel.z += (rawRootVel.z - m_SmoothedRootVel.z) * rvAlpha;
    return rawRootVel;
}

void MotionMatchingController::SteerMotoricaAirborne(float deltaTime, float desiredYaw, bool hasSteering) noexcept {
    if (!m_HasMotorica) return;
    const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
    m_MotoricaDesiredYaw = desiredYaw;
    if (hasSteering) {
        float dy = Motorica::wrapAngle(m_MotoricaDesiredYaw - m_MotoricaMatcher.yaw);
        m_MotoricaMatcher.yaw = Motorica::wrapAngle(m_MotoricaMatcher.yaw + dy * std::clamp(dt * 6.0f, 0.0f, 1.0f));
    }
}

void MotionMatchingController::FinalizeMotoricaStep(float deltaTime, const Vec3& newFeetPos, bool isGrounded, float velY,
                                                    const Vec3& inputDir, float targetSpeed, PhysicsEngine* physics,
                                                    float modelScale) {
    if (!m_HasMotorica || m_MotoricaDB.frames.empty()) return;
    const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
    m_ModelScale = std::clamp(modelScale, 0.1f, 5.0f);
    const bool traversing = m_Traversal.IsTraversing();
    m_IsGrounded = traversing ? true : isGrounded;
    m_VerticalVel = velY;

    // Smooth visual yaw inertia so turns feel grounded and weighty while staying tight with FootIK
    float yawDiff = Motorica::wrapAngle(m_MotoricaMatcher.yaw - m_SmoothedVisualYaw);
    float yawAlpha = 1.0f - std::exp((traversing ? -28.0f : -16.0f) * dt);
    m_SmoothedVisualYaw = Motorica::wrapAngle(m_SmoothedVisualYaw + yawDiff * yawAlpha);

    // Takeoff transition: capture current rendered pose & stride lead foot for asymmetric UE5 GASP hurdle pose
    if (!traversing && m_WasGrounded && !m_IsGrounded) {
        if (!m_MotoricaRenderPose.t.empty()) {
            m_MotoricaMatcher.onTakeoff(m_MotoricaRenderPose);
        }
        m_MotoricaFootIK.resetLocks();
        const Motorica::Vec3 fl = m_MotoricaMatcher.footLocal(0);
        const Motorica::Vec3 fr = m_MotoricaMatcher.footLocal(1);
        const float scoreL = -fl.z + fl.y * 0.65f;
        const float scoreR = -fr.z + fr.y * 0.65f;
        if (std::abs(scoreL - scoreR) > 0.035f) {
            m_JumpLeadSign = (scoreL >= scoreR) ? 1.0f : -1.0f;
        } else {
            m_JumpLeadSign = -m_JumpLeadSign; // Alternate naturally on consecutive standing jumps
        }
        m_AirTime = 0.0f;
        m_LandTimer = 0.0f;
        m_GroundClearance = 0.0f;
        m_TakeoffGroundY = newFeetPos.y;
        m_ObstacleClearanceTuck = 0.0f;
        m_FootIKBlend = 0.0f;
        m_LandedHandoffDone = false;
    }

    if (!traversing && !m_WasGrounded && m_IsGrounded) {
        const Vec3 postLandVel = inputDir * targetSpeed;
        const float impactSpeed = std::max(std::abs(m_PrevVerticalVel), std::abs(velY));
        if (!m_LandedHandoffDone && !m_MotoricaRenderPose.t.empty()) {
            m_MotoricaMatcher.onLanded(m_MotoricaRenderPose, {postLandVel.x, 0.0f, postLandVel.z}, impactSpeed);
            m_LandedHandoffDone = true;
        }
        // Inertializer now carries exact C1/C2 pose continuity + downward momentum from touchdownPose -> grounded clip;
        // zero m_AirBlend so applyJumpAndLandPose does not double-lift legs on top of Inertializer!
        m_AirBlend = 0.0f;
        m_ObstacleClearanceTuck = 0.0f;
        // Scale landing recovery window & shock absorption naturally across Light Hop / Athletic Jump / Heavy Drop
        m_LandImpactStrength = std::clamp((impactSpeed - 2.0f) / 6.0f, 0.32f, 1.68f);
        m_LandDuration = std::clamp(0.20f + m_LandImpactStrength * 0.11f, 0.22f, 0.44f);
        m_LandTimer = m_LandDuration;
        m_GroundClearance = 0.0f;
        // Start FootIK slightly soft on frame 0 (0.45) and ramp to 1.0 over ~45ms so feet lock smoothly without snap!
        m_FootIKBlend = 0.45f;

        // Only trigger full-body roll / heavy-land mocap on genuine multi-story drops (>= ~2.5m),
        // keeping standard jumps & ledge hops 100% continuous via UE5 GASP Inertializer + Grounded-Foot IK!
        if (!m_ActionIsManual) {
            if (impactSpeed >= 12.2f && targetSpeed >= 2.6f) {
                PlayMannyActionInternal("falling to roll", false, false, 0.50f);
            } else if (impactSpeed >= 13.8f) {
                PlayMannyActionInternal("hard landing", false, false, 0.26f);
            }
        }
        // Landed without steering input: settle horizontal trajectory immediately
        const float inputSq = inputDir.x * inputDir.x + inputDir.z * inputDir.z;
        if (inputSq < 1e-4f) {
            m_SmoothedDesiredVel = {0.0f, 0.0f, 0.0f};
            m_RootMotionDelta = {0.0f, 0.0f, 0.0f};
            m_SmoothedRootVel = {0.0f, 0.0f, 0.0f};
        } else {
            m_SmoothedDesiredVel = postLandVel;
            m_SmoothedRootVel = postLandVel;
        }
    }
    m_WasGrounded = m_IsGrounded;
    m_PrevVerticalVel = velY;
    m_LandTimer = std::max(0.0f, m_LandTimer - dt);
    if (traversing) {
        m_AirBlend = 0.0f;
        m_AirTime = 0.0f;
        m_GroundClearance = 0.0f;
        m_ObstacleClearanceTuck = 0.0f;
        m_FootIKBlend = 0.0f;
        m_LandedHandoffDone = true;
        if (!m_ActionIsManual && m_ActionWeight > 0.001f && !m_ActionFadingOut) {
            StopMannyAction(0.10f);
        }
    } else if (!m_IsGrounded) {
        m_AirTime += dt;
        m_LandedHandoffDone = false;
        m_FootIKBlend = 0.0f;
        // Smooth C1 takeoff blend (~100ms instead of snappy 45ms jump-pop)
        const float airAlpha = 1.0f - std::exp(-14.5f * dt);
        m_AirBlend += (1.0f - m_AirBlend) * airAlpha;

        // UE5 Distance-Matched Ground Prediction + Raised Obstacle Clearance Scanner!
        float clearance = std::clamp(m_AirTime * 2.0f, 0.15f, 3.0f);
        float targetObstacleTuck = 0.0f;
        if (physics) {
            PhysicsRaycastHit gHit{};
            const Ray downRay{Vec3{newFeetPos.x, newFeetPos.y + 0.35f * m_ModelScale, newFeetPos.z}, Vec3{0.0f, -1.0f, 0.0f}};
            if (physics->RaycastSolid(downRay, 3.35f, gHit) && gHit.Hit) {
                clearance = std::max(0.0f, newFeetPos.y - gHit.Point.y);
                // If passing over a raised obstacle above takeoff floor, trigger athletic knee tuck instead of downward reach!
                if (gHit.Point.y > m_TakeoffGroundY + 0.18f * m_ModelScale && clearance < 0.60f * m_ModelScale && velY > -4.0f) {
                    targetObstacleTuck = std::max(targetObstacleTuck, std::clamp(1.0f - clearance / (0.60f * m_ModelScale), 0.35f, 1.0f));
                }
            } else {
                clearance = 3.0f;
            }
            // Also scan 0.45m ahead along travel direction to tuck legs BEFORE crossing an obstacle's front lip
            const Vec3 fwdDir = (inputDir.LengthSquared() > 0.01f)
                ? inputDir.Normalized()
                : Vec3{-std::sin(m_SmoothedVisualYaw), 0.0f, -std::cos(m_SmoothedVisualYaw)};
            const Vec3 aheadOrigin{
                newFeetPos.x + fwdDir.x * 0.45f * m_ModelScale,
                newFeetPos.y + 0.55f * m_ModelScale,
                newFeetPos.z + fwdDir.z * 0.45f * m_ModelScale
            };
            PhysicsRaycastHit aheadHit{};
            if (physics->RaycastSolid(Ray{aheadOrigin, Vec3{0.0f, -1.0f, 0.0f}}, 1.25f * m_ModelScale, aheadHit) &&
                aheadHit.Hit && aheadHit.Normal.y >= 0.50f) {
                if (aheadHit.Point.y > m_TakeoffGroundY + 0.18f * m_ModelScale &&
                    aheadHit.Point.y > newFeetPos.y - 0.50f * m_ModelScale &&
                    aheadHit.Point.y < newFeetPos.y + 0.65f * m_ModelScale) {
                    const float prox = std::clamp(1.0f - std::max(0.0f, newFeetPos.y - aheadHit.Point.y) / (0.55f * m_ModelScale), 0.40f, 1.0f);
                    targetObstacleTuck = std::max(targetObstacleTuck, prox);
                }
            }
        }
        m_GroundClearance = clearance;
        const float tuckRate = (targetObstacleTuck > m_ObstacleClearanceTuck) ? 24.0f : 10.0f;
        m_ObstacleClearanceTuck += (targetObstacleTuck - m_ObstacleClearanceTuck) * (1.0f - std::exp(-tuckRate * dt));

        // Only blend freefall mocap on genuine multi-story cliff freefalls (never on normal jumps!)
        if (!m_ActionIsManual && m_AirTime > 1.25f && m_GroundClearance > 1.6f && velY < -10.5f &&
            m_ActiveActionName != "falling idle") {
            PlayMannyActionInternal("falling idle", true, false, 0.08f);
        }
    } else {
        // Smooth C1 fade-out of residual airborne blend & smooth FootIK engagement on touchdown
        const float groundAlpha = 1.0f - std::exp(-26.0f * dt);
        m_AirBlend += (0.0f - m_AirBlend) * groundAlpha;
        if (m_AirBlend < 0.002f) m_AirBlend = 0.0f;
        m_ObstacleClearanceTuck += (0.0f - m_ObstacleClearanceTuck) * (1.0f - std::exp(-18.0f * dt));
        m_FootIKBlend += (1.0f - m_FootIKBlend) * (1.0f - std::exp(-32.0f * dt));
        if (m_FootIKBlend > 0.995f) m_FootIKBlend = 1.0f;
        m_GroundClearance = 0.0f;
        if (!m_ActionIsManual && !m_ActionFadingOut && !m_ActiveActionName.empty()) {
            if (m_ActiveActionName == "falling idle" ||
                (m_ActionTimer >= m_ActionMinLockSec && targetSpeed > 0.35f)) {
                StopMannyAction(0.20f);
            }
        }
    }

    m_MotoricaMatcher.setPosition({newFeetPos.x, newFeetPos.y, newFeetPos.z});

    // Compute procedural dynamics from actual smoothed root motion (NEVER raw discontinuous keyboard velocity,
    // which previously caused 250 m/s^2 single-frame torso pitch spikes on WASD tap/release!)
    const Vec3 curHorizVel = m_IsGrounded ? m_SmoothedRootVel : (inputDir * targetSpeed);
    const float horizSpeed = curHorizVel.Length();
    const float rawYawRate = Motorica::wrapAngle(m_MotoricaMatcher.yaw - m_PrevMatcherYaw) / dt;
    m_PrevMatcherYaw = m_MotoricaMatcher.yaw;
    m_SmoothedYawRate += (std::clamp(rawYawRate, -7.0f, 7.0f) - m_SmoothedYawRate) * (1.0f - std::exp(-12.0f * dt));

    const Vec3 rawWorldAccel = (curHorizVel - m_PrevHorizVel) * (1.0f / dt);
    m_PrevHorizVel = curHorizVel;
    Motorica::Vec3 clampedWorldAccel{rawWorldAccel.x, 0.0f, rawWorldAccel.z};
    const float accLen = clampedWorldAccel.length();
    if (accLen > 14.0f) clampedWorldAccel = clampedWorldAccel * (14.0f / accLen);
    const Motorica::Vec3 rawLocalAccel = Motorica::rotateY(clampedWorldAccel, -m_MotoricaMatcher.yaw);
    const float accelAlpha = 1.0f - std::exp(-8.0f * dt);
    m_SmoothedLocalAccel = Motorica::Lerp(m_SmoothedLocalAccel, rawLocalAccel, accelAlpha);

    const float targetLookYaw = m_HasExplicitLookYaw ? m_LookTargetYaw : m_MotoricaDesiredYaw;
    const float rawLookDelta = Motorica::wrapAngle(targetLookYaw - m_MotoricaMatcher.yaw);
    m_SmoothedLookYawDelta += (rawLookDelta - m_SmoothedLookYawDelta) * (1.0f - std::exp(-9.5f * dt));

    const float targetExertion = Motorica::Clamp((horizSpeed - 1.6f) / 4.2f, 0.0f, 1.0f);
    const float exertRate = (targetExertion > m_ExertionLevel) ? 0.45f : 0.18f;
    m_ExertionLevel += (targetExertion - m_ExertionLevel) * std::clamp(dt * exertRate, 0.0f, 1.0f);
    m_BreathPhase = std::fmod(m_BreathPhase + dt * Motorica::Lerp(1.8f, 3.6f, m_ExertionLevel), 2.0f * Motorica::M_PI_F);

    // UE5 Orientation Warping: bridge the residual angle between 8-way mocap loops and exact travel vector
    float targetOrientWarp = 0.0f;
    if (m_IsGrounded && !traversing && targetSpeed > 0.30f) {
        const int curClip = m_MotoricaMatcher.currentClip;
        const bool isDynTurn = (curClip >= 0 && curClip < static_cast<int>(m_MotoricaDB.clipIsDynamicTurn.size()) &&
                                m_MotoricaDB.clipIsDynamicTurn[curClip] != 0);
        const bool isStartStop = (curClip >= 0 && curClip < static_cast<int>(m_MotoricaDB.clipIsStartStop.size()) &&
                                  m_MotoricaDB.clipIsStartStop[curClip] != 0);
        const int wf = m_MotoricaDB.frameIndexFor(curClip, m_MotoricaMatcher.currentTime);
        if (!isDynTurn && !isStartStop && wf >= 0 && wf < static_cast<int>(m_MotoricaDB.frameVel.size())) {
            const Motorica::Vec3 clipLV = m_MotoricaDB.frameVel[wf];
            const float clipSpd = m_MotoricaDB.frameSpeed[wf];
            const Motorica::Vec3 desLV = Motorica::rotateY({inputDir.x * targetSpeed, 0.0f, inputDir.z * targetSpeed},
                                                           -m_MotoricaMatcher.yaw);
            const float desSpd = std::sqrt(desLV.x * desLV.x + desLV.z * desLV.z);
            if (clipSpd > 0.45f && desSpd > 0.30f) {
                const float clipAng = std::atan2(-clipLV.x, -clipLV.z);
                const float desAng  = std::atan2(-desLV.x, -desLV.z);
                const float delta   = Motorica::wrapAngle(desAng - clipAng);
                if (std::abs(delta) < Motorica::Radians(36.0f)) {
                    targetOrientWarp = Motorica::Clamp(delta, -Motorica::Radians(26.0f), Motorica::Radians(26.0f));
                }
            }
        }
    }
    m_SmoothedOrientWarpRad += (targetOrientWarp - m_SmoothedOrientWarpRad) * (1.0f - std::exp(-12.0f * dt));

    const float travWeight = traversing ? Motorica::Clamp(m_ActiveTraversalState.BlendWeight, 0.0f, 1.0f) : 0.0f;
    const float tlouGroundWeight = (1.0f - m_AirBlend) * (1.0f - travWeight);

    m_MotoricaRenderPose = m_MotoricaMatcher.pose;
    Motorica::applyOrientationWarping(m_MotoricaRenderPose, m_MotoricaPack, m_SmoothedOrientWarpRad, tlouGroundWeight);
    Motorica::applyTLOUProceduralLayer(m_MotoricaRenderPose, m_MotoricaPack,
                                       m_SmoothedYawRate, m_SmoothedLocalAccel, horizSpeed,
                                       m_SmoothedLookYawDelta, m_BreathPhase, m_ExertionLevel,
                                       tlouGroundWeight);
    if (!traversing) {
        Motorica::applyJumpAndLandPose(m_MotoricaRenderPose, m_MotoricaPack.skeleton, m_MotoricaPack,
                                       m_VerticalVel, m_AirBlend, m_LandTimer,
                                       m_JumpLeadSign, m_AirTime, horizSpeed, m_LandImpactStrength,
                                       nullptr, m_GroundClearance, m_LandDuration, m_ObstacleClearanceTuck);
        if (m_ActiveSteering.BraceWeight > 0.002f) {
            Motorica::applyWallBracePose(m_MotoricaRenderPose, m_MotoricaPack,
                                         m_ActiveSteering.BraceWeight * (1.0f - m_AirBlend),
                                         m_ActiveSteering.BraceLeftHandWeight,
                                         m_ActiveSteering.BraceRightHandWeight,
                                         m_ActiveSteering.BraceSideSign);
        }
    } else {
        Motorica::applyTraversalPose(m_MotoricaRenderPose, m_MotoricaPack.skeleton, m_MotoricaPack,
                                     static_cast<int>(m_ActiveTraversalState.Mode),
                                     m_ActiveTraversalState.Phase,
                                     m_ActiveTraversalState.BlendWeight,
                                     m_ActiveTraversalState.LeadSide,
                                     nullptr);
    }

    if (m_FootLockEnabled) {
        const float floorY = newFeetPos.y;
        const float footIKWeight = m_IsGrounded ? ((1.0f - travWeight) * m_FootIKBlend) : 0.0f;
        m_MotoricaFootIK.apply(
            m_MotoricaPack.skeleton,
            m_MotoricaRenderPose,
            [physics, floorY](const Motorica::Vec3& orig, const Motorica::Vec3& dir, float maxDist,
                              Motorica::Vec3& outPt, Motorica::Vec3& outNrm) -> bool {
                if (physics) {
                    PhysicsRaycastHit hit{};
                    if (physics->RaycastSolid(Ray{Vec3{orig.x, orig.y, orig.z}, Vec3{dir.x, dir.y, dir.z}}, maxDist, hit) && hit.Hit) {
                        outPt  = {hit.Point.x, hit.Point.y, hit.Point.z};
                        outNrm = {hit.Normal.x, hit.Normal.y, hit.Normal.z};
                        return true;
                    }
                    return false;
                }
                outPt  = {orig.x, floorY, orig.z};
                outNrm = {0.0f, 1.0f, 0.0f};
                return true;
            },
            m_MotoricaMatcher.position,
            m_SmoothedVisualYaw,
            dt,
            footIKWeight,
            m_ModelScale
        );
    } else {
        m_MotoricaFootIK.resetLocks();
    }

    // Direct Mocap Action Playback update & smooth crossfade
    if (!m_ActiveActionName.empty()) {
        auto it = m_MannyActions.find(m_ActiveActionName);
        if (it != m_MannyActions.end() && it->second) {
            m_ActionTimer += dt;
            const float dur = it->second->duration;

            // Check if non-looping clip is approaching its end: begin smooth ease-out
            if (!m_ActionLoop && !m_ActionFadingOut && m_ActionTimer >= dur - 0.22f) {
                m_ActionFadingOut = true;
                m_ActionFadeOutRate = 1.0f / 0.22f;
            }

            if (m_ActionFadingOut) {
                m_ActionWeight = std::max(0.0f, m_ActionWeight - dt * m_ActionFadeOutRate);
                if (m_ActionWeight <= 0.001f) {
                    m_ActiveActionName.clear();
                    m_ActionWeight = 0.0f;
                    m_ActionFadingOut = false;
                    m_ActionIsManual = false;
                    m_ActionMinLockSec = 0.0f;
                    m_PrevActionPos.clear();
                    m_PrevActionRot.clear();
                }
            } else {
                // Short clips (jump take-off is ~0.23s) need a much faster fade-in
                // or they finish before the pose becomes visible.
                const float fadeInRate = (dur < 0.45f) ? 18.0f : 8.0f;
                m_ActionWeight = std::min(1.0f, m_ActionWeight + dt * fadeInRate);
            }

            if (m_ActionWeight > 0.001f) {
                std::vector<Motorica::Vec3> curPos;
                std::vector<Motorica::Quat> curRot;
                it->second->sample(m_ActionTimer, m_MannySkinnedModel, curPos, curRot);

                // Action-to-action crossfading if transitioning from another active action
                if (!m_PrevActionPos.empty() && m_ActionCrossfadeTimer < m_ActionCrossfadeDuration) {
                    m_ActionCrossfadeTimer += dt;
                    float cf = std::clamp(m_ActionCrossfadeTimer / m_ActionCrossfadeDuration, 0.0f, 1.0f);
                    float smoothCF = cf * cf * (3.0f - 2.0f * cf); // Smoothstep curve
                    size_t nb = m_MannySkinnedModel.bones.size();
                    m_ActionPos.resize(nb);
                    m_ActionRot.resize(nb);
                    for (size_t b = 0; b < nb; ++b) {
                        m_ActionPos[b] = Motorica::Lerp(m_PrevActionPos[b], curPos[b], smoothCF);
                        m_ActionRot[b] = Motorica::Slerp(m_PrevActionRot[b], curRot[b], smoothCF).normalized();
                    }
                    if (cf >= 1.0f) {
                        m_PrevActionPos.clear();
                        m_PrevActionRot.clear();
                    }
                } else {
                    m_ActionPos = std::move(curPos);
                    m_ActionRot = std::move(curRot);
                }
            }
        } else {
            m_ActiveActionName.clear();
            m_ActionWeight = 0.0f;
            m_ActionFadingOut = false;
        }
    } else if (m_ActionWeight > 0.001f) {
        m_ActionWeight = std::max(0.0f, m_ActionWeight - dt * 6.0f);
        if (m_ActionWeight <= 0.001f) {
            m_ActionWeight = 0.0f;
            m_PrevActionPos.clear();
            m_PrevActionRot.clear();
        }
    }

    if (m_ActionWeight > 0.001f && !m_ActionPos.empty()) {
        bool useUpperBody = m_ActionIsUpperBody;
        if (!useUpperBody && (inputDir.x * inputDir.x + inputDir.z * inputDir.z) > 0.01f && targetSpeed > 0.1f) {
            std::string lowAct = m_ActiveActionName;
            std::transform(lowAct.begin(), lowAct.end(), lowAct.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lowAct.find("sword") != std::string::npos ||
                lowAct.find("attack") != std::string::npos ||
                lowAct.find("interact") != std::string::npos ||
                lowAct.find("pickup") != std::string::npos) {
                useUpperBody = true;
            }
        }
        m_MannyRetarget.evaluateWithAction(m_MotoricaRenderPose, m_ActionPos, m_ActionRot,
                                           m_ActionWeight, useUpperBody,
                                           m_MannySkinPalette, &m_MannyBoneGlobals);
    } else {
        const float sprintCurl = Motorica::Clamp((horizSpeed - 1.8f) / 3.8f, 0.0f, 1.0f) * (1.0f - travWeight);
        m_MannyRetarget.evaluate(m_MotoricaRenderPose, m_MannySkinPalette, &m_MannyBoneGlobals, sprintCurl);
    }

    // Apply World-Space Obstacle Leg-Clearance IK + Two-Bone Arm IK for Vault/Climb, Airborne Hurdles, or Wall Brace
    {
        const Motorica::Vec3 feetM{newFeetPos.x, newFeetPos.y, newFeetPos.z};
        auto worldRay = [physics](const Motorica::Vec3& orig, const Motorica::Vec3& dir, float maxDist,
                                  Motorica::Vec3& outPt, Motorica::Vec3& outNrm) -> bool {
            if (!physics) return false;
            PhysicsRaycastHit hit{};
            if (physics->RaycastSolid(Ray{Vec3{orig.x, orig.y, orig.z}, Vec3{dir.x, dir.y, dir.z}}, maxDist, hit, true) && hit.Hit) {
                outPt  = {hit.Point.x, hit.Point.y, hit.Point.z};
                outNrm = {hit.Normal.x, hit.Normal.y, hit.Normal.z};
                return true;
            }
            return false;
        };
        if (traversing) {
            if (m_ActiveTraversalState.Mode == TraversalMode::VaultOver) {
                m_MannyRetarget.applyWorldVaultLegClearance(feetM, m_SmoothedVisualYaw, m_ModelScale,
                                                            m_ActiveTraversalState, worldRay,
                                                            m_MannySkinPalette, &m_MannyBoneGlobals);
            } else {
                m_MannyRetarget.applyWorldTraversalSupportIK(feetM, m_SmoothedVisualYaw, m_ModelScale,
                                                            m_ActiveTraversalState, m_MannySkinPalette, &m_MannyBoneGlobals);
            }
            m_MannyRetarget.applyWorldArmAndPalmIK(
                feetM, m_SmoothedVisualYaw, m_ModelScale,
                {m_ActiveTraversalState.LeftHandWorld.x, m_ActiveTraversalState.LeftHandWorld.y, m_ActiveTraversalState.LeftHandWorld.z},
                m_ActiveTraversalState.LeftHandIKWeight,
                {m_ActiveTraversalState.RightHandWorld.x, m_ActiveTraversalState.RightHandWorld.y, m_ActiveTraversalState.RightHandWorld.z},
                m_ActiveTraversalState.RightHandIKWeight,
                {m_ActiveTraversalState.HandSurfaceNormal.x, m_ActiveTraversalState.HandSurfaceNormal.y, m_ActiveTraversalState.HandSurfaceNormal.z},
                m_MannySkinPalette, &m_MannyBoneGlobals, true);
        } else if (!m_IsGrounded && physics) {
            m_MannyRetarget.applyWorldAirborneLegClearance(feetM, m_SmoothedVisualYaw, m_ModelScale,
                                                           m_TakeoffGroundY, m_VerticalVel, worldRay,
                                                           m_MannySkinPalette, &m_MannyBoneGlobals);
        } else if (!traversing && m_ActiveSteering.BraceWeight > 0.002f && m_AirBlend < 0.35f) {
            const float bwFade = 1.0f - m_AirBlend;
            m_MannyRetarget.applyWorldArmAndPalmIK(
                feetM, m_SmoothedVisualYaw, m_ModelScale,
                {m_ActiveSteering.BraceLeftHandWorld.x, m_ActiveSteering.BraceLeftHandWorld.y, m_ActiveSteering.BraceLeftHandWorld.z},
                m_ActiveSteering.BraceLeftHandWeight * bwFade,
                {m_ActiveSteering.BraceRightHandWorld.x, m_ActiveSteering.BraceRightHandWorld.y, m_ActiveSteering.BraceRightHandWorld.z},
                m_ActiveSteering.BraceRightHandWeight * bwFade,
                {m_ActiveSteering.BraceSurfaceNormal.x, m_ActiveSteering.BraceSurfaceNormal.y, m_ActiveSteering.BraceSurfaceNormal.z},
                m_MannySkinPalette, &m_MannyBoneGlobals);
        }
    }

    Vec3 desiredVel = inputDir * targetSpeed;
    m_TrajectoryGen.Update(dt, newFeetPos, desiredVel, inputDir, targetSpeed, ToDegrees(m_MotoricaMatcher.yaw));

    m_CurrentClipIndex = m_MotoricaMatcher.currentClip;
    m_CurrentClipTime = m_MotoricaMatcher.currentTime;
    if (m_CurrentClipIndex >= 0 && m_CurrentClipIndex < static_cast<int>(m_MotoricaPack.owned.size())) {
        m_CurrentClipName = m_MotoricaPack.owned[m_CurrentClipIndex]->name;
    }
    m_LeftFootLock.IsPlanted = m_IsGrounded && m_MotoricaFootIK.isLocked(0);
    m_RightFootLock.IsPlanted = m_IsGrounded && m_MotoricaFootIK.isLocked(1);
    m_LeftFootLock.LockWeight = m_MotoricaFootIK.lockWeight(0);
    m_RightFootLock.LockWeight = m_MotoricaFootIK.lockWeight(1);
    const auto& leftPin = m_MotoricaFootIK.lockedPosition(0);
    const auto& rightPin = m_MotoricaFootIK.lockedPosition(1);
    m_LeftFootLock.PlantedWorldPos = {leftPin.x, leftPin.y, leftPin.z};
    m_RightFootLock.PlantedWorldPos = {rightPin.x, rightPin.y, rightPin.z};
    m_LastMatchCost = m_MotoricaMatcher.lastMatchCost;
    m_LastTrajCost  = m_MotoricaMatcher.lastTrajCost;
    m_LastPoseCost  = m_MotoricaMatcher.lastPoseCost;
    m_MotoricaSteppedThisFrame = true;
}

void MotionMatchingController::Update(float deltaTime, const Vec3& worldPos, const Vec3& worldVelocity,
                                      const Vec3& inputDir, float desiredSpeed, float currentFacingYaw) {
    if (!m_IsEnabled) return;

    if (m_HasMotorica && !m_MotoricaDB.frames.empty()) {
        if (m_MotoricaSteppedThisFrame) {
            m_MotoricaSteppedThisFrame = false;
            return;
        }
        const float dt = std::clamp(deltaTime, 1e-4f, 0.05f);
        const float stickLen = std::sqrt(inputDir.x * inputDir.x + inputDir.z * inputDir.z);
        const bool isMoving = (stickLen > 0.05f && desiredSpeed > 0.05f);

        float targetSpeed = 0.0f;
        if (isMoving) {
            if (desiredSpeed >= 5.0f) {
                targetSpeed = m_MotoricaSprintSpeed;
            } else if (desiredSpeed >= 3.0f) {
                targetSpeed = m_MotoricaRunSpeed;
            } else {
                targetSpeed = m_MotoricaWalkSpeed;
            }
        }

        Vec3 moveDir = isMoving ? Vec3(inputDir.x / stickLen, 0.0f, inputDir.z / stickLen) : Vec3(0.0f, 0.0f, 0.0f);
        if (isMoving) {
            m_MotoricaDesiredYaw = std::atan2(-moveDir.x, -moveDir.z);
        }

        if (m_IsGrounded) {
            StepMotoricaGrounded(dt, moveDir * targetSpeed, m_MotoricaDesiredYaw);
        } else {
            SteerMotoricaAirborne(dt, m_MotoricaDesiredYaw, isMoving);
        }
        FinalizeMotoricaStep(dt, worldPos, m_IsGrounded, m_VerticalVel, moveDir, targetSpeed, nullptr);
        m_MotoricaSteppedThisFrame = false;
        return;
    }

    if (m_Database.GetSamples().empty()) return;

    // 1. Update Trajectory Generator (Predicts paths for +0.2s, +0.5s, +1.0s)
    m_TrajectoryGen.Update(deltaTime, worldPos, worldVelocity, inputDir, desiredSpeed, currentFacingYaw);

    // 2. Extract current pose kinematics
    MotionPoseFeature curPose;
    int footLIdx = m_Skeleton.FindBoneIndex("Foot_L");
    int footRIdx = m_Skeleton.FindBoneIndex("Foot_R");
    int hipIdx   = m_Skeleton.FindBoneIndex("Pelvis");

    if (footLIdx >= 0) {
        const Mat4& m = m_Skeleton.Bones[footLIdx].ModelTransform;
        curPose.LeftFootPos = { m.m[12], m.m[13], m.m[14] };
        curPose.LeftFootVel = m_BoneVelocitiesP[footLIdx];
    }
    if (footRIdx >= 0) {
        const Mat4& m = m_Skeleton.Bones[footRIdx].ModelTransform;
        curPose.RightFootPos = { m.m[12], m.m[13], m.m[14] };
        curPose.RightFootVel = m_BoneVelocitiesP[footRIdx];
    }
    if (hipIdx >= 0) {
        curPose.PelvisVel = m_BoneVelocitiesP[hipIdx];
    }

    // 3. Periodic Motion Matching Search Query
    m_SearchTimer += deltaTime;
    bool forceSearch = false;

    // Sudden stick reversal detection (Pivot trigger)
    float stickSpeed = inputDir.Length();
    float moveSpeed = worldVelocity.Length();
    if (stickSpeed > 0.5f && moveSpeed > 1.5f) {
        float dotDir = Vec3::Dot(inputDir.Normalized(), worldVelocity.Normalized());
        if (dotDir < -0.45f) {
            forceSearch = true;
        }
    }

    if (m_SearchTimer >= m_SearchInterval || forceSearch) {
        m_SearchTimer = 0.0f;

        float matchCost = 0.0f;
        int bestIdx = m_Database.SearchBestMatch(m_TrajectoryGen.GetTrajectory(), curPose,
                                                 m_CurrentClipIndex, m_CurrentClipTime,
                                                 matchCost, m_LastTrajCost, m_LastPoseCost);
        m_LastMatchCost = matchCost;

        const auto& bestSample = m_Database.GetSamples()[bestIdx];
        bool shouldTransition = (bestSample.ClipIndex != m_CurrentClipIndex) ||
                                (std::abs(bestSample.Time - m_CurrentClipTime) > 0.22f);

        if (shouldTransition) {
            Skeleton oldPose = m_Skeleton;
            Skeleton newPose = m_Skeleton;

            auto newClip = m_Database.GetClip(bestSample.ClipIndex);
            if (newClip) {
                newClip->SamplePose(bestSample.Time, newPose);
                newPose.ComputeTransforms();

                // Trigger AAA Spring Inertialization Blend
                m_Inertializer.TriggerTransition(oldPose, newPose,
                                                m_BoneVelocitiesP, m_Database.GetVelP(bestIdx),
                                                m_BoneVelocitiesR, m_Database.GetVelR(bestIdx),
                                                m_Database.GetConfig().InertHalflife);

                m_CurrentClipIndex = bestSample.ClipIndex;
                m_CurrentClipName = bestSample.ClipName;
                m_CurrentClipTime = bestSample.Time;
                m_CurrentSampleIndex = bestIdx;
            }
        }
    }

    // 4. Sample active clip forward in time
    auto currentClip = m_Database.GetClip(m_CurrentClipIndex);
    if (currentClip) {
        m_CurrentClipTime += deltaTime;
        if (m_CurrentClipTime > currentClip->Duration) {
            m_CurrentClipTime = std::fmod(m_CurrentClipTime, currentClip->Duration);
        }
        currentClip->SamplePose(m_CurrentClipTime, m_Skeleton);
    }

    // 5. Evaluate Inertializer decay across positions and quaternions
    m_Inertializer.Evaluate(m_Skeleton, deltaTime);

    // 6. Update bone linear and angular velocities
    for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i) {
        Vec3 curPos = m_Skeleton.Bones[i].LocalTranslation;
        Quat curRot = m_Skeleton.Bones[i].LocalRotation;

        m_BoneVelocitiesP[i] = (curPos - m_PreviousBonePositions[i]) / std::max(deltaTime, 0.0001f);

        Quat qRel = curRot * m_PreviousBoneRotations[i].Conjugate();
        m_BoneVelocitiesR[i] = QuatToRotVec(qRel) / std::max(deltaTime, 0.0001f);

        m_PreviousBonePositions[i] = curPos;
        m_PreviousBoneRotations[i] = curRot;
    }

    // 7. Foot Lock System & Anti-Foot-Slide
    if (m_FootLockEnabled && footLIdx >= 0 && footRIdx >= 0) {
        float lFootY = m_Skeleton.Bones[footLIdx].LocalTransform.m[13];
        m_LeftFootLock.IsPlanted = (lFootY < 0.12f && m_BoneVelocitiesP[footLIdx].Length() < 1.2f);

        float rFootY = m_Skeleton.Bones[footRIdx].LocalTransform.m[13];
        m_RightFootLock.IsPlanted = (rFootY < 0.12f && m_BoneVelocitiesP[footRIdx].Length() < 1.2f);
    }

    // 8. Recompute Model Transforms & Skinning Matrices
    m_Skeleton.ComputeTransforms();
}

} // namespace Hela
