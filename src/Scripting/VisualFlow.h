#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include "../Math/HelaMath.h"

namespace Hela {

class Scene;
class Camera3D;
class AudioEngine;
class ParticleSystem;

// 1. Flow Event Types (WHEN...)
enum class FlowEventType {
    OnStart = 0,             // Fires once when Play mode begins
    OnUpdate,                // Fires every frame during Play mode
    OnPlayerProximityEnter,  // Fires when player enters within TriggerDistance
    OnPlayerProximityExit,   // Fires when player leaves beyond TriggerDistance
    OnInteract,              // Fires when player aims at entity and presses [E]
    OnDamage,                // Fires when entity receives damage
    OnKeyPress,              // Fires when player presses a specific key
    OnTimer                  // Fires every TimerInterval seconds
};

// 2. Flow Condition Types (IF...)
enum class FlowConditionType {
    None = 0,                // Always proceed (no condition)
    IfPlayerCloserThan,      // Player distance < ConditionValue
    IfPlayerFurtherThan,     // Player distance > ConditionValue
    IfHealthLessThan,        // Entity health < ConditionValue
    IfGlobalVariableEquals,  // Global variable == ConditionValue
    IfGlobalVariableGreater, // Global variable >= ConditionValue
    IfTriggeredOnce          // Has not triggered yet in this session
};

// 3. Flow Action Types (THEN...)
enum class FlowActionType {
    // Audio
    PlaySound = 0,           // Play sound effect (.wav/.mp3) at volume
    PlayMusic,               // Stream background music track
    StopMusic,               // Stop active background music

    // UI & Display
    ShowBanner,              // Show large cinematic screen banner (Title, Subtitle, Color)
    ShowNotification,        // Show top-right HUD message
    SetObjective,            // Set quest/mission objective banner
    AddScore,                // Increment global game score

    // Transform & Movement
    MoveToPosition,          // Smoothly animate actor position to target over Duration
    TranslateOffset,         // Move actor position by delta (dX, dY, dZ)
    RotateContinuous,        // Rotate actor continuously at speed (deg/s)
    LookAtPlayer,            // Turn actor to face the player

    // Player Interaction & Physics
    PushPlayer,              // Apply launch impulse velocity (Jump Pad)
    TeleportPlayer,          // Teleport player feet to (X, Y, Z)
    DamagePlayer,            // Deal damage to player health
    HealPlayer,              // Restore player health

    // Actor & Environment
    SetActorActive,          // Hide or unhide entity
    DestroyActor,            // Delete this entity from the scene
    ToggleLight,             // Turn Point Light on/off, change color/intensity
    SpawnExplosion,          // Trigger particle explosion VFX
    SpawnSparks,             // Shower of bright sparks VFX

    // Scene & Variables
    LoadScene,               // Load target level (.hela)
    SetGlobalVariable,       // Set global blackboard variable
    CameraShake,             // Screen shake effect

    // VisualFlow v2 Full-Game No-Code Actions
    PlayCutscene,            // Play a .hela_seq cutscene sequence
    StartDialogue,           // Start a .hela_dlg branching dialogue (StringParam=path, SubStringParam=startNode)
    StartQuest,              // Start a quest (StringParam=questId or .hela_quest path, SubStringParam=questId)
    AdvanceQuest,            // Advance quest objective progress (StringParam=questId, SubStringParam=objectiveId, FloatParam=amount)
    LoadHUDCanvas,           // Load a .hela_ui custom HUD screen into Scene HUDCanvas
    SetHUDText,              // Update a HUD Text widget (StringParam=widgetName, SubStringParam=text)
    SetHUDProgress,          // Update a HUD ProgressBar widget (StringParam=widgetName, FloatParam=0..1)
    SaveCheckpoint,          // Auto-save checkpoint state (StringParam=banner/notification message)
    ShowStoryNote            // Display readable story note/letter modal (StringParam=title, SubStringParam=body)
};

// Action parameters and execution state
struct FlowAction {
    FlowActionType Type = FlowActionType::ShowNotification;
    std::string StringParam = "";       // Text message, sound path, scene path, var name
    std::string SubStringParam = "";    // Subtitle, secondary note
    Vec3 VecParam = {0.0f, 0.0f, 0.0f}; // Target position, impulse velocity, RGB color
    float FloatParam = 1.0f;            // Volume, speed, damage, duration, score delta
    bool BoolParam = true;              // State toggle

    // Runtime interpolation state (e.g. for smooth MoveTo animations)
    bool IsAnimating = false;
    float AnimTimer = 0.0f;
    float AnimDuration = 1.0f;
    Vec3 StartPos = {0.0f, 0.0f, 0.0f};
    Vec3 TargetPos = {0.0f, 0.0f, 0.0f};
};

// Complete rule block: [ WHEN (Event) ] -> [ IF (Condition) ] -> [ THEN (Actions...) ]
struct FlowRule {
    std::string Name = "New Flow Rule";
    bool Enabled = true;
    bool TriggerOnce = false;           // One-shot execution
    bool HasTriggered = false;          // Session trigger state
    Vec2 CanvasPos = {80.0f, 100.0f};   // 2D Canvas Node position

    // [WHEN]
    FlowEventType EventType = FlowEventType::OnPlayerProximityEnter;
    float TriggerDistance = 2.5f;        // For proximity enter/exit
    std::string KeyCode = "E";          // For OnKeyPress ("E", "F", "Space", "Shift", "Q")
    float TimerInterval = 1.0f;         // For OnTimer
    float TimerElapsed = 0.0f;

    // [IF]
    FlowConditionType ConditionType = FlowConditionType::None;
    std::string ConditionVar = "Score";
    float ConditionValue = 0.0f;

    // [THEN]
    std::vector<FlowAction> Actions;

    // Runtime state tracking
    bool InsideProximity = false;
};

// Component attached to an Entity
struct VisualFlowComponent {
    bool Enabled = true;
    std::vector<FlowRule> Rules;

    VisualFlowComponent() = default;

    // Helper Presets (1-Click Wizards)
    void SetupCoinPickup(int score = 10, const std::string& sound = "assets/audio/coin.wav");
    void SetupSlidingDoor(float openHeight = 3.5f, float duration = 1.2f, const std::string& sound = "assets/audio/door_open.wav");
    void SetupJumpPad(float bounceForce = 14.0f, const std::string& sound = "assets/audio/jump_pad.wav");
    void SetupDamageTrap(float damage = 25.0f, const std::string& sound = "assets/audio/hit.wav");
    void SetupLevelPortal(const std::string& nextScene = "assets/scenes/level2.hela", const std::string& portalName = "Mystic Portal");
    void SetupSpinner(float yawSpeed = 60.0f);
    void SetupHorrorLight(float minIntensity = 0.2f, float maxIntensity = 2.5f);

    // VisualFlow v2 1-Click Full-Game Blueprint Wizards
    void SetupLockedDoor(const std::string& keyVar = "has_key", float openHeight = 3.2f, float duration = 1.1f,
                         const std::string& sound = "assets/audio/door_open.wav");
    void SetupKeyPickup(const std::string& keyVar = "has_key", const std::string& keyLabel = "Master Key",
                        const std::string& sound = "assets/audio/coin.wav");
    void SetupStoryNote(const std::string& title = "Weathered Note",
                        const std::string& body = "The gate key was left near the watchtower.");
    void SetupCutsceneTrigger(const std::string& seqPath = "assets/sequences/aetherfall_citadel.hela_seq",
                              float triggerDistance = 3.5f);
    void SetupDialogueNPC(const std::string& dlgPath = "assets/dialogues/npc_intro.hela_dlg",
                          const std::string& startNode = "start");
    void SetupCheckpointBeacon(const std::string& message = "CHECKPOINT SAVED", float triggerDistance = 2.8f);

    // Code Generator: export visual logic to clean, readable Lua script
    [[nodiscard]] std::string GenerateLuaScript() const;
};

// Runtime System that evaluates all VisualFlowComponents in the Scene
class VisualFlowSystem {
public:
    static void OnStart(Scene& scene);
    static void OnUpdate(Scene& scene, float deltaTime, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles);
    static void OnInteract(Scene& scene, uint32_t entityID, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles);
    static void OnDamage(Scene& scene, uint32_t entityID, float amount, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles);
    static void ExecuteRule(Scene& scene, uint32_t entityID, FlowRule& rule, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles);
};

// Helper string conversion for UI dropdowns & Serializer
const char* FlowEventToString(FlowEventType type);
FlowEventType StringToFlowEvent(const std::string& str);

const char* FlowConditionToString(FlowConditionType type);
FlowConditionType StringToFlowCondition(const std::string& str);

const char* FlowActionToString(FlowActionType type);
FlowActionType StringToFlowAction(const std::string& str);

} // namespace Hela
