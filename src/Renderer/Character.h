#pragma once

#include <glad/glad.h>
#include <memory>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "SpellSystem.h"

namespace Hela {

enum class HeroAnimState {
    Idle,
    Walk,
    Sprint,
    Jump,
    Cast
};

struct TwoBoneIKResult {
    float HipPitch = 0.0f;   // radians
    float KneePitch = 0.0f;  // radians
    float FootPitch = 0.0f;  // radians
    bool Solved = false;
};

class CharacterModel {
private:
    unsigned int m_CubeVAO = 0;
    unsigned int m_CubeVBO = 0;

    // Animation Timers & State Blending Weights
    float m_StrideTimer = 0.0f;
    float m_IdleTimer = 0.0f;
    float m_WalkWeight = 0.0f;
    float m_SprintWeight = 0.0f;
    float m_JumpWeight = 0.0f;
    float m_CastWeight = 0.0f;

    // Procedural Foot IK Elevation & Damping
    float m_LeftFootTargetY = -0.45f;
    float m_RightFootTargetY = -0.45f;
    float m_LeftFootIKOffset = 0.0f;
    float m_RightFootIKOffset = 0.0f;

    // Cape Multi-Segment Dynamic Physics Lag
    float m_CapeMidAngle = 0.0f;
    float m_CapeLowAngle = 0.0f;

    // Active Spell Conduit & Recoil
    SpellElement m_ActiveElement = SpellElement::CyberArcane;
    float m_CastRecoil = 0.0f;

    // Settings & State
    bool m_EnableFootIK = true;
    HeroAnimState m_CurrentState = HeroAnimState::Idle;

    void BuildMesh();
    [[nodiscard]] float GetGroundElevation(float x, float z) const noexcept;
    [[nodiscard]] TwoBoneIKResult SolveTwoBoneIK(float hipY, float footY, float forwardZ, float L1, float L2) const noexcept;

public:
    CharacterModel() = default;
    ~CharacterModel();

    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;

    bool Initialize();
    void Update(float deltaTime, const Camera3D& camera, float spellRecoil = 0.0f, SpellElement activeElement = SpellElement::CyberArcane);
    void Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera);

    // Inspector Accessors
    [[nodiscard]] HeroAnimState GetCurrentState() const noexcept { return m_CurrentState; }
    [[nodiscard]] const char* GetStateName() const noexcept;
    [[nodiscard]] bool IsFootIKEnabled() const noexcept { return m_EnableFootIK; }
    void SetFootIKEnabled(bool enabled) noexcept { m_EnableFootIK = enabled; }
    [[nodiscard]] float GetWalkWeight() const noexcept { return m_WalkWeight; }
    [[nodiscard]] float GetSprintWeight() const noexcept { return m_SprintWeight; }
    [[nodiscard]] float GetCastWeight() const noexcept { return m_CastWeight; }
    [[nodiscard]] float GetLeftFootIKOffset() const noexcept { return m_LeftFootIKOffset; }
    [[nodiscard]] float GetRightFootIKOffset() const noexcept { return m_RightFootIKOffset; }
};

} // namespace Hela
