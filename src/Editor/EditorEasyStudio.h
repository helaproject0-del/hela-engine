#pragma once

#include "imgui.h"
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "../AI/McpServer.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace Hela {

enum class ScratchCategory {
    Event = 0,
    MotionWorld = 1,
    LooksMood = 2,
    Control = 3,
    AIMagic = 4
};

struct ScratchBlock {
    ScratchCategory category = ScratchCategory::Event;
    std::string kind;
    std::string label;
    std::string paramStr;
    float paramNum = 1.0f;
};

struct ExternalAgentInfo {
    std::string id;
    std::string displayName;
    std::string cliCommand;
    std::string cliArgsTemplate;
    bool detected = false;
    std::string detectedPath;
};

class EasyStudioUI {
public:
    bool active = false;
    int activeTab = 0; // 0 = Scratch Blocks, 1 = AI Agents, 2 = World & Mood
    bool agentsScanned = false;
    int selectedAgentIdx = 0;
    char customAgentCmd[256] = "opencode run \"{PROMPT}\"";
    char agentPromptBuf[1024] = "Add a glowing warm lantern near the temple entrance and set golden hour lighting";
    std::vector<ExternalAgentInfo> agents;
    std::vector<ScratchBlock> blocks;
    std::string generatedLua;
    std::string statusBanner;

    std::atomic<bool> agentRunning{false};
    std::mutex logMutex;
    std::string agentOutputLog;

    EasyStudioUI() {
        blocks.push_back({ ScratchCategory::Event,       "on_start",   "When Game Starts",             "", 0.0f });
        blocks.push_back({ ScratchCategory::LooksMood,   "set_mood",   "Set Mood to",                  "Golden Hour", 17.2f });
        blocks.push_back({ ScratchCategory::MotionWorld, "spawn_prop", "Drop Prop in front of Camera", "Warm Lantern", 1.35f });
        blocks.push_back({ ScratchCategory::Control,     "wait",       "Wait (seconds)",               "", 1.0f });
        blocks.push_back({ ScratchCategory::LooksMood,   "hud_toast",  "Show On-Screen Message",       "Welcome to HELA Liquid Glass Studio!", 3.0f });
        CompileBlocksToLua();
    }

    static ImVec4 CategoryColor(ScratchCategory cat) {
        switch (cat) {
            case ScratchCategory::Event:       return ImVec4(1.00f, 0.78f, 0.22f, 1.0f); // Luminous Gold
            case ScratchCategory::MotionWorld: return ImVec4(0.28f, 0.66f, 1.00f, 1.0f); // Apple Sky Blue
            case ScratchCategory::LooksMood:   return ImVec4(0.75f, 0.45f, 1.00f, 1.0f); // Vision Purple
            case ScratchCategory::Control:     return ImVec4(1.00f, 0.58f, 0.24f, 1.0f); // Warm Coral
            case ScratchCategory::AIMagic:     return ImVec4(0.20f, 0.90f, 0.95f, 1.0f); // Liquid Cyan
        }
        return ImVec4(0.7f, 0.8f, 0.9f, 1.0f);
    }

    // Draws an Apple Liquid Glass frosted panel backdrop with soft drop shadow,
    // top specular sheen gradient, and luminous rim highlight.
    static void DrawLiquidGlassBackdrop(ImDrawList* dl, ImVec2 pMin, ImVec2 pMax, float rounding,
                                        ImVec4 tint = ImVec4(0.08f, 0.11f, 0.17f, 0.56f),
                                        ImVec4 rimCol = ImVec4(1.0f, 1.0f, 1.0f, 0.26f)) {
        // 1. Soft ambient depth shadow (3 layered rings)
        for (int s = 3; s >= 1; --s) {
            float off = float(s) * 4.5f;
            dl->AddRectFilled(
                ImVec2(pMin.x - off * 0.4f, pMin.y + off * 0.35f),
                ImVec2(pMax.x + off * 0.4f, pMax.y + off * 0.85f),
                IM_COL32(0, 0, 0, 22 - s * 5),
                rounding + off * 0.5f);
        }
        // 2. Frosted translucent glass base
        dl->AddRectFilled(pMin, pMax, ImGui::ColorConvertFloat4ToU32(tint), rounding);

        // 3. Top liquid-glass specular sheen (curved highlight band)
        float sheenH = std::min(44.0f, (pMax.y - pMin.y) * 0.38f);
        dl->AddRectFilledMultiColor(
            ImVec2(pMin.x + 2.0f, pMin.y + 1.0f),
            ImVec2(pMax.x - 2.0f, pMin.y + sheenH),
            IM_COL32(255, 255, 255, 34),
            IM_COL32(255, 255, 255, 26),
            IM_COL32(255, 255, 255, 0),
            IM_COL32(255, 255, 255, 0));

        // 4. Outer luminous glass rim + subtle inner specular edge
        dl->AddRect(pMin, pMax, ImGui::ColorConvertFloat4ToU32(rimCol), rounding, 0, 1.25f);
        dl->AddRect(
            ImVec2(pMin.x + 1.0f, pMin.y + 1.0f),
            ImVec2(pMax.x - 1.0f, pMax.y - 1.0f),
            IM_COL32(255, 255, 255, 16),
            std::max(0.0f, rounding - 1.0f), 0, 1.0f);
    }

    static std::string FindOnPath(const std::string& exeName) {
#ifdef _WIN32
        char cmd[256];
        std::snprintf(cmd, sizeof(cmd), "where.exe %s 2>nul", exeName.c_str());
        FILE* pipe = _popen(cmd, "r");
        if (!pipe) return "";
        char buf[512] = {};
        std::string found;
        if (std::fgets(buf, sizeof(buf), pipe)) {
            found = buf;
            while (!found.empty() && (found.back() == '\n' || found.back() == '\r')) found.pop_back();
        }
        _pclose(pipe);
        return found;
#else
        (void)exeName;
        return "";
#endif
    }

    void ScanInstalledAgents() {
        agents.clear();
        struct Spec { const char* id; const char* name; const char* bin; const char* tpl; };
        const Spec specs[] = {
            { "opencode",    "OpenCode",              "opencode",    "opencode run \"{PROMPT}\"" },
            { "codex",       "ChatGPT / Codex CLI",   "codex",       "codex exec \"{PROMPT}\"" },
            { "antigravity", "Antigravity (AGY)",     "agy",         "agy \"{PROMPT}\"" },
            { "freebuff",    "Freebuff / Codebuff",   "codebuff",    "codebuff \"{PROMPT}\"" },
            { "claude",      "Claude Code",           "claude",      "claude -p \"{PROMPT}\"" },
            { "gemini",      "Gemini CLI",            "gemini",      "gemini -p \"{PROMPT}\"" },
            { "custom",      "Custom Local Agent",    "",            "" },
        };
        for (const auto& s : specs) {
            ExternalAgentInfo info;
            info.id = s.id;
            info.displayName = s.name;
            info.cliCommand = s.bin;
            info.cliArgsTemplate = s.tpl;
            if (s.bin[0] != '\0') {
                info.detectedPath = FindOnPath(s.bin);
                if (info.detectedPath.empty() && std::string(s.id) == "freebuff") {
                    info.detectedPath = FindOnPath("freebuff");
                    if (!info.detectedPath.empty()) {
                        info.cliCommand = "freebuff";
                        info.cliArgsTemplate = "freebuff \"{PROMPT}\"";
                    }
                }
                if (info.detectedPath.empty() && std::string(s.id) == "antigravity") {
                    info.detectedPath = FindOnPath("antigravity");
                }
                info.detected = !info.detectedPath.empty();
            } else {
                info.detected = true;
            }
            agents.push_back(std::move(info));
        }
        agentsScanned = true;
    }

    void LaunchExternalAgent(const std::string& prompt, int mcpPort) {
        if (agentRunning.load() || prompt.empty()) return;
        if (agents.empty()) ScanInstalledAgents();

        const auto& ag = agents[std::clamp(selectedAgentIdx, 0, int(agents.size()) - 1)];
        std::string safePrompt = prompt;
        for (char& c : safePrompt) {
            if (c == '"' || c == '\n' || c == '\r') c = ' ';
        }

        std::string fullPrompt =
            "You are connected to live HELA Engine via MCP on http://127.0.0.1:" + std::to_string(mcpPort) +
            "/mcp (full engine control: spawn_entity, sculpt_terrain, configure_water, scatter_foliage, "
            "write_lua_script, set_world_settings, set_play_mode, etc.). User request: " + safePrompt;

        std::string cmdTemplate = (ag.id == "custom") ? std::string(customAgentCmd) : ag.cliArgsTemplate;
        size_t pos = cmdTemplate.find("{PROMPT}");
        std::string finalCmd = (pos != std::string::npos)
            ? (cmdTemplate.substr(0, pos) + fullPrompt + cmdTemplate.substr(pos + 8))
            : (cmdTemplate + " \"" + fullPrompt + "\"");

        {
            std::lock_guard<std::mutex> lk(logMutex);
            agentOutputLog = "[EasyStudio] Launching " + ag.displayName + " (MCP port " + std::to_string(mcpPort) + ")...\n> " + finalCmd + "\n\n";
        }
        agentRunning.store(true);

        std::thread([this, finalCmd, mcpPort]() {
#ifdef _WIN32
            std::string envPrefix = "set HELA_MCP_PORT=" + std::to_string(mcpPort) + " && ";
            std::string cmd = envPrefix + finalCmd + " 2>&1";
            FILE* pipe = _popen(cmd.c_str(), "r");
            if (!pipe) {
                std::lock_guard<std::mutex> lk(logMutex);
                agentOutputLog += "[Error] Failed to launch external agent process.\n";
                agentRunning.store(false);
                return;
            }
            char line[512];
            while (std::fgets(line, sizeof(line), pipe)) {
                std::lock_guard<std::mutex> lk(logMutex);
                agentOutputLog += line;
                if (agentOutputLog.size() > 16000) {
                    agentOutputLog.erase(0, agentOutputLog.size() - 12000);
                }
            }
            int rc = _pclose(pipe);
            {
                std::lock_guard<std::mutex> lk(logMutex);
                agentOutputLog += "\n[EasyStudio] Agent finished (exit code " + std::to_string(rc) + ").\n";
            }
#endif
            agentRunning.store(false);
        }).detach();
    }

    static std::string BuildUniversalMcpConfig(const std::string& agentId, int mcpPort) {
        std::string exeDir = std::filesystem::current_path().string();
        std::string mcpExe = (std::filesystem::current_path() / "HelaMCP.exe").string();
        std::string escExe, escDir;
        for (char c : mcpExe) { escExe += (c == '\\' ? "\\\\" : std::string(1, c)); }
        for (char c : exeDir) { escDir += (c == '\\' ? "\\\\" : std::string(1, c)); }

        if (agentId == "codex") {
            return "[mcp_servers.hela-engine]\n"
                   "command = \"" + escExe + "\"\n"
                   "args = [\"--workspace\", \"" + escDir + "\", \"--port\", \"" + std::to_string(mcpPort) + "\"]\n";
        }
        if (agentId == "claude") {
            return "claude mcp add hela-engine -- \"" + mcpExe + "\" --workspace \"" + exeDir + "\" --port " + std::to_string(mcpPort);
        }
        if (agentId == "opencode") {
            return "{\n"
                   "  \"mcp\": {\n"
                   "    \"hela-engine\": {\n"
                   "      \"type\": \"local\",\n"
                   "      \"command\": [\"" + escExe + "\", \"--workspace\", \"" + escDir + "\", \"--port\", \"" + std::to_string(mcpPort) + "\"],\n"
                   "      \"enabled\": true\n"
                   "    }\n"
                   "  }\n"
                   "}\n";
        }
        return "{\n"
               "  \"mcpServers\": {\n"
               "    \"hela-engine\": {\n"
               "      \"command\": \"" + escExe + "\",\n"
               "      \"args\": [\"--workspace\", \"" + escDir + "\", \"--port\", \"" + std::to_string(mcpPort) + "\"]\n"
               "    }\n"
               "  }\n"
               "}\n";
    }

    void ApplyMood(Renderer3D& renderer, const std::string& mood) {
        if (mood == "Golden Hour") {
            renderer.SetTimeOfDay(17.2f);
            renderer.SetAtmosphericFogDensity(0.028f);
            renderer.SetSunIntensityMultiplier(1.65f);
        } else if (mood == "Misty Jungle") {
            renderer.SetTimeOfDay(9.5f);
            renderer.SetAtmosphericFogDensity(0.052f);
            renderer.SetSunIntensityMultiplier(1.25f);
        } else if (mood == "Moonlit Night") {
            renderer.SetTimeOfDay(22.5f);
            renderer.SetAtmosphericFogDensity(0.038f);
            renderer.SetSunIntensityMultiplier(0.45f);
        } else if (mood == "Tropical Noon") {
            renderer.SetTimeOfDay(13.0f);
            renderer.SetAtmosphericFogDensity(0.012f);
            renderer.SetSunIntensityMultiplier(1.85f);
        } else if (mood == "Stormy Dusk") {
            renderer.SetTimeOfDay(18.6f);
            renderer.SetAtmosphericFogDensity(0.060f);
            renderer.SetSunIntensityMultiplier(0.85f);
        }
        statusBanner = "Atmosphere updated: " + mood;
    }

    void SpawnQuickProp(Scene* scene, Camera3D& camera, const std::string& propName, float scaleVal = 1.3f) {
        if (!scene) return;
        Vec3 pos = camera.GetPosition() + camera.GetFront() * 4.5f;
        pos.y = std::max(0.15f, pos.y - 0.8f);

        Entity e = scene->CreateEntity(propName);
        e.GetTransform().Position = pos;
        e.GetTransform().Scale = Vec3(scaleVal, scaleVal, scaleVal);
        MeshComponent mc;
        mc.Shape = MeshShape::CustomModel;

        if (propName == "Guardian Statue") {
            mc.ModelPath = "assets/models/polyhaven/gothic_statue/gothic_statue_1k.gltf";
        } else if (propName == "Warm Lantern") {
            mc.ModelPath = "assets/models/polyhaven/wooden_lantern_01/wooden_lantern_01_1k.gltf";
            e.AddPointLight(PointLightComponent(Vec3(1.0f, 0.65f, 0.28f), 2.6f, 9.0f, true));
        } else if (propName == "Ceramic Vase") {
            mc.ModelPath = "assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf";
        } else if (propName == "Mossy Rock") {
            mc.ModelPath = "assets/models/polyhaven/rock_moss_set_01/rock_moss_set_01_1k.gltf";
        } else if (propName == "Jungle Fern") {
            mc.ModelPath = "assets/models/polyhaven/fern_02/fern_02_1k.gltf";
        } else {
            mc.ModelPath = "assets/models/polyhaven/brass_pot_01/brass_pot_01_1k.gltf";
        }
        e.AddMesh(mc);
        statusBanner = "Dropped " + propName + " into world";
    }

    void CompileBlocksToLua() {
        std::ostringstream ss;
        ss << "-- Auto-generated by HELA Liquid Glass Easy Studio\n";
        ss << "function on_start()\n";
        for (const auto& b : blocks) {
            if (b.kind == "on_start") {
                ss << "    print('[EasyStudio] Game Started!')\n";
            } else if (b.kind == "set_mood") {
                ss << "    hela.log('Mood set to " << b.paramStr << "')\n";
            } else if (b.kind == "spawn_prop") {
                ss << "    hela.log('Spawned prop: " << b.paramStr << " (scale=" << b.paramNum << ")')\n";
            } else if (b.kind == "wait") {
                ss << "    -- Wait " << b.paramNum << "s\n";
            } else if (b.kind == "hud_toast") {
                ss << "    hela.log('[HUD] " << b.paramStr << "')\n";
            } else if (b.kind == "ask_ai") {
                ss << "    -- AI Magic Prompt: " << b.paramStr << "\n";
            }
        }
        ss << "end\n";
        generatedLua = ss.str();

        std::filesystem::create_directories("assets/scripts");
        std::ofstream out("assets/scripts/easy_studio_blocks.lua");
        if (out.is_open()) out << generatedLua;
    }

    void ExecuteBlocksLive(Scene* scene, Renderer3D& renderer, Camera3D& camera, int mcpPort) {
        CompileBlocksToLua();
        for (const auto& b : blocks) {
            if (b.kind == "set_mood") {
                ApplyMood(renderer, b.paramStr);
            } else if (b.kind == "spawn_prop") {
                SpawnQuickProp(scene, camera, b.paramStr, b.paramNum);
            } else if (b.kind == "hud_toast") {
                statusBanner = b.paramStr;
            } else if (b.kind == "ask_ai" && !b.paramStr.empty()) {
                LaunchExternalAgent(b.paramStr, mcpPort);
            }
        }
    }

    void Draw(Scene* scene, Renderer3D& renderer, Camera3D& camera, LiveMcpHttpServer* mcpServer) {
        if (!active) return;
        if (!agentsScanned) ScanInstalledAgents();

        const int mcpPort = (mcpServer && mcpServer->IsRunning()) ? mcpServer->GetPort() : LiveMcpHttpServer::DEFAULT_PORT;
        ImGuiIO& io = ImGui::GetIO();

        // Global Apple Liquid Glass styling
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 16.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 8.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,        ImVec4(1.0f, 1.0f, 1.0f, 0.11f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,  ImVec4(1.0f, 1.0f, 1.0f, 0.24f));
        ImGui::PushStyleColor(ImGuiCol_Button,         ImVec4(1.0f, 1.0f, 1.0f, 0.13f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,  ImVec4(1.0f, 1.0f, 1.0f, 0.24f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,   ImVec4(1.0f, 1.0f, 1.0f, 0.32f));
        ImGui::PushStyleColor(ImGuiCol_Text,           ImVec4(0.96f, 0.98f, 1.00f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Border,         ImVec4(1.0f, 1.0f, 1.0f, 0.20f));

        const ImGuiWindowFlags glassFlags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBackground;

        // 1. Floating Apple Liquid Glass Top Pill (Centered visionOS Navigation Capsule)
        const float pillW = std::min(880.0f, io.DisplaySize.x - 36.0f);
        const float pillH = 54.0f;
        const float pillX = (io.DisplaySize.x - pillW) * 0.5f;
        const float pillY = 14.0f;

        ImGui::SetNextWindowPos(ImVec2(pillX, pillY));
        ImGui::SetNextWindowSize(ImVec2(pillW, pillH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 10.0f));
        if (ImGui::Begin("##HelaLiquidGlassTopPill", nullptr, glassFlags)) {
            DrawLiquidGlassBackdrop(ImGui::GetWindowDrawList(),
                ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH), 27.0f,
                ImVec4(0.08f, 0.10f, 0.16f, 0.58f), ImVec4(1.0f, 1.0f, 1.0f, 0.30f));

            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.94f, 1.0f, 1.0f));
            ImGui::TextUnformatted("HELA Studio");
            ImGui::PopStyleColor();
            ImGui::SameLine(0.0f, 18.0f);

            auto glassTab = [&](const char* label, int idx, ImVec4 accent) {
                bool sel = (activeTab == idx);
                ImGui::PushStyleColor(ImGuiCol_Button,
                    sel ? ImVec4(accent.x, accent.y, accent.z, 0.42f) : ImVec4(1.0f, 1.0f, 1.0f, 0.08f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                    ImVec4(accent.x, accent.y, accent.z, sel ? 0.52f : 0.24f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, sel ? 1.2f : 0.0f);
                if (ImGui::Button(label, ImVec2(138.0f, 34.0f))) activeTab = idx;
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(2);
                ImGui::SameLine();
            };

            glassTab("Scratch Blocks", 0, ImVec4(1.00f, 0.78f, 0.24f, 1.0f));
            glassTab("AI Agents",      1, ImVec4(0.24f, 0.86f, 0.98f, 1.0f));
            glassTab("World & Mood",   2, ImVec4(0.72f, 0.45f, 1.00f, 1.0f));

            ImGui::SameLine(0.0f, 14.0f);
            bool playing = scene && scene->GetState() == SceneState::Play;
            ImGui::PushStyleColor(ImGuiCol_Button,
                playing ? ImVec4(0.95f, 0.26f, 0.30f, 0.75f) : ImVec4(0.18f, 0.82f, 0.46f, 0.72f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                playing ? ImVec4(1.00f, 0.34f, 0.38f, 0.90f) : ImVec4(0.24f, 0.90f, 0.54f, 0.90f));
            if (ImGui::Button(playing ? "Stop" : "Play", ImVec2(88.0f, 34.0f))) {
                if (scene) {
                    if (!playing) {
                        scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        camera.SetFlyMode(false);
                        camera.SetThirdPerson(true);
                    } else {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                        camera.SetFlyMode(true);
                        camera.SetThirdPerson(false);
                    }
                }
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine(pillW - 156.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
            if (ImGui::Button("Default UI (F8)", ImVec2(136.0f, 34.0f))) {
                active = false;
            }
            ImGui::PopStyleColor();
        }
        ImGui::End();
        ImGui::PopStyleVar();

        // Hide drawer during Play Mode so the player gets unobstructed full screen
        if (scene && scene->GetState() == SceneState::Play) {
            ImGui::PopStyleColor(8);
            ImGui::PopStyleVar(4);
            return;
        }

        // 2. Floating Left Liquid Glass Workspace Card (Viewport shines right through!)
        const float cardX = 18.0f;
        const float cardY = pillY + pillH + 14.0f;
        const float cardW = std::min(460.0f, io.DisplaySize.x * 0.34f);
        const float cardH = io.DisplaySize.y - cardY - 22.0f;

        ImGui::SetNextWindowPos(ImVec2(cardX, cardY));
        ImGui::SetNextWindowSize(ImVec2(cardW, cardH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 16.0f));
        if (ImGui::Begin("##HelaLiquidGlassDrawer", nullptr, glassFlags)) {
            DrawLiquidGlassBackdrop(ImGui::GetWindowDrawList(),
                ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), 22.0f,
                ImVec4(0.07f, 0.09f, 0.14f, 0.56f), ImVec4(1.0f, 1.0f, 1.0f, 0.24f));

            if (!statusBanner.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.98f, 0.78f, 1.0f));
                ImGui::TextWrapped("%s", statusBanner.c_str());
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }

            if (activeTab == 0) {
                DrawScratchBlocksTab(scene, renderer, camera, mcpPort);
            } else if (activeTab == 1) {
                DrawAIAgentLinkTab(mcpServer, mcpPort);
            } else {
                DrawWorldAndMoodTab(scene, renderer, camera);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();

        ImGui::PopStyleColor(8);
        ImGui::PopStyleVar(4);
    }

private:
    void DrawScratchBlocksTab(Scene* scene, Renderer3D& renderer, Camera3D& camera, int mcpPort) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.84f, 0.90f, 1.0f, 0.92f));
        ImGui::TextUnformatted("Visual Scratch Blocks");
        ImGui::PopStyleColor();
        ImGui::Spacing();

        auto paletteChip = [&](const char* title, ScratchCategory cat, const char* kind, const char* defStr, float defNum) {
            ImVec4 c = CategoryColor(cat);
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(c.x, c.y, c.z, 0.28f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(c.x, c.y, c.z, 0.48f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Border,        ImVec4(c.x, c.y, c.z, 0.65f));
            if (ImGui::Button(title, ImVec2(136.0f, 30.0f))) {
                blocks.push_back({ cat, kind, title, defStr, defNum });
                CompileBlocksToLua();
            }
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar();
        };

        paletteChip("+ When Starts",  ScratchCategory::Event,       "on_start",   "", 0.0f); ImGui::SameLine();
        paletteChip("+ Set Mood",     ScratchCategory::LooksMood,   "set_mood",   "Golden Hour", 17.2f); ImGui::SameLine();
        paletteChip("+ Drop Prop",    ScratchCategory::MotionWorld, "spawn_prop", "Guardian Statue", 1.4f);

        paletteChip("+ Message",      ScratchCategory::LooksMood,   "hud_toast",  "Quest Started!", 3.0f); ImGui::SameLine();
        paletteChip("+ Wait (sec)",   ScratchCategory::Control,     "wait",       "", 1.0f); ImGui::SameLine();
        paletteChip("+ AI Magic",     ScratchCategory::AIMagic,     "ask_ai",     "Add mossy rocks near water", 0.0f);

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.16f, 0.80f, 0.48f, 0.68f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.90f, 0.56f, 0.88f));
        if (ImGui::Button("Run Blocks Live + Compile Lua", ImVec2(-1.0f, 36.0f))) {
            ExecuteBlocksLive(scene, renderer, camera, mcpPort);
        }
        ImGui::PopStyleColor(2);
        ImGui::Spacing();

        // Frosted Glass Block Stack
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::BeginChild("##GlassScratchStack", ImVec2(0.0f, -118.0f), false);
        int removeIdx = -1;
        int swapUpIdx = -1;
        for (int i = 0; i < int(blocks.size()); ++i) {
            auto& b = blocks[i];
            ImGui::PushID(i);
            ImVec4 col = CategoryColor(b.category);

            ImVec2 cPos = ImGui::GetCursorScreenPos();
            float cW = ImGui::GetContentRegionAvail().x;
            float cH = 74.0f;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawLiquidGlassBackdrop(dl, cPos, ImVec2(cPos.x + cW, cPos.y + cH), 15.0f,
                ImVec4(col.x * 0.22f, col.y * 0.22f, col.z * 0.24f, 0.52f),
                ImVec4(col.x, col.y, col.z, 0.55f));
            // Luminous Scratch category accent pill on left edge
            dl->AddRectFilled(
                ImVec2(cPos.x + 6.0f, cPos.y + 12.0f),
                ImVec2(cPos.x + 11.0f, cPos.y + cH - 12.0f),
                ImGui::ColorConvertFloat4ToU32(col), 3.0f);

            ImGui::BeginChild("##blk", ImVec2(cW, cH), false, ImGuiWindowFlags_NoScrollbar);
            ImGui::SetCursorPosY(8.0f);
            ImGui::Indent(18.0f);
            ImGui::Text("%d. %s", i + 1, b.label.c_str());

            ImGui::SameLine(cW - 66.0f);
            if (i > 0 && ImGui::SmallButton("^")) swapUpIdx = i;
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) removeIdx = i;

            if (b.kind == "set_mood") {
                const char* moods[] = { "Golden Hour", "Misty Jungle", "Moonlit Night", "Tropical Noon", "Stormy Dusk" };
                int cur = 0;
                for (int m = 0; m < 5; ++m) if (b.paramStr == moods[m]) cur = m;
                ImGui::SetNextItemWidth(190.0f);
                if (ImGui::Combo("##mood", &cur, moods, 5)) { b.paramStr = moods[cur]; CompileBlocksToLua(); }
            } else if (b.kind == "spawn_prop") {
                const char* props[] = { "Guardian Statue", "Warm Lantern", "Ceramic Vase", "Mossy Rock", "Jungle Fern", "Brass Pot" };
                int cur = 0;
                for (int p = 0; p < 6; ++p) if (b.paramStr == props[p]) cur = p;
                ImGui::SetNextItemWidth(165.0f);
                if (ImGui::Combo("##prop", &cur, props, 6)) { b.paramStr = props[cur]; CompileBlocksToLua(); }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(85.0f);
                if (ImGui::DragFloat("Scale", &b.paramNum, 0.05f, 0.3f, 4.0f)) CompileBlocksToLua();
            } else if (b.kind == "hud_toast" || b.kind == "ask_ai") {
                char buf[256] = {};
                std::strncpy(buf, b.paramStr.c_str(), sizeof(buf) - 1);
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::InputText("##txt", buf, sizeof(buf))) { b.paramStr = buf; CompileBlocksToLua(); }
            } else if (b.kind == "wait") {
                ImGui::SetNextItemWidth(110.0f);
                if (ImGui::DragFloat("Seconds", &b.paramNum, 0.1f, 0.1f, 30.0f)) CompileBlocksToLua();
            }
            ImGui::Unindent(18.0f);
            ImGui::EndChild();
            ImGui::Spacing();
            ImGui::PopID();
        }
        if (swapUpIdx > 0) { std::swap(blocks[swapUpIdx], blocks[swapUpIdx - 1]); CompileBlocksToLua(); }
        if (removeIdx >= 0) { blocks.erase(blocks.begin() + removeIdx); CompileBlocksToLua(); }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // Compact frosted Lua preview pill
        ImGui::TextDisabled("Live Lua (assets/scripts/easy_studio_blocks.lua)");
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.05f, 0.09f, 0.55f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::BeginChild("##LuaPreview", ImVec2(0.0f, 0.0f), true);
        ImGui::TextUnformatted(generatedLua.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void DrawAIAgentLinkTab(LiveMcpHttpServer* mcpServer, int mcpPort) {
        const bool mcpUp = mcpServer && mcpServer->IsRunning();
        ImGui::PushStyleColor(ImGuiCol_Text, mcpUp ? ImVec4(0.38f, 0.98f, 0.68f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f));
        ImGui::Text("MCP Full-Control Bridge: %s (:%d)", mcpUp ? "LIVE" : "STANDBY", mcpPort);
        ImGui::PopStyleColor();
        if (mcpUp) {
            ImGui::TextDisabled("Requests: %llu | Last Tool: %s",
                static_cast<unsigned long long>(mcpServer->GetRequestCount()),
                mcpServer->GetLastToolName().c_str());
        }
        ImGui::Spacing();

        ImGui::TextUnformatted("Select Any Installed Coding Agent:");
        ImGui::SameLine();
        if (ImGui::SmallButton("Re-Scan")) ScanInstalledAgents();

        for (int i = 0; i < int(agents.size()); ++i) {
            const auto& a = agents[i];
            bool sel = (selectedAgentIdx == i);
            ImGui::PushID(i);
            if (ImGui::RadioButton(a.displayName.c_str(), sel)) selectedAgentIdx = i;
            ImGui::SameLine(225.0f);
            if (a.id == "custom") {
                ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "Any CLI");
            } else if (a.detected) {
                ImGui::TextColored(ImVec4(0.38f, 0.98f, 0.65f, 1.0f), "Installed");
            } else {
                ImGui::TextDisabled("Not in PATH");
            }
            ImGui::PopID();
        }

        const auto& curAgent = agents[std::clamp(selectedAgentIdx, 0, int(agents.size()) - 1)];
        if (curAgent.id == "custom") {
            ImGui::InputText("CLI Template", customAgentCmd, sizeof(customAgentCmd));
        }

        ImGui::Spacing();
        if (ImGui::Button("Copy Full-Control MCP Config", ImVec2(-1.0f, 32.0f))) {
            std::string cfg = BuildUniversalMcpConfig(curAgent.id, mcpPort);
            ImGui::SetClipboardText(cfg.c_str());
            statusBanner = "Copied MCP config for " + curAgent.displayName;
        }

        ImGui::Spacing();
        ImGui::TextUnformatted("Ask Linked Agent (Controls Everything):");
        ImGui::InputTextMultiline("##AgentPrompt", agentPromptBuf, sizeof(agentPromptBuf), ImVec2(-1.0f, 70.0f));

        bool busy = agentRunning.load();
        ImGui::PushStyleColor(ImGuiCol_Button,        busy ? ImVec4(0.35f, 0.38f, 0.45f, 0.55f) : ImVec4(0.14f, 0.74f, 0.94f, 0.68f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, busy ? ImVec4(0.35f, 0.38f, 0.45f, 0.55f) : ImVec4(0.22f, 0.84f, 1.00f, 0.88f));
        if (ImGui::Button(busy ? "Agent Running..." : ("Run with " + curAgent.displayName).c_str(), ImVec2(-1.0f, 36.0f)) && !busy) {
            LaunchExternalAgent(agentPromptBuf, mcpPort);
        }
        ImGui::PopStyleColor(2);

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.05f, 0.09f, 0.55f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::BeginChild("##AgentLog", ImVec2(0.0f, 0.0f), true);
        {
            std::lock_guard<std::mutex> lk(logMutex);
            ImGui::TextWrapped("%s", agentOutputLog.empty()
                ? "Link OpenCode, ChatGPT/Codex, Antigravity, Freebuff, Claude Code, or any custom CLI — it gets full MCP control over your live 3D world!"
                : agentOutputLog.c_str());
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void DrawWorldAndMoodTab(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
        ImGui::TextUnformatted("1-Click AAA Atmosphere");
        ImGui::Spacing();
        const char* moods[] = { "Golden Hour", "Misty Jungle", "Moonlit Night", "Tropical Noon", "Stormy Dusk" };
        const ImVec4 cols[] = {
            ImVec4(1.00f, 0.62f, 0.20f, 1.0f),
            ImVec4(0.22f, 0.82f, 0.56f, 1.0f),
            ImVec4(0.32f, 0.48f, 1.00f, 1.0f),
            ImVec4(0.24f, 0.84f, 0.98f, 1.0f),
            ImVec4(0.76f, 0.42f, 0.92f, 1.0f),
        };
        for (int i = 0; i < 5; ++i) {
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(cols[i].x, cols[i].y, cols[i].z, 0.34f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(cols[i].x, cols[i].y, cols[i].z, 0.58f));
            ImGui::PushStyleColor(ImGuiCol_Border,        ImVec4(cols[i].x, cols[i].y, cols[i].z, 0.70f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            if (ImGui::Button(moods[i], ImVec2(136.0f, 40.0f))) ApplyMood(renderer, moods[i]);
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(3);
            if (i % 3 != 2) ImGui::SameLine();
        }

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextUnformatted("1-Click Drop Photoreal Props");
        ImGui::Spacing();
        const char* props[] = { "Guardian Statue", "Warm Lantern", "Ceramic Vase", "Mossy Rock", "Jungle Fern", "Brass Pot" };
        for (int i = 0; i < 6; ++i) {
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            if (ImGui::Button(props[i], ImVec2(136.0f, 38.0f))) {
                SpawnQuickProp(scene, camera, props[i], 1.35f);
            }
            ImGui::PopStyleVar();
            if (i % 3 != 2) ImGui::SameLine();
        }
    }
};

} // namespace Hela
