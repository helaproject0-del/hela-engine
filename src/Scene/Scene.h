#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include "Components.h"
#include "Entity.h"
#include "../Renderer/Foliage.h"

namespace Hela {

class Renderer3D;
class Camera3D;
class Terrain;

enum class SceneState {
    Edit,
    Play,
    Pause
};

enum class GameplayMode : uint8_t {
    Standard = 0,
    FirstPerson = 1,
    ThirdPerson = 2,
    ActionRPG = 3,
    Survival = 4,
    BattleRoyale = 5
};

struct SceneSettings {
    std::string Title = "HELA Game Canvas";
    GameplayMode Mode = GameplayMode::Standard;
    bool WeaponsEnabled = false;
    bool FirstPerson = false;
    float TimeOfDay = 17.2f;
    float FogDensity = 0.85f;
    float SunIntensity = 1.0f;
    std::string CharacterProfilePath = "assets/characters/default_mannequin.hela_char";
};

enum class GameUICommandType : uint8_t {
    Text = 0,
    Bar = 1,
    Panel = 2,
    Banner = 3,
    Button = 4
};

struct GameUICommand {
    GameUICommandType Type = GameUICommandType::Text;
    float X = 0.0f;
    float Y = 0.0f;
    float W = 0.0f;
    float H = 0.0f;
    float Value = 1.0f; // Bar fraction [0..1]
    Vec4 Color = {1.0f, 1.0f, 1.0f, 1.0f};
    std::string Text;
    std::string SubText;
};

struct EntityRecord {
    uint32_t ID = 0;
    uint32_t ParentID = 0;
    // Player identity lives in the data model. Code used to compare the tag string
    // against "ThirdPersonPlayer" in several subsystems, so renaming the actor
    // silently broke player sync, spawn placement and collider exclusion.
    bool IsPlayer = false;
    TagComponent Tag;
    TransformComponent Transform;
    float Health = 100.0f;
    float MaxHealth = 100.0f;
    bool HasMesh = false;
    MeshComponent Mesh;
    bool HasSkeletalMesh = false;
    SkeletalMeshComponent SkeletalMesh;
    bool HasPointLight = false;
    PointLightComponent PointLight;
    bool HasInteractive = false;
    InteractiveComponent Interactive;
    bool HasTriggerVolume = false;
    TriggerVolumeComponent TriggerVolume;
    bool HasRigidBody = false;
    RigidBodyComponent RigidBody;
    bool HasCollider = false;
    ColliderComponent Collider;
    bool HasScript = false;
    ScriptComponent Script;
    bool HasAudioSource = false;
    AudioSourceComponent AudioSource;
    bool HasCamera = false;
    CameraComponent Camera;
    bool HasUICanvas = false;
    UICanvasComponent UICanvasComp;
    bool HasTerrainComponent = false;
    TerrainComponent TerrainData;
    bool HasVisualFlow = false;
    VisualFlowComponent VisualFlow;
    bool HasInventory = false;
    InventoryComponent Inventory;
    bool HasAIController = false;
    AIControllerComponent AIController;
};

// Heightmap terrain is owned by the renderer, but the data has to travel with the
// level: the scene keeps a snapshot that the serializer writes and restores.
struct TerrainSnapshot {
    bool HasData = false;
    int Resolution = 128;
    float WorldSize = 160.0f;
    float HeightScale = 18.0f;
    std::vector<float> Heights;
    std::vector<Vec4> PaintedWeights;
    std::vector<float> PaintCoverage;
    bool UseDevGrid = true;
    std::string LayerAlbedo[4];
    std::string LayerNormal[4];
    float LayerTiling[4] = {12.0f, 14.0f, 10.0f, 16.0f};
    float LayerRoughness[4] = {0.85f, 0.85f, 0.90f, 0.75f};
    Vec3 LayerTint[4] = {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}};
};

// Single source of truth for "is this the player actor". Legacy scenes that only
// carry the old tag names are still recognised until they are re-saved.
[[nodiscard]] inline bool IsPlayerEntity(const EntityRecord& rec) noexcept {
    return rec.IsPlayer || rec.Tag.Tag == "ThirdPersonPlayer" || rec.Tag.Tag == "Player Character";
}

class Scene {
private:
    uint32_t m_NextEntityID = 1;
    uint32_t m_Generation = 1; // bumped by Clear() so old Entity handles become invalid
    std::vector<EntityRecord> m_Entities;
    SceneState m_State = SceneState::Edit;
    Terrain* m_TerrainView = nullptr;      // renderer-owned terrain, bound at startup
    FoliageSystem* m_FoliageView = nullptr; // renderer-owned foliage system, bound at startup
    TerrainSnapshot m_TerrainSnapshot;     // serialized heightmap data for this level

    // Interaction & Animation timers
    float m_GlobalRotation = 0.0f;
    float m_FlameFlickerTimer = 0.0f;
    std::unordered_map<std::string, bool> m_CustomFlags;
    Vec3 m_RelicOrbitPos = {0.0f, 1.4f, 0.0f};
    float m_RelicOrbitAngle = 0.0f;
    std::string m_CurrentScenePath = "assets/scenes/third_person_starter.hela";

    // Gameplay Trigger Events & State
    struct TriggerEvent {
        TriggerAction Action = TriggerAction::None;
        std::string Message;
        std::string TargetLevel;
        std::string ScriptEvent;
        uint32_t EntityID = 0;
        Vec3 Position{0.0f, 0.0f, 0.0f};
    };
    std::vector<TriggerEvent> m_PendingEvents;
    std::string m_ActiveNotification = "";
    std::string m_Objective = "";
    float m_NotificationTimer = 0.0f;
    SceneSettings m_Settings;
    bool m_CursorVisibleRequest = false;
    bool m_AtmosphereDirty = false;
    bool m_PhysicsDriven = false;
    std::vector<GameUICommand> m_UICommands;
    std::vector<std::string> m_ClickedUIButtons;
    UICanvas m_HUDCanvas = UICanvas::CreateStandardActionRPGHUD();
    bool m_HUDCanvasEnabled = true;

    // Play-In-Editor state snapshot & pending level transition
    std::vector<EntityRecord> m_PlaySnapshotEntities;
    uint32_t m_PlaySnapshotNextID = 1;
    SceneSettings m_PlaySnapshotSettings;
    bool m_HasPlaySnapshot = false;
    std::string m_PendingSceneLoadPath;

    // Editor Undo / Redo History Stack
    struct UndoSnapshot {
        std::vector<EntityRecord> Entities;
        uint32_t NextEntityID = 1;
        SceneSettings Settings;
        TerrainSnapshot TerrainSnap;
        bool HasFoliage = false;
        std::vector<FoliageInstance> FoliageInstances;
    };
    std::vector<UndoSnapshot> m_UndoStack;
    std::vector<UndoSnapshot> m_RedoStack;
    static constexpr size_t MAX_UNDO_STEPS = 32;

public:
    EntityRecord* FindRecord(uint32_t id);
    const EntityRecord* FindRecord(uint32_t id) const;

    [[nodiscard]] uint32_t GetGeneration() const noexcept { return m_Generation; }

    [[nodiscard]] bool HasAnyTerrain() const noexcept {
        if (m_TerrainSnapshot.HasData) return true;
        for (const auto& record : m_Entities) {
            if (record.HasTerrainComponent && record.TerrainData.Enabled) return true;
        }
        return false;
    }

    void BindTerrain(Terrain* terrain) noexcept { m_TerrainView = terrain; }
    [[nodiscard]] Terrain* GetTerrain() const noexcept { return m_TerrainView; }
    void BindFoliage(FoliageSystem* foliage) noexcept { m_FoliageView = foliage; }
    [[nodiscard]] FoliageSystem* GetFoliage() const noexcept { return m_FoliageView; }
    void SetTerrainSnapshot(TerrainSnapshot snapshot) { m_TerrainSnapshot = std::move(snapshot); }
    [[nodiscard]] const TerrainSnapshot& GetTerrainSnapshot() const noexcept { return m_TerrainSnapshot; }

    Scene() = default;
    ~Scene() = default;

    Entity CreateEntity(const std::string& name = "Empty Actor");
    Entity CloneEntity(uint32_t sourceID);
    void DestroyEntity(Entity entity);
    Entity GetEntity(uint32_t id);

    [[nodiscard]] const std::vector<EntityRecord>& GetEntities() const noexcept { return m_Entities; }
    [[nodiscard]] std::vector<EntityRecord>& GetEntities() noexcept { return m_Entities; }

    [[nodiscard]] SceneState GetState() const noexcept { return m_State; }
    void SetState(SceneState state) noexcept { m_State = state; }
    [[nodiscard]] bool IsPlaying() const noexcept { return m_State == SceneState::Play; }
    [[nodiscard]] bool IsEditing() const noexcept { return m_State == SceneState::Edit; }
    void SetPhysicsDriven(bool driven) noexcept { m_PhysicsDriven = driven; }
    [[nodiscard]] bool IsPhysicsDriven() const noexcept { return m_PhysicsDriven; }

    void OnUpdate(float deltaTime, const Camera3D& camera);
    void UpdateAnimations(float deltaTime);
    void RenderScene(Renderer3D& renderer, unsigned int shaderProgram, bool isShadowPass);
    [[nodiscard]] std::vector<AABB> GetActiveColliders() const;
    [[nodiscard]] bool GetGroundMaterialAt(float x, float feetY, float z, PBRMaterialType& outMat) const noexcept;
    [[nodiscard]] Mat4 GetWorldTransform(uint32_t entityID) const noexcept;
    [[nodiscard]] Vec3 GetWorldPosition(uint32_t entityID) const noexcept;

    [[nodiscard]] const SceneSettings& GetSettings() const noexcept { return m_Settings; }
    [[nodiscard]] SceneSettings& GetSettings() noexcept { return m_Settings; }
    void SetSettings(const SceneSettings& settings) noexcept { m_Settings = settings; m_AtmosphereDirty = true; }

    [[nodiscard]] GameplayMode GetGameplayMode() const noexcept { return m_Settings.Mode; }
    void SetGameplayMode(GameplayMode mode) noexcept { m_Settings.Mode = mode; }

    [[nodiscard]] bool AreWeaponsEnabled() const noexcept { return m_Settings.WeaponsEnabled; }
    void SetWeaponsEnabled(bool enabled) noexcept { m_Settings.WeaponsEnabled = enabled; }
    [[nodiscard]] bool IsFirstPerson() const noexcept { return m_Settings.FirstPerson || m_Settings.Mode == GameplayMode::FirstPerson; }
    void SetFirstPerson(bool fp) noexcept { m_Settings.FirstPerson = fp; }

    [[nodiscard]] bool IsCursorVisible() const noexcept { return m_CursorVisibleRequest; }
    void SetCursorVisible(bool visible) noexcept { m_CursorVisibleRequest = visible; }

    [[nodiscard]] float GetTimeOfDay() const noexcept { return m_Settings.TimeOfDay; }
    void SetTimeOfDay(float hours) noexcept { m_Settings.TimeOfDay = hours; m_AtmosphereDirty = true; }
    [[nodiscard]] float GetFogDensity() const noexcept { return m_Settings.FogDensity; }
    void SetFogDensity(float density) noexcept { m_Settings.FogDensity = density; m_AtmosphereDirty = true; }
    [[nodiscard]] float GetSunIntensity() const noexcept { return m_Settings.SunIntensity; }
    void SetSunIntensity(float intensity) noexcept { m_Settings.SunIntensity = intensity; m_AtmosphereDirty = true; }
    [[nodiscard]] bool ConsumeAtmosphereDirty() noexcept { bool d = m_AtmosphereDirty; m_AtmosphereDirty = false; return d; }

    // Play-In-Editor snapshot & level switching
    void SavePlaySnapshot();
    void RestorePlaySnapshot();
    [[nodiscard]] bool HasPlaySnapshot() const noexcept { return m_HasPlaySnapshot; }

    // Editor Undo / Redo
    void PushUndoState();
    bool Undo();
    bool Redo();
    [[nodiscard]] bool CanUndo() const noexcept { return !m_UndoStack.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !m_RedoStack.empty(); }
    void ClearUndoHistory() noexcept { m_UndoStack.clear(); m_RedoStack.clear(); }

    void RequestLoadScene(const std::string& path) { m_PendingSceneLoadPath = path; }
    [[nodiscard]] bool HasPendingSceneLoad() const noexcept { return !m_PendingSceneLoadPath.empty(); }
    std::string ConsumePendingSceneLoad() {
        std::string p = std::move(m_PendingSceneLoadPath);
        m_PendingSceneLoadPath.clear();
        return p;
    }

    // Scene Templates & Serialization
    void Clear();
    void CreateDefaultCourtyardScene();
    void CreateEmptySandboxScene();
    void CreateMonolithSanctuaryScene();
    void CreateActionRPGTemplate();
    void CreateBlankPlaygroundTemplate();
    void CreateArchVizShowcaseTemplate();
    void CreateStudioShowcaseRoomLevel();
    void CreateFirstPersonDungeonTemplate();
    void CreateFirstPersonStarterTemplate();
    void CreateThirdPersonStarterTemplate();
    void CreatePolyHavenTechDemoScene();
    void CreateVerdantRuinsMocapScene();
    void CreateEmeraldFjordSanctuaryScene();
    void CreateAetherfallCitadelScene();
    void CreateAlpineValleyTemplate();
    void CreateBattleRoyaleIslandTemplate();
    void CreateTheLastOfUsQZTemplate();

    // Enemy Management
    void RemoveBossEnemy();
    [[nodiscard]] bool HasBossEnemy() const noexcept;
    void SpawnBossEnemy();

    [[nodiscard]] const std::string& GetCurrentScenePath() const noexcept { return m_CurrentScenePath; }
    void SetCurrentScenePath(const std::string& path) { m_CurrentScenePath = path; }

    // Generic Blackboard State (Data-Driven Game Flags)
    [[nodiscard]] bool GetFlag(const std::string& key, bool defaultVal = false) const {
        auto it = m_CustomFlags.find(key);
        return it != m_CustomFlags.end() ? it->second : defaultVal;
    }
    void SetFlag(const std::string& key, bool val) {
        m_CustomFlags[key] = val;
    }

    // Interaction Queries & Legacy Triggers
    [[nodiscard]] bool IsRelicCarried() const noexcept { return GetFlag("RelicCarried", false); }
    void SetRelicCarried(bool carried) noexcept { SetFlag("RelicCarried", carried); }
    [[nodiscard]] Vec3 GetRelicPosition() const noexcept { return m_RelicOrbitPos; }

    [[nodiscard]] const std::string& GetActiveNotification() const noexcept { return m_ActiveNotification; }
    [[nodiscard]] const std::string& GetObjective() const noexcept { return m_Objective; }
    void SetObjective(const std::string& objective) { m_Objective = objective; }
    [[nodiscard]] float GetNotificationTimer() const noexcept { return m_NotificationTimer; }
    void SetNotification(const std::string& msg, float duration = 4.0f) { m_ActiveNotification = msg; m_NotificationTimer = duration; }

    [[nodiscard]] bool IsArenaGateLocked() const noexcept { return GetFlag("ArenaGateLocked", false); }
    void SetArenaGateLocked(bool locked) noexcept { SetFlag("ArenaGateLocked", locked); }
    [[nodiscard]] bool IsExcaliburEmpowered() const noexcept { return GetFlag("ExcaliburEmpowered", false); }
    void SetExcaliburEmpowered(bool emp) noexcept { SetFlag("ExcaliburEmpowered", emp); }

    // In-Game UI HUD System
    [[nodiscard]] UICanvas& GetHUDCanvas() noexcept { return m_HUDCanvas; }
    [[nodiscard]] const UICanvas& GetHUDCanvas() const noexcept { return m_HUDCanvas; }
    [[nodiscard]] bool IsHUDCanvasEnabled() const noexcept { return m_HUDCanvasEnabled; }
    void SetHUDCanvasEnabled(bool enable) noexcept { m_HUDCanvasEnabled = enable; }

    [[nodiscard]] bool HasPendingEvents() const noexcept { return !m_PendingEvents.empty(); }
    std::vector<TriggerEvent> PollPendingEvents() {
        auto events = std::move(m_PendingEvents);
        m_PendingEvents.clear();
        return events;
    }

    // Immediate-mode In-Game UI / HUD commands populated by Lua scripts each frame
    void ClearUICommands() noexcept { m_UICommands.clear(); }
    void AddUICommand(const GameUICommand& cmd) { m_UICommands.push_back(cmd); }
    [[nodiscard]] const std::vector<GameUICommand>& GetUICommands() const noexcept { return m_UICommands; }
    void TriggerUIButtonClick(const std::string& label) { m_ClickedUIButtons.push_back(label); }
    bool ConsumeUIButtonClicked(const std::string& label);

    friend class Entity;
};

} // namespace Hela
