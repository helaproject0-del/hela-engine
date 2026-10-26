#pragma once

#include <vector>
#include <array>
#include <string>
#include <random>
#include "../Math/HelaMath.h"
#include "../Scene/Components.h"
#include "../Renderer/Camera.h"
#include "../Renderer/SpellSystem.h"

namespace Hela {

class ParticleSystem;
class AudioEngine;
class Scene;
struct EntityRecord;

// Physical 3D Debris Shard from fractured destructibles (Ceramic amphoras, props)
struct DebrisShard {
    Vec3 Position{0.0f, 0.0f, 0.0f};
    Vec3 Velocity{0.0f, 0.0f, 0.0f};
    Vec3 Rotation{0.0f, 0.0f, 0.0f};
    Vec3 AngularVelocity{0.0f, 0.0f, 0.0f};
    Vec3 Scale{0.14f, 0.14f, 0.14f};
    PBRMaterialType Material = PBRMaterialType::RelicCyberGold;
    float Life = 0.0f;
    float MaxLife = 4.2f;
    float FloorY = -0.45f;
    int Bounces = 0;
    bool Active = false;
};

// 3D Floating Combat Damage Number projected to 2D Screen Space
struct FloatingDamageNumber {
    Vec3 WorldPos{0.0f, 0.0f, 0.0f};
    Vec3 Velocity{0.0f, 1.35f, 0.0f};
    int Damage = 0;
    bool IsCrit = false;
    SpellElement Element = SpellElement::CyberArcane;
    Vec4 Color{1.0f, 1.0f, 1.0f, 1.0f};
    float Life = 0.0f;
    float MaxLife = 1.25f;
    bool Active = false;
};

class CombatSystem {
private:
    static constexpr size_t MAX_DEBRIS = 64;
    static constexpr size_t MAX_DAMAGE_NUMBERS = 48;

    std::array<DebrisShard, MAX_DEBRIS> m_Debris;
    std::array<FloatingDamageNumber, MAX_DAMAGE_NUMBERS> m_DamageNumbers;
    size_t m_NextDebrisIdx = 0;
    size_t m_NextDamageIdx = 0;

    // Arcane Training Target Dummy Reactive Spring-Damped Physics
    float m_DummyPitch = 0.0f;        // Euler tilt angle (degrees)
    float m_DummyPitchVel = 0.0f;     // Angular velocity (deg/sec)
    float m_DummyYaw = 0.0f;          // Slight twist wobble (degrees)
    float m_DummyYawVel = 0.0f;
    float m_DummyFlashTimer = 0.0f;   // White-hot hit reaction glow timer

    // Player Health & Dynamic Combat State
    float m_PlayerHealth = 100.0f;
    float m_PlayerMaxHealth = 100.0f;
    float m_PlayerDamageVignette = 0.0f; // Red damage screen flash (0 to 1)
    bool m_PlayerIsDead = false;
    float m_RespawnTimer = 0.0f;

    std::mt19937 m_Rng{4242};

public:
    CombatSystem();
    ~CombatSystem() = default;

    void Update(float deltaTime, Scene* scene, Camera3D* camera = nullptr);

    void DamagePlayer(float amount, const Vec3& knockbackDir, Camera3D& camera);
    void HealPlayer(float amount);
    [[nodiscard]] float GetPlayerHealth() const noexcept { return m_PlayerHealth; }
    [[nodiscard]] float GetPlayerMaxHealth() const noexcept { return m_PlayerMaxHealth; }
    [[nodiscard]] float GetPlayerDamageVignette() const noexcept { return m_PlayerDamageVignette; }
    [[nodiscard]] bool IsPlayerDead() const noexcept { return m_PlayerIsDead; }

    void SpawnUrnShatter(const Vec3& origin, const Vec3& hitDir, PBRMaterialType material = PBRMaterialType::RelicCyberGold,
                         ParticleSystem* particles = nullptr, AudioEngine* audio = nullptr, Camera3D* camera = nullptr);

    void OnEntityHit(EntityRecord& entity, const Vec3& hitPoint, const Vec3& hitNormal, const Vec3& projDir,
                     SpellElement element, ParticleSystem* particles = nullptr, AudioEngine* audio = nullptr, Camera3D* camera = nullptr);

    void SpawnDamageNumber(const Vec3& worldPos, int damage, bool isCrit, SpellElement element);

    // 3D Physical Debris Rendering (called during scene geometry pass)
    void RenderDebris(int locModel, unsigned int cubeVAO);

    // 3D Floating Damage Numbers in Viewport (called during HUD / UI pass with ImGui Foreground DrawList)
    void RenderDamageNumbers(const Camera3D& camera, const Mat4& view, const Mat4& projection, float screenWidth, float screenHeight);

    [[nodiscard]] float GetDummyFlashTimer() const noexcept { return m_DummyFlashTimer; }
    [[nodiscard]] float GetDummyPitch() const noexcept { return m_DummyPitch; }
    [[nodiscard]] size_t GetActiveDebrisCount() const;
    [[nodiscard]] size_t GetActiveDamageNumberCount() const;

    void Reset();
};

} // namespace Hela
