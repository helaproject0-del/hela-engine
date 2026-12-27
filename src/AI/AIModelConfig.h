#pragma once

namespace Hela::AI {

// Central defaults shared by every HELA AI surface. Keep provider selection and
// model names out of individual editor/agent implementations.
enum class ProviderKind {
    GeminiCloud = 0,
    OpenAICompatibleLocal = 1,
    DeterministicFallback = 2
};

struct ModelConfig {
    ProviderKind Provider = ProviderKind::GeminiCloud;
    const char* GeminiModel = "gemini-2.5-flash";
    const char* LocalEndpointUrl = "http://127.0.0.1:11434/v1/chat/completions";
    const char* LocalModel = "qwen2.5-coder:7b";
    int MaxToolSteps = 14;
    bool AttachViewportScreenshot = false;
};

inline constexpr const char* kDefaultGeminiModel = "gemini-2.5-flash";
inline constexpr const char* kDefaultLocalEndpoint = "http://127.0.0.1:11434/v1/chat/completions";
inline constexpr const char* kDefaultLocalModel = "qwen2.5-coder:7b";
inline constexpr int kDefaultMaxToolSteps = 14;

} // namespace Hela::AI
