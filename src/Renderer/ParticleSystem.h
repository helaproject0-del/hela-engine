#pragma once

#include <glad/glad.h>
#include <vector>
#include "../Math/HelaMath.h"
#include "Camera.h"

namespace Hela {

enum class ParticleType {
    FireEmber,
    DustMote
};

struct Particle {
    Vec3 Position;
    Vec3 Velocity;
    Vec4 Color;
    float Size;
    float Life;
    float MaxLife;
    ParticleType Type;
    float Seed;
};

struct ParticleVertex {
    Vec3 Position;
    Vec4 Color;
    Vec2 TexCoord;
};

class ParticleSystem {
private:
    static constexpr size_t MAX_PARTICLES = 1000;
    static constexpr size_t NUM_DUST_MOTES = 450;
    static constexpr size_t NUM_FIRE_EMBERS = 450;

    std::vector<Particle> m_Particles;
    std::vector<ParticleVertex> m_VertexBuffer;

    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_ShaderProgram = 0;

    int m_LocView = -1;
    int m_LocProjection = -1;

    float m_GlobalTimer = 0.0f;

    void SpawnEmber(Particle& p, const bool braziersLit[4] = nullptr);
    void SpawnDust(Particle& p, bool initialSpawn = false);

public:
    ParticleSystem() = default;
    ~ParticleSystem();

    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    bool Initialize();
    void Update(float deltaTime, const bool braziersLit[4] = nullptr);
    void Render(const Camera3D& camera, const Mat4& view, const Mat4& projection);
};

} // namespace Hela
