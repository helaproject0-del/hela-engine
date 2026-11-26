#pragma once

#include <glad/glad.h>
#include <limits>
#include <memory>
#include <string>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "SpellSystem.h"
#include "Model.h"
#include "Texture.h"
#include "../Gameplay/CharacterProfile.h"
#include "../Animation/HumanoidIK.h"
#include "../Animation/AnimationSystem.h"

namespace Hela {

class AudioEngine;
class ParticleSystem;
class MotionMatchingController;
class PhysicsEngine;

enum class HeroAnimState {
    Idle,
    Walk,
    Sprint,
    RunToStop,
    Pivot,
    JumpStart,
    JumpLoop,
    JumpLand,
    HardLand,
    Roll,
    AttackA,
    AttackB,
    AttackC,
    Block,
    Dance,
    Cast,
    Reload,
    HitReaction
};

enum class CharacterMeshMode {
    ArticulatedMoCapRig,
    PhotorealImportedMannequin,
    CustomPlayerModel
};

enum class MannequinMaterialType {
    WhiteArmor,
    DarkJoint,
    CyanGlow,
    CrimsonCape
};

enum class CharacterPartPrimitive : uint8_t {
    Box = 0,
    Cylinder = 1,
    Sphere = 2,
    ModelAsset = 3
};

// Lightweight backend-agnostic render submission captured cleanly for DirectX 12 RHI
struct CharacterRenderPart {
    CharacterPartPrimitive Primitive = CharacterPartPrimitive::Box;
    Mat4 WorldTransform = Mat4::Identity();
    Model* MeshModel = nullptr;
    Texture2D* AlbedoTex = nullptr;
    Texture2D* NormalTex = nullptr;
    Texture2D* ArmTex = nullptr;
    Vec3 BaseColor = {1.0f, 1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    bool UseSkinning = false;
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
    bool m_PrevMotoricaLeftPlanted = false;
    bool m_PrevMotoricaRightPlanted = false;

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
    std::shared_ptr<Model> m_CustomPlayerModel;
    std::string m_CustomPlayerModelPath;
    size_t m_CustomAnimationIndex = 0;
    size_t m_CustomIdleAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomWalkAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomSprintAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomJogAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomJumpAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomJumpStartAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomJumpLoopAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomJumpLandAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomRollAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomAttackAAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomAttackBAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomAttackCAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomBlockAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomDanceAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomTurnLeftAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomTurnRightAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomStrafeLeftAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomStrafeRightAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomCastAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomReloadAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomRunToStopAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomHardLandAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomWalkBwdAnimationIndex = std::numeric_limits<size_t>::max();
    size_t m_CustomActiveAnimationIndex = std::numeric_limits<size_t>::max();
    bool m_CustomAutoLocomotion = true;
    double m_CustomAnimationTime = 0.0;
    double m_CustomLastAnimationSample = -1.0;
    float m_AnimTransitionTimer = 1.0f;
    float m_AnimTransitionDuration = 0.22f; // 220ms smooth ease-in/ease-out crossfade
    float m_JumpTakeoffTimer = 0.0f;
    float m_LandAnimTimer = 0.0f;
    float m_HardLandTimer = 0.0f;
    float m_RunToStopTimer = 0.0f;
    float m_PivotTimer = 0.0f;
    float m_ReloadTimer = 0.0f;
    float m_ReloadDuration = 1.65f;
    float m_HitReactionTimer = 0.0f;
    float m_HitReactionPitch = 0.0f;
    float m_HitReactionRoll = 0.0f;
    float m_RecoilSpringPos = 0.0f;
    float m_RecoilSpringVel = 0.0f;
    float m_RootYawLock = 0.0f;
    bool m_TurnStepActive = false;
    bool m_WasMovingPrev = false;
    float m_PrevSpeedForStop = 0.0f;
    Vec3 m_PrevMoveDirForPivot{0.0f, 0.0f, 1.0f};
    float m_AirborneDuration = 0.0f;
    float m_LastLandIntensity = 0.65f;
    HeroAnimState m_PrevStateForInertializer = HeroAnimState::Idle;
    float m_LocomotionPhase = 0.0f;
    HumanoidBoneMap m_BoneMap;
    AnimPoseInertializer m_Inertializer;
    HumanoidFootIKSolver m_FootIKSolver;
    BlendSpace2D m_LocomotionBlendSpace;
    float m_RollTimer = 0.0f;
    float m_AttackTimer = 0.0f;
    int m_ComboStep = 0;
    float m_ComboResetTimer = 0.0f;
    bool m_IsBlocking = false;
    bool m_IsDancing = false;
    AnimPose m_CurrentBlendedPose;
    AnimPose m_PrevClipPose;
    AnimPose m_TargetClipPose;
    float m_CustomModelScale = 1.0f;
    float m_CharacterYaw = 180.0f; // Smooth movement heading yaw (180 = North / -Z)
    float m_TargetYaw = 180.0f;
    float m_MotoricaYawRad = 0.0f;
    bool m_HasActiveMotoricaYaw = false;
    bool m_UseMotionMatching = true;
    // True when an .emm model is active but Motorica/Motion Matching data is unavailable.
    // Rendering then falls back to the procedural MoCap rig instead of leaving a bind-pose mannequin.
    bool m_EMMFallbackActive = false;
    Vec3 m_EditPreviewPosition = {0.0f, 0.0f, 0.0f};

    // Authentic High-Poly Stylized Anatomical Meshes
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

    // Authentic Ballistic Weapon 3D Models & Sockets
    std::shared_ptr<Model> m_WeaponAR7;
    std::shared_ptr<Model> m_WeaponSG12;
    std::shared_ptr<Model> m_WeaponPistol;
    std::shared_ptr<Model> m_WeaponSniper;

    // Data-Driven Loaded Weapons
    struct LoadedWeapon {
        CharacterWeaponDef Def;
        std::shared_ptr<Model> ModelAsset;
    };
    std::vector<LoadedWeapon> m_LoadedWeapons;
    std::vector<bool> m_WeaponLoadAttempted;
    CharacterProfile m_Profile;
    std::vector<CharacterRenderPart>* m_CaptureList = nullptr;
    MannequinMaterialType m_CapturedMaterial = MannequinMaterialType::WhiteArmor;

    int m_EquippedWeaponIndex = 0; // 0 = AR-7, 1 = SG-12, 2 = M9 Pistol, 3 = 7.62 Sniper
    bool m_WeaponVisible = true;
    float m_GunFireRecoilTimer = 0.0f;
    Mat4 m_LastRightHandTransform = Mat4::Identity();
    Vec3 m_LastMuzzlePosition = {0.0f, 0.0f, 0.0f};

    // Cached FBX Upper-Body Arm Nodes for Layered Tactical Aiming
    int m_NodeUpperArmR = -1;
    int m_NodeLowerArmR = -1;
    int m_NodeHandR     = -1;
    int m_NodeUpperArmL = -1;
    int m_NodeLowerArmL = -1;
    int m_NodeHandL     = -1;
    int m_NodeClavicleR = -1;
    int m_NodeClavicleL = -1;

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
    [[nodiscard]] MoCapPose SampleMoCapJump(float airWeight, float velY = 0.0f, float airTime = 0.0f) const noexcept;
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
    void RenderEquippedWeapon(unsigned int shaderProgram, int locModel,
                              int locMetallic, int locRoughness, int locAO, int locEmissive,
                              int locUseTriplanar, const Camera3D& camera);
    void EnsureEquippedWeaponLoaded();
    void ConfigurePlayerAnimationSet();
    [[nodiscard]] Mat4 ComputeWeaponMountTransform(const Camera3D& camera, Vec3& outForegripWorld) const noexcept;

public:
    CharacterModel() = default;
    ~CharacterModel();

    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;

    bool Initialize(bool loadDefaultProfile = true);
    void Update(float deltaTime, const Camera3D& camera, float spellRecoil = 0.0f,
                SpellElement activeElement = SpellElement::CyberArcane,
                AudioEngine* audio = nullptr, ParticleSystem* particles = nullptr,
                MotionMatchingController* motionMatching = nullptr,
                PhysicsEngine* physics = nullptr);
    void Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera);
    void CollectD3D12RenderParts(const Camera3D& camera, bool isShadowPass,
                                 std::vector<CharacterRenderPart>& outParts);

    // Motion Matching Integration
    [[nodiscard]] bool IsMotionMatchingActive() const noexcept { return m_UseMotionMatching; }
    void SetUseMotionMatching(bool useMM) noexcept { m_UseMotionMatching = useMM; }
    void SetEditPreviewPosition(const Vec3& pos) noexcept { m_EditPreviewPosition = pos; }
    [[nodiscard]] const Vec3& GetEditPreviewPosition() const noexcept { return m_EditPreviewPosition; }

    // Locomotion & Agility Action Controls
    void TriggerJump() noexcept;
    void TriggerRoll() noexcept {}
    void TriggerAttack() noexcept {}
    void SetBlocking(bool /*blocking*/) noexcept { m_IsBlocking = false; }
    [[nodiscard]] bool IsBlocking() const noexcept { return false; }
    void ToggleDance() noexcept { m_IsDancing = !m_IsDancing; }
    [[nodiscard]] bool IsRolling() const noexcept { return false; }
    [[nodiscard]] bool IsAttacking() const noexcept { return false; }
    [[nodiscard]] int GetComboStep() const noexcept { return 0; }

    // Inspector Accessors
    [[nodiscard]] HeroAnimState GetCurrentState() const noexcept { return m_CurrentState; }
    [[nodiscard]] const char* GetStateName() const noexcept;
    [[nodiscard]] float GetCharacterYaw() const noexcept { return m_CharacterYaw; }
    [[nodiscard]] CharacterMeshMode GetMeshMode() const noexcept { return m_MeshMode; }
    void SetMeshMode(CharacterMeshMode mode) noexcept { m_MeshMode = mode; }
    bool SetPlayerModel(const std::string& filepath);
    [[nodiscard]] const std::string& GetPlayerModelPath() const noexcept { return m_CustomPlayerModelPath; }
    [[nodiscard]] Model* GetPlayerModel() const noexcept { return m_CustomPlayerModel.get(); }
    [[nodiscard]] size_t GetPlayerAnimationIndex() const noexcept { return m_CustomAnimationIndex; }
    void SetPlayerAnimationIndex(size_t index) noexcept;
    [[nodiscard]] bool IsAutoPlayerAnimationEnabled() const noexcept { return m_CustomAutoLocomotion; }
    void SetAutoPlayerAnimationEnabled(bool enabled) noexcept { m_CustomAutoLocomotion = enabled; }
    [[nodiscard]] float GetPlayerModelScale() const noexcept { return m_CustomModelScale; }
    // Exact world-space scale applied by ComputeCustomModelWorldTransform() (includes 1.80/height fitScale for VRM).
    [[nodiscard]] float GetPlayerFitScale() const noexcept {
        if (!m_CustomPlayerModel || !m_CustomPlayerModel->IsLoaded() || m_CustomPlayerModel->IsEMMModel()) {
            return m_CustomModelScale;
        }
        const AABB& bounds = m_CustomPlayerModel->GetBounds();
        const float height = std::max(0.01f, bounds.max.y - bounds.min.y);
        return (1.80f / height) * m_CustomModelScale;
    }
    // Exact ratio of rendered world leg length to Motorica raw skeleton leg length (1:1 root-motion matching).
    [[nodiscard]] float GetPlayerStrideScale(float motoricaLegLength = 0.86f) const noexcept {
        if (m_CustomPlayerModel && m_CustomPlayerModel->IsVRMModel()) {
            const float vrmLeg = m_CustomPlayerModel->GetVrmLegLength();
            if (vrmLeg > 0.10f && motoricaLegLength > 0.10f) {
                return std::clamp((vrmLeg * GetPlayerFitScale()) / motoricaLegLength, 0.45f, 2.0f);
            }
            const float h = m_CustomPlayerModel->GetVrmHipsBindHeight();
            if (h > 0.05f) return std::clamp((h * GetPlayerFitScale()) / 0.94f, 0.45f, 2.0f);
        }
        return m_CustomModelScale;
    }
    void SetPlayerModelScale(float scale) noexcept;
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

    // Data-Driven Character Profile
    bool LoadProfile(const std::string& filepath);
    bool ApplyProfile(const CharacterProfile& profile);
    [[nodiscard]] const CharacterProfile& GetProfile() const noexcept { return m_Profile; }
    [[nodiscard]] CharacterProfile& GetProfile() noexcept { return m_Profile; }
    [[nodiscard]] const std::vector<LoadedWeapon>& GetLoadedWeapons() const noexcept { return m_LoadedWeapons; }

    // Weapon Inventory & Ballistic Sockets
    void SetEquippedWeaponIndex(int index) noexcept {
        int maxIdx = m_LoadedWeapons.empty() ? 3 : std::max(0, static_cast<int>(m_LoadedWeapons.size()) - 1);
        m_EquippedWeaponIndex = std::clamp(index, 0, maxIdx);
    }
    [[nodiscard]] int GetEquippedWeaponIndex() const noexcept { return m_EquippedWeaponIndex; }
    void CycleWeapon(int dir = 1) noexcept {
        int total = m_LoadedWeapons.empty() ? 4 : static_cast<int>(m_LoadedWeapons.size());
        if (total > 0) {
            m_EquippedWeaponIndex = (m_EquippedWeaponIndex + dir + total) % total;
        }
    }
    [[nodiscard]] bool IsWeaponVisible() const noexcept { return m_WeaponVisible; }
    void SetWeaponVisible(bool visible) noexcept { m_WeaponVisible = visible; }
    [[nodiscard]] Mat4 GetRightHandTransform() const noexcept { return m_LastRightHandTransform; }
    [[nodiscard]] Vec3 GetMuzzlePosition() const noexcept { return m_LastMuzzlePosition; }
    void TriggerGunFire(float recoil = 0.40f) noexcept {
        m_GunFireRecoilTimer = recoil;
        m_RecoilSpringVel += recoil * 0.85f;
    }
    [[nodiscard]] float GetGunFireRecoil() const noexcept { return m_GunFireRecoilTimer; }
    void TriggerReload() noexcept;
    void TriggerHitReaction(const Vec3& hitDirWorld, float impulseStrength = 1.0f) noexcept;
    [[nodiscard]] bool IsReloading() const noexcept { return m_ReloadTimer > 0.0f; }
    [[nodiscard]] bool IsTurningInPlace() const noexcept { return m_TurnStepActive || std::abs(m_RootYawLock) > 15.0f; }
    [[nodiscard]] float GetRootYawLock() const noexcept { return m_RootYawLock; }
    [[nodiscard]] const HumanoidBoneMap& GetBoneMap() const noexcept { return m_BoneMap; }
    [[nodiscard]] const BlendSpace2D& GetLocomotionBlendSpace() const noexcept { return m_LocomotionBlendSpace; }
    [[nodiscard]] Mat4 ComputeCustomModelWorldTransform(const Vec3& worldPos) const noexcept;
};

} // namespace Hela
