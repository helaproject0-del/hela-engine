#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <mutex>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Renderer/ParticleSystem.h"
#include "../Audio/AudioEngine.h"
#include "AIModelConfig.h"

namespace Hela {

enum class BlueprintNodeType {
    Event = 0,
    Sensor,
    Logic,
    Action,
    VFX,
    Audio
};

struct BlueprintVisualNode {
    std::string Title;
    BlueprintNodeType Type;
    std::string Description;
    std::string OutputPin;
    std::string InputPin;
};

enum class DynamicBehaviorType {
    ContinuousRotate = 0,
    OscillateSwing,
    OrbitalPath,
    ProximitySensor,
    PulseLight,
    DayNightController,
    HolyWaterBlessing
};

struct ActiveBehavior {
    DynamicBehaviorType Type;
    uint32_t TargetEntityID = 0;
    Vec3 BasePosition = {0.0f, 0.0f, 0.0f};
    Vec3 BaseRotation = {0.0f, 0.0f, 0.0f};
    float Speed = 1.0f;
    float Amplitude = 1.0f;
    float Radius = 2.0f;
    float TriggerDistance = 3.5f;
    Vec3 NormalColor = {0.2f, 0.8f, 1.0f};
    Vec3 ActiveColor = {1.0f, 0.15f, 0.1f};
    bool IsTriggered = false;
    float ElapsedTimer = 0.0f;
};

struct GeneratedBlueprintSystem {
    std::string SystemName;
    std::string Description;
    std::string OriginalPrompt;
    std::vector<uint32_t> EntityIDs;
    std::vector<ActiveBehavior> Behaviors;
    std::vector<BlueprintVisualNode> VisualNodes;
    bool IsActive = true;
};

struct QueuedMainThreadTask {
    std::function<void(Scene& scene, Camera3D& camera)> Execute;
    std::function<void(bool success, std::string message)> OnComplete;
    bool Success = true;
    std::string Message;
};

class GeminiBlueprintSystem {
private:
    std::string m_ApiKey;
    std::string m_Model = AI::kDefaultGeminiModel; // Shared fast 3D world architect default
    bool m_IsGenerating = false;
    std::string m_StatusMessage = "Ready. Enter prompt to generate engine systems.";
    std::string m_LastRawResponse;

    std::vector<GeneratedBlueprintSystem> m_ActiveSystems;

    std::mutex m_QueueMutex;
    std::vector<QueuedMainThreadTask> m_MainThreadQueue;

    void LoadApiKey();
    void SaveApiKey();
    bool ParseAndInstantiateBlueprint(const std::string& jsonResponse, const std::string& userPrompt, Scene& scene, const Camera3D& camera);
    void FallbackLocalAICompiler(const std::string& userPrompt, Scene& scene, const Camera3D& camera);
    bool ParseAndInstantiateLevel(const std::string& jsonResponse, const std::string& userPrompt, Scene& scene, Camera3D& camera, bool clearScene);
    void ProceduralLocalLevelBuilder(const std::string& userPrompt, Scene& scene, Camera3D& camera, bool clearScene);

public:
    GeminiBlueprintSystem();
    ~GeminiBlueprintSystem() = default;

    void Initialize();
    void SetApiKey(const std::string& key);
    [[nodiscard]] const std::string& GetApiKey() const noexcept { return m_ApiKey; }
    [[nodiscard]] bool HasApiKey() const noexcept { return !m_ApiKey.empty(); }

    [[nodiscard]] bool IsGenerating() const noexcept { return m_IsGenerating; }
    [[nodiscard]] const std::string& GetStatus() const noexcept { return m_StatusMessage; }
    [[nodiscard]] const std::string& GetLastRawResponse() const noexcept { return m_LastRawResponse; }
    [[nodiscard]] const std::vector<GeneratedBlueprintSystem>& GetActiveSystems() const noexcept { return m_ActiveSystems; }
    std::vector<GeneratedBlueprintSystem>& GetActiveSystems() noexcept { return m_ActiveSystems; }

    void EnqueueTask(QueuedMainThreadTask task);

    void GenerateSystemFromPrompt(const std::string& userPrompt, Scene& scene, Camera3D& camera,
                                  std::function<void(bool success, std::string message)> onComplete = nullptr);

    void GenerateCompleteLevelFromPrompt(const std::string& userPrompt, Scene& scene, Camera3D& camera,
                                         bool clearScene = true,
                                         std::function<void(bool success, std::string message)> onComplete = nullptr);

    void Update(float deltaTime, Scene& scene, Camera3D& camera, AudioEngine* audio = nullptr, ParticleSystem* particles = nullptr);

    void RemoveSystem(size_t index, Scene& scene);
    void ClearAllSystems(Scene& scene);
};

} // namespace Hela
