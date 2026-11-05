#pragma once

#include <vector>
#include <string>
#include <memory>
#include <array>
#include "../Math/HelaMath.h"
#include "../Renderer/Camera.h"
#include "../Renderer/SpellSystem.h"
#include "../AI/BehaviorTree.h"
#include "../AI/Navigation.h"

namespace Hela {

class ParticleSystem;
class AudioEngine;
class Model;
class CombatSystem;

enum class GuardianAIState {
    Dormant = 0,    // Idle at north gateway
    Alert,          // Player detected, roar / alert stance
    Chase,          // Running towards player
    MeleeWindup,    // Preparing heavy ground slam
    MeleeStrike,    // Slam impact!
    RangedCharge,   // Charging red plasma cannon
    RangedFire,     // Firing red plasma sphere
    Staggered,      // Hit reaction stagger
    Dying,          // Core overload shaking & exploding
    Dead            // Collapse / deactivated
};

struct GuardianPlasmaSphere {
    Vec3 Position{0.0f, 0.0f, 0.0f};
    Vec3 Velocity{0.0f, 0.0f, 0.0f};
    float Life = 0.0f;
    float MaxLife = 3.5f;
    bool Active = false;
};

class RogueGuardian {
private:
    Vec3 m_Position{0.0f, -0.45f, -9.5f}; // Starts near North Triumphal Gateway
    Vec3 m_Velocity{0.0f, 0.0f, 0.0f};
    float m_Yaw = 0.0f; // Facing South (+Z) towards central Altar
    float m_Scale = 1.35f; // Imposing 2.5m tall ancient war automaton

    GuardianAIState m_State = GuardianAIState::Dormant;
    float m_StateTimer = 0.0f;
    float m_StrideTimer = 0.0f;
    float m_Health = 2500.0f;
    float m_MaxHealth = 2500.0f;
    float m_GhostHealth = 2500.0f; // Smooth catch-up bar for Souls-like boss bar
    float m_HitFlashTimer = 0.0f;
    float m_AttackCooldown = 0.0f;
    float m_DyingOverloadTimer = 0.0f;
    float m_NextExplosionTimer = 0.0f;

    // Red Plasma Ranged Attack Projectiles
    static constexpr size_t MAX_GUARDIAN_PROJECTILES = 4;
    std::array<GuardianPlasmaSphere, MAX_GUARDIAN_PROJECTILES> m_PlasmaSpheres;

    // Meshes
    std::shared_ptr<Model> m_BodyMesh;
    std::shared_ptr<Model> m_BladeMesh;

    // Victory Banner State
    float m_VictoryBannerTimer = 0.0f;

    // Procedural weapon slam animation tilt
    float m_BladePitch = 0.0f;
    float m_BladeYOffset = 0.0f;
    bool m_Enabled = false; // Disabled by default - Peaceful exploration with zero enemies!

    // AI Perception & Navigation
    AIPerception m_Perception;
    PathFollower m_PathFollower;
    Blackboard m_Blackboard;
    bool m_UseNavMesh = true;
    float m_PathRecalculateTimer = 0.0f;

public:
    RogueGuardian();
    ~RogueGuardian() = default;

    bool Initialize();
    void Reset();
    void Awaken();

    void SetEnabled(bool enabled) {
        m_Enabled = enabled;
        if (!enabled) {
            m_State = GuardianAIState::Dead;
        } else if (m_State == GuardianAIState::Dead) {
            Reset();
        }
    }
    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled && m_State != GuardianAIState::Dead; }

    void Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                ParticleSystem* particles, AudioEngine* audio, const NavGrid* navGrid = nullptr);

    void TakeDamage(float damage, bool isCrit, SpellElement element,
                    const Vec3& hitPoint, const Vec3& hitDir,
                    CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio, Camera3D* camera);

    void Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera, bool isShadowPass);

    // Hitbox check for spell projectiles (Cylinder / Capsule Hitbox)
    bool CheckHit(const Vec3& segStart, const Vec3& segEnd, Vec3& outHitPoint, Vec3& outHitNormal, float& outDist) const;

    // Queries for Boss HUD
    [[nodiscard]] bool IsActive() const noexcept { return m_State != GuardianAIState::Dead; }
    [[nodiscard]] bool IsDying() const noexcept { return m_State == GuardianAIState::Dying; }
    [[nodiscard]] GuardianAIState GetState() const noexcept { return m_State; }
    [[nodiscard]] const char* GetStateName() const noexcept;
    [[nodiscard]] float GetHealth() const noexcept { return m_Health; }
    [[nodiscard]] float GetMaxHealth() const noexcept { return m_MaxHealth; }
    [[nodiscard]] float GetGhostHealth() const noexcept { return m_GhostHealth; }
    [[nodiscard]] const Vec3& GetPosition() const noexcept { return m_Position; }
    [[nodiscard]] float GetYaw() const noexcept { return m_Yaw; }
    [[nodiscard]] float GetVictoryTimer() const noexcept { return m_VictoryBannerTimer; }

    // AI Perception & Navigation Accessors
    [[nodiscard]] const AIPerception& GetPerception() const noexcept { return m_Perception; }
    [[nodiscard]] AIPerception& GetPerception() noexcept { return m_Perception; }
    [[nodiscard]] const PathFollower& GetPathFollower() const noexcept { return m_PathFollower; }
    [[nodiscard]] bool IsUsingNavMesh() const noexcept { return m_UseNavMesh; }
    void SetUseNavMesh(bool enable) noexcept { m_UseNavMesh = enable; }
};

} // namespace Hela
