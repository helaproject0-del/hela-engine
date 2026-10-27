#pragma once

#include <vector>
#include <string>
#include <memory>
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
    Vec4 SplatWeights; // x = Grass, y = Dirt, z = Cliff Rock, w = Alpine Snow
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
    std::vector<Vec4> m_PaintedLayerWeights;
    std::vector<Vec4> m_AutomaticLayerWeights;
    std::vector<float> m_PaintCoverage;
    std::vector<TerrainVertex> m_Vertices;
    std::vector<unsigned int> m_Indices;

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

    // Multi-Texture PBR Material Layer Textures
    std::unique_ptr<Texture2D> m_TexGrassAlbedo;
    std::unique_ptr<Texture2D> m_TexGrassNormal;
    std::unique_ptr<Texture2D> m_TexRockAlbedo;
    std::unique_ptr<Texture2D> m_TexRockNormal;
    std::unique_ptr<Texture2D> m_TexDirtAlbedo;
    std::unique_ptr<Texture2D> m_TexDirtNormal;
    std::unique_ptr<Texture2D> m_TexSnowAlbedo;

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
    [[nodiscard]] float GetHeightAt(float worldX, float worldZ) const noexcept;
    [[nodiscard]] Vec3 GetNormalAt(float worldX, float worldZ) const noexcept;
    [[nodiscard]] bool Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept;
    bool PaintMaterialAt(float worldX, float worldZ, int layer, float radius, float strength,
                         float deltaTime, bool erase = false);
    void ClearMaterialPaint();
    bool SaveMaterialPaint(const std::string& path) const;
    bool LoadMaterialPaint(const std::string& path);

    // Real-Time Rendering
    void Render(const Camera3D& camera, const Mat4& projection,
                const Mat4& lightNear, const Mat4& lightMid, const Mat4& lightFar,
                unsigned int shadowNear, unsigned int shadowMid, unsigned int shadowFar,
                const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor);

    void RenderShadowPass(unsigned int shadowShader, int locModel, const Camera3D& camera);

    // Parameters & State
    [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized; }
    [[nodiscard]] float GetWorldWidth() const noexcept { return m_WorldWidth; }
    [[nodiscard]] float GetWorldDepth() const noexcept { return m_WorldDepth; }
    [[nodiscard]] float GetHeightScale() const noexcept { return m_HeightScale; }
    void SetHeightScale(float scale) noexcept { m_HeightScale = scale; BuildMesh(); }
    [[nodiscard]] int GetResolution() const noexcept { return m_GridResolution; }
    [[nodiscard]] const std::vector<float>& GetHeightSamples() const noexcept { return m_Heights; }
};

} // namespace Hela
