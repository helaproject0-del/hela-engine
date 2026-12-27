#pragma once

#include "../Math/HelaMath.h"

namespace Hela {

class PhysicsEngine;

enum class TraversalMode {
    None = 0,
    VaultOver,
    LowMantle,
    HighClimb
};

struct TraversalConfig {
    bool AutoAvoidObstacles = true;
    bool AutoClimbLedges    = false; // Climb/vault requires Space by default
    bool EnableWallBrace    = true;
    float AvoidanceLookAhead = 1.25f;
    float MaxClimbHeight     = 2.30f;
    float MaxVaultDepth      = 1.15f;
    float MinClimbHeight     = 0.42f;
};

struct SteeringResult {
    bool AvoidActive = false;
    bool WallBraceActive = false;
    bool WallBrushActive = false;

    Vec3 SteeredDir = {0.0f, 0.0f, -1.0f};
    float SteeredSpeed = 0.0f;
    float SteeredYawRad = 0.0f;
    float LookYawRad = 0.0f;

    // TLOU2 smooth wall brace / near-wall hand brush IK targets
    float BraceWeight = 0.0f; // [0..1]
    Vec3 BraceLeftHandWorld  = {0.0f, 0.0f, 0.0f};
    Vec3 BraceRightHandWorld = {0.0f, 0.0f, 0.0f};
    Vec3 BraceSurfaceNormal  = {0.0f, 0.0f, 1.0f};
    float BraceLeftHandWeight  = 0.0f;
    float BraceRightHandWeight = 0.0f;
    float BraceSideSign = 0.0f; // -1 left brush, +1 right brush, 0 frontal brace
};

struct TraversalRenderState {
    TraversalMode Mode = TraversalMode::None;
    float Phase = 0.0f;       // Normalized [0..1]
    float BlendWeight = 0.0f; // Overall climb/vault pose weight [0..1]
    float LedgeHeight = 0.0f;
    float ApproachYawRad = 0.0f;
    float LeadSide = 1.0f;    // +1 left lead, -1 right lead (alternates naturally)

    Vec3 LeftHandWorld  = {0.0f, 0.0f, 0.0f};
    Vec3 RightHandWorld = {0.0f, 0.0f, 0.0f};
    Vec3 HandSurfaceNormal = {0.0f, 1.0f, 0.0f};
    float LeftHandIKWeight  = 0.0f;
    float RightHandIKWeight = 0.0f;
    Vec3 LeftFootWorld;
    Vec3 RightFootWorld;
    float LeftFootIKWeight = 0.0f;
    float RightFootIKWeight = 0.0f;

    // Exact vaulted/climbed obstacle geometry for world-space leg-clearance IK
    Vec3 ObstacleFrontPoint   = {0.0f, 0.0f, 0.0f};
    Vec3 ObstacleWallNormalXZ = {0.0f, 0.0f, 1.0f};
    float ObstacleTopY        = 0.0f;
    float ObstacleDepth       = 0.0f;

    // AAA Pose warping target for climb/vault animations
    Vec3 WarpTargetPos = {0.0f, 0.0f, 0.0f};
    Vec3 WarpTargetDir = {0.0f, 0.0f, -1.0f};
    float WarpWeight = 0.0f;
    bool WarpEnabled = false;

    bool TriggerHandPlantSFX = false;
    bool TriggerStepOutSFX   = false;
};

// Geometric scanner & state machine for proactive obstacle avoidance,
// TLOU2 wall brace/brush, and Space-triggered two-handed vaulting/climbing.
class TraversalController {
public:
    void Reset() noexcept;

    // Evaluates proactive whisker avoidance, parallel wall-brush, and frontal TLOU2 wall brace.
    [[nodiscard]] SteeringResult EvaluateAvoidanceAndBrace(
        float dt,
        const Vec3& feetPos,
        float currentYawRad,
        const Vec3& desiredDirXZ,
        float desiredSpeed,
        float desiredYawRad,
        const TraversalConfig& cfg,
        PhysicsEngine* physics);

    // Scans for a climbable/vaultable obstacle when triggerRequested (Space pressed or early air buffer).
    bool TryStartTraversal(
        const Vec3& feetPos,
        float currentYawRad,
        const Vec3& inputDirXZ,
        float desiredSpeed,
        bool isGrounded,
        bool triggerRequested,
        const TraversalConfig& cfg,
        PhysicsEngine* physics,
        float modelScale = 1.0f);

    // Advances an active climb/vault along a C2 trajectory; returns false once finished or aborted.
    bool StepActiveTraversal(
        float dt,
        PhysicsEngine* physics,
        Vec3& outFeetPos,
        Vec3& outApproxVel,
        float& outYawRad,
        TraversalRenderState& outState);

    void UpdateCooldown(float dt) noexcept;

    [[nodiscard]] bool IsTraversing() const noexcept { return m_Mode != TraversalMode::None; }
    [[nodiscard]] TraversalMode GetMode() const noexcept { return m_Mode; }
    [[nodiscard]] const TraversalRenderState& GetRenderState() const noexcept { return m_RenderState; }
    [[nodiscard]] const SteeringResult& GetLastSteering() const noexcept { return m_LastSteering; }
    [[nodiscard]] float GetJumpBufferRemaining() const noexcept { return m_JumpBufferTimer; }
    void NotifyJumpPressed() noexcept { m_JumpBufferTimer = 0.28f; }
    void ClearJumpBuffer() noexcept { m_JumpBufferTimer = 0.0f; }

private:
    struct LedgeCandidate {
        bool Valid = false;
        TraversalMode Mode = TraversalMode::None;
        float LedgeHeight = 0.0f;
        float Depth = 0.0f;
        Vec3 FrontWallPoint;
        Vec3 WallNormalXZ;     // Points outward from obstacle toward player
        Vec3 LedgeTopPoint;
        Vec3 SurfaceNormal;
        Vec3 LeftHandTarget;
        Vec3 RightHandTarget;
        Vec3 LeftFootTarget;
        Vec3 RightFootTarget;
        Vec3 LandingFeetPos;
        float ApproachYawRad = 0.0f;
    };

    LedgeCandidate ScanClimbableLedge(
        const Vec3& feetPos,
        float currentYawRad,
        const Vec3& probeDirXZ,
        const TraversalConfig& cfg,
        PhysicsEngine* physics,
        float modelScale) const;

    // Avoidance hysteresis state
    int m_CommittedAvoidSide = 0; // -1 left, +1 right, 0 none
    float m_CommitTimer = 0.0f;
    float m_ClearTimer  = 0.0f;
    Vec3 m_SmoothedSteerDir = {0.0f, 0.0f, -1.0f};
    bool m_HasSmoothedSteer = false;

    // TLOU2 wall brace state
    float m_SmoothedBraceWeight = 0.0f;
    float m_SmoothedLeftBraceW  = 0.0f;
    float m_SmoothedRightBraceW = 0.0f;
    Vec3 m_CachedBraceNormal = {0.0f, 0.0f, 1.0f};
    Vec3 m_CachedBraceLeft   = {0.0f, 0.0f, 0.0f};
    Vec3 m_CachedBraceRight  = {0.0f, 0.0f, 0.0f};
    float m_CachedSideSign   = 0.0f;
    float m_BraceHoldTimer   = 0.0f;

    SteeringResult m_LastSteering;

    // Active traversal execution state
    TraversalMode m_Mode = TraversalMode::None;
    LedgeCandidate m_ActiveLedge;
    Vec3 m_StartFeetPos = {0.0f, 0.0f, 0.0f};
    Vec3 m_ApexFeetPos  = {0.0f, 0.0f, 0.0f};
    Vec3 m_PrevFeetPos  = {0.0f, 0.0f, 0.0f};
    float m_StartYawRad = 0.0f;
    float m_Elapsed     = 0.0f;
    float m_Duration    = 0.65f;
    float m_ModelScale  = 1.0f;
    float m_ExitSpeed   = 0.0f;
    float m_Cooldown    = 0.0f;
    float m_JumpBufferTimer = 0.0f;
    float m_LeadSide    = 1.0f;
    bool m_FiredPlantSFX = false;
    bool m_FiredStepSFX  = false;
    TraversalRenderState m_RenderState;
};

} // namespace Hela
