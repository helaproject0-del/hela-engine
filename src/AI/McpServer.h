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
#include "EngineToolDispatcher.h"

namespace Hela {

// Handles pure MCP (Model Context Protocol, JSON-RPC 2.0) requests independent of transport
// (used identically by both LiveMcpHttpServer over localhost HTTP and HelaMCP.exe over stdio).
class McpProtocolHandler {
public:
    using ExecuteToolFn = std::function<ToolExecutionResult(const std::string& toolName, const JsonValue& args)>;

    // Processes a parsed JSON-RPC 2.0 request object or notification.
    // Returns true if a JSON-RPC response object should be serialized & sent; false for notifications.
    static bool HandleRequest(const JsonValue& req,
                              const ExecuteToolFn& execFn,
                              JsonValue& outResponse,
                              const std::vector<ToolDefinition>* extraTools = nullptr,
                              const ExecuteToolFn& extraToolExec = nullptr);

    // Parses raw JSON text (single request or JSON-RPC batch array) and returns serialized JSON response.
    // Sets outHasResponse=false when input consisted solely of notifications (e.g. notifications/initialized).
    static std::string ProcessJsonRpcMessage(const std::string& rawJson,
                                             const ExecuteToolFn& execFn,
                                             bool& outHasResponse,
                                             const std::vector<ToolDefinition>* extraTools = nullptr,
                                             const ExecuteToolFn& extraToolExec = nullptr);

    static JsonValue MakeErrorResponse(const JsonValue& id, int code, const std::string& message);
};

// Embedded Streamable HTTP MCP server hosted inside HelaEngine.exe on 127.0.0.1:<port> (default 47821).
// Serves GET /health and POST /mcp, marshaling EngineToolDispatcher execution safely onto the Engine main thread.
class LiveMcpHttpServer {
public:
    static constexpr int DEFAULT_PORT = 47821;

    LiveMcpHttpServer() = default;
    ~LiveMcpHttpServer();

    LiveMcpHttpServer(const LiveMcpHttpServer&) = delete;
    LiveMcpHttpServer& operator=(const LiveMcpHttpServer&) = delete;

    // Reads HELA_MCP_PORT if requestedPort <= 0. Binds 127.0.0.1:<port>.
    bool Start(int requestedPort = 0);
    void Stop();

    // Must be called once per frame on the Engine main thread.
    void PumpMainThread(EngineToolContext& ctx);

    [[nodiscard]] bool IsRunning() const noexcept { return m_Running.load(); }
    [[nodiscard]] int GetPort() const noexcept { return m_Port.load(); }
    [[nodiscard]] uint64_t GetRequestCount() const noexcept { return m_RequestCount.load(); }
    [[nodiscard]] std::string GetLastToolName() const;
    [[nodiscard]] std::string GetEndpointUrl() const;
    [[nodiscard]] std::string GetLastError() const;

    // Returns ready-to-paste Antigravity mcp_config.json snippet pointing at HelaMCP.exe.
    static std::string BuildAntigravityConfigJson(const std::string& helaMcpExePath,
                                                  const std::string& workspacePath,
                                                  int port = DEFAULT_PORT);

    // Low-level loopback HTTP client helpers (used by HelaMCP.exe & tests to probe/forward to LiveMcpHttpServer).
    static bool LoopbackHttpGet(int port, const std::string& path, int& outStatus, std::string& outBody, int timeoutMs = 400);
    static bool LoopbackHttpPostJson(int port, const std::string& path, const std::string& jsonBody,
                                     int& outStatus, std::string& outBody, int timeoutMs = 60000);

private:
    struct PendingToolCall {
        std::string ToolName;
        JsonValue Args;
        std::mutex Mutex;
        std::condition_variable Cv;
        bool Done = false;
        ToolExecutionResult Result;
    };

    void AcceptLoop();
    void HandleClientSocket(uintptr_t clientSock);
    ToolExecutionResult ExecuteToolOnMainThread(const std::string& toolName, const JsonValue& args);

    uintptr_t m_ListenSocket = ~static_cast<uintptr_t>(0);
    std::atomic<bool> m_Running{false};
    std::atomic<bool> m_StopRequested{false};
    std::atomic<int> m_Port{DEFAULT_PORT};
    std::atomic<uint64_t> m_RequestCount{0};

    std::thread m_AcceptThread;

    mutable std::mutex m_InfoMutex;
    std::string m_LastToolName;
    std::string m_LastError;

    std::mutex m_QueueMutex;
    std::deque<std::shared_ptr<PendingToolCall>> m_PendingCalls;
};

} // namespace Hela
