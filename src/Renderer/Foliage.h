#pragma once

#include <glad/glad.h>
#include <vector>
#include <memory>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

struct FoliageVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec3 TexCoord; // x: U, y: V (0=root, 1=tip), z: FoliageType (0=Grass, 1=Ivy, 2=Flower, 3=Moss)
};

class FoliageSystem {
private:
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

    void BuildCourtyardFoliage();

public:
    FoliageSystem() = default;
    ~FoliageSystem();

    FoliageSystem(const FoliageSystem&) = delete;
    FoliageSystem& operator=(const FoliageSystem&) = delete;

    bool Initialize();
    void Update(float deltaTime);
    void Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor);
};

} // namespace Hela
