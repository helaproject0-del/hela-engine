#include "Character.h"
#include "../Audio/AudioEngine.h"
#include "ParticleSystem.h"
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

// =============================================================================
// MoCap Bone Pose Implementation
// =============================================================================
MoCapPose MoCapPose::Identity() noexcept {
    MoCapPose p;
    p.RootOffset    = {0.0f, 0.0f, 0.0f};
    p.RootRot       = Quat::Identity();
    p.SpineRot      = Quat::Identity();
    p.ChestRot      = Quat::Identity();
    p.HeadRot       = Quat::Identity();
    p.LeftClavicle  = Quat::Identity();
    p.LeftArm       = Quat::Identity();
    p.LeftForearm   = Quat::Identity();
    p.LeftHand      = Quat::Identity();
    p.RightClavicle = Quat::Identity();
    p.RightArm      = Quat::Identity();
    p.RightForearm  = Quat::Identity();
    p.RightHand     = Quat::Identity();
    p.LeftHip       = Quat::Identity();
    p.LeftKnee      = Quat::Identity();
    p.LeftAnkle     = Quat::Identity();
    p.RightHip      = Quat::Identity();
    p.RightKnee     = Quat::Identity();
    p.RightAnkle    = Quat::Identity();
    return p;
}

MoCapPose MoCapPose::Slerp(const MoCapPose& a, const MoCapPose& b, float t) noexcept {
    MoCapPose r;
    r.RootOffset    = a.RootOffset + (b.RootOffset - a.RootOffset) * t;
    r.RootRot       = Quat::Slerp(a.RootRot, b.RootRot, t);
    r.SpineRot      = Quat::Slerp(a.SpineRot, b.SpineRot, t);
    r.ChestRot      = Quat::Slerp(a.ChestRot, b.ChestRot, t);
    r.HeadRot       = Quat::Slerp(a.HeadRot, b.HeadRot, t);
    r.LeftClavicle  = Quat::Slerp(a.LeftClavicle, b.LeftClavicle, t);
    r.LeftArm       = Quat::Slerp(a.LeftArm, b.LeftArm, t);
    r.LeftForearm   = Quat::Slerp(a.LeftForearm, b.LeftForearm, t);
    r.LeftHand      = Quat::Slerp(a.LeftHand, b.LeftHand, t);
    r.RightClavicle = Quat::Slerp(a.RightClavicle, b.RightClavicle, t);
    r.RightArm      = Quat::Slerp(a.RightArm, b.RightArm, t);
    r.RightForearm  = Quat::Slerp(a.RightForearm, b.RightForearm, t);
    r.RightHand     = Quat::Slerp(a.RightHand, b.RightHand, t);
    r.LeftHip       = Quat::Slerp(a.LeftHip, b.LeftHip, t);
    r.LeftKnee      = Quat::Slerp(a.LeftKnee, b.LeftKnee, t);
    r.LeftAnkle     = Quat::Slerp(a.LeftAnkle, b.LeftAnkle, t);
    r.RightHip      = Quat::Slerp(a.RightHip, b.RightHip, t);
    r.RightKnee     = Quat::Slerp(a.RightKnee, b.RightKnee, t);
    r.RightAnkle    = Quat::Slerp(a.RightAnkle, b.RightAnkle, t);
    return r;
}

CharacterModel::~CharacterModel() {
    if (m_CylinderVAO) { glDeleteVertexArrays(1, &m_CylinderVAO); glDeleteBuffers(1, &m_CylinderVBO); }
    if (m_SphereVAO)   { glDeleteVertexArrays(1, &m_SphereVAO);   glDeleteBuffers(1, &m_SphereVBO); }
    if (m_BoxVAO)      { glDeleteVertexArrays(1, &m_BoxVAO);      glDeleteBuffers(1, &m_BoxVBO); }
}

const char* CharacterModel::GetStateName() const noexcept {
    switch (m_CurrentState) {
        case HeroAnimState::Idle:   return "MoCap Idle (Biomechanical Weight Shift)";
        case HeroAnimState::Walk:   return "MoCap Walk (8-Phase Human Gait + IK)";
        case HeroAnimState::Sprint: return "MoCap Sprint (Athletic Drive)";
        case HeroAnimState::Jump:   return "MoCap Jump (Airborne Ballistics)";
        case HeroAnimState::Cast:   return "MoCap Cast (Combat Stance & Conduit)";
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

    float maxReach = (L1 + L2) * 0.998f;
    float minReach = std::abs(L1 - L2) + 0.005f;
    dist = std::clamp(dist, minReach, maxReach);

    float baseAngle = std::atan2(dz, -dy);

    // Law of Cosines for Knee Interior Angle:
    float cosKnee = (L1 * L1 + L2 * L2 - dist * dist) / (2.0f * L1 * L2);
    cosKnee = std::clamp(cosKnee, -1.0f, 1.0f);
    float kneeInterior = std::acos(cosKnee);
    res.KneePitch = 3.14159265f - kneeInterior;

    // Law of Cosines for Thigh Angle:
    float cosThigh = (L1 * L1 + dist * dist - L2 * L2) / (2.0f * L1 * dist);
    cosThigh = std::clamp(cosThigh, -1.0f, 1.0f);
    float thighAngle = std::acos(cosThigh);

    res.HipPitch = baseAngle - thighAngle;
    res.FootPitch = -(res.HipPitch + res.KneePitch);
    res.Solved = true;
    return res;
}

// =============================================================================
// Procedural High-Fidelity Mannequin Geometry Generators
// =============================================================================
void CharacterModel::BuildSmoothCylinderMesh() {
    std::vector<CharVertex> vertices;
    const int segments = 16;
    const float radius = 0.5f;
    const float halfHeight = 0.5f;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    // Curved Side Walls
    for (int i = 0; i < segments; ++i) {
        float a1 = (float)i / (float)segments * 2.0f * PI;
        float a2 = (float)(i + 1) / (float)segments * 2.0f * PI;

        float c1 = std::cos(a1), s1 = std::sin(a1);
        float c2 = std::cos(a2), s2 = std::sin(a2);

        Vec3 n1 = {c1, 0.0f, s1};
        Vec3 n2 = {c2, 0.0f, s2};
        Vec3 t1 = {-s1, 0.0f, c1};
        Vec3 t2 = {-s2, 0.0f, c2};

        Vec3 p1_top = {c1 * radius,  halfHeight, s1 * radius};
        Vec3 p2_top = {c2 * radius,  halfHeight, s2 * radius};
        Vec3 p1_bot = {c1 * radius, -halfHeight, s1 * radius};
        Vec3 p2_bot = {c2 * radius, -halfHeight, s2 * radius};

        float u1 = (float)i / (float)segments;
        float u2 = (float)(i + 1) / (float)segments;

        // Quad = 2 Triangles
        vertices.push_back({p1_top, n1, white, {u1, 1.0f}, t1});
        vertices.push_back({p1_bot, n1, white, {u1, 0.0f}, t1});
        vertices.push_back({p2_bot, n2, white, {u2, 0.0f}, t2});

        vertices.push_back({p1_top, n1, white, {u1, 1.0f}, t1});
        vertices.push_back({p2_bot, n2, white, {u2, 0.0f}, t2});
        vertices.push_back({p2_top, n2, white, {u2, 1.0f}, t2});

        // Top Cap Fan
        Vec3 nTop = {0.0f, 1.0f, 0.0f};
        Vec3 tTop = {1.0f, 0.0f, 0.0f};
        vertices.push_back({{0.0f, halfHeight, 0.0f}, nTop, white, {0.5f, 0.5f}, tTop});
        vertices.push_back({p2_top, nTop, white, {0.5f + c2 * 0.5f, 0.5f + s2 * 0.5f}, tTop});
        vertices.push_back({p1_top, nTop, white, {0.5f + c1 * 0.5f, 0.5f + s1 * 0.5f}, tTop});

        // Bottom Cap Fan
        Vec3 nBot = {0.0f, -1.0f, 0.0f};
        Vec3 tBot = {-1.0f, 0.0f, 0.0f};
        vertices.push_back({{0.0f, -halfHeight, 0.0f}, nBot, white, {0.5f, 0.5f}, tBot});
        vertices.push_back({p1_bot, nBot, white, {0.5f + c1 * 0.5f, 0.5f - s1 * 0.5f}, tBot});
        vertices.push_back({p2_bot, nBot, white, {0.5f + c2 * 0.5f, 0.5f - s2 * 0.5f}, tBot});
    }

    m_CylinderVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_CylinderVAO);
    glGenBuffers(1, &m_CylinderVBO);
    glBindVertexArray(m_CylinderVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CylinderVBO);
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

void CharacterModel::BuildSmoothSphereMesh() {
    std::vector<CharVertex> vertices;
    const int rings = 14;
    const int sectors = 16;
    const float radius = 0.5f;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    for (int r = 0; r < rings; ++r) {
        float phi1 = (float)r / (float)rings * PI;
        float phi2 = (float)(r + 1) / (float)rings * PI;

        float y1 = std::cos(phi1) * radius;
        float y2 = std::cos(phi2) * radius;
        float r1 = std::sin(phi1) * radius;
        float r2 = std::sin(phi2) * radius;

        for (int s = 0; s < sectors; ++s) {
            float theta1 = (float)s / (float)sectors * 2.0f * PI;
            float theta2 = (float)(s + 1) / (float)sectors * 2.0f * PI;

            Vec3 p1 = {r1 * std::cos(theta1), y1, r1 * std::sin(theta1)};
            Vec3 p2 = {r1 * std::cos(theta2), y1, r1 * std::sin(theta2)};
            Vec3 p3 = {r2 * std::cos(theta2), y2, r2 * std::sin(theta2)};
            Vec3 p4 = {r2 * std::cos(theta1), y2, r2 * std::sin(theta1)};

            Vec3 n1 = p1.Normalized();
            Vec3 n2 = p2.Normalized();
            Vec3 n3 = p3.Normalized();
            Vec3 n4 = p4.Normalized();

            Vec3 t1 = {-std::sin(theta1), 0.0f, std::cos(theta1)};
            Vec3 t2 = {-std::sin(theta2), 0.0f, std::cos(theta2)};

            float u1 = (float)s / (float)sectors;
            float u2 = (float)(s + 1) / (float)sectors;
            float v1 = (float)r / (float)rings;
            float v2 = (float)(r + 1) / (float)rings;

            vertices.push_back({p1, n1, white, {u1, v1}, t1});
            vertices.push_back({p4, n4, white, {u1, v2}, t1});
            vertices.push_back({p3, n3, white, {u2, v2}, t2});

            vertices.push_back({p1, n1, white, {u1, v1}, t1});
            vertices.push_back({p3, n3, white, {u2, v2}, t2});
            vertices.push_back({p2, n2, white, {u2, v1}, t2});
        }
    }

    m_SphereVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_SphereVAO);
    glGenBuffers(1, &m_SphereVBO);
    glBindVertexArray(m_SphereVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_SphereVBO);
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

void CharacterModel::BuildBeveledBoxMesh() {
    std::vector<CharVertex> vertices;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 n, Vec3 tan) {
        vertices.push_back({p1, n, white, {0.0f, 0.0f}, tan});
        vertices.push_back({p2, n, white, {1.0f, 0.0f}, tan});
        vertices.push_back({p3, n, white, {1.0f, 1.0f}, tan});
        vertices.push_back({p1, n, white, {0.0f, 0.0f}, tan});
        vertices.push_back({p3, n, white, {1.0f, 1.0f}, tan});
        vertices.push_back({p4, n, white, {0.0f, 1.0f}, tan});
    };

    // Standard Unit Cube [-0.5, 0.5]
    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 0, 0});
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, {-1, 0, 0});
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 0, 0});
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, {1, 0, 0});
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 0, -1});
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, {0, 0, 1});

    m_BoxVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_BoxVAO);
    glGenBuffers(1, &m_BoxVBO);
    glBindVertexArray(m_BoxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_BoxVBO);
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

void CharacterModel::BuildMannequinMeshes() {
    BuildSmoothCylinderMesh();
    BuildSmoothSphereMesh();
    BuildBeveledBoxMesh();
}

bool CharacterModel::Initialize() {
    BuildMannequinMeshes();
    m_CurrentPose = MoCapPose::Identity();

    // 1. Masterwork Dark Damascus Iron & Burnished Bronze Knight Armor (256x256 PBR)
    const int armorSize = 256;
    std::vector<uint8_t> armorAlbedo(armorSize * armorSize * 4);
    std::vector<float> armorHeight(armorSize * armorSize);
    std::vector<float> armorRough(armorSize * armorSize);

    for (int y = 0; y < armorSize; ++y) {
        for (int x = 0; x < armorSize; ++x) {
            float fx = static_cast<float>(x) / armorSize;
            float fy = static_cast<float>(y) / armorSize;

            float fold = std::sin(fx * 32.0f + std::sin(fy * 24.0f) * 4.0f) * 0.5f + 0.5f;
            float microGrain = ((x * 17 + y * 31) % 19) / 19.0f * 0.04f;

            float r = 0.18f + fold * 0.05f + microGrain;
            float g = 0.20f + fold * 0.05f + microGrain;
            float b = 0.24f + fold * 0.06f + microGrain;

            float height = 0.50f + fold * 0.05f;
            float rough = 0.24f + fold * 0.06f;

            float borderX = std::min(fx, 1.0f - fx);
            float borderY = std::min(fy, 1.0f - fy);
            float distBorder = std::min(borderX, borderY);

            if (distBorder < 0.055f) {
                float t = distBorder / 0.055f;
                r = 0.86f * (1.0f - t) + r * t;
                g = 0.68f * (1.0f - t) + g * t;
                b = 0.32f * (1.0f - t) + b * t;
                height = 0.62f * (1.0f - t) + height * t;
                rough = 0.18f;
            }

            int idx = y * armorSize + x;
            armorHeight[idx] = height;
            armorRough[idx] = rough;

            int rgba = idx * 4;
            armorAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 3] = 255;
        }
    }
    m_TexWhiteArmor = std::make_unique<Texture2D>();
    m_TexWhiteArmor->LoadFromMemory(armorSize, armorSize, armorAlbedo.data());
    m_TexArmorNormal = Texture2D::CreateNormalAndRoughness(armorSize, armorSize, armorHeight.data(), armorRough.data(), 3.2f);

    // 2. Interlocking Mithril & Carbon Chainmail Joints (128x128 PBR)
    const int jointSize = 128;
    std::vector<uint8_t> jointAlbedo(jointSize * jointSize * 4);
    std::vector<float> jointHeight(jointSize * jointSize);
    std::vector<float> jointRough(jointSize * jointSize);

    for (int y = 0; y < jointSize; ++y) {
        for (int x = 0; x < jointSize; ++x) {
            float fx = static_cast<float>(x) / jointSize;
            float fy = static_cast<float>(y) / jointSize;

            float rx = std::fmod(fx * 24.0f, 1.0f) - 0.5f;
            float ry = std::fmod(fy * 24.0f, 1.0f) - 0.5f;
            float ringDist = std::abs(std::sqrt(rx * rx + ry * ry) - 0.32f);
            float link = std::clamp((0.10f - ringDist) * 10.0f, 0.0f, 1.0f);

            float r = 0.12f + link * 0.35f;
            float g = 0.13f + link * 0.38f;
            float b = 0.16f + link * 0.42f;

            float height = 0.35f + link * 0.30f;
            float rough = 0.48f - link * 0.18f;

            int idx = y * jointSize + x;
            jointHeight[idx] = height;
            jointRough[idx] = rough;

            int rgba = idx * 4;
            jointAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 3] = 255;
        }
    }
    m_TexDarkJoint = std::make_unique<Texture2D>();
    m_TexDarkJoint->LoadFromMemory(jointSize, jointSize, jointAlbedo.data());
    m_TexJointNormal = Texture2D::CreateNormalAndRoughness(jointSize, jointSize, jointHeight.data(), jointRough.data(), 2.8f);

    // 3. Unreal Engine Electric Cyan & Sapphire Energy Core (128x128 PBR)
    const int glowSize = 128;
    std::vector<uint8_t> glowAlbedo(glowSize * glowSize * 4);
    for (int y = 0; y < glowSize; ++y) {
        for (int x = 0; x < glowSize; ++x) {
            float fx = static_cast<float>(x) / glowSize - 0.5f;
            float fy = static_cast<float>(y) / glowSize - 0.5f;
            float d = std::sqrt(fx * fx + fy * fy) * 2.0f;
            d = std::clamp(d, 0.0f, 1.0f);

            float r = (1.0f - d) * 0.65f;
            float g = (1.0f - d * 0.7f) * 0.95f;
            float b = 1.0f;

            int idx = (y * glowSize + x) * 4;
            glowAlbedo[idx + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 3] = 255;
        }
    }
    m_TexCyanGlow = std::make_unique<Texture2D>();
    m_TexCyanGlow->LoadFromMemory(glowSize, glowSize, glowAlbedo.data());

    // 4. Flat Normal Map Fallback (128, 128, 255, 255)
    uint8_t flatNormalData[16 * 4];
    for (int i = 0; i < 16; ++i) {
        flatNormalData[i * 4 + 0] = 128;
        flatNormalData[i * 4 + 1] = 128;
        flatNormalData[i * 4 + 2] = 255;
        flatNormalData[i * 4 + 3] = 255;
    }
    m_TexFlatNormal = std::make_unique<Texture2D>();
    m_TexFlatNormal->LoadFromMemory(4, 4, flatNormalData);

    // 5. Imperial Roman Crimson Velvet Cloak (128x128 PBR)
    const int capeSize = 128;
    std::vector<uint8_t> capeAlbedo(capeSize * capeSize * 4);
    std::vector<float> capeHeight(capeSize * capeSize);
    std::vector<float> capeRough(capeSize * capeSize);

    for (int y = 0; y < capeSize; ++y) {
        for (int x = 0; x < capeSize; ++x) {
            float fx = static_cast<float>(x) / capeSize;
            float fy = static_cast<float>(y) / capeSize;

            float crossWeave = (std::sin(fx * 96.0f) * std::cos(fy * 96.0f)) * 0.05f;
            float r = 0.52f + crossWeave;
            float g = 0.06f;
            float b = 0.12f;

            float height = 0.50f + crossWeave;
            float rough = 0.82f;

            // Golden embroidered trim along lower cape edge
            if (fy > 0.88f || fx < 0.06f || fx > 0.94f) {
                r = 0.88f; g = 0.72f; b = 0.28f; // Gold embroidery
                rough = 0.35f;
                height = 0.60f;
            }

            int idx = y * capeSize + x;
            capeHeight[idx] = height;
            capeRough[idx] = rough;

            int rgba = idx * 4;
            capeAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 3] = 255;
        }
    }
    m_TexCapeVelvet = std::make_unique<Texture2D>();
    m_TexCapeVelvet->LoadFromMemory(capeSize, capeSize, capeAlbedo.data());
    m_TexCapeNormal = Texture2D::CreateNormalAndRoughness(capeSize, capeSize, capeHeight.data(), capeRough.data(), 2.2f);

    // Load 16 Authentic High-Poly Unreal Engine 4 SK_Mannequin Parts
    m_MeshHead      = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/head.obj");
    m_MeshChest     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/chest.obj");
    m_MeshSpine     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/spine.obj");
    m_MeshPelvis    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/pelvis.obj");
    m_MeshUpperArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_l.obj");
    m_MeshLowerArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_l.obj");
    m_MeshHandL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_l.obj");
    m_MeshUpperArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_r.obj");
    m_MeshLowerArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_r.obj");
    m_MeshHandR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_r.obj");
    m_MeshThighL    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_l.obj");
    m_MeshCalfL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_l.obj");
    m_MeshFootL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_l.obj");
    m_MeshThighR    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_r.obj");
    m_MeshCalfR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_r.obj");
    m_MeshFootR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_r.obj");

    size_t totalTris = 0;
    if (m_MeshHead && m_MeshHead->IsLoaded()) totalTris += m_MeshHead->GetTriangleCount();
    if (m_MeshChest && m_MeshChest->IsLoaded()) totalTris += m_MeshChest->GetTriangleCount();
    if (m_MeshSpine && m_MeshSpine->IsLoaded()) totalTris += m_MeshSpine->GetTriangleCount();
    if (m_MeshPelvis && m_MeshPelvis->IsLoaded()) totalTris += m_MeshPelvis->GetTriangleCount();
    if (m_MeshUpperArmL && m_MeshUpperArmL->IsLoaded()) totalTris += m_MeshUpperArmL->GetTriangleCount();
    if (m_MeshLowerArmL && m_MeshLowerArmL->IsLoaded()) totalTris += m_MeshLowerArmL->GetTriangleCount();
    if (m_MeshHandL && m_MeshHandL->IsLoaded()) totalTris += m_MeshHandL->GetTriangleCount();
    if (m_MeshUpperArmR && m_MeshUpperArmR->IsLoaded()) totalTris += m_MeshUpperArmR->GetTriangleCount();
    if (m_MeshLowerArmR && m_MeshLowerArmR->IsLoaded()) totalTris += m_MeshLowerArmR->GetTriangleCount();
    if (m_MeshHandR && m_MeshHandR->IsLoaded()) totalTris += m_MeshHandR->GetTriangleCount();
    if (m_MeshThighL && m_MeshThighL->IsLoaded()) totalTris += m_MeshThighL->GetTriangleCount();
    if (m_MeshCalfL && m_MeshCalfL->IsLoaded()) totalTris += m_MeshCalfL->GetTriangleCount();
    if (m_MeshFootL && m_MeshFootL->IsLoaded()) totalTris += m_MeshFootL->GetTriangleCount();
    if (m_MeshThighR && m_MeshThighR->IsLoaded()) totalTris += m_MeshThighR->GetTriangleCount();
    if (m_MeshCalfR && m_MeshCalfR->IsLoaded()) totalTris += m_MeshCalfR->GetTriangleCount();
    if (m_MeshFootR && m_MeshFootR->IsLoaded()) totalTris += m_MeshFootR->GetTriangleCount();

    std::cout << "[HELA OK] Authentic High-Poly Unreal Engine 4 SK_Mannequin Rig Initialized ("
              << totalTris << " Triangles across 16 Anatomical Joints)!" << std::endl;
    return true;
}

// =============================================================================
// Biomechanically Authentic MoCap Keyframe Sampling Curves
// =============================================================================
float CharacterModel::SolveHipPitch(float zFoot, float kneeFlex, float L1, float L2) noexcept {
    // kneeFlex is positive (backward knee flexion)
    float D_sq = L1 * L1 + L2 * L2 + 2.0f * L1 * L2 * std::cos(kneeFlex);
    float D = std::sqrt(std::max(0.001f, D_sq));

    float sinAlpha = std::clamp(zFoot / D, -0.999f, 0.999f);
    float alpha = std::asin(sinAlpha);

    float sinBeta = std::clamp((L2 * std::sin(kneeFlex)) / D, -0.999f, 0.999f);
    float beta = std::asin(sinBeta);

    // In our coordinate convention: negative pitch swings thigh forward (+Z)
    return -(alpha + beta);
}

MoCapPose CharacterModel::SampleMoCapIdle(float time) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. Respiration Cycle (Breathing rate ~ 0.30 Hz, period ~ 3.3s)
    float breathe = std::sin(time * 1.90f);
    float chestPitch = breathe * -0.022f; // Chest subtly expands & rises
    float spinePitch = breathe * 0.010f;

    // 2. Living Biomechanical Asymmetric Weight Shift (Period ~ 6.2s)
    // Real humans rarely stand with symmetric weight; weight rests predominantly on one leg
    float sway = std::sin(time * 1.05f);
    float swaySmooth = sway * std::abs(sway); // Dwells naturally on the loaded side
    float swayX = swaySmooth * 0.024f;        // 2.4 cm lateral center-of-mass shift
    float swayRoll = swaySmooth * 0.038f;     // Pelvic roll (cocked hip on loaded side)
    float swayYaw = std::cos(time * 1.05f) * 0.018f;

    pose.RootOffset = {swayX, std::abs(breathe) * 0.005f, 0.0f};
    pose.RootRot    = Quat::FromEuler(0.015f, swayYaw, swayRoll);
    pose.SpineRot   = Quat::FromEuler(spinePitch, -swayYaw * 0.55f, -swayRoll * 0.85f);
    pose.ChestRot   = Quat::FromEuler(chestPitch, -swayYaw * 0.45f, -swayRoll * 0.15f);
    pose.HeadRot    = Quat::FromEuler(-chestPitch * 0.65f, 0.0f, -swayRoll * 0.08f);

    // 3. Natural Human Arm Resting Hang (Relaxed Gauntlets & Clavicles)
    float clavElev = 0.02f + breathe * 0.008f;
    pose.LeftClavicle  = Quat::FromEuler(clavElev, 0.0f, -0.025f);
    pose.LeftArm       = Quat::FromEuler(-0.06f, 0.03f, -0.12f - breathe * 0.010f);
    pose.LeftForearm   = Quat::FromEuler(-0.32f, 0.0f, 0.0f); // ~18.3 deg relaxed forward bend!
    pose.LeftHand      = Quat::FromEuler(-0.05f, 0.0f, -0.04f);

    pose.RightClavicle = Quat::FromEuler(clavElev, 0.0f, 0.025f);
    pose.RightArm      = Quat::FromEuler(-0.06f, -0.03f, 0.12f + breathe * 0.010f);
    pose.RightForearm  = Quat::FromEuler(-0.32f, 0.0f, 0.0f); // ~18.3 deg relaxed forward bend!
    pose.RightHand     = Quat::FromEuler(-0.05f, 0.0f, 0.04f);

    // 4. Relaxed Standing Leg Micro-Flexion on Unloaded Leg
    float leftKneeFlex  = (swaySmooth > 0.0f) ? 0.095f : 0.035f;
    float rightKneeFlex = (swaySmooth > 0.0f) ? 0.035f : 0.095f;

    pose.LeftHip    = Quat::FromEuler(0.015f, 0.0f, -swayRoll * 0.6f);
    pose.LeftKnee   = Quat::FromEuler(leftKneeFlex, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(-leftKneeFlex * 0.5f, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(0.015f, 0.0f, -swayRoll * 0.6f);
    pose.RightKnee  = Quat::FromEuler(rightKneeFlex, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(-rightKneeFlex * 0.5f, 0.0f, 0.0f);

    return pose;
}

MoCapPose CharacterModel::SampleMoCapWalk(float phase) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. Pelvic 3D Inverted-Pendulum Gait Kinematics
    // Vertical bounce: lowest at heel strikes (phi = 0, PI), highest at mid-stance (phi = 0.5*PI, 1.5*PI)
    float vertBounce = -std::cos(2.0f * phase) * 0.022f;

    // Lateral pelvic weight shift toward planted stance foot (2.2 cm)
    float latShift = std::sin(phase) * 0.022f;

    // Pelvic transverse rotation (yaw): POSITIVE when Left leg swings forward!
    float pelvisYaw = std::sin(phase) * 0.070f;
    // Pelvic frontal tilt (roll): unsupported swing hip drops downward
    float pelvisRoll = std::sin(phase) * 0.035f;
    // Athletic forward torso posture (~3.2 deg)
    float forwardLean = 0.055f;

    pose.RootOffset = {latShift, vertBounce, 0.0f};
    pose.RootRot    = Quat::FromEuler(forwardLean, pelvisYaw, pelvisRoll);

    // Thorax & Spine counter-twist for angular momentum conservation
    pose.SpineRot   = Quat::FromEuler(0.018f, -pelvisYaw * 0.65f, -pelvisRoll * 0.75f);
    pose.ChestRot   = Quat::FromEuler(0.015f, -pelvisYaw * 0.50f, -pelvisRoll * 0.25f);
    pose.HeadRot    = Quat::FromEuler(-forwardLean * 0.60f, -pelvisYaw * 0.15f, 0.0f);

    // 2. Physical Zero-Sliding Ground Drive Kinematics
    const float zStrike = 0.36f; // Forward foot reach at heel strike
    const float zPush   = 0.32f; // Backward foot reach at toe-off

    auto evaluateLeg = [](float legPhase, const float zStk, const float zPsh,
                          float& outHipPitch, float& outKneeFlex, float& outAnklePitch, float& outHipRoll) {
        float p = std::fmod(legPhase, 2.0f * PI);
        if (p < 0.0f) p += 2.0f * PI;

        if (p < PI) {
            // STANCE PHASE (Foot planted, moving backward at constant linear ground velocity)
            float t = p / PI; // Normalized stance time [0, 1]
            float zFoot = zStk - t * (zStk + zPsh);

            // Double-Knee Bump: loading absorption at t=0.18, extension at mid-stance, flexion into toe-off
            float shockAbsorb = 0.20f * std::exp(-std::pow((t - 0.18f) / 0.12f, 2.0f));
            float toeOffPrep  = 0.26f * std::pow(t, 2.5f);
            outKneeFlex = 0.06f + shockAbsorb + toeOffPrep;

            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Authentic Foot Roll:
            float calfPitch = outHipPitch + outKneeFlex;
            float ankleFlat = -calfPitch;
            if (t < 0.18f) {
                // Heel strike dorsiflexion (-0.22 rad) relaxing to flat sole
                outAnklePitch = ankleFlat - 0.22f * (1.0f - t / 0.18f);
            } else if (t > 0.65f) {
                // Push-off plantarflexion up to +0.35 rad (+20 deg)
                float push = 0.35f * std::pow((t - 0.65f) / 0.35f, 1.5f);
                outAnklePitch = ankleFlat + push;
            } else {
                outAnklePitch = ankleFlat; // 100% flat on cobblestones!
            }
            outHipRoll = 0.02f;
        } else {
            // SWING PHASE (Foot in air, swinging smoothly forward from -zPush to +zStrike)
            float t = (p - PI) / PI; // Normalized swing time [0, 1]
            float s = 3.0f * t * t - 2.0f * t * t * t; // Smooth cubic hermite
            float zFoot = -zPsh + s * (zStk + zPsh);

            // Ground clearance knee curve (peaks at 56 deg, smoothly straightens to 4.6 deg at strike)
            float base = 0.32f * std::pow(1.0f - t, 1.5f) + 0.06f * std::pow(t, 1.5f);
            float peak = 0.85f * std::pow(std::sin(t * PI), 1.2f);
            outKneeFlex = base + peak;

            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Toe clearance dorsiflexion
            if (t < 0.25f) {
                float u = t / 0.25f;
                outAnklePitch = 0.25f * (1.0f - u) - 0.16f * u;
            } else {
                outAnklePitch = -0.16f; // Held in dorsiflexion to clear floor
            }

            // Slight adduction tracking as foot swings past the standing leg
            outHipRoll = 0.02f - 0.025f * std::sin(t * PI);
        }
    };

    float hipR = 0, kneeR = 0, ankleR = 0, rollR = 0;
    float hipL = 0, kneeL = 0, ankleL = 0, rollL = 0;

    evaluateLeg(phase, zStrike, zPush, hipR, kneeR, ankleR, rollR);
    evaluateLeg(phase + PI, zStrike, zPush, hipL, kneeL, ankleL, rollL);

    pose.RightHip   = Quat::FromEuler(hipR, 0.0f, rollR);
    pose.RightKnee  = Quat::FromEuler(kneeR, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(ankleR, 0.0f, 0.0f);

    pose.LeftHip    = Quat::FromEuler(hipL, 0.0f, -rollL);
    pose.LeftKnee   = Quat::FromEuler(kneeL, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(ankleL, 0.0f, 0.0f);

    // 3. Fluid Organic 3D Arm Pendulum Swings with Clavicle Articulation
    // Left arm swings forward in anti-phase to Left leg (in sync with Right leg stance, phase)
    pose.LeftClavicle  = Quat::FromEuler(0.025f, 0.035f * std::cos(phase), -0.035f * std::sin(phase));
    float armPitchL    = -std::cos(phase) * 0.42f;
    float armYawL      = 0.04f + std::max(0.0f, -std::cos(phase)) * 0.08f;
    float armRollL     = -0.12f + std::cos(phase) * 0.04f;
    float elbowL       = 0.42f - std::cos(phase) * 0.20f;

    pose.LeftArm       = Quat::FromEuler(armPitchL, armYawL, armRollL);
    pose.LeftForearm   = Quat::FromEuler(-elbowL, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.LeftHand      = Quat::FromEuler(0.05f * std::cos(phase), 0.0f, -0.03f);

    // Right arm swings forward with Left leg stance (phase + PI)
    pose.RightClavicle = Quat::FromEuler(0.025f, -0.035f * std::cos(phase), 0.035f * std::sin(phase));
    float armPitchR    = -std::cos(phase + PI) * 0.42f;
    float armYawR      = -0.04f - std::max(0.0f, -std::cos(phase + PI)) * 0.08f;
    float armRollR     = 0.12f - std::cos(phase + PI) * 0.04f;
    float elbowR       = 0.42f - std::cos(phase + PI) * 0.20f;

    pose.RightArm      = Quat::FromEuler(armPitchR, armYawR, armRollR);
    pose.RightForearm  = Quat::FromEuler(-elbowR, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.RightHand     = Quat::FromEuler(0.05f * std::cos(phase + PI), 0.0f, 0.03f);

    return pose;
}

MoCapPose CharacterModel::SampleMoCapSprint(float phase) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. High-Performance Athletic Sprint Biomechanics
    // Powerful vertical flight oscillation (4.5 cm amplitude)
    float vertBounce = -std::cos(2.0f * phase) * 0.045f;
    float latShift = std::sin(phase) * 0.028f;
    float pelvisYaw = std::sin(phase) * 0.13f;
    float pelvisRoll = std::sin(phase) * 0.055f;
    float forwardLean = 0.26f; // ~15 deg aggressive athletic torso drive!

    pose.RootOffset = {latShift, vertBounce, 0.0f};
    pose.RootRot    = Quat::FromEuler(forwardLean, pelvisYaw, pelvisRoll);

    pose.SpineRot   = Quat::FromEuler(0.025f, -pelvisYaw * 0.70f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(0.020f, -pelvisYaw * 0.55f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(-forwardLean * 0.75f, 0.0f, 0.0f);

    // 2. Sprint Leg Kinetics: High Knee Lift & Butt-Kick Heel Recovery
    const float zStrike = 0.50f;
    const float zPush   = 0.44f;

    auto evaluateSprintLeg = [](float legPhase, const float zStk, const float zPsh,
                                float& outHipPitch, float& outKneeFlex, float& outAnklePitch, float& outHipRoll) {
        float p = std::fmod(legPhase, 2.0f * PI);
        if (p < 0.0f) p += 2.0f * PI;

        if (p < PI) {
            // SPRINT STANCE (Forefoot strike, explosive push-off)
            float t = p / PI;
            float zFoot = zStk - t * (zStk + zPsh);

            float kneeAbsorb = 0.28f * std::exp(-std::pow((t - 0.20f) / 0.14f, 2.0f));
            float toeOffExt  = 0.35f * (t * t);
            outKneeFlex = 0.08f + kneeAbsorb + toeOffExt;
            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Forefoot push-off plantarflexion
            float calfPitch = outHipPitch + outKneeFlex;
            float ankleFlat = -calfPitch;
            outAnklePitch = (t < 0.20f) ? (ankleFlat - 0.10f) : (ankleFlat + 0.45f * t);
            outHipRoll = 0.03f;
        } else {
            // SPRINT SWING (High knee lift & glute heel recovery up to 105 degrees!)
            float t = (p - PI) / PI;
            float s = 3.0f * t * t - 2.0f * t * t * t;
            float zFoot = -zPsh + s * (zStk + zPsh);

            // Explosive heel recovery bend (1.70 rad ~ 97 deg)
            outKneeFlex = 0.08f + 1.70f * std::pow(std::sin(t * PI), 1.25f);
            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            outAnklePitch = -0.18f; // Held in tight dorsiflexion
            outHipRoll = 0.03f - 0.035f * std::sin(t * PI);
        }
    };

    float hipR = 0, kneeR = 0, ankleR = 0, rollR = 0;
    float hipL = 0, kneeL = 0, ankleL = 0, rollL = 0;

    evaluateSprintLeg(phase, zStrike, zPush, hipR, kneeR, ankleR, rollR);
    evaluateSprintLeg(phase + PI, zStrike, zPush, hipL, kneeL, ankleL, rollL);

    pose.RightHip   = Quat::FromEuler(hipR, 0.0f, rollR);
    pose.RightKnee  = Quat::FromEuler(kneeR, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(ankleR, 0.0f, 0.0f);

    pose.LeftHip    = Quat::FromEuler(hipL, 0.0f, -rollL);
    pose.LeftKnee   = Quat::FromEuler(kneeL, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(ankleL, 0.0f, 0.0f);

    // 3. Locked-Elbow Power Sprint Arm Drive (80-degree locked elbows pumping past hips)
    pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.06f * std::cos(phase), -0.05f * std::sin(phase));
    float armPitchL    = -std::cos(phase) * 0.85f;
    pose.LeftArm       = Quat::FromEuler(armPitchL, 0.0f, -0.15f);
    pose.LeftForearm   = Quat::FromEuler(-1.40f, 0.0f, 0.0f); // ~80.2 deg locked bend!
    pose.LeftHand      = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

    pose.RightClavicle = Quat::FromEuler(0.04f, -0.06f * std::cos(phase), 0.05f * std::sin(phase));
    float armPitchR    = -std::cos(phase + PI) * 0.85f;
    pose.RightArm      = Quat::FromEuler(armPitchR, 0.0f, 0.15f);
    pose.RightForearm  = Quat::FromEuler(-1.40f, 0.0f, 0.0f); // ~80.2 deg locked bend!
    pose.RightHand     = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

    return pose;
}

MoCapPose CharacterModel::SampleMoCapJump(float airWeight) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // Airborne Ballistics Pose
    pose.RootOffset = {0.0f, 0.04f, 0.0f};
    pose.RootRot    = Quat::FromEuler(0.12f, 0.0f, 0.0f);
    pose.SpineRot   = Quat::FromEuler(-0.04f, 0.0f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(-0.04f, 0.0f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(-0.08f, 0.0f, 0.0f);

    // Legs tucked up in mid-air
    pose.LeftHip    = Quat::FromEuler(-0.35f, 0.0f, -0.06f);
    pose.LeftKnee   = Quat::FromEuler(0.78f, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(0.25f, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(-0.25f, 0.0f, 0.06f);
    pose.RightKnee  = Quat::FromEuler(0.65f, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(0.20f, 0.0f, 0.0f);

    // Arms flared outwards for aerial balance
    pose.LeftClavicle  = Quat::FromEuler(0.05f, 0.0f, -0.06f);
    pose.LeftArm       = Quat::FromEuler(-0.25f, 0.15f, -0.42f);
    pose.LeftForearm   = Quat::FromEuler(-0.55f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.LeftHand      = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

    pose.RightClavicle = Quat::FromEuler(0.05f, 0.0f, 0.06f);
    pose.RightArm      = Quat::FromEuler(-0.25f, -0.15f, 0.42f);
    pose.RightForearm  = Quat::FromEuler(-0.55f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.RightHand     = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

    return pose;
}

MoCapPose CharacterModel::SampleMoCapCast(float recoil, const Camera3D& camera) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // Grounded combat stance with right arm targeting
    float castPitch = ToRadians(-camera.GetPitch() * 0.85f);

    pose.RootOffset = {0.0f, -0.045f, 0.0f}; // Lower center of gravity
    pose.RootRot    = Quat::FromEuler(0.08f, 0.22f, 0.0f); // Torso angled into martial combat stance
    pose.SpineRot   = Quat::FromEuler(0.04f, 0.12f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(0.02f, 0.10f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(0.0f, -0.32f, 0.0f); // Head locked forward on target crosshair

    // Wide braced leg stance
    pose.LeftHip    = Quat::FromEuler(-0.12f, 0.0f, -0.14f);
    pose.LeftKnee   = Quat::FromEuler(0.24f, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(-0.12f, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(0.18f, 0.0f, 0.14f);
    pose.RightKnee  = Quat::FromEuler(0.32f, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

    // Left arm in martial fencing balance guard
    pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.06f);
    pose.LeftArm       = Quat::FromEuler(-0.15f, 0.25f, -0.45f);
    pose.LeftForearm   = Quat::FromEuler(-1.15f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.LeftHand      = Quat::FromEuler(-0.20f, 0.0f, 0.0f);

    // Right Arm raises into precise arcane targeting conduit aim!
    float recoilKick = recoil * 0.45f;
    pose.RightClavicle = Quat::FromEuler(0.06f, 0.0f, 0.04f);
    pose.RightArm      = Quat::FromEuler(castPitch - 0.85f + recoilKick, -0.18f, 0.12f);
    pose.RightForearm  = Quat::FromEuler(-0.25f - recoilKick * 0.5f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.RightHand     = Quat::FromEuler(-0.15f, 0.0f, 0.0f);

    return pose;
}

// =============================================================================
// Update Loop & MoCap State Machine Blending
// =============================================================================
void CharacterModel::Update(float deltaTime, const Camera3D& camera, float spellRecoil, SpellElement activeElement,
                           AudioEngine* audio, ParticleSystem* particles) {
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

    // Dynamic Velocity-Locked Stride Cadence (Zero Foot-Sliding / Zero Moonwalking)
    m_IdleTimer += deltaTime;
    if (isMoving && isGrounded) {
        float speed = camera.GetMovementSpeed();
        // Stride length for one complete 2-step cycle (2 * PI radians of phase)
        // Walk: 2 * (0.36 + 0.32) = 1.36m. Sprint: 2 * (0.50 + 0.44) = 1.88m.
        float cycleStrideLen = std::lerp(1.36f, 1.88f, m_SprintWeight);
        float cadence = (cycleStrideLen > 0.01f) ? ((2.0f * PI * speed) / cycleStrideLen) : 7.5f;
        cadence = std::clamp(cadence, 4.0f, 22.0f);
        m_StrideTimer += deltaTime * cadence;
    } else {
        // When stopping, smoothly settle the planted feet to the nearest stride rest phase
        float targetStride = std::round(m_StrideTimer / PI) * PI;
        m_StrideTimer += (targetStride - m_StrideTimer) * std::min(deltaTime * 8.0f, 1.0f);
    }

    // Realistic Movement Direction Heading & Smooth Turning (AAA 3rd Person)
    Vec3 moveDir = camera.GetMoveDirection();
    if (camera.IsMoving() && moveDir.LengthSquared() > 0.001f) {
        m_TargetYaw = ToDegrees(std::atan2(moveDir.x, moveDir.z));
    } else if (isCasting) {
        m_TargetYaw = ToDegrees(std::atan2(camera.GetFront().x, camera.GetFront().z));
    }

    // Smooth shortest-path angular interpolation
    float diff = m_TargetYaw - m_CharacterYaw;
    while (diff > 180.0f)  diff -= 360.0f;
    while (diff < -180.0f) diff += 360.0f;
    float turnSpeed = isSprinting ? 14.0f : 10.5f;
    m_CharacterYaw += diff * std::min(deltaTime * turnSpeed, 1.0f);

    // Dynamic Turning Bank / Lean into Curves
    float targetBank = std::clamp(diff / 45.0f, -1.0f, 1.0f) * (isSprinting ? 0.14f : 0.06f);
    m_TurnLeanAngle += (targetBank - m_TurnLeanAngle) * std::min(deltaTime * 10.0f, 1.0f);

    // Sample MoCap Poses
    MoCapPose idlePose   = SampleMoCapIdle(m_IdleTimer);
    MoCapPose walkPose   = SampleMoCapWalk(m_StrideTimer);
    MoCapPose sprintPose = SampleMoCapSprint(m_StrideTimer);
    MoCapPose jumpPose   = SampleMoCapJump(m_JumpWeight);
    MoCapPose castPose   = SampleMoCapCast(m_CastRecoil, camera);

    // Multi-Layer Slerp Pose Blending
    MoCapPose locPose = MoCapPose::Slerp(idlePose, walkPose, m_WalkWeight);
    locPose = MoCapPose::Slerp(locPose, sprintPose, m_SprintWeight);
    locPose = MoCapPose::Slerp(locPose, jumpPose, m_JumpWeight);
    m_CurrentPose = MoCapPose::Slerp(locPose, castPose, m_CastWeight);

    // Dynamic Banking into Curves
    if (std::abs(m_TurnLeanAngle) > 0.005f) {
        m_CurrentPose.RootRot  = m_CurrentPose.RootRot * Quat::FromEuler(0.0f, 0.0f, m_TurnLeanAngle);
        m_CurrentPose.SpineRot = m_CurrentPose.SpineRot * Quat::FromEuler(0.0f, 0.0f, m_TurnLeanAngle * 0.5f);
    }

    Vec3 playerBase = camera.GetPlayerPosition();
    float yawRad = ToRadians(m_CharacterYaw);
    Vec3 forward = {std::sin(yawRad), 0.0f, std::cos(yawRad)};
    Vec3 right = {std::cos(yawRad), 0.0f, -std::sin(yawRad)};

    // 1. Landing Impact Detection (Transition from Airborne to Grounded)
    if (!m_WasGrounded && isGrounded) {
        m_LandTimer = 0.28f; // 280ms dynamic landing spring compression!
        SurfaceMaterial landMat = camera.GetSurfaceMaterial(playerBase.x, playerBase.z, playerBase.y);
        if (audio) {
            audio->PlayLanding(playerBase, landMat);
        }
        if (particles) {
            particles->SpawnShockwaveRing(playerBase, Vec3(0, 1, 0), Vec4(0.85f, 0.88f, 0.95f, 0.60f));
            particles->SpawnFootstepPuff(playerBase, Vec3(0, 0, 0), true, landMat);
        }
    }
    m_WasGrounded = isGrounded;

    // Heavy Landing Spring Compression Recovery
    if (m_LandTimer > 0.0f) {
        m_LandTimer = std::max(0.0f, m_LandTimer - deltaTime);
        float t = m_LandTimer / 0.28f;
        float comp = std::sin(t * PI);
        m_CurrentPose.RootOffset.y -= comp * 0.065f;
        m_CurrentPose.LeftKnee  = m_CurrentPose.LeftKnee * Quat::FromEuler(comp * 0.35f, 0.0f, 0.0f);
        m_CurrentPose.RightKnee = m_CurrentPose.RightKnee * Quat::FromEuler(comp * 0.35f, 0.0f, 0.0f);
        m_CurrentPose.SpineRot  = m_CurrentPose.SpineRot * Quat::FromEuler(comp * 0.08f, 0.0f, 0.0f);
    }

    // 2. Biomechanical Heel-Strike Triggers Synchronized with MoCap Gait Cycle
    if (isMoving && isGrounded) {
        const float twoPi = 2.0f * PI;
        // Right foot heel-strike phase occurs at phi = 0.0 (or 2*PI)
        int prevCycleR = static_cast<int>(std::floor(m_LastStridePhase / twoPi));
        int currCycleR = static_cast<int>(std::floor(m_StrideTimer / twoPi));

        // Left foot heel-strike phase occurs at phi = 1.0 * PI
        int prevCycleL = static_cast<int>(std::floor((m_LastStridePhase - PI) / twoPi));
        int currCycleL = static_cast<int>(std::floor((m_StrideTimer - PI) / twoPi));

        float strideReach = std::lerp(0.35f, 0.58f, m_SprintWeight);

        if (currCycleR > prevCycleR) {
            Vec3 posR = playerBase + right * 0.16f + forward * strideReach;
            posR.y = camera.GetGroundElevation(posR.x, posR.z, playerBase.y);
            SurfaceMaterial matR = camera.GetSurfaceMaterial(posR.x, posR.z, posR.y);
            if (audio) {
                audio->PlayFootstep(posR, matR, isSprinting, false);
            }
            if (particles) {
                particles->SpawnFootstepPuff(posR, forward, isSprinting, matR);
            }
        }

        if (currCycleL > prevCycleL) {
            Vec3 posL = playerBase - right * 0.16f + forward * strideReach;
            posL.y = camera.GetGroundElevation(posL.x, posL.z, playerBase.y);
            SurfaceMaterial matL = camera.GetSurfaceMaterial(posL.x, posL.z, posL.y);
            if (audio) {
                audio->PlayFootstep(posL, matL, isSprinting, true);
            }
            if (particles) {
                particles->SpawnFootstepPuff(posL, forward, isSprinting, matL);
            }
        }
    }

    // Procedural Foot IK Raycasts for Ground Adaptation (Multi-Level Balconies, Stairs & Altar)
    if (m_EnableFootIK) {
        float strideLen = std::lerp(0.32f, 0.54f, m_SprintWeight) * m_WalkWeight;
        float zNominalL = std::sin(m_StrideTimer) * strideLen;
        float zNominalR = -std::sin(m_StrideTimer) * strideLen;

        Vec3 posL = playerBase - right * 0.16f + forward * zNominalL;
        Vec3 posR = playerBase + right * 0.16f + forward * zNominalR;

        float groundL = camera.GetGroundElevation(posL.x, posL.z, playerBase.y);
        float groundR = camera.GetGroundElevation(posR.x, posR.z, playerBase.y);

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

    m_LastStridePhase = m_StrideTimer;
    m_WasGrounded = isGrounded;
}

// =============================================================================
// Helper for Drawing Anatomical Mannequin Limbs & Sockets
// =============================================================================
void CharacterModel::ApplyMaterial(MannequinMaterialType matType, int locMetallic, int locRoughness, int locAO, int locEmissive) {
    switch (matType) {
        case MannequinMaterialType::WhiteArmor:
            if (m_TexWhiteArmor)   m_TexWhiteArmor->Bind(0);
            if (m_TexArmorNormal)  m_TexArmorNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.94f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.24f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;

        case MannequinMaterialType::DarkJoint:
            if (m_TexDarkJoint)    m_TexDarkJoint->Bind(0);
            if (m_TexJointNormal)  m_TexJointNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.85f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.36f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;

        case MannequinMaterialType::CyanGlow:
            if (m_TexCyanGlow)    m_TexCyanGlow->Bind(0);
            if (m_TexFlatNormal)  m_TexFlatNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.05f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.10f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 4.5f);
            break;

        case MannequinMaterialType::CrimsonCape:
            if (m_TexCapeVelvet)  m_TexCapeVelvet->Bind(0);
            if (m_TexCapeNormal)  m_TexCapeNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.05f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.80f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;
    }
}

void CharacterModel::DrawLimb(const Mat4& transform, const Vec3& scale, int locModel,
                              int locMetallic, int locRoughness, int locAO, int locEmissive,
                              MannequinMaterialType matType, bool isSphere) {
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);

    Mat4 m = transform * Mat4::Scale(scale);
    glUniformMatrix4fv(locModel, 1, GL_FALSE, m.Data());

    if (isSphere) {
        glBindVertexArray(m_SphereVAO);
        glDrawArrays(GL_TRIANGLES, 0, m_SphereVertexCount);
    } else {
        glBindVertexArray(m_CylinderVAO);
        glDrawArrays(GL_TRIANGLES, 0, m_CylinderVertexCount);
    }
}

void CharacterModel::DrawBox(const Mat4& transform, const Vec3& scale, int locModel,
                             int locMetallic, int locRoughness, int locAO, int locEmissive,
                             MannequinMaterialType matType) {
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);

    Mat4 m = transform * Mat4::Scale(scale);
    glUniformMatrix4fv(locModel, 1, GL_FALSE, m.Data());

    glBindVertexArray(m_BoxVAO);
    glDrawArrays(GL_TRIANGLES, 0, m_BoxVertexCount);
}

void CharacterModel::DrawMeshPart(const std::shared_ptr<Model>& model, const Mat4& transform,
                                  int locModel, int locMetallic, int locRoughness, int locAO, int locEmissive,
                                  MannequinMaterialType matType) {
    if (!model || !model->IsLoaded()) return;
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);
    // UE mannequin chunks are authored around local joint origins, so apply
    // the articulated joint transform directly to each mesh.
    glUniformMatrix4fv(locModel, 1, GL_FALSE, transform.Data());
    model->Draw();
}

// =============================================================================
// Render Function: Sleek Unreal Engine 5 Style Anatomical Mannequin
// =============================================================================
void CharacterModel::Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                            int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera) {
    if (!camera.IsThirdPerson()) {
        return; // First-person view
    }

    Vec3 playerPos = camera.GetPlayerPosition();
    float yaw = camera.GetYaw();

    if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);

    // Dynamic crouching when absorbing foot height differences
    float avgIKOffset = (m_LeftFootIKOffset + m_RightFootIKOffset) * 0.5f;
    float crouchShift = std::clamp(avgIKOffset * 0.35f, -0.15f, 0.15f);

    // Player Root Coordinate Frame (Facing Camera Look Yaw + MoCap Root Offset)
    Vec3 rootPos = {
        playerPos.x + m_CurrentPose.RootOffset.x,
        playerPos.y + m_CurrentPose.RootOffset.y + crouchShift,
        playerPos.z + m_CurrentPose.RootOffset.z
    };

    Mat4 root = Mat4::Translation(rootPos) *
                Mat4::RotateY(ToRadians(m_CharacterYaw)) *
                m_CurrentPose.RootRot.ToMat4();

    // Check if user selected the Real Photoreal Imported 3D Mannequin (.OBJ)
    if (m_MeshMode == CharacterMeshMode::PhotorealImportedMannequin) {
        if (!m_ImportedMannequin) {
            m_ImportedMannequin = ModelManager::GetOrLoadModel("assets/models/mannequin.obj");
        }
        if (m_ImportedMannequin && m_ImportedMannequin->IsLoaded()) {
            ApplyMaterial(MannequinMaterialType::WhiteArmor, locMetallic, locRoughness, locAO, locEmissive);

            // Natural height alignment and scale for standing mannequin mesh
            Mat4 modelMat = root * Mat4::Translation({0.0f, -0.02f, 0.0f}) * Mat4::Scale({1.0f, 1.0f, 1.0f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, modelMat.Data());
            m_ImportedMannequin->Draw();

            if (m_ShowCape) {
                Mat4 capeTop = root * Mat4::Translation({0.0f, 1.40f, -0.12f}) *
                               Mat4::RotateX(0.12f + m_CapeMidAngle * 0.4f);
                DrawBox(capeTop * Mat4::Translation({0.0f, -0.15f, 0.0f}), {0.44f, 0.30f, 0.024f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

                Mat4 capeMid = capeTop * Mat4::Translation({0.0f, -0.30f, 0.0f}) *
                               Mat4::RotateX(m_CapeMidAngle * 0.6f);
                DrawBox(capeMid * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.48f, 0.32f, 0.022f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

                Mat4 capeLow = capeMid * Mat4::Translation({0.0f, -0.32f, 0.0f}) *
                               Mat4::RotateX(m_CapeLowAngle * 0.7f);
                DrawBox(capeLow * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.52f, 0.32f, 0.020f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);
            }

            glBindVertexArray(0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, 0);
            return;
        }
    }

    // -------------------------------------------------------------------------
    // 1. Pelvis Core & Mechanical Hip Belt (UE4 SK_Mannequin Pelvis)
    // -------------------------------------------------------------------------
    Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.9757f, 0.0019f});
    if (m_UseHighPolyMeshes && m_MeshPelvis && m_MeshPelvis->IsLoaded()) {
        DrawMeshPart(m_MeshPelvis, pelvisMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        // Cyan hip accent notches
        DrawLimb(pelvisMat * Mat4::Translation({-0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        DrawLimb(pelvisMat * Mat4::Translation({ 0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    } else {
        DrawLimb(pelvisMat, {0.34f, 0.16f, 0.22f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(pelvisMat, {0.35f, 0.06f, 0.23f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, false);
        DrawLimb(pelvisMat * Mat4::Translation({-0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        DrawLimb(pelvisMat * Mat4::Translation({ 0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    }

    // -------------------------------------------------------------------------
    // 2. Lumbar Spine & Segmented Abdominal Core
    // -------------------------------------------------------------------------
    Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.1328f, -0.0081f}) * m_CurrentPose.SpineRot.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshSpine && m_MeshSpine->IsLoaded()) {
        DrawMeshPart(m_MeshSpine, spineMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.04f, 0.0f}), {0.24f, 0.06f, 0.18f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.11f, 0.0f}), {0.26f, 0.06f, 0.19f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.075f, 0.065f}), {0.18f, 0.09f, 0.06f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
    }

    // -------------------------------------------------------------------------
    // 3. Thoracic Ribcage & Sculpted Pectoral Cuirass (UE4 SK_Mannequin Chest)
    // -------------------------------------------------------------------------
    Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.1746f, 0.0254f}) * m_CurrentPose.ChestRot.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshChest && m_MeshChest->IsLoaded()) {
        DrawMeshPart(m_MeshChest, chestMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);

        // Iconic Glowing Circular Unreal Chest Power Core (Center Sternum)
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.11f, 0.155f}), {0.09f, 0.09f, 0.022f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.11f, 0.166f}), {0.06f, 0.06f, 0.016f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);

        // Dual Glowing Cyan Ribcage Accent Conduits
        DrawLimb(chestMat * Mat4::Translation({-0.125f, 0.08f, 0.10f}), {0.035f, 0.025f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({ 0.125f, 0.08f, 0.10f}), {0.035f, 0.025f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, 0.01f}), {0.42f, 0.28f, 0.24f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, -0.09f}), {0.12f, 0.26f, 0.08f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(chestMat * Mat4::Translation({-0.12f, 0.08f, 0.09f}), {0.04f, 0.025f, 0.04f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({ 0.12f, 0.08f, 0.09f}), {0.04f, 0.025f, 0.04f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.12f, 0.122f}), {0.10f, 0.10f, 0.024f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.12f, 0.134f}), {0.065f, 0.065f, 0.018f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);

        if (!m_ShowCape) {
            DrawLimb(chestMat * Mat4::Translation({0.0f, 0.14f, -0.10f}), {0.36f, 0.18f, 0.05f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
            DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, -0.118f}), {0.024f, 0.24f, 0.024f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
            DrawLimb(chestMat * Mat4::Translation({-0.09f, 0.02f, -0.105f}), {0.05f, 0.06f, 0.04f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
            DrawLimb(chestMat * Mat4::Translation({ 0.09f, 0.02f, -0.105f}), {0.05f, 0.06f, 0.04f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        }
    }

    // -------------------------------------------------------------------------
    // 4. Cervical Neck & Sculpted Aerodynamic Helmet (UE4 SK_Mannequin Head)
    // -------------------------------------------------------------------------
    float pitchClamp = std::clamp(camera.GetPitch() * 0.45f, -30.0f, 30.0f);
    Mat4 neckMat = chestMat * Mat4::Translation({0.0f, 0.2635f, 0.0521f});
    Mat4 headMat = neckMat * m_CurrentPose.HeadRot.ToMat4() * Mat4::RotateX(ToRadians(pitchClamp));

    if (m_UseHighPolyMeshes && m_MeshHead && m_MeshHead->IsLoaded()) {
        DrawMeshPart(m_MeshHead, headMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        // Sleek Cyan Visor Slot (High Dynamic Range Emissive Neon!)
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.088f, 0.096f}), {0.14f, 0.022f, 0.022f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(neckMat, {0.13f, 0.09f, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, false);
        DrawLimb(headMat, {0.24f, 0.26f, 0.25f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(headMat * Mat4::Translation({0.0f, -0.07f, 0.02f}), {0.18f, 0.12f, 0.18f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.02f, 0.115f}), {0.20f, 0.055f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.02f, 0.130f}), {0.17f, 0.032f, 0.032f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 5. Left Arm Articulation (Shoulder -> Bicep -> Elbow -> Forearm -> Hand)
    // -------------------------------------------------------------------------
    Mat4 clavicleMatL = chestMat * Mat4::Translation({-0.2667f, 0.2157f, 0.0966f}) * m_CurrentPose.LeftClavicle.ToMat4();
    Mat4 shoulderL = clavicleMatL * m_CurrentPose.LeftArm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshUpperArmL && m_MeshUpperArmL->IsLoaded()) {
        DrawMeshPart(m_MeshUpperArmL, shoulderL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        Mat4 clavicleL = chestMat * Mat4::Translation({-0.18f, 0.22f, 0.0f}) * m_CurrentPose.LeftClavicle.ToMat4();
        DrawLimb(clavicleL, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(shoulderL, {0.16f, 0.16f, 0.16f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(shoulderL * Mat4::Translation({-0.07f, 0.0f, 0.0f}), {0.03f, 0.09f, 0.09f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        Mat4 upperArmL = shoulderL * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(upperArmL, {0.11f, 0.22f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 elbowL = shoulderL * Mat4::Translation({-0.1490f, -0.1541f, -0.0284f}) * m_CurrentPose.LeftForearm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshLowerArmL && m_MeshLowerArmL->IsLoaded()) {
        DrawMeshPart(m_MeshLowerArmL, elbowL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(elbowL, {0.09f, 0.09f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 foreArmL = elbowL * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(foreArmL, {0.095f, 0.22f, 0.095f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 handL = elbowL * Mat4::Translation({-0.2608f, -0.2342f, -0.1467f}) * m_CurrentPose.LeftHand.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshHandL && m_MeshHandL->IsLoaded()) {
        DrawMeshPart(m_MeshHandL, handL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        // Embedded Arcane Palm Conduit Focus Jewel
        DrawLimb(handL * Mat4::Translation({0.02f, -0.06f, 0.015f}), {0.032f, 0.032f, 0.032f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    } else {
        DrawLimb(handL, {0.075f, 0.10f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(handL * Mat4::Translation({0.0f, -0.035f, 0.042f}), {0.036f, 0.036f, 0.036f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    }

    // -------------------------------------------------------------------------
    // 6. Right Arm Articulation (Walk Swing + Arcane Spell Conduit Stance)
    // -------------------------------------------------------------------------
    Mat4 clavicleMatR = chestMat * Mat4::Translation({0.2667f, 0.2157f, 0.0966f}) * m_CurrentPose.RightClavicle.ToMat4();
    Mat4 shoulderR = clavicleMatR * m_CurrentPose.RightArm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshUpperArmR && m_MeshUpperArmR->IsLoaded()) {
        DrawMeshPart(m_MeshUpperArmR, shoulderR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        Mat4 clavicleR = chestMat * Mat4::Translation({ 0.18f, 0.22f, 0.0f}) * m_CurrentPose.RightClavicle.ToMat4();
        DrawLimb(clavicleR, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(shoulderR, {0.16f, 0.16f, 0.16f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(shoulderR * Mat4::Translation({ 0.07f, 0.0f, 0.0f}), {0.03f, 0.09f, 0.09f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        Mat4 upperArmR = shoulderR * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(upperArmR, {0.11f, 0.22f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 elbowR = shoulderR * Mat4::Translation({0.1490f, -0.1541f, -0.0284f}) * m_CurrentPose.RightForearm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshLowerArmR && m_MeshLowerArmR->IsLoaded()) {
        DrawMeshPart(m_MeshLowerArmR, elbowR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(elbowR, {0.09f, 0.09f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 foreArmR = elbowR * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(foreArmR, {0.095f, 0.22f, 0.095f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 handR = elbowR * Mat4::Translation({0.2608f, -0.2342f, -0.1467f}) * m_CurrentPose.RightHand.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshHandR && m_MeshHandR->IsLoaded()) {
        DrawMeshPart(m_MeshHandR, handR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        DrawLimb(handR * Mat4::Translation({-0.02f, -0.06f, 0.015f}), {0.032f, 0.032f, 0.032f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    } else {
        DrawLimb(handR, {0.075f, 0.10f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(handR * Mat4::Translation({0.0f, -0.035f, 0.042f}), {0.036f, 0.036f, 0.036f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    }

    // -------------------------------------------------------------------------
    // 7. Left Leg Articulation (Hip -> Thigh -> Patella -> Shin -> Ankle -> Boot)
    // -------------------------------------------------------------------------
    const float L1 = 0.3537f;
    const float L2 = 0.4570f;

    Mat4 hipSocketL = pelvisMat * Mat4::Translation({-0.1114f, -0.0400f, -0.0023f});
    TwoBoneIKResult ikL = SolveTwoBoneIK(0.9357f, 0.1301f + m_LeftFootIKOffset, 0.0f, L1, L2);
    Mat4 hipL = hipSocketL * m_CurrentPose.LeftHip.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        hipL = hipL * Mat4::RotateX(ikL.HipPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshThighL && m_MeshThighL->IsLoaded()) {
        DrawMeshPart(m_MeshThighL, hipL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(hipSocketL, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 thighL = hipL * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(thighL, {0.15f, L1, 0.15f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 kneeL = hipL * Mat4::Translation({-0.0327f, -0.3515f, 0.0225f}) * m_CurrentPose.LeftKnee.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        kneeL = kneeL * Mat4::RotateX(ikL.KneePitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshCalfL && m_MeshCalfL->IsLoaded()) {
        DrawMeshPart(m_MeshCalfL, kneeL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.065f}), {0.04f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(kneeL, {0.11f, 0.11f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.06f}), {0.10f, 0.11f, 0.05f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.082f}), {0.05f, 0.025f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        Mat4 shinL = kneeL * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(shinL, {0.12f, L2, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 ankleL = kneeL * Mat4::Translation({-0.0238f, -0.4541f, 0.0982f}) * m_CurrentPose.LeftAnkle.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        ankleL = ankleL * Mat4::RotateX(ikL.FootPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshFootL && m_MeshFootL->IsLoaded()) {
        DrawMeshPart(m_MeshFootL, ankleL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(ankleL, {0.10f, 0.08f, 0.10f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawBox(ankleL * Mat4::Translation({0.0f, -0.04f, 0.05f}), {0.12f, 0.08f, 0.24f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawBox(ankleL * Mat4::Translation({0.0f, -0.075f, 0.05f}), {0.125f, 0.025f, 0.25f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        DrawLimb(ankleL * Mat4::Translation({0.0f, 0.0f, 0.055f}), {0.08f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 8. Right Leg Articulation (Hip -> Thigh -> Patella -> Shin -> Ankle -> Boot)
    // -------------------------------------------------------------------------
    Mat4 hipSocketR = pelvisMat * Mat4::Translation({0.1114f, -0.0400f, -0.0023f});
    TwoBoneIKResult ikR = SolveTwoBoneIK(0.9357f, 0.1301f + m_RightFootIKOffset, 0.0f, L1, L2);
    Mat4 hipR = hipSocketR * m_CurrentPose.RightHip.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        hipR = hipR * Mat4::RotateX(ikR.HipPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshThighR && m_MeshThighR->IsLoaded()) {
        DrawMeshPart(m_MeshThighR, hipR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(hipSocketR, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 thighR = hipR * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(thighR, {0.15f, L1, 0.15f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 kneeR = hipR * Mat4::Translation({0.0327f, -0.3515f, 0.0225f}) * m_CurrentPose.RightKnee.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        kneeR = kneeR * Mat4::RotateX(ikR.KneePitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshCalfR && m_MeshCalfR->IsLoaded()) {
        DrawMeshPart(m_MeshCalfR, kneeR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.065f}), {0.04f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(kneeR, {0.11f, 0.11f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.06f}), {0.10f, 0.11f, 0.05f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.082f}), {0.05f, 0.025f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        Mat4 shinR = kneeR * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(shinR, {0.12f, L2, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 ankleR = kneeR * Mat4::Translation({0.0238f, -0.4541f, 0.0982f}) * m_CurrentPose.RightAnkle.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        ankleR = ankleR * Mat4::RotateX(ikR.FootPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshFootR && m_MeshFootR->IsLoaded()) {
        DrawMeshPart(m_MeshFootR, ankleR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(ankleR, {0.10f, 0.08f, 0.10f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawBox(ankleR * Mat4::Translation({0.0f, -0.04f, 0.05f}), {0.12f, 0.08f, 0.24f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawBox(ankleR * Mat4::Translation({0.0f, -0.075f, 0.05f}), {0.125f, 0.025f, 0.25f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        DrawLimb(ankleR * Mat4::Translation({0.0f, 0.0f, 0.055f}), {0.08f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 9. Dynamic Articulated Royal Cape (Optional)
    // -------------------------------------------------------------------------
    if (m_ShowCape) {
        Mat4 capeTop = chestMat * Mat4::Translation({0.0f, 0.22f, -0.12f}) *
                       Mat4::RotateX(0.12f + m_CapeMidAngle * 0.4f);
        DrawBox(capeTop * Mat4::Translation({0.0f, -0.15f, 0.0f}), {0.44f, 0.30f, 0.024f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

        Mat4 capeMid = capeTop * Mat4::Translation({0.0f, -0.30f, 0.0f}) *
                       Mat4::RotateX(m_CapeMidAngle * 0.6f);
        DrawBox(capeMid * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.48f, 0.32f, 0.022f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

        Mat4 capeLow = capeMid * Mat4::Translation({0.0f, -0.32f, 0.0f}) *
                       Mat4::RotateX(m_CapeLowAngle * 0.7f);
        DrawBox(capeLow * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.52f, 0.32f, 0.020f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);
    }

    // Clean unbind
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace Hela
