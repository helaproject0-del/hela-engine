#pragma once

#include <glad/glad.h>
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

    float m_Time = 0.0f;
    bool m_Enabled = false; // Default disabled to remove unwanted water pool in the center

    // Sacred Courtyard Reflecting Pool & Impluvium dimensions (Front & Center)
    Vec3 m_CenterPosition = {0.0f, -0.05f, 4.2f};
    Vec2 m_Size = {6.4f, 4.4f};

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
};

} // namespace Hela
