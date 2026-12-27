#include "EditorLayer.h"
#include "../AI/GeminiAgentSession.h"
#include "../AI/McpServer.h"
#include "../Renderer/Camera.h"
#include "../Scene/Scene.h"

#include <imgui.h>
#include <filesystem>
#include <cstring>

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

namespace Hela {
namespace {

std::string ResolveHelaMcpExePathForUi() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::error_code ec;
    if (len > 0) {
        const std::filesystem::path exeDir = std::filesystem::path(buf).parent_path();
        const std::filesystem::path candidate = exeDir / "HelaMCP.exe";
        if (std::filesystem::exists(candidate, ec)) {
            return candidate.generic_string();
        }
        return (exeDir / "HelaMCP.exe").generic_string();
    }
    return (std::filesystem::current_path(ec) / "build" / "HelaMCP.exe").generic_string();
}

} // namespace

void EditorLayer::DrawMcpQuickBanner(Scene*) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.11f, 0.16f, 0.95f));
    if (ImGui::BeginChild("AICoDirectorBanner", ImVec2(0, 62), true)) {
        const bool mcpUp = (m_McpServer && m_McpServer->IsRunning());
        if (mcpUp) {
            ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.55f, 1.0f),
                               ICON_FA_BOLT " Antigravity MCP LIVE: 127.0.0.1:%d (%llu calls)",
                               m_McpServer->GetPort(),
                               static_cast<unsigned long long>(m_McpServer->GetRequestCount()));
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.25f, 1.0f), ICON_FA_BOLT " MCP Server Offline");
        }

        if (ImGui::Button(ICON_FA_MAGIC " Open AI Co-Director Studio (Discuss / Full Game Build)")) {
            m_ShowAICoDirectorWindow = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_COPY " Copy Antigravity MCP Config")) {
            const int port = mcpUp ? m_McpServer->GetPort() : LiveMcpHttpServer::DEFAULT_PORT;
            std::error_code ec;
            const std::string ws = std::filesystem::current_path(ec).generic_string();
            const std::string cfg = LiveMcpHttpServer::BuildAntigravityConfigJson(ResolveHelaMcpExePathForUi(), ws, port);
            ImGui::SetClipboardText(cfg.c_str());
            ShowStatusMessage("Copied Antigravity mcp_config.json snippet to clipboard!");
        }
        ImGui::SameLine();
        if (ImGui::Button("Setup Guide")) {
            m_ShowAICoDirectorWindow = true;
            m_ShowMcpSetupPopup = true;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void EditorLayer::DrawAICoDirectorWindow(Scene* scene, Camera3D&) {
    if (!m_ShowAICoDirectorWindow) return;

    ImGui::SetNextWindowSize(ImVec2(640, 740), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_MAGIC " HELA AI Co-Director (Gemini & Antigravity MCP)", &m_ShowAICoDirectorWindow)) {
        ImGui::End();
        return;
    }

    // -------------------------------------------------------------------------
    // Top Status & Mode Bar
    // -------------------------------------------------------------------------
    const bool mcpUp = (m_McpServer && m_McpServer->IsRunning());
    if (mcpUp) {
        ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.55f, 1.0f),
                           ICON_FA_BOLT " MCP Live 127.0.0.1:%d | Req: %llu",
                           m_McpServer->GetPort(),
                           static_cast<unsigned long long>(m_McpServer->GetRequestCount()));
        const std::string lastTool = m_McpServer->GetLastToolName();
        if (!lastTool.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(Last MCP tool: %s)", lastTool.c_str());
        }
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), ICON_FA_BOLT " MCP Inactive");
    }

    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 190.0f);
    if (ImGui::SmallButton(ICON_FA_COPY " Antigravity MCP Config")) {
        m_ShowMcpSetupPopup = true;
        const int port = mcpUp ? m_McpServer->GetPort() : LiveMcpHttpServer::DEFAULT_PORT;
        std::error_code ec;
        const std::string cfg = LiveMcpHttpServer::BuildAntigravityConfigJson(
            ResolveHelaMcpExePathForUi(), std::filesystem::current_path(ec).generic_string(), port);
        ImGui::SetClipboardText(cfg.c_str());
        ShowStatusMessage("Copied Antigravity MCP config JSON!");
    }

    if (m_ShowMcpSetupPopup) {
        ImGui::OpenPopup("Antigravity MCP Integration");
        m_ShowMcpSetupPopup = false;
    }
    if (ImGui::BeginPopupModal("Antigravity MCP Integration", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const int port = mcpUp ? m_McpServer->GetPort() : LiveMcpHttpServer::DEFAULT_PORT;
        std::error_code ec;
        const std::string cfg = LiveMcpHttpServer::BuildAntigravityConfigJson(
            ResolveHelaMcpExePathForUi(), std::filesystem::current_path(ec).generic_string(), port);

        ImGui::TextWrapped(
            "Connect PC-installed Antigravity (or any MCP client) to control HELA Engine live!\n"
            "Paste the JSON below into %%USERPROFILE%%/.gemini/config/mcp_config.json\n"
            "(or %%USERPROFILE%%/.gemini/antigravity/mcp_config.json for legacy IDE builds):");

        std::vector<char> buf(cfg.begin(), cfg.end());
        buf.push_back('\0');
        ImGui::InputTextMultiline("##McpCfgPreview", buf.data(), buf.size(),
                                  ImVec2(560, 175), ImGuiInputTextFlags_ReadOnly);

        if (ImGui::Button(ICON_FA_COPY " Copy to Clipboard")) {
            ImGui::SetClipboardText(cfg.c_str());
            ShowStatusMessage("Copied Antigravity MCP config!");
        }
        ImGui::SameLine();
        if (ImGui::Button("Close")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!m_GeminiAgent) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                           "Co-Director runtime unavailable in standalone game mode.");
        ImGui::End();
        return;
    }

    auto& cfg = m_GeminiAgent->GetConfig();
    const bool busy = m_GeminiAgent->IsBusy();

    // -------------------------------------------------------------------------
    // Discuss vs Autonomous Build Toggle + Action Buttons
    // -------------------------------------------------------------------------
    ImGui::Separator();
    ImGui::BeginDisabled(busy);
    if (ImGui::RadioButton(ICON_FA_INFO_CIRCLE " Discuss (Plan / Read-Only)", cfg.Mode == AgentMode::Discuss)) {
        cfg.Mode = AgentMode::Discuss;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(ICON_FA_CUBES " Build Agent (Full 3D Engine Control)", cfg.Mode == AgentMode::Build)) {
        cfg.Mode = AgentMode::Build;
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_UNDO " Undo AI Build")) {
        if (scene && scene->Undo()) {
            ShowStatusMessage("Reverted last AI build checkpoint.");
        } else {
            ShowStatusMessage("Nothing to undo.");
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_TRASH " New Chat") && !busy) {
        m_GeminiAgent->ClearConversation();
    }

    // -------------------------------------------------------------------------
    // Collapsible Model / Provider / Key Settings
    // -------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("AI Provider, Gemini Key & Local LLM Settings",
                                (!m_GeminiAgent->HasApiKey() && cfg.Provider == AgentProvider::GeminiCloud)
                                    ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
        ImGui::BeginDisabled(busy);
        int provIdx = (cfg.Provider == AgentProvider::GeminiCloud) ? 0 : 1;
        if (ImGui::RadioButton("Google Gemini Cloud API", provIdx == 0)) provIdx = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("Local / OpenAI-Compatible (Ollama Free Unlimited)", provIdx == 1)) provIdx = 1;
        cfg.Provider = (provIdx == 0) ? AgentProvider::GeminiCloud : AgentProvider::OpenAICompatible;

        if (cfg.Provider == AgentProvider::GeminiCloud) {
            char keyBuf[256]{};
            strncpy_s(keyBuf, m_GeminiAgent->GetApiKey().c_str(), sizeof(keyBuf) - 1);
            if (ImGui::InputText("Gemini API Key", keyBuf, sizeof(keyBuf), ImGuiInputTextFlags_Password)) {
                m_GeminiAgent->SetApiKey(keyBuf);
                if (m_GeminiAI) m_GeminiAI->SetApiKey(keyBuf);
            }
            if (m_GeminiAgent->HasApiKey()) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.45f, 1.0f), ICON_FA_CHECK " Ready");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f),
                                   "Stored only in %%LOCALAPPDATA%%/HelaEngine/gemini_api_key.txt (or set GEMINI_API_KEY).");
            }

            const char* modelPresets[] = { "gemini-2.5-flash", "gemini-2.5-pro", "gemini-2.0-flash" };
            int curPreset = 0;
            for (int i = 0; i < 3; ++i) {
                if (cfg.GeminiModel == modelPresets[i]) curPreset = i;
            }
            if (ImGui::Combo("Gemini Model", &curPreset, modelPresets, 3)) {
                cfg.GeminiModel = modelPresets[curPreset];
            }
        } else {
            strncpy_s(m_LocalUrlBuffer, cfg.LocalEndpointUrl.c_str(), sizeof(m_LocalUrlBuffer) - 1);
            if (ImGui::InputText("Chat Completions URL", m_LocalUrlBuffer, sizeof(m_LocalUrlBuffer))) {
                cfg.LocalEndpointUrl = m_LocalUrlBuffer;
            }
            strncpy_s(m_LocalModelBuffer, cfg.LocalModel.c_str(), sizeof(m_LocalModelBuffer) - 1);
            if (ImGui::InputText("Model Name", m_LocalModelBuffer, sizeof(m_LocalModelBuffer))) {
                cfg.LocalModel = m_LocalModelBuffer;
            }
            strncpy_s(m_LocalKeyBuffer, cfg.LocalApiKey.c_str(), sizeof(m_LocalKeyBuffer) - 1);
            if (ImGui::InputText("Bearer Key (Optional)", m_LocalKeyBuffer, sizeof(m_LocalKeyBuffer), ImGuiInputTextFlags_Password)) {
                cfg.LocalApiKey = m_LocalKeyBuffer;
            }
        }

        ImGui::Checkbox("Auto-Attach Viewport PNG on Prompt", &cfg.AutoAttachViewportScreenshot);
        ImGui::SameLine();
        ImGui::SliderInt("Max Tool Steps", &cfg.MaxToolSteps, 2, 24);
        ImGui::EndDisabled();
    }

    // Starter Full-Game Quick Prompts
    ImGui::TextDisabled("Quick Starters:");
    auto starterChip = [&](const char* label, const char* promptText) {
        ImGui::SameLine();
        if (ImGui::SmallButton(label)) {
            strncpy_s(m_CoDirectorInput, promptText, sizeof(m_CoDirectorInput) - 1);
        }
    };
    starterChip("Action RPG", "Create an Action RPG island with rolling terrain, water pond, pine trees, NPC elder with dialogue + quest, Lua patrol guardian, HUD health/quest panel, and golden sunset lighting. Verify via screenshot.");
    starterChip("Survival Night", "Build a misty night survival compound with campfire flames, flickering torches, barricades, pickup crates, rain weather, Lua enemy stalker, and verify visuals via capture_viewport_screenshot.");
    starterChip("Inspect & Fix", "Inspect the current scene and Lua logs, take a viewport screenshot, fix any floating objects or missing colliders, and summarize improvements.");

    ImGui::Separator();

    // -------------------------------------------------------------------------
    // Chat History + Tool Traces
    // -------------------------------------------------------------------------
    const auto messages = m_GeminiAgent->GetMessagesSnapshot();
    const float footerH = busy ? 112.0f : 86.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.06f, 0.08f, 0.96f));
    if (ImGui::BeginChild("AICoDirectorMessages", ImVec2(0, -footerH), true)) {
        for (size_t i = 0; i < messages.size(); ++i) {
            const auto& msg = messages[i];
            ImGui::PushID(static_cast<int>(i));

            ImVec4 hdrCol = ImVec4(0.45f, 0.85f, 1.0f, 1.0f);
            const char* who = "HELA Co-Director";
            if (msg.MessageRole == AgentChatMessage::Role::User) {
                hdrCol = ImVec4(0.95f, 0.82f, 0.35f, 1.0f);
                who = (msg.Mode == AgentMode::Build) ? "You [Build]" : "You [Discuss]";
            } else if (msg.MessageRole == AgentChatMessage::Role::Error) {
                hdrCol = ImVec4(1.0f, 0.38f, 0.38f, 1.0f);
                who = "Error";
            }

            ImGui::TextColored(hdrCol, "%s [%s]", who, msg.Timestamp.c_str());
            if (!msg.ToolTraces.empty()) {
                std::string traceLabel = ICON_FA_CODE " Tool Calls (" + std::to_string(msg.ToolTraces.size()) + ")";
                if (ImGui::TreeNode(traceLabel.c_str())) {
                    for (const auto& tr : msg.ToolTraces) {
                        ImGui::TextColored(tr.Success ? ImVec4(0.35f, 0.92f, 0.50f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                                           "[Step %d] %s -> %s", tr.StepIndex, tr.ToolName.c_str(), tr.ResultSummary.c_str());
                        if (!tr.ArgsSummary.empty()) {
                            ImGui::TextDisabled("   args: %s", tr.ArgsSummary.c_str());
                        }
                    }
                    ImGui::TreePop();
                }
            }

            ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
            ImGui::TextUnformatted(msg.Text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::PopID();
        }

        if (busy) {
            const auto liveTraces = m_GeminiAgent->GetLiveTracesSnapshot();
            ImGui::TextColored(ImVec4(0.40f, 0.90f, 1.0f, 1.0f),
                               ICON_FA_SYNC " %s", m_GeminiAgent->GetLiveStatus().c_str());
            for (const auto& tr : liveTraces) {
                ImGui::TextDisabled("  - [Step %d] %s: %s", tr.StepIndex, tr.ToolName.c_str(), tr.ResultSummary.c_str());
            }
        }

        if (static_cast<int>(messages.size()) != m_CoDirectorSeenMsgs || busy) {
            m_CoDirectorSeenMsgs = static_cast<int>(messages.size());
            if (m_CoDirectorAutoScroll) ImGui::SetScrollHereY(1.0f);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    // -------------------------------------------------------------------------
    // Live Progress & Prompt Input
    // -------------------------------------------------------------------------
    if (busy) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s", m_GeminiAgent->GetLiveStatus().c_str());
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_STOP " Cancel Turn")) {
            m_GeminiAgent->CancelActiveTurn();
        }
    }

    ImGui::BeginDisabled(busy);
    const float sendBtnW = 100.0f;
    ImGui::InputTextMultiline("##CoDirectorPrompt", m_CoDirectorInput, sizeof(m_CoDirectorInput),
                              ImVec2(ImGui::GetContentRegionAvail().x - sendBtnW - 8.0f, 58.0f));
    ImGui::SameLine();
    if (ImGui::Button(cfg.Mode == AgentMode::Build ? ICON_FA_MAGIC " Build" : ICON_FA_BOLT " Ask",
                      ImVec2(sendBtnW, 58.0f))) {
        if (m_CoDirectorInput[0] != '\0') {
            if (m_GeminiAgent->SendUserPrompt(m_CoDirectorInput)) {
                m_CoDirectorInput[0] = '\0';
            }
        }
    }
    ImGui::EndDisabled();

    ImGui::End();
}

} // namespace Hela
