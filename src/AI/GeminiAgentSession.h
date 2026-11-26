#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "../Core/Json.h"
#include "../Network/HttpUtility.h"
#include "EngineToolDispatcher.h"
#include "AIModelConfig.h"

namespace Hela {

enum class AgentProvider {
    GeminiCloud = 0,
    OpenAICompatible = 1 // Ollama, LM Studio, vLLM, or compatible gateways
};

enum class AgentMode {
    Discuss = 0, // Brainstorming + read-only engine inspection; mutations blocked
    Build = 1    // Full autonomous agent loop (multi-step tool calling + undo checkpoint)
};

struct AgentToolTrace {
    std::string ToolName;
    std::string ArgsSummary;
    std::string ResultSummary;
    bool Success = true;
    int StepIndex = 0;
};

struct AgentChatMessage {
    enum class Role { User, Assistant, System, Error };
    Role MessageRole = Role::User;
    std::string Text;
    std::string Timestamp;
    AgentMode Mode = AgentMode::Discuss;
    std::vector<AgentToolTrace> ToolTraces;
};

struct AgentConfig {
    AgentProvider Provider = AgentProvider::GeminiCloud;
    AgentMode Mode = AgentMode::Build;
    std::string GeminiModel = AI::kDefaultGeminiModel;
    std::string LocalEndpointUrl = AI::kDefaultLocalEndpoint;
    std::string LocalModel = AI::kDefaultLocalModel;
    std::string LocalApiKey;
    int MaxToolSteps = AI::kDefaultMaxToolSteps;
    bool AutoAttachViewportScreenshot = false;
    bool AutoCreateUndoCheckpoint = true;
};

// Multi-turn conversational AI Co-Director & Autonomous Game Builder inside HELA Studio.
// Uses EngineToolDispatcher for full 3D engine control (Discuss vs Build modes, undo checkpoints,
// Gemini v1beta Function Calling + Vision, and OpenAI-compatible local/cloud endpoints).
class GeminiAgentSession {
public:
    using HttpPostFn = std::function<HttpUtility::HttpResponse(const std::string& url,
                                                               const std::string& jsonBody,
                                                               const std::string& headers)>;

    GeminiAgentSession();
    ~GeminiAgentSession();

    GeminiAgentSession(const GeminiAgentSession&) = delete;
    GeminiAgentSession& operator=(const GeminiAgentSession&) = delete;

    // Configuration & API key persistence (uses existing %LOCALAPPDATA%/HelaEngine/ store, never repo)
    void SetApiKey(const std::string& key);
    [[nodiscard]] const std::string& GetApiKey() const noexcept { return m_ApiKey; }
    [[nodiscard]] bool HasApiKey() const noexcept { return !m_ApiKey.empty(); }
    void ReloadApiKeyFromStorage();

    AgentConfig& GetConfig() noexcept { return m_Config; }
    [[nodiscard]] const AgentConfig& GetConfig() const noexcept { return m_Config; }

    // Chat lifecycle
    bool SendUserPrompt(const std::string& prompt);
    void CancelActiveTurn();
    void ClearConversation();
    void Shutdown();

    // Must be called regularly on the engine main thread so worker tool calls mutate Scene/GL safely.
    void PumpMainThread(EngineToolContext& ctx);

    // Status & UI snapshots (thread-safe copies/reads)
    [[nodiscard]] bool IsBusy() const noexcept { return m_Busy.load(); }
    [[nodiscard]] std::string GetLiveStatus() const;
    [[nodiscard]] int GetCurrentStep() const noexcept { return m_CurrentStep.load(); }
    [[nodiscard]] std::vector<AgentChatMessage> GetMessagesSnapshot() const;
    [[nodiscard]] std::vector<AgentToolTrace> GetLiveTracesSnapshot() const;
    [[nodiscard]] bool CanUndoLastBuild() const noexcept { return m_CanUndoLastBuild.load(); }

    // Helper mainly for unit tests to inject a deterministic fake HTTP backend.
    void SetHttpPostFnForTesting(HttpPostFn fn);
    // Synchronous execution helper for headless testing when caller owns main thread.
    AgentChatMessage RunTurnSynchronouslyForTesting(const std::string& prompt, EngineToolContext& ctx);

private:
    struct PendingToolRequest {
        std::string ToolName;
        JsonValue Args;
        bool CaptureUndoCheckpoint = false;
        std::mutex Mutex;
        std::condition_variable Cv;
        bool Done = false;
        ToolExecutionResult Result;
    };

    void ExecuteWorkerTurn(std::string prompt, AgentConfig cfgSnapshot, std::string apiKeySnapshot);
    AgentChatMessage RunGeminiLoop(const std::string& prompt, const AgentConfig& cfg,
                                   const std::string& apiKey,
                                   const std::function<ToolExecutionResult(const std::string&, const JsonValue&)>& execFn);
    AgentChatMessage RunOpenAILoop(const std::string& prompt, const AgentConfig& cfg,
                                   const std::function<ToolExecutionResult(const std::string&, const JsonValue&)>& execFn);

    ToolExecutionResult InvokeToolBlocking(const std::string& toolName, const JsonValue& args, bool allowCheckpoint);
    HttpUtility::HttpResponse CallHttpPost(const std::string& url, const std::string& jsonBody, const std::string& headers) const;
    std::string BuildSystemPrompt(const AgentConfig& cfg) const;
    void SetLiveStatus(const std::string& status);
    static std::string CurrentTimeStr();
    static bool IsToolReadOnly(const std::string& toolName);

    std::string m_ApiKey;
    AgentConfig m_Config;
    HttpPostFn m_HttpPostOverride;

    mutable std::mutex m_StateMutex;
    std::vector<AgentChatMessage> m_Messages;
    std::vector<AgentToolTrace> m_LiveTraces;
    std::string m_LiveStatus = "Ready";

    // Conversation wire history per provider
    std::vector<JsonValue> m_GeminiContents;
    std::vector<JsonValue> m_OpenAIMessages;
    bool m_BuildUndoPushedThisTurn = false;

    std::atomic<bool> m_Busy{false};
    std::atomic<bool> m_CancelRequested{false};
    std::atomic<bool> m_ShuttingDown{false};
    std::atomic<bool> m_CanUndoLastBuild{false};
    std::atomic<int> m_CurrentStep{0};

    std::mutex m_WorkerJoinMutex;
    std::thread m_WorkerThread;

    std::mutex m_QueueMutex;
    std::deque<std::shared_ptr<PendingToolRequest>> m_PendingTools;
};

} // namespace Hela
