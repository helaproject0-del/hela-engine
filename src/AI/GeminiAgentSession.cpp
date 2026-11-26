#include "GeminiAgentSession.h"
#include "../Scene/Scene.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace Hela {
namespace {

std::string SanitizeKey(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) {
        return c == '\r' || c == '\n' || c == '"' || c == '\'' || c == ' ' || c == '\t';
    }), s.end());
    return s;
}

std::filesystem::path GetKeyStoragePath() {
    if (const char* localApp = std::getenv("LOCALAPPDATA"); localApp && localApp[0] != '\0') {
        return std::filesystem::path(localApp) / "HelaEngine" / "gemini_api_key.txt";
    }
    return std::filesystem::path("artifacts") / "gemini_api_key.txt";
}

JsonValue BuildFilteredGeminiDeclarations(bool readOnlyOnly) {
    auto arr = JsonValue::Array();
    for (const auto& t : EngineToolDispatcher::GetTools()) {
        if (readOnlyOnly && !t.ReadOnly) continue;
        auto decl = JsonValue::Object();
        decl.Set("name", t.Name);
        decl.Set("description", t.Description);
        decl.Set("parameters", EngineToolDispatcher::ConvertSchemaForGemini(t.ParametersSchema));
        arr.PushBack(decl);
    }
    return arr;
}

JsonValue BuildFilteredOpenAITools(bool readOnlyOnly) {
    auto arr = JsonValue::Array();
    for (const auto& t : EngineToolDispatcher::GetTools()) {
        if (readOnlyOnly && !t.ReadOnly) continue;
        auto fn = JsonValue::Object();
        fn.Set("name", t.Name);
        fn.Set("description", t.Description);
        fn.Set("parameters", t.ParametersSchema);
        auto item = JsonValue::Object();
        item.Set("type", "function");
        item.Set("function", fn);
        arr.PushBack(item);
    }
    return arr;
}

std::string SummarizeJsonCompact(const JsonValue& v, size_t maxLen = 140) {
    std::string s = v.Dump(false);
    if (s.size() > maxLen) {
        s.resize(maxLen);
        s += "...";
    }
    return s;
}

} // namespace

GeminiAgentSession::GeminiAgentSession() {
    ReloadApiKeyFromStorage();
    AgentChatMessage welcome;
    welcome.MessageRole = AgentChatMessage::Role::Assistant;
    welcome.Mode = AgentMode::Discuss;
    welcome.Timestamp = CurrentTimeStr();
    welcome.Text =
        "Ayubowan! I am **HELA Co-Director**, connected directly to the live HELA 3D Engine.\n"
        "- **Discuss Mode**: Brainstorm game design, inspect scene & Lua scripts, plan architecture safely.\n"
        "- **Build Mode**: Give me a game idea and I will sculpt terrain, spawn 3D models/PolyHaven assets, write & hot-reload Lua scripts, create quests/dialogues/HUDs, set lighting, and verify visually via viewport capture!";
    m_Messages.push_back(std::move(welcome));
}

GeminiAgentSession::~GeminiAgentSession() {
    Shutdown();
}

void GeminiAgentSession::Shutdown() {
    m_ShuttingDown.store(true);
    m_CancelRequested.store(true);

    // Wake any pending tool call waiting for main thread
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        while (!m_PendingTools.empty()) {
            auto req = m_PendingTools.front();
            m_PendingTools.pop_front();
            {
                std::lock_guard<std::mutex> rl(req->Mutex);
                req->Result.Success = false;
                req->Result.TextSummary = "Agent shut down.";
                req->Done = true;
            }
            req->Cv.notify_all();
        }
    }

    std::lock_guard<std::mutex> jl(m_WorkerJoinMutex);
    if (m_WorkerThread.joinable()) {
        m_WorkerThread.join();
    }
}

void GeminiAgentSession::ReloadApiKeyFromStorage() {
    std::string key;
    if (const char* envKey = std::getenv("GEMINI_API_KEY"); envKey && envKey[0] != '\0') {
        key = SanitizeKey(envKey);
    }
    if (key.empty()) {
        const auto p = GetKeyStoragePath();
        std::error_code ec;
        if (std::filesystem::exists(p, ec)) {
            std::ifstream in(p);
            std::string line;
            if (std::getline(in, line)) key = SanitizeKey(line);
        }
    }
    std::lock_guard<std::mutex> lock(m_StateMutex);
    m_ApiKey = std::move(key);
}

void GeminiAgentSession::SetApiKey(const std::string& key) {
    const std::string cleaned = SanitizeKey(key);
    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        m_ApiKey = cleaned;
    }
    std::error_code ec;
    const auto p = GetKeyStoragePath();
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::trunc);
    if (out.is_open()) {
        out << cleaned << "\n";
    }
}

void GeminiAgentSession::SetHttpPostFnForTesting(HttpPostFn fn) {
    std::lock_guard<std::mutex> lock(m_StateMutex);
    m_HttpPostOverride = std::move(fn);
}

std::string GeminiAgentSession::CurrentTimeStr() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &tt);
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%H:%M:%S");
    return oss.str();
}

void GeminiAgentSession::SetLiveStatus(const std::string& status) {
    std::lock_guard<std::mutex> lock(m_StateMutex);
    m_LiveStatus = status;
}

std::string GeminiAgentSession::GetLiveStatus() const {
    std::lock_guard<std::mutex> lock(m_StateMutex);
    return m_LiveStatus;
}

std::vector<AgentChatMessage> GeminiAgentSession::GetMessagesSnapshot() const {
    std::lock_guard<std::mutex> lock(m_StateMutex);
    return m_Messages;
}

std::vector<AgentToolTrace> GeminiAgentSession::GetLiveTracesSnapshot() const {
    std::lock_guard<std::mutex> lock(m_StateMutex);
    return m_LiveTraces;
}

bool GeminiAgentSession::IsToolReadOnly(const std::string& toolName) {
    for (const auto& t : EngineToolDispatcher::GetTools()) {
        if (t.Name == toolName) return t.ReadOnly;
    }
    return false;
}

void GeminiAgentSession::ClearConversation() {
    if (m_Busy.load()) return;
    std::lock_guard<std::mutex> lock(m_StateMutex);
    m_Messages.clear();
    m_LiveTraces.clear();
    m_GeminiContents.clear();
    m_OpenAIMessages.clear();
    m_CanUndoLastBuild.store(false);
    m_LiveStatus = "Conversation cleared.";
}

void GeminiAgentSession::CancelActiveTurn() {
    m_CancelRequested.store(true);
    SetLiveStatus("Cancelling...");
}

std::string GeminiAgentSession::BuildSystemPrompt(const AgentConfig& cfg) const {
    if (cfg.Mode == AgentMode::Discuss) {
        return
            "You are HELA Co-Director, an expert AAA 3D game architect embedded inside HELA Engine.\n"
            "CURRENT MODE: DISCUSS MODE (Read-only analysis & conversation).\n"
            "- Help the user brainstorm game design, level layout, combat loops, Lua scripting, optimization, and asset plans.\n"
            "- If the user asks about the current scene or project files, call read-only inspection tools (`get_scene_overview`, `list_project_assets`, `read_project_file`, `get_lua_api_reference`, `read_logs`, `capture_viewport_screenshot`).\n"
            "- Do NOT attempt scene mutations; if the user wants edits applied, outline a concise build plan and tell them they can switch to Build Mode to execute it.\n"
            "- Reply clearly in the same language style the user uses (English, Sinhala, or Singlish).";
    }

    return
        "You are HELA Autonomous Game Builder running inside the live HELA 3D Engine.\n"
        "CURRENT MODE: BUILD MODE (Full read/write 3D engine & scripting tools enabled).\n"
        "Workflow best practices:\n"
        "1. When creating or expanding a game/level, FIRST inspect the scene (`get_scene_overview` or `get_engine_status`) and `list_project_assets` / `search_polyhaven_assets` so you reuse existing models & templates well.\n"
        "2. Use `batch_spawn_entities` to place architecture, props, cover, lights, enemies, and interactive items in fast batches, using `snap_to_ground: true` on terrain.\n"
        "3. Before writing Lua gameplay scripts, call `get_lua_api_reference` if unsure of any `hela.*` or `self:*` API. Callbacks MUST be named `OnStart(self)`, `OnUpdate(self, dt)`, `OnInteract(self)`, `OnDamage(self, amt, hp)`, `OnTriggerEnter(self, other)`.\n"
        "4. You can build complete playable games: procedural terrain (`setup_terrain`/`sculpt_terrain`), water (`configure_water`), foliage (`scatter_foliage`), PolyHaven CC0 3D models (`download_and_spawn_polyhaven_asset`), PBR materials (`create_material`), branching dialogues (`create_dialogue`), quests (`create_quest`), HUD (`configure_hud`), and lighting/weather (`set_world_settings`).\n"
        "5. After building major visuals, position the camera (`set_camera`) and call `capture_viewport_screenshot` to visually inspect your own work and fix floating objects, darkness, or framing issues, plus `read_logs` to verify zero Lua errors.\n"
        "6. Keep your final summary concise, stating only actions/results actually observed from tool outputs.";
}

HttpUtility::HttpResponse GeminiAgentSession::CallHttpPost(const std::string& url,
                                                           const std::string& jsonBody,
                                                           const std::string& headers) const {
    if (m_HttpPostOverride) {
        return m_HttpPostOverride(url, jsonBody, headers);
    }
    return HttpUtility::HttpPostJsonDetailed(url, jsonBody, headers, 60000);
}

ToolExecutionResult GeminiAgentSession::InvokeToolBlocking(const std::string& toolName,
                                                           const JsonValue& args,
                                                           bool allowCheckpoint) {
    if (m_ShuttingDown.load() || m_CancelRequested.load()) {
        ToolExecutionResult cancel;
        cancel.Success = false;
        cancel.TextSummary = "Cancelled.";
        return cancel;
    }

    auto req = std::make_shared<PendingToolRequest>();
    req->ToolName = toolName;
    req->Args = args;
    req->CaptureUndoCheckpoint = allowCheckpoint;

    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        m_PendingTools.push_back(req);
    }

    std::unique_lock<std::mutex> ul(req->Mutex);
    req->Cv.wait(ul, [&]() { return req->Done || m_ShuttingDown.load(); });
    return req->Result;
}

void GeminiAgentSession::PumpMainThread(EngineToolContext& ctx) {
    for (;;) {
        std::shared_ptr<PendingToolRequest> req;
        {
            std::lock_guard<std::mutex> lock(m_QueueMutex);
            if (m_PendingTools.empty()) break;
            req = m_PendingTools.front();
            m_PendingTools.pop_front();
        }

        if (req->CaptureUndoCheckpoint && ctx.ScenePtr && !m_BuildUndoPushedThisTurn && !IsToolReadOnly(req->ToolName)) {
            ctx.ScenePtr->PushUndoState();
            m_BuildUndoPushedThisTurn = true;
            m_CanUndoLastBuild.store(true);
        }

        const bool prevSuppress = ctx.SuppressInternalUndo;
        if (m_BuildUndoPushedThisTurn) {
            ctx.SuppressInternalUndo = true;
        }
        ToolExecutionResult result = EngineToolDispatcher::Execute(req->ToolName, req->Args, ctx);
        ctx.SuppressInternalUndo = prevSuppress;

        {
            std::lock_guard<std::mutex> rl(req->Mutex);
            req->Result = std::move(result);
            req->Done = true;
        }
        req->Cv.notify_all();
    }
}

bool GeminiAgentSession::SendUserPrompt(const std::string& prompt) {
    if (prompt.empty() || m_Busy.load()) return false;

    AgentConfig cfgSnapshot;
    std::string apiKeySnapshot;
    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        cfgSnapshot = m_Config;
        apiKeySnapshot = m_ApiKey;
    }

    if (cfgSnapshot.Provider == AgentProvider::GeminiCloud && apiKeySnapshot.empty() && !m_HttpPostOverride) {
        AgentChatMessage err;
        err.MessageRole = AgentChatMessage::Role::Error;
        err.Timestamp = CurrentTimeStr();
        err.Text = "Gemini API Key is not set. Paste your API key in Settings or set GEMINI_API_KEY, or switch Provider to Local Ollama (OpenAI-Compatible).";
        std::lock_guard<std::mutex> lock(m_StateMutex);
        m_Messages.push_back(std::move(err));
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        AgentChatMessage um;
        um.MessageRole = AgentChatMessage::Role::User;
        um.Mode = cfgSnapshot.Mode;
        um.Timestamp = CurrentTimeStr();
        um.Text = prompt;
        m_Messages.push_back(std::move(um));
        m_LiveTraces.clear();
        m_LiveStatus = (cfgSnapshot.Mode == AgentMode::Build) ? "Co-Director building..." : "Co-Director thinking...";
    }

    m_BuildUndoPushedThisTurn = false;
    m_CancelRequested.store(false);
    m_CurrentStep.store(0);
    m_Busy.store(true);

    std::lock_guard<std::mutex> jl(m_WorkerJoinMutex);
    if (m_WorkerThread.joinable()) m_WorkerThread.join();
    m_WorkerThread = std::thread(&GeminiAgentSession::ExecuteWorkerTurn, this, prompt, cfgSnapshot, apiKeySnapshot);
    return true;
}

void GeminiAgentSession::ExecuteWorkerTurn(std::string prompt, AgentConfig cfgSnapshot, std::string apiKeySnapshot) {
    auto execViaMain = [this, &cfgSnapshot](const std::string& toolName, const JsonValue& args) -> ToolExecutionResult {
        if (cfgSnapshot.Mode == AgentMode::Discuss && !IsToolReadOnly(toolName)) {
            ToolExecutionResult denied;
            denied.Success = false;
            denied.TextSummary = "Tool '" + toolName + "' is disabled in Discuss Mode. Switch to Build Mode to modify the engine.";
            denied.Data = JsonValue::Object();
            denied.Data.Set("error", denied.TextSummary);
            return denied;
        }
        return InvokeToolBlocking(toolName, args, cfgSnapshot.AutoCreateUndoCheckpoint);
    };

    AgentChatMessage reply = (cfgSnapshot.Provider == AgentProvider::GeminiCloud)
        ? RunGeminiLoop(prompt, cfgSnapshot, apiKeySnapshot, execViaMain)
        : RunOpenAILoop(prompt, cfgSnapshot, execViaMain);

    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        m_Messages.push_back(std::move(reply));
        m_LiveStatus = m_CancelRequested.load() ? "Cancelled." : "Ready";
    }
    m_Busy.store(false);
}

AgentChatMessage GeminiAgentSession::RunTurnSynchronouslyForTesting(const std::string& prompt, EngineToolContext& ctx) {
    AgentConfig cfgSnapshot;
    std::string apiKeySnapshot;
    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        cfgSnapshot = m_Config;
        apiKeySnapshot = m_ApiKey;
        AgentChatMessage um;
        um.MessageRole = AgentChatMessage::Role::User;
        um.Mode = cfgSnapshot.Mode;
        um.Timestamp = CurrentTimeStr();
        um.Text = prompt;
        m_Messages.push_back(std::move(um));
        m_LiveTraces.clear();
    }

    m_BuildUndoPushedThisTurn = false;
    m_CancelRequested.store(false);
    m_CurrentStep.store(0);

    auto directExec = [this, &cfgSnapshot, &ctx](const std::string& toolName, const JsonValue& args) -> ToolExecutionResult {
        if (cfgSnapshot.Mode == AgentMode::Discuss && !IsToolReadOnly(toolName)) {
            ToolExecutionResult denied;
            denied.Success = false;
            denied.TextSummary = "Mutation blocked in Discuss Mode.";
            denied.Data = JsonValue::Object();
            denied.Data.Set("error", denied.TextSummary);
            return denied;
        }
        if (cfgSnapshot.AutoCreateUndoCheckpoint && ctx.ScenePtr && !m_BuildUndoPushedThisTurn && !IsToolReadOnly(toolName)) {
            ctx.ScenePtr->PushUndoState();
            m_BuildUndoPushedThisTurn = true;
            m_CanUndoLastBuild.store(true);
        }
        const bool prev = ctx.SuppressInternalUndo;
        if (m_BuildUndoPushedThisTurn) ctx.SuppressInternalUndo = true;
        ToolExecutionResult res = EngineToolDispatcher::Execute(toolName, args, ctx);
        ctx.SuppressInternalUndo = prev;
        return res;
    };

    AgentChatMessage reply = (cfgSnapshot.Provider == AgentProvider::GeminiCloud)
        ? RunGeminiLoop(prompt, cfgSnapshot, apiKeySnapshot, directExec)
        : RunOpenAILoop(prompt, cfgSnapshot, directExec);

    std::lock_guard<std::mutex> lock(m_StateMutex);
    m_Messages.push_back(reply);
    return reply;
}

AgentChatMessage GeminiAgentSession::RunGeminiLoop(
    const std::string& prompt,
    const AgentConfig& cfg,
    const std::string& apiKey,
    const std::function<ToolExecutionResult(const std::string&, const JsonValue&)>& execFn) {

    AgentChatMessage reply;
    reply.MessageRole = AgentChatMessage::Role::Assistant;
    reply.Mode = cfg.Mode;
    reply.Timestamp = CurrentTimeStr();

    std::vector<JsonValue> contentsCopy;
    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        contentsCopy = m_GeminiContents;
    }

    // Build initial user message parts (optionally include live viewport image)
    auto userParts = JsonValue::Array();
    {
        auto txtPart = JsonValue::Object();
        txtPart.Set("text", prompt);
        userParts.PushBack(txtPart);
    }
    if (cfg.AutoAttachViewportScreenshot) {
        auto snap = execFn("capture_viewport_screenshot", JsonValue::Object());
        if (snap.Success && !snap.ImageBase64.empty()) {
            auto inlineData = JsonValue::Object();
            inlineData.Set("mimeType", snap.ImageMimeType.empty() ? "image/png" : snap.ImageMimeType);
            inlineData.Set("data", snap.ImageBase64);
            auto imgPart = JsonValue::Object();
            imgPart.Set("inlineData", inlineData);
            userParts.PushBack(imgPart);
        }
    }

    auto userTurn = JsonValue::Object();
    userTurn.Set("role", "user");
    userTurn.Set("parts", userParts);
    contentsCopy.push_back(std::move(userTurn));

    const std::string modelName = cfg.GeminiModel.empty() ? "gemini-2.5-flash" : cfg.GeminiModel;
    const std::string endpoint = "https://generativelanguage.googleapis.com/v1beta/models/" + modelName + ":generateContent";
    const std::string headers = "x-goog-api-key: " + apiKey + "\r\n";

    auto sysPart = JsonValue::Object();
    sysPart.Set("text", BuildSystemPrompt(cfg));
    auto sysInst = JsonValue::Object();
    sysInst.Set("parts", JsonValue::Array({ sysPart }));

    auto toolEntry = JsonValue::Object();
    toolEntry.Set("functionDeclarations", BuildFilteredGeminiDeclarations(cfg.Mode == AgentMode::Discuss));
    auto toolsArr = JsonValue::Array({ toolEntry });

    auto fcCfg = JsonValue::Object();
    fcCfg.Set("mode", "AUTO");
    auto toolCfg = JsonValue::Object();
    toolCfg.Set("functionCallingConfig", fcCfg);

    const int maxSteps = std::clamp(cfg.MaxToolSteps, 1, 32);
    std::string finalText;

    for (int step = 0; step < maxSteps; ++step) {
        if (m_CancelRequested.load() || m_ShuttingDown.load()) {
            finalText = "[Cancelled by user]";
            break;
        }
        m_CurrentStep.store(step + 1);
        SetLiveStatus("Calling Gemini (" + modelName + ") step " + std::to_string(step + 1) + "...");

        auto contentsArr = JsonValue::Array();
        for (const auto& c : contentsCopy) contentsArr.PushBack(c);

        auto reqBody = JsonValue::Object();
        reqBody.Set("systemInstruction", sysInst);
        reqBody.Set("contents", contentsArr);
        reqBody.Set("tools", toolsArr);
        reqBody.Set("toolConfig", toolCfg);

        auto genCfg = JsonValue::Object();
        genCfg.Set("temperature", (cfg.Mode == AgentMode::Build) ? 0.35 : 0.7);
        reqBody.Set("generationConfig", genCfg);

        const HttpUtility::HttpResponse resp = CallHttpPost(endpoint, reqBody.Dump(false), headers);
        if (!resp.TransportOk || resp.StatusCode < 200 || resp.StatusCode >= 300) {
            reply.MessageRole = AgentChatMessage::Role::Error;
            std::string errMsg = "Gemini HTTP error";
            if (resp.StatusCode != 0) errMsg += " (" + std::to_string(resp.StatusCode) + ")";
            if (!resp.Error.empty()) errMsg += ": " + resp.Error;
            if (!resp.Body.empty()) {
                JsonValue errJson = JsonValue::Parse(resp.Body).value_or(JsonValue());
                const std::string apiErr = errJson.Get("error").Get("message").AsString();
                if (!apiErr.empty()) errMsg += " - " + apiErr;
            }
            reply.Text = errMsg;
            return reply;
        }

        std::string parseErr;
        JsonValue respJson = JsonValue::Parse(resp.Body, &parseErr).value_or(JsonValue());
        if (!respJson.IsObject()) {
            reply.MessageRole = AgentChatMessage::Role::Error;
            reply.Text = "Invalid JSON response from Gemini: " + parseErr;
            return reply;
        }

        const JsonValue& cands = respJson.Get("candidates");
        if (!cands.IsArray() || cands.Size() == 0) {
            reply.MessageRole = AgentChatMessage::Role::Error;
            reply.Text = "Gemini returned no candidates: " + SummarizeJsonCompact(respJson, 220);
            return reply;
        }

        const JsonValue& modelContent = cands.At(0).Get("content");
        const JsonValue& parts = modelContent.Get("parts");
        if (!parts.IsArray()) {
            finalText = "Gemini returned empty parts.";
            break;
        }

        // Preserve exact model turn (including thoughtSignature fields required by Gemini 2.5)
        contentsCopy.push_back(modelContent);

        std::vector<JsonValue> pendingCalls;
        std::string stepText;
        for (const auto& part : parts.AsArray()) {
            if (part.Has("functionCall") && part.Get("functionCall").IsObject()) {
                pendingCalls.push_back(part.Get("functionCall"));
            } else if (part.Has("text") && !part.Get("thought").AsBool(false)) {
                if (!stepText.empty()) stepText += "\n";
                stepText += part.Get("text").AsString();
            }
        }

        if (pendingCalls.empty()) {
            finalText = stepText.empty() ? "Done." : stepText;
            break;
        }

        auto responseParts = JsonValue::Array();
        std::vector<std::string> attachedImages;
        for (const auto& fc : pendingCalls) {
            if (m_CancelRequested.load() || m_ShuttingDown.load()) break;

            const std::string toolName = fc.Get("name").AsString();
            const JsonValue& toolArgs = fc.Has("args") ? fc.Get("args") : JsonValue::Object();
            SetLiveStatus("Executing tool: " + toolName + "...");

            const ToolExecutionResult res = execFn(toolName, toolArgs);

            AgentToolTrace trace;
            trace.ToolName = toolName;
            trace.ArgsSummary = SummarizeJsonCompact(toolArgs, 100);
            trace.ResultSummary = res.TextSummary;
            trace.Success = res.Success;
            trace.StepIndex = step + 1;
            reply.ToolTraces.push_back(trace);
            {
                std::lock_guard<std::mutex> lock(m_StateMutex);
                m_LiveTraces.push_back(trace);
            }

            auto resultWrapper = JsonValue::Object();
            resultWrapper.Set("ok", res.Success);
            resultWrapper.Set("summary", res.TextSummary);
            resultWrapper.Set("data", res.Data);

            auto fnResp = JsonValue::Object();
            fnResp.Set("name", toolName);
            fnResp.Set("response", resultWrapper);

            auto partObj = JsonValue::Object();
            partObj.Set("functionResponse", fnResp);
            responseParts.PushBack(partObj);

            if (res.Success && !res.ImageBase64.empty()) {
                attachedImages.push_back(res.ImageBase64);
            }
        }

        for (const auto& b64 : attachedImages) {
            auto inlineData = JsonValue::Object();
            inlineData.Set("mimeType", "image/png");
            inlineData.Set("data", b64);
            auto imgPart = JsonValue::Object();
            imgPart.Set("inlineData", inlineData);
            responseParts.PushBack(imgPart);
        }

        auto fnTurn = JsonValue::Object();
        fnTurn.Set("role", "user");
        fnTurn.Set("parts", responseParts);
        contentsCopy.push_back(std::move(fnTurn));

        if (step + 1 == maxSteps) {
            finalText = stepText.empty()
                ? ("Reached max tool step limit (" + std::to_string(maxSteps) + "). Completed " + std::to_string(reply.ToolTraces.size()) + " tool calls.")
                : stepText;
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        m_GeminiContents = std::move(contentsCopy);
    }

    reply.Text = finalText;
    return reply;
}

AgentChatMessage GeminiAgentSession::RunOpenAILoop(
    const std::string& prompt,
    const AgentConfig& cfg,
    const std::function<ToolExecutionResult(const std::string&, const JsonValue&)>& execFn) {

    AgentChatMessage reply;
    reply.MessageRole = AgentChatMessage::Role::Assistant;
    reply.Mode = cfg.Mode;
    reply.Timestamp = CurrentTimeStr();

    std::vector<JsonValue> msgsCopy;
    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        msgsCopy = m_OpenAIMessages;
    }

    if (msgsCopy.empty()) {
        auto sysMsg = JsonValue::Object();
        sysMsg.Set("role", "system");
        sysMsg.Set("content", BuildSystemPrompt(cfg));
        msgsCopy.push_back(std::move(sysMsg));
    }

    {
        auto um = JsonValue::Object();
        um.Set("role", "user");
        um.Set("content", prompt);
        msgsCopy.push_back(std::move(um));
    }

    const std::string endpoint = cfg.LocalEndpointUrl.empty()
        ? "http://127.0.0.1:11434/v1/chat/completions"
        : cfg.LocalEndpointUrl;
    const std::string model = cfg.LocalModel.empty() ? "qwen2.5-coder:7b" : cfg.LocalModel;
    std::string headers;
    if (!cfg.LocalApiKey.empty()) {
        headers = "Authorization: Bearer " + cfg.LocalApiKey + "\r\n";
    }

    const JsonValue toolsArr = BuildFilteredOpenAITools(cfg.Mode == AgentMode::Discuss);
    const int maxSteps = std::clamp(cfg.MaxToolSteps, 1, 32);
    std::string finalText;

    for (int step = 0; step < maxSteps; ++step) {
        if (m_CancelRequested.load() || m_ShuttingDown.load()) {
            finalText = "[Cancelled by user]";
            break;
        }
        m_CurrentStep.store(step + 1);
        SetLiveStatus("Calling Local/OpenAI (" + model + ") step " + std::to_string(step + 1) + "...");

        auto msgsJson = JsonValue::Array();
        for (const auto& m : msgsCopy) msgsJson.PushBack(m);

        auto reqBody = JsonValue::Object();
        reqBody.Set("model", model);
        reqBody.Set("messages", msgsJson);
        reqBody.Set("tools", toolsArr);
        reqBody.Set("temperature", (cfg.Mode == AgentMode::Build) ? 0.3 : 0.7);

        const HttpUtility::HttpResponse resp = CallHttpPost(endpoint, reqBody.Dump(false), headers);
        if (!resp.TransportOk || resp.StatusCode < 200 || resp.StatusCode >= 300) {
            reply.MessageRole = AgentChatMessage::Role::Error;
            std::string errMsg = "Endpoint HTTP error";
            if (resp.StatusCode != 0) errMsg += " (" + std::to_string(resp.StatusCode) + ")";
            if (!resp.Error.empty()) errMsg += ": " + resp.Error;
            reply.Text = errMsg;
            return reply;
        }

        std::string parseErr;
        JsonValue respJson = JsonValue::Parse(resp.Body, &parseErr).value_or(JsonValue());
        const JsonValue& choices = respJson.Get("choices");
        if (!choices.IsArray() || choices.Size() == 0) {
            reply.MessageRole = AgentChatMessage::Role::Error;
            reply.Text = "Endpoint returned no choices: " + SummarizeJsonCompact(respJson, 220);
            return reply;
        }

        const JsonValue& msg = choices.At(0).Get("message");
        msgsCopy.push_back(msg);

        const JsonValue& toolCalls = msg.Get("tool_calls");
        if (!toolCalls.IsArray() || toolCalls.Size() == 0) {
            finalText = msg.Get("content").AsString("Done.");
            break;
        }

        for (const auto& tc : toolCalls.AsArray()) {
            if (m_CancelRequested.load() || m_ShuttingDown.load()) break;

            const std::string callId = tc.Get("id").AsString();
            const JsonValue& fnObj = tc.Get("function");
            const std::string toolName = fnObj.Get("name").AsString();

            JsonValue argsJson = JsonValue::Object();
            const JsonValue& rawArgs = fnObj.Get("arguments");
            if (rawArgs.IsObject()) {
                argsJson = rawArgs;
            } else if (rawArgs.IsString() && !rawArgs.AsString().empty()) {
                JsonValue parsed = JsonValue::Parse(rawArgs.AsString()).value_or(JsonValue());
                if (parsed.IsObject()) argsJson = parsed;
            }

            SetLiveStatus("Executing tool: " + toolName + "...");
            const ToolExecutionResult res = execFn(toolName, argsJson);

            AgentToolTrace trace;
            trace.ToolName = toolName;
            trace.ArgsSummary = SummarizeJsonCompact(argsJson, 100);
            trace.ResultSummary = res.TextSummary;
            trace.Success = res.Success;
            trace.StepIndex = step + 1;
            reply.ToolTraces.push_back(trace);
            {
                std::lock_guard<std::mutex> lock(m_StateMutex);
                m_LiveTraces.push_back(trace);
            }

            auto toolMsg = JsonValue::Object();
            toolMsg.Set("role", "tool");
            if (!callId.empty()) toolMsg.Set("tool_call_id", callId);
            toolMsg.Set("name", toolName);

            auto contentObj = JsonValue::Object();
            contentObj.Set("ok", res.Success);
            contentObj.Set("summary", res.TextSummary);
            contentObj.Set("data", res.Data);
            toolMsg.Set("content", contentObj.Dump(false));
            msgsCopy.push_back(std::move(toolMsg));
        }

        if (step + 1 == maxSteps) {
            finalText = "Reached max tool step limit (" + std::to_string(maxSteps) + "). Executed " + std::to_string(reply.ToolTraces.size()) + " tools.";
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_StateMutex);
        m_OpenAIMessages = std::move(msgsCopy);
    }

    reply.Text = finalText;
    return reply;
}

} // namespace Hela
