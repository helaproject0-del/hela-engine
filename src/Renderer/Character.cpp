#include "Character.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <iostream>

namespace Hela {

struct CharVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

const char* CharacterModel::GetStateName() const noexcept {
    switch (m_CurrentState) {
        case HeroAnimState::Idle:   return "Idle (Breathing)";
        case HeroAnimState::Walk:   return "Walk (Two-Bone IK)";
        case HeroAnimState::Sprint: return "Sprint (Full Stride)";
        case HeroAnimState::Jump:   return "Jump (Airborne)";
        case HeroAnimState::Cast:   return "Spell Cast (Conduit Aim)";
    }
    return "Unknown";
}

float CharacterModel::GetGroundElevation(float x, float z) const noexcept {
    float ax = std::abs(x);
    float az = std::abs(z);
    // 3-Tier Sanctuary Central Altar
    if (ax <= 2.4f && az <= 2.4f) return 0.27f;   // Tier 3
    if (ax <= 3.6f && az <= 3.6f) return 0.10f;   // Tier 2
    if (ax <= 4.75f && az <= 4.75f) return -0.13f; // Tier 1
    return -0.45f;                                // Courtyard Cobblestone Floor
}

TwoBoneIKResult CharacterModel::SolveTwoBoneIK(float hipY, float footY, float forwardZ, float L1, float L2) const noexcept {
    TwoBoneIKResult res;
    float dy = footY - hipY; // Downward distance (negative)
    float dz = forwardZ;     // Forward / backward stride offset
    float dist = std::sqrt(dy * dy + dz * dz);

    // Limit reach to prevent singularity at full extension
    float maxReach = (L1 + L2) * 0.998f;
    float minReach = std::abs(L1 - L2) + 0.005f;
    dist = std::clamp(dist, minReach, maxReach);

    // Base angle of target line from vertical down
    float baseAngle = std::atan2(dz, -dy);

    // Law of Cosines for Knee Interior Angle:
    // dist^2 = L1^2 + L2^2 - 2*L1*L2*cos(kneeInterior)
    float cosKnee = (L1 * L1 + L2 * L2 - dist * dist) / (2.0f * L1 * L2);
    cosKnee = std::clamp(cosKnee, -1.0f, 1.0f);
    float kneeInterior = std::acos(cosKnee);
    res.KneePitch = 3.14159265f - kneeInterior; // Knee flexion angle (bends backward)

    // Law of Cosines for Thigh Angle:
    // L2^2 = L1^2 + dist^2 - 2*L1*dist*cos(thighAngle)
    float cosThigh = (L1 * L1 + dist * dist - L2 * L2) / (2.0f * L1 * dist);
    cosThigh = std::clamp(cosThigh, -1.0f, 1.0f);
    float thighAngle = std::acos(cosThigh);

    res.HipPitch = baseAngle - thighAngle;
    res.FootPitch = -(res.HipPitch + res.KneePitch); // Keeps foot plate horizontal to ground
    res.Solved = true;
    return res;
}

void CharacterModel::BuildMesh() {
    std::vector<CharVertex> vertices;

    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 n, Vec3 tan, Vec3 col) {
        vertices.push_back({p1, n, col, {0.0f, 0.0f}, tan});
        vertices.push_back({p2, n, col, {1.0f, 0.0f}, tan});
        vertices.push_back({p3, n, col, {1.0f, 1.0f}, tan});
        vertices.push_back({p1, n, col, {0.0f, 0.0f}, tan});
        vertices.push_back({p3, n, col, {1.0f, 1.0f}, tan});
        vertices.push_back({p4, n, col, {0.0f, 1.0f}, tan});
    };

    Vec3 white = {1.0f, 1.0f, 1.0f};

    // Unit Cube [-0.5, 0.5] with Tangents
    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 0, 0}, white);
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, {-1, 0, 0}, white);
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 0, 0}, white);
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, {1, 0, 0}, white);
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 0, -1}, white);
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, {0, 0, 1}, white);

    glGenVertexArrays(1, &m_CubeVAO);
    glGenBuffers(1, &m_CubeVBO);

    glBindVertexArray(m_CubeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CubeVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(CharVertex), vertices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Position));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Normal));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Color));

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, TexCoord));

    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Tangent));

    glBindVertexArray(0);
}

bool CharacterModel::Initialize() {
    BuildMesh();
    std::cout << "[HELA OK] Next-Gen Skeletal Character Rig & Two-Bone Foot IK Initialized!" << std::endl;
    return true;
}

void CharacterModel::Update(float deltaTime, const Camera3D& camera, float spellRecoil, SpellElement activeElement) {
    m_ActiveElement = activeElement;
    m_CastRecoil = spellRecoil;

    bool isMoving = camera.IsMoving();
    bool isSprinting = camera.IsSprinting();
    bool isGrounded = camera.IsGrounded();
    bool isCasting = spellRecoil > 0.02f;

    // Smooth state blending weights
    float targetWalk = (isMoving && isGrounded) ? 1.0f : 0.0f;
    float targetSprint = (isSprinting && isMoving && isGrounded) ? 1.0f : 0.0f;
    float targetJump = (!isGrounded) ? 1.0f : 0.0f;
    float targetCast = isCasting ? 1.0f : 0.0f;

    m_WalkWeight   += (targetWalk - m_WalkWeight) * std::min(deltaTime * 10.0f, 1.0f);
    m_SprintWeight += (targetSprint - m_SprintWeight) * std::min(deltaTime * 8.5f, 1.0f);
    m_JumpWeight   += (targetJump - m_JumpWeight) * std::min(deltaTime * 12.0f, 1.0f);
    m_CastWeight   += (targetCast - m_CastWeight) * std::min(deltaTime * 14.0f, 1.0f);

    // Current State determination
    if (!isGrounded)            m_CurrentState = HeroAnimState::Jump;
    else if (isCasting)         m_CurrentState = HeroAnimState::Cast;
    else if (isSprinting)       m_CurrentState = HeroAnimState::Sprint;
    else if (isMoving)          m_CurrentState = HeroAnimState::Walk;
    else                        m_CurrentState = HeroAnimState::Idle;

    // Animation Cadence & Idle Breathing
    m_IdleTimer += deltaTime;
    if (isMoving && isGrounded) {
        float cadence = std::lerp(9.8f, 15.2f, m_SprintWeight);
        m_StrideTimer += deltaTime * cadence;
    } else {
        // Return stride gently to rest position
        float targetStride = std::round(m_StrideTimer / (2.0f * 3.14159f)) * (2.0f * 3.14159f);
        m_StrideTimer += (targetStride - m_StrideTimer) * std::min(deltaTime * 8.0f, 1.0f);
    }

    // Procedural Foot IK Raycasts for Ground Adaptation
    if (m_EnableFootIK) {
        Vec3 playerBase = camera.GetPlayerPosition();
        float yawRad = ToRadians(-camera.GetYaw() - 90.0f);
        Vec3 right = {std::cos(yawRad), 0.0f, -std::sin(yawRad)};
        Vec3 forward = {std::sin(yawRad), 0.0f, std::cos(yawRad)};

        float strideLen = std::lerp(0.32f, 0.54f, m_SprintWeight) * m_WalkWeight;
        float zNominalL = std::sin(m_StrideTimer) * strideLen;
        float zNominalR = -std::sin(m_StrideTimer) * strideLen;

        Vec3 posL = playerBase - right * 0.16f + forward * zNominalL;
        Vec3 posR = playerBase + right * 0.16f + forward * zNominalR;

        float groundL = GetGroundElevation(posL.x, posL.z);
        float groundR = GetGroundElevation(posR.x, posR.z);

        float targetOffsetL = groundL - playerBase.y;
        float targetOffsetR = groundR - playerBase.y;

        m_LeftFootIKOffset  += (targetOffsetL - m_LeftFootIKOffset) * std::min(deltaTime * 16.0f, 1.0f);
        m_RightFootIKOffset += (targetOffsetR - m_RightFootIKOffset) * std::min(deltaTime * 16.0f, 1.0f);
    } else {
        m_LeftFootIKOffset = 0.0f;
        m_RightFootIKOffset = 0.0f;
    }

    // Dynamic Multi-Segment Royal Cape Physics
    float baseCapeAngle = std::lerp(0.08f, 0.44f, m_SprintWeight);
    if (!isGrounded) baseCapeAngle = 0.52f;
    float windRipple = std::sin(m_IdleTimer * 5.2f) * 0.045f;

    m_CapeMidAngle += (baseCapeAngle + windRipple - m_CapeMidAngle) * std::min(deltaTime * 12.0f, 1.0f);
    m_CapeLowAngle += (m_CapeMidAngle * 1.35f + windRipple * 1.4f - m_CapeLowAngle) * std::min(deltaTime * 9.0f, 1.0f);
}

void CharacterModel::Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                            int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera) {
    if (!camera.IsThirdPerson() || camera.IsFlyMode()) {
        return; // Spectator / FPS mode: hide mesh to prevent camera clipping
    }

    Vec3 playerPos = camera.GetPlayerPosition();
    float yaw = camera.GetYaw();

    // Procedural Animation Kinematics
    float breathe = std::sin(m_IdleTimer * 2.2f) * 0.016f;
    float verticalBounce = (m_WalkWeight > 0.01f) ?
                           std::abs(std::sin(m_StrideTimer)) * std::lerp(0.042f, 0.075f, m_SprintWeight) * m_WalkWeight :
                           breathe;

    float forwardLean = std::lerp(0.0f, std::lerp(0.08f, 0.22f, m_SprintWeight), m_WalkWeight);
    if (m_JumpWeight > 0.1f) forwardLean = std::lerp(forwardLean, 0.12f, m_JumpWeight);

    // Dynamic crouching when absorbing foot height differences
    float avgIKOffset = (m_LeftFootIKOffset + m_RightFootIKOffset) * 0.5f;
    float crouchShift = std::clamp(avgIKOffset * 0.35f, -0.15f, 0.15f);

    // Player Root Coordinate Frame (Facing Camera Look Yaw)
    Mat4 root = Mat4::Translation({playerPos.x, playerPos.y + verticalBounce + crouchShift, playerPos.z}) *
                Mat4::RotateY(ToRadians(-yaw - 90.0f)) *
                Mat4::RotateX(forwardLean);

    glBindVertexArray(m_CubeVAO);

    auto setPBR = [&](float metal, float rough, float ao, float emissive) {
        if (locMetallic >= 0) glUniform1f(locMetallic, metal);
        if (locRoughness >= 0) glUniform1f(locRoughness, rough);
        if (locAO >= 0) glUniform1f(locAO, ao);
        if (locEmissive >= 0) glUniform1f(locEmissive, emissive);
        if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);
    };

    // -------------------------------------------------------------------------
    // 1. Torso / Breastplate Cuirass (Articulated Segmented Armor Plate)
    // -------------------------------------------------------------------------
    setPBR(0.88f, 0.28f, 1.0f, 0.0f);
    {
        // Central Breastplate
        Mat4 chest = root * Mat4::Translation({0.0f, 1.25f, 0.0f}) * Mat4::Scale({0.48f, 0.44f, 0.28f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, chest.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Gold Trim Collar & Gorget
        setPBR(0.96f, 0.20f, 1.0f, 0.0f);
        Mat4 gorget = root * Mat4::Translation({0.0f, 1.48f, 0.02f}) * Mat4::Scale({0.36f, 0.08f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, gorget.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 2. Articulated Shoulder Pauldrons (Flanged Guards)
    // -------------------------------------------------------------------------
    setPBR(0.92f, 0.22f, 1.0f, 0.0f);
    {
        Mat4 pL = root * Mat4::Translation({-0.31f, 1.42f, 0.0f}) * Mat4::Scale({0.18f, 0.14f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, pL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 pR = root * Mat4::Translation({ 0.31f, 1.42f, 0.0f}) * Mat4::Scale({0.18f, 0.14f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, pR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 3. Pelvis & War Belt
    // -------------------------------------------------------------------------
    setPBR(0.75f, 0.42f, 1.0f, 0.0f);
    {
        Mat4 belt = root * Mat4::Translation({0.0f, 0.98f, 0.0f}) * Mat4::Scale({0.42f, 0.16f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, belt.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 4. Head & Cyber-Ancient Helmet with Glowing Visor
    // -------------------------------------------------------------------------
    setPBR(0.90f, 0.26f, 1.0f, 0.0f);
    {
        float pitchClamp = std::clamp(camera.GetPitch() * 0.45f, -30.0f, 30.0f);
        Mat4 head = root * Mat4::Translation({0.0f, 1.62f, 0.02f}) *
                    Mat4::RotateX(ToRadians(pitchClamp)) *
                    Mat4::Scale({0.26f, 0.28f, 0.28f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, head.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Visor Slot - Intense HDR Cyan Emissive Glow!
        setPBR(0.05f, 0.10f, 1.0f, 4.8f);
        Mat4 visor = root * Mat4::Translation({0.0f, 1.62f, 0.02f}) *
                     Mat4::RotateX(ToRadians(pitchClamp)) *
                     Mat4::Translation({0.0f, 0.02f, 0.145f}) *
                     Mat4::Scale({0.20f, 0.055f, 0.02f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, visor.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 5. Left Arm Articulation (Natural Counter-Swing)
    // -------------------------------------------------------------------------
    setPBR(0.85f, 0.35f, 1.0f, 0.0f);
    {
        float swingAngle = -std::sin(m_StrideTimer) * std::lerp(0.40f, 0.72f, m_SprintWeight) * m_WalkWeight;
        if (m_JumpWeight > 0.1f) swingAngle = std::lerp(swingAngle, -0.35f, m_JumpWeight);

        // Shoulder Pivot -> Upper Arm (Biceps)
        Mat4 shoulderL = root * Mat4::Translation({-0.30f, 1.35f, 0.0f}) * Mat4::RotateX(swingAngle);
        Mat4 upperArmL = shoulderL * Mat4::Translation({0.0f, -0.12f, 0.0f}) * Mat4::Scale({0.13f, 0.24f, 0.14f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, upperArmL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Elbow Joint -> Forearm
        float elbowFlex = std::lerp(0.20f, 0.65f, m_SprintWeight) * m_WalkWeight;
        Mat4 elbowL = shoulderL * Mat4::Translation({0.0f, -0.24f, 0.0f}) * Mat4::RotateX(elbowFlex);
        Mat4 foreArmL = elbowL * Mat4::Translation({0.0f, -0.12f, 0.0f}) * Mat4::Scale({0.12f, 0.24f, 0.13f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, foreArmL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Gauntlet Hand
        Mat4 handL = elbowL * Mat4::Translation({0.0f, -0.26f, 0.0f}) * Mat4::Scale({0.10f, 0.08f, 0.12f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, handL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 6. Right Arm Articulation (Walk Swing + Arcane Spell Conduit Cast Stance)
    // -------------------------------------------------------------------------
    setPBR(0.85f, 0.35f, 1.0f, 0.0f);
    {
        float swingAngleR = std::sin(m_StrideTimer) * std::lerp(0.40f, 0.72f, m_SprintWeight) * m_WalkWeight;
        if (m_JumpWeight > 0.1f) swingAngleR = std::lerp(swingAngleR, 0.35f, m_JumpWeight);

        // Aim pitch when casting spell
        float castPitch = ToRadians(-camera.GetPitch() * 0.85f);
        float armPitchR = std::lerp(swingAngleR, castPitch - 0.75f - m_CastRecoil * 0.45f, m_CastWeight);

        Mat4 shoulderR = root * Mat4::Translation({ 0.30f, 1.35f, 0.0f}) * Mat4::RotateX(armPitchR);
        Mat4 upperArmR = shoulderR * Mat4::Translation({0.0f, -0.12f, 0.0f}) * Mat4::Scale({0.13f, 0.24f, 0.14f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, upperArmR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Forearm
        float elbowFlexR = std::lerp(std::lerp(0.20f, 0.65f, m_SprintWeight) * m_WalkWeight, 0.30f, m_CastWeight);
        Mat4 elbowR = shoulderR * Mat4::Translation({0.0f, -0.24f, 0.0f}) * Mat4::RotateX(elbowFlexR);
        Mat4 foreArmR = elbowR * Mat4::Translation({0.0f, -0.12f, 0.0f}) * Mat4::Scale({0.12f, 0.24f, 0.13f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, foreArmR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Gauntlet Hand
        Mat4 handR = elbowR * Mat4::Translation({0.0f, -0.26f, 0.0f}) * Mat4::Scale({0.10f, 0.08f, 0.12f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, handR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Arcane Conduit Palm Focus (Emissive Plasma Glow matching Active Element!)
        if (m_CastWeight > 0.05f) {
            float glowEmissive = 3.5f + m_CastRecoil * 6.0f;
            setPBR(0.10f, 0.10f, 1.0f, glowEmissive);
            Mat4 conduit = elbowR * Mat4::Translation({0.0f, -0.31f, 0.02f}) * Mat4::Scale({0.08f, 0.03f, 0.08f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, conduit.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // -------------------------------------------------------------------------
    // 7. Left & Right Legs with Analytical Two-Bone Inverse Kinematics (IK)
    // -------------------------------------------------------------------------
    const float L1 = 0.44f; // Thigh length (meters)
    const float L2 = 0.44f; // Calf / Shin length (meters)
    const float hipY = 0.88f;

    // Nominal foot cycle
    float strideLen = std::lerp(0.30f, 0.52f, m_SprintWeight) * m_WalkWeight;
    float stepLiftL = (m_WalkWeight > 0.01f) ? std::max(0.0f, std::cos(m_StrideTimer)) * std::lerp(0.08f, 0.14f, m_SprintWeight) : 0.0f;
    float stepLiftR = (m_WalkWeight > 0.01f) ? std::max(0.0f, -std::cos(m_StrideTimer)) * std::lerp(0.08f, 0.14f, m_SprintWeight) : 0.0f;

    float forwardZL = std::sin(m_StrideTimer) * strideLen;
    float forwardZR = -std::sin(m_StrideTimer) * strideLen;

    float footTargetYL = m_LeftFootIKOffset + stepLiftL;
    float footTargetYR = m_RightFootIKOffset + stepLiftR;

    if (m_JumpWeight > 0.1f) {
        footTargetYL = std::lerp(footTargetYL, 0.18f, m_JumpWeight);
        footTargetYR = std::lerp(footTargetYR, 0.14f, m_JumpWeight);
        forwardZL = std::lerp(forwardZL, -0.10f, m_JumpWeight);
        forwardZR = std::lerp(forwardZR, 0.12f, m_JumpWeight);
    }

    TwoBoneIKResult ikL = SolveTwoBoneIK(hipY, footTargetYL, forwardZL, L1, L2);
    TwoBoneIKResult ikR = SolveTwoBoneIK(hipY, footTargetYR, forwardZR, L1, L2);

    // Render Left Leg Rig
    setPBR(0.78f, 0.38f, 1.0f, 0.0f);
    {
        // Hip Socket -> Thigh
        Mat4 hipL = root * Mat4::Translation({-0.15f, hipY, 0.0f}) * Mat4::RotateX(ikL.HipPitch);
        Mat4 thighL = hipL * Mat4::Translation({0.0f, -L1 * 0.5f, 0.0f}) * Mat4::Scale({0.16f, L1, 0.18f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, thighL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Knee Joint & Pole Cop Armor Guard
        setPBR(0.92f, 0.22f, 1.0f, 0.0f);
        Mat4 kneeL = hipL * Mat4::Translation({0.0f, -L1, 0.0f}) * Mat4::RotateX(ikL.KneePitch);
        Mat4 kneeCopL = kneeL * Mat4::Translation({0.0f, 0.0f, 0.06f}) * Mat4::Scale({0.14f, 0.10f, 0.08f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, kneeCopL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Shin Greaves (Calf)
        setPBR(0.80f, 0.35f, 1.0f, 0.0f);
        Mat4 calfL = kneeL * Mat4::Translation({0.0f, -L2 * 0.5f, 0.0f}) * Mat4::Scale({0.14f, L2, 0.16f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, calfL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Sabaton Armored Foot Plate (Conforms horizontally to ground!)
        setPBR(0.86f, 0.30f, 1.0f, 0.0f);
        Mat4 footL = kneeL * Mat4::Translation({0.0f, -L2, 0.0f}) *
                     Mat4::RotateX(ikL.FootPitch) *
                     Mat4::Translation({0.0f, 0.035f, 0.06f}) *
                     Mat4::Scale({0.15f, 0.07f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, footL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // Render Right Leg Rig
    setPBR(0.78f, 0.38f, 1.0f, 0.0f);
    {
        // Hip Socket -> Thigh
        Mat4 hipR = root * Mat4::Translation({ 0.15f, hipY, 0.0f}) * Mat4::RotateX(ikR.HipPitch);
        Mat4 thighR = hipR * Mat4::Translation({0.0f, -L1 * 0.5f, 0.0f}) * Mat4::Scale({0.16f, L1, 0.18f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, thighR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Knee Joint & Pole Cop Armor Guard
        setPBR(0.92f, 0.22f, 1.0f, 0.0f);
        Mat4 kneeR = hipR * Mat4::Translation({0.0f, -L1, 0.0f}) * Mat4::RotateX(ikR.KneePitch);
        Mat4 kneeCopR = kneeR * Mat4::Translation({0.0f, 0.0f, 0.06f}) * Mat4::Scale({0.14f, 0.10f, 0.08f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, kneeCopR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Shin Greaves (Calf)
        setPBR(0.80f, 0.35f, 1.0f, 0.0f);
        Mat4 calfR = kneeR * Mat4::Translation({0.0f, -L2 * 0.5f, 0.0f}) * Mat4::Scale({0.14f, L2, 0.16f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, calfR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Sabaton Armored Foot Plate
        setPBR(0.86f, 0.30f, 1.0f, 0.0f);
        Mat4 footR = kneeR * Mat4::Translation({0.0f, -L2, 0.0f}) *
                     Mat4::RotateX(ikR.FootPitch) *
                     Mat4::Translation({0.0f, 0.035f, 0.06f}) *
                     Mat4::Scale({0.15f, 0.07f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, footR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 8. Multi-Segment Chained Royal Cape (Physical Drag & Inertial Flare)
    // -------------------------------------------------------------------------
    setPBR(0.10f, 0.85f, 1.0f, 0.0f); // Dark velvet fabric with high roughness
    {
        // Segment 1 (Shoulder Mount)
        Mat4 cape1 = root * Mat4::Translation({0.0f, 1.42f, -0.15f}) *
                     Mat4::RotateX(m_CapeMidAngle * 0.45f) *
                     Mat4::Translation({0.0f, -0.15f, 0.0f}) *
                     Mat4::Scale({0.44f, 0.30f, 0.035f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, cape1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Segment 2 (Mid-Back with Wind Lag)
        Mat4 cape2 = root * Mat4::Translation({0.0f, 1.42f, -0.15f}) *
                     Mat4::RotateX(m_CapeMidAngle) *
                     Mat4::Translation({0.0f, -0.44f, -0.015f}) *
                     Mat4::Scale({0.46f, 0.32f, 0.032f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, cape2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Segment 3 (Lower Hem Undulation)
        Mat4 cape3 = root * Mat4::Translation({0.0f, 1.42f, -0.15f}) *
                     Mat4::RotateX(m_CapeLowAngle) *
                     Mat4::Translation({0.0f, -0.74f, -0.03f}) *
                     Mat4::Scale({0.48f, 0.32f, 0.028f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, cape3.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    glBindVertexArray(0);
}

CharacterModel::~CharacterModel() {
    if (m_CubeVAO) glDeleteVertexArrays(1, &m_CubeVAO);
    if (m_CubeVBO) glDeleteBuffers(1, &m_CubeVBO);
}

} // namespace Hela
