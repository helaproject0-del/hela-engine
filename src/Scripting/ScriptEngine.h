#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>
#include "../Math/HelaMath.h"

struct lua_State;

namespace Hela {

class Scene;
class Camera3D;
class PhysicsEngine;
class AudioEngine;
class ParticleSystem;
class CharacterModel;
class CinematicSequencer;
class AnimationController;
class DialogueManager;
class QuestManager;
class SurvivalSystem;

// Lua 5.4 scripting host. Scripts are attached to entities through ScriptComponent and
// define optional callbacks:
//   function OnStart(self)                    -- once, when Play starts
//   function OnUpdate(self, dt)               -- every frame while playing
//   function OnInteract(self)                 -- when player presses [E] on this entity
//   function OnDamage(self, amount, health)   -- when this entity takes damage
//   function OnTriggerEnter(self)             -- when player enters this entity's trigger collider
//   function OnTriggerExit(self)              -- when player exits this entity's trigger collider
//   function OnStop(self)                     -- when Play stops
// Scripts are (re)loaded from disk every time Play starts, so edit-and-press-Play just works.
class ScriptEngine {
public:
    using KeyQuery   = std::function<bool(int glfwKey)>;
    using MouseQuery = std::function<bool(int button)>;

    ScriptEngine();
    ~ScriptEngine();

    void SetInputCallbacks(KeyQuery key, MouseQuery mouse);
    void SetPhysicsEngine(PhysicsEngine* physics) noexcept { m_Physics = physics; }
    void SetAudioEngine(AudioEngine* audio) noexcept { m_Audio = audio; }
    void SetParticleSystem(ParticleSystem* particles) noexcept { m_Particles = particles; }
    void SetCharacter(CharacterModel* character) noexcept { m_Character = character; }
    void SetCinematicSequencer(CinematicSequencer* cinematics) noexcept { m_Cinematics = cinematics; }
    void SetAnimationController(AnimationController* anim) noexcept { m_Animation = anim; }
    void SetDialogueManager(DialogueManager* dialogue) noexcept { m_Dialogue = dialogue; }
    void SetQuestManager(QuestManager* quests) noexcept { m_Quests = quests; }
    [[nodiscard]] DialogueManager* GetDialogueManager() const noexcept { return m_Dialogue; }
    [[nodiscard]] QuestManager* GetQuestManager() const noexcept { return m_Quests; }
    void SetLogCallback(std::function<void(const std::string&)> cb) { m_LogCallback = std::move(cb); }

    // Loads every enabled script found in the scene and calls OnStart. Returns number of scripts running.
    size_t Start(Scene* scene);
    void Update(float deltaTime, Camera3D& camera);
    bool AttachOrReloadScript(uint32_t entityID, const std::string& path);
    bool InvokeInteract(uint32_t entityID, Camera3D* camera = nullptr);
    bool InvokeDamage(uint32_t entityID, float amount, Camera3D* camera = nullptr);
    bool InvokeUIButtonClick(const std::string& elementName, const std::string& eventName = "");
    bool InvokeCustomEvent(const std::string& eventName, Camera3D* camera = nullptr);
    void Stop();

    [[nodiscard]] bool IsRunning() const noexcept { return m_L != nullptr; }
    [[nodiscard]] size_t GetScriptCount() const noexcept { return m_Instances.size(); }
    [[nodiscard]] size_t GetFailedCount() const noexcept;

    // Multi-slot save game support (Slots 1, 2, 3...; Slot 0 = Checkpoint)
    static void SetSaveSlot(int slot);
    static int GetSaveSlot();
    static bool SaveGameState(int slot = -1, Scene* scene = nullptr, QuestManager* quests = nullptr,
                              DialogueManager* dialogue = nullptr, SurvivalSystem* survival = nullptr);
    static bool LoadGameState(int slot = -1, Scene* scene = nullptr, QuestManager* quests = nullptr,
                              DialogueManager* dialogue = nullptr, SurvivalSystem* survival = nullptr);
    static bool SaveCheckpoint(Scene* scene = nullptr, QuestManager* quests = nullptr,
                               DialogueManager* dialogue = nullptr, SurvivalSystem* survival = nullptr);
    static bool LoadCheckpoint(Scene* scene = nullptr, QuestManager* quests = nullptr,
                               DialogueManager* dialogue = nullptr, SurvivalSystem* survival = nullptr);
    static bool GetSlotMetadata(int slot, const std::string& scenePath, std::string& outTimestamp, std::string& outDetails);

    // Used by the Lua bindings.
    Scene* GetScene() const noexcept { return m_Scene; }
    Camera3D* GetCamera() const noexcept { return m_Camera; }
    PhysicsEngine* GetPhysicsEngine() const noexcept { return m_Physics; }
    AudioEngine* GetAudioEngine() const noexcept { return m_Audio; }
    ParticleSystem* GetParticleSystem() const noexcept { return m_Particles; }
    CharacterModel* GetCharacter() const noexcept { return m_Character; }
    CinematicSequencer* GetCinematicSequencer() const noexcept { return m_Cinematics; }
    AnimationController* GetAnimationController() const noexcept { return m_Animation; }
    double GetTime() const noexcept { return m_Time; }
    bool QueryKey(int key) const { return m_Key && m_Key(key); }
    bool QueryMouse(int b) const { return m_Mouse && m_Mouse(b); }
    double GetGlobalNumber(const std::string& key, double defaultVal = 0.0) const;
    void Log(const std::string& msg);

private:
    struct Instance {
        uint32_t EntityID = 0;
        std::string Path;
        int EnvRef = -1;      // registry reference to the script's private environment table
        bool Failed = false;
        bool InsideTrigger = false;
        std::unordered_set<uint32_t> ActiveTriggerActivators;
    };

    bool LoadInstance(Instance& inst);
    bool CallCallback(Instance& inst, const char* name, bool pushDt, float dt);
    bool CallCollisionCallback(Instance& inst, const char* name, uint32_t otherID, const Vec3& normal, float impulse);
    bool CallTriggerCallback(Instance& inst, const char* name, uint32_t activatorID);
    void PushEntity(uint32_t id);
    void ProcessPendingSceneLoad();

    lua_State* m_L = nullptr;
    Scene* m_Scene = nullptr;
    Camera3D* m_Camera = nullptr;
    PhysicsEngine* m_Physics = nullptr;
    AudioEngine* m_Audio = nullptr;
    ParticleSystem* m_Particles = nullptr;
    CharacterModel* m_Character = nullptr;
    CinematicSequencer* m_Cinematics = nullptr;
    AnimationController* m_Animation = nullptr;
    DialogueManager* m_Dialogue = nullptr;
    QuestManager* m_Quests = nullptr;
    uint32_t m_SceneGeneration = 0;
    double m_Time = 0.0;
    std::vector<Instance> m_Instances;
    KeyQuery m_Key;
    MouseQuery m_Mouse;
    std::function<void(const std::string&)> m_LogCallback;
};

} // namespace Hela
