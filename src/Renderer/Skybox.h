#pragma once

#include <glad/glad.h>
#include "../Math/HelaMath.h"

namespace Hela {

class Skybox {
private:
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_ShaderProgram = 0;

    int m_LocSkyView = -1;
    int m_LocProjection = -1;
    int m_LocSunDir = -1;
    int m_LocTimeOfDay = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocShadowMap = -1;
    int m_LocLightColor = -1;
    int m_LocViewPos = -1;

public:
    Skybox() = default;
    ~Skybox();

    Skybox(const Skybox&) = delete;
    Skybox& operator=(const Skybox&) = delete;

    bool Initialize();
    void Render(const Mat4& view, const Mat4& projection, const Vec3& sunDir, float timeOfDay,
                const Mat4& lightSpaceMatrix, unsigned int shadowMap, const Vec3& lightColor, const Vec3& viewPos);
};

} // namespace Hela
