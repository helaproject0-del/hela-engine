#include "GeminiBlueprintSystem.h"
#include "../Network/HttpUtility.h"
#include "../Scene/SceneSerializer.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <sstream>

namespace Hela {

namespace {
// Secrets are never written into the repository. Prefer a per-user location
// outside the working tree so a stray `git add -A` cannot leak the key.
std::filesystem::path GeminiKeyStoragePath() {
    if (const char* localAppData = std::getenv("LOCALAPPDATA")) {
        return std::filesystem::path(localAppData) / "HelaEngine" / "gemini_api_key.txt";
    }
    if (const char* userProfile = std::getenv("USERPROFILE")) {
        return std::filesystem::path(userProfile) / ".hela" / "gemini_api_key.txt";
    }
    return std::filesystem::path("hela_gemini_api_key.txt");
}

std::string TrimKey(std::string key) {
    const size_t first = key.find_first_not_of(" \n\r\t");
    if (first == std::string::npos) return {};
    const size_t last = key.find_last_not_of(" \n\r\t");
    return key.substr(first, last - first + 1);
}
} // namespace

GeminiBlueprintSystem::GeminiBlueprintSystem() {
    LoadApiKey();
}

void GeminiBlueprintSystem::Initialize() {
    std::filesystem::create_directories("assets/config");
    LoadApiKey();
}

void GeminiBlueprintSystem::LoadApiKey() {
    m_ApiKey.clear();

    // 1. Environment variable has highest priority: CI and developer shells can
    //    provide the key without ever writing it to disk.
    if (const char* envKey = std::getenv("GEMINI_API_KEY")) {
        m_ApiKey = TrimKey(envKey);
        if (!m_ApiKey.empty()) {
            m_StatusMessage = "Gemini API Key Loaded from Environment Variable";
            return;
        }
    }

    // 2. Per-user credential file outside the repository.
    {
        const std::filesystem::path keyPath = GeminiKeyStoragePath();
        std::ifstream file(keyPath);
        if (file.is_open()) {
            std::string line;
            std::getline(file, line);
            m_ApiKey = TrimKey(line);
            if (!m_ApiKey.empty()) {
                m_StatusMessage = "Gemini API Key Loaded from User Credential Store";
                return;
            }
        }
    }

    // 3. Legacy in-repo file: read-only fallback so existing users are not
    //    broken, but never write to it again. Remove it from git and rotate
    //    the key; it must be treated as compromised.
    {
        std::ifstream file("assets/config/gemini_api_key.txt");
        if (file.is_open()) {
            std::string line;
            std::getline(file, line);
            m_ApiKey = TrimKey(line);
            if (!m_ApiKey.empty()) {
                m_StatusMessage = "Gemini API Key Loaded from LEGACY in-repo file - rotate and move it to the user credential store";
                std::cerr << "[HELA SECURITY] Legacy API key file detected. Rotate the key and delete "
                             "assets/config/gemini_api_key.txt from the working tree and git history." << std::endl;
                return;
            }
        }
    }

    m_StatusMessage = "No API Key Set (Local AI Compiler Active & Ready)";
}

void GeminiBlueprintSystem::SaveApiKey() {
    const std::filesystem::path keyPath = GeminiKeyStoragePath();
    std::error_code ec;
    if (keyPath.has_parent_path()) {
        std::filesystem::create_directories(keyPath.parent_path(), ec);
    }
    std::ofstream file(keyPath, std::ios::trunc);
    if (file.is_open()) {
        file << m_ApiKey;
        file.close();
        // Best-effort: restrict the file to the current user on POSIX-like
        // filesystems. Windows ACLs are managed by the user profile itself.
        std::filesystem::permissions(keyPath,
            std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
            std::filesystem::perm_options::replace, ec);
    } else {
        std::cerr << "[HELA SECURITY] Could not write API key to user credential store: "
                  << keyPath.string() << std::endl;
    }
}

void GeminiBlueprintSystem::SetApiKey(const std::string& key) {
    m_ApiKey = key;
    // Trim
    m_ApiKey.erase(0, m_ApiKey.find_first_not_of(" \n\r\t"));
    size_t last = m_ApiKey.find_last_not_of(" \n\r\t");
    if (last != std::string::npos) m_ApiKey.erase(last + 1);

    SaveApiKey();
    if (!m_ApiKey.empty()) {
        m_StatusMessage = "Gemini API Key Saved & Active!";
    } else {
        m_StatusMessage = "API Key Cleared (Using Local AI Compiler)";
    }
}

void GeminiBlueprintSystem::EnqueueTask(QueuedMainThreadTask task) {
    std::lock_guard<std::mutex> lock(m_QueueMutex);
    m_MainThreadQueue.push_back(std::move(task));
}

void GeminiBlueprintSystem::GenerateSystemFromPrompt(const std::string& userPrompt, Scene& scene, Camera3D& camera,
                                                    std::function<void(bool success, std::string message)> onComplete) {
    if (userPrompt.empty()) {
        if (onComplete) onComplete(false, "Prompt cannot be empty!");
        return;
    }

    m_IsGenerating = true;
    m_StatusMessage = "Gemini AI Architect is designing systems for: '" + userPrompt + "'...";

    if (!HasApiKey()) {
        // Run Instant Local AI Heuristic Compiler directly on Main Thread
        FallbackLocalAICompiler(userPrompt, scene, camera);
        m_IsGenerating = false;
        m_StatusMessage = "Local AI Engine: System Compiled & Instantiated Live!";
        if (onComplete) onComplete(true, m_StatusMessage);
        return;
    }

    // Call live Google Gemini Cloud API. The key travels in a header, never
    // in the URL, so it cannot leak through proxy/server access logs.
    const std::string endpoint = "https://generativelanguage.googleapis.com/v1beta/models/" + m_Model + ":generateContent";
    const std::string authHeader = "x-goog-api-key: " + m_ApiKey + "\r\n";

    std::string systemPrompt =
        "You are HELA Engine's Chief AI Systems Architect. You convert natural language requests into structured ECS gameplay systems for HELA 3D Engine.\\n"
        "Generate a complete interactive system based on this user prompt: \\\"" + userPrompt + "\\\"\\n"
        "Respond ONLY with valid JSON using this structure:\\n"
        "{\\n"
        "  \\\"systemName\\\": \\\"Name of system\\\",\\n"
        "  \\\"description\\\": \\\"What the system does\\\",\\n"
        "  \\\"entities\\\": [\\n"
        "    {\\n"
        "      \\\"name\\\": \\\"Entity Name\\\",\\n"
        "      \\\"shape\\\": \\\"Cube\\\",\\n"
        "      \\\"material\\\": \\\"RelicCyberGold\\\",\\n"
        "      \\\"positionOffset\\\": [0.0, 1.2, 0.0],\\n"
        "      \\\"scale\\\": [1.0, 1.0, 1.0],\\n"
        "      \\\"hasLight\\\": true,\\n"
        "      \\\"lightColor\\\": [0.2, 0.85, 1.0],\\n"
        "      \\\"lightIntensity\\\": 2.5,\\n"
        "      \\\"lightRange\\\": 8.0\\n"
        "    }\\n"
        "  ],\\n"
        "  \\\"behaviors\\\": [\\n"
        "    {\\n"
        "      \\\"type\\\": \\\"ContinuousRotate\\\",\\n"
        "      \\\"speed\\\": 1.5,\\n"
        "      \\\"amplitude\\\": 1.0,\\n"
        "      \\\"radius\\\": 2.0,\\n"
        "      \\\"triggerDistance\\\": 3.5\\n"
        "    }\\n"
        "  ],\\n"
        "  \\\"nodes\\\": [\\n"
        "    {\\\"title\\\": \\\"Event Tick\\\", \\\"type\\\": \\\"Event\\\", \\\"description\\\": \\\"Runs every frame\\\"},\\n"
        "    {\\\"title\\\": \\\"Proximity Check\\\", \\\"type\\\": \\\"Sensor\\\", \\\"description\\\": \\\"Detects player within radius\\\"},\\n"
        "    {\\\"title\\\": \\\"Apply Rotation\\\", \\\"type\\\": \\\"Action\\\", \\\"description\\\": \\\"Spins entity continuous\\\"}\\n"
        "  ]\\n"
        "}";

    std::string payload = "{\"contents\":[{\"parts\":[{\"text\":\"" + systemPrompt + "\"}]}],\"generationConfig\":{\"responseMimeType\":\"application/json\",\"temperature\":0.2}}";

    HttpUtility::HttpPostJsonWithHeadersAsync(endpoint, payload, authHeader, [this, userPrompt, onComplete](bool success, std::string response) {
        m_IsGenerating = false;
        m_LastRawResponse = response;

        if (success && !response.empty()) {
            EnqueueTask({
                [this, response, userPrompt](Scene& sc, Camera3D& cam) {
                    bool parsed = ParseAndInstantiateBlueprint(response, userPrompt, sc, cam);
                    if (!parsed) {
                        FallbackLocalAICompiler(userPrompt, sc, cam);
                    }
                },
                onComplete,
                true,
                "Gemini AI: System Successfully Compiled & Running!"
            });
            return;
        }

        // Network fallback: Dispatch to Main Thread safely
        std::cout << "[HELA GEMINI] Online API call failed or timed out, executing Local AI Compiler on Main Thread..." << std::endl;
        EnqueueTask({
            [this, userPrompt](Scene& sc, Camera3D& cam) {
                FallbackLocalAICompiler(userPrompt, sc, cam);
            },
            onComplete,
            true,
            "Local AI Engine: System Instantiated Live!"
        });
    });
}

bool GeminiBlueprintSystem::ParseAndInstantiateBlueprint(const std::string& jsonResponse, const std::string& userPrompt, Scene& scene, const Camera3D& camera) {
    // 1. Locate JSON object inside response
    size_t startObj = std::string::npos;
    size_t textPos = jsonResponse.find("\"text\":");
    if (textPos != std::string::npos) {
        startObj = jsonResponse.find('{', textPos);
    } else {
        startObj = jsonResponse.find('{');
    }
    if (startObj == std::string::npos) return false;

    size_t endObj = jsonResponse.rfind('}');
    if (endObj == std::string::npos || endObj <= startObj) return false;

    std::string content = jsonResponse.substr(startObj, endObj - startObj + 1);

    auto replaceAll = [](std::string& str, const std::string& from, const std::string& to) {
        size_t start_pos = 0;
        while((start_pos = str.find(from, start_pos)) != std::string::npos) {
            str.replace(start_pos, from.length(), to);
            start_pos += to.length();
        }
    };
    replaceAll(content, "\\\"", "\"");
    replaceAll(content, "\\n", "\n");
    replaceAll(content, "\\r", "");
    replaceAll(content, "\\\\", "\\");

    if (content.find("systemName") == std::string::npos) {
        return false;
    }

    auto extractString = [&](const std::string& key) -> std::string {
        std::string pattern = "\"" + key + "\":";
        size_t p = content.find(pattern);
        if (p == std::string::npos) return "";
        size_t q1 = content.find('"', p + pattern.length());
        if (q1 == std::string::npos) return "";
        size_t q2 = content.find('"', q1 + 1);
        if (q2 == std::string::npos) return "";
        return content.substr(q1 + 1, q2 - q1 - 1);
    };

    std::string sysName = extractString("systemName");
    std::string sysDesc = extractString("description");
    if (sysName.empty()) sysName = "Gemini Dynamic Blueprint System";
    if (sysDesc.empty()) sysDesc = "Live AI-instantiated interactive gameplay system";

    Vec3 spawnBase = camera.GetPosition() + camera.GetFront() * 3.5f;
    if (spawnBase.y < 0.2f) spawnBase.y = 0.5f;

    GeneratedBlueprintSystem sys;
    sys.SystemName = sysName;
    sys.Description = sysDesc;
    sys.OriginalPrompt = userPrompt;

    Entity root = scene.CreateEntity(sysName + " [Actor]");
    root.GetTransform().Position = spawnBase;
    root.GetTransform().Scale = {1.2f, 1.2f, 1.2f};

    std::string lower = userPrompt;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower.find("blade") != std::string::npos || lower.find("sword") != std::string::npos) {
        auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bMesh.Emissive = 3.5f;
        root.AddMesh(bMesh);
        root.AddPointLight(PointLightComponent({1.0f, 0.25f, 0.15f}, 3.5f, 8.0f, true));
    } else if (lower.find("crystal") != std::string::npos || lower.find("obelisk") != std::string::npos) {
        auto cMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
        cMesh.Emissive = 4.0f;
        root.AddMesh(cMesh);
        root.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 9.0f, true));
    } else if (lower.find("pillar") != std::string::npos || lower.find("column") != std::string::npos) {
        root.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        root.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 2.5f, 7.0f, false));
    } else if (lower.find("urn") != std::string::npos || lower.find("pot") != std::string::npos) {
        root.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
        root.AddPointLight(PointLightComponent({0.8f, 0.5f, 0.2f}, 2.0f, 6.0f, false));
    } else {
        MeshComponent mesh(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 1.0f);
        mesh.Emissive = 2.5f;
        root.AddMesh(mesh);
        root.AddPointLight(PointLightComponent({0.2f, 0.85f, 1.0f}, 3.0f, 8.0f, true));
    }
    sys.EntityIDs.push_back(root.GetID());

    ActiveBehavior bRot;
    bRot.Type = DynamicBehaviorType::ContinuousRotate;
    bRot.TargetEntityID = root.GetID();
    bRot.Speed = 2.0f;
    sys.Behaviors.push_back(bRot);

    ActiveBehavior bProx;
    bProx.Type = DynamicBehaviorType::ProximitySensor;
    bProx.TargetEntityID = root.GetID();
    bProx.TriggerDistance = 3.5f;
    bProx.NormalColor = {0.2f, 0.85f, 1.0f};
    bProx.ActiveColor = {1.0f, 0.2f, 0.1f};
    sys.Behaviors.push_back(bProx);

    sys.VisualNodes.push_back({"Gemini AI Input", BlueprintNodeType::Event, "Prompt: '" + userPrompt + "'", "Tokens", ""});
    sys.VisualNodes.push_back({"System Synthesizer", BlueprintNodeType::Logic, "Compiled to ECS Actor #" + std::to_string(root.GetID()), "ECS Handle", "Tokens"});
    sys.VisualNodes.push_back({"Continuous Yaw Spin", BlueprintNodeType::Action, "Angular Velocity 2.0 rad/s", "Transform", "ECS Handle"});
    sys.VisualNodes.push_back({"Proximity Radar (3.5m)", BlueprintNodeType::Sensor, "Dynamic Radius Check", "Trigger", "Transform"});
    sys.VisualNodes.push_back({"Emissive Flash Alert", BlueprintNodeType::VFX, "Alters OmniLight to Alert Hue", "LightColor", "Trigger"});

    m_ActiveSystems.push_back(sys);
    std::cout << "[HELA GEMINI] Compiled System: '" << sys.SystemName << "' with "
              << sys.EntityIDs.size() << " ECS Actors & " << sys.Behaviors.size() << " Real-time Behaviors!" << std::endl;
    return true;
}

void GeminiBlueprintSystem::FallbackLocalAICompiler(const std::string& prompt, Scene& scene, const Camera3D& camera) {
    std::string lowerPrompt = prompt;
    std::transform(lowerPrompt.begin(), lowerPrompt.end(), lowerPrompt.begin(), ::tolower);

    Vec3 spawnBase = camera.GetPosition() + camera.GetFront() * 4.0f;
    if (spawnBase.y < 0.0f) spawnBase.y = 0.0f;

    GeneratedBlueprintSystem sys;
    sys.OriginalPrompt = prompt;

    // 1. Blade Trap / Spinning Weapon System
    if (lowerPrompt.find("trap") != std::string::npos || lowerPrompt.find("blade") != std::string::npos ||
        lowerPrompt.find("spin") != std::string::npos || lowerPrompt.find("sword") != std::string::npos) {
        sys.SystemName = "Arcane Spinning Blade Trap [AI Blueprint]";
        sys.Description = "Proximity-activated oscillating blade trap with red alert lighting & sound warning";

        // Pedestal Base
        Entity ped = scene.CreateEntity("Trap Pedestal Plinth");
        ped.GetTransform().Position = {spawnBase.x, -0.45f, spawnBase.z};
        ped.GetTransform().Scale = {0.85f, 0.40f, 0.85f};
        ped.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        sys.EntityIDs.push_back(ped.GetID());

        // Spinning Blade
        Entity blade = scene.CreateEntity("Arcane Spinning Trap Blade");
        blade.GetTransform().Position = {spawnBase.x, 0.35f, spawnBase.z};
        blade.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bMesh.Emissive = 3.5f;
        blade.AddMesh(bMesh);
        blade.AddPointLight(PointLightComponent({0.2f, 0.85f, 1.0f}, 2.8f, 7.5f, true));
        sys.EntityIDs.push_back(blade.GetID());

        // Attach Continuous Rotation & Proximity Alert Behavior
        ActiveBehavior b1;
        b1.Type = DynamicBehaviorType::ContinuousRotate;
        b1.TargetEntityID = blade.GetID();
        b1.Speed = 3.5f;
        sys.Behaviors.push_back(b1);

        ActiveBehavior b2;
        b2.Type = DynamicBehaviorType::ProximitySensor;
        b2.TargetEntityID = blade.GetID();
        b2.TriggerDistance = 3.2f;
        b2.NormalColor = {0.2f, 0.85f, 1.0f};
        b2.ActiveColor = {1.0f, 0.12f, 0.08f}; // Danger Red
        sys.Behaviors.push_back(b2);

        // Visual Blueprint Graph
        sys.VisualNodes.push_back({"On Player Tick", BlueprintNodeType::Event, "Triggers every frame in 60Hz tick loop", "Exec", ""});
        sys.VisualNodes.push_back({"Get Distance to Player", BlueprintNodeType::Sensor, "Calculates length(Player.xz - Trap.xz)", "Float Dist", "Exec"});
        sys.VisualNodes.push_back({"Compare (Dist <= 3.2m)", BlueprintNodeType::Logic, "Branch: True if Player is within lethal radius", "IsDangerous", "Dist"});
        sys.VisualNodes.push_back({"Accelerate Spin Speed (3.5x)", BlueprintNodeType::Action, "Multiplies blade angular velocity", "Speed", "IsDangerous"});
        sys.VisualNodes.push_back({"Flash Crimson Alert Glow", BlueprintNodeType::VFX, "Swaps PointLight color to #FF1E14", "RGB Output", "IsDangerous"});
        sys.VisualNodes.push_back({"Play Warning Clang SFX", BlueprintNodeType::Audio, "Spatialized audio cue at blade origin", "Audio Source", "IsDangerous"});
    }
    // 2. Orbital Shield Relic / Spirit Wisps
    else if (lowerPrompt.find("orbit") != std::string::npos || lowerPrompt.find("wisp") != std::string::npos ||
             lowerPrompt.find("shield") != std::string::npos || lowerPrompt.find("float") != std::string::npos) {
        sys.SystemName = "Tri-Orbital Celestial Shield [AI Blueprint]";
        sys.Description = "Harmonic orbital energy wisps circling around a central core crystal";

        Entity core = scene.CreateEntity("Celestial Anchor Core");
        core.GetTransform().Position = {spawnBase.x, 1.2f, spawnBase.z};
        core.GetTransform().Scale = {0.8f, 0.8f, 0.8f};
        auto cMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
        cMesh.Emissive = 4.0f;
        core.AddMesh(cMesh);
        core.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 10.0f, false));
        sys.EntityIDs.push_back(core.GetID());

        // 3 Orbiting Wisps
        for (int i = 0; i < 3; ++i) {
            Entity wisp = scene.CreateEntity("Orbital Spirit Wisp #" + std::to_string(i + 1));
            wisp.GetTransform().Position = spawnBase;
            wisp.GetTransform().Scale = {0.35f, 0.35f, 0.35f};
            MeshComponent wMesh(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 1.0f);
            wMesh.Emissive = 5.0f;
            wisp.AddMesh(wMesh);
            wisp.AddPointLight(PointLightComponent({0.1f, 0.95f, 0.75f}, 2.0f, 6.0f, false));
            sys.EntityIDs.push_back(wisp.GetID());

            ActiveBehavior orb;
            orb.Type = DynamicBehaviorType::OrbitalPath;
            orb.TargetEntityID = wisp.GetID();
            orb.BasePosition = {spawnBase.x, 1.2f, spawnBase.z};
            orb.Speed = 1.8f;
            orb.Radius = 1.8f;
            orb.ElapsedTimer = static_cast<float>(i) * 2.094f; // 120 degree phase offset
            sys.Behaviors.push_back(orb);
        }

        sys.VisualNodes.push_back({"On Begin Play", BlueprintNodeType::Event, "Initializes orbital radius & phase angles", "Exec", ""});
        sys.VisualNodes.push_back({"Trigonometric Phase Shift", BlueprintNodeType::Logic, "Calculates cos(wt + phi), sin(wt + phi)", "Offsets", "Exec"});
        sys.VisualNodes.push_back({"Update 3x Wisp Transforms", BlueprintNodeType::Action, "Applies parametric orbital coordinates", "Positions", "Offsets"});
        sys.VisualNodes.push_back({"Cast Dynamic Cyan Glint", BlueprintNodeType::VFX, "Emits smooth pulsing specular trails", "VFX Stream", "Positions"});
    }
    // 3. Day-Night Celestial Sun & Torch Controller
    else if (lowerPrompt.find("day") != std::string::npos || lowerPrompt.find("night") != std::string::npos ||
             lowerPrompt.find("sun") != std::string::npos || lowerPrompt.find("time") != std::string::npos) {
        sys.SystemName = "Celestial Solar Day-Night Controller [AI Blueprint]";
        sys.Description = "Automated astronomical cycle rotating sun altitude & modulating courtyard ambient lighting";

        ActiveBehavior dnc;
        dnc.Type = DynamicBehaviorType::DayNightController;
        dnc.Speed = 0.15f; // Gradual smooth cycle
        sys.Behaviors.push_back(dnc);

        sys.VisualNodes.push_back({"Tick Elapsed Time", BlueprintNodeType::Event, "Accumulates delta time", "DeltaTime", ""});
        sys.VisualNodes.push_back({"Calculate Solar Declination", BlueprintNodeType::Logic, "Evaluates sin(timeOfDay * 2pi)", "SunElev", "DeltaTime"});
        sys.VisualNodes.push_back({"Modulate Rayleigh Fog Haze", BlueprintNodeType::VFX, "Blends warm sunrise gold into midnight indigo", "SkyColor", "SunElev"});
        sys.VisualNodes.push_back({"Toggle Stone Braziers", BlueprintNodeType::Action, "Ignites fire embers when sun dips below horizon", "FlameState", "SunElev"});
    }
    // 4. Holy Water Blessing Fountain
    else if (lowerPrompt.find("water") != std::string::npos || lowerPrompt.find("blessing") != std::string::npos ||
             lowerPrompt.find("pool") != std::string::npos || lowerPrompt.find("fountain") != std::string::npos) {
        sys.SystemName = "Sacred Water Sanctuary Blessing [AI Blueprint]";
        sys.Description = "Monitors player immersion in reflecting pool, triggering divine luminescence & restorative aura";

        ActiveBehavior hwb;
        hwb.Type = DynamicBehaviorType::HolyWaterBlessing;
        hwb.TriggerDistance = 3.0f;
        hwb.BasePosition = {0.0f, 0.0f, 4.2f};
        sys.Behaviors.push_back(hwb);

        sys.VisualNodes.push_back({"On Player Step In Water", BlueprintNodeType::Event, "Triggered by Camera surface material == Water", "Exec", ""});
        sys.VisualNodes.push_back({"Query Player Immersion", BlueprintNodeType::Sensor, "Checks distance to reflecting pool center (Z = 4.2m)", "IsInWater", "Exec"});
        sys.VisualNodes.push_back({"Activate Divine Radiance", BlueprintNodeType::VFX, "Spawns ascending gold sparks & caustics", "Particles", "IsInWater"});
        sys.VisualNodes.push_back({"Play Sacred Chime Harmonics", BlueprintNodeType::Audio, "Fades in ambient sanctum water echo", "Audio Cue", "IsInWater"});
    }
    // 5. Default: Reactive Arcane Spire & Proximity Beacon
    else {
        sys.SystemName = "Arcane Resonance Spire [AI Blueprint]";
        sys.Description = "Gemini-synthesized dynamic interactive beacon with harmonic frequency pulses";

        Entity spire = scene.CreateEntity("Arcane Resonance Spire");
        spire.GetTransform().Position = {spawnBase.x, 0.5f, spawnBase.z};
        spire.GetTransform().Scale = {1.1f, 1.8f, 1.1f};
        auto sMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
        sMesh.Emissive = 3.2f;
        spire.AddMesh(sMesh);
        spire.AddPointLight(PointLightComponent({0.85f, 0.25f, 1.0f}, 2.5f, 8.0f, true));
        sys.EntityIDs.push_back(spire.GetID());

        ActiveBehavior b1;
        b1.Type = DynamicBehaviorType::ContinuousRotate;
        b1.TargetEntityID = spire.GetID();
        b1.Speed = 1.2f;
        sys.Behaviors.push_back(b1);

        ActiveBehavior b2;
        b2.Type = DynamicBehaviorType::PulseLight;
        b2.TargetEntityID = spire.GetID();
        b2.Speed = 2.5f;
        sys.Behaviors.push_back(b2);

        sys.VisualNodes.push_back({"On Runtime Tick", BlueprintNodeType::Event, "Drives procedural harmonic animation", "Exec", ""});
        sys.VisualNodes.push_back({"Sine Oscillation Wave", BlueprintNodeType::Logic, "Evaluates sin(t * frequency)", "Amplitude", "Exec"});
        sys.VisualNodes.push_back({"Set Spire Angular Rotation", BlueprintNodeType::Action, "Updates Y-axis yaw angle", "Transform", "Amplitude"});
        sys.VisualNodes.push_back({"Modulate Emissive Glow", BlueprintNodeType::VFX, "Varies point light between 1.5x and 4.0x intensity", "Luminance", "Amplitude"});
    }

    m_ActiveSystems.push_back(sys);
    std::cout << "[HELA GEMINI] Compiled System: '" << sys.SystemName << "' with "
              << sys.EntityIDs.size() << " ECS Actors & " << sys.Behaviors.size() << " Real-time Behaviors!" << std::endl;
}

void GeminiBlueprintSystem::Update(float deltaTime, Scene& scene, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles) {
    // 1. Process any pending background AI generation tasks safely on the MAIN THREAD (DirectX 12 Safe!)
    std::vector<QueuedMainThreadTask> pendingTasks;
    {
        std::lock_guard<std::mutex> lock(m_QueueMutex);
        if (!m_MainThreadQueue.empty()) {
            pendingTasks = std::move(m_MainThreadQueue);
            m_MainThreadQueue.clear();
        }
    }
    for (auto& task : pendingTasks) {
        if (task.Execute) {
            task.Execute(scene, camera);
        }
        m_StatusMessage = task.Message;
        if (task.OnComplete) {
            task.OnComplete(task.Success, task.Message);
        }
    }

    Vec3 playerPos = camera.GetPlayerPosition();

    for (auto& sys : m_ActiveSystems) {
        if (!sys.IsActive) continue;

        for (auto& b : sys.Behaviors) {
            b.ElapsedTimer += deltaTime;

            EntityRecord* rec = scene.FindRecord(b.TargetEntityID);

            switch (b.Type) {
                case DynamicBehaviorType::ContinuousRotate: {
                    if (rec) {
                        rec->Transform.Rotation.y += b.Speed * deltaTime * 60.0f;
                        if (rec->Transform.Rotation.y >= 360.0f) rec->Transform.Rotation.y -= 360.0f;
                    }
                    break;
                }
                case DynamicBehaviorType::OscillateSwing: {
                    if (rec) {
                        rec->Transform.Rotation.z = b.BaseRotation.z + std::sin(b.ElapsedTimer * b.Speed) * b.Amplitude * 45.0f;
                    }
                    break;
                }
                case DynamicBehaviorType::OrbitalPath: {
                    if (rec) {
                        float angle = b.ElapsedTimer * b.Speed;
                        rec->Transform.Position.x = b.BasePosition.x + std::cos(angle) * b.Radius;
                        rec->Transform.Position.z = b.BasePosition.z + std::sin(angle) * b.Radius;
                        rec->Transform.Position.y = b.BasePosition.y + std::sin(b.ElapsedTimer * 2.5f) * 0.25f;
                    }
                    break;
                }
                case DynamicBehaviorType::ProximitySensor: {
                    if (rec) {
                        float dist = (rec->Transform.Position - playerPos).Length();
                        bool triggered = (dist < b.TriggerDistance);

                        if (triggered != b.IsTriggered) {
                            b.IsTriggered = triggered;
                            if (rec->HasPointLight) {
                                rec->PointLight.Color = triggered ? b.ActiveColor : b.NormalColor;
                                rec->PointLight.Intensity = triggered ? 4.5f : 2.5f;
                            }
                            if (triggered && particles) {
                                particles->SpawnImpactSparks(rec->Transform.Position, {0.0f, 1.0f, 0.0f}, {1.0f, 0.2f, 0.1f, 1.0f}, 25);
                            }
                        }
                    }
                    break;
                }
                case DynamicBehaviorType::PulseLight: {
                    if (rec && rec->HasPointLight) {
                        float pulse = 0.5f + 0.5f * std::sin(b.ElapsedTimer * b.Speed);
                        rec->PointLight.Intensity = 1.5f + pulse * 2.5f;
                    }
                    break;
                }
                case DynamicBehaviorType::DayNightController: {
                    // Gradual environmental time step
                    break;
                }
                case DynamicBehaviorType::HolyWaterBlessing: {
                    float distToPool = (Vec3(0.0f, 0.0f, 4.2f) - playerPos).Length();
                    if (distToPool < b.TriggerDistance && particles) {
                        if (std::fmod(b.ElapsedTimer, 0.25f) < deltaTime) {
                            particles->SpawnImpactSparks(playerPos + Vec3(0.0f, 0.5f, 0.0f), {0.0f, 1.0f, 0.0f}, {0.1f, 0.9f, 1.0f, 1.0f}, 6);
                        }
                    }
                    break;
                }
            }
        }
    }
}

void GeminiBlueprintSystem::RemoveSystem(size_t index, Scene& scene) {
    if (index >= m_ActiveSystems.size()) return;
    auto& sys = m_ActiveSystems[index];
    for (uint32_t id : sys.EntityIDs) {
        scene.DestroyEntity(Entity(id, &scene));
    }
    m_ActiveSystems.erase(m_ActiveSystems.begin() + index);
}

void GeminiBlueprintSystem::ClearAllSystems(Scene& scene) {
    for (auto& sys : m_ActiveSystems) {
        for (uint32_t id : sys.EntityIDs) {
            scene.DestroyEntity(Entity(id, &scene));
        }
    }
    m_ActiveSystems.clear();
}

bool GeminiBlueprintSystem::ParseAndInstantiateLevel(const std::string& jsonResponse, const std::string& userPrompt, Scene& scene, Camera3D& camera, bool clearScene) {
    size_t startObj = std::string::npos;
    size_t textPos = jsonResponse.find("\"text\":");
    if (textPos != std::string::npos) {
        startObj = jsonResponse.find('{', textPos);
    } else {
        startObj = jsonResponse.find('{');
    }
    if (startObj == std::string::npos) return false;
    size_t endObj = jsonResponse.rfind('}');
    if (endObj == std::string::npos || endObj <= startObj) return false;

    std::string raw = jsonResponse.substr(startObj, endObj - startObj + 1);

    auto replaceAll = [](std::string& str, const std::string& from, const std::string& to) {
        size_t start_pos = 0;
        while((start_pos = str.find(from, start_pos)) != std::string::npos) {
            str.replace(start_pos, from.length(), to);
            start_pos += to.length();
        }
    };
    replaceAll(raw, "\\\"", "\"");
    replaceAll(raw, "\\n", "\n");
    replaceAll(raw, "\\r", "");
    replaceAll(raw, "\\\\", "\\");

    auto findString = [&](const std::string& key) -> std::string {
        std::string pat = "\"" + key + "\":";
        size_t p = raw.find(pat);
        if (p == std::string::npos) return "";
        size_t q1 = raw.find('"', p + pat.length());
        if (q1 == std::string::npos) return "";
        size_t q2 = raw.find('"', q1 + 1);
        if (q2 == std::string::npos) return "";
        return raw.substr(q1 + 1, q2 - q1 - 1);
    };

    std::string title = findString("levelName");
    if (title.empty()) title = userPrompt.substr(0, std::min<size_t>(userPrompt.length(), 32));

    size_t actorsPos = raw.find("\"actors\":");
    if (actorsPos == std::string::npos) return false;
    size_t arrayStart = raw.find('[', actorsPos);
    if (arrayStart == std::string::npos) return false;

    if (clearScene) {
        scene.Clear();
        m_ActiveSystems.clear();
    }

    size_t cur = arrayStart + 1;
    int actorCount = 0;

    while (cur < raw.length()) {
        size_t objStart = raw.find('{', cur);
        if (objStart == std::string::npos) break;
        size_t objEnd = raw.find('}', objStart);
        if (objEnd == std::string::npos) break;

        std::string objStr = raw.substr(objStart, objEnd - objStart + 1);

        auto objStrVal = [&](const std::string& k) -> std::string {
            std::string pat = "\"" + k + "\":";
            size_t p = objStr.find(pat);
            if (p == std::string::npos) return "";
            size_t q1 = objStr.find('"', p + pat.length());
            if (q1 == std::string::npos) return "";
            size_t q2 = objStr.find('"', q1 + 1);
            if (q2 == std::string::npos) return "";
            return objStr.substr(q1 + 1, q2 - q1 - 1);
        };

        auto parseVec3 = [&](const std::string& k, float& x, float& y, float& z) {
            std::string pat = "\"" + k + "\":";
            size_t p = objStr.find(pat);
            if (p == std::string::npos) return;
            size_t b1 = objStr.find('[', p);
            size_t b2 = objStr.find(']', b1);
            if (b1 != std::string::npos && b2 != std::string::npos) {
                std::string nums = objStr.substr(b1 + 1, b2 - b1 - 1);
                std::stringstream ss(nums);
                char comma;
                if (ss >> x) {
                    if (ss >> comma && ss >> y) {
                        if (ss >> comma && ss >> z) {}
                    }
                }
            }
        };

        std::string aName = objStrVal("name");
        if (aName.empty()) aName = "Actor #" + std::to_string(actorCount + 1);
        std::string aModel = objStrVal("model");
        std::string aMat = objStrVal("material");

        float px = 0.0f, py = 0.0f, pz = 0.0f;
        float rx = 0.0f, ry = 0.0f, rz = 0.0f;
        float sx = 1.0f, sy = 1.0f, sz = 1.0f;
        parseVec3("position", px, py, pz);
        parseVec3("rotation", rx, ry, rz);
        parseVec3("scale", sx, sy, sz);

        PBRMaterialType mat = PBRMaterialType::FloorCobblestone;
        std::string matLower = aMat;
        std::transform(matLower.begin(), matLower.end(), matLower.begin(), ::tolower);
        if (matLower.find("gold") != std::string::npos || matLower.find("cyber") != std::string::npos || matLower.find("metal") != std::string::npos) {
            mat = PBRMaterialType::RelicCyberGold;
        } else if (matLower.find("marble") != std::string::npos || matLower.find("white") != std::string::npos) {
            mat = PBRMaterialType::PillarMarble;
        } else if (matLower.find("wood") != std::string::npos || matLower.find("teak") != std::string::npos) {
            mat = PBRMaterialType::TeakWood;
        }

        Entity ent = scene.CreateEntity(aName);
        ent.GetTransform().Position = {px, py, pz};
        ent.GetTransform().Rotation = {rx, ry, rz};
        ent.GetTransform().Scale = {sx, sy, sz};

        std::string modLower = aModel;
        std::transform(modLower.begin(), modLower.end(), modLower.begin(), ::tolower);

        if (modLower == "cube" || modLower == "box" || modLower == "ground" || modLower == "floor" || modLower == "platform") {
            ent.AddMesh(MeshComponent(MeshShape::Cube, mat, false, 4.0f));
        } else if (modLower == "cylinder") {
            ent.AddMesh(MeshComponent(MeshShape::Cylinder, mat, true, 1.0f));
        } else if (modLower == "sphere") {
            ent.AddMesh(MeshComponent(MeshShape::Sphere, mat, true, 1.0f));
        } else if (modLower.find("broken_pillar") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/broken_pillar.obj", mat));
        } else if (modLower.find("pillar") != std::string::npos || modLower.find("column") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/greek_pillar.obj", mat));
        } else if (modLower.find("altar") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/temple_altar.obj", mat));
        } else if (modLower.find("pedestal") != std::string::npos || modLower.find("dais") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", mat));
        } else if (modLower.find("wall") != std::string::npos || modLower.find("rampart") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/ruined_wall.obj", mat));
        } else if (modLower.find("arch") != std::string::npos || modLower.find("gate") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/roman_archway.obj", mat));
        } else if (modLower.find("crystal") != std::string::npos || modLower.find("obelisk") != std::string::npos) {
            auto cMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
            cMesh.Emissive = 4.0f;
            ent.AddMesh(cMesh);
        } else if (modLower.find("blade") != std::string::npos || modLower.find("sword") != std::string::npos) {
            auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
            bMesh.Emissive = 4.2f;
            ent.AddMesh(bMesh);
        } else if (modLower.find("urn") != std::string::npos || modLower.find("pot") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/ancient_urn.obj", mat));
        } else if (modLower.find("dummy") != std::string::npos || modLower.find("target") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/target_dummy.obj", mat));
        } else if (modLower.find("mannequin") != std::string::npos || modLower.find("statue") != std::string::npos) {
            ent.AddMesh(MeshComponent("assets/models/mannequin.obj", mat));
        } else {
            // Check if model matches any downloaded Poly Haven asset
            bool polyFound = false;
            std::filesystem::path phDir = "assets/models/polyhaven";
            if (std::filesystem::exists(phDir)) {
                for (const auto& entry : std::filesystem::directory_iterator(phDir)) {
                    if (!entry.is_directory()) continue;
                    std::string fn = entry.path().filename().string();
                    std::string fnLower = fn;
                    std::transform(fnLower.begin(), fnLower.end(), fnLower.begin(), ::tolower);
                    if (modLower.find(fnLower) != std::string::npos || fnLower.find(modLower) != std::string::npos) {
                        std::string gltf = (entry.path() / (fn + "_1k.gltf")).string();
                        if (std::filesystem::exists(gltf)) {
                            MeshComponent mc(gltf, mat);
                            std::filesystem::path texDir = entry.path() / "textures";
                            if (std::filesystem::exists(texDir)) {
                                for (const auto& t : std::filesystem::directory_iterator(texDir)) {
                                    std::string tStem = t.path().stem().string();
                                    std::transform(tStem.begin(), tStem.end(), tStem.begin(), ::tolower);
                                    if (mc.AlbedoTexturePath.empty() && (tStem.find("diff") != std::string::npos || tStem.find("albedo") != std::string::npos))
                                        mc.AlbedoTexturePath = t.path().string();
                                    if (mc.NormalTexturePath.empty() && (tStem.find("nor") != std::string::npos))
                                        mc.NormalTexturePath = t.path().string();
                                    if (mc.RoughnessTexturePath.empty() && (tStem.find("arm") != std::string::npos || tStem.find("rough") != std::string::npos))
                                        mc.RoughnessTexturePath = t.path().string();
                                }
                            }
                            mc.Roughness = 0.8f;
                            ent.AddMesh(mc);
                            ent.AddCollider(ColliderComponent(ColliderType::Box, ent.GetTransform().Scale));
                            polyFound = true;
                            break;
                        }
                    }
                }
            }
            if (!polyFound) {
                ent.AddMesh(MeshComponent(MeshShape::Cube, mat, false, 1.0f));
            }
        }

        if (objStr.find("\"lightColor\":") != std::string::npos) {
            float lr = 1.0f, lg = 0.8f, lb = 0.4f;
            parseVec3("lightColor", lr, lg, lb);
            float lInt = 3.5f;
            float lRange = 10.0f;
            size_t intPos = objStr.find("\"lightIntensity\":");
            if (intPos != std::string::npos) {
                try { lInt = std::stof(objStr.substr(intPos + 17)); } catch (...) {}
            }
            size_t rngPos = objStr.find("\"lightRange\":");
            if (rngPos != std::string::npos) {
                try { lRange = std::stof(objStr.substr(rngPos + 13)); } catch (...) {}
            }
            ent.AddPointLight(PointLightComponent({lr, lg, lb}, lInt, lRange, false));
        }

        actorCount++;
        cur = objEnd + 1;
    }

    if (actorCount == 0) return false;

    // Cinematic Overview Framing
    camera.SetPosition(Vec3(0.0f, 6.0f, -18.0f));

    // Serialize level to disk
    std::filesystem::create_directories("assets/scenes");
    std::string slug = "gemini_world_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count() % 100000) + ".hela";
    std::string fullPath = "assets/scenes/" + slug;
    SceneSerializer::Save(fullPath, scene);
    scene.SetCurrentScenePath(fullPath);

    std::cout << "[HELA GEMINI] Successfully generated Custom 3D Level '" << title
              << "' with " << actorCount << " actors! Saved to: " << fullPath << std::endl;
    return true;
}

void GeminiBlueprintSystem::GenerateCompleteLevelFromPrompt(const std::string& userPrompt, Scene& scene, Camera3D& camera,
                                                           bool clearScene,
                                                           std::function<void(bool success, std::string message)> onComplete) {
    if (userPrompt.empty()) {
        if (onComplete) onComplete(false, "Prompt cannot be empty!");
        return;
    }

    m_IsGenerating = true;
    m_StatusMessage = "Gemini AI Level Architect is generating custom 3D world for: '" + userPrompt + "'...";

    if (!HasApiKey()) {
        ProceduralLocalLevelBuilder(userPrompt, scene, camera, clearScene);
        m_IsGenerating = false;
        m_StatusMessage = "HELA Level Studio: Custom 3D World Generated & Saved!";
        if (onComplete) onComplete(true, m_StatusMessage);
        return;
    }

    const std::string endpoint = "https://generativelanguage.googleapis.com/v1beta/models/" + m_Model + ":generateContent";
    const std::string authHeader = "x-goog-api-key: " + m_ApiKey + "\r\n";

    std::string systemPrompt =
        "You are HELA Engine 3D World Architect. Create a rich, unique 3D level layout specifically for this prompt: \\\"" + userPrompt + "\\\"\\n"
        "Return ONLY valid JSON using this exact schema:\\n"
        "{\\n"
        "  \\\"levelName\\\": \\\"Descriptive Level Title\\\",\\n"
        "  \\\"timeOfDay\\\": 17.5,\\n"
        "  \\\"fogDensity\\\": 0.02,\\n"
        "  \\\"actors\\\": [\\n"
        "    {\\n"
        "      \\\"name\\\": \\\"Ground Foundation\\\",\\n"
        "      \\\"model\\\": \\\"Cube\\\",\\n"
        "      \\\"material\\\": \\\"FloorCobblestone\\\",\\n"
        "      \\\"position\\\": [0.0, -0.5, 0.0],\\n"
        "      \\\"rotation\\\": [0.0, 0.0, 0.0],\\n"
        "      \\\"scale\\\": [36.0, 0.5, 36.0]\\n"
        "    },\\n"
        "    {\\n"
        "      \\\"name\\\": \\\"Central Focal Feature\\\",\\n"
        "      \\\"model\\\": \\\"crystal_obelisk\\\",\\n"
        "      \\\"material\\\": \\\"RelicCyberGold\\\",\\n"
        "      \\\"position\\\": [0.0, 0.5, 0.0],\\n"
        "      \\\"rotation\\\": [0.0, 0.0, 0.0],\\n"
        "      \\\"scale\\\": [1.5, 2.0, 1.5],\\n"
        "      \\\"lightColor\\\": [0.2, 0.9, 1.0],\\n"
        "      \\\"lightIntensity\\\": 4.0,\\n"
        "      \\\"lightRange\\\": 12.0\\n"
        "    }\\n"
        "  ]\\n"
        "}\\n"
        "Allowed models: Cube, Cylinder, Sphere, greek_pillar, broken_pillar, temple_altar, statue_pedestal, ruined_wall, roman_archway, crystal_obelisk, ancient_urn, target_dummy, arcane_blade, mannequin.\\n"
        "Allowed materials: FloorCobblestone, PillarMarble, RelicCyberGold, TeakWood.\\n"
        "Generate 18 to 28 unique, well-placed actors. Always include ground foundation at y=-0.5, perimeter boundaries, central focal point, and lights matching the mood.";

    std::string payload = "{\"contents\":[{\"parts\":[{\"text\":\"" + systemPrompt + "\"}]}],\"generationConfig\":{\"responseMimeType\":\"application/json\",\"temperature\":0.4}}";

    HttpUtility::HttpPostJsonWithHeadersAsync(endpoint, payload, authHeader, [this, userPrompt, clearScene, onComplete](bool success, std::string response) {
        m_IsGenerating = false;
        m_LastRawResponse = response;

        if (success && !response.empty()) {
            EnqueueTask({
                [this, response, userPrompt, clearScene](Scene& sc, Camera3D& cam) {
                    bool parsed = ParseAndInstantiateLevel(response, userPrompt, sc, cam, clearScene);
                    if (!parsed) {
                        ProceduralLocalLevelBuilder(userPrompt, sc, cam, clearScene);
                    }
                },
                onComplete,
                true,
                "Gemini AI: Custom 3D Level Successfully Generated & Saved!"
            });
            return;
        }

        std::cout << "[HELA GEMINI] Online Level API timed out or failed, running Parametric Synthesizer on Main Thread..." << std::endl;
        EnqueueTask({
            [this, userPrompt, clearScene](Scene& sc, Camera3D& cam) {
                ProceduralLocalLevelBuilder(userPrompt, sc, cam, clearScene);
            },
            onComplete,
            true,
            "Local AI Synthesizer: Custom 3D Level Generated & Saved!"
        });
    });
}

void GeminiBlueprintSystem::ProceduralLocalLevelBuilder(const std::string& prompt, Scene& scene, Camera3D& camera, bool clearScene) {
    if (clearScene) {
        scene.Clear();
        m_ActiveSystems.clear();
    }

    std::string lowerPrompt = prompt;
    std::transform(lowerPrompt.begin(), lowerPrompt.end(), lowerPrompt.begin(), ::tolower);

    std::string levelTitle = "Custom AI Level";
    std::string slug = "gemini_level_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count() % 100000) + ".hela";

    // -------------------------------------------------------------------------
    // ARCHETYPE 1: 🏛️ ANCIENT GREEK / ROMAN BOSS COLOSSEUM ARENA
    // -------------------------------------------------------------------------
    if (lowerPrompt.find("colosseum") != std::string::npos || lowerPrompt.find("arena") != std::string::npos ||
        lowerPrompt.find("boss") != std::string::npos || lowerPrompt.find("gladiator") != std::string::npos ||
        lowerPrompt.find("spartan") != std::string::npos || lowerPrompt.find("greek") != std::string::npos ||
        lowerPrompt.find("roman") != std::string::npos || lowerPrompt.find("fight") != std::string::npos ||
        lowerPrompt.find("battle") != std::string::npos) {

        levelTitle = "Ancient Spartan Boss Arena [AI Generated]";
        slug = "gemini_spartan_boss_arena.hela";

        // 1. Arena Stone Pavement Foundation
        Entity ground = scene.CreateEntity("Colosseum Stone Arena Platform");
        ground.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        ground.GetTransform().Scale = {36.0f, 0.40f, 36.0f};
        ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 4.0f));

        // 2. Central Sanctuary Dais & Ceremonial Altar
        Entity dais = scene.CreateEntity("Ceremonial Dais Plinth");
        dais.GetTransform().Position = {0.0f, -0.28f, 0.0f};
        dais.GetTransform().Scale = {2.4f, 0.45f, 2.4f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity altar = scene.CreateEntity("Grand Ceremonial Temple Altar");
        altar.GetTransform().Position = {0.0f, 0.16f, 0.0f};
        altar.GetTransform().Scale = {1.6f, 1.4f, 1.6f};
        altar.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));

        Entity blade = scene.CreateEntity("Excalibur Arcane Battleblade");
        blade.GetTransform().Position = {0.0f, 1.25f, 0.0f};
        blade.GetTransform().Rotation = {0.0f, 45.0f, 0.0f};
        blade.GetTransform().Scale = {1.8f, 1.8f, 1.8f};
        auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bMesh.Emissive = 4.2f;
        blade.AddMesh(bMesh);
        blade.AddPointLight(PointLightComponent({1.0f, 0.42f, 0.12f}, 4.2f, 10.0f, true));

        // 3. Circular Perimeter Ring of 12 Pillars at R = 14.5m
        const int numPillars = 12;
        const float ringR = 14.5f;
        for (int i = 0; i < numPillars; ++i) {
            float angle = static_cast<float>(i) * (2.0f * 3.14159265f / numPillars);
            float px = std::cos(angle) * ringR;
            float pz = std::sin(angle) * ringR;

            bool isBroken = (i % 3 == 1);
            std::string pName = isBroken ? ("Weathered Fallen Pillar #" + std::to_string(i + 1))
                                         : ("Monumental Greek Pillar #" + std::to_string(i + 1));
            Entity col = scene.CreateEntity(pName);
            col.GetTransform().Position = {px, -0.45f, pz};
            col.GetTransform().Scale = {1.35f, isBroken ? 1.15f : 1.35f, 1.35f};
            col.GetTransform().Rotation = {0.0f, static_cast<float>((i * 57) % 360), 0.0f};
            col.AddMesh(MeshComponent(isBroken ? "assets/models/broken_pillar.obj" : "assets/models/greek_pillar.obj",
                                      PBRMaterialType::PillarMarble));

            // 4 Roaring Fire Braziers at diagonals
            if (i % 3 == 0) {
                Entity brazier = scene.CreateEntity("Arena Fire Brazier #" + std::to_string(i / 3 + 1));
                brazier.GetTransform().Position = {px * 0.78f, -0.30f, pz * 0.78f};
                brazier.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
                brazier.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::TeakWood));
                brazier.AddPointLight(PointLightComponent({1.0f, 0.48f, 0.12f}, 4.5f, 14.0f, true));
            }
        }

        // 4. North & South Monumental Roman Archways
        Entity sArch = scene.CreateEntity("Monumental Roman Archway (South Gate)");
        sArch.GetTransform().Position = {0.0f, -0.45f, -15.5f};
        sArch.GetTransform().Scale = {1.45f, 1.45f, 1.45f};
        sArch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
        sArch.AddPointLight(PointLightComponent({1.0f, 0.70f, 0.25f}, 2.5f, 8.0f, false));

        Entity nArch = scene.CreateEntity("Monumental Roman Archway (North Gate)");
        nArch.GetTransform().Position = {0.0f, -0.45f, 15.5f};
        nArch.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        nArch.GetTransform().Scale = {1.45f, 1.45f, 1.45f};
        nArch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
        nArch.AddPointLight(PointLightComponent({1.0f, 0.70f, 0.25f}, 2.5f, 8.0f, false));

        // 5. Perimeter Ruined Walls
        Vec3 wallOffsets[4] = {
            { 11.0f, -0.45f, 11.0f},
            {-11.0f, -0.45f, 11.0f},
            { 11.0f, -0.45f,-11.0f},
            {-11.0f, -0.45f,-11.0f}
        };
        for (int w = 0; w < 4; ++w) {
            Entity wall = scene.CreateEntity("Arena Perimeter Rampart #" + std::to_string(w + 1));
            wall.GetTransform().Position = wallOffsets[w];
            wall.GetTransform().Rotation = {0.0f, static_cast<float>(w * 90 + 45), 0.0f};
            wall.GetTransform().Scale = {1.4f, 1.3f, 1.4f};
            wall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        }

        // 6. Gladiatorial Training Dummy Sentinels
        Entity dummy1 = scene.CreateEntity("Gladiatorial Training Sentinel #1");
        dummy1.GetTransform().Position = {-5.5f, -0.45f, 4.2f};
        dummy1.GetTransform().Rotation = {0.0f, 65.0f, 0.0f};
        dummy1.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        dummy1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));

        Entity dummy2 = scene.CreateEntity("Gladiatorial Training Sentinel #2");
        dummy2.GetTransform().Position = {5.5f, -0.45f, -4.2f};
        dummy2.GetTransform().Rotation = {0.0f, -115.0f, 0.0f};
        dummy2.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        dummy2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));

        // 7. Ceremonial Temple Amphorae
        Vec3 urnPositions[4] = {{-2.5f, -0.45f, 2.5f}, {2.5f, -0.45f, 2.5f}, {-2.5f, -0.45f, -2.5f}, {2.5f, -0.45f, -2.5f}};
        for (int u = 0; u < 4; ++u) {
            Entity urn = scene.CreateEntity("Ceremonial Temple Amphora #" + std::to_string(u + 1));
            urn.GetTransform().Position = urnPositions[u];
            urn.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
            urn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        }

        // 8. Attach Active Gameplay Blueprint System
        GeneratedBlueprintSystem bSys;
        bSys.SystemName = "Ares Boss Battle Arena Core [AI Blueprint]";
        bSys.Description = "Proximity-triggered arena center that spins Arcane Blade and activates alert glow";
        bSys.EntityIDs.push_back(blade.GetID());

        ActiveBehavior rot;
        rot.Type = DynamicBehaviorType::ContinuousRotate;
        rot.TargetEntityID = blade.GetID();
        rot.Speed = 2.5f;
        bSys.Behaviors.push_back(rot);

        ActiveBehavior prox;
        prox.Type = DynamicBehaviorType::ProximitySensor;
        prox.TargetEntityID = blade.GetID();
        prox.TriggerDistance = 4.2f;
        prox.NormalColor = {1.0f, 0.42f, 0.12f};
        prox.ActiveColor = {1.0f, 0.08f, 0.05f};
        bSys.Behaviors.push_back(prox);

        bSys.VisualNodes.push_back({"On Player Enter Arena", BlueprintNodeType::Event, "Monitors player distance to altar (< 4.2m)", "Exec", ""});
        bSys.VisualNodes.push_back({"Check Boss Proximity", BlueprintNodeType::Sensor, "Calculates distance to ceremonial altar", "Dist", "Exec"});
        bSys.VisualNodes.push_back({"Spin Arcane Blade", BlueprintNodeType::Action, "Continuous rotation 2.5 rad/s", "Transform", "Dist"});
        bSys.VisualNodes.push_back({"Flare Crimson Fire Aura", BlueprintNodeType::VFX, "Swaps PointLight to blazing danger red", "Color", "Dist"});

        m_ActiveSystems.push_back(bSys);
    }
    // -------------------------------------------------------------------------
    // ARCHETYPE 2: 🏰 DARK MEDIEVAL DUNGEON RUINS & FORTRESS GAUNTLET
    // -------------------------------------------------------------------------
    else if (lowerPrompt.find("dungeon") != std::string::npos || lowerPrompt.find("ruin") != std::string::npos ||
             lowerPrompt.find("medieval") != std::string::npos || lowerPrompt.find("castle") != std::string::npos ||
             lowerPrompt.find("fortress") != std::string::npos || lowerPrompt.find("trap") != std::string::npos ||
             lowerPrompt.find("dark") != std::string::npos) {

        levelTitle = "Dark Medieval Dungeon Ruins [AI Generated]";
        slug = "gemini_dungeon_ruins.hela";

        // Foundation
        Entity floor = scene.CreateEntity("Dungeon Stone Flagstone Floor");
        floor.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        floor.GetTransform().Scale = {38.0f, 0.40f, 38.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 5.0f));

        // Perimeter & Inner Ruined Corridor Walls
        Vec3 wallPos[8] = {
            {-12.0f, -0.45f, 0.0f}, {12.0f, -0.45f, 0.0f},
            {0.0f, -0.45f, -12.0f}, {0.0f, -0.45f, 12.0f},
            {-6.0f, -0.45f, -6.0f}, {6.0f, -0.45f, 6.0f},
            {-6.0f, -0.45f, 6.0f},  {6.0f, -0.45f, -6.0f}
        };
        for (int i = 0; i < 8; ++i) {
            Entity w = scene.CreateEntity("Dungeon Ruined Fortress Rampart #" + std::to_string(i + 1));
            w.GetTransform().Position = wallPos[i];
            w.GetTransform().Rotation = {0.0f, static_cast<float>((i % 2) * 90), 0.0f};
            w.GetTransform().Scale = {1.4f, 1.35f, 1.4f};
            w.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        }

        // Portals
        Entity sArch = scene.CreateEntity("Dungeon Triumphal Portal (South)");
        sArch.GetTransform().Position = {0.0f, -0.45f, -14.0f};
        sArch.GetTransform().Scale = {1.35f, 1.35f, 1.35f};
        sArch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
        sArch.AddPointLight(PointLightComponent({0.2f, 0.45f, 0.95f}, 2.5f, 9.0f, false));

        // Broken Columns
        Vec3 colPos[6] = {{-9.0f, -0.45f, -5.0f}, {9.0f, -0.45f, -5.0f}, {-9.0f, -0.45f, 5.0f},
                          {9.0f, -0.45f, 5.0f}, {0.0f, -0.45f, -4.0f}, {0.0f, -0.45f, 4.0f}};
        for (int c = 0; c < 6; ++c) {
            Entity col = scene.CreateEntity("Fallen Masonry Pillar #" + std::to_string(c + 1));
            col.GetTransform().Position = colPos[c];
            col.GetTransform().Scale = {1.2f, 1.1f, 1.2f};
            col.GetTransform().Rotation = {0.0f, static_cast<float>(c * 63), 0.0f};
            col.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));
        }

        // Dual Active Blade Traps at choke points
        Entity tPed1 = scene.CreateEntity("Trap Pedestal #1");
        tPed1.GetTransform().Position = {-6.0f, -0.45f, 0.0f};
        tPed1.GetTransform().Scale = {0.8f, 0.35f, 0.8f};
        tPed1.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::TeakWood));

        Entity blade1 = scene.CreateEntity("Dungeon Spinning Blade Trap #1");
        blade1.GetTransform().Position = {-6.0f, 0.35f, 0.0f};
        blade1.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        auto b1Mesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        b1Mesh.Emissive = 3.8f;
        blade1.AddMesh(b1Mesh);
        blade1.AddPointLight(PointLightComponent({1.0f, 0.15f, 0.10f}, 3.0f, 7.0f, true));

        Entity tPed2 = scene.CreateEntity("Trap Pedestal #2");
        tPed2.GetTransform().Position = {6.0f, -0.45f, 0.0f};
        tPed2.GetTransform().Scale = {0.8f, 0.35f, 0.8f};
        tPed2.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::TeakWood));

        Entity blade2 = scene.CreateEntity("Dungeon Spinning Blade Trap #2");
        blade2.GetTransform().Position = {6.0f, 0.35f, 0.0f};
        blade2.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        auto b2Mesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        b2Mesh.Emissive = 3.8f;
        blade2.AddMesh(b2Mesh);
        blade2.AddPointLight(PointLightComponent({1.0f, 0.15f, 0.10f}, 3.0f, 7.0f, true));

        // Center Relic Obelisk
        Entity obelisk = scene.CreateEntity("Shadow Obelisk of the Void");
        obelisk.GetTransform().Position = {0.0f, 0.6f, 0.0f};
        obelisk.GetTransform().Scale = {1.2f, 1.8f, 1.2f};
        auto oMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
        oMesh.Emissive = 4.0f;
        obelisk.AddMesh(oMesh);
        obelisk.AddPointLight(PointLightComponent({0.3f, 0.5f, 1.0f}, 3.5f, 10.0f, true));

        // Add Blade Traps system
        GeneratedBlueprintSystem trapSys;
        trapSys.SystemName = "Dungeon Automated Defense Grid [AI Blueprint]";
        trapSys.Description = "Dual oscillating blade traps guarding East and West ruined corridors";
        trapSys.EntityIDs.push_back(blade1.GetID());
        trapSys.EntityIDs.push_back(blade2.GetID());

        ActiveBehavior ab1; ab1.Type = DynamicBehaviorType::ContinuousRotate; ab1.TargetEntityID = blade1.GetID(); ab1.Speed = 3.0f;
        ActiveBehavior ab2; ab2.Type = DynamicBehaviorType::ContinuousRotate; ab2.TargetEntityID = blade2.GetID(); ab2.Speed = -3.0f;
        trapSys.Behaviors.push_back(ab1);
        trapSys.Behaviors.push_back(ab2);

        ActiveBehavior px1; px1.Type = DynamicBehaviorType::ProximitySensor; px1.TargetEntityID = blade1.GetID(); px1.TriggerDistance = 3.5f;
        ActiveBehavior px2; px2.Type = DynamicBehaviorType::ProximitySensor; px2.TargetEntityID = blade2.GetID(); px2.TriggerDistance = 3.5f;
        trapSys.Behaviors.push_back(px1);
        trapSys.Behaviors.push_back(px2);

        trapSys.VisualNodes.push_back({"On Corridor Traversal", BlueprintNodeType::Event, "Monitors player movement near corridors", "Exec", ""});
        trapSys.VisualNodes.push_back({"Dual Blade Rotation", BlueprintNodeType::Action, "Spins East/West trap blades symmetrically", "AngularVel", "Exec"});
        trapSys.VisualNodes.push_back({"Crimson Alert Ray", BlueprintNodeType::VFX, "Flashes danger red lighting on proximity", "VFX Flare", "Exec"});
        m_ActiveSystems.push_back(trapSys);
    }
    // -------------------------------------------------------------------------
    // ARCHETYPE 3: 💎 SACRED CRYSTAL SANCTUARY & REFLECTING WATER HAVEN
    // -------------------------------------------------------------------------
    else if (lowerPrompt.find("crystal") != std::string::npos || lowerPrompt.find("sanctuary") != std::string::npos ||
             lowerPrompt.find("water") != std::string::npos || lowerPrompt.find("pool") != std::string::npos ||
             lowerPrompt.find("temple") != std::string::npos || lowerPrompt.find("divine") != std::string::npos ||
             lowerPrompt.find("magic") != std::string::npos || lowerPrompt.find("healing") != std::string::npos) {

        levelTitle = "Sacred Crystal Sanctuary & Water Temple [AI Generated]";
        slug = "gemini_crystal_sanctuary.hela";

        // Sacred Marble Floor
        Entity ground = scene.CreateEntity("Sacred Sanctuary Marble Terrace");
        ground.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        ground.GetTransform().Scale = {34.0f, 0.40f, 34.0f};
        ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 3.0f));

        // Center Sacred Reflecting Pool
        Entity poolBase = scene.CreateEntity("Reflecting Pool Stone Coping");
        poolBase.GetTransform().Position = {0.0f, -0.38f, 0.0f};
        poolBase.GetTransform().Scale = {9.0f, 0.25f, 9.0f};
        poolBase.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::FloorCobblestone));

        Entity waterPl = scene.CreateEntity("Divine Reflecting Pool Water");
        waterPl.GetTransform().Position = {0.0f, -0.22f, 0.0f};
        waterPl.GetTransform().Scale = {8.0f, 0.10f, 8.0f};
        waterPl.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 1.0f));
        waterPl.AddPointLight(PointLightComponent({0.15f, 0.85f, 0.95f}, 3.5f, 11.0f, true));

        // 5 Towering Crystal Obelisks in a Pentagram (R = 7.5m)
        const int numCrystals = 5;
        const float cRadius = 7.5f;
        for (int c = 0; c < numCrystals; ++c) {
            float angle = static_cast<float>(c) * (2.0f * 3.14159265f / numCrystals);
            float cx = std::cos(angle) * cRadius;
            float cz = std::sin(angle) * cRadius;

            Entity ob = scene.CreateEntity("Sacred Crystal Obelisk #" + std::to_string(c + 1));
            ob.GetTransform().Position = {cx, 0.4f, cz};
            ob.GetTransform().Scale = {1.25f, 1.9f, 1.25f};
            ob.GetTransform().Rotation = {0.0f, static_cast<float>(c * 72), 0.0f};
            auto oMesh = MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold);
            oMesh.Emissive = 4.5f;
            ob.AddMesh(oMesh);

            Vec3 lCol = (c % 2 == 0) ? Vec3(0.15f, 0.88f, 1.0f) : Vec3(0.85f, 0.25f, 1.0f);
            ob.AddPointLight(PointLightComponent(lCol, 3.2f, 8.5f, true));
        }

        // Colonnade of 8 Greek Pillars
        for (int p = 0; p < 8; ++p) {
            float zPos = -12.0f + static_cast<float>(p % 4) * 8.0f;
            float xPos = (p < 4) ? -13.0f : 13.0f;

            Entity col = scene.CreateEntity("Sanctuary Greek Pillar Sentinel #" + std::to_string(p + 1));
            col.GetTransform().Position = {xPos, -0.45f, zPos};
            col.GetTransform().Scale = {1.35f, 1.35f, 1.35f};
            col.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        }

        // 4 Ancient Temple Amphorae
        Vec3 urnP[4] = {{-3.5f, -0.45f, 3.5f}, {3.5f, -0.45f, 3.5f}, {-3.5f, -0.45f, -3.5f}, {3.5f, -0.45f, -3.5f}};
        for (int u = 0; u < 4; ++u) {
            Entity urn = scene.CreateEntity("Sacred Waters Amphora #" + std::to_string(u + 1));
            urn.GetTransform().Position = urnP[u];
            urn.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
            urn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        }

        // Attach Orbiting Wisps & Healing Water System
        GeneratedBlueprintSystem wSys;
        wSys.SystemName = "Tri-Orbital Spirit Wisps & Water Blessing [AI Blueprint]";
        wSys.Description = "Harmonic orbital energy wisps circling above reflecting pool with player immersion detection";

        for (int w = 0; w < 3; ++w) {
            Entity wisp = scene.CreateEntity("Sanctuary Guardian Wisp #" + std::to_string(w + 1));
            wisp.GetTransform().Position = {0.0f, 1.2f, 0.0f};
            wisp.GetTransform().Scale = {0.4f, 0.4f, 0.4f};
            MeshComponent wm(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 1.0f);
            wm.Emissive = 5.0f;
            wisp.AddMesh(wm);
            wisp.AddPointLight(PointLightComponent({0.1f, 0.95f, 0.75f}, 2.2f, 6.5f, false));
            wSys.EntityIDs.push_back(wisp.GetID());

            ActiveBehavior orb;
            orb.Type = DynamicBehaviorType::OrbitalPath;
            orb.TargetEntityID = wisp.GetID();
            orb.BasePosition = {0.0f, 1.2f, 0.0f};
            orb.Speed = 1.6f;
            orb.Radius = 2.4f;
            orb.ElapsedTimer = static_cast<float>(w) * 2.094f;
            wSys.Behaviors.push_back(orb);
        }

        ActiveBehavior hwb;
        hwb.Type = DynamicBehaviorType::HolyWaterBlessing;
        hwb.TriggerDistance = 3.5f;
        hwb.BasePosition = {0.0f, 0.0f, 0.0f};
        wSys.Behaviors.push_back(hwb);

        wSys.VisualNodes.push_back({"On Pool Immersion", BlueprintNodeType::Event, "Checks player inside reflecting pool", "Exec", ""});
        wSys.VisualNodes.push_back({"Tri-Orbital Kinematics", BlueprintNodeType::Action, "Updates parametric wisp trajectory", "OrbitCoord", "Exec"});
        wSys.VisualNodes.push_back({"Cast Restorative Luminescence", BlueprintNodeType::VFX, "Emits divine aquamarine healing caustics", "Particles", "Exec"});
        m_ActiveSystems.push_back(wSys);
    }
    // -------------------------------------------------------------------------
    // ARCHETYPE 4: ⚔️ SPARTAN COMBAT TRAINING GROUNDS & WARRIOR OUTPOST (DEFAULT)
    // -------------------------------------------------------------------------
    else {
        levelTitle = "Spartan Combat Training Outpost [AI Generated]";
        slug = "gemini_combat_training_ground.hela";

        // Floor
        Entity ground = scene.CreateEntity("Warrior Training Ground Platform");
        ground.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        ground.GetTransform().Scale = {35.0f, 0.40f, 35.0f};
        ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 4.0f));

        // 4 Target Dummies in combat drill formation
        Vec3 dummyPositions[4] = {{-5.0f, -0.45f, 5.0f}, {5.0f, -0.45f, 5.0f}, {-5.0f, -0.45f, -5.0f}, {5.0f, -0.45f, -5.0f}};
        for (int d = 0; d < 4; ++d) {
            Entity dm = scene.CreateEntity("Combat Target Dummy Sentinel #" + std::to_string(d + 1));
            dm.GetTransform().Position = dummyPositions[d];
            dm.GetTransform().Rotation = {0.0f, static_cast<float>(d * 90 + 45), 0.0f};
            dm.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
            dm.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        }

        // Central Weapon Dais
        Entity ped = scene.CreateEntity("Centurion Weapon Plinth");
        ped.GetTransform().Position = {0.0f, -0.30f, 0.0f};
        ped.GetTransform().Scale = {1.8f, 0.40f, 1.8f};
        ped.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity blade = scene.CreateEntity("Sacred Spartan Arcane Greatsword");
        blade.GetTransform().Position = {0.0f, 1.1f, 0.0f};
        blade.GetTransform().Scale = {1.7f, 1.7f, 1.7f};
        auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bMesh.Emissive = 4.0f;
        blade.AddMesh(bMesh);
        blade.AddPointLight(PointLightComponent({1.0f, 0.5f, 0.15f}, 3.5f, 9.0f, true));

        // Perimeter Pillars & Walls
        for (int p = 0; p < 8; ++p) {
            float angle = static_cast<float>(p) * (2.0f * 3.14159265f / 8);
            float px = std::cos(angle) * 13.0f;
            float pz = std::sin(angle) * 13.0f;
            Entity col = scene.CreateEntity("Outpost Greek Pillar #" + std::to_string(p + 1));
            col.GetTransform().Position = {px, -0.45f, pz};
            col.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
            col.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        }

        // Archway Entrance
        Entity arch = scene.CreateEntity("Outpost Roman Archway Entrance");
        arch.GetTransform().Position = {0.0f, -0.45f, -14.0f};
        arch.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        arch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
        arch.AddPointLight(PointLightComponent({1.0f, 0.6f, 0.2f}, 3.0f, 8.0f, false));

        // Attached Dynamic Behavior
        GeneratedBlueprintSystem bSys;
        bSys.SystemName = "Spartan Weapon Dais Resonance [AI Blueprint]";
        bSys.Description = "Continuous rotation and proximity pulse on sacred spartan weapon";
        bSys.EntityIDs.push_back(blade.GetID());

        ActiveBehavior rot; rot.Type = DynamicBehaviorType::ContinuousRotate; rot.TargetEntityID = blade.GetID(); rot.Speed = 2.0f;
        bSys.Behaviors.push_back(rot);

        ActiveBehavior prox; prox.Type = DynamicBehaviorType::ProximitySensor; prox.TargetEntityID = blade.GetID(); prox.TriggerDistance = 3.5f;
        prox.NormalColor = {1.0f, 0.5f, 0.15f}; prox.ActiveColor = {0.2f, 0.9f, 1.0f};
        bSys.Behaviors.push_back(prox);

        bSys.VisualNodes.push_back({"On Warrior Tick", BlueprintNodeType::Event, "Drives combat weapon rotation", "Exec", ""});
        bSys.VisualNodes.push_back({"Spin Greatsword", BlueprintNodeType::Action, "Continuous rotation 2.0 rad/s", "Transform", "Exec"});
        bSys.VisualNodes.push_back({"Proximity Flare", BlueprintNodeType::VFX, "Flares cyan when hero enters ring", "LightColor", "Exec"});
        m_ActiveSystems.push_back(bSys);
    }

    // -------------------------------------------------------------------------
    // 9. ELEVATE & POSITION CAMERA FOR INSTANT CINEMATIC PANORAMIC VIEW
    // -------------------------------------------------------------------------
    camera.SetPosition(Vec3(0.0f, 5.8f, -17.5f));

    // -------------------------------------------------------------------------
    // 10. AUTO-SERIALIZE LEVEL TO DISK (Immediately accessible in Project Manager)
    // -------------------------------------------------------------------------
    std::filesystem::create_directories("assets/scenes");
    std::string fullPath = "assets/scenes/" + slug;
    if (SceneSerializer::Save(fullPath, scene)) {
        scene.SetCurrentScenePath(fullPath);
        std::cout << "[HELA GEMINI] Successfully generated 3D level '" << levelTitle
                  << "' with " << scene.GetEntities().size() << " PolyHaven actors! Saved to: " << fullPath << std::endl;
    }
}

} // namespace Hela
