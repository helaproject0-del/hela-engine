#include "Character.h"
#include <vector>
#include <cmath>
#include <iostream>

namespace Hela {

struct CharVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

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

    // Unit Cube [-0.5, 0.5]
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

    // Position (loc = 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Position));

    // Normal (loc = 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Normal));

    // Color (loc = 2)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Color));

    // TexCoord (loc = 3)
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, TexCoord));

    // Tangent (loc = 4)
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Tangent));

    glBindVertexArray(0);
}

bool CharacterModel::Initialize() {
    BuildMesh();
    std::cout << "[HELA OK] Player Hero Character Model & Kinematic Rig Initialized!" << std::endl;
    return true;
}

void CharacterModel::Update(float deltaTime, bool isMoving, bool isSprinting) {
    m_IdleTimer += deltaTime;
    if (isMoving) {
        float speedMultiplier = isSprinting ? 14.5f : 9.8f;
        m_StrideTimer += deltaTime * speedMultiplier;
    } else {
        // Smoothly return limbs to idle stance
        m_StrideTimer = std::lerp(m_StrideTimer, std::round(m_StrideTimer / (2.0f * 3.14159f)) * (2.0f * 3.14159f), deltaTime * 8.0f);
    }
}

void CharacterModel::Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                            int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera) {
    if (!camera.IsThirdPerson() || camera.IsFlyMode()) {
        return; // In first-person or fly-mode, hide player mesh to avoid clipping camera
    }

    Vec3 playerPos = camera.GetPlayerPosition();
    float yaw = camera.GetYaw();

    // Procedural Animation Variables
    bool isMoving = camera.IsMoving();
    bool isSprinting = camera.IsSprinting();

    float breathe = std::sin(m_IdleTimer * 2.2f) * 0.015f;
    float verticalBounce = isMoving ? std::abs(std::sin(m_StrideTimer)) * 0.045f : breathe;
    float forwardLean = isSprinting ? 0.20f : (isMoving ? 0.08f : 0.0f);

    float legL = std::sin(m_StrideTimer) * 0.60f;
    float legR = -std::sin(m_StrideTimer) * 0.60f;
    float armL = -std::sin(m_StrideTimer) * 0.55f;
    float armR = std::sin(m_StrideTimer) * 0.55f;

    // Player Root Transform (facing look direction)
    Mat4 root = Mat4::Translation({playerPos.x, playerPos.y + verticalBounce, playerPos.z}) *
                Mat4::RotateY(ToRadians(-yaw - 90.0f)) *
                Mat4::RotateX(forwardLean);

    glBindVertexArray(m_CubeVAO);

    auto setPBR = [&](float metal, float rough, float ao, float emissive) {
        if (locMetallic >= 0) glUniform1f(locMetallic, metal);
        if (locRoughness >= 0) glUniform1f(locRoughness, rough);
        if (locAO >= 0) glUniform1f(locAO, ao);
        if (locEmissive >= 0) glUniform1f(locEmissive, emissive);
        if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f); // Use standard mesh mapping
    };

    // 1. Torso / Chestplate (Dark Obsidian Armored Plate with gold trim)
    setPBR(0.85f, 0.32f, 1.0f, 0.0f);
    {
        Mat4 chest = root * Mat4::Translation({0.0f, 1.25f, 0.0f}) * Mat4::Scale({0.48f, 0.45f, 0.28f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, chest.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Armored Pauldrons (Shoulder Guards)
    setPBR(0.95f, 0.25f, 1.0f, 0.0f);
    {
        Mat4 pL = root * Mat4::Translation({-0.32f, 1.42f, 0.0f}) * Mat4::Scale({0.18f, 0.14f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, pL.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 pR = root * Mat4::Translation({ 0.32f, 1.42f, 0.0f}) * Mat4::Scale({0.18f, 0.14f, 0.24f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, pR.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 3. Pelvis / War Belt
    setPBR(0.70f, 0.45f, 1.0f, 0.0f);
    {
        Mat4 belt = root * Mat4::Translation({0.0f, 0.98f, 0.0f}) * Mat4::Scale({0.42f, 0.16f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, belt.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 4. Head & Cyber-Ancient Helmet
    setPBR(0.90f, 0.28f, 1.0f, 0.0f);
    {
        float pitchClamp = std::clamp(camera.GetPitch() * 0.45f, -30.0f, 30.0f);
        Mat4 head = root * Mat4::Translation({0.0f, 1.62f, 0.02f}) *
                    Mat4::RotateX(ToRadians(pitchClamp)) *
                    Mat4::Scale({0.26f, 0.28f, 0.28f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, head.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Glowing Emissive Cyan Visor Eye Slot
        setPBR(0.05f, 0.10f, 1.0f, 5.0f); // Bright Emissive Glow!
        Mat4 visor = root * Mat4::Translation({0.0f, 1.62f, 0.02f}) *
                     Mat4::RotateX(ToRadians(pitchClamp)) *
                     Mat4::Translation({0.0f, 0.02f, 0.145f}) *
                     Mat4::Scale({0.20f, 0.06f, 0.02f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, visor.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 5. Left & Right Arm Articulations
    setPBR(0.85f, 0.35f, 1.0f, 0.0f);
    {
        // Left Arm (Swings in counter-phase)
        Mat4 armLMat = root * Mat4::Translation({-0.30f, 1.35f, 0.0f}) *
                       Mat4::RotateX(armL) *
                       Mat4::Translation({0.0f, -0.22f, 0.0f}) *
                       Mat4::Scale({0.14f, 0.45f, 0.15f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, armLMat.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Right Arm
        Mat4 armRMat = root * Mat4::Translation({ 0.30f, 1.35f, 0.0f}) *
                       Mat4::RotateX(armR) *
                       Mat4::Translation({0.0f, -0.22f, 0.0f}) *
                       Mat4::Scale({0.14f, 0.45f, 0.15f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, armRMat.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 6. Left & Right Leg Articulations (Kinematic Walk & Stride)
    setPBR(0.75f, 0.40f, 1.0f, 0.0f);
    {
        // Left Leg
        Mat4 legLMat = root * Mat4::Translation({-0.14f, 0.90f, 0.0f}) *
                       Mat4::RotateX(legL) *
                       Mat4::Translation({0.0f, -0.45f, 0.0f}) *
                       Mat4::Scale({0.16f, 0.88f, 0.18f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, legLMat.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Right Leg
        Mat4 legRMat = root * Mat4::Translation({ 0.14f, 0.90f, 0.0f}) *
                       Mat4::RotateX(legR) *
                       Mat4::Translation({0.0f, -0.45f, 0.0f}) *
                       Mat4::Scale({0.16f, 0.88f, 0.18f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, legRMat.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 7. Flowing Royal Cape / Cloak (Trails behind player in the wind)
    setPBR(0.10f, 0.85f, 1.0f, 0.0f);
    {
        float capeFlare = (isSprinting ? 0.45f : (isMoving ? 0.22f : 0.08f)) +
                          std::sin(m_IdleTimer * 5.0f) * 0.04f;
        Mat4 cape = root * Mat4::Translation({0.0f, 1.35f, -0.15f}) *
                    Mat4::RotateX(capeFlare) *
                    Mat4::Translation({0.0f, -0.48f, -0.02f}) *
                    Mat4::Scale({0.44f, 0.95f, 0.04f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, cape.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    glBindVertexArray(0);
}

CharacterModel::~CharacterModel() {
    if (m_CubeVAO) glDeleteVertexArrays(1, &m_CubeVAO);
    if (m_CubeVBO) glDeleteBuffers(1, &m_CubeVBO);
}

} // namespace Hela
