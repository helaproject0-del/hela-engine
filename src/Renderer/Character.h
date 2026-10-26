#pragma once

#include <glad/glad.h>
#include <memory>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "SpellSystem.h"
#include "Model.h"
#include "Texture.h"

namespace Hela {

class AudioEngine;
class ParticleSystem;

enum class HeroAnimState {
    Idle,
    Walk,
    Sprint,
    Jump,
    Cast
};

enum class CharacterMeshMode {
    ArticulatedMoCapRig,
    PhotorealImportedMannequin
};

enum class MannequinMaterialType {
    WhiteArmor,
    DarkJoint,
    CyanGlow,
    CrimsonCape
};

// =============================================================================
// MoCap Bone Pose (Sampled Human Motion Capture Data)
// =============================================================================
struct MoCapPose {
    Vec3 RootOffset;       // Pelvis displacement (vertical bounce, lateral sway, forward push)
    Quat RootRot;          // Pelvis rotation (pitch, yaw, roll)
    Quat SpineRot;         // Lumbar spine compensation
    Quat ChestRot;         // Thoracic expansion & counter-twist
    Quat HeadRot;          // Head gaze & balance stabilization
    Quat LeftClavicle;     // Shoulder elevation/protraction
    Quat LeftArm;          // Upper arm (pitch, yaw, roll)
    Quat LeftForearm;      // Elbow flexion
    Quat LeftHand;         // Gauntlet wrist angle
    Quat RightClavicle;
    Quat RightArm;
    Quat RightForearm;
    Quat RightHand;
    Quat LeftHip;          // Thigh
    Quat LeftKnee;         // Knee flexion
    Quat LeftAnkle;        // Foot plantar/dorsiflexion & inversion
    Quat RightHip;
    Quat RightKnee;
    Quat RightAnkle;

    static MoCapPose Identity() noexcept;
    static MoCapPose Slerp(const MoCapPose& a, const MoCapPose& b, float t) noexcept;
};

// =============================================================================
// Analytical Two-Bone Inverse Kinematics (Law of Cosines)
// =============================================================================
struct TwoBoneIKResult {
    float HipPitch = 0.0f;   // radians
    float KneePitch = 0.0f;  // radians
    float FootPitch = 0.0f;  // radians
    bool Solved = false;
};

// =============================================================================
// Next-Gen Mannequin Character Model & MoCap Animation Engine
// =============================================================================
class CharacterModel {
private:
    // High-Fidelity Mannequin Procedural Primitive Buffers
    unsigned int m_CylinderVAO = 0;
    unsigned int m_CylinderVBO = 0;
    unsigned int m_CylinderVertexCount = 0;

    unsigned int m_SphereVAO = 0;
    unsigned int m_SphereVBO = 0;
    unsigned int m_SphereVertexCount = 0;

    unsigned int m_BoxVAO = 0;
    unsigned int m_BoxVBO = 0;
    unsigned int m_BoxVertexCount = 0;

    // Animation Timers & State Blending Weights
    float m_StrideTimer = 0.0f;
    float m_LastStridePhase = 0.0f;
    float m_IdleTimer = 0.0f;
    float m_WalkWeight = 0.0f;
    float m_SprintWeight = 0.0f;
    float m_JumpWeight = 0.0f;
    float m_CastWeight = 0.0f;
    float m_LandTimer = 0.0f;
    float m_TurnLeanAngle = 0.0f;
    bool m_WasGrounded = true;

    // Procedural Foot IK Elevation & Damping
    float m_LeftFootTargetY = -0.45f;
    float m_RightFootTargetY = -0.45f;
    float m_LeftFootIKOffset = 0.0f;
    float m_RightFootIKOffset = 0.0f;

    // Dynamic Royal Cape & Settings
    float m_CapeMidAngle = 0.0f;
    float m_CapeLowAngle = 0.0f;
    bool m_ShowCape = false;

    // Dedicated High-Fidelity PBR Armor Textures (Damascus Steel, Chainmail, Velvet)
    std::unique_ptr<Texture2D> m_TexWhiteArmor;
    std::unique_ptr<Texture2D> m_TexDarkJoint;
    std::unique_ptr<Texture2D> m_TexCyanGlow;
    std::unique_ptr<Texture2D> m_TexFlatNormal;
    std::unique_ptr<Texture2D> m_TexCapeVelvet;
    std::unique_ptr<Texture2D> m_TexArmorNormal;
    std::unique_ptr<Texture2D> m_TexJointNormal;
    std::unique_ptr<Texture2D> m_TexCapeNormal;

    // Active Spell Conduit & Recoil
    SpellElement m_ActiveElement = SpellElement::CyberArcane;
    float m_CastRecoil = 0.0f;

    // Settings & State
    bool m_EnableFootIK = true;
    HeroAnimState m_CurrentState = HeroAnimState::Idle;
    CharacterMeshMode m_MeshMode = CharacterMeshMode::ArticulatedMoCapRig;
    std::shared_ptr<Model> m_ImportedMannequin;
    float m_CharacterYaw = 180.0f; // Smooth movement heading yaw (180 = North / -Z)
    float m_TargetYaw = 180.0f;

    // Authentic High-Poly Unreal Engine 4 SK_Mannequin Anatomical Meshes
    std::shared_ptr<Model> m_MeshHead;
    std::shared_ptr<Model> m_MeshChest;
    std::shared_ptr<Model> m_MeshSpine;
    std::shared_ptr<Model> m_MeshPelvis;
    std::shared_ptr<Model> m_MeshUpperArmL;
    std::shared_ptr<Model> m_MeshLowerArmL;
    std::shared_ptr<Model> m_MeshHandL;
    std::shared_ptr<Model> m_MeshUpperArmR;
    std::shared_ptr<Model> m_MeshLowerArmR;
    std::shared_ptr<Model> m_MeshHandR;
    std::shared_ptr<Model> m_MeshThighL;
    std::shared_ptr<Model> m_MeshCalfL;
    std::shared_ptr<Model> m_MeshFootL;
    std::shared_ptr<Model> m_MeshThighR;
    std::shared_ptr<Model> m_MeshCalfR;
    std::shared_ptr<Model> m_MeshFootR;
    bool m_UseHighPolyMeshes = true;

    MoCapPose m_CurrentPose;

    void BuildMannequinMeshes();
    void BuildSmoothCylinderMesh();
    void BuildSmoothSphereMesh();
    void BuildBeveledBoxMesh();

    [[nodiscard]] float GetGroundElevation(float x, float z) const noexcept;
    [[nodiscard]] TwoBoneIKResult SolveTwoBoneIK(float hipY, float footY, float forwardZ, float L1, float L2) const noexcept;
    [[nodiscard]] static float SolveHipPitch(float zFoot, float kneeFlex, float L1 = 0.4255f, float L2 = 0.3970f) noexcept;

    // MoCap Keyframe Sampling Routines
    [[nodiscard]] MoCapPose SampleMoCapIdle(float time) const noexcept;
    [[nodiscard]] MoCapPose SampleMoCapWalk(float phase) const noexcept;
    [[nodiscard]] MoCapPose SampleMoCapSprint(float phase) const noexcept;
    [[nodiscard]] MoCapPose SampleMoCapJump(float airWeight) const noexcept;
    [[nodiscard]] MoCapPose SampleMoCapCast(float recoil, const Camera3D& camera) const noexcept;

    // Render Helpers for Anatomical Mannequin Body Parts
    void ApplyMaterial(MannequinMaterialType matType, int locMetallic, int locRoughness, int locAO, int locEmissive);
    void DrawLimb(const Mat4& transform, const Vec3& scale, int locModel,
                  int locMetallic, int locRoughness, int locAO, int locEmissive,
                  MannequinMaterialType matType, bool isSphere = false);
    void DrawBox(const Mat4& transform, const Vec3& scale, int locModel,
                 int locMetallic, int locRoughness, int locAO, int locEmissive,
                 MannequinMaterialType matType);
    void DrawMeshPart(const std::shared_ptr<Model>& model, const Mat4& transform,
                      int locModel, int locMetallic, int locRoughness, int locAO, int locEmissive,
                      MannequinMaterialType matType);

public:
    CharacterModel() = default;
    ~CharacterModel();

    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;

    bool Initialize();
    void Update(float deltaTime, const Camera3D& camera, float spellRecoil = 0.0f,
                SpellElement activeElement = SpellElement::CyberArcane,
                AudioEngine* audio = nullptr, ParticleSystem* particles = nullptr);
    void Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera);

    // Inspector Accessors
    [[nodiscard]] HeroAnimState GetCurrentState() const noexcept { return m_CurrentState; }
    [[nodiscard]] const char* GetStateName() const noexcept;
    [[nodiscard]] CharacterMeshMode GetMeshMode() const noexcept { return m_MeshMode; }
    void SetMeshMode(CharacterMeshMode mode) noexcept { m_MeshMode = mode; }
    [[nodiscard]] bool IsHighPolyMeshesEnabled() const noexcept { return m_UseHighPolyMeshes; }
    void SetHighPolyMeshesEnabled(bool enabled) noexcept { m_UseHighPolyMeshes = enabled; }
    [[nodiscard]] bool IsFootIKEnabled() const noexcept { return m_EnableFootIK; }
    void SetFootIKEnabled(bool enabled) noexcept { m_EnableFootIK = enabled; }
    [[nodiscard]] bool IsCapeEnabled() const noexcept { return m_ShowCape; }
    void SetCapeEnabled(bool enabled) noexcept { m_ShowCape = enabled; }
    [[nodiscard]] float GetWalkWeight() const noexcept { return m_WalkWeight; }
    [[nodiscard]] float GetSprintWeight() const noexcept { return m_SprintWeight; }
    [[nodiscard]] float GetCastWeight() const noexcept { return m_CastWeight; }
    [[nodiscard]] float GetLeftFootIKOffset() const noexcept { return m_LeftFootIKOffset; }
    [[nodiscard]] float GetRightFootIKOffset() const noexcept { return m_RightFootIKOffset; }
};

} // namespace Hela
