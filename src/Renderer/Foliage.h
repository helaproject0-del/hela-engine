#pragma once

#include <glad/glad.h>
#include <vector>
#include <memory>
#include <string>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

class Terrain;

struct FoliageVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec3 TexCoord; // x: U, y: V (0=root, 1=tip), z: FoliageType (0=Grass, 1=Ivy/Fern, 2=Flower, 3=Moss, 4=Sapling, 5=Tall Pine, 6=Broadleaf Oak)
};

struct FoliageInstance {
    Vec3 Position;
    float Scale = 1.0f;
    float Rotation = 0.0f;
    int Type = 0; // 0=Grass, 1=Fern/Bush, 2=Wildflower, 3=Moss, 4=Pine Sapling, 5=Tall Forest Pine, 6=Broadleaf Oak
    Vec3 Color = {0.28f, 0.65f, 0.18f};
};

class FoliageSystem {
private:
    std::vector<FoliageInstance> m_Instances;
    std::vector<FoliageVertex> m_Vertices;
    uint64_t m_MeshVersion = 1;

    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    int m_VertexCount = 0;

    unsigned int m_ShaderProgram = 0;
    unsigned int m_ShadowShaderProgram = 0;

    // Uniform locations
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocLightSpaceMatrixMid = -1;
    int m_LocLightSpaceMatrixNear = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocViewPos = -1;
    int m_LocPlayerPos = -1;
    int m_LocTime = -1;
    int m_LocWindStrength = -1;
    int m_LocShadowMap = -1;
    int m_LocShadowMapMid = -1;
    int m_LocShadowMapNear = -1;
    int m_LocHDRIMap = -1;
    int m_LocHasHDRI = -1;
    int m_LocHDRIIntensity = -1;
    int m_LocHDRIRotation = -1;
    int m_LocFogDensity = -1;
    int m_LocFogHeightFalloff = -1;
    int m_LocFogBaseHeight = -1;
    int m_LocFogCustomTint = -1;
    int m_LocUseCustomFogTint = -1;

    // Shadow pass uniform locations
    int m_LocShadowLS = -1;
    int m_LocShadowPlayerPos = -1;
    int m_LocShadowTime = -1;
    int m_LocShadowWindStrength = -1;
    int m_LocShadowMaxDist = -1;

    float m_WindTimer = 0.0f;
    float m_FogDensity = 0.24f;
    float m_FogHeightFalloff = 0.18f;
    float m_FogBaseHeight = -0.5f;
    Vec3  m_FogCustomTint = {0.68f, 0.74f, 0.85f};
    bool  m_UseCustomFogTint = false;
    unsigned int m_HDRITex = 0;
    float m_HDRIIntensity = 1.0f;
    float m_HDRIRotationDeg = 0.0f;
    Mat4  m_LightMatrixNear = Mat4::Identity();
    Mat4  m_LightMatrixMid = Mat4::Identity();
    unsigned int m_ShadowTexNear = 0;
    unsigned int m_ShadowTexMid = 0;

    std::shared_ptr<Texture2D> m_AlbedoTex;

    void AppendInstanceMesh(std::vector<FoliageVertex>& outVerts, const FoliageInstance& inst);

public:
    FoliageSystem() = default;
    ~FoliageSystem();

    FoliageSystem(const FoliageSystem&) = delete;
    FoliageSystem& operator=(const FoliageSystem&) = delete;

    bool Initialize();
    void BuildCourtyardFoliage();
    void Update(float deltaTime);
    void Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor);
    void RenderShadowPass(const Camera3D& camera, const Mat4& lightSpaceMatrix, float maxShadowDist = 115.0f);

    void SetAtmosphereFog(float fogDensity, float heightFalloff, float baseHeight,
                          const Vec3& customTint, bool useCustomTint,
                          unsigned int hdriTex = 0, float hdriIntensity = 1.0f, float hdriRotationDeg = 0.0f) noexcept {
        m_FogDensity = fogDensity;
        m_FogHeightFalloff = heightFalloff;
        m_FogBaseHeight = baseHeight;
        m_FogCustomTint = customTint;
        m_UseCustomFogTint = useCustomTint;
        m_HDRITex = hdriTex;
        m_HDRIIntensity = hdriIntensity;
        m_HDRIRotationDeg = hdriRotationDeg;
    }

    void SetAdditionalCascades(const Mat4& nearMat, unsigned int nearTex,
                               const Mat4& midMat, unsigned int midTex) noexcept {
        m_LightMatrixNear = nearMat;
        m_ShadowTexNear = nearTex;
        m_LightMatrixMid = midMat;
        m_ShadowTexMid = midTex;
    }

    // Interactive Foliage Painter API
    void PaintFoliageClump(const Vec3& center, float radius, int count, int type, float minScale, float maxScale, const Terrain* terrain);
    void RemoveFoliageInRadius(const Vec3& center, float radius);
    void ClearAllFoliage();
    void QuickScatterMeadow(float areaSize, int count, const Terrain* terrain);
    void RebuildMesh();

    bool SaveFoliage(const std::string& path) const;
    bool LoadFoliage(const std::string& path);

    [[nodiscard]] int GetInstanceCount() const noexcept { return static_cast<int>(m_Instances.size()); }
    [[nodiscard]] int GetVertexCount() const noexcept { return m_VertexCount; }
    [[nodiscard]] const std::vector<FoliageVertex>& GetVertices() const noexcept { return m_Vertices; }
    [[nodiscard]] uint64_t GetMeshVersion() const noexcept { return m_MeshVersion; }
    [[nodiscard]] float GetWindTimer() const noexcept { return m_WindTimer; }
    [[nodiscard]] const std::vector<FoliageInstance>& GetInstances() const noexcept { return m_Instances; }
    void SetInstances(std::vector<FoliageInstance> instances) {
        m_Instances = std::move(instances);
        RebuildMesh();
    }

    void SetAlbedoTexture(const std::string& path);
    void SetAlbedoTexture(std::shared_ptr<Texture2D> tex) noexcept { m_AlbedoTex = std::move(tex); }
    [[nodiscard]] Texture2D* GetAlbedoTexture() const noexcept { return m_AlbedoTex.get(); }
};

} // namespace Hela
