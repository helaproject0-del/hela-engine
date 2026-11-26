#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "../Core/Json.h"

namespace Hela {

class Scene;
class Camera3D;
class Renderer3D;
class AudioEngine;
class ScriptEngine;
class GameplayManager;
class EditorLayer;
class PolyHavenBridge;
class SketchfabBridge;
class GeminiBlueprintSystem;

// Runtime bindings supplied by Engine (live mode) or headless CLI host (offline mode).
struct EngineToolContext {
    Scene* ScenePtr = nullptr;
    Camera3D* CameraPtr = nullptr;
    Renderer3D* RendererPtr = nullptr;
    AudioEngine* AudioPtr = nullptr;
    ScriptEngine* ScriptsPtr = nullptr;
    GameplayManager* GameplayPtr = nullptr;
    EditorLayer* EditorPtr = nullptr;
    PolyHavenBridge* PolyHavenPtr = nullptr;
    SketchfabBridge* SketchfabPtr = nullptr;
    GeminiBlueprintSystem* GeminiPtr = nullptr;
    bool IsLiveEditor = false;
    bool IsRuntimeInitialized = false;
    bool SuppressInternalUndo = false;

    // Optional hooks supplied by Engine for async/frame-synchronized operations.
    std::function<bool(const std::string& outPath, bool includeUI, std::vector<uint8_t>& outPng, int& outW, int& outH, std::string& outErr)> CaptureViewportFn;
    std::function<bool()> EnsureRuntimeInitializedFn;
};

struct ToolDefinition {
    std::string Name;
    std::string Description;
    JsonValue ParametersSchema; // JSON Schema object
    bool ReadOnly = false;
};

struct ToolExecutionResult {
    bool Success = true;
    JsonValue Data;
    std::string TextSummary;
    std::string ImageBase64;
    std::string ImageMimeType;
};

// Unified tool catalog and execution layer shared by BOTH:
//   1. Built-in Gemini API / Local AI Co-Director Agent inside HELA Studio
//   2. External AI Agents (e.g. Antigravity) connecting via HELA MCP Server
class EngineToolDispatcher {
public:
    static const std::vector<ToolDefinition>& GetTools();
    static JsonValue GetGeminiFunctionDeclarations();
    static JsonValue GetOpenAIToolsSchema();
    static JsonValue GetMcpToolsListResult();

    // Converts standard lowercase JSON Schema to strict Gemini v1beta Schema.
    static JsonValue ConvertSchemaForGemini(const JsonValue& schema);

    // Executes a single engine tool synchronously on the caller's thread (must be main/owner thread for live scene).
    static ToolExecutionResult Execute(const std::string& toolName, const JsonValue& args, EngineToolContext& ctx);

    // Resolves a relative project path and ensures it stays inside the workspace root (blocks traversal & sensitive keys).
    static bool ResolveSafeWorkspacePath(const std::string& userPath, std::string& outRelPath, std::string& outError);
};

} // namespace Hela
