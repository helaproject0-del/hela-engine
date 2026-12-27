#pragma once

#include <glad/glad.h>
#include <cstdint>
#include <vector>
#include <memory>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

struct WaterVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec2 TexCoord;
    Vec3 Tangent;
};

class WaterSystem {
private:
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_EBO = 0;
    int m_IndexCount = 0;

    unsigned int m_ShaderProgram = 0;

    // High-precision seamless wave normal texture
    std::unique_ptr<Texture2D> m_WaveNormalMap;
    std::vector<WaterVertex> m_Vertices;
    std::vector<unsigned int> m_Indices;
    uint64_t m_MeshVersion = 1;

    // Uniform locations
    int m_LocModel = -1;
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocViewPos = -1;
    int m_LocPlayerPos = -1;
    int m_LocTime = -1;
    int m_LocWaveNormalMap = -1;
    int m_LocShadowMap = -1;
    int m_LocShallowColor = -1;
    int m_LocDeepColor = -1;
    int m_LocSceneDepth = -1;
    int m_LocSceneColor = -1;
    int m_LocHasSceneDepth = -1;
    int m_LocHasSceneColor = -1;
    int m_LocInvViewProj = -1;
    int m_LocHDRIMap = -1;
    int m_LocHasHDRI = -1;
    int m_LocHDRIIntensity = -1;
    int m_LocHDRIRotation = -1;
    int m_LocLightProbeTex = -1;
    int m_LocHasLightProbes = -1;
    int m_LocProbeBoundsMin = -1;
    int m_LocProbeBoundsMax = -1;
    int m_LocFogDensity = -1;
    int m_LocFogHeightFalloff = -1;
    int m_LocFogBaseHeight = -1;
    int m_LocFogCustomTint = -1;
    int m_LocUseCustomFogTint = -1;

    float m_Time = 0.0f;
    float m_FogDensity = 0.24f;
    float m_FogHeightFalloff = 0.18f;
    float m_FogBaseHeight = -0.5f;
    Vec3  m_FogCustomTint = {0.68f, 0.74f, 0.85f};
    bool  m_UseCustomFogTint = false;
    unsigned int m_SceneDepthTex = 0;
    unsigned int m_SceneColorTex = 0;
    Mat4  m_InvViewProj = Mat4::Identity();
    unsigned int m_HDRITex = 0;
    float m_HDRIIntensity = 1.0f;
    float m_HDRIRotationDeg = 0.0f;
    unsigned int m_LightProbeTex3D = 0;
    Vec3  m_ProbeBoundsMin = {-48.0f, -2.0f, -48.0f};
    Vec3  m_ProbeBoundsMax = { 48.0f, 18.0f,  48.0f};
    bool m_Enabled = false; // Default disabled to remove unwanted water pool in the center

    // Sacred Courtyard Reflecting Pool & Impluvium dimensions (Front & Center)
    Vec3 m_CenterPosition = {0.0f, -0.05f, 4.2f};
    Vec2 m_Size = {6.4f, 4.4f};
    Vec3 m_ShallowColor = {0.18f, 0.68f, 0.74f};
    Vec3 m_DeepColor = {0.03f, 0.16f, 0.36f};

    void BuildWaterGrid(int resolutionX = 48, int resolutionZ = 48);
    void GenerateWaveNormalTexture(int size = 256);

public:
    WaterSystem() = default;
    ~WaterSystem();

    WaterSystem(const WaterSystem&) = delete;
    WaterSystem& operator=(const WaterSystem&) = delete;

    bool Initialize();
    void Update(float deltaTime);
    void Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor);

    void SetAtmosphereAndDepth(float fogDensity, float heightFalloff, float baseHeight,
                               const Vec3& customTint, bool useCustomTint,
                               unsigned int sceneDepthTex, const Mat4& invViewProj,
                               unsigned int hdriTex = 0, float hdriIntensity = 1.0f, float hdriRotationDeg = 0.0f,
                               unsigned int sceneColorTex = 0, unsigned int lightProbeTex3D = 0,
                               const Vec3& probeMin = Vec3(-48.0f, -2.0f, -48.0f),
                               const Vec3& probeMax = Vec3( 48.0f, 18.0f,  48.0f)) noexcept {
        m_FogDensity = fogDensity;
        m_FogHeightFalloff = heightFalloff;
        m_FogBaseHeight = baseHeight;
        m_FogCustomTint = customTint;
        m_UseCustomFogTint = useCustomTint;
        m_SceneDepthTex = sceneDepthTex;
        m_SceneColorTex = sceneColorTex;
        m_InvViewProj = invViewProj;
        m_HDRITex = hdriTex;
        m_HDRIIntensity = hdriIntensity;
        m_HDRIRotationDeg = hdriRotationDeg;
        m_LightProbeTex3D = lightProbeTex3D;
        m_ProbeBoundsMin = probeMin;
        m_ProbeBoundsMax = probeMax;
    }

    [[nodiscard]] bool IsPointInWater(const Vec3& point) const noexcept {
        if (!m_Enabled) return false;
        float halfW = m_Size.x * 0.5f;
        float halfL = m_Size.y * 0.5f;
        return (std::abs(point.x - m_CenterPosition.x) < halfW &&
                std::abs(point.z - m_CenterPosition.z) < halfL &&
                point.y <= m_CenterPosition.y + 0.25f);
    }

    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled; }
    void SetEnabled(bool enabled) noexcept { m_Enabled = enabled; }
    [[nodiscard]] const Vec3& GetPosition() const noexcept { return m_CenterPosition; }
    [[nodiscard]] const Vec2& GetSize() const noexcept { return m_Size; }
    void SetPosition(const Vec3& pos) noexcept { m_CenterPosition = pos; }
    void SetSize(const Vec2& size);
    void SetTint(const Vec3& shallow, const Vec3& deep) noexcept { m_ShallowColor = shallow; m_DeepColor = deep; }
    [[nodiscard]] const Vec3& GetShallowColor() const noexcept { return m_ShallowColor; }
    [[nodiscard]] const Vec3& GetDeepColor() const noexcept { return m_DeepColor; }
    [[nodiscard]] const std::vector<WaterVertex>& GetVertices() const noexcept { return m_Vertices; }
    [[nodiscard]] const std::vector<unsigned int>& GetIndices() const noexcept { return m_Indices; }
    [[nodiscard]] uint64_t GetMeshVersion() const noexcept { return m_MeshVersion; }
    [[nodiscard]] Texture2D* GetWaveNormalMap() const noexcept { return m_WaveNormalMap.get(); }
    [[nodiscard]] float GetTime() const noexcept { return m_Time; }
};

} // namespace Hela
