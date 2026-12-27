#pragma once

#include <vector>
#include <string>
#include <memory>
#include <map>
#include <cmath>
#include <algorithm>
#include "../Math/HelaMath.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Model.h"
#include "../Renderer/Texture.h"
#include "../AI/Navigation.h"

namespace Hela {

class CombatSystem;
class ParticleSystem;
class AudioEngine;
class Terrain;

// =============================================================================
// Post-Apocalyptic Survival: Infected Archetypes & AI States
// =============================================================================
enum class InfectedType {
    Feral,      // Fast, agile, partial eyesight (90-deg vision cone), swarms in packs
    Stalker,    // Blind, echolocation (acoustic hearing only), instant kill if grabbed without Blade
    Behemoth,   // Heavy armored tank, throws toxic spore clusters, weak to fire/Molotovs

    // Aliases for backwards compatibility
    Runner  = Feral,
    Clicker = Stalker,
    Bloater = Behemoth
};

enum class InfectedAIState {
    DormantHunched,
    PatrolSearching,
    InvestigatingSound,
    AlertedScreaming,
    SprintChasing,
    GrapplingPlayer,
    Staggered,
    Dead
};

struct InfectedEntity {
    std::string Name;
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Velocity = {0.0f, 0.0f, 0.0f};
    Vec3 MoveTarget = {0.0f, 0.0f, 0.0f};
    Vec3 LastSoundPos = {0.0f, 0.0f, 0.0f};
    float Yaw = 0.0f;
    float Pitch = 0.0f;

    InfectedType Type = InfectedType::Runner;
    InfectedAIState State = InfectedAIState::PatrolSearching;

    float Health = 100.0f;
    float MaxHealth = 100.0f;
    bool Alive = true;

    // Stealth & Acoustic Senses
    float AwarenessMeter = 0.0f;    // 0.0 to 1.0 (white -> yellow -> red alert)
    float SoundInvestigateTimer = 0.0f;
    float StrideTimer = 0.0f;
    float AttackCooldown = 0.0f;
    float ClickChitterTimer = 0.0f;
    float HitFlashTimer = 0.0f;
    float StaggerTimer = 0.0f;
    float BurningTimer = 0.0f;

    // Movement & Wander Timing
    float WanderTimer = 0.0f;
    float WanderAngle = 0.0f;
};

// =============================================================================
// Echo Companion AI ("The Companion")
// =============================================================================
struct CompanionEntity {
    std::string Name = "ECHO";
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Velocity = {0.0f, 0.0f, 0.0f};
    float Yaw = 0.0f;
    float StrideTimer = 0.0f;
    bool IsCrouching = false;

    float BarkTimer = 0.0f;
    std::string ActiveBark = "";
    float BrickThrowCooldown = 0.0f;
    int TargetInfectedIdx = -1;
};

// =============================================================================
// Scavengeable Survival Supplies & Backpack Inventory
// =============================================================================
enum class ScavengeType {
    Alcohol,        // Bottles of rubbing alcohol
    Rag,            // Sterile cloth / rags
    Blade,          // Scissors / box cutter blades
    Binding,        // Duct tape / leather strapping
    Sugar,          // Fertilizer / sugar
    ExplosivePowder,// Gunpowder / sulfur
    RevolverAmmo,   // 6 rounds
    ShotgunShells,  // 4 shells
    Shiv,           // Pre-crafted shiv
    Brick,          // Distraction weapon / blunt object
    Bottle          // Distraction glass bottle
};

struct ScavengePickup {
    Vec3 Position;
    ScavengeType Type;
    int Amount = 1;
    bool Active = true;
    float BobPhase = 0.0f;
    std::string Label;
};

enum class CraftableItem {
    HealthKit,      // 1 Rag + 1 Alcohol -> Restores 60 HP
    Shiv,           // 1 Blade + 1 Binding -> Clicker silent takedown & locked doors
    Molotov,        // 1 Rag + 1 Alcohol + 1 Bottle -> Incendiary fire burst
    NailBomb,       // 1 Blade + 1 Explosive + 1 Sugar -> Proximity shrapnel trap
    UpgradedMelee   // 1 Melee Weapon + 1 Blade + 1 Binding -> Instant 1-hit kill for 3 strikes
};

enum class MeleeWeaponType {
    BareFists,
    WoodenPlank2x4,
    LeadPipe,
    UpgradedSpikedPlank
};

struct BackpackInventory {
    // Raw Crafting Ingredients (Max 6 each)
    int Alcohol = 2;
    int Rags = 3;
    int Blades = 1;
    int Bindings = 2;
    int Sugar = 1;
    int Explosives = 1;

    // Finished Crafted Items
    int HealthKits = 1;
    int Shivs = 1;
    int Molotovs = 1;
    int NailBombs = 0;
    int BricksOrBottles = 1; // 1 held throwable

    // Ammo Reserves
    int RevolverAmmo = 12;
    int ShotgunAmmo = 6;
    int HuntingRifleAmmo = 4;

    // Melee Weapon
    MeleeWeaponType HeldMelee = MeleeWeaponType::WoodenPlank2x4;
    int MeleeDurability = 4; // Number of hits remaining
    int MeleeMaxDurability = 4;
};

// =============================================================================
// Thrown Dynamic Projectiles (Bricks, Bottles, Molotovs, Nail Bombs)
// =============================================================================
struct ThrownProjectile {
    Vec3 Position;
    Vec3 Velocity;
    ScavengeType Type; // Brick, Bottle, or Molotov
    bool Active = false;
    float Life = 0.0f;
    bool IsMolotov = false;
    bool IsNailBomb = false;
    bool IsSporeBomb = false; // Corrosive spore sac thrown by Behemoth
    float FuseTimer = 0.0f;
};

// =============================================================================
// Post-Apocalyptic Survival & Narrative Cinematic System
// =============================================================================
class SurvivalSystem {
private:
    bool m_Enabled = false;
    bool m_Initialized = false;

    // Player Survival Stance & States
    bool m_IsCrouching = false;
    bool m_InCover = false;
    Vec3 m_CoverWallNormal = {0.0f, 0.0f, 1.0f};
    bool m_FlashlightOn = true;
    float m_FlashlightFlickerTimer = 0.0f;
    bool m_ListenModeActive = false; // "Sonar" acoustic vision
    bool m_BackpackOpen = false;     // Real-time backpack crafting

    // Combat & Takedown Timers
    float m_MeleeSwingTimer = 0.0f;
    int m_MeleeComboStep = 0;
    float m_DodgeTimer = 0.0f;
    float m_TakedownTimer = 0.0f;
    int m_TakedownVictimIdx = -1;
    bool m_TakedownIsShiv = false;

    // Grapple / Struggle QTE with Stalkers
    bool m_IsGrappledByStalker = false;
    int m_GrappleAttackerIdx = -1;
    float m_GrappleQTETimer = 0.0f;

    // Companion Echo & Infected Army
    CompanionEntity m_Echo;
    std::vector<InfectedEntity> m_Infected;
    std::vector<ScavengePickup> m_Pickups;
    std::vector<ThrownProjectile> m_Projectiles;
    BackpackInventory m_Inventory;

    // Throw Aiming Arc (Parabolic Trajectory)
    bool m_AimingThrow = false;
    std::vector<Vec3> m_ThrowTrajectory;

    // Narrative, Subtitles & Cinematic Widescreen
    std::string m_ChapterTitle = "CHAPTER 1: THE OUTSKIRTS // OVERGROWN METRO";
    std::string m_CurrentObjective = "Sneak past the Stalkers in the collapsed station to reach the State House.";
    float m_ChapterBannerTimer = 7.0f;
    std::string m_ActiveSubtitle = "";
    std::string m_SubtitleSpeaker = "";
    float m_SubtitleTimer = 0.0f;
    float m_CinematicLetterboxAmount = 0.0f; // 0.0 (gameplay) to 1.0 (cutscene 2.39:1)

    // Spore Zone & Gas Mask
    bool m_InSporeZone = false;
    float m_SporeBreathingTimer = 0.0f;

    // 3D Visual Mesh Assets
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

    // Weapons & Prop Meshes
    std::shared_ptr<Model> m_WeaponPistol;
    std::shared_ptr<Model> m_WeaponShotgun;
    std::shared_ptr<Model> m_WeaponRifle;
    std::shared_ptr<Model> m_PropPlank;
    std::shared_ptr<Model> m_PropBrick;
    std::shared_ptr<Model> m_PropBottle;

    // PBR Textures
    std::unique_ptr<Texture2D> m_TexRunnerFlesh;
    std::unique_ptr<Texture2D> m_TexStalkerSpore;
    std::unique_ptr<Texture2D> m_TexEchoShirt;
    std::unique_ptr<Texture2D> m_TexDarkCloth;
    std::unique_ptr<Texture2D> m_TexFlatNormal;

    void TriggerSubtitle(const std::string& speaker, const std::string& text, float duration = 4.0f);
    void EmitAcousticNoise(const Vec3& soundPos, float radius, bool isGunfire = false);
    void SpawnSporeParticles(ParticleSystem* particles, const Vec3& center, float radius);

    // Environment Occlusion, Hard Cover & Obstacle Navigation
    std::vector<AABB> m_SceneColliders;
    NavGrid m_SurvivalNavGrid{100, 130, 1.0f, Vec3(-50.0f, 0.0f, -105.0f)};
    size_t m_LastColliderSignature = 0;
    bool m_NavGridDirty = true;
    Vec3 m_CoverSpotPos{0.0f, 0.0f, 0.0f};
    std::string m_ActiveStoryNoteTitle;
    std::string m_ActiveStoryNoteBody;
    bool m_StoryNoteOpen = false;
    float m_MovementNoiseCooldown = 0.0f;
    float m_BehemothSporeTimer = 0.0f;
    float m_TotalTime = 0.0f;

public:
    SurvivalSystem();
    ~SurvivalSystem();

    bool Initialize();
    [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized; }
    void SetEnabled(bool enabled) { m_Enabled = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled; }

    void ResetGame(Camera3D* camera, CombatSystem* combat);

    // Main Frame Update Loop
    void Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                ParticleSystem* particles, AudioEngine* audio, Terrain* terrain,
                const std::vector<AABB>* sceneColliders = nullptr);

    // Rendering Passes
    void Render3D(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                  int locAO, int locEmissive, int locUseTriplanar,
                  const Camera3D& camera, bool isShadowPass);

    void RenderHUD(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                   CombatSystem* combat, float screenWidth, float screenHeight);

    // Player Actions
    void ToggleCrouch(Camera3D& camera);
    void ToggleCover(Camera3D& camera);
    void ToggleFlashlight();
    void ToggleBackpack();
    void ToggleListenMode(bool active);
    void TriggerDodge(Camera3D& camera);
    void TriggerMeleeAttack(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio);
    void TriggerStealthTakedown(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio);
    void TriggerCounterShiv(CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio);
    void UseHealthKit(CombatSystem* combat, AudioEngine* audio);

    // Throwing Bricks & Bottles
    void StartAimingThrow();
    void ReleaseThrow(const Camera3D& camera, AudioEngine* audio);
    void CancelAimingThrow();

    // Crafting
    bool Craft(CraftableItem item, AudioEngine* audio);

    // Ballistic Hit Registration
    bool CheckBulletHit(const Vec3& rayOrigin, const Vec3& rayDir, float maxDist, float damage,
                        int weaponIndex, Vec3& outHitPoint, Vec3& outHitNormal,
                        CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio, Camera3D* camera);

    // Accessors
    [[nodiscard]] bool IsCrouching() const noexcept { return m_IsCrouching; }
    [[nodiscard]] bool IsInCover() const noexcept { return m_InCover; }
    [[nodiscard]] bool IsFlashlightOn() const noexcept { return m_FlashlightOn; }
    [[nodiscard]] bool IsListenModeActive() const noexcept { return m_ListenModeActive; }
    [[nodiscard]] bool IsBackpackOpen() const noexcept { return m_BackpackOpen; }
    [[nodiscard]] bool IsAimingThrow() const noexcept { return m_AimingThrow; }
    [[nodiscard]] bool IsGrappledByStalker() const noexcept { return m_IsGrappledByStalker; }
    [[nodiscard]] bool IsGrappledByClicker() const noexcept { return m_IsGrappledByStalker; }
    [[nodiscard]] const BackpackInventory& GetInventory() const noexcept { return m_Inventory; }
    [[nodiscard]] BackpackInventory& GetInventoryMutable() noexcept { return m_Inventory; }
    [[nodiscard]] const std::vector<InfectedEntity>& GetInfected() const noexcept { return m_Infected; }
    [[nodiscard]] std::vector<InfectedEntity>& GetInfectedMutable() noexcept { return m_Infected; }
    [[nodiscard]] const CompanionEntity& GetEcho() const noexcept { return m_Echo; }
    [[nodiscard]] std::vector<ScavengePickup>& GetPickupsMutable() noexcept { return m_Pickups; }
    [[nodiscard]] int GetAliveInfectedCount() const noexcept {
        int cnt = 0;
        for (const auto& inf : m_Infected) if (inf.Alive) ++cnt;
        return cnt;
    }

    // Scene Collision, LOS Occlusion, Cover & Navigation
    void SetSceneColliders(const std::vector<AABB>& colliders);
    [[nodiscard]] bool HasLineOfSight(const Vec3& from, const Vec3& to) const noexcept;
    [[nodiscard]] bool DetectCoverNearby(const Vec3& playerPos, Vec3& outNormal) const noexcept;
    [[nodiscard]] Vec3 ComputeNavSteer(const Vec3& from, const Vec3& to) const;
    void ThrowNailBomb(const Vec3& origin, const Vec3& dir, AudioEngine* audio);
    void RegisterPlayerMovementNoise(const Vec3& pos, float level);
    void OpenStoryNote(const std::string& title, const std::string& body);
    void CloseStoryNote() noexcept { m_StoryNoteOpen = false; }
    [[nodiscard]] bool IsStoryNoteOpen() const noexcept { return m_StoryNoteOpen; }

    // Persistence / Checkpoints
    void ExportSaveState(std::map<std::string, std::string>& out, const CombatSystem* combat = nullptr) const;
    void ImportSaveState(const std::map<std::string, std::string>& in, Camera3D* camera = nullptr, CombatSystem* combat = nullptr);
};

using TheLastOfUsSystem = SurvivalSystem;

} // namespace Hela
