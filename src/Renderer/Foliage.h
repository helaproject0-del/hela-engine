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

    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    int m_VertexCount = 0;

    unsigned int m_ShaderProgram = 0;

    // Uniform locations
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocViewPos = -1;
    int m_LocPlayerPos = -1;
    int m_LocTime = -1;
    int m_LocWindStrength = -1;
    int m_LocShadowMap = -1;

    float m_WindTimer = 0.0f;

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
    [[nodiscard]] const std::vector<FoliageInstance>& GetInstances() const noexcept { return m_Instances; }
    void SetInstances(std::vector<FoliageInstance> instances) {
        m_Instances = std::move(instances);
        RebuildMesh();
    }
};

} // namespace Hela
