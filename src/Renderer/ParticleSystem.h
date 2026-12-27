#pragma once

#include <glad/glad.h>
#include <vector>
#include "../Math/HelaMath.h"
#include "Camera.h"

namespace Hela {

enum class ParticleType {
    FireEmber,
    DustMote,
    SpellTrail,
    SpellSpark,
    Shockwave,
    FootstepDust,
    RainDrop,
    SnowFlake
};

struct Particle {
    Vec3 Position;
    Vec3 Velocity;
    Vec4 Color;
    Vec4 BaseColor;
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
    static constexpr size_t NUM_DUST_MOTES = 0;
    static constexpr size_t NUM_FIRE_EMBERS = 0;
    static constexpr size_t NUM_DYNAMIC_PARTICLES = 1024;
    static constexpr size_t MAX_PARTICLES = NUM_DUST_MOTES + NUM_FIRE_EMBERS + NUM_DYNAMIC_PARTICLES;

    std::vector<Particle> m_Particles;
    std::vector<ParticleVertex> m_VertexBuffer;
    size_t m_NextDynamicIndex = NUM_DUST_MOTES + NUM_FIRE_EMBERS;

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

    // Advanced Combat & Spell Particle VFX Spawners (O(1) Zero-Allocation)
    void SpawnSpellTrail(const Vec3& pos, const Vec3& vel, const Vec4& color, float size = 0.08f, float life = 0.35f);
    void SpawnImpactSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count = 35);
    void SpawnShockwaveRing(const Vec3& pos, const Vec3& normal, const Vec4& color);
    void TriggerBrazierEmberBlast(const Vec3& pos, int count = 40);
    void SpawnFootstepPuff(const Vec3& pos, const Vec3& moveDir, bool isSprinting, SurfaceMaterial material = SurfaceMaterial::Cobblestone);

    // Realistic Ballistics & Gun VFX Spawners
    void SpawnMuzzleFlash(const Vec3& pos, const Vec3& dir, float scale = 1.0f);
    void SpawnBulletTracer(const Vec3& start, const Vec3& end, const Vec4& color = Vec4(1.0f, 0.88f, 0.45f, 1.0f));
    void SpawnBulletImpact(const Vec3& hitPoint, const Vec3& hitNormal, bool isMetal = false);

    // Dynamic Weather VFX Spawners (Atmospheric Rain streaks & Soft Flurries)
    void SpawnRain(const Vec3& centerPos, int count, float windX = 0.5f, float windZ = 0.2f);
    void SpawnSnow(const Vec3& centerPos, int count, float windX = 0.2f, float windZ = 0.1f);

    [[nodiscard]] const std::vector<Particle>& GetParticles() const noexcept { return m_Particles; }
};

} // namespace Hela
