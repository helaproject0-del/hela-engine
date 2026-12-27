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
    int m_LocVolumetricRayIntensity = -1;
    int m_LocAtmosphericFogDensity = -1;
    int m_LocMieG = -1;
    int m_LocFogBaseHeight = -1;
    int m_LocFogHeightFalloff = -1;
    int m_LocFogCustomTint = -1;
    int m_LocUseCustomFogTint = -1;
    int m_LocHDRIMap = -1;
    int m_LocHasHDRI = -1;
    int m_LocHDRIIntensity = -1;
    int m_LocHDRIRotation = -1;

public:
    Skybox() = default;
    ~Skybox();

    Skybox(const Skybox&) = delete;
    Skybox& operator=(const Skybox&) = delete;

    bool Initialize();
    void Render(const Mat4& view, const Mat4& projection, const Vec3& sunDir, float timeOfDay,
                const Mat4& lightSpaceMatrix, unsigned int shadowMap, const Vec3& lightColor, const Vec3& viewPos,
                float volumetricIntensity = 0.065f, float fogDensity = 1.0f, float mieG = 0.76f,
                float fogBaseHeight = -0.5f, float fogHeightFalloff = 0.18f,
                const Vec3& customFogTint = Vec3(0.68f, 0.74f, 0.85f), bool useCustomFogTint = false,
                unsigned int hdriTexture = 0, float hdriIntensity = 1.0f, float hdriRotationDeg = 0.0f);
};

} // namespace Hela
