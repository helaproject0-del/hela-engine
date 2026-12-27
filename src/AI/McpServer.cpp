#include "McpServer.h"
#include "../Core/Log.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace Hela {
namespace {

class WinsockGuard {
public:
    WinsockGuard() {
        WSADATA wsa{};
        m_Ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~WinsockGuard() {
        if (m_Ok) WSACleanup();
    }
    bool IsOk() const { return m_Ok; }
private:
    bool m_Ok = false;
};

bool EnsureWinsockInitialized() {
    static WinsockGuard s_Guard;
    return s_Guard.IsOk();
}

std::string ToLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string TrimStr(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool IsLocalHostOrOrigin(const std::string& value) {
    if (value.empty()) return true;
    const std::string low = ToLowerStr(value);
    if (low.find("http://localhost") == 0 || low.find("https://localhost") == 0 ||
        low.find("http://127.0.0.1") == 0 || low.find("https://127.0.0.1") == 0 ||
        low.find("localhost") == 0 || low.find("127.0.0.1") == 0 ||
        low.find("[::1]") != std::string::npos) {
        return true;
    }
    return false;
}

bool SendAll(SOCKET s, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        const int n = send(s, data + sent, static_cast<int>(len - sent), 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void SendHttpResponse(SOCKET s, int code, const char* statusText,
                      const std::string& contentType, const std::string& body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << code << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    const std::string wire = oss.str();
    SendAll(s, wire.data(), wire.size());
}

bool ConnectLoopbackSocket(SOCKET s, int port, int timeoutMs) {
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    const int rc = connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
    bool connected = (rc == 0);
    if (!connected && WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set writeSet, errSet;
        FD_ZERO(&writeSet);
        FD_ZERO(&errSet);
        FD_SET(s, &writeSet);
        FD_SET(s, &errSet);
        timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        const int sel = select(0, nullptr, &writeSet, &errSet, &tv);
        if (sel > 0 && FD_ISSET(s, &writeSet)) {
            int soErr = 0;
            int optLen = sizeof(soErr);
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &optLen);
            connected = (soErr == 0);
        }
    }

    u_long blocking = 0;
    ioctlsocket(s, FIONBIO, &blocking);
    return connected;
}

bool ParseHttpWire(const std::string& raw, int& outStatus, std::string& outBody) {
    const size_t sep = raw.find("\r\n\r\n");
    if (sep == std::string::npos) return false;
    const std::string headerBlock = raw.substr(0, sep);
    outBody = raw.substr(sep + 4);

    std::istringstream hs(headerBlock);
    std::string statusLine;
    if (!std::getline(hs, statusLine)) return false;
    std::istringstream sl(statusLine);
    std::string httpVer;
    sl >> httpVer >> outStatus;
    return outStatus > 0;
}

std::string EscapeJsonStringForSnippet(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else out += c;
    }
    return out;
}

} // namespace

// =============================================================================
// McpProtocolHandler
// =============================================================================
JsonValue McpProtocolHandler::MakeErrorResponse(const JsonValue& id, int code, const std::string& message) {
    auto err = JsonValue::Object();
    err.Set("code", code);
    err.Set("message", message);

    auto resp = JsonValue::Object();
    resp.Set("jsonrpc", "2.0");
    resp.Set("id", id);
    resp.Set("error", err);
    return resp;
}

bool McpProtocolHandler::HandleRequest(const JsonValue& req,
                                       const ExecuteToolFn& execFn,
                                       JsonValue& outResponse,
                                       const std::vector<ToolDefinition>* extraTools,
                                       const ExecuteToolFn& extraToolExec) {
    if (!req.IsObject()) {
        outResponse = MakeErrorResponse(JsonValue(nullptr), -32600, "Invalid Request: expected JSON object.");
        return true;
    }

    const bool hasId = req.Has("id") && !req.Get("id").IsNull();
    const JsonValue idVal = req.Has("id") ? req.Get("id") : JsonValue(nullptr);
    const std::string method = req.Get("method").AsString();

    if (method.empty()) {
        if (!hasId) return false;
        outResponse = MakeErrorResponse(idVal, -32600, "Invalid Request: missing method.");
        return true;
    }

    // Notifications produce NO JSON-RPC response
    if (!hasId || method.rfind("notifications/", 0) == 0) {
        return false;
    }

    const JsonValue& params = req.Get("params");

    auto makeOk = [&](JsonValue result) {
        outResponse = JsonValue::Object();
        outResponse.Set("jsonrpc", "2.0");
        outResponse.Set("id", idVal);
        outResponse.Set("result", std::move(result));
        return true;
    };

    if (method == "initialize") {
        const std::string reqProto = params.Get("protocolVersion").AsStringOr("2025-03-26");
        const std::string negProto = (reqProto == "2024-11-05") ? "2024-11-05" : "2025-03-26";

        auto toolsCap = JsonValue::Object();
        toolsCap.Set("listChanged", false);
        auto resCap = JsonValue::Object();
        resCap.Set("subscribe", false);
        resCap.Set("listChanged", false);
        auto promptCap = JsonValue::Object();
        promptCap.Set("listChanged", false);

        auto caps = JsonValue::Object();
        caps.Set("tools", toolsCap);
        caps.Set("resources", resCap);
        caps.Set("prompts", promptCap);

        auto info = JsonValue::Object();
        info.Set("name", "hela-engine-mcp");
        info.Set("title", "HELA 3D Game Engine MCP Server");
        info.Set("version", "1.0.0");

        auto res = JsonValue::Object();
        res.Set("protocolVersion", negProto);
        res.Set("capabilities", caps);
        res.Set("serverInfo", info);
        res.Set("instructions",
            "HELA Engine MCP Server provides full control over scenes, procedural terrain, reflective water, "
            "foliage, ECS entities, PBR materials, PolyHaven CC0 3D models, Lua 5.4 scripting (with hot-reload), "
            "quests (.hela_quest), branching dialogues (.hela_dlg), HUD canvases, play-mode toggling, "
            "live viewport PNG screenshots (for visual verification), and engine log reading. "
            "Always use relative workspace paths inside assets/ and verify major visual builds with capture_viewport_screenshot + read_logs.");
        return makeOk(std::move(res));
    }

    if (method == "ping") {
        return makeOk(JsonValue::Object());
    }

    if (method == "tools/list") {
        JsonValue res = EngineToolDispatcher::GetMcpToolsListResult();
        if (extraTools && !extraTools->empty()) {
            JsonValue& arr = res["tools"];
            for (const auto& t : *extraTools) {
                auto item = JsonValue::Object();
                item.Set("name", t.Name);
                item.Set("description", t.Description);
                item.Set("inputSchema", t.ParametersSchema);
                auto ann = JsonValue::Object();
                ann.Set("readOnlyHint", t.ReadOnly);
                item.Set("annotations", ann);
                arr.PushBack(item);
            }
        }
        return makeOk(std::move(res));
    }

    if (method == "tools/call") {
        const std::string toolName = params.Get("name").AsString();
        const JsonValue args = params.Has("arguments") && params.Get("arguments").IsObject()
            ? params.Get("arguments")
            : JsonValue::Object();
        if (toolName.empty()) {
            outResponse = MakeErrorResponse(idVal, -32602, "Invalid params: 'name' is required.");
            return true;
        }

        ToolExecutionResult tr;
        bool handledByExtra = false;
        if (extraTools && extraToolExec) {
            for (const auto& et : *extraTools) {
                if (et.Name == toolName) {
                    tr = extraToolExec(toolName, args);
                    handledByExtra = true;
                    break;
                }
            }
        }
        if (!handledByExtra) {
            tr = execFn(toolName, args);
        }

        auto contentArr = JsonValue::Array();
        auto txtBlock = JsonValue::Object();
        txtBlock.Set("type", "text");
        std::string textBody = tr.TextSummary;
        if (!tr.Data.IsNull()) {
            if (!textBody.empty()) textBody += "\n";
            textBody += tr.Data.Dump(true);
        }
        txtBlock.Set("text", textBody);
        contentArr.PushBack(txtBlock);

        if (tr.Success && !tr.ImageBase64.empty()) {
            auto imgBlock = JsonValue::Object();
            imgBlock.Set("type", "image");
            imgBlock.Set("data", tr.ImageBase64);
            imgBlock.Set("mimeType", tr.ImageMimeType.empty() ? "image/png" : tr.ImageMimeType);
            contentArr.PushBack(imgBlock);
        }

        auto callRes = JsonValue::Object();
        callRes.Set("content", contentArr);
        callRes.Set("isError", !tr.Success);
        return makeOk(std::move(callRes));
    }

    if (method == "resources/list") {
        auto mkRes = [](const char* uri, const char* name, const char* desc) {
            auto r = JsonValue::Object();
            r.Set("uri", uri);
            r.Set("name", name);
            r.Set("description", desc);
            r.Set("mimeType", "application/json");
            return r;
        };
        auto res = JsonValue::Object();
        res.Set("resources", JsonValue::Array({
            mkRes("hela://engine/status", "Engine Status", "Live/headless mode, scene path, camera, and FPS/draw stats"),
            mkRes("hela://scene/overview", "Active Scene Overview", "Current scene settings, terrain metadata, and entity summary"),
            mkRes("hela://scripting/lua-api", "HELA Lua 5.4 API Reference", "Verified callbacks, Entity methods, and hela.* engine functions"),
            mkRes("hela://assets/catalog", "Project Assets Catalog", "Local scenes, models, scripts, materials, quests, dialogues, and audio")
        }));
        return makeOk(std::move(res));
    }

    if (method == "resources/read") {
        const std::string uri = params.Get("uri").AsString();
        std::string toolToRun;
        if (uri == "hela://engine/status") toolToRun = "get_engine_status";
        else if (uri == "hela://scene/overview") toolToRun = "get_scene_overview";
        else if (uri == "hela://scripting/lua-api") toolToRun = "get_lua_api_reference";
        else if (uri == "hela://assets/catalog") toolToRun = "list_project_assets";
        else {
            outResponse = MakeErrorResponse(idVal, -32602, "Unknown HELA MCP resource URI: " + uri);
            return true;
        }

        const ToolExecutionResult tr = execFn(toolToRun, JsonValue::Object());
        auto item = JsonValue::Object();
        item.Set("uri", uri);
        item.Set("mimeType", "application/json");
        item.Set("text", tr.Data.Dump(true));

        auto res = JsonValue::Object();
        res.Set("contents", JsonValue::Array({ item }));
        return makeOk(std::move(res));
    }

    if (method == "prompts/list") {
        auto mkPrompt = [](const char* name, const char* desc) {
            auto p = JsonValue::Object();
            p.Set("name", name);
            p.Set("description", desc);
            return p;
        };
        auto res = JsonValue::Object();
        res.Set("prompts", JsonValue::Array({
            mkPrompt("build_playable_game", "Design and build a complete playable 3D level in HELA with terrain, lighting, NPCs, quests, Lua scripts, and HUD."),
            mkPrompt("inspect_and_polish_scene", "Inspect the active scene + take a viewport screenshot + fix floating objects, lighting, and Lua errors.")
        }));
        return makeOk(std::move(res));
    }

    if (method == "prompts/get") {
        const std::string name = params.Get("name").AsString();
        std::string text;
        if (name == "build_playable_game") {
            text = "Call get_engine_status, create_scene or setup_terrain, batch_spawn_entities (or PolyHaven models) with snap_to_ground=true, "
                   "author quests (create_quest), dialogues (create_dialogue), Lua scripts (get_lua_api_reference -> write_lua_script), "
                   "configure_hud, save_scene, then capture_viewport_screenshot + set_play_mode(play) + read_logs to verify.";
        } else if (name == "inspect_and_polish_scene") {
            text = "Call get_scene_overview, set_camera, and capture_viewport_screenshot to visually inspect the world, "
                   "check read_logs for any Lua/asset issues, and refine transforms/lighting.";
        } else {
            outResponse = MakeErrorResponse(idVal, -32602, "Unknown prompt: " + name);
            return true;
        }
        auto msgContent = JsonValue::Object();
        msgContent.Set("type", "text");
        msgContent.Set("text", text);
        auto msg = JsonValue::Object();
        msg.Set("role", "user");
        msg.Set("content", msgContent);
        auto res = JsonValue::Object();
        res.Set("description", name);
        res.Set("messages", JsonValue::Array({ msg }));
        return makeOk(std::move(res));
    }

    outResponse = MakeErrorResponse(idVal, -32601, "Method not found: " + method);
    return true;
}

std::string McpProtocolHandler::ProcessJsonRpcMessage(const std::string& rawJson,
                                                      const ExecuteToolFn& execFn,
                                                      bool& outHasResponse,
                                                      const std::vector<ToolDefinition>* extraTools,
                                                      const ExecuteToolFn& extraToolExec) {
    outHasResponse = false;
    std::string parseErr;
    auto docOpt = JsonValue::Parse(rawJson, &parseErr);
    if (!docOpt.has_value() || !parseErr.empty()) {
        outHasResponse = true;
        return MakeErrorResponse(JsonValue(nullptr), -32700, "Parse error: " + parseErr).Dump(false);
    }
    const JsonValue& doc = *docOpt;

    if (doc.IsArray()) {
        auto batchOut = JsonValue::Array();
        for (const auto& item : doc.AsArray()) {
            JsonValue singleResp;
            if (HandleRequest(item, execFn, singleResp, extraTools, extraToolExec)) {
                batchOut.PushBack(std::move(singleResp));
            }
        }
        if (batchOut.Size() == 0) {
            outHasResponse = false;
            return "";
        }
        outHasResponse = true;
        return batchOut.Dump(false);
    }

    JsonValue singleResp;
    if (HandleRequest(doc, execFn, singleResp, extraTools, extraToolExec)) {
        outHasResponse = true;
        return singleResp.Dump(false);
    }
    return "";
}

// =============================================================================
// LiveMcpHttpServer
// =============================================================================
LiveMcpHttpServer::~LiveMcpHttpServer() {
    Stop();
}

std::string LiveMcpHttpServer::GetLastToolName() const {
    std::lock_guard<std::mutex> lock(m_InfoMutex);
    return m_LastToolName;
}

std::string LiveMcpHttpServer::GetEndpointUrl() const {
    return "http://127.0.0.1:" + std::to_string(m_Port.load()) + "/mcp";
}

std::string LiveMcpHttpServer::GetLastError() const {
    std::lock_guard<std::mutex> lock(m_InfoMutex);
    return m_LastError;
}

bool LiveMcpHttpServer::Start(int requestedPort) {
    if (m_Running.load()) return true;
    if (!EnsureWinsockInitialized()) {
        std::lock_guard<std::mutex> lock(m_InfoMutex);
        m_LastError = "WSAStartup failed.";
        return false;
    }

    int port = requestedPort;
    if (port <= 0) {
        if (const char* envPort = std::getenv("HELA_MCP_PORT"); envPort && envPort[0] != '\0') {
            const int parsed = std::atoi(envPort);
            if (parsed > 0 && parsed <= 65535) port = parsed;
        }
        if (port <= 0) port = DEFAULT_PORT;
    }

    SOCKET ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (ls == INVALID_SOCKET) {
        std::lock_guard<std::mutex> lock(m_InfoMutex);
        m_LastError = "Failed to create listen socket.";
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(ls, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(ls, 16) == SOCKET_ERROR) {
        const int errCode = WSAGetLastError();
        closesocket(ls);
        std::lock_guard<std::mutex> lock(m_InfoMutex);
        m_LastError = "Could not bind 127.0.0.1:" + std::to_string(port) + " (WSA error " + std::to_string(errCode) + ")";
        return false;
    }

    m_ListenSocket = static_cast<uintptr_t>(ls);
    m_Port.store(port);
    m_StopRequested.store(false);
    m_Running.store(true);
    {
        std::lock_guard<std::mutex> lock(m_InfoMutex);
        m_LastError.clear();
    }
    m_AcceptThread = std::thread(&LiveMcpHttpServer::AcceptLoop, this);
    Logger::Log(LogLevel::Info, "[HELA MCP] Live HTTP MCP Server listening on http://127.0.0.1:" + std::to_string(port) + "/mcp");
    return true;
}

void LiveMcpHttpServer::Stop() {
    m_StopRequested.store(true);

    // Fail and wake any pending main-thread tool requests cleanly
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        while (!m_PendingCalls.empty()) {
            auto call = m_PendingCalls.front();
            m_PendingCalls.pop_front();
            {
                std::lock_guard<std::mutex> cl(call->Mutex);
                call->Result.Success = false;
                call->Result.TextSummary = "HELA MCP server shutting down.";
                call->Done = true;
            }
            call->Cv.notify_all();
        }
    }

    if (m_ListenSocket != ~static_cast<uintptr_t>(0)) {
        closesocket(static_cast<SOCKET>(m_ListenSocket));
        m_ListenSocket = ~static_cast<uintptr_t>(0);
    }

    if (m_AcceptThread.joinable()) {
        m_AcceptThread.join();
    }
    m_Running.store(false);
}

void LiveMcpHttpServer::PumpMainThread(EngineToolContext& ctx) {
    for (;;) {
        std::shared_ptr<PendingToolCall> call;
        {
            std::lock_guard<std::mutex> lock(m_QueueMutex);
            if (m_PendingCalls.empty()) break;
            call = m_PendingCalls.front();
            m_PendingCalls.pop_front();
        }

        {
            std::lock_guard<std::mutex> il(m_InfoMutex);
            m_LastToolName = call->ToolName;
        }
        ToolExecutionResult res = EngineToolDispatcher::Execute(call->ToolName, call->Args, ctx);
        {
            std::lock_guard<std::mutex> cl(call->Mutex);
            call->Result = std::move(res);
            call->Done = true;
        }
        call->Cv.notify_all();
    }
}

ToolExecutionResult LiveMcpHttpServer::ExecuteToolOnMainThread(const std::string& toolName, const JsonValue& args) {
    if (m_StopRequested.load()) {
        ToolExecutionResult r;
        r.Success = false;
        r.TextSummary = "MCP Server is stopping.";
        return r;
    }

    auto call = std::make_shared<PendingToolCall>();
    call->ToolName = toolName;
    call->Args = args;

    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        m_PendingCalls.push_back(call);
    }

    std::unique_lock<std::mutex> ul(call->Mutex);
    call->Cv.wait(ul, [&]() { return call->Done || m_StopRequested.load(); });
    return call->Result;
}

void LiveMcpHttpServer::AcceptLoop() {
    while (!m_StopRequested.load()) {
        SOCKET ls = static_cast<SOCKET>(m_ListenSocket);
        if (ls == INVALID_SOCKET) break;

        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(ls, &readSet);
        timeval tv{ 0, 120000 }; // 120ms wakeup interval

        const int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0) continue;

        SOCKET client = accept(ls, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        HandleClientSocket(static_cast<uintptr_t>(client));
    }
}

void LiveMcpHttpServer::HandleClientSocket(uintptr_t clientSock) {
    SOCKET cs = static_cast<SOCKET>(clientSock);
    DWORD timeoutMs = 8000;
    setsockopt(cs, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    std::string buffer;
    char chunk[4096];
    size_t headerEnd = std::string::npos;
    while (buffer.size() < 256 * 1024) {
        const int n = recv(cs, chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        buffer.append(chunk, static_cast<size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd != std::string::npos) break;
    }

    if (headerEnd == std::string::npos) {
        SendHttpResponse(cs, 400, "Bad Request", "application/json", "{\"error\":\"Malformed HTTP headers\"}");
        closesocket(cs);
        return;
    }

    const std::string headerStr = buffer.substr(0, headerEnd);
    std::string body = buffer.substr(headerEnd + 4);

    std::istringstream hs(headerStr);
    std::string reqLine;
    std::getline(hs, reqLine);
    std::istringstream rl(reqLine);
    std::string method, target;
    rl >> method >> target;

    size_t contentLength = 0;
    std::string hostHdr, originHdr;
    std::string hLine;
    while (std::getline(hs, hLine)) {
        const size_t colon = hLine.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = ToLowerStr(TrimStr(hLine.substr(0, colon)));
        const std::string val = TrimStr(hLine.substr(colon + 1));
        if (key == "content-length") {
            contentLength = static_cast<size_t>(std::strtoull(val.c_str(), nullptr, 10));
        } else if (key == "host") {
            hostHdr = val;
        } else if (key == "origin") {
            originHdr = val;
        }
    }

    if (!IsLocalHostOrOrigin(hostHdr) || !IsLocalHostOrOrigin(originHdr)) {
        SendHttpResponse(cs, 403, "Forbidden", "application/json", "{\"error\":\"Non-local origin denied\"}");
        closesocket(cs);
        return;
    }

    if (contentLength > 16u * 1024u * 1024u) {
        SendHttpResponse(cs, 413, "Payload Too Large", "application/json", "{\"error\":\"Payload exceeds 16 MB limit\"}");
        closesocket(cs);
        return;
    }

    while (body.size() < contentLength) {
        const int n = recv(cs, chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        body.append(chunk, static_cast<size_t>(n));
    }

    if (method == "GET" && (target == "/health" || target == "/")) {
        auto h = JsonValue::Object();
        h.Set("ok", true);
        h.Set("server", "hela-engine-mcp");
        h.Set("mode", "live_editor");
        h.Set("port", m_Port.load());
        h.Set("requests", static_cast<int64_t>(m_RequestCount.load()));
        SendHttpResponse(cs, 200, "OK", "application/json", h.Dump(false));
        closesocket(cs);
        return;
    }

    if (method == "POST" && (target == "/mcp" || target == "/")) {
        m_RequestCount.fetch_add(1);
        bool hasResponse = false;
        const std::string respJson = McpProtocolHandler::ProcessJsonRpcMessage(
            body,
            [this](const std::string& name, const JsonValue& args) {
                return ExecuteToolOnMainThread(name, args);
            },
            hasResponse);

        if (!hasResponse) {
            SendHttpResponse(cs, 202, "Accepted", "application/json", "");
        } else {
            SendHttpResponse(cs, 200, "OK", "application/json", respJson);
        }
        closesocket(cs);
        return;
    }

    SendHttpResponse(cs, 404, "Not Found", "application/json", "{\"error\":\"Use GET /health or POST /mcp\"}");
    closesocket(cs);
}

bool LiveMcpHttpServer::LoopbackHttpGet(int port, const std::string& path, int& outStatus, std::string& outBody, int timeoutMs) {
    outStatus = 0;
    outBody.clear();
    if (!EnsureWinsockInitialized()) return false;

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    if (!ConnectLoopbackSocket(s, port, timeoutMs)) {
        closesocket(s);
        return false;
    }

    const DWORD rwTimeout = static_cast<DWORD>(std::max(100, timeoutMs));
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rwTimeout), sizeof(rwTimeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&rwTimeout), sizeof(rwTimeout));

    std::ostringstream req;
    req << "GET " << path << " HTTP/1.1\r\n"
        << "Host: 127.0.0.1:" << port << "\r\n"
        << "Connection: close\r\n\r\n";
    const std::string wire = req.str();
    if (!SendAll(s, wire.data(), wire.size())) {
        closesocket(s);
        return false;
    }

    std::string raw;
    char buf[4096];
    for (;;) {
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, static_cast<size_t>(n));
    }
    closesocket(s);
    return ParseHttpWire(raw, outStatus, outBody);
}

bool LiveMcpHttpServer::LoopbackHttpPostJson(int port, const std::string& path, const std::string& jsonBody,
                                             int& outStatus, std::string& outBody, int timeoutMs) {
    outStatus = 0;
    outBody.clear();
    if (!EnsureWinsockInitialized()) return false;

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    if (!ConnectLoopbackSocket(s, port, std::min(timeoutMs, 1500))) {
        closesocket(s);
        return false;
    }

    const DWORD rwTimeout = static_cast<DWORD>(std::max(500, timeoutMs));
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rwTimeout), sizeof(rwTimeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&rwTimeout), sizeof(rwTimeout));

    std::ostringstream req;
    req << "POST " << path << " HTTP/1.1\r\n"
        << "Host: 127.0.0.1:" << port << "\r\n"
        << "Content-Type: application/json\r\n"
        << "Accept: application/json\r\n"
        << "Content-Length: " << jsonBody.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << jsonBody;
    const std::string wire = req.str();
    if (!SendAll(s, wire.data(), wire.size())) {
        closesocket(s);
        return false;
    }

    std::string raw;
    char buf[8192];
    for (;;) {
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, static_cast<size_t>(n));
    }
    closesocket(s);
    return ParseHttpWire(raw, outStatus, outBody);
}

std::string LiveMcpHttpServer::BuildAntigravityConfigJson(const std::string& helaMcpExePath,
                                                         const std::string& workspacePath,
                                                         int port) {
    std::string mcpPath = helaMcpExePath;
    std::replace(mcpPath.begin(), mcpPath.end(), '\\', '/');
    std::string wsPath = workspacePath;
    std::replace(wsPath.begin(), wsPath.end(), '\\', '/');

    std::ostringstream oss;
    oss << "{\n"
        << "  \"mcpServers\": {\n"
        << "    \"hela-engine\": {\n"
        << "      \"command\": \"" << EscapeJsonStringForSnippet(mcpPath) << "\",\n"
        << "      \"args\": [\"--workspace\", \"" << EscapeJsonStringForSnippet(wsPath) << "\"],\n"
        << "      \"env\": {\n"
        << "        \"HELA_MCP_PORT\": \"" << port << "\"\n"
        << "      }\n"
        << "    }\n"
        << "  }\n"
        << "}\n";
    return oss.str();
}

} // namespace Hela
