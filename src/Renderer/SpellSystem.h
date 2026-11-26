#pragma once

#include <vector>
#include <array>
#include <string>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "ParticleSystem.h"

namespace Hela {

class AudioEngine;
class Renderer3D;
class Scene;
class CombatSystem;

enum class SpellElement {
    CyberArcane = 0, // Electric Cyan & Pure White
    SolarGold,       // Radiant Sun Gold & Amber
    VoidCrimson,     // Dark Neon Red & Magenta
    EmeraldPulse     // Toxic / Healing Emerald Green
};

struct SpellProjectile {
    Vec3 Position{0.0f, 0.0f, 0.0f};
    Vec3 PrevPosition{0.0f, 0.0f, 0.0f};
    Vec3 Velocity{0.0f, 0.0f, 0.0f};
    Vec4 Color{0.15f, 0.92f, 1.0f, 1.0f};
    SpellElement Element = SpellElement::CyberArcane;
    float Radius = 0.22f;
    float Life = 0.0f;
    float MaxLife = 3.5f;
    bool Active = false;
    float TrailTimer = 0.0f;
    float LightIntensity = 3.8f;
};

struct ImpactFlash {
    Vec3 Position{0.0f, 0.0f, 0.0f};
    Vec3 Color{1.0f, 0.9f, 0.8f};
    float Intensity = 0.0f;
    float Life = 0.0f;
    float MaxLife = 0.25f;
    bool Active = false;
};

class SpellSystem {
private:
    static constexpr size_t MAX_PROJECTILES = 16;
    static constexpr size_t MAX_FLASHES = 4;

    std::array<SpellProjectile, MAX_PROJECTILES> m_Projectiles;
    std::array<ImpactFlash, MAX_FLASHES> m_Flashes;
    size_t m_NextFlashIndex = 0;

    // Current Spell Attributes
    SpellElement m_CurrentElement = SpellElement::CyberArcane;
    float m_ProjectileSpeed = 34.0f; // m/s
    float m_CooldownTimer = 0.0f;
    float m_CooldownDuration = 0.16f; // rapid burst cadence

    // Arcane Mana / Energy System
    float m_MaxMana = 100.0f;
    float m_CurrentMana = 100.0f;
    float m_ManaRechargeRate = 45.0f; // mana/sec
    float m_ManaCostPerShot = 10.0f;

    // Visual billboard rendering for plasma cores
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_ShaderProgram = 0;
    int m_LocView = -1;
    int m_LocProjection = -1;

    // Screen Shake / Recoil kick
    float m_RecoilIntensity = 0.0f;

    bool CheckSegmentCollision(const Vec3& start, const Vec3& end, Vec3& outHitPoint, Vec3& outHitNormal, int& outHitBrazier, bool& outHitRelic, uint32_t& outHitEntityID, const Renderer3D& renderer, const Scene* scene = nullptr);

public:
    SpellSystem() = default;
    ~SpellSystem();

    SpellSystem(const SpellSystem&) = delete;
    SpellSystem& operator=(const SpellSystem&) = delete;

    bool Initialize();
    void Update(float deltaTime, Renderer3D& renderer, ParticleSystem* particles = nullptr, AudioEngine* audio = nullptr, Scene* scene = nullptr, CombatSystem* combat = nullptr, Camera3D* camera = nullptr);
    void Render(const Camera3D& camera, const Mat4& view, const Mat4& projection);

    // Cast / Fire logic
    bool Cast(const Vec3& origin, const Vec3& direction, AudioEngine* audio = nullptr);

    // Dynamic Lights Query (Populates PointLights 5..7 for real-time scene illumination)
    void GetActiveDynamicLights(Vec3 outPositions[3], Vec3 outColors[3], float outIntensities[3], float outRadii[3], int& count) const;

    [[nodiscard]] const std::array<SpellProjectile, MAX_PROJECTILES>& GetProjectiles() const noexcept { return m_Projectiles; }
    [[nodiscard]] const std::array<ImpactFlash, MAX_FLASHES>& GetFlashes() const noexcept { return m_Flashes; }

    // Configuration & Inspector Accessors
    void SetElement(SpellElement element) noexcept { m_CurrentElement = element; }
    [[nodiscard]] SpellElement GetElement() const noexcept { return m_CurrentElement; }

    void SetProjectileSpeed(float speed) noexcept { m_ProjectileSpeed = speed; }
    [[nodiscard]] float GetProjectileSpeed() const noexcept { return m_ProjectileSpeed; }

    [[nodiscard]] float GetManaPercent() const noexcept { return m_CurrentMana / m_MaxMana; }
    [[nodiscard]] float GetRecoilIntensity() const noexcept { return m_RecoilIntensity; }
    [[nodiscard]] Vec4 GetElementColor(SpellElement elem) const;
    [[nodiscard]] const char* GetElementName(SpellElement elem) const;

    void ClearAllProjectiles();
};

} // namespace Hela
