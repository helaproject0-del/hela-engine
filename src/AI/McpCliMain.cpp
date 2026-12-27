#include "EngineToolDispatcher.h"
#include "McpServer.h"
#include "../Core/Json.h"
#include "../Core/Log.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace Hela;

namespace {

std::filesystem::path GetExeDir() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0) return std::filesystem::current_path();
    return std::filesystem::path(buf).parent_path();
}

void ResolveWorkspaceDirectory(const std::string& explicitWorkspace) {
    std::error_code ec;
    if (!explicitWorkspace.empty()) {
        std::filesystem::path p(explicitWorkspace);
        if (std::filesystem::exists(p, ec) && std::filesystem::is_directory(p, ec)) {
            SetCurrentDirectoryW(p.wstring().c_str());
            return;
        }
    }

    auto hasAssets = [](const std::filesystem::path& dir) {
        std::error_code lec;
        return std::filesystem::exists(dir / "assets", lec) &&
               (std::filesystem::exists(dir / "CMakeLists.txt", lec) ||
                std::filesystem::exists(dir / "HelaEngine.exe", lec));
    };

    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    if (hasAssets(cwd)) return;

    std::filesystem::path probe = GetExeDir();
    for (int i = 0; i < 6; ++i) {
        if (hasAssets(probe)) {
            SetCurrentDirectoryW(probe.wstring().c_str());
            return;
        }
        if (!probe.has_parent_path()) break;
        probe = probe.parent_path();
    }
}

std::filesystem::path FindHelaEngineExe() {
    std::error_code ec;
    const std::filesystem::path exeDir = GetExeDir();
    const std::vector<std::filesystem::path> candidates = {
        exeDir / "HelaEngine.exe",
        std::filesystem::current_path(ec) / "build" / "HelaEngine.exe",
        std::filesystem::current_path(ec) / "HelaEngine.exe"
    };
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c, ec) && std::filesystem::is_regular_file(c, ec)) {
            return c;
        }
    }
    return {};
}

bool IsLiveEditorReachable(int port) {
    int status = 0;
    std::string body;
    return LiveMcpHttpServer::LoopbackHttpGet(port, "/health", status, body, 180) && status == 200;
}

ToolExecutionResult ForwardToolToLiveEditor(int port, const std::string& toolName, const JsonValue& args) {
    auto params = JsonValue::Object();
    params.Set("name", toolName);
    params.Set("arguments", args.IsObject() ? args : JsonValue::Object());

    auto rpc = JsonValue::Object();
    rpc.Set("jsonrpc", "2.0");
    rpc.Set("id", 1);
    rpc.Set("method", "tools/call");
    rpc.Set("params", params);

    int status = 0;
    std::string respBody;
    if (!LiveMcpHttpServer::LoopbackHttpPostJson(port, "/mcp", rpc.Dump(false), status, respBody, 90000) ||
        status != 200) {
        ToolExecutionResult fail;
        fail.Success = false;
        fail.TextSummary = "Failed to communicate with live HelaEngine.exe on port " + std::to_string(port) + ".";
        fail.Data = JsonValue::Object();
        fail.Data.Set("error", fail.TextSummary);
        return fail;
    }

    std::string parseErr;
    JsonValue respJson = JsonValue::Parse(respBody, &parseErr).value_or(JsonValue());
    if (!respJson.IsObject() || !respJson.Has("result")) {
        ToolExecutionResult fail;
        fail.Success = false;
        fail.TextSummary = "Invalid response from live editor: " + respBody.substr(0, 200);
        fail.Data = JsonValue::Object();
        fail.Data.Set("error", fail.TextSummary);
        return fail;
    }

    const JsonValue& callResult = respJson.Get("result");
    ToolExecutionResult out;
    out.Success = !callResult.Get("isError").AsBool(false);
    out.Data = JsonValue::Object();

    const JsonValue& content = callResult.Get("content");
    if (content.IsArray()) {
        for (const auto& item : content.AsArray()) {
            const std::string tp = item.Get("type").AsString();
            if (tp == "text") {
                const std::string fullText = item.Get("text").AsString();
                const size_t nl = fullText.find('\n');
                if (nl != std::string::npos) {
                    out.TextSummary = fullText.substr(0, nl);
                    JsonValue parsedData = JsonValue::Parse(fullText.substr(nl + 1)).value_or(JsonValue());
                    if (!parsedData.IsNull()) out.Data = std::move(parsedData);
                } else {
                    out.TextSummary = fullText;
                }
            } else if (tp == "image") {
                out.ImageBase64 = item.Get("data").AsString();
                out.ImageMimeType = item.Get("mimeType").AsString("image/png");
            }
        }
    }
    return out;
}

ToolDefinition MakeLaunchEditorToolDef() {
    auto props = JsonValue::Object();
    auto scProp = JsonValue::Object();
    scProp.Set("type", "string");
    scProp.Set("description", "Optional relative .hela scene path to open after HelaEngine.exe starts");
    props.Set("scene_path", scProp);

    auto schema = JsonValue::Object();
    schema.Set("type", "object");
    schema.Set("properties", props);

    return {
        "launch_hela_editor",
        "Launch HelaEngine.exe GUI editor with its live 3D viewport & MCP HTTP server enabled if not already running.",
        schema,
        false
    };
}

} // namespace

int main(int argc, char** argv) {
    // 1. Protect the raw MCP stdout pipe BEFORE anything in the engine writes to stdout!
    const int rawStdoutFd = _dup(_fileno(stdout));
    _setmode(rawStdoutFd, _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
    _dup2(_fileno(stderr), _fileno(stdout));
    std::cout.rdbuf(std::cerr.rdbuf());
    Logger::SetRedirectToStdErr(true);

    FILE* mcpOut = _fdopen(rawStdoutFd, "wb");
    if (!mcpOut) return 1;

    std::string explicitWorkspace;
    int port = LiveMcpHttpServer::DEFAULT_PORT;
    bool autoLaunchEditor = true;
    if (const char* envPort = std::getenv("HELA_MCP_PORT"); envPort && envPort[0] != '\0') {
        const int parsed = std::atoi(envPort);
        if (parsed > 0 && parsed <= 65535) port = parsed;
    }
    if (const char* envHeadless = std::getenv("HELA_MCP_HEADLESS"); envHeadless && envHeadless[0] == '1') {
        autoLaunchEditor = false;
    }

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--workspace" && i + 1 < argc) {
            explicitWorkspace = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            const int parsed = std::atoi(argv[++i]);
            if (parsed > 0 && parsed <= 65535) port = parsed;
        } else if (arg == "--headless") {
            autoLaunchEditor = false;
        }
    }

    ResolveWorkspaceDirectory(explicitWorkspace);

    // Ensure child HelaEngine.exe (if spawned) uses the exact same MCP port
    {
        const std::string portStr = std::to_string(port);
        SetEnvironmentVariableA("HELA_MCP_PORT", portStr.c_str());
    }

    // Lazily initialized headless scene used only when HelaEngine.exe is not open.
    std::unique_ptr<Scene> headlessScene;
    EngineToolContext headlessCtx{};
    headlessCtx.IsLiveEditor = false;
    headlessCtx.IsRuntimeInitialized = false;

    auto ensureHeadlessScene = [&]() {
        if (!headlessScene) {
            headlessScene = std::make_unique<Scene>();
            headlessScene->CreateBlankPlaygroundTemplate();
            headlessCtx.ScenePtr = headlessScene.get();
        }
    };

    const std::vector<ToolDefinition> extraTools = { MakeLaunchEditorToolDef() };

    auto launchLiveEditor = [&](const std::string& optionalScene, std::filesystem::path& outExePath, std::string& outErr) -> bool {
        outExePath = FindHelaEngineExe();
        if (outExePath.empty()) {
            outErr = "Could not locate HelaEngine.exe next to HelaMCP.exe or in build/.";
            return false;
        }

        std::wstring cmd = L"\"" + outExePath.wstring() + L"\"";
        if (!optionalScene.empty()) {
            std::string relScene, pathErr;
            if (EngineToolDispatcher::ResolveSafeWorkspacePath(optionalScene, relScene, pathErr)) {
                const int wlen = MultiByteToWideChar(CP_UTF8, 0, relScene.c_str(), -1, nullptr, 0);
                if (wlen > 0) {
                    std::wstring wScene(static_cast<size_t>(wlen), L'\0');
                    MultiByteToWideChar(CP_UTF8, 0, relScene.c_str(), -1, wScene.data(), wlen);
                    wScene.pop_back();
                    cmd += L" \"" + wScene + L"\"";
                }
            }
        }

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWNORMAL;
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        const std::wstring cwdW = std::filesystem::current_path().wstring();
        const BOOL ok = CreateProcessW(
            outExePath.wstring().c_str(),
            cmdBuf.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NEW_PROCESS_GROUP | DETACHED_PROCESS,
            nullptr,
            cwdW.c_str(),
            &si,
            &pi);

        if (!ok) {
            outErr = "CreateProcessW failed with Win32 error " + std::to_string(GetLastError());
            return false;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        for (int attempt = 0; attempt < 60; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (IsLiveEditorReachable(port)) {
                return true;
            }
        }
        outErr = "Launched HelaEngine.exe, but live MCP server did not respond within 15s.";
        return false;
    };

    bool autoLaunchAttempted = false;

    auto execExtra = [&](const std::string& toolName, const JsonValue& args) -> ToolExecutionResult {
        ToolExecutionResult r;
        if (toolName != "launch_hela_editor") {
            r.Success = false;
            r.TextSummary = "Unknown CLI tool: " + toolName;
            return r;
        }

        const std::string optionalScene = args.Get("scene_path").AsString();
        if (IsLiveEditorReachable(port)) {
            if (!optionalScene.empty()) {
                auto loadArgs = JsonValue::Object();
                loadArgs.Set("path", optionalScene);
                return ForwardToolToLiveEditor(port, "load_scene", loadArgs);
            }
            r.Success = true;
            r.Data = JsonValue::Object();
            r.Data.Set("already_running", true);
            r.Data.Set("port", port);
            r.TextSummary = "HelaEngine live MCP editor is already running on port " + std::to_string(port) + ".";
            return r;
        }

        std::filesystem::path exePath;
        std::string launchErr;
        const bool connected = launchLiveEditor(optionalScene, exePath, launchErr);
        if (exePath.empty()) {
            r.Success = false;
            r.Data = JsonValue::Object();
            r.Data.Set("error", launchErr);
            r.TextSummary = "Could not locate HelaEngine.exe.";
            return r;
        }

        r.Success = connected;
        r.Data = JsonValue::Object();
        r.Data.Set("launched", true);
        r.Data.Set("live_connected", connected);
        r.Data.Set("exe", exePath.generic_string());
        r.Data.Set("port", port);
        if (!connected && !launchErr.empty()) r.Data.Set("warning", launchErr);
        r.TextSummary = connected
            ? ("Launched HelaEngine.exe and connected to live MCP port " + std::to_string(port) + ".")
            : launchErr;
        return r;
    };

    auto execTool = [&](const std::string& toolName, const JsonValue& args) -> ToolExecutionResult {
        if (IsLiveEditorReachable(port)) {
            return ForwardToolToLiveEditor(port, toolName, args);
        }
        if (autoLaunchEditor && !autoLaunchAttempted) {
            autoLaunchAttempted = true;
            std::filesystem::path exePath;
            std::string launchErr;
            if (launchLiveEditor("", exePath, launchErr)) {
                return ForwardToolToLiveEditor(port, toolName, args);
            }
        }
        ensureHeadlessScene();
        return EngineToolDispatcher::Execute(toolName, args, headlessCtx);
    };

    std::string line;
    while (std::getline(std::cin, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.empty()) continue;

        bool hasResponse = false;
        const std::string resp = McpProtocolHandler::ProcessJsonRpcMessage(
            line,
            execTool,
            hasResponse,
            &extraTools,
            execExtra);

        if (hasResponse && !resp.empty()) {
            std::fwrite(resp.data(), 1, resp.size(), mcpOut);
            std::fwrite("\n", 1, 1, mcpOut);
            std::fflush(mcpOut);
        }
    }

    std::fclose(mcpOut);
    return 0;
}
