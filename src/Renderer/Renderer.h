#pragma once

#include <glad/glad.h>
#include <memory>
#include <string>
#include "../Math/HelaMath.h"
#include "../Core/MemoryArena.h"
#include "Camera.h"
#include "Texture.h"
#include "Skybox.h"

namespace Hela {

struct Vertex3D {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

class Renderer3D {
private:
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_ShaderProgram = 0;

    int m_LocModel = -1;
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocViewPos = -1;
    int m_LocUVScale = -1;

    // AAA PBR Material Uniforms
    int m_LocMetallic = -1;
    int m_LocRoughness = -1;
    int m_LocAO = -1;
    int m_LocAlbedoMap = -1;
    int m_LocNormalMap = -1;
    int m_LocShadowMap = -1;

    // Real-Time Dynamic Shadow Mapping Subsystem
    static constexpr unsigned int SHADOW_WIDTH = 2048;
    static constexpr unsigned int SHADOW_HEIGHT = 2048;
    unsigned int m_ShadowFBO = 0;
    unsigned int m_ShadowMap = 0;
    unsigned int m_ShadowShader = 0;
    int m_LocShadowLightSpaceMatrix = -1;
    int m_LocShadowModel = -1;

    float m_GlobalRotation = 0.0f;

    // Celestial Day-Night Atmosphere
    float m_TimeOfDay = 10.5f; // 10:30 AM sunny morning by default
    bool m_CycleTime = true;
    float m_TimeSpeed = 0.4f;  // Smooth progression

    std::unique_ptr<Skybox> m_Skybox;

    // AAA Physically Based Materials with Tangent-Space Normal Maps
    std::unique_ptr<PBRMaterial> m_FloorMaterial;
    std::unique_ptr<PBRMaterial> m_RelicMaterial;
    std::unique_ptr<PBRMaterial> m_PillarMaterial;
    std::unique_ptr<PBRMaterial> m_WoodMaterial;

    void RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass);

public:
    Renderer3D() = default;
    ~Renderer3D();

    bool Initialize(LinearArena& frameArena);
    void DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight);

    void ToggleTimeProgression() { m_CycleTime = !m_CycleTime; }
    void AdjustTime(float deltaHours) {
        m_TimeOfDay += deltaHours;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }
    [[nodiscard]] float GetTimeOfDay() const { return m_TimeOfDay; }
    [[nodiscard]] bool IsTimePaused() const { return !m_CycleTime; }
    [[nodiscard]] std::string GetTimeString() const;
};

} // namespace Hela
