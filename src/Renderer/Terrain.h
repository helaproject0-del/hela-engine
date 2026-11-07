#pragma once

#include <vector>
#include <string>
#include <memory>
#include <cstdint>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

// =============================================================================
// Terrain Vertex Data Structure
// =============================================================================
struct TerrainVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec2 TexCoord;
    Vec3 Tangent;
    Vec4 SplatWeights; // x = Layer 0, y = Layer 1, z = Layer 2, w = Layer 3
};

// =============================================================================
// Unreal-Style Landscape PBR Material Layer
// =============================================================================
struct TerrainLayer {
    std::string Name = "Layer";
    std::string AlbedoPath = "";
    std::string NormalPath = "";
    std::shared_ptr<Texture2D> AlbedoTex = nullptr;
    std::shared_ptr<Texture2D> NormalTex = nullptr;
    Vec3 TintColor = {1.0f, 1.0f, 1.0f};
    float Tiling = 14.0f;
    float Roughness = 0.85f;
    bool HasCustomTexture = false;
};

// =============================================================================
// Heightmap 3D Terrain System
// =============================================================================
class Terrain {
private:
    int m_GridResolution = 128; // 128x128 vertices = 16,129 vertices, 32,258 triangles
    float m_WorldWidth = 160.0f; // 160m x 160m expanse
    float m_WorldDepth = 160.0f;
    float m_HeightScale = 18.0f; // Peak mountain elevation
    float m_SeaLevel = -0.5f;

    std::vector<float> m_Heights;
    Vec3 m_WorldPosition{0.0f, 0.0f, 0.0f};
    std::vector<Vec4> m_PaintedLayerWeights;
    std::vector<Vec4> m_AutomaticLayerWeights;
    std::vector<float> m_PaintCoverage;
    std::vector<TerrainVertex> m_Vertices;
    std::vector<unsigned int> m_Indices;
    uint64_t m_MeshRevision = 0;

    // OpenGL GPU Buffers
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_EBO = 0;
    unsigned int m_IndexCount = 0;

    // Dedicated PBR Multi-Splat Terrain Shader
    unsigned int m_ShaderProgram = 0;
    int m_LocModel = -1;
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocViewPos = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocShadowMapNear = -1;
    int m_LocShadowMapMid = -1;
    int m_LocShadowMapFar = -1;
    int m_LocLightMatrixNear = -1;
    int m_LocLightMatrixMid = -1;
    int m_LocLightMatrixFar = -1;

    // Multi-Texture PBR Material Layers & Unreal Dev Grid
    TerrainLayer m_Layers[4];
    bool m_UseDevGrid = true; // Default: Unreal Engine 5 Dev Grid (Checkerboard)

    int m_LocUseDevGrid = -1;
    int m_LocLayerAlbedo[4] = {-1, -1, -1, -1};
    int m_LocLayerNormal[4] = {-1, -1, -1, -1};
    int m_LocHasLayerTex[4] = {-1, -1, -1, -1};
    int m_LocLayerTiling[4] = {-1, -1, -1, -1};
    int m_LocLayerRoughness[4] = {-1, -1, -1, -1};
    int m_LocLayerTint[4] = {-1, -1, -1, -1};

    // Atmosphere & Volumetric Exponential Fog
    float m_AtmosphericFogDensity = 1.0f;
    float m_FogHeightFalloff = 0.18f;
    float m_FogBaseHeight = -0.5f;
    Vec3 m_FogCustomTint = {0.68f, 0.74f, 0.85f};
    bool m_UseCustomFogTint = false;

    int m_LocFogDensity = -1;
    int m_LocFogHeightFalloff = -1;
    int m_LocFogBaseHeight = -1;
    int m_LocFogCustomTint = -1;
    int m_LocUseCustomFogTint = -1;

    bool m_Initialized = false;

    void BuildShaders();
    void BuildMesh();
    void ComputeNormalsAndSplatWeights();
    void ApplyPaintedWeights(int minX, int maxX, int minZ, int maxZ);
    [[nodiscard]] float PerlinFBM(float x, float z, int octaves, float persistence, float lacunarity) const noexcept;

public:
    Terrain();
    ~Terrain();

    bool Initialize(int resolution = 128, float worldSize = 160.0f, float heightScale = 18.0f);
    void Destroy();

    // Procedural Landscape Generators
    void GenerateAlpineHighlands(int seed = 1337);
    void GenerateRollingHills(int seed = 42);
    void GenerateVolcanicValley(int seed = 777);
    bool LoadFromHeightmapImage(const std::string& imagePath, float heightScale = 22.0f);

    // Continuous Analytical Elevation & Normal Queries
    [[nodiscard]] static float SampleAlpineElevationAt(float worldX, float worldZ, float heightScale = 18.0f) noexcept;
    [[nodiscard]] float GetHeightAt(float worldX, float worldZ) const noexcept;
    [[nodiscard]] Vec3 GetNormalAt(float worldX, float worldZ) const noexcept;
    [[nodiscard]] bool Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept;
    bool SculptHeightAt(float worldX, float worldZ, int tool, float radius, float strength,
                        float deltaTime, float targetHeight = 0.0f, bool invert = false);
    bool PaintMaterialAt(float worldX, float worldZ, int layer, float radius, float strength,
                         float deltaTime, bool erase = false);
    void ClearMaterialPaint();
    bool SaveMaterialPaint(const std::string& path) const;
    bool LoadMaterialPaint(const std::string& path);

    // Real-Time Rendering
    void SetAtmosphereFog(float density, float heightFalloff, float baseHeight, const Vec3& customTint, bool useCustomTint) noexcept {
        m_AtmosphericFogDensity = density;
        m_FogHeightFalloff = heightFalloff;
        m_FogBaseHeight = baseHeight;
        m_FogCustomTint = customTint;
        m_UseCustomFogTint = useCustomTint;
    }

    void Render(const Camera3D& camera, const Mat4& projection,
                const Mat4& lightNear, const Mat4& lightMid, const Mat4& lightFar,
                unsigned int shadowNear, unsigned int shadowMid, unsigned int shadowFar,
                const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor);

    void RenderShadowPass(unsigned int shadowShader, int locModel, const Camera3D& camera);

    // Unreal Engine 5 Dev Grid & Custom PBR Material Layers
    [[nodiscard]] bool GetUseDevGrid() const noexcept { return m_UseDevGrid; }
    void SetUseDevGrid(bool devGrid) noexcept { m_UseDevGrid = devGrid; }
    TerrainLayer& GetLayer(int index) { return m_Layers[std::clamp(index, 0, 3)]; }
    const TerrainLayer& GetLayer(int index) const { return m_Layers[std::clamp(index, 0, 3)]; }
    void SetLayerTexture(int layer, const std::string& albedoPath, const std::string& normalPath = "");
    void ApplyDefaultGridPreset();
    void ApplyOvergrownQuarantinePreset();
    void ApplyWildernessPreset();

    // Parameters & State
    [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized; }
    [[nodiscard]] float GetWorldWidth() const noexcept { return m_WorldWidth; }
    [[nodiscard]] float GetWorldDepth() const noexcept { return m_WorldDepth; }
    [[nodiscard]] float GetHeightScale() const noexcept { return m_HeightScale; }
    void SetHeightScale(float scale) noexcept;
    void Flatten(float height = -0.45f);
    [[nodiscard]] int GetResolution() const noexcept { return m_GridResolution; }
    [[nodiscard]] const std::vector<float>& GetHeightSamples() const noexcept { return m_Heights; }
    // Restores a heightmap loaded from a scene file and rebuilds the mesh.
    void SetWorldPosition(const Vec3& position) noexcept;
    [[nodiscard]] Vec3 GetWorldPosition() const noexcept { return m_WorldPosition; }

    void SetHeightSamples(std::vector<float> heights, int resolution, float worldSize, float heightScale);
    [[nodiscard]] const std::vector<Vec4>& GetPaintedLayerWeights() const noexcept { return m_PaintedLayerWeights; }
    [[nodiscard]] const std::vector<float>& GetPaintCoverage() const noexcept { return m_PaintCoverage; }
    void SetPaintedWeights(std::vector<Vec4> weights, std::vector<float> coverage);
    [[nodiscard]] const std::vector<TerrainVertex>& GetMeshVertices() const noexcept { return m_Vertices; }
    [[nodiscard]] const std::vector<unsigned int>& GetMeshIndices() const noexcept { return m_Indices; }
    [[nodiscard]] uint64_t GetMeshRevision() const noexcept { return m_MeshRevision; }
};

} // namespace Hela
