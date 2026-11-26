#include "HumanoidIK.h"
#include "../Physics/PhysicsEngine.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Hela {

namespace {

constexpr float kPi = 3.14159265358979323846f;

Vec3 ExtractColNormalized(const Mat4& m, int col) noexcept {
    const int base = col * 4;
    Vec3 c{m.m[base + 0], m.m[base + 1], m.m[base + 2]};
    const float len = c.Length();
    return len > 1e-6f ? (c / len) : Vec3(col == 0 ? 1.0f : 0.0f, col == 1 ? 1.0f : 0.0f, col == 2 ? 1.0f : 0.0f);
}

// Converts upper 3x3 of a possibly scaled column-major Mat4 into an orthonormal quaternion.
Quat Mat4Upper3x3ToQuat(const Mat4& m) noexcept {
    Vec3 x = ExtractColNormalized(m, 0);
    Vec3 y = ExtractColNormalized(m, 1);
    Vec3 z = Vec3::Cross(x, y);
    if (z.Length() < 1e-5f) {
        z = ExtractColNormalized(m, 2);
    } else {
        z = z.Normalized();
    }
    // Preserve handedness if determinant was negative
    if (Vec3::Dot(z, ExtractColNormalized(m, 2)) < 0.0f) {
        z = z * -1.0f;
    }
    y = Vec3::Cross(z, x).Normalized();

    const float m00 = x.x, m01 = y.x, m02 = z.x;
    const float m10 = x.y, m11 = y.y, m12 = z.y;
    const float m20 = x.z, m21 = y.z, m22 = z.z;

    const float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m00 - m11 - m22)) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m11 - m00 - m22)) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m22 - m00 - m11)) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    return q.Normalized();
}

Quat QuatConjugate(const Quat& q) noexcept {
    return {q.w, -q.x, -q.y, -q.z};
}

Vec3 RotateByQuat(const Quat& q, const Vec3& v) noexcept {
    const Vec3 qv{q.x, q.y, q.z};
    const Vec3 t = Vec3::Cross(qv, v) * 2.0f;
    return v + t * q.w + Vec3::Cross(qv, t);
}

Quat QuatFromToRotation(const Vec3& fromRaw, const Vec3& toRaw) noexcept {
    const float lf = fromRaw.Length();
    const float lt = toRaw.Length();
    if (lf < 1e-6f || lt < 1e-6f) return Quat::Identity();
    const Vec3 from = fromRaw / lf;
    const Vec3 to = toRaw / lt;
    const float d = std::clamp(Vec3::Dot(from, to), -1.0f, 1.0f);
    if (d > 0.99995f) return Quat::Identity();
    if (d < -0.99995f) {
        Vec3 ortho = Vec3::Cross({1.0f, 0.0f, 0.0f}, from);
        if (ortho.Length() < 1e-4f) ortho = Vec3::Cross({0.0f, 0.0f, 1.0f}, from);
        return Quat::FromAxisAngle(ortho.Normalized(), kPi);
    }
    const Vec3 axis = Vec3::Cross(from, to);
    return Quat(1.0f + d, axis.x, axis.y, axis.z).Normalized();
}

void QuatToAxisAngle(const Quat& qIn, Vec3& outAxis, float& outAngle) noexcept {
    Quat q = qIn.Normalized();
    if (q.w < 0.0f) {
        q = {-q.w, -q.x, -q.y, -q.z};
    }
    outAngle = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
    const float s = std::sqrt(std::max(0.0f, 1.0f - q.w * q.w));
    if (s < 1e-5f) {
        outAxis = {0.0f, 1.0f, 0.0f};
        outAngle = 0.0f;
    } else {
        outAxis = {q.x / s, q.y / s, q.z / s};
    }
}

Vec3 TransformPoint(const Mat4& m, const Vec3& p) noexcept {
    return {
        m.m[0] * p.x + m.m[4] * p.y + m.m[8]  * p.z + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[9]  * p.z + m.m[13],
        m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]
    };
}

Vec3 TransformVector(const Mat4& m, const Vec3& v) noexcept {
    return {
        m.m[0] * v.x + m.m[4] * v.y + m.m[8]  * v.z,
        m.m[1] * v.x + m.m[5] * v.y + m.m[9]  * v.z,
        m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z
    };
}

// Rotates a single node in pose by a model-space delta quaternion around its joint pivot.
void ApplyModelSpaceDeltaToNode(
    const Model& model,
    const std::vector<Mat4>& globals,
    AnimPose& ioPose,
    int nodeIdx,
    const Quat& modelDelta) {
    if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= globals.size()) return;
    const int parentIdx = model.GetNodeParentIndex(nodeIdx);
    const Quat parentWorld = (parentIdx >= 0 && static_cast<size_t>(parentIdx) < globals.size())
                                 ? Mat4Upper3x3ToQuat(globals[static_cast<size_t>(parentIdx)])
                                 : Quat::Identity();
    const Quat localRot = Model::GetPoseNodeRotation(ioPose, nodeIdx);
    const Quat nodeWorld = (parentWorld * localRot).Normalized();
    const Quat desiredWorld = (modelDelta * nodeWorld).Normalized();
    const Quat newLocal = (QuatConjugate(parentWorld) * desiredWorld).Normalized();
    Model::SetPoseNodeRotation(ioPose, nodeIdx, newLocal);
}

int FindFirstMatchingNode(const Model& model, std::initializer_list<const char*> candidates) {
    for (const char* name : candidates) {
        const int idx = model.FindNodeIndex(name);
        if (idx >= 0) return idx;
    }
    return -1;
}

void StepDampedSpring(float& val, float& vel, float omega, float dt) noexcept {
    const float y = std::exp(-omega * dt);
    const float j = vel + omega * val;
    val = (val + j * dt) * y;
    vel = (vel - j * omega * dt) * y;
}

} // namespace

// =============================================================================
// HumanoidBoneMap
// =============================================================================
void HumanoidBoneMap::Clear() noexcept {
    Pelvis = Spine01 = Spine02 = Spine03 = Neck = Head = -1;
    ClavicleL = UpperArmL = LowerArmL = HandL = -1;
    ClavicleR = UpperArmR = LowerArmR = HandR = -1;
    ThighL = CalfL = FootL = BallL = -1;
    ThighR = CalfR = FootR = BallR = -1;
    UpperBodyMask.clear();
}

void HumanoidBoneMap::Resolve(const Model& model) {
    Clear();
    const int nodeCount = model.GetNodeCount();
    if (nodeCount <= 0) return;

    Pelvis    = FindFirstMatchingNode(model, {"pelvis", "Root Group", "mixamorig:Hips", "Hips", "hips"});
    Spine01   = FindFirstMatchingNode(model, {"spine_01", "Spine 00", "mixamorig:Spine", "Spine", "spine"});
    Spine02   = FindFirstMatchingNode(model, {"spine_02", "Spine 01", "mixamorig:Spine1", "Spine1"});
    Spine03   = FindFirstMatchingNode(model, {"spine_03", "Spine 02", "mixamorig:Spine2", "Spine2", "chest"});
    Neck      = FindFirstMatchingNode(model, {"neck_01", "Head neck", "mixamorig:Neck", "Neck", "neck"});
    Head      = FindFirstMatchingNode(model, {"head", "Head", "mixamorig:Head"});

    ClavicleL = FindFirstMatchingNode(model, {"clavicle_l", "Shoulder L 0", "mixamorig:LeftShoulder", "LeftShoulder"});
    UpperArmL = FindFirstMatchingNode(model, {"upperarm_l", "Shoulder L 1", "mixamorig:LeftArm", "LeftArm"});
    LowerArmL = FindFirstMatchingNode(model, {"lowerarm_l", "Hand L 0", "mixamorig:LeftForeArm", "LeftForeArm"});
    HandL     = FindFirstMatchingNode(model, {"hand_l", "Hand L 1", "mixamorig:LeftHand", "LeftHand"});

    ClavicleR = FindFirstMatchingNode(model, {"clavicle_r", "Shoulder R 0", "mixamorig:RightShoulder", "RightShoulder"});
    UpperArmR = FindFirstMatchingNode(model, {"upperarm_r", "Shoulder R 1", "mixamorig:RightArm", "RightArm"});
    LowerArmR = FindFirstMatchingNode(model, {"lowerarm_r", "Hand R 0", "mixamorig:RightForeArm", "RightForeArm"});
    HandR     = FindFirstMatchingNode(model, {"hand_r", "Hand R 1", "mixamorig:RightHand", "RightHand"});

    ThighL    = FindFirstMatchingNode(model, {"thigh_l", "Leg L 0", "mixamorig:LeftUpLeg", "LeftUpLeg"});
    CalfL     = FindFirstMatchingNode(model, {"calf_l", "Leg L 1", "mixamorig:LeftLeg", "LeftLeg"});
    FootL     = FindFirstMatchingNode(model, {"foot_l", "Leg L 2", "mixamorig:LeftFoot", "LeftFoot"});
    BallL     = FindFirstMatchingNode(model, {"ball_l", "Leg L 3", "mixamorig:LeftToeBase", "LeftToeBase"});

    ThighR    = FindFirstMatchingNode(model, {"thigh_r", "Leg R 0", "mixamorig:RightUpLeg", "RightUpLeg"});
    CalfR     = FindFirstMatchingNode(model, {"calf_r", "Leg R 1", "mixamorig:RightLeg", "RightLeg"});
    FootR     = FindFirstMatchingNode(model, {"foot_r", "Leg R 2", "mixamorig:RightFoot", "RightFoot"});
    BallR     = FindFirstMatchingNode(model, {"ball_r", "Leg R 3", "mixamorig:RightToeBase", "RightToeBase"});

    UpperBodyMask.assign(static_cast<size_t>(nodeCount), 0.0f);

    // Explicitly lock pelvis & leg subtrees to weight 0, propagate 1.0 down from spine_02 / spine_03 / arms.
    auto isUnderBranch = [&](int node, int ancestor) {
        if (ancestor < 0) return false;
        int cur = node;
        for (int hop = 0; hop < 32 && cur >= 0; ++hop) {
            if (cur == ancestor) return true;
            cur = model.GetNodeParentIndex(cur);
        }
        return false;
    };

    const int torsoBranch = (Spine02 >= 0) ? Spine02 : ((Spine01 >= 0) ? Spine01 : Spine03);
    for (int i = 0; i < nodeCount; ++i) {
        if (i == Pelvis || isUnderBranch(i, ThighL) || isUnderBranch(i, ThighR)) {
            UpperBodyMask[static_cast<size_t>(i)] = 0.0f;
            continue;
        }
        if (i == Spine01) {
            UpperBodyMask[static_cast<size_t>(i)] = 0.45f;
        } else if (i == Spine02) {
            UpperBodyMask[static_cast<size_t>(i)] = 0.80f;
        } else if (isUnderBranch(i, torsoBranch) || isUnderBranch(i, UpperArmL) ||
                   isUnderBranch(i, UpperArmR) || isUnderBranch(i, ClavicleL) ||
                   isUnderBranch(i, ClavicleR) || isUnderBranch(i, Neck) || isUnderBranch(i, Head)) {
            UpperBodyMask[static_cast<size_t>(i)] = 1.0f;
        }
    }
}

// =============================================================================
// Analytical 3D Two-Bone IK Solver
// =============================================================================
TwoBoneIKOutput SolveTwoBoneLimbIK(
    const Vec3& rootPos,
    const Vec3& midPos,
    const Vec3& endPos,
    const Vec3& targetPos,
    const Vec3& poleDir,
    float minReachFrac,
    float maxReachFrac) noexcept {
    TwoBoneIKOutput out;
    const Vec3 curUpper = midPos - rootPos;
    const Vec3 curLower = endPos - midPos;
    const float lenA = curUpper.Length();
    const float lenB = curLower.Length();
    if (lenA < 1e-4f || lenB < 1e-4f) return out;

    Vec3 toTarget = targetPos - rootPos;
    float targetDist = toTarget.Length();
    const float minReach = std::max(std::abs(lenA - lenB) + 0.01f, (lenA + lenB) * minReachFrac);
    const float maxReach = (lenA + lenB) * maxReachFrac;
    targetDist = std::clamp(targetDist, minReach, maxReach);
    const Vec3 aimDir = (toTarget.Length() > 1e-5f) ? toTarget.Normalized() : curUpper.Normalized();
    const Vec3 clampedTarget = rootPos + aimDir * targetDist;

    // Orthonormal bend direction perpendicular to root->target in the pole plane.
    Vec3 orthoPole = poleDir - aimDir * Vec3::Dot(poleDir, aimDir);
    if (orthoPole.Length() < 1e-4f) {
        const Vec3 curBend = (midPos - rootPos) - aimDir * Vec3::Dot(midPos - rootPos, aimDir);
        orthoPole = (curBend.Length() > 1e-4f) ? curBend : Vec3(0.0f, 0.0f, 1.0f);
        if (Vec3::Cross(aimDir, orthoPole).Length() < 1e-4f) {
            orthoPole = {1.0f, 0.0f, 0.0f};
        }
        orthoPole = orthoPole - aimDir * Vec3::Dot(orthoPole, aimDir);
    }
    orthoPole = orthoPole.Normalized();

    const float cosAlpha = std::clamp(
        (lenA * lenA + targetDist * targetDist - lenB * lenB) / (2.0f * lenA * targetDist),
        -1.0f, 1.0f);
    const float sinAlpha = std::sqrt(std::max(0.0f, 1.0f - cosAlpha * cosAlpha));

    const Vec3 solvedMid = rootPos + aimDir * (lenA * cosAlpha) + orthoPole * (lenA * sinAlpha);
    const Vec3 desUpper = solvedMid - rootPos;
    const Quat qUpper = QuatFromToRotation(curUpper, desUpper);

    const Vec3 rotatedLower = RotateByQuat(qUpper, curLower);
    const Vec3 desLower = clampedTarget - solvedMid;
    const Quat qLower = QuatFromToRotation(rotatedLower, desLower);

    out.UpperDeltaWorld = qUpper;
    out.LowerDeltaWorld = qLower;
    out.SolvedMidPos = solvedMid;
    out.SolvedEndPos = clampedTarget;
    out.Solved = true;
    return out;
}

bool ApplyTwoBoneChainToPose(
    const Model& model,
    AnimPose& ioPose,
    int rootNodeIdx,
    int midNodeIdx,
    int endNodeIdx,
    const Vec3& targetModelPos,
    const Vec3& poleDirModel,
    float weight) {
    if (rootNodeIdx < 0 || midNodeIdx < 0 || endNodeIdx < 0 || !ioPose.Valid() || weight <= 1e-4f) {
        return false;
    }

    std::vector<Mat4> globals;
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return false;
    const size_t rIdx = static_cast<size_t>(rootNodeIdx);
    const size_t mIdx = static_cast<size_t>(midNodeIdx);
    const size_t eIdx = static_cast<size_t>(endNodeIdx);
    if (rIdx >= globals.size() || mIdx >= globals.size() || eIdx >= globals.size()) return false;

    const Vec3 pRoot = {globals[rIdx].m[12], globals[rIdx].m[13], globals[rIdx].m[14]};
    const Vec3 pMid  = {globals[mIdx].m[12], globals[mIdx].m[13], globals[mIdx].m[14]};
    const Vec3 pEnd  = {globals[eIdx].m[12], globals[eIdx].m[13], globals[eIdx].m[14]};

    const float w = std::clamp(weight, 0.0f, 1.0f);
    const Vec3 blendedTarget = Vec3::Lerp(pEnd, targetModelPos, w);
    const TwoBoneIKOutput ik = SolveTwoBoneLimbIK(pRoot, pMid, pEnd, blendedTarget, poleDirModel);
    if (!ik.Solved) return false;

    // Two sequential world-to-local passes handle arbitrary intermediate twist/scale bones cleanly.
    ApplyModelSpaceDeltaToNode(model, globals, ioPose, rootNodeIdx, ik.UpperDeltaWorld);
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return false;

    const Vec3 pMid2 = {globals[mIdx].m[12], globals[mIdx].m[13], globals[mIdx].m[14]};
    const Vec3 pEnd2 = {globals[eIdx].m[12], globals[eIdx].m[13], globals[eIdx].m[14]};
    const Quat qLowerFix = QuatFromToRotation(pEnd2 - pMid2, ik.SolvedEndPos - pMid2);
    ApplyModelSpaceDeltaToNode(model, globals, ioPose, midNodeIdx, qLowerFix);
    return true;
}

// =============================================================================
// Upper Body Mask Blending & Multi-Bone Aim Offset
// =============================================================================
void BlendUpperBodyMasked(
    const Model& model,
    const HumanoidBoneMap& boneMap,
    AnimPose& ioBasePose,
    const AnimPose& upperPose,
    float weight) {
    if (!ioBasePose.Valid() || !upperPose.Valid()) return;
    const float globalW = std::clamp(weight, 0.0f, 1.0f);
    if (globalW <= 1e-4f) return;

    const size_t nodeCount = std::min({ioBasePose.NodeCount(), upperPose.NodeCount(), boneMap.UpperBodyMask.size()});
    (void)model;
    for (size_t i = 0; i < nodeCount; ++i) {
        const float w = boneMap.UpperBodyMask[i] * globalW;
        if (w <= 1e-4f) continue;
        const int ni = static_cast<int>(i);
        const Quat baseR = Model::GetPoseNodeRotation(ioBasePose, ni);
        const Quat upperR = Model::GetPoseNodeRotation(upperPose, ni);
        Model::SetPoseNodeRotation(ioBasePose, ni, Quat::Slerp(baseR, upperR, w));
    }
}

void ApplyMultiBoneAimOffset(
    const Model& model,
    const HumanoidBoneMap& boneMap,
    AnimPose& ioPose,
    float pitchRad,
    float yawRad,
    float weight) {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    if (!ioPose.Valid() || w <= 1e-4f) return;
    if (std::abs(pitchRad) < 1e-4f && std::abs(yawRad) < 1e-4f) return;

    std::vector<Mat4> globals;
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return;

    struct ChainShare {
        int Node;
        float Share;
    };
    const std::array<ChainShare, 5> shares = {{
        {boneMap.Spine01, 0.20f},
        {boneMap.Spine02, 0.25f},
        {boneMap.Spine03, 0.25f},
        {boneMap.Neck,    0.15f},
        {boneMap.Head,    0.15f}
    }};

    for (const auto& entry : shares) {
        if (entry.Node < 0) continue;
        const Quat modelDelta = Quat::FromEuler(pitchRad * entry.Share * w, yawRad * entry.Share * w, 0.0f);
        ApplyModelSpaceDeltaToNode(model, globals, ioPose, entry.Node, modelDelta);
        // Keep globals coherent down the spine hierarchy so distal bones rotate cleanly
        model.ComputeGlobalNodeTransforms(ioPose, globals);
    }
}

// =============================================================================
// AnimPoseInertializer
// =============================================================================
void AnimPoseInertializer::Reset() noexcept {
    m_States.clear();
    m_Active = false;
}

void AnimPoseInertializer::TriggerTransition(
    const AnimPose& fromPose,
    const AnimPose& toPose,
    float halfLifeSeconds) {
    if (!fromPose.Valid() || !toPose.Valid() || fromPose.NodeCount() != toPose.NodeCount()) {
        m_Active = false;
        return;
    }

    const size_t n = fromPose.NodeCount();
    if (m_States.size() != n) m_States.assign(n, BoneOffsetState{});
    m_Omega = 4.6f / std::max(halfLifeSeconds, 0.05f);

    for (size_t i = 0; i < n; ++i) {
        const int ni = static_cast<int>(i);
        // Include current visual offset so interrupted transitions stay C0/C1 continuous
        const Vec3 shownPos = Model::GetPoseNodeTranslation(fromPose, ni) + m_States[i].PosOffset;
        const Vec3 targetPos = Model::GetPoseNodeTranslation(toPose, ni);
        m_States[i].PosOffset = shownPos - targetPos;
        m_States[i].PosVel = m_States[i].PosVel * 0.5f;

        const Quat prevDelta = Quat::FromAxisAngle(m_States[i].RotAxis, m_States[i].RotAngle);
        const Quat shownRot = (prevDelta * Model::GetPoseNodeRotation(fromPose, ni)).Normalized();
        const Quat targetRot = Model::GetPoseNodeRotation(toPose, ni);
        const Quat qDiff = (shownRot * QuatConjugate(targetRot)).Normalized();
        QuatToAxisAngle(qDiff, m_States[i].RotAxis, m_States[i].RotAngle);
        if (m_States[i].RotAngle > 2.2f) m_States[i].RotAngle = 2.2f;
        m_States[i].RotAngVel = 0.0f;
    }
    m_Active = true;
}

void AnimPoseInertializer::Apply(AnimPose& ioPose, float deltaTime) {
    if (!m_Active || !ioPose.Valid()) return;
    const float dt = std::clamp(deltaTime, 0.0f, 0.08f);
    const size_t n = std::min(ioPose.NodeCount(), m_States.size());
    bool anyRemaining = false;

    for (size_t i = 0; i < n; ++i) {
        BoneOffsetState& st = m_States[i];
        StepDampedSpring(st.PosOffset.x, st.PosVel.x, m_Omega, dt);
        StepDampedSpring(st.PosOffset.y, st.PosVel.y, m_Omega, dt);
        StepDampedSpring(st.PosOffset.z, st.PosVel.z, m_Omega, dt);
        StepDampedSpring(st.RotAngle,    st.RotAngVel, m_Omega, dt);

        const int ni = static_cast<int>(i);
        if (st.PosOffset.Length() > 1e-4f) {
            anyRemaining = true;
            Model::SetPoseNodeTranslation(ioPose, ni, Model::GetPoseNodeTranslation(ioPose, ni) + st.PosOffset);
        } else {
            st.PosOffset = {0.0f, 0.0f, 0.0f};
            st.PosVel = {0.0f, 0.0f, 0.0f};
        }

        if (std::abs(st.RotAngle) > 5e-4f) {
            anyRemaining = true;
            const Quat offsetQ = Quat::FromAxisAngle(st.RotAxis, st.RotAngle);
            const Quat baseQ = Model::GetPoseNodeRotation(ioPose, ni);
            Model::SetPoseNodeRotation(ioPose, ni, (offsetQ * baseQ).Normalized());
        } else {
            st.RotAngle = 0.0f;
            st.RotAngVel = 0.0f;
        }
    }

    m_Active = anyRemaining;
}

// =============================================================================
// HumanoidFootIKSolver
// =============================================================================
void HumanoidFootIKSolver::Reset() noexcept {
    m_PelvisOffset = 0.0f;
    m_LeftFootOffset = 0.0f;
    m_RightFootOffset = 0.0f;
    m_LeftNormal = {0.0f, 1.0f, 0.0f};
    m_RightNormal = {0.0f, 1.0f, 0.0f};
}

bool HumanoidFootIKSolver::ApplyFootToLeg(
    const Model& model,
    AnimPose& ioPose,
    int thighIdx,
    int calfIdx,
    int footIdx,
    const Vec3& kneePoleModel,
    float netModelLift,
    const Vec3& worldSurfaceNormal,
    const Mat4& worldToModel) {
    if (thighIdx < 0 || calfIdx < 0 || footIdx < 0) return false;

    std::vector<Mat4> globals;
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return false;
    const size_t fIdx = static_cast<size_t>(footIdx);
    if (fIdx >= globals.size()) return false;

    const Vec3 curFootModel{globals[fIdx].m[12], globals[fIdx].m[13], globals[fIdx].m[14]};
    const Vec3 targetFootModel = curFootModel + Vec3{0.0f, netModelLift, 0.0f};
    if (!ApplyTwoBoneChainToPose(model, ioPose, thighIdx, calfIdx, footIdx, targetFootModel, kneePoleModel, 1.0f)) {
        return false;
    }

    // Align ankle to surface slope (clamped to <= 28 degrees)
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return true;
    Vec3 localNormal = TransformVector(worldToModel, worldSurfaceNormal).Normalized();
    const Vec3 modelUp{0.0f, 1.0f, 0.0f};
    const float cosTilt = std::clamp(Vec3::Dot(modelUp, localNormal), -1.0f, 1.0f);
    const float tiltRad = std::acos(cosTilt);
    if (tiltRad > 0.01f) {
        const float maxTilt = 0.488f; // ~28 deg
        Vec3 tiltAxis = Vec3::Cross(modelUp, localNormal);
        if (tiltAxis.Length() > 1e-4f) {
            const Quat ankleAlign = Quat::FromAxisAngle(tiltAxis.Normalized(), std::min(tiltRad, maxTilt));
            ApplyModelSpaceDeltaToNode(model, globals, ioPose, footIdx, ankleAlign);
        }
    }
    return true;
}

void HumanoidFootIKSolver::Apply(
    const Model& model,
    const HumanoidBoneMap& boneMap,
    const Mat4& modelToWorld,
    PhysicsEngine* physics,
    float charGroundY,
    const Vec3& modelForwardDir,
    const std::function<float(float, float)>& fallbackGroundHeight,
    float deltaTime,
    float blendWeight,
    AnimPose& ioPose) {
    const float w = std::clamp(blendWeight, 0.0f, 1.0f);
    if (!ioPose.Valid() || !boneMap.HasPelvis() || w <= 1e-4f) return;

    std::vector<Mat4> globals;
    if (!model.ComputeGlobalNodeTransforms(ioPose, globals)) return;

    // AAA multi-ray foot ground sampling: 5-point cross pattern + slope-aware normal averaging
    auto sampleFootGround = [&](int footIdx, float& outOffset, Vec3& outNormal) {
        outOffset = 0.0f;
        outNormal = {0.0f, 1.0f, 0.0f};
        if (footIdx < 0 || static_cast<size_t>(footIdx) >= globals.size()) return;
        const Vec3 footModel{globals[static_cast<size_t>(footIdx)].m[12],
                             globals[static_cast<size_t>(footIdx)].m[13],
                             globals[static_cast<size_t>(footIdx)].m[14]};
        const Vec3 footWorld = TransformPoint(modelToWorld, footModel);

        if (physics) {
            // Multi-ray cross pattern: center + 4 surrounding points (front/back/left/right)
            // This gives much better ground detection on slopes, stairs, and uneven terrain
            constexpr float kSampleRadius = 0.06f; // 6cm spread around foot
            const Vec3 sampleOffsets[5] = {
                {0.0f, 0.0f, 0.0f},
                { kSampleRadius, 0.0f, 0.0f},
                {-kSampleRadius, 0.0f, 0.0f},
                {0.0f, 0.0f,  kSampleRadius},
                {0.0f, 0.0f, -kSampleRadius}
            };

            float totalWeight = 0.0f;
            float weightedHeight = 0.0f;
            Vec3 accumulatedNormal{0.0f, 0.0f, 0.0f};
            int hitCount = 0;

            for (int si = 0; si < 5; ++si) {
                const Vec3 sampleWorld = footWorld + sampleOffsets[si];
                const float rayTopY = std::max(sampleWorld.y, charGroundY) + 0.75f;
                const Ray ray(Vec3{sampleWorld.x, rayTopY, sampleWorld.z}, Vec3{0.0f, -1.0f, 0.0f});
                PhysicsRaycastHit hit;
                if (physics->Raycast(ray, 1.75f, hit) && hit.Hit) {
                    // Weight center sample more heavily
                    const float sampleWeight = (si == 0) ? 2.0f : 1.0f;
                    weightedHeight += hit.Point.y * sampleWeight;
                    totalWeight += sampleWeight;
                    accumulatedNormal = accumulatedNormal + hit.Normal * sampleWeight;
                    hitCount++;
                }
            }

            if (hitCount > 0 && totalWeight > 0.0f) {
                const float avgGroundY = weightedHeight / totalWeight;
                outOffset = std::clamp(avgGroundY - charGroundY, -0.30f, 0.22f);
                const Vec3 avgNormal = accumulatedNormal.Normalized();
                outNormal = avgNormal.Length() > 1e-4f ? avgNormal : Vec3{0.0f, 1.0f, 0.0f};
                return;
            }
        }
        if (fallbackGroundHeight) {
            // Multi-sample fallback for terrain height
            constexpr float kSampleRadius = 0.06f;
            const Vec3 sampleOffsets[5] = {
                {0.0f, 0.0f, 0.0f},
                { kSampleRadius, 0.0f, 0.0f},
                {-kSampleRadius, 0.0f, 0.0f},
                {0.0f, 0.0f,  kSampleRadius},
                {0.0f, 0.0f, -kSampleRadius}
            };
            float totalH = 0.0f;
            for (int si = 0; si < 5; ++si) {
                const Vec3 sp = footWorld + sampleOffsets[si];
                totalH += fallbackGroundHeight(sp.x, sp.z);
            }
            const float avgH = totalH / 5.0f;
            outOffset = std::clamp(avgH - charGroundY, -0.30f, 0.22f);
        }
    };

    float targetL = 0.0f, targetR = 0.0f;
    Vec3 normL{0.0f, 1.0f, 0.0f}, normR{0.0f, 1.0f, 0.0f};
    sampleFootGround(boneMap.FootL, targetL, normL);
    sampleFootGround(boneMap.FootR, targetR, normR);

    const float smooth = 1.0f - std::exp(-std::clamp(deltaTime, 0.001f, 0.1f) * 16.0f);
    m_LeftFootOffset  += (targetL * w - m_LeftFootOffset) * smooth;
    m_RightFootOffset += (targetR * w - m_RightFootOffset) * smooth;
    m_LeftNormal  = Vec3::Lerp(m_LeftNormal, normL, smooth).Normalized();
    m_RightNormal = Vec3::Lerp(m_RightNormal, normR, smooth).Normalized();

    // AAA pelvis compensation: weighted average of both feet (not just min)
    // When one foot is on a step, pelvis rises to midpoint to prevent over-extension
    // Weighted by foot plant state for smooth transitions
    const float avgFootOffset = (m_LeftFootOffset + m_RightFootOffset) * 0.5f;
    const float minFootOffset = std::min(m_LeftFootOffset, m_RightFootOffset);
    // Blend between min (conservative) and avg (natural) based on foot height difference
    const float footHeightDiff = std::abs(m_LeftFootOffset - m_RightFootOffset);
    const float blendFactor = std::clamp(footHeightDiff / 0.15f, 0.0f, 1.0f); // More diff = more avg
    const float targetPelvis = std::clamp(
        (1.0f - blendFactor) * minFootOffset + blendFactor * avgFootOffset,
        -0.30f, 0.08f);
    m_PelvisOffset += (targetPelvis - m_PelvisOffset) * smooth;

    // Map model-space vertical pelvis shift into pelvis-parent local space (handles cm/m scales automatically)
    if (std::abs(m_PelvisOffset) > 5e-4f) {
        const int pelvisParent = model.GetNodeParentIndex(boneMap.Pelvis);
        Mat4 invParent = Mat4::Identity();
        if (pelvisParent >= 0 && static_cast<size_t>(pelvisParent) < globals.size()) {
            invParent = globals[static_cast<size_t>(pelvisParent)].Inverse();
        }
        const Vec3 localDelta = TransformVector(invParent, Vec3{0.0f, m_PelvisOffset, 0.0f});
        const Vec3 curPelvisPos = Model::GetPoseNodeTranslation(ioPose, boneMap.Pelvis);
        Model::SetPoseNodeTranslation(ioPose, boneMap.Pelvis, curPelvisPos + localDelta);
    }

    const Mat4 worldToModel = modelToWorld.Inverse();
    const Vec3 kneePole = modelForwardDir.Length() > 1e-4f ? modelForwardDir.Normalized() : Vec3{0.0f, 0.0f, 1.0f};

    if (boneMap.HasLeftLegChain()) {
        ApplyFootToLeg(model, ioPose, boneMap.ThighL, boneMap.CalfL, boneMap.FootL,
                       kneePole, m_LeftFootOffset - m_PelvisOffset, m_LeftNormal, worldToModel);
    }
    if (boneMap.HasRightLegChain()) {
        ApplyFootToLeg(model, ioPose, boneMap.ThighR, boneMap.CalfR, boneMap.FootR,
                       kneePole, m_RightFootOffset - m_PelvisOffset, m_RightNormal, worldToModel);
    }
}

} // namespace Hela
