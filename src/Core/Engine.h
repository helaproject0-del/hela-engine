#pragma once

#include <memory>
#include <string>
#include <future>
#include <atomic>
#include "Core/MemoryArena.h"
#include "Scripting/ScriptEngine.h"
#include "Renderer/Camera.h"

namespace Hela {

class Window;
class Renderer3D;
class EditorLayer;
class AudioEngine;
class Scene;
class GameplayManager;
class GeminiAgentSession;
class LiveMcpHttpServer;
struct EngineToolContext;

class Engine {
public:
    static Engine& Get();
    static bool HasInstance() noexcept { return s_Instance != nullptr; }

    Engine();
    ~Engine();

    void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false,
                    bool isStoryMode = false, bool isRecordStory = false, bool isTLOUStory = false,
                    const std::string& customScenePath = "", bool isSerendibStory = false,
                    bool isHighlandsStory = false, bool isHybridShowcase = false);
    void Run();
    void Shutdown();

    Window* GetWindow() const { return m_Window.get(); }
    Renderer3D* GetRenderer() const { return m_Renderer.get(); }
    EditorLayer* GetEditor() const { return m_Editor.get(); }
    AudioEngine* GetAudio() const { return m_Audio.get(); }
    GameplayManager* GetGameplayManager() const { return m_GameplayManager.get(); }
    ScriptEngine& GetScriptEngine() { return m_Scripts; }
    std::shared_ptr<Scene> GetScene() const { return m_Scene; }
    Camera3D& GetCamera() { return m_Camera; }
    const Camera3D& GetCamera() const { return m_Camera; }

    bool IsRunning() const { return m_Running; }
    void Stop() { m_Running = false; }

    void LaunchProjectWithSplash(const std::string& path, const std::string& title, int focusID = -1);
    void LaunchTemplateWithSplash(int templateIdx, const std::string& projectName, const std::string& fullPath);

    [[nodiscard]] GeminiAgentSession* GetGeminiAgent() const { return m_GeminiAgent.get(); }
    [[nodiscard]] LiveMcpHttpServer* GetMcpServer() const { return m_McpServer.get(); }

private:
    bool InitializeRuntime();
    void PumpSplashFrame(float progress, const char* moduleName, const char* detail, int stageIdx, int stageTotal);
    EngineToolContext BuildToolContext();

    static Engine* s_Instance;
    std::string m_WindowTitle = "Hela Engine";
    Camera3D m_Camera;
    std::unique_ptr<Window> m_Window;
    std::unique_ptr<Renderer3D> m_Renderer;
    std::unique_ptr<GameplayManager> m_GameplayManager;
    std::unique_ptr<EditorLayer> m_Editor;
    std::unique_ptr<AudioEngine> m_Audio;
    std::shared_ptr<Scene> m_Scene;
    ScriptEngine m_Scripts;
    LinearArena m_FrameArena;
    std::unique_ptr<GeminiAgentSession> m_GeminiAgent;
    std::unique_ptr<LiveMcpHttpServer> m_McpServer;

    bool m_Running = false;
    bool m_AutoExitOnDemoFinish = false;
    std::atomic_bool m_RuntimeInitialized = false;
    bool m_RuntimeInitInProgress = false;
    std::future<bool> m_RuntimeInitTask;
    std::string m_RuntimeInitScenePath;
    bool m_DemoStartPending = false;
    bool m_DemoRecordPending = false;
    bool m_StoryStartPending = false;
    bool m_StoryRecordPending = false;
    bool m_BossEncounterStarted = false;
    bool m_BossVictoryAnnounced = false;
    std::string m_RuntimeInitFailedPath;
};

} // namespace Hela
