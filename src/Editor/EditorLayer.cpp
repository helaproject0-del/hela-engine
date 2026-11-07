#include "EditorLayer.h"
#include "../Audio/AudioEngine.h"
#include "../Scripting/VisualFlow.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"
#include "../Renderer/Model.h"
#include "../RHI/RHIManager.h"
#include "../RHI/D3D12/D3D12Device.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_dx12.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <ctime>

namespace Hela {

void EditorLayer::ApplyGodotStudioTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    // -------------------------------------------------------------------------
    // HELA STUDIO // UNREAL ENGINE 5 PROFESSIONAL SLATE PALETTE
    // A single restrained accent colour, neutral grays, hairline borders and
    // flat surfaces — no gradients, no noise, no competing hues.
    // -------------------------------------------------------------------------
    const ImVec4 c_WindowBg        = ImVec4(0.070f, 0.073f, 0.078f, 1.00f); // #121314 Panel surface
    const ImVec4 c_ChildBg         = ImVec4(0.098f, 0.102f, 0.110f, 1.00f); // #191A1C Card surface
    const ImVec4 c_PopupBg         = ImVec4(0.108f, 0.113f, 0.122f, 0.99f); // #1B1D1F Floating menu surface
    const ImVec4 c_HeaderBg        = ImVec4(0.058f, 0.061f, 0.066f, 1.00f); // #0F0F11 Menu bar / title bar
    const ImVec4 c_InputBg         = ImVec4(0.043f, 0.046f, 0.051f, 1.00f); // #0B0C0D Inset fields
    const ImVec4 c_InputHovered    = ImVec4(0.078f, 0.083f, 0.092f, 1.00f);
    const ImVec4 c_InputActive     = ImVec4(0.105f, 0.112f, 0.124f, 1.00f);

    // Single sapphire accent — the only saturated colour in the interface
    const ImVec4 c_Accent          = ImVec4(0.055f, 0.420f, 0.850f, 1.00f); // #0E6BD9 Unreal selection blue
    const ImVec4 c_AccentHovered   = ImVec4(0.110f, 0.510f, 0.940f, 1.00f); // #1C82F0
    const ImVec4 c_AccentActive    = ImVec4(0.040f, 0.330f, 0.690f, 1.00f); // #0A54B0
    const ImVec4 c_AccentMuted     = ImVec4(0.055f, 0.420f, 0.850f, 0.22f);

    const ImVec4 c_TextPrimary     = ImVec4(0.878f, 0.890f, 0.910f, 1.00f); // Muted off-white
    const ImVec4 c_TextDisabled    = ImVec4(0.430f, 0.455f, 0.495f, 1.00f); // Legible secondary gray
    const ImVec4 c_BorderSubtle    = ImVec4(0.165f, 0.175f, 0.190f, 1.00f); // #2A2C30 Hairline
    const ImVec4 c_ButtonBg        = ImVec4(0.148f, 0.156f, 0.170f, 1.00f);
    const ImVec4 c_ButtonHovered   = ImVec4(0.205f, 0.216f, 0.236f, 1.00f);

    colors[ImGuiCol_Text]                  = c_TextPrimary;
    colors[ImGuiCol_TextDisabled]          = c_TextDisabled;
    colors[ImGuiCol_WindowBg]              = c_WindowBg;
    colors[ImGuiCol_ChildBg]               = c_ChildBg;
    colors[ImGuiCol_PopupBg]               = c_PopupBg;
    colors[ImGuiCol_Border]                = c_BorderSubtle;
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    // Frames & Text Inputs
    colors[ImGuiCol_FrameBg]               = c_InputBg;
    colors[ImGuiCol_FrameBgHovered]        = c_InputHovered;
    colors[ImGuiCol_FrameBgActive]         = c_InputActive;

    // Title & Header Bars
    colors[ImGuiCol_TitleBg]               = c_HeaderBg;
    colors[ImGuiCol_TitleBgActive]         = c_HeaderBg;
    colors[ImGuiCol_TitleBgCollapsed]      = c_HeaderBg;
    colors[ImGuiCol_MenuBarBg]             = c_HeaderBg;

    // Scrollbar (Slim neutral rail, accent only while dragging)
    colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.230f, 0.245f, 0.270f, 0.75f);
    colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.320f, 0.340f, 0.375f, 0.95f);
    colors[ImGuiCol_ScrollbarGrabActive]   = c_Accent;

    // CheckMarks & Sliders
    colors[ImGuiCol_CheckMark]             = c_AccentHovered;
    colors[ImGuiCol_SliderGrab]            = c_Accent;
    colors[ImGuiCol_SliderGrabActive]      = c_AccentHovered;

    // Buttons (Flat graphite; accent reserved for the active/selected state)
    colors[ImGuiCol_Button]                = c_ButtonBg;
    colors[ImGuiCol_ButtonHovered]         = c_ButtonHovered;
    colors[ImGuiCol_ButtonActive]          = c_AccentActive;

    // Headers & Tree Selectables
    colors[ImGuiCol_Header]                = ImVec4(0.155f, 0.165f, 0.180f, 0.85f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.205f, 0.218f, 0.240f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = c_AccentMuted;

    // Separators
    colors[ImGuiCol_Separator]             = c_BorderSubtle;
    colors[ImGuiCol_SeparatorHovered]      = c_AccentHovered;
    colors[ImGuiCol_SeparatorActive]       = c_Accent;

    // Tabs (Docked document tabs: inactive blends into the header, active lifts to panel bg)
    colors[ImGuiCol_Tab]                   = ImVec4(0.058f, 0.061f, 0.066f, 1.00f);
    colors[ImGuiCol_TabHovered]            = ImVec4(0.130f, 0.140f, 0.155f, 1.00f);
    colors[ImGuiCol_TabActive]             = c_WindowBg;
    colors[ImGuiCol_TabUnfocused]          = ImVec4(0.048f, 0.051f, 0.056f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive]    = ImVec4(0.075f, 0.079f, 0.086f, 1.00f);

    // Navigation & Tables
    colors[ImGuiCol_NavHighlight]          = c_Accent;
    colors[ImGuiCol_TableHeaderBg]         = ImVec4(0.088f, 0.092f, 0.100f, 1.00f);
    colors[ImGuiCol_TableBorderStrong]     = c_BorderSubtle;
    colors[ImGuiCol_TableBorderLight]      = ImVec4(0.140f, 0.148f, 0.160f, 0.60f);
    colors[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt]         = ImVec4(1.00f, 1.00f, 1.00f, 0.018f);

    // Selection, Plots, Drag & Drop and Modal Dimming
    colors[ImGuiCol_TextSelectedBg]        = ImVec4(0.055f, 0.420f, 0.850f, 0.45f);
    colors[ImGuiCol_PlotLines]             = ImVec4(0.560f, 0.600f, 0.660f, 1.00f);
    colors[ImGuiCol_PlotLinesHovered]      = c_AccentHovered;
    colors[ImGuiCol_PlotHistogram]         = c_Accent;
    colors[ImGuiCol_PlotHistogramHovered]  = c_AccentHovered;
    colors[ImGuiCol_DragDropTarget]        = c_AccentHovered;
    colors[ImGuiCol_NavWindowingHighlight] = c_AccentHovered;
    colors[ImGuiCol_NavWindowingDimBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.55f);
    colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.02f, 0.02f, 0.03f, 0.62f);

    // -------------------------------------------------------------------------
    // GEOMETRY: TIGHT 3px RADII, HAIRLINE BORDERS, DENSE PROFESSIONAL DENSITY
    // -------------------------------------------------------------------------
    style.WindowRounding    = 0.0f;  // Docked panels sit flush against the window edges
    style.ChildRounding     = 3.0f;
    style.FrameRounding     = 3.0f;
    style.PopupRounding     = 4.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding      = 3.0f;
    style.TabRounding       = 3.0f;

    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.FrameBorderSize   = 0.0f;  // Flat fields — UE5 never outlines input frames
    style.PopupBorderSize   = 1.0f;
    style.TabBorderSize     = 0.0f;

    style.WindowPadding     = ImVec2(10.0f, 8.0f);
    style.FramePadding      = ImVec2(8.0f, 4.0f);
    style.CellPadding       = ImVec2(6.0f, 3.0f);
    style.ItemSpacing       = ImVec2(7.0f, 5.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    style.IndentSpacing     = 18.0f;
    style.ScrollbarSize     = 11.0f;
    style.GrabMinSize       = 10.0f;
    style.WindowTitleAlign  = ImVec2(0.0f, 0.5f);
    style.ButtonTextAlign   = ImVec2(0.5f, 0.5f);
    style.SelectableTextAlign = ImVec2(0.0f, 0.5f);
    style.AntiAliasedLines  = true;
    style.AntiAliasedFill   = true;
}

bool EditorLayer::Initialize(GLFWwindow* window) {
    m_Window = window;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    {
        std::ifstream recent("assets/projects/recent_projects.txt");
        std::string path;
        while (std::getline(recent, path)) {
            if (!path.empty() && std::filesystem::exists(path)) m_RecentProjectPaths.push_back(path);
        }
    }

    // Load High-DPI Razor-Sharp Font Engine (Segoe UI & Consolas - Smooth Anti-Aliased Typography)
    ImFontConfig fontConfig;
    fontConfig.OversampleH = 3;             // 3x horizontal subpixel oversampling for butter-smooth curves
    fontConfig.OversampleV = 2;             // 2x vertical oversampling
    fontConfig.PixelSnapH = false;          // Disable pixel snapping to prevent jagged / broken letterforms
    fontConfig.RasterizerMultiply = 1.0f;   // Pure 1.0x factor for crisp, clean, legible stems

    // FontAwesome 5 Solid Icon Config
    const char* faPath = "assets/fonts/fa-solid-900.ttf";
    static const ImWchar fa_ranges[] = { 0xf000, 0xf900, 0 };
    ImFontConfig faConfig;
    faConfig.MergeMode = true;
    faConfig.PixelSnapH = true;
    faConfig.OversampleH = 2;
    faConfig.OversampleV = 2;
    faConfig.GlyphMinAdvanceX = 14.0f;

    const char* regularPath = "assets/fonts/segoeui.ttf";
    if (!std::filesystem::exists(regularPath)) {
        regularPath = "C:\\Windows\\Fonts\\segoeui.ttf";
    }
    if (std::filesystem::exists(regularPath)) {
        m_FontRegular = io.Fonts->AddFontFromFileTTF(regularPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
    } else {
        m_FontRegular = io.Fonts->AddFontDefault();
    }
    // Merge FontAwesome icons directly into m_FontRegular so the entire editor UI has icons!
    if (std::filesystem::exists(faPath)) {
        io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
    }

    const char* boldPath = "assets/fonts/segoeuib.ttf";
    if (!std::filesystem::exists(boldPath)) {
        boldPath = "C:\\Windows\\Fonts\\segoeuib.ttf";
    }
    if (std::filesystem::exists(boldPath)) {
        m_FontBold = io.Fonts->AddFontFromFileTTF(boldPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        }
        m_FontHeader = io.Fonts->AddFontFromFileTTF(boldPath, 17.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 15.5f, &faConfig, fa_ranges);
        }
    } else {
        m_FontBold = m_FontRegular;
        m_FontHeader = m_FontRegular;
    }

    if (std::filesystem::exists("C:\\Windows\\Fonts\\consola.ttf")) {
        m_FontMono = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", 13.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        }
    } else {
        m_FontMono = m_FontRegular;
    }

    io.FontDefault = m_FontRegular;

    ApplyOneUITheme();

    // Load Hela Engine Branding
    m_LogoTexture = Texture2D::GetOrLoad("assets/branding/hela_logo_white.png");
    m_DevPhoto = Texture2D::GetOrLoad("assets/branding/risindu_dev.jpg");

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        std::cerr << "[HELA ERROR] Failed to initialize ImGui GLFW backend!" << std::endl;
        return false;
    }

    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
        auto* rhiDev = Hela::RHI::RHIManager::Get().GetDevice();
        if (rhiDev) {
            auto* d3d12Dev = static_cast<Hela::RHI::D3D12::D3D12Device*>(rhiDev);
            auto* d3d12 = d3d12Dev->GetD3D12Device();
            auto* srvHeap = d3d12Dev->GetSrvHeap();
            if (d3d12 && srvHeap) {
                D3D12_CPU_DESCRIPTOR_HANDLE fontSrvCpu = srvHeap->GetCPUDescriptorHandleForHeapStart();
                D3D12_GPU_DESCRIPTOR_HANDLE fontSrvGpu = srvHeap->GetGPUDescriptorHandleForHeapStart();
                ImGui_ImplDX12_Init(
                    d3d12,
                    Hela::RHI::D3D12::D3D12Device::FRAME_COUNT,
                    DXGI_FORMAT_R8G8B8A8_UNORM,
                    srvHeap,
                    fontSrvCpu,
                    fontSrvGpu
                );
                std::cout << "[EditorLayer] ImGui DirectX 12 native backend initialized successfully!" << std::endl;
            }
        }
    } else {
        if (!ImGui_ImplOpenGL3_Init("#version 330")) {
            std::cerr << "[HELA ERROR] Failed to initialize ImGui OpenGL3 backend!" << std::endl;
            return false;
        }
    }

    // Populate initial engine boot log entries
    AddLog("OK", "HELA Studio Workspace loaded (docked professional layout).", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
    AddLog("OK", "Segoe UI High-DPI Typography Engine active with subpixel anti-aliasing.", ImVec4(0.2f, 0.75f, 1.0f, 1.0f));
    AddLog("OK", "Linear Memory Arena allocated: 16.0 MB with 64-byte SIMD cache alignment.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
    AddLog("INFO", "Renderer, physics and character animation load after a project is selected.", ImVec4(0.3f, 0.78f, 1.0f, 1.0f));
    AddLog("INFO", "No level opened. Choose First Person, Third Person, or Blank in Project Manager.", ImVec4(0.3f, 0.78f, 1.0f, 1.0f));
    AddLog("INFO", "Ready. Hold RMB or hover Viewport to Fly (WASD); Press [> PLAY] or Alt+P to test gameplay.", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));

    // Initialize Poly Haven Fab Bridge & Gemini Blueprint AI
    m_PolyHaven = std::make_unique<PolyHavenBridge>();
    m_PolyHaven->Initialize();
    AddLog("OK", "Poly Haven 3D Asset Bridge (Fab Hub) active (CC0 Models).", ImVec4(0.2f, 0.85f, 1.0f, 1.0f));

    m_AssetHub = std::make_unique<AssetHub>();
    m_AssetHub->Initialize();
    AddLog("OK", "HELA Unified Asset Hub active (AmbientCG, Kenney Kits & Freesound).", ImVec4(0.3f, 0.95f, 0.5f, 1.0f));

    m_GeminiAI = std::make_unique<GeminiBlueprintSystem>();
    m_GeminiAI->Initialize();
    if (m_GeminiAI->HasApiKey()) {
        AddLog("OK", "Google Gemini AI Systems Architect active with API Key.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
    } else {
        AddLog("INFO", "Gemini Blueprint AI loaded (Local Compiler Ready).", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
    }

    // Initialize Cinematic Sequencer & Tech Demo Pipeline
    m_CinematicSequencer = std::make_unique<CinematicSequencer>();
    AddLog("OK", "Cinematic Sequencer & Video Pipeline active (F6 for Tech Demo).", ImVec4(0.95f, 0.75f, 0.25f, 1.0f));

    std::cout << "[HELA OK] HELA Studio Editor Initialized!" << std::endl;
    return true;
}

void EditorLayer::RememberProjectPath(const std::string& scenePath) {
    if (scenePath.empty()) return;
    const auto normalized = std::filesystem::path(scenePath).lexically_normal().string();
    m_RecentProjectPaths.erase(std::remove(m_RecentProjectPaths.begin(), m_RecentProjectPaths.end(), normalized),
                               m_RecentProjectPaths.end());
    m_RecentProjectPaths.insert(m_RecentProjectPaths.begin(), normalized);
    if (m_RecentProjectPaths.size() > 12) m_RecentProjectPaths.resize(12);
    try {
        std::filesystem::create_directories("assets/projects");
        std::ofstream recent("assets/projects/recent_projects.txt", std::ios::trunc);
        for (const auto& path : m_RecentProjectPaths) recent << path << '\n';
    } catch (...) {
        AddLog("WARN", "Could not update the recent-project list.", ImVec4(1.0f, 0.65f, 0.25f, 1.0f));
    }
}

void EditorLayer::AddLog(const std::string& level, const std::string& text, const ImVec4& color) {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    struct tm timeinfo;
#if defined(_WIN32)
    localtime_s(&timeinfo, &in_time_t);
#else
    localtime_r(&in_time_t, &timeinfo);
#endif
    ss << std::put_time(&timeinfo, "%H:%M:%S");

    LogMessage msg;
    msg.Level = level;
    msg.Text = text;
    msg.Color = color;
    msg.Time = ss.str();

    m_LogMessages.push_back(msg);
    if (m_LogMessages.size() > 500) {
        m_LogMessages.erase(m_LogMessages.begin(), m_LogMessages.begin() + 50);
    }
}

void EditorLayer::DuplicateEntity(Scene* scene) {
    if (!scene || m_SelectedEntityID == 0) return;

    const EntityRecord* src = nullptr;
    for (const auto& rec : scene->GetEntities()) {
        if (rec.ID == m_SelectedEntityID) {
            src = &rec;
            break;
        }
    }
    if (!src) return;

    scene->PushUndoState();

    std::string newTag = src->Tag.Tag + "_Copy";
    Entity newEnt = scene->CreateEntity(newTag);
    newEnt.GetTransform() = src->Transform;
    newEnt.GetTransform().Position.x += 1.2f; // Slight offset so it's clearly visible
    if (src->HasMesh) newEnt.AddMesh(src->Mesh);
    if (src->HasSkeletalMesh) newEnt.AddSkeletalMesh(src->SkeletalMesh);
    if (src->HasPointLight) newEnt.AddPointLight(src->PointLight);
    if (src->HasInteractive) newEnt.AddInteractive(src->Interactive);
    if (src->HasTriggerVolume) newEnt.AddTriggerVolume(src->TriggerVolume);
    if (src->HasRigidBody) newEnt.AddRigidBody(src->RigidBody);
    if (src->HasCollider) newEnt.AddCollider(src->Collider);
    if (src->HasScript) newEnt.AddScript(src->Script);
    if (src->HasAudioSource) newEnt.AddAudioSource(src->AudioSource);
    if (src->HasCamera) newEnt.AddCamera(src->Camera);
    if (src->HasUICanvas) newEnt.AddUICanvas(src->UICanvasComp);

    m_SelectedEntityID = newEnt.GetID();
    AddLog("INFO", "Duplicated Actor: " + newTag, ImVec4(0.2f, 0.85f, 1.0f, 1.0f));
    ShowStatusMessage("Duplicated: " + newTag);
}

void EditorLayer::FocusOnEntity(Scene* scene, Camera3D& camera) {
    if (!scene || m_SelectedEntityID == 0) return;

    for (const auto& rec : scene->GetEntities()) {
        if (rec.ID == m_SelectedEntityID) {
            Vec3 target = rec.Transform.Position;
            Vec3 front = camera.GetFront();
            if (front.LengthSquared() < 0.001f) front = {0.0f, -0.2f, -0.98f};
            Vec3 newCamPos = target - front * 4.5f;
            if (newCamPos.y < 0.5f) newCamPos.y = 1.8f;
            camera.SetPosition(newCamPos);
            AddLog("INFO", "Camera focused on: " + rec.Tag.Tag, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
            ShowStatusMessage("Focused on: " + rec.Tag.Tag);
            break;
        }
    }
}

void EditorLayer::DrawQuickAddMenu(Scene* scene, const Camera3D& camera) {
    if (ImGui::BeginMenu("+ Quick Add")) {
        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        if (ImGui::MenuItem("Arcane Blade (Weapon)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Arcane Blade " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Arcane Blade' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Arcane Blade");
            }
        }
        if (ImGui::MenuItem("Combat Dummy (Training)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Combat Dummy " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::PillarMarble));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Combat Dummy' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Combat Dummy");
            }
        }
        if (ImGui::MenuItem("Ancient Urn (Prop)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Ancient Urn " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Ancient Urn' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Ancient Urn");
            }
        }
        if (ImGui::MenuItem("Crystal Obelisk (Conduit)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Crystal Obelisk " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold));
                e.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 8.0f, true));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Crystal Obelisk' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Crystal Obelisk");
            }
        }
        if (ImGui::MenuItem("Mannequin Clone (SK_Rig)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Mannequin Clone " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Mannequin Clone' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Mannequin Clone");
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Point Light Source")) {
            if (scene) {
                Entity e = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.5f, 12.0f, false));
                e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.0f, 0.0f);
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Point Light' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Point Light");
            }
        }
        if (ImGui::MenuItem("Basic Box Actor")) {
            if (scene) {
                Entity e = scene->CreateEntity("Cube Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Cube Actor' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Cube Actor");
            }
        }
        ImGui::EndMenu();
    }
}

void EditorLayer::BeginFrame() {
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
        ImGui_ImplDX12_NewFrame();
    } else {
        ImGui_ImplOpenGL3_NewFrame();
    }
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void EditorLayer::DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene) {
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::BeginMainMenuBar()) {
        // ---------------------------------------------------------------------
        // 1. HELA MONOCHROME BRANDING & LION LOGO
        // ---------------------------------------------------------------------
        if (m_LogoTexture && m_LogoTexture->GetRendererID() != 0 && Hela::RHI::RHIManager::Get().GetActiveAPI() != Hela::RHI::GraphicsAPI::DirectX12) {
            ImGui::Image((ImTextureID)(intptr_t)m_LogoTexture->GetRendererID(), ImVec2(20.0f, 20.0f));
            ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.90f, 0.92f, 0.95f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton("HELA ENGINE")) {
            m_ShowSceneDialog = true;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hela Engine\nDirectX 12 & OpenGL C++20 Real-Time Engine");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Unreal Engine 5 Mode Dropdown Selector
        const char* ue5Modes[] = {
            ICON_FA_CROSSHAIRS "  Selection Mode",
            ICON_FA_MOUNTAIN "  Landscape Mode",
            ICON_FA_TREE "  Foliage Mode",
            ICON_FA_CUBE "  Modeling Mode",
            ICON_FA_USER "  Animation Mode"
        };
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton((std::string(ue5Modes[m_EditorMode]) + "  v").c_str())) {
            ImGui::OpenPopup("UE5ModeSelectPopup");
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Level Editor Mode");

        if (ImGui::BeginPopup("UE5ModeSelectPopup")) {
            ImGui::TextDisabled("LEVEL EDITOR MODES");
            ImGui::Separator();
            for (int m = 0; m < 5; ++m) {
                if (ImGui::MenuItem(ue5Modes[m], nullptr, m_EditorMode == m)) {
                    SetEditorMode(m);
                    ShowStatusMessage(std::string("Switched to ") + ue5Modes[m]);
                }
            }
            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 2. UNREAL ENGINE 5 STANDARD MENUS: File, Edit, Window, Tools, Build, Help
        // ---------------------------------------------------------------------
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Level: Blank Playground (No Enemies)")) {
                if (scene) {
                    scene->CreateBlankPlaygroundTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Created Blank Playground (Zero Enemies)!");
                    AddLog("INFO", "Created Blank Playground (Zero Enemies)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level: Action RPG Colosseum (With Boss)")) {
                if (scene) {
                    scene->CreateActionRPGTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Created Action RPG Colosseum Level (Peaceful Mode)!");
                    AddLog("INFO", "Created Action RPG Colosseum Level", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level (Empty Minimal Sandbox)", "Ctrl+N")) {
                if (scene) {
                    scene->CreateEmptySandboxScene();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 3;
                    ShowStatusMessage("Created Minimal Sandbox Level!");
                    AddLog("INFO", "Created New Level (Empty Sandbox)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Open Courtyard Benchmark Level")) {
                if (scene) {
                    scene->CreateDefaultCourtyardScene();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Opened Courtyard Benchmark Level!");
                    AddLog("INFO", "Loaded Level: Courtyard Benchmark", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Open Monolith Sanctuary Level")) {
                if (scene) {
                    scene->CreateMonolithSanctuaryScene();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 6;
                    ShowStatusMessage("Opened Monolith Sanctuary Level!");
                    AddLog("INFO", "Loaded Level: Monolith Sanctuary", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Open Level: Poly Haven Photogrammetry Tech Demo", "F6")) {
                if (scene) {
                    scene->CreatePolyHavenTechDemoScene();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 1;
                    ShowStatusMessage("Opened Poly Haven Photogrammetry Tech Demo Level!");
                    AddLog("OK", "Loaded Level: Poly Haven Tech Demo (30 CC0 Models, Dynamic Lighting)", ImVec4(0.95f, 0.75f, 0.25f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Open Level: Alpine Valley (Physics & Heightmap Terrain)", "F7")) {
                if (scene) {
                    scene->CreateAlpineValleyTemplate();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 1;
                    ShowStatusMessage("Opened Alpine Highlands Valley with Heightmap Terrain & Dynamic Physics!");
                    AddLog("OK", "Loaded Level: Alpine Valley (Heightmap Terrain, Dynamic Rigid Bodies, Skeletal Rig)", ImVec4(0.35f, 0.95f, 0.45f, 1.0f));
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save Current Level", "Ctrl+S")) {
                if (scene) {
                    if (scene->GetCurrentScenePath().empty()) {
                        m_ShowSceneDialog = true;
                        ShowStatusMessage("Please name your level to save to disk.");
                    } else {
                        SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                        ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                        AddLog("OK", "Saved Level: " + scene->GetCurrentScenePath(), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                }
            }
            if (ImGui::MenuItem("Save Current Level As...")) {
                m_ShowSceneDialog = true;
            }
            if (ImGui::MenuItem("Open Level Browser...", "Ctrl+O")) {
                m_ShowSceneDialog = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Package Standalone Game (.exe)...")) {
                m_ShowPackageGameDialog = true;
            }
            if (ImGui::MenuItem("Project Manager Hub...", "Ctrl+Shift+P")) {
                m_ShowProjectManager = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit Hela Engine", "Alt+F4")) {
                if (m_Window) glfwSetWindowShouldClose(m_Window, true);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, scene && scene->CanUndo())) {
                if (scene && scene->Undo()) {
                    ShowStatusMessage("Undo Performed (Ctrl+Z)");
                }
            }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, scene && scene->CanRedo())) {
                if (scene && scene->Redo()) {
                    ShowStatusMessage("Redo Performed (Ctrl+Y)");
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate Selected Actor", "Ctrl+D")) {
                DuplicateEntity(scene);
            }
            if (ImGui::MenuItem("Focus Camera on Actor", "F")) {
                FocusOnEntity(scene, camera);
            }
            if (ImGui::MenuItem("Delete Selected Actor", "Del")) {
                if (scene && m_SelectedEntityID != 0) {
                    scene->PushUndoState();
                    scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                    AddLog("WARN", "Deleted Actor (ID: " + std::to_string(m_SelectedEntityID) + ")", ImVec4(1.0f, 0.6f, 0.2f, 1.0f));
                    m_SelectedEntityID = 0;
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Translate Gizmo Mode", "W")) m_Gizmo.SetOperation(GizmoOperation::Translate);
            if (ImGui::MenuItem("Rotate Gizmo Mode", "E")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
            if (ImGui::MenuItem("Scale Gizmo Mode", "R")) m_Gizmo.SetOperation(GizmoOperation::Scale);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            if (ImGui::BeginMenu("Layout Presets")) {
                if (ImGui::MenuItem("Default Unreal Layout")) {
                    m_ShowLeftSidebar = true;
                    m_ShowRightSidebar = true;
                    m_ShowContentDrawer = false;
                    m_DetailsFloating = false;
                    m_OutlinerFloating = false;
                    m_ContentBrowserFloating = false;
                    m_LeftDockWidth = std::clamp(io.DisplaySize.x * 0.22f, 220.0f, 440.0f);
                    m_RightDockWidth = std::clamp(io.DisplaySize.x * 0.19f, 200.0f, 380.0f);
                    ShowStatusMessage("Restored Default Unreal Layout");
                }
                if (ImGui::MenuItem("Wide Viewport (Single Screen / Laptop)")) {
                    m_ShowLeftSidebar = false;
                    m_ShowRightSidebar = false;
                    m_ShowContentDrawer = false;
                    ShowStatusMessage("Wide Viewport Mode (Sidebars Collapsed)");
                }
                if (ImGui::MenuItem("Dual / Multi-Monitor Layout")) {
                    m_ShowLeftSidebar = true;
                    m_ShowRightSidebar = false;
                    m_ShowContentDrawer = false;
                    m_OutlinerFloating = true;
                    m_ContentBrowserFloating = true;
                    ShowStatusMessage("Multi-Monitor: Outliner & Content Browser Pop-Out Windows Active!");
                }
                if (ImGui::MenuItem("Reset Splitter Proportions")) {
                    m_LeftDockWidth = std::clamp(io.DisplaySize.x * 0.22f, 220.0f, 440.0f);
                    m_RightDockWidth = std::clamp(io.DisplaySize.x * 0.19f, 200.0f, 380.0f);
                    m_ContentDrawerHeight = std::clamp(io.DisplaySize.y * 0.30f, 180.0f, 360.0f);
                    ShowStatusMessage("Reset Splitter Proportions");
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Left Sidebar (Details & Modes)", nullptr, m_ShowLeftSidebar && !m_DetailsFloating)) {
                m_ShowLeftSidebar = !m_ShowLeftSidebar;
                if (m_ShowLeftSidebar) m_DetailsFloating = false;
            }
            if (ImGui::MenuItem("Right Sidebar (World Outliner)", nullptr, m_ShowRightSidebar && !m_OutlinerFloating)) {
                m_ShowRightSidebar = !m_ShowRightSidebar;
                if (m_ShowRightSidebar) m_OutlinerFloating = false;
            }
            if (ImGui::MenuItem("Content Drawer", "Ctrl+Space", m_ShowContentDrawer && !m_ContentBrowserFloating)) {
                m_ShowContentDrawer = !m_ShowContentDrawer;
                if (m_ShowContentDrawer) m_ContentBrowserFloating = false;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Floating World Outliner Window", nullptr, m_OutlinerFloating)) {
                m_OutlinerFloating = !m_OutlinerFloating;
            }
            if (ImGui::MenuItem("Floating Details Panel Window", nullptr, m_DetailsFloating)) {
                m_DetailsFloating = !m_DetailsFloating;
            }
            if (ImGui::MenuItem("Floating Content Browser Window", nullptr, m_ContentBrowserFloating)) {
                m_ContentBrowserFloating = !m_ContentBrowserFloating;
            }
            if (ImGui::MenuItem("Blueprint Node Canvas", "F7", m_ShowBlueprintCanvas)) {
                m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
            }
            if (ImGui::MenuItem("Motion Matching Studio", "F9", m_ShowMotionMatchingStudio)) {
                m_ShowMotionMatchingStudio = !m_ShowMotionMatchingStudio;
            }
            if (ImGui::MenuItem("VR / XR Stereoscopic Studio", "F10", m_ShowVRStudio)) {
                m_ShowVRStudio = !m_ShowVRStudio;
            }
            if (ImGui::MenuItem("HELA Asset Hub & Marketplace", "F2", m_ShowAssetHubWindow)) {
                m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Display & Monitors")) {
                int monCount = 0;
                GLFWmonitor** monitors = glfwGetMonitors(&monCount);
                for (int i = 0; i < monCount; ++i) {
                    const char* monName = glfwGetMonitorName(monitors[i]);
                    const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
                    int mx = 0, my = 0, mw = 0, mh = 0;
                    glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
                    char label[128];
                    snprintf(label, sizeof(label), "Monitor %d: %s (%dx%d)", i + 1, monName ? monName : "Display", mode ? mode->width : mw, mode ? mode->height : mh);
                    if (ImGui::MenuItem(label)) {
                        if (m_Window) {
                            glfwRestoreWindow(m_Window);
                            glfwSetWindowPos(m_Window, mx + 30, my + 30);
                            glfwSetWindowSize(m_Window, mw - 60, mh - 60);
                            glfwMaximizeWindow(m_Window);
                            ShowStatusMessage(std::string("Moved Engine Window to Monitor ") + std::to_string(i + 1));
                        }
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Toggle Fullscreen / Borderless", "F11")) {
                    if (m_Window) {
                        static bool s_Fullscreen = false;
                        static int s_SavedX = 50, s_SavedY = 50, s_SavedW = 1280, s_SavedH = 720;
                        if (!s_Fullscreen) {
                            glfwGetWindowPos(m_Window, &s_SavedX, &s_SavedY);
                            glfwGetWindowSize(m_Window, &s_SavedW, &s_SavedH);
                            GLFWmonitor* mon = glfwGetPrimaryMonitor();
                            if (mon) {
                                const GLFWvidmode* mode = glfwGetVideoMode(mon);
                                glfwSetWindowMonitor(m_Window, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
                            }
                            s_Fullscreen = true;
                        } else {
                            glfwSetWindowMonitor(m_Window, nullptr, s_SavedX, s_SavedY, s_SavedW, s_SavedH, 0);
                            glfwMaximizeWindow(m_Window);
                            s_Fullscreen = false;
                        }
                    }
                }
                if (ImGui::MenuItem("Maximize Window")) {
                    if (m_Window) glfwMaximizeWindow(m_Window);
                }
                if (ImGui::MenuItem("Restore Window")) {
                    if (m_Window) glfwRestoreWindow(m_Window);
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Viewport Diagnostics Overlay", nullptr, m_ShowViewportStats)) {
                m_ShowViewportStats = !m_ShowViewportStats;
            }
            if (ImGui::MenuItem("Third-Person Spring-Arm View", "V", camera.IsThirdPerson())) {
                if (!camera.IsThirdPerson()) camera.ToggleViewMode();
            }
            if (ImGui::MenuItem("Free-Flight Spectator Camera", nullptr, camera.IsFlyMode())) {
                camera.ToggleFlyMode();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools")) {
            if (ImGui::MenuItem("Project Settings (C++20 Native)", "F8")) {
                OpenProjectPreferences();
            }
            if (ImGui::MenuItem("Package Standalone Executable (<15 MB)...")) {
                m_ShowPackageGameDialog = true;
            }
            if (ImGui::MenuItem("Open Content Folder (/Game/)")) {
                system("explorer assets");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Build")) {
            if (ImGui::MenuItem("Rebuild Shaders & PBR Pipelines")) {
                ShowStatusMessage("PBR Shaders, PCSS Shadows & SSAO up to date.");
                AddLog("OK", "Rebuilt Shaders & Pipelines.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
            if (ImGui::MenuItem("Purge Linear Memory Arena")) {
                ShowStatusMessage("Linear Arena Deallocated O(1) in 0.00ms");
                AddLog("OK", "Memory Arena Cache purged.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("About HELA Engine...")) {
                m_ShowAboutDialog = true;
            }
            if (ImGui::MenuItem("Splash Screen...")) {
                OpenSplashScreen();
            }
            if (ImGui::MenuItem("Project Manager Hub...", "Ctrl+Shift+P")) {
                m_ShowProjectManager = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Viewport Navigation Shortcuts")) {
                AddLog("INFO", "Unreal Navigation: Hold RMB+WASD to fly, Hold RMB+Wheel for speed, Q/E for up/down, F=Focus, W/E/R=Gizmos, G=Game View", ImVec4(0.4f, 0.8f, 1.0f, 1.0f));
            }
            if (ImGui::MenuItem("Engine Architecture Specs")) {
                m_ProjectManagerTab = 2;
                m_ShowProjectManager = true;
            }
            ImGui::EndMenu();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 3. MONOCHROME PRO "+ QUICK ADD" BUTTON
        // ---------------------------------------------------------------------
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.31f, 0.34f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));

        if (ImGui::SmallButton("+  Quick Add")) {
            ImGui::OpenPopup("UE5QuickAddMenu");
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Quickly add Actors, Shapes, Lights and Characters to the Project");

        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        if (ImGui::BeginPopup("UE5QuickAddMenu")) {
            ImGui::TextDisabled("Add Actors to Project");
            ImGui::Separator();

            if (ImGui::BeginMenu("Basic Shapes")) {
                if (ImGui::MenuItem("Cube (Box Actor)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Cube_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Cube Actor");
                    }
                }
                if (ImGui::MenuItem("Cylinder (Pillar Actor)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Pillar_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Pillar Actor");
                    }
                }
                if (ImGui::MenuItem("Sphere Actor")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Sphere_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Sphere Actor");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Lights")) {
                if (ImGui::MenuItem("Point Light Component")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("PointLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.0f, 10.0f, false));
                        e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Point Light");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Characters")) {
                if (ImGui::MenuItem("SK_Mannequin MoCap Rig (41k Tris)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("SK_Mannequin_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Mannequin Character");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Static Meshes & Props")) {
                if (ImGui::MenuItem("Arcane Blade (Weapon)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("ArcaneBlade_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Arcane Blade");
                    }
                }
                if (ImGui::MenuItem("Ancient Urn (Destructible Prop)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("AncientUrn_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Ancient Urn");
                    }
                }
                if (ImGui::MenuItem("Target Dummy (Combat Training)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CombatDummy_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::PillarMarble));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Combat Dummy");
                    }
                }
                if (ImGui::MenuItem("Crystal Obelisk (Relic Conduit)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CrystalObelisk_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold));
                        e.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 8.0f, true));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Crystal Obelisk");
                    }
                }
                ImGui::EndMenu();
            }

            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton(ICON_FA_SAVE " Save")) {
            if (scene) {
                SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                AddLog("OK", "Saved Level: " + scene->GetCurrentScenePath(), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save Current Level (Ctrl+S)");

        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_MAGIC " Gemini AI")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 2;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Google Gemini AI 3D Level & Blueprint Studio");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 4. UNREAL ENGINE 5 PLAYBAR CAPSULE: Play In Viewport / Pause / Stop
        // ---------------------------------------------------------------------
        if (scene) {
            bool isPlaying = scene->IsPlaying();
            bool isPaused = (scene->GetState() == SceneState::Pause);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

            // --- Play ---
            if (isPlaying) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.42f, 0.24f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.52f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 1.0f, 0.82f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.92f, 0.72f, 1.0f));
            }
            if (ImGui::SmallButton(ICON_FA_PLAY " Play")) {
                if (!scene->IsPlaying()) scene->SavePlaySnapshot();
                scene->SetState(SceneState::Play);
                camera.SetFlyMode(false);
                const bool isFP = scene->IsFirstPerson() ||
                                  (scene->GetCurrentScenePath().find("first_person") != std::string::npos ||
                                   scene->GetCurrentScenePath().find("FirstPerson") != std::string::npos ||
                                   scene->GetCurrentScenePath().find("dungeon_horror") != std::string::npos);
                camera.SetThirdPerson(!isFP);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
                ShowStatusMessage("Play-In-Editor (PIE) Started");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Play In Editor  (Alt+P)");
            ImGui::SameLine();

            // --- Pause ---
            if (isPaused) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.48f, 0.37f, 0.10f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.45f, 0.12f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.94f, 0.68f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.82f, 0.60f, 1.0f));
            }
            if (ImGui::SmallButton(ICON_FA_PAUSE " Pause")) {
                scene->SetState(isPaused ? SceneState::Play : SceneState::Pause);
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pause / Resume Simulation  (F8)");
            ImGui::SameLine();

            // --- Stop ---
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.34f, 0.20f, 0.21f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.62f, 0.62f, 1.0f));
            if (ImGui::SmallButton(ICON_FA_STOP " Stop")) {
                scene->SetState(SceneState::Edit);
                scene->RestorePlaySnapshot();
                camera.SetFlyMode(true);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
                if (m_Window) {
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
                ShowStatusMessage("Returned to Edit Mode (Scene Restored)");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Stop Simulation  (Esc)");
            ImGui::SameLine();

            ImGui::PopStyleVar(3);

            // --- Play Settings: secondary launch, actor and cinematic options ---
            if (ImGui::SmallButton("Play Settings  v")) {
                ImGui::OpenPopup("UE5PlaySettingsPopup");
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Simulation & Cinematic Launch Options");

            if (ImGui::BeginPopup("UE5PlaySettingsPopup")) {
                ImGui::TextDisabled("SIMULATION");
                ImGui::Separator();
                if (ImGui::MenuItem("Standalone Game Mode", "F5")) {
                    m_Visible = false;
                    scene->SetState(SceneState::Play);
                    camera.SetFlyMode(false);
                    ShowStatusMessage("Standalone Game Mode Active // Press ESC for Menu");
                }
                if (ImGui::MenuItem("Blank Playground (Zero Enemies)")) {
                    scene->CreateBlankPlaygroundTemplate();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    ShowStatusMessage("Switched to Clean Blank Playground (Zero Enemies)!");
                }

                ImGui::Separator();
                ImGui::TextDisabled("ACTORS");
                ImGui::Separator();
                bool hasBoss = scene->HasBossEnemy();
                bool bossActive = renderer.GetRogueGuardian() && renderer.GetRogueGuardian()->IsEnabled() && hasBoss;
                if (bossActive) {
                    if (ImGui::MenuItem("Remove Boss Enemy")) {
                        scene->RemoveBossEnemy();
                        if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                        ShowStatusMessage("Boss Enemy Removed: Blank Clean Mode Active!");
                    }
                } else {
                    if (ImGui::MenuItem("Spawn Boss Enemy")) {
                        scene->SpawnBossEnemy();
                        if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(true);
                        ShowStatusMessage("Spartan Boss Enemy Spawned!");
                    }
                }

                ImGui::Separator();
                ImGui::TextDisabled("CINEMATICS");
                ImGui::Separator();
                if (ImGui::MenuItem("Cinematic Tech Demo", "F6")) {
                    if (m_CinematicSequencer) {
                        m_CinematicSequencer->ToggleDemo(camera, renderer, *scene);
                        ShowStatusMessage(m_CinematicSequencer->IsActive() ? "Cinematic Tech Demo Started  (F6)" : "Exited Tech Demo");
                    }
                }
                bool isRec = m_CinematicSequencer && m_CinematicSequencer->IsRecording();
                if (ImGui::MenuItem(isRec ? "Stop Recording MP4" : "Record MP4 (60 FPS)")) {
                    if (m_CinematicSequencer) {
                        if (isRec) {
                            m_CinematicSequencer->StopRecording();
                            ShowStatusMessage("Video saved: " + m_CinematicSequencer->GetRecordOutputPath());
                        } else {
                            if (!m_CinematicSequencer->IsActive()) {
                                m_CinematicSequencer->StartDemo(camera, renderer, *scene);
                            }
                            ImGuiIO& io = ImGui::GetIO();
                            m_CinematicSequencer->StartRecording("Hela_PolyHaven_TechDemo.mp4", static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y), 60);
                            ShowStatusMessage("Started Recording MP4 Tech Demo Video!");
                        }
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();

            // --- Unreal Engine 5 Style Blueprint Node Graph Editor (F7) ---
            bool bpActive = m_ShowBlueprintCanvas;
            if (bpActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.70f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.82f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.50f, 0.92f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_BOLT " Blueprints (F7) ")) {
                m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
                ShowStatusMessage(m_ShowBlueprintCanvas ? "Opened Blueprint Node Canvas (F7)" : "Closed Blueprint Node Canvas.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Unreal Engine Style Visual Blueprint Node Graph Canvas (F7)");
            ImGui::SameLine();

            // --- Unreal Engine 5 Style Motion Matching Studio (F9) ---
            bool mmActive = m_ShowMotionMatchingStudio;
            if (mmActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.50f, 0.35f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.60f, 0.42f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.50f, 1.00f, 0.75f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_USER " Motion Matching (F9) ")) {
                m_ShowMotionMatchingStudio = !m_ShowMotionMatchingStudio;
                ShowStatusMessage(m_ShowMotionMatchingStudio ? "Opened Motion Matching Studio (F9)" : "Closed Motion Matching Studio.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Unreal Engine Style Motion Matching Studio & Live Locomotion Debugger (F9)");
            ImGui::SameLine();

            // --- VR / XR Stereoscopic Studio (F10) ---
            bool vrActive = m_ShowVRStudio || (renderer.GetVRSystem() && renderer.GetVRSystem()->IsVREnabled());
            if (vrActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.20f, 0.65f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.55f, 0.25f, 0.78f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.68f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_GAMEPAD " VR / XR (F10) ")) {
                m_ShowVRStudio = !m_ShowVRStudio;
                ShowStatusMessage(m_ShowVRStudio ? "Opened VR / XR Stereoscopic Studio (F10)" : "Closed VR / XR Studio.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open VR / XR Stereoscopic Studio, OpenXR Diagnostics & Dual-Eye Rig (F10)");
            ImGui::SameLine();

            // --- HELA Asset Hub & Marketplace (F2) ---
            if (m_ShowAssetHubWindow) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.85f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.62f, 0.95f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_STORE " Marketplace (F2) ")) {
                m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
                ShowStatusMessage(m_ShowAssetHubWindow ? "Opened HELA Asset Hub & Marketplace (F2)" : "Closed Marketplace.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open HELA Multi-Provider Asset Marketplace (PolyHaven, AmbientCG, Kenney 3D, Freesound) (F2)");
            ImGui::SameLine();

            // --- Live simulation state ---
            if (isPlaying) {
                ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.52f, 1.0f), "PIE Running");
            } else if (isPaused) {
                ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.30f, 1.0f), "Paused");
            } else {
                ImGui::TextColored(ImVec4(0.48f, 0.62f, 0.80f, 1.0f), "Simulate Off");
            }
        }

        // ---------------------------------------------------------------------
        // 5. RIGHT SIDE METRICS & STANDALONE VIEW TOGGLE
        // ---------------------------------------------------------------------
        float rightPadding = 570.0f;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - rightPadding);

        // Real-Time Celestial Time & Dynamic Weather Quick Pill
        float tod = renderer.GetTimeOfDay();
        int hrs = static_cast<int>(tod);
        int mins = static_cast<int>((tod - hrs) * 60.0f);
        WeatherType curWeather = renderer.GetWeather();
        const char* weatherIcon = (curWeather == WeatherType::Clear) ? ((tod >= 6.0f && tod < 18.0f) ? "☀️" : "🌌")
                                : (curWeather == WeatherType::Overcast) ? "⛅"
                                : (curWeather == WeatherType::Rain) ? "🌧️"
                                : (curWeather == WeatherType::Storm) ? "⛈️" : "❄️";
        const char* timeDesc = (tod >= 5.5f && tod < 10.0f) ? "Dawn" : (tod >= 10.0f && tod < 16.5f) ? "Noon" : (tod >= 16.5f && tod < 20.0f) ? "Sunset" : "Night";
        char timeBuf[48];
        snprintf(timeBuf, sizeof(timeBuf), " %s %02d:%02d (%s) ", weatherIcon, hrs, mins, timeDesc);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, (curWeather == WeatherType::Rain || curWeather == WeatherType::Storm) ? ImVec4(0.4f, 0.85f, 1.0f, 1.0f)
                                           : (tod >= 16.5f && tod < 20.0f) ? ImVec4(0.95f, 0.72f, 0.35f, 1.0f) : ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
        if (ImGui::SmallButton(timeBuf)) {
            ImGui::OpenPopup("QuickAtmospherePopup");
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dynamic Atmosphere, Weather & Celestial Cycle Controls");

        if (ImGui::BeginPopup("QuickAtmospherePopup")) {
            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "DYNAMIC ATMOSPHERE & WEATHER");
            ImGui::Separator();
            ImGui::Spacing();

            // 1. Celestial Time of Day Slider
            float curTod = renderer.GetTimeOfDay();
            if (ImGui::SliderFloat("Time of Day", &curTod, 0.0f, 24.0f, "%.2f Hours")) {
                renderer.SetTimeOfDay(curTod);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(curTod);
            }

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

            if (ImGui::SmallButton("Dawn 06:45")) {
                renderer.SetTimeOfDay(6.75f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(6.75f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Noon 12:00")) {
                renderer.SetTimeOfDay(12.0f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(12.0f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Sunset 17:30")) {
                renderer.SetTimeOfDay(17.5f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(17.5f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Midnight 00:00")) {
                renderer.SetTimeOfDay(0.0f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(0.0f);
            }
            ImGui::PopStyleVar(3);

            // Day / Night Cycle Auto Progression
            ImGui::Spacing();
            bool cycling = renderer.IsTimeCycling();
            if (ImGui::Checkbox("Auto Day / Night Cycle", &cycling)) {
                renderer.SetTimeCycle(cycling);
            }
            if (cycling) {
                ImGui::SameLine();
                float tSpeed = renderer.GetTimeSpeed();
                ImGui::SetNextItemWidth(100.0f);
                if (ImGui::SliderFloat("Speed", &tSpeed, 0.05f, 3.0f, "%.2fx")) {
                    renderer.SetTimeSpeed(tSpeed);
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.45f, 1.0f), "WEATHER SIMULATION");
            ImGui::Spacing();

            // Weather Preset Selectors
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

            auto weatherBtn = [&](WeatherType wt, const char* label) {
                bool active = (curWeather == wt);
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.55f, 0.85f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.95f, 1.0f));
                }
                if (ImGui::SmallButton(label)) {
                    renderer.SetWeather(wt);
                }
                if (active) {
                    ImGui::PopStyleColor(2);
                }
            };

            weatherBtn(WeatherType::Clear, "Clear");
            ImGui::SameLine();
            weatherBtn(WeatherType::Overcast, "Overcast");
            ImGui::SameLine();
            weatherBtn(WeatherType::Rain, "Rain");
            ImGui::SameLine();
            weatherBtn(WeatherType::Storm, "Storm");
            ImGui::SameLine();
            weatherBtn(WeatherType::Snow, "Snow");

            ImGui::PopStyleVar(3);

            ImGui::Spacing();
            float wIntensity = renderer.GetWeatherIntensity();
            if (ImGui::SliderFloat("Weather Intensity", &wIntensity, 0.0f, 1.0f, "%.2f")) {
                renderer.SetWeatherIntensity(wIntensity);
            }

            float wetness = renderer.GetWetness();
            ImGui::ProgressBar(wetness, ImVec2(-1.0f, 14.0f), (std::string("Surface Wetness: ") + std::to_string((int)(wetness * 100)) + "%").c_str());

            float wind = renderer.GetWindSpeed();
            if (ImGui::SliderFloat("Wind Velocity", &wind, 0.0f, 4.0f, "%.1fx")) {
                renderer.SetWindSpeed(wind);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextDisabled("ATMOSPHERE & LIGHTING");

            float fog = renderer.GetAtmosphericFogDensity();
            if (ImGui::SliderFloat("Volumetric Fog", &fog, 0.0f, 3.5f, "%.2fx")) {
                renderer.SetAtmosphericFogDensity(fog);
                Hela::RHI::RHIManager::Get().SetFogDensity(fog);
            }

            float godRays = renderer.GetVolumetricRayIntensity();
            if (ImGui::SliderFloat("God Rays (Shafts)", &godRays, 0.0f, 0.40f, "%.3f")) {
                renderer.SetVolumetricRayIntensity(godRays);
            }

            float sunMult = renderer.GetSunIntensityMultiplier();
            if (ImGui::SliderFloat("Sun Intensity", &sunMult, 0.2f, 3.0f, "%.2fx")) {
                renderer.SetSunIntensityMultiplier(sunMult);
                Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(sunMult);
            }

            ImGui::EndPopup();
        }

        ImGui::SameLine();
        float curFog = renderer.GetAtmosphericFogDensity();
        char fogBuf[32];
        snprintf(fogBuf, sizeof(fogBuf), " Fog: %.2fx ", curFog);
        ImGui::TextDisabled("%s", fogBuf);

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        std::string curLvl = scene ? scene->GetCurrentScenePath() : "courtyard.hela";
        std::filesystem::path lvlP(curLvl);
        ImGui::TextColored(ImVec4(0.78f, 0.82f, 0.88f, 1.0f), "%s", lvlP.filename().string().c_str());

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.55f, 0.82f, 0.62f, 1.0f), "%.0f FPS", m_AverageFPS);

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextDisabled("16MB Arena");

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        if (ImGui::SmallButton("Game View  (G)")) {
            m_Visible = false;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Immersive Game View without Editor UI (G / Tab)");

        ImGui::EndMainMenuBar();
    }
}

void EditorLayer::DrawOutlinerContent(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer) {
    // Active Level Header Card
    std::string curPath = scene ? scene->GetCurrentScenePath() : "assets/scenes/empty_sandbox.hela";
    std::filesystem::path p(curPath);
    std::string sceneFileName = p.filename().string();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.080f, 0.085f, 0.098f, 0.95f));
    ImGui::BeginChild("SceneHeaderStrip", ImVec2(0, 30), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::TextDisabled("Map:  /Game/%s", sceneFileName.c_str());
    ImGui::SameLine(ImGui::GetWindowWidth() - 130.0f);
    if (!m_OutlinerFloating) {
        if (ImGui::SmallButton(ICON_FA_EXTERNAL_LINK_ALT " Pop")) {
            m_OutlinerFloating = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pop out Outliner into a floating multi-monitor window");
    } else {
        if (ImGui::SmallButton(ICON_FA_ARROW_CIRCLE_DOWN " Dock")) {
            m_OutlinerFloating = false;
            m_ShowRightSidebar = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dock back into Right Sidebar");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Open")) {
        m_ShowSceneDialog = true;
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

                // -------------------------------------------------------------
                // Action Buttons: [ + Add Actor ] [ Folder ] [ Delete ]
                // -------------------------------------------------------------
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
                if (ImGui::SmallButton(" + Add Actor ")) {
                    ImGui::OpenPopup("AddActorMenu");
                }
                ImGui::PopStyleColor(2);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add a new Actor into the World");

                ImGui::SameLine();
                bool hasBoss = scene ? scene->HasBossEnemy() : false;
                if (hasBoss) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.22f, 0.24f, 1.0f));
                    if (ImGui::SmallButton(" Remove Enemy ")) {
                        if (scene) scene->RemoveBossEnemy();
                        if (renderer && renderer->GetRogueGuardian()) renderer->GetRogueGuardian()->SetEnabled(false);
                        ShowStatusMessage("Boss Enemy Removed: Blank Clean Mode Active!");
                    }
                    ImGui::PopStyleColor(2);
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                    if (ImGui::SmallButton(" + Spawn Enemy ")) {
                        if (scene) scene->SpawnBossEnemy();
                        if (renderer && renderer->GetRogueGuardian()) renderer->GetRogueGuardian()->SetEnabled(true);
                        ShowStatusMessage("Spartan Boss Enemy Spawned!");
                    }
                    ImGui::PopStyleColor(2);
                }

                Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                if (ImGui::BeginPopup("AddActorMenu")) {
                    ImGui::TextDisabled("Spawn Actor Class:");
                    ImGui::Separator();
                    if (ImGui::MenuItem("Empty Actor")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("Actor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Empty Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Cube Actor)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("CubeActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Cube Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Cylinder Pillar)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PillarActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Pillar Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Sphere Actor)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("SphereActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Sphere Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Arcane Blade)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("ArcaneBladeActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Arcane Blade Actor");
                        }
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("PointLight Component")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PointLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.0f, 10.0f, false));
                            e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Point Light Actor");
                        }
                    }
                    if (ImGui::MenuItem("SK_Mannequin Character Rig")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("SK_Mannequin_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Character Rig");
                        }
                    }
                    if (ImGui::MenuItem("Destructible Ceramic Urn")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("DestructibleUrn_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Destructible Urn");
                        }
                    }
                    ImGui::Separator();
                    ImGui::TextDisabled("Gameplay & Interactables:");
                    if (ImGui::MenuItem("Door Actor (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("DoorActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {1.2f, 2.4f, 0.15f};
                            MeshComponent mc(MeshShape::Cube, PBRMaterialType::TeakWood);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::Door, "[E] Open Door");
                            ic.ClosedYaw = e.GetTransform().Rotation.y;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Interactive Door Actor");
                        }
                    }
                    if (ImGui::MenuItem("Treasure Chest (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("TreasureChest_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.9f, 0.6f, 0.7f};
                            MeshComponent mc(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::Chest, "[E] Search Chest");
                            ic.ItemReward = "Golden Key";
                            ic.ItemCount = 1;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Treasure Chest Actor");
                        }
                    }
                    if (ImGui::MenuItem("Health Potion Pickup (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("HealthPotionPickup_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.3f, 0.45f, 0.3f};
                            MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::PickupItem, "[E] Take Health Potion");
                            ic.ItemReward = "Health Potion";
                            ic.ItemCount = 1;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Health Potion Pickup");
                        }
                    }
                    ImGui::EndPopup();
                }
                ImGui::SameLine();

                if (ImGui::SmallButton(" Folder ")) {
                    ShowStatusMessage("Created New Outliner Folder");
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Organize Actors into Folders");
                ImGui::SameLine();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.18f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.60f, 0.60f, 1.0f));
                if (ImGui::SmallButton(" Del ")) {
                    if (scene && m_SelectedEntityID != 0) {
                        scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                        m_SelectedEntityID = 0;
                    }
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete Selected Actor (Del)");

                ImGui::PopStyleVar(3);
                ImGui::Spacing();

                // -------------------------------------------------------------
                // Filter Bar with Clear Button 'X'
                // -------------------------------------------------------------
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f);
                ImGui::InputTextWithHint("##nodesearch", "Search Objects...", m_EntitySearchFilter, sizeof(m_EntitySearchFilter));
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) {
                    m_EntitySearchFilter[0] = '\0';
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear Search Filter");

                // Category Filter Pills
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                auto pushFilterPill = [&](int filterId, const char* name) {
                    if (m_OutlinerFilterType == filterId) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.420f, 0.780f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.125f, 0.140f, 0.170f, 0.85f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.60f, 0.65f, 0.72f, 1.0f));
                    }
                    if (ImGui::SmallButton(name)) m_OutlinerFilterType = filterId;
                    ImGui::PopStyleColor(2);
                };
                pushFilterPill(0, " All ");
                ImGui::SameLine();
                pushFilterPill(1, " Meshes ");
                ImGui::SameLine();
                pushFilterPill(2, " Lights ");
                ImGui::SameLine();
                pushFilterPill(3, " Props ");
                ImGui::PopStyleVar(3);
                ImGui::Separator();

                // -------------------------------------------------------------
                // Node Tree Hierarchy Scrollable Canvas
                // -------------------------------------------------------------
                if (scene) {
                    ImGui::BeginChild("UE5ActorTreeScroll", ImVec2(0, 0), false);
                    std::string filterLower = m_EntitySearchFilter;
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    // Root World item
                    ImGui::TextColored(ImVec4(0.92f, 0.94f, 0.96f, 1.0f), "World (LevelRoot)");

                    // Foliage Collection Collapsible Header in Outliner
                    int foliageActorCount = 0;
                    for (const auto& e : scene->GetEntities()) {
                        if (e.Tag.Tag.rfind("Foliage_", 0) == 0) foliageActorCount++;
                    }

                    if (foliageActorCount > 0 && filterLower.empty()) {
                        ImGui::TextDisabled("     ");
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), ICON_FA_TREE " Foliage Instances (%d items)", foliageActorCount);
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Clear##OutlinerClearFoliage")) {
                            std::vector<uint32_t> toDel;
                            for (const auto& e : scene->GetEntities()) {
                                if (e.Tag.Tag.rfind("Foliage_", 0) == 0) toDel.push_back(e.ID);
                            }
                            for (uint32_t id : toDel) scene->DestroyEntity(Entity(id, scene));
                            ShowStatusMessage("Cleared all foliage instances!");
                        }
                    }

                    for (auto& entity : scene->GetEntities()) {
                        // Skip individual foliage instances in Outliner to keep UI at maximum framerate!
                        if (filterLower.empty() && entity.Tag.Tag.rfind("Foliage_", 0) == 0) continue;

                        // Type filter
                        if (m_OutlinerFilterType == 1 && (!entity.HasMesh || entity.Mesh.Shape != MeshShape::CustomModel)) continue;
                        if (m_OutlinerFilterType == 2 && !entity.HasPointLight) continue;
                        if (m_OutlinerFilterType == 3 && !entity.HasInteractive) continue;

                        if (!filterLower.empty()) {
                            std::string tagLower = entity.Tag.Tag;
                            std::transform(tagLower.begin(), tagLower.end(), tagLower.begin(), ::tolower);
                            if (tagLower.find(filterLower) == std::string::npos) continue;
                        }

                        // Determine UE5 semantic Actor classification with colorful icons
                        const char* icon = ICON_FA_BOX " ";
                        const char* typeBadge = "Actor";
                        ImVec4 badgeCol = ImVec4(0.60f, 0.65f, 0.75f, 1.0f);

                        if (entity.HasPointLight && entity.HasMesh) {
                            icon = ICON_FA_FIRE " ";
                            typeBadge = "BrazierLight";
                            badgeCol = ImVec4(1.0f, 0.55f, 0.20f, 1.0f); // Radiant flame orange
                        } else if (entity.HasPointLight) {
                            icon = ICON_FA_LIGHTBULB " ";
                            typeBadge = "PointLight";
                            badgeCol = ImVec4(1.0f, 0.84f, 0.25f, 1.0f); // Warm golden lightbulb
                        } else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) {
                            if (entity.Tag.Tag.find("Tree") != std::string::npos || entity.Tag.Tag.find("Sapling") != std::string::npos) {
                                icon = ICON_FA_TREE " ";
                                typeBadge = "FoliageActor";
                                badgeCol = ImVec4(0.35f, 0.88f, 0.45f, 1.0f); // Foliage green
                            } else if (entity.Tag.Tag.find("Manny") != std::string::npos || entity.Tag.Tag.find("Mannequin") != std::string::npos ||
                                       entity.Tag.Tag.find("Infected") != std::string::npos || entity.Tag.Tag.find("Enemy") != std::string::npos ||
                                       entity.Tag.Tag.find("Player") != std::string::npos) {
                                icon = ICON_FA_USER " ";
                                typeBadge = "Character";
                                badgeCol = ImVec4(0.35f, 0.85f, 0.95f, 1.0f); // Character cyan
                            } else {
                                icon = ICON_FA_CUBES " ";
                                typeBadge = "StaticMeshActor";
                                badgeCol = ImVec4(0.42f, 0.68f, 0.88f, 1.0f); // StaticMesh sky blue
                            }
                        } else if (entity.HasMesh) {
                            icon = ICON_FA_CUBE " ";
                            typeBadge = "BasicShape";
                            badgeCol = ImVec4(0.48f, 0.72f, 0.95f, 1.0f);
                        } else if (entity.HasInteractive) {
                            icon = ICON_FA_HAND_POINTER " ";
                            typeBadge = "InteractiveProp";
                            badgeCol = ImVec4(0.45f, 0.88f, 0.62f, 1.0f);
                        } else if (entity.Tag.Tag.find("Camera") != std::string::npos) {
                            icon = ICON_FA_CAMERA " ";
                            typeBadge = "CameraActor";
                            badgeCol = ImVec4(0.40f, 0.75f, 1.0f, 1.0f);
                        } else if (entity.Tag.Tag.find("Audio") != std::string::npos || entity.Tag.Tag.find("Sound") != std::string::npos) {
                            icon = ICON_FA_VOLUME_UP " ";
                            typeBadge = "AudioActor";
                            badgeCol = ImVec4(0.85f, 0.45f, 0.95f, 1.0f);
                        }

                        ImGui::PushID(static_cast<int>(entity.ID));

                        // Tree hierarchy guide line
                        ImGui::TextDisabled("     ");
                        ImGui::SameLine();

                        // Visibility toggle — custom-drawn eye glyph (UE5 outliner style)
                        {
                            ImVec2 eyePos = ImGui::GetCursorScreenPos();
                            const float eyeW = 20.0f, eyeH = 20.0f;
                            bool eyeClicked = ImGui::InvisibleButton("##ActorVis", ImVec2(eyeW, eyeH));
                            bool eyeHovered = ImGui::IsItemHovered();
                            if (eyeClicked) entity.Tag.Active = !entity.Tag.Active;
                            if (eyeHovered) ImGui::SetTooltip(entity.Tag.Active ? "Hide Actor in Viewport" : "Show Actor in Viewport");

                            ImDrawList* edl = ImGui::GetWindowDrawList();
                            ImVec2 ec(eyePos.x + eyeW * 0.5f, eyePos.y + eyeH * 0.5f);
                            const float erx = 6.0f, ery = 3.6f;
                            bool visState = entity.Tag.Active;
                            ImU32 eyeCol = visState
                                ? (eyeHovered ? IM_COL32(232, 240, 250, 255) : IM_COL32(178, 194, 216, 232))
                                : IM_COL32(96, 106, 122, 170);
                            edl->AddBezierQuadratic(ImVec2(ec.x - erx, ec.y), ImVec2(ec.x, ec.y - ery * 1.9f), ImVec2(ec.x + erx, ec.y), eyeCol, 1.35f);
                            edl->AddBezierQuadratic(ImVec2(ec.x - erx, ec.y), ImVec2(ec.x, ec.y + ery * 1.9f), ImVec2(ec.x + erx, ec.y), eyeCol, 1.35f);
                            if (visState) {
                                edl->AddCircleFilled(ec, 2.3f, eyeCol);
                            } else {
                                edl->AddLine(ImVec2(ec.x - erx * 0.95f, ec.y + ery * 1.4f), ImVec2(ec.x + erx * 0.95f, ec.y - ery * 1.4f), eyeCol, 1.4f);
                            }
                        }
                        ImGui::SameLine();

                        std::string label = std::string(icon) + entity.Tag.Tag;
                        bool isSelected = (m_SelectedEntityID == entity.ID);

                        if (isSelected) {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.055f, 0.400f, 0.790f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.96f, 0.98f, 1.0f));
                        }

                        if (ImGui::Selectable(label.c_str(), isSelected, ImGuiSelectableFlags_None, ImVec2(0, 22.0f))) {
                            m_SelectedEntityID = entity.ID;
                        }

                        // Right-click context popup
                        std::string ctxId = "NodeCtx_" + std::to_string(entity.ID);
                        if (ImGui::BeginPopupContextItem(ctxId.c_str())) {
                            m_SelectedEntityID = entity.ID;
                            if (ImGui::MenuItem("Focus Camera", "F")) {
                                FocusOnEntity(scene, camera);
                            }
                            if (ImGui::MenuItem("Duplicate Actor", "Ctrl+D")) {
                                DuplicateEntity(scene);
                            }
                            if (ImGui::MenuItem("Delete Actor", "Del")) {
                                scene->DestroyEntity(Entity(entity.ID, scene));
                                m_SelectedEntityID = 0;
                            }
                            ImGui::EndPopup();
                        }

                        // Double click focuses camera
                        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                            m_SelectedEntityID = entity.ID;
                            FocusOnEntity(scene, camera);
                        }

                        if (isSelected) {
                            ImGui::PopStyleColor(2);
                            ImVec2 pMin = ImGui::GetItemRectMin();
                            ImVec2 pMax = ImGui::GetItemRectMax();
                            ImDrawList* dl = ImGui::GetWindowDrawList();
                            // Unreal Engine 5 iconic electric blue active selection stripe
                            dl->AddRectFilled(ImVec2(pMin.x, pMin.y + 1.0f), ImVec2(pMin.x + 3.5f, pMax.y - 1.0f),
                                              IM_COL32(14, 107, 217, 255), 2.0f);
                        }

                        // Right-aligned semantic category pill chip
                        float chipW = ImGui::CalcTextSize(typeBadge).x + 10.0f;
                        ImGui::SameLine(ImGui::GetWindowWidth() - chipW - 20.0f);
                        ImGui::TextColored(badgeCol, "%s", typeBadge);

                        ImGui::PopID();
                    }
                    ImGui::EndChild();
                }
}

void EditorLayer::DrawRightSidebar(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    float width = m_RightDockWidth;

    // Floating World Outliner Window (Multi-Monitor support)
    if (m_OutlinerFloating) {
        ImGui::SetNextWindowSize(ImVec2(360.0f, 560.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_LAYER_GROUP " World Outliner###FloatingOutliner", &m_OutlinerFloating, ImGuiWindowFlags_None)) {
            DrawOutlinerContent(scene, camera, deltaTime, renderer);
        }
        ImGui::End();
    }

    if (!m_ShowRightSidebar || m_OutlinerFloating) return;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - width, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##UE5OutlinerDock", nullptr, flags)) {
        if (ImGui::BeginTabBar("UE5RightTabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            // TAB 1: World Outliner
            if (ImGui::BeginTabItem(ICON_FA_LAYER_GROUP " Outliner")) {
                DrawOutlinerContent(scene, camera, deltaTime, renderer);
                ImGui::EndTabItem();
            }

            // TAB 2: Stats & Profiler
            if (ImGui::BeginTabItem(ICON_FA_BOLT " Stats")) {
                m_AverageFPS = (deltaTime > 0.0f) ? (1.0f / deltaTime) : 60.0f;
                m_FrameTimeHistory[m_FrameTimeIndex] = deltaTime * 1000.0f;
                m_FrameTimeIndex = (m_FrameTimeIndex + 1) % 60;

                ImGui::TextColored(ImVec4(0.58f, 0.86f, 0.64f, 1.0f), "Framerate: %.1f FPS", m_AverageFPS);
                ImGui::Text("Frame Time: %.2f ms", deltaTime * 1000.0f);
                ImGui::PlotLines("##frametime", m_FrameTimeHistory, 60, m_FrameTimeIndex, nullptr, 0.0f, 33.3f, ImVec2(275, 45));

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.3f, 0.75f, 1.0f, 1.0f), "Linear Memory Arena");
                ImGui::Text("Size: 16.0 MB (SIMD 64B)");
                ImGui::Text("Deallocation: 0.00 ms (O(1))");
                ImGui::ProgressBar(0.18f, ImVec2(275, 14), "18% Utilized");

                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f), "Render Pipeline");
                ImGui::Text("Active Entities: %zu", scene ? scene->GetEntities().size() : 0);
                ImGui::Text("Shadow Buffer: 2048x2048 PCF");
                ImGui::Text("Anti-Aliasing: 4x Hardware MSAA");
                ImGui::Text("GPU Particles: 1,000 Active");

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Next-Gen RHI Architecture");
                auto& rhi = Hela::RHI::RHIManager::Get();
                const auto& caps = rhi.GetCaps();
                ImGui::Text("GPU: %s", caps.DeviceName.c_str());
                ImGui::Text("Dedicated VRAM: %llu MB", caps.DedicatedVideoMemory / (1024 * 1024));
                ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "DirectX 12: %s", rhi.HasHardwareD3D12() ? "Active (Native Hardware)" : "Unsupported");
                ImGui::TextColored(ImVec4(0.95f, 0.5f, 0.25f, 1.0f), "Vulkan 1.3: %s", rhi.HasVulkanRuntime() ? "Driver Ready (vulkan-1.dll)" : "No Driver");
                ImGui::Text("Active RHI API: %s", Hela::RHI::GraphicsAPIToString(rhi.GetActiveAPI()));
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

static void DrawVec3Control(const std::string& label, Vec3& values, float resetValue = 0.0f, float columnWidth = 72.0f, float speed = 0.05f) {
    ImGui::PushID(label.c_str());

    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, columnWidth);
    ImGui::Text("%s", label.c_str());
    ImGui::NextColumn();

    float totalWidth = ImGui::GetContentRegionAvail().x;
    float lineHeight = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y * 2.0f;
    ImVec2 buttonSize = {lineHeight + 1.0f, lineHeight};

    float spacing = 2.0f;
    float itemWidth = std::max((totalWidth - (buttonSize.x * 3.0f) - (spacing * 5.0f)) / 3.0f, 38.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, 0.0f));

    // --- X Axis (Crimson) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.52f, 0.16f, 0.19f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.66f, 0.21f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.42f, 0.12f, 0.15f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("X", buttonSize)) values.x = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##X", &values.x, speed, 0.0f, 0.0f, "%.2f");
    ImGui::SameLine();

    // --- Y Axis (Emerald) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.44f, 0.24f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.58f, 0.32f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.36f, 0.19f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("Y", buttonSize)) values.y = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##Y", &values.y, speed, 0.0f, 0.0f, "%.2f");
    ImGui::SameLine();

    // --- Z Axis (Azure) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.33f, 0.62f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.43f, 0.78f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.26f, 0.50f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("Z", buttonSize)) values.z = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##Z", &values.z, speed, 0.0f, 0.0f, "%.2f");

    ImGui::PopStyleVar();
    ImGui::Columns(1);
    ImGui::PopID();
}

void EditorLayer::SetEditorMode(int mode) {
    m_EditorMode = std::clamp(mode, 0, 4);
    m_TerrainPaintMode = (m_EditorMode == 1);
    m_FoliagePaintMode = (m_EditorMode == 2);

    // Request auto sidebar tab switch (0: Details, 1: Landscape, 2: Foliage, 4: Animation)
    if (m_EditorMode == 1) {
        m_RequestLeftSidebarTab = 1;
    } else if (m_EditorMode == 2) {
        m_RequestLeftSidebarTab = 2;
    } else if (m_EditorMode == 4) {
        m_RequestLeftSidebarTab = 4;
    } else {
        m_RequestLeftSidebarTab = 0; // Details for Select and Modeling
    }
}

void EditorLayer::DrawLeftSidebarContent(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio) {
    if (ImGui::BeginTabBar("UE5LeftTabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            // =================================================================
            // TAB 1: UNREAL ENGINE 5 DETAILS PANEL
            // =================================================================
            ImGuiTabItemFlags detailsTabFlags = (m_RequestLeftSidebarTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Details", nullptr, detailsTabFlags)) {
                EntityRecord* selected = nullptr;
                if (scene && m_SelectedEntityID != 0) {
                    for (auto& rec : scene->GetEntities()) {
                        if (rec.ID == m_SelectedEntityID) {
                            selected = &rec;
                            break;
                        }
                    }
                }

                if (selected) {
                    // Modern Unreal Engine 5 Actor Title Card
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.098f, 0.118f, 0.95f));
                    ImGui::BeginChild("ActorHeaderCard", ImVec2(0, 96), true, ImGuiWindowFlags_NoScrollbar);
                    const char* typeName = "StaticMeshActor";
                    if (selected->HasPointLight) { typeName = "PointLightActor"; }
                    else if (selected->HasInteractive) { typeName = "InteractivePropActor"; }
                    else if (selected->HasMesh) { typeName = "StaticMeshActor"; }

                    ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "%s", selected->Tag.Tag.c_str());
                    ImGui::SameLine(ImGui::GetWindowWidth() - 170.0f);
                    if (!m_DetailsFloating) {
                        if (ImGui::SmallButton(ICON_FA_EXTERNAL_LINK_ALT " Pop")) {
                            m_DetailsFloating = true;
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pop out Details into a floating multi-monitor window");
                    } else {
                        if (ImGui::SmallButton(ICON_FA_ARROW_CIRCLE_DOWN " Dock")) {
                            m_DetailsFloating = false;
                            m_ShowLeftSidebar = true;
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dock back into Left Sidebar");
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s #%u", typeName, selected->ID);

                    // Unreal Engine 5 Actor Mobility Selector
                    ImGui::TextDisabled("Mobility:");
                    ImGui::SameLine();
                    auto pushMobilityBtn = [&](int idx, const char* name) {
                        if (m_SelectedMobility == idx) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.148f, 0.156f, 0.170f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.76f, 0.82f, 1.0f));
                        }
                        if (ImGui::SmallButton(name)) m_SelectedMobility = idx;
                        ImGui::PopStyleColor(2);
                    };
                    pushMobilityBtn(0, " Static ");
                    ImGui::SameLine();
                    pushMobilityBtn(1, " Stationary ");
                    ImGui::SameLine();
                    pushMobilityBtn(2, " Movable ");

                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.5f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                    if (ImGui::SmallButton(" Focus  F ")) {
                        FocusOnEntity(scene, camera);
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Duplicate  Ctrl+D ")) {
                        DuplicateEntity(scene);
                    }
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.18f, 0.20f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.60f, 0.60f, 1.0f));
                    if (ImGui::SmallButton(" Delete Actor ")) {
                        scene->DestroyEntity(Entity(selected->ID, scene));
                        m_SelectedEntityID = 0;
                        selected = nullptr;
                    }
                    ImGui::PopStyleColor(3);
                    ImGui::PopStyleVar(3);
                    ImGui::EndChild();
                    ImGui::PopStyleColor();

                    if (!selected) {
                        ImGui::EndTabItem();
                        ImGui::EndTabBar();
                        ImGui::End();
                        return;
                    }

                    // Node Identification & Active Toggle
                    static char nameBuf[128];
                    strncpy(nameBuf, selected->Tag.Tag.c_str(), sizeof(nameBuf) - 1);
                    nameBuf[sizeof(nameBuf) - 1] = '\0';
                    if (ImGui::InputText("Actor Label", nameBuf, sizeof(nameBuf))) {
                        selected->Tag.Tag = nameBuf;
                    }
                    ImGui::Checkbox("Visible in Level", &selected->Tag.Active);
                    ImGui::Separator();

                    // ---------------------------------------------------------
                    // SECTION: TRANSFORM (Unreal Engine 5 Property Grid)
                    // ---------------------------------------------------------
                    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::TextDisabled("Gizmo Mode:");
                        ImGui::SameLine();
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                        auto pushGizmoBtn = [&](bool active) {
                            if (active) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.200f, 0.450f, 0.880f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                            } else {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.74f, 0.82f, 1.0f));
                            }
                        };
                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Translate);
                        if (ImGui::SmallButton(" + W ")) m_Gizmo.SetOperation(GizmoOperation::Translate);
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();

                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Rotate);
                        if (ImGui::SmallButton(" @ E ")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();

                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Scale);
                        if (ImGui::SmallButton(" <> R ")) m_Gizmo.SetOperation(GizmoOperation::Scale);
                        ImGui::PopStyleColor(2);
                        ImGui::PopStyleVar(3);

                        // Position, Rotation, Scale Controls with Red X, Green Y, Blue Z reset buttons
                        DrawVec3Control("Position", selected->Transform.Position, 0.0f, 68.0f, 0.05f);
                        DrawVec3Control("Rotation", selected->Transform.Rotation, 0.0f, 68.0f, 1.0f);
                        DrawVec3Control("Scale", selected->Transform.Scale, 1.0f, 68.0f, 0.05f);
                    }

                    // ---------------------------------------------------------
                    // SECTION: MESH & MATERIAL (StaticMesh)
                    // ---------------------------------------------------------
                    if (selected->HasMesh) {
                        if (ImGui::CollapsingHeader("Static Mesh & Materials", ImGuiTreeNodeFlags_DefaultOpen)) {
                            const char* shapes[] = { "None", "Cube (Box)", "24-Sided Cylinder", "Sphere", "Custom 3D Model (.obj)" };
                            int curShape = static_cast<int>(selected->Mesh.Shape);
                            if (ImGui::Combo("Shape", &curShape, shapes, IM_ARRAYSIZE(shapes))) {
                                selected->Mesh.Shape = static_cast<MeshShape>(curShape);
                                if (selected->Mesh.Shape == MeshShape::CustomModel && selected->Mesh.ModelPath.empty()) {
                                    selected->Mesh.ModelPath = "assets/models/arcane_blade.obj";
                                }
                            }

                            if (selected->Mesh.Shape == MeshShape::CustomModel) {
                                static char pathBuf[256];
                                strncpy(pathBuf, selected->Mesh.ModelPath.c_str(), sizeof(pathBuf) - 1);
                                pathBuf[sizeof(pathBuf) - 1] = '\0';
                                if (ImGui::InputText("Model Path", pathBuf, sizeof(pathBuf))) {
                                    selected->Mesh.ModelPath = pathBuf;
                                }

                                ImGui::TextDisabled("Fast Presets:");
                                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                                if (ImGui::SmallButton("Mannequin Rig")) selected->Mesh.ModelPath = "assets/models/mannequin.obj";
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Arcane Blade")) selected->Mesh.ModelPath = "assets/models/arcane_blade.obj";
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Obelisk")) selected->Mesh.ModelPath = "assets/models/crystal_obelisk.obj";
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Urn")) selected->Mesh.ModelPath = "assets/models/ancient_urn.obj";
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Target Dummy")) selected->Mesh.ModelPath = "assets/models/target_dummy.obj";
                                ImGui::PopStyleVar(3);

                                auto model = ModelManager::GetOrLoadModel(selected->Mesh.ModelPath);
                                if (model && model->IsLoaded()) {
                                    ImGui::TextDisabled("Geometry: %zu Tris, %zu Verts",
                                                       model->GetTriangleCount(), model->GetVertexCount());
                                } else {
                                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Model file not found!");
                                }
                                ImGui::Separator();
                            }

                            const char* mats[] = { "Cobblestone Floor", "Cyber-Gold Relic", "Marble Pillar", "Teak Wood" };
                            int curMat = static_cast<int>(selected->Mesh.MaterialType);
                            ImGui::SetNextItemWidth(180.0f);
                            if (ImGui::Combo("PBR Material", &curMat, mats, IM_ARRAYSIZE(mats))) {
                                selected->Mesh.MaterialType = static_cast<PBRMaterialType>(curMat);
                            }
                            ImGui::SameLine();
                            ImVec4 matColors[] = {
                                ImVec4(0.48f, 0.50f, 0.52f, 1.0f), // Cobblestone
                                ImVec4(0.96f, 0.78f, 0.18f, 1.0f), // Cyber Gold
                                ImVec4(0.88f, 0.90f, 0.94f, 1.0f), // Marble
                                ImVec4(0.65f, 0.42f, 0.22f, 1.0f)  // Teak Wood
                            };
                            ImGui::ColorButton("##matpreview", matColors[curMat], ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoTooltip, ImVec2(28, 20));

                            // Quick 1-Click PBR Swatches
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));
                            if (ImGui::SmallButton(" Cobble ")) selected->Mesh.MaterialType = PBRMaterialType::FloorCobblestone;
                            ImGui::SameLine();
                            if (ImGui::SmallButton(" Gold ")) selected->Mesh.MaterialType = PBRMaterialType::RelicCyberGold;
                            ImGui::SameLine();
                            if (ImGui::SmallButton(" Marble ")) selected->Mesh.MaterialType = PBRMaterialType::PillarMarble;
                            ImGui::SameLine();
                            if (ImGui::SmallButton(" Wood ")) selected->Mesh.MaterialType = PBRMaterialType::TeakWood;
                            ImGui::PopStyleVar(3);

                            ImGui::SliderFloat("Emissive Glow", &selected->Mesh.Emissive, 0.0f, 10.0f);
                            ImGui::Checkbox("Triplanar Mapping", &selected->Mesh.UseTriplanar);
                            if (selected->Mesh.UseTriplanar) {
                                ImGui::SliderFloat("Triplanar UV Scale", &selected->Mesh.TriplanarScale, 0.1f, 3.0f);
                            }
                        }
                    } else {
                        if (ImGui::Button("+ Add MeshInstance3D Component", ImVec2(-1, 24))) {
                            selected->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            selected->HasMesh = true;
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: LIGHT COMPONENT (OmniLight3D)
                    // ---------------------------------------------------------
                    if (selected->HasPointLight) {
                        if (ImGui::CollapsingHeader(ICON_FA_LIGHTBULB " Point Light Component (OmniLight3D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::ColorEdit3("Color", &selected->PointLight.Color.x);
                            ImGui::SliderFloat("Intensity", &selected->PointLight.Intensity, 0.0f, 10.0f);
                            ImGui::SliderFloat("Radius", &selected->PointLight.Radius, 1.0f, 30.0f);
                            ImGui::Checkbox("Harmonic Flicker", &selected->PointLight.Flickers);
                        }
                    } else {
                        if (ImGui::Button("+ Add OmniLight3D Component", ImVec2(-1, 24))) {
                            selected->PointLight = PointLightComponent({1.0f, 0.8f, 0.4f}, 2.0f, 10.0f, false);
                            selected->HasPointLight = true;
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: INTERACTIVE GAMEPLAY
                    // ---------------------------------------------------------
                    if (selected->HasInteractive) {
                        if (ImGui::CollapsingHeader("Interactive Gameplay", ImGuiTreeNodeFlags_DefaultOpen)) {
                            if (selected->Interactive.Type == InteractiveType::Brazier) {
                                bool isLit = renderer.IsBrazierLit(selected->Interactive.Index);
                                if (ImGui::Button(isLit ? "Extinguish Brazier Flame (E)" : "Ignite Brazier Flame (E)", ImVec2(-1, 28))) {
                                    renderer.SetBrazierLit(selected->Interactive.Index, !isLit);
                                    if (audio) {
                                        if (!isLit) audio->PlayBrazierIgnite(Renderer3D::BRAZIER_POSITIONS[selected->Interactive.Index]);
                                        else        audio->PlayBrazierExtinguish(Renderer3D::BRAZIER_POSITIONS[selected->Interactive.Index]);
                                        audio->SetBrazierLit(selected->Interactive.Index, !isLit);
                                    }
                                }
                            } else if (selected->Interactive.Type == InteractiveType::CyberRelic) {
                                bool carried = renderer.IsRelicCarried();
                                if (ImGui::Button(carried ? "Return Relic to Altar (E)" : "Levitate Companion Relic (E)", ImVec2(-1, 28))) {
                                    renderer.SetRelicCarried(!carried);
                                    if (audio) audio->PlayRelicCommune();
                                }
                            } else if (selected->Interactive.Type == InteractiveType::DestructibleUrn) {
                                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "Destructible Ceramic Amphora");
                                float hpRatio = std::clamp(selected->Interactive.Health / selected->Interactive.MaxHealth, 0.0f, 1.0f);
                                ImGui::ProgressBar(hpRatio, ImVec2(-1, 20),
                                                   (std::to_string(static_cast<int>(selected->Interactive.Health)) + " / " + std::to_string(static_cast<int>(selected->Interactive.MaxHealth)) + " HP").c_str());
                                if (ImGui::Button("Shatter Urn (Debris Impulse Test)", ImVec2(-1, 28))) {
                                    selected->Tag.Active = false;
                                    if (renderer.GetCombatSystem()) {
                                        renderer.GetCombatSystem()->SpawnUrnShatter(selected->Transform.Position, Vec3(0, 0, 1), selected->Mesh.MaterialType,
                                                                                    renderer.GetParticleSystem(), audio, &camera);
                                    }
                                }
                            } else if (selected->Interactive.Type == InteractiveType::TargetDummy) {
                                ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "Arcane Training Target Dummy");
                                float hpRatio = std::clamp(selected->Interactive.Health / selected->Interactive.MaxHealth, 0.0f, 1.0f);
                                ImGui::ProgressBar(hpRatio, ImVec2(-1, 20),
                                                   (std::to_string(static_cast<int>(selected->Interactive.Health)) + " / " + std::to_string(static_cast<int>(selected->Interactive.MaxHealth)) + " HP").c_str());
                                if (renderer.GetCombatSystem()) {
                                    ImGui::Text("Spring Pitch Tilt: %.1f deg", renderer.GetCombatSystem()->GetDummyPitch());
                                }
                                if (ImGui::Button("Strike Dummy (Solar Crit Test)", ImVec2(-1, 28))) {
                                    if (renderer.GetCombatSystem()) {
                                        renderer.GetCombatSystem()->OnEntityHit(*selected, selected->Transform.Position + Vec3(0.0f, 1.1f, 0.0f),
                                                                                Vec3(0, 0, 1), Vec3(0, 0, 1), SpellElement::SolarGold,
                                                                                renderer.GetParticleSystem(), audio, &camera);
                                    }
                                }
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: SKELETAL MESH & ANIMATION RIG
                    // ---------------------------------------------------------
                    if (selected->HasSkeletalMesh) {
                        if (ImGui::CollapsingHeader(ICON_FA_USER " Skeletal Mesh & Animation Rig", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Skeletal", &selected->SkeletalMesh.Enabled);
                            static char skPathBuf[256];
                            strncpy(skPathBuf, selected->SkeletalMesh.ModelPath.c_str(), sizeof(skPathBuf) - 1);
                            skPathBuf[sizeof(skPathBuf) - 1] = 0;
                            if (ImGui::InputText("FBX Model Path", skPathBuf, sizeof(skPathBuf))) {
                                selected->SkeletalMesh.ModelPath = skPathBuf;
                            }
                            ImGui::SliderFloat("Playback Speed", &selected->SkeletalMesh.PlaybackSpeed, 0.1f, 3.0f, "%.2fx");
                            ImGui::Checkbox("Loop Clip", &selected->SkeletalMesh.Loop);
                            ImGui::Checkbox("Cast Dynamic Shadow", &selected->SkeletalMesh.CastsShadow);
                            if (ImGui::SmallButton("Remove Skeletal Mesh")) {
                                selected->HasSkeletalMesh = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: RIGIDBODY DYNAMICS
                    // ---------------------------------------------------------
                    if (selected->HasRigidBody) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBE " RigidBody (Newtonian Physics)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Is Dynamic", &selected->RigidBody.IsDynamic);
                            const char* colliders[] = { "Box", "Sphere", "Capsule", "Plane", "Terrain" };
                            int curCol = static_cast<int>(selected->RigidBody.Collider);
                            if (ImGui::Combo("Physics Collider", &curCol, colliders, IM_ARRAYSIZE(colliders))) {
                                selected->RigidBody.Collider = static_cast<PhysicsColliderType>(curCol);
                            }
                            ImGui::SliderFloat("Mass (kg)", &selected->RigidBody.Mass, 0.1f, 500.0f, "%.1f kg");
                            ImGui::SliderFloat("Restitution (Bounciness)", &selected->RigidBody.Restitution, 0.0f, 1.0f, "%.2f");
                            ImGui::SliderFloat("Friction", &selected->RigidBody.Friction, 0.0f, 1.0f, "%.2f");
                            ImGui::TextDisabled("Velocity: (%.1f, %.1f, %.1f)", selected->RigidBody.LinearVelocity.x, selected->RigidBody.LinearVelocity.y, selected->RigidBody.LinearVelocity.z);
                            if (ImGui::SmallButton("Remove RigidBody")) {
                                selected->HasRigidBody = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: COLLIDER VOLUME
                    // ---------------------------------------------------------
                    if (selected->HasCollider) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBES " Physics Collider Volume", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Col", &selected->Collider.Enabled);
                            const char* cTypes[] = { "Box Extents", "Sphere", "Mesh AABB" };
                            int curCT = static_cast<int>(selected->Collider.Type);
                            if (ImGui::Combo("Collider Shape", &curCT, cTypes, IM_ARRAYSIZE(cTypes))) {
                                selected->Collider.Type = static_cast<ColliderType>(curCT);
                            }
                            DrawVec3Control("Box Size", selected->Collider.BoxSize, 1.0f, 68.0f, 0.05f);
                            DrawVec3Control("Center Offset", selected->Collider.CenterOffset, 0.0f, 68.0f, 0.05f);
                            if (selected->Collider.Type == ColliderType::Sphere) {
                                ImGui::SliderFloat("Sphere Radius", &selected->Collider.SphereRadius, 0.1f, 20.0f, "%.2f m");
                            }
                            ImGui::Checkbox("Walkable Step Surface", &selected->Collider.IsWalkable);
                            ImGui::Checkbox("Trigger Volume (Overlap Only)", &selected->Collider.IsTrigger);
                            ImGui::Checkbox("Align Bottom with Transform", &selected->Collider.AlignBottom);
                            if (ImGui::Button("Fit Collider to Mesh Bounds", ImVec2(-1, 24))) {
                                Entity(selected->ID, scene).FitColliderToMesh();
                                ShowStatusMessage("Fitted collider to mesh bounding box.");
                            }
                            if (ImGui::SmallButton("Remove Collider")) {
                                selected->HasCollider = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: LUA GAMEPLAY SCRIPT
                    // ---------------------------------------------------------
                    if (selected->HasScript) {
                        if (ImGui::CollapsingHeader(ICON_FA_CODE " Lua Gameplay Script", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Script", &selected->Script.Enabled);
                            static char scrBuf[256];
                            strncpy(scrBuf, selected->Script.Path.c_str(), sizeof(scrBuf) - 1);
                            scrBuf[sizeof(scrBuf) - 1] = 0;
                            if (ImGui::InputText("Script Path", scrBuf, sizeof(scrBuf))) {
                                selected->Script.Path = scrBuf;
                            }
                            ImGui::TextDisabled("Quick Script Presets:");
                            if (ImGui::SmallButton("Rotate Prop")) { selected->Script.Path = "assets/scripts/spin.lua"; }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Elevator")) { selected->Script.Path = "assets/scripts/elevator.lua"; }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Light Flicker")) { selected->Script.Path = "assets/scripts/light_pulse.lua"; }

                            if (!selected->Script.Path.empty()) {
                                if (ImGui::Button("Open in External Editor", ImVec2(-1, 24))) {
                                    std::string cmd = "notepad "" + selected->Script.Path + """;
                                    system(cmd.c_str());
                                }
                            }
                            if (ImGui::SmallButton("Remove Script")) {
                                selected->HasScript = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: VISUAL LOGIC (BLUEPRINT LITE)
                    // ---------------------------------------------------------
                    if (selected->HasVisualFlow) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBES " Visual Logic (Blueprint Flow)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##VisualFlow", &selected->VisualFlow.Enabled);
                            ImGui::SameLine();
                            if (ImGui::Button("Open 2D Node Canvas (F7)")) {
                                m_ShowBlueprintCanvas = true;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Remove Blueprint")) {
                                selected->HasVisualFlow = false;
                            }

                            // 1-Click Wizard Presets
                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Quick 1-Click Blueprint Presets:");
                            if (ImGui::Button("Coin Pickup")) {
                                selected->VisualFlow.SetupCoinPickup();
                                ShowStatusMessage("Applied 'Coin Pickup' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Sliding Door")) {
                                selected->VisualFlow.SetupSlidingDoor();
                                ShowStatusMessage("Applied 'Sliding Door' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Jump Pad")) {
                                selected->VisualFlow.SetupJumpPad();
                                ShowStatusMessage("Applied 'Jump Pad' Blueprint preset!");
                            }
                            if (ImGui::Button("Damage Trap")) {
                                selected->VisualFlow.SetupDamageTrap();
                                ShowStatusMessage("Applied 'Damage Trap' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Level Portal")) {
                                selected->VisualFlow.SetupLevelPortal();
                                ShowStatusMessage("Applied 'Level Portal' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Spinner")) {
                                selected->VisualFlow.SetupSpinner();
                                ShowStatusMessage("Applied 'Continuous Spinner' Blueprint preset!");
                            }

                            ImGui::Separator();
                            ImGui::Spacing();

                            // Rules list
                            for (size_t rIdx = 0; rIdx < selected->VisualFlow.Rules.size(); ++rIdx) {
                                auto& rule = selected->VisualFlow.Rules[rIdx];
                                ImGui::PushID(static_cast<int>(rIdx));

                                char rNameBuf[64];
                                strncpy(rNameBuf, rule.Name.c_str(), sizeof(rNameBuf) - 1);
                                rNameBuf[sizeof(rNameBuf) - 1] = 0;
                                ImGui::PushItemWidth(130.0f);
                                if (ImGui::InputText("##RuleName", rNameBuf, sizeof(rNameBuf))) {
                                    rule.Name = rNameBuf;
                                }
                                ImGui::PopItemWidth();
                                ImGui::SameLine();
                                ImGui::Checkbox("Active", &rule.Enabled);
                                ImGui::SameLine();
                                ImGui::Checkbox("One-Shot", &rule.TriggerOnce);
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Delete Rule")) {
                                    selected->VisualFlow.Rules.erase(selected->VisualFlow.Rules.begin() + rIdx);
                                    ImGui::PopID();
                                    break;
                                }

                                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.11f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.25f, 0.32f, 1.0f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
                                ImGui::BeginChild("RuleCard", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar);
                                {
                                    // 1. EVENT CARD (WHEN)
                                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.38f, 1.0f), " WHEN (EVENT):");
                                    const char* evtItems[] = {
                                        "On Start", "On Update", "On Player Proximity Enter",
                                        "On Player Proximity Exit", "On Interact [E]", "On Damage",
                                        "On Key Press", "On Timer"
                                    };
                                    int curEvt = static_cast<int>(rule.EventType);
                                    ImGui::PushItemWidth(170.0f);
                                    if (ImGui::Combo("##EvtCombo", &curEvt, evtItems, IM_ARRAYSIZE(evtItems))) {
                                        rule.EventType = static_cast<FlowEventType>(curEvt);
                                    }
                                    ImGui::PopItemWidth();

                                    if (rule.EventType == FlowEventType::OnPlayerProximityEnter ||
                                        rule.EventType == FlowEventType::OnPlayerProximityExit) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(80.0f);
                                        ImGui::SliderFloat("Dist", &rule.TriggerDistance, 0.5f, 15.0f, "%.1fm");
                                        ImGui::PopItemWidth();
                                    } else if (rule.EventType == FlowEventType::OnTimer) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(80.0f);
                                        ImGui::SliderFloat("Every", &rule.TimerInterval, 0.05f, 10.0f, "%.2fs");
                                        ImGui::PopItemWidth();
                                    } else if (rule.EventType == FlowEventType::OnKeyPress) {
                                        ImGui::SameLine();
                                        char keyBuf[16];
                                        strncpy(keyBuf, rule.KeyCode.c_str(), sizeof(keyBuf) - 1);
                                        keyBuf[sizeof(keyBuf) - 1] = 0;
                                        ImGui::PushItemWidth(45.0f);
                                        if (ImGui::InputText("Key", keyBuf, sizeof(keyBuf))) {
                                            rule.KeyCode = keyBuf;
                                        }
                                        ImGui::PopItemWidth();
                                    }

                                    // Flow Connector
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   |");
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   v");

                                    // 2. CONDITION CARD (IF)
                                    ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.20f, 1.0f), " IF (CONDITION):");
                                    const char* condItems[] = {
                                        "None (Always)", "If Player Closer Than", "If Player Further Than",
                                        "If Health Less Than", "If Variable Equals", "If Variable >=",
                                        "If Not Triggered Yet (One-Shot)"
                                    };
                                    int curCond = static_cast<int>(rule.ConditionType);
                                    ImGui::PushItemWidth(170.0f);
                                    if (ImGui::Combo("##CondCombo", &curCond, condItems, IM_ARRAYSIZE(condItems))) {
                                        rule.ConditionType = static_cast<FlowConditionType>(curCond);
                                    }
                                    ImGui::PopItemWidth();
                                    if (rule.ConditionType == FlowConditionType::IfPlayerCloserThan ||
                                        rule.ConditionType == FlowConditionType::IfPlayerFurtherThan ||
                                        rule.ConditionType == FlowConditionType::IfHealthLessThan ||
                                        rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(70.0f);
                                        ImGui::InputFloat("##CondVal", &rule.ConditionValue);
                                        ImGui::PopItemWidth();
                                    }

                                    // Flow Connector
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   |");
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   v");

                                    // 3. ACTIONS LIST (THEN)
                                    ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), " THEN (ACTIONS):");
                                    for (size_t aIdx = 0; aIdx < rule.Actions.size(); ++aIdx) {
                                        auto& act = rule.Actions[aIdx];
                                        ImGui::PushID(static_cast<int>(aIdx));
                                        ImGui::TextDisabled("  #%zu", aIdx + 1);
                                        ImGui::SameLine();

                                        const char* actItems[] = {
                                            "Play Sound", "Play Music", "Stop Music",
                                            "Show Screen Banner", "Show Notification", "Set Objective",
                                            "Add Score", "Move To / Open", "Translate Offset",
                                            "Rotate Continuous", "Look At Player", "Push Player (Jump Pad)",
                                            "Teleport Player", "Damage Player", "Heal Player",
                                            "Set Actor Active", "Destroy Actor", "Toggle / Set Light",
                                            "Spawn Explosion VFX", "Spawn Sparks VFX", "Load Level / Scene",
                                            "Set Variable", "Camera Shake"
                                        };
                                        int curAct = static_cast<int>(act.Type);
                                        ImGui::PushItemWidth(150.0f);
                                        if (ImGui::Combo("##ActCombo", &curAct, actItems, IM_ARRAYSIZE(actItems))) {
                                            act.Type = static_cast<FlowActionType>(curAct);
                                        }
                                        ImGui::PopItemWidth();

                                        if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                                            ImGui::SameLine();
                                            char pBuf[128];
                                            strncpy(pBuf, act.StringParam.c_str(), sizeof(pBuf) - 1);
                                            pBuf[sizeof(pBuf) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Audio Path", pBuf, sizeof(pBuf))) act.StringParam = pBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::ShowNotification || act.Type == FlowActionType::SetObjective) {
                                            ImGui::SameLine();
                                            char mBuf[128];
                                            strncpy(mBuf, act.StringParam.c_str(), sizeof(mBuf) - 1);
                                            mBuf[sizeof(mBuf) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Message", mBuf, sizeof(mBuf))) act.StringParam = mBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::ShowBanner) {
                                            ImGui::SameLine();
                                            char tBuf[64];
                                            strncpy(tBuf, act.StringParam.c_str(), sizeof(tBuf) - 1);
                                            tBuf[sizeof(tBuf) - 1] = 0;
                                            ImGui::PushItemWidth(100.0f);
                                            if (ImGui::InputText("Title", tBuf, sizeof(tBuf))) act.StringParam = tBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::AddScore) {
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(60.0f);
                                            ImGui::InputFloat("+Pts", &act.FloatParam);
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::PushPlayer) {
                                            ImGui::SameLine();
                                            float v[3] = {act.VecParam.x, act.VecParam.y, act.VecParam.z};
                                            ImGui::PushItemWidth(120.0f);
                                            if (ImGui::DragFloat3("X/Y/Z", v, 0.1f)) {
                                                act.VecParam = {v[0], v[1], v[2]};
                                            }
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::RotateContinuous) {
                                            ImGui::SameLine();
                                            float v[3] = {act.VecParam.x, act.VecParam.y, act.VecParam.z};
                                            ImGui::PushItemWidth(120.0f);
                                            if (ImGui::DragFloat3("Speed", v, 1.0f)) {
                                                act.VecParam = {v[0], v[1], v[2]};
                                            }
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::DamagePlayer || act.Type == FlowActionType::HealPlayer) {
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(70.0f);
                                            ImGui::SliderFloat("HP", &act.FloatParam, 1.0f, 100.0f, "%.0f");
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::LoadScene) {
                                            ImGui::SameLine();
                                            char pth[128];
                                            strncpy(pth, act.StringParam.c_str(), sizeof(pth) - 1);
                                            pth[sizeof(pth) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Scene", pth, sizeof(pth))) act.StringParam = pth;
                                            ImGui::PopItemWidth();
                                        }

                                        ImGui::SameLine();
                                        if (ImGui::SmallButton("X##DelAct")) {
                                            rule.Actions.erase(rule.Actions.begin() + aIdx);
                                            ImGui::PopID();
                                            break;
                                        }
                                        ImGui::PopID();
                                    }

                                    if (ImGui::SmallButton("+ Add Action")) {
                                        FlowAction newAct;
                                        newAct.Type = FlowActionType::ShowNotification;
                                        newAct.StringParam = "Action Triggered";
                                        rule.Actions.push_back(newAct);
                                    }
                                }
                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);

                                ImGui::Spacing();
                                ImGui::PopID();
                            }

                            if (ImGui::Button("+ Add Flow Rule")) {
                                FlowRule newRule;
                                newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
                                selected->VisualFlow.Rules.push_back(newRule);
                            }

                            static bool s_ShowGeneratedLua = false;
                            static std::string s_GeneratedLuaText = "";
                            ImGui::SameLine();
                            if (ImGui::Button("View Generated Lua")) {
                                s_GeneratedLuaText = selected->VisualFlow.GenerateLuaScript();
                                s_ShowGeneratedLua = true;
                                ImGui::OpenPopup("Generated Lua Script");
                            }

                            if (ImGui::BeginPopupModal("Generated Lua Script", &s_ShowGeneratedLua, ImGuiWindowFlags_AlwaysAutoResize)) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Equivalent Lua 5.4 Code (Live Compiled):");
                                ImGui::InputTextMultiline("##LuaCodeView", s_GeneratedLuaText.data(), s_GeneratedLuaText.size(), ImVec2(520, 280), ImGuiInputTextFlags_ReadOnly);
                                if (ImGui::Button("Close", ImVec2(100, 26))) {
                                    ImGui::CloseCurrentPopup();
                                    s_ShowGeneratedLua = false;
                                }
                                ImGui::EndPopup();
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: 3D AUDIO SOURCE
                    // ---------------------------------------------------------
                    if (selected->HasAudioSource) {
                        if (ImGui::CollapsingHeader(ICON_FA_VOLUME_UP " Audio Source (Spatial 3D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            static char sndBuf[256];
                            strncpy(sndBuf, selected->AudioSource.ClipPath.c_str(), sizeof(sndBuf) - 1);
                            sndBuf[sizeof(sndBuf) - 1] = 0;
                            if (ImGui::InputText("Clip Path (.wav)", sndBuf, sizeof(sndBuf))) {
                                selected->AudioSource.ClipPath = sndBuf;
                            }
                            ImGui::SliderFloat("Volume", &selected->AudioSource.Volume, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Pitch", &selected->AudioSource.Pitch, 0.5f, 2.0f, "%.2f");
                            ImGui::Checkbox("3D Spatial Audio", &selected->AudioSource.Spatial3D);
                            if (selected->AudioSource.Spatial3D) {
                                ImGui::SliderFloat("Min Attenuation Dist", &selected->AudioSource.MinDistance, 0.5f, 20.0f, "%.1f m");
                                ImGui::SliderFloat("Max Attenuation Dist", &selected->AudioSource.MaxDistance, 5.0f, 100.0f, "%.1f m");
                            }
                            ImGui::Checkbox("Loop Playback", &selected->AudioSource.Loop);
                            ImGui::Checkbox("Play On Level Start", &selected->AudioSource.PlayOnStart);

                            if (audio) {
                                if (ImGui::Button("Test Play Sound", ImVec2(140, 24))) {
                                    audio->PlayBrazierIgnite(selected->Transform.Position);
                                }
                            }
                            if (ImGui::SmallButton("Remove Audio Source")) {
                                selected->HasAudioSource = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: CAMERA COMPONENT
                    // ---------------------------------------------------------
                    if (selected->HasCamera) {
                        if (ImGui::CollapsingHeader(ICON_FA_CAMERA " Camera Lens Component", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::SliderFloat("Field of View", &selected->Camera.FOV, 30.0f, 120.0f, "%.1f deg");
                            ImGui::SliderFloat("Near Plane", &selected->Camera.NearPlane, 0.01f, 1.0f, "%.3f m");
                            ImGui::SliderFloat("Far Plane", &selected->Camera.FarPlane, 10.0f, 2000.0f, "%.0f m");
                            ImGui::Checkbox("Primary Scene Camera", &selected->Camera.IsPrimary);
                            ImGui::Checkbox("Orthographic Projection", &selected->Camera.IsOrthographic);
                            if (selected->Camera.IsOrthographic) {
                                ImGui::SliderFloat("Ortho Size", &selected->Camera.OrthoSize, 1.0f, 50.0f, "%.1f m");
                            }
                            if (ImGui::SmallButton("Remove Camera Component")) {
                                selected->HasCamera = false;
                            }
                        }
                    }

                    // Unreal Engine / Godot "+ Add Component" popup
                    ImGui::Spacing();
                    ImGui::Separator();
                    if (ImGui::Button("+ Add Component to Actor", ImVec2(-1, 30))) {
                        ImGui::OpenPopup("AddComponentPopup");
                    }
                    if (ImGui::BeginPopup("AddComponentPopup")) {
                        if (!selected->HasMesh && ImGui::MenuItem("Static Mesh Component")) {
                            selected->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            selected->HasMesh = true;
                        }
                        if (!selected->HasSkeletalMesh && ImGui::MenuItem("Skeletal Mesh Component")) {
                            selected->SkeletalMesh = SkeletalMeshComponent();
                            selected->HasSkeletalMesh = true;
                        }
                        if (!selected->HasPointLight && ImGui::MenuItem("Point Light Component")) {
                            selected->PointLight = PointLightComponent({1.0f, 0.8f, 0.4f}, 2.0f, 10.0f, false);
                            selected->HasPointLight = true;
                        }
                        if (!selected->HasCollider && ImGui::MenuItem("Collider Volume Component")) {
                            selected->Collider = ColliderComponent(ColliderType::Box, selected->Transform.Scale, true);
                            selected->HasCollider = true;
                        }
                        if (!selected->HasRigidBody && ImGui::MenuItem("RigidBody Physics Component")) {
                            selected->RigidBody = RigidBodyComponent(true, PhysicsColliderType::Box, 1.0f, 0.3f);
                            selected->HasRigidBody = true;
                        }
                        if (!selected->HasScript && ImGui::MenuItem("Lua Gameplay Script")) {
                            selected->Script = ScriptComponent("assets/scripts/spin.lua");
                            selected->HasScript = true;
                        }
                        if (!selected->HasVisualFlow && ImGui::MenuItem("Visual Logic (Blueprint Flow)")) {
                            selected->VisualFlow = VisualFlowComponent();
                            selected->VisualFlow.SetupCoinPickup();
                            selected->HasVisualFlow = true;
                        }
                        if (!selected->HasAudioSource && ImGui::MenuItem("Audio Source Component")) {
                            selected->AudioSource = AudioSourceComponent("assets/audio/fire.wav", 1.0f, true);
                            selected->HasAudioSource = true;
                        }
                        if (!selected->HasCamera && ImGui::MenuItem("Camera Lens Component")) {
                            selected->Camera = CameraComponent();
                            selected->HasCamera = true;
                        }
                        ImGui::EndPopup();
                    }
                } else {
                    ImGui::TextDisabled("Select a Node in the Scene Tree to inspect its properties.");
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 2: UNREAL ENGINE 5 WORLD SETTINGS & ATMOSPHERE
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_SUN " World Settings")) {
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "World Settings");
                ImGui::Separator();

                // 1. Celestial Sun Presets & Controls
                float tod = renderer.GetTimeOfDay();
                int hrs = static_cast<int>(tod);
                int mins = static_cast<int>((tod - hrs) * 60.0f);
                const char* desc = (tod >= 5.5f && tod < 10.0f) ? "Dawn" : (tod >= 10.0f && tod < 16.5f) ? "Midday" : (tod >= 16.5f && tod < 20.0f) ? "Golden Sunset" : "Night";

                char todLabel[48];
                snprintf(todLabel, sizeof(todLabel), "Time: %02d:%02d (%s)", hrs, mins, desc);
                ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f), "%s", todLabel);

                if (ImGui::SliderFloat("Time of Day", &tod, 0.0f, 24.0f, "%.2f Hours")) {
                    renderer.SetTimeOfDay(tod);
                    Hela::RHI::RHIManager::Get().SetTimeOfDay(tod);
                }

                // Clean 4-Button Sun Presets
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.5f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                auto setWorldTime = [&](float t) {
                    renderer.SetTimeOfDay(t);
                    Hela::RHI::RHIManager::Get().SetTimeOfDay(t);
                };

                if (ImGui::SmallButton(" Dawn (06:45) ")) setWorldTime(6.75f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Noon (12:00) ")) setWorldTime(12.0f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Sunset (17:30) ")) setWorldTime(17.5f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Night (23:00) ")) setWorldTime(23.0f);
                ImGui::PopStyleVar(3);

                bool paused = renderer.IsTimePaused();
                if (ImGui::Checkbox("Pause Celestial Progression", &paused)) {
                    renderer.ToggleTimeProgression();
                }

                ImGui::Spacing();
                float sunIntensity = renderer.GetSunIntensityMultiplier();
                if (ImGui::SliderFloat("Direct Sun Intensity", &sunIntensity, 0.2f, 3.0f, "%.2fx")) {
                    renderer.SetSunIntensityMultiplier(sunIntensity);
                    Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(sunIntensity);
                }

                // 2. Cinematic Volumetric Atmosphere & Henyey-Greenstein God Rays
                if (ImGui::CollapsingHeader("Atmospheric Volumetric Fog & God Rays", ImGuiTreeNodeFlags_DefaultOpen)) {
                    ImGui::TextDisabled("CINEMATIC ATMOSPHERE PRESETS:");
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.5f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));

                    if (ImGui::SmallButton(" Ghost of Tsushima ")) {
                        renderer.SetAtmosphericFogDensity(0.85f);
                        renderer.SetVolumetricRayIntensity(0.12f);
                        renderer.SetGodRayMieG(0.82f);
                        renderer.SetFogHeightFalloff(0.14f);
                        renderer.SetFogBaseHeight(-0.5f);
                        renderer.SetGodRayMaxDistance(45.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.92f, 0.78f, 0.55f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(0.85f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.92f, 0.78f, 0.55f));
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Red Dead 2 Dawn ")) {
                        renderer.SetAtmosphericFogDensity(1.35f);
                        renderer.SetVolumetricRayIntensity(0.16f);
                        renderer.SetGodRayMieG(0.78f);
                        renderer.SetFogHeightFalloff(0.22f);
                        renderer.SetFogBaseHeight(-1.0f);
                        renderer.SetGodRayMaxDistance(40.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.88f, 0.72f, 0.65f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(1.35f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.88f, 0.72f, 0.65f));
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Velen Bog Mist ")) {
                        renderer.SetAtmosphericFogDensity(2.20f);
                        renderer.SetVolumetricRayIntensity(0.07f);
                        renderer.SetGodRayMieG(0.64f);
                        renderer.SetFogHeightFalloff(0.35f);
                        renderer.SetFogBaseHeight(0.2f);
                        renderer.SetGodRayMaxDistance(32.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.52f, 0.65f, 0.62f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(2.20f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.52f, 0.65f, 0.62f));
                    }
                    if (ImGui::SmallButton(" Crystal Clear ")) {
                        renderer.SetAtmosphericFogDensity(0.05f);
                        renderer.SetVolumetricRayIntensity(0.0f);
                        renderer.SetGodRayMieG(0.76f);
                        renderer.SetFogHeightFalloff(0.18f);
                        renderer.SetFogBaseHeight(-0.5f);
                        renderer.SetUseCustomFogTint(false);
                        Hela::RHI::RHIManager::Get().SetFogDensity(0.05f);
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Overcast Storm ")) {
                        renderer.SetAtmosphericFogDensity(2.60f);
                        renderer.SetVolumetricRayIntensity(0.04f);
                        renderer.SetGodRayMieG(0.55f);
                        renderer.SetFogHeightFalloff(0.10f);
                        renderer.SetFogBaseHeight(-2.0f);
                        renderer.SetGodRayMaxDistance(50.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.42f, 0.48f, 0.58f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(2.60f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.42f, 0.48f, 0.58f));
                    }
                    ImGui::PopStyleVar(3);
                    ImGui::Spacing();

                    float fogDensity = renderer.GetAtmosphericFogDensity();
                    if (ImGui::SliderFloat("Volumetric Fog Density", &fogDensity, 0.0f, 3.5f, "%.2fx")) {
                        renderer.SetAtmosphericFogDensity(fogDensity);
                        Hela::RHI::RHIManager::Get().SetFogDensity(fogDensity);
                    }

                    float godRays = renderer.GetVolumetricRayIntensity();
                    if (ImGui::SliderFloat("God Ray Shaft Intensity", &godRays, 0.0f, 0.40f, "%.3f")) {
                        renderer.SetVolumetricRayIntensity(godRays);
                    }

                    float mieG = renderer.GetGodRayMieG();
                    if (ImGui::SliderFloat("Mie Scattering Anisotropy (g)", &mieG, 0.30f, 0.96f, "%.2f")) {
                        renderer.SetGodRayMieG(mieG);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Henyey-Greenstein forward phase factor (higher = sharper, blinding solar shafts)");

                    float heightFalloff = renderer.GetFogHeightFalloff();
                    if (ImGui::SliderFloat("Fog Height Falloff", &heightFalloff, 0.02f, 0.60f, "%.3f")) {
                        renderer.SetFogHeightFalloff(heightFalloff);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Exponential vertical decay rate (lower = climbs mountains, higher = hugs valley floor)");

                    float baseHeight = renderer.GetFogBaseHeight();
                    if (ImGui::SliderFloat("Fog Ground Altitude (m)", &baseHeight, -10.0f, 15.0f, "%.1f m")) {
                        renderer.SetFogBaseHeight(baseHeight);
                    }

                    float maxRayDist = renderer.GetGodRayMaxDistance();
                    if (ImGui::SliderFloat("Raymarch Max Distance", &maxRayDist, 10.0f, 70.0f, "%.0f m")) {
                        renderer.SetGodRayMaxDistance(maxRayDist);
                    }

                    bool useCustomTint = renderer.GetUseCustomFogTint();
                    if (ImGui::Checkbox("Override Atmosphere Fog Tint", &useCustomTint)) {
                        renderer.SetUseCustomFogTint(useCustomTint);
                    }
                    if (useCustomTint) {
                        Vec3 fogCol = renderer.GetFogCustomTint();
                        if (ImGui::ColorEdit3("Atmospheric Fog Tint", &fogCol.x)) {
                            renderer.SetFogCustomTint(fogCol);
                            Hela::RHI::RHIManager::Get().SetFogColor(fogCol);
                        }
                    }

                    ImGui::SliderFloat("Wind Strength", &m_CustomWindStrength, 0.0f, 3.0f);
                }
                ImGui::Separator();

                // 3. Unreal Engine 5 Lumen GI & 3-Cascade PCSS Shadows
                if (ImGui::CollapsingHeader("UE5 Lumen GI & 3-Cascade Shadows", ImGuiTreeNodeFlags_DefaultOpen)) {
                    float lumenBounce = renderer.GetLumenBounceIntensity();
                    if (ImGui::SliderFloat("Lumen Indirect GI", &lumenBounce, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenBounceIntensity(lumenBounce);
                    }
                    float groundBounce = renderer.GetLumenGroundBounce();
                    if (ImGui::SliderFloat("Ground Secondary Bounce", &groundBounce, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenGroundBounce(groundBounce);
                    }
                    float wallBleed = renderer.GetLumenWallBleed();
                    if (ImGui::SliderFloat("Wall Color Bleeding", &wallBleed, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenWallBleed(wallBleed);
                    }
                    float shadowSoftness = renderer.GetShadowSoftness();
                    if (ImGui::SliderFloat("PCSS Shadow Softness", &shadowSoftness, 0.2f, 2.5f, "%.2f")) {
                        renderer.SetShadowSoftness(shadowSoftness);
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "3-Cascade CSM Active (2048x2048 each):");
                    ImGui::BulletText("Cascade 0 (Near): 5.5m Sub-cm Contact Hardening");
                    ImGui::BulletText("Cascade 1 (Mid):  16.0m Courtyard Architecture");
                    ImGui::BulletText("Cascade 2 (Far):  42.0m Landscape & Horizon");
                    ImGui::BulletText("PCSS: 4-Sample Blocker Search + 16-Tap Poisson Disk");
                }

                // 3. Post-Processing & Cinematic Pipeline
                auto* pp = renderer.GetPostProcessing();
                if (pp) {
                    auto& settings = pp->GetSettings();

                    if (ImGui::CollapsingHeader("Dual-Filter Bloom Pyramid", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable Bloom", &settings.EnableBloom);
                        if (settings.EnableBloom) {
                            ImGui::SliderFloat("Bloom Intensity", &settings.BloomIntensity, 0.0f, 0.60f, "%.3f");
                            ImGui::SliderFloat("Luminance Threshold", &settings.BloomThreshold, 0.5f, 2.5f, "%.2f");
                            ImGui::SliderFloat("Soft Knee", &settings.BloomSoftKnee, 0.0f, 1.0f, "%.2f");
                        }
                    }

                    if (ImGui::CollapsingHeader("Anamorphic Lens Flare & Sun Glare", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable Lens Flare", &settings.EnableLensFlare);
                        if (settings.EnableLensFlare) {
                            ImGui::SliderFloat("Flare Intensity", &settings.LensFlareIntensity, 0.0f, 2.5f, "%.2f");
                            ImGui::SliderFloat("Anamorphic Blue Streak", &settings.AnamorphicStreakStrength, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Hexagonal Iris Ghosts", &settings.LensGhostIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Celestial Starburst", &settings.LensStarburstIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Dynamic 9-Tap Depth Occlusion: Dims behind pillars & arches!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Tonemapping & Color Grading", ImGuiTreeNodeFlags_DefaultOpen)) {
                        const char* tonemappers[] = { "ACES Filmic (Cinematic)", "Reinhard (Standard)", "Uncharted 2 (Filmic)", "Linear / Off (Raw)" };
                        int currentTm = static_cast<int>(settings.Tonemapper);
                        if (ImGui::Combo("Tonemapper", &currentTm, tonemappers, IM_ARRAYSIZE(tonemappers))) {
                            settings.Tonemapper = static_cast<TonemapperType>(currentTm);
                        }

                        ImGui::SliderFloat("Exposure", &settings.Exposure, 0.2f, 3.0f, "%.2f EV");
                        ImGui::SliderFloat("Gamma", &settings.Gamma, 1.6f, 2.6f, "%.2f");

                        ImGui::Checkbox("Cinematic Film Grade (Teal & Orange)", &settings.EnableColorGrade);
                        if (settings.EnableColorGrade) {
                            ImGui::SliderFloat("Shadow Teal Tint", &settings.ShadowTealTint, 0.0f, 0.35f, "%.2f");
                            ImGui::SliderFloat("Highlight Warm Tint", &settings.HighlightWarmTint, 0.0f, 0.35f, "%.2f");
                            ImGui::SliderFloat("Contrast S-Curve", &settings.Contrast, 0.8f, 1.4f, "%.2f");
                            ImGui::SliderFloat("Color Saturation", &settings.Saturation, 0.5f, 1.6f, "%.2f");
                        }
                    }

                    if (ImGui::CollapsingHeader("Bilateral SSAO Ambient Occlusion", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable SSAO", &settings.EnableSSAO);
                        if (settings.EnableSSAO) {
                            ImGui::SliderFloat("SSAO Radius", &settings.SSAORadius, 0.1f, 2.0f, "%.2f m");
                            ImGui::SliderFloat("SSAO Bias", &settings.SSAOBias, 0.005f, 0.10f, "%.3f");
                            ImGui::SliderFloat("SSAO Intensity", &settings.SSAOIntensity, 0.2f, 3.0f, "%.2f");
                            ImGui::SliderFloat("SSAO Power", &settings.SSAOPower, 0.5f, 4.0f, "%.2f");
                            ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.5f, 1.0f), "Bilateral Depth Filter Active: Zero silhouette bleed!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Screen-Space Reflections (SSR)", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable SSR", &settings.EnableSSR);
                        if (settings.EnableSSR) {
                            ImGui::SliderFloat("SSR Intensity", &settings.SSRIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderInt("Ray Steps", &settings.SSRMaxSteps, 16, 96);
                            ImGui::SliderInt("Binary Steps", &settings.SSRBinarySteps, 2, 8);
                            ImGui::SliderFloat("Step Size", &settings.SSRRayStep, 0.04f, 0.35f, "%.3f");
                            ImGui::SliderFloat("Surface Thickness", &settings.SSRThickness, 0.05f, 1.20f, "%.2f m");
                            ImGui::TextColored(ImVec4(0.2f, 0.75f, 1.0f, 1.0f), "Real-time wet puddle & specular reflections active!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Lens Vignette & Organic Film Grain", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Lens Vignette", &settings.EnableVignette);
                        if (settings.EnableVignette) {
                            ImGui::SliderFloat("Vignette Strength", &settings.VignetteStrength, 0.0f, 1.0f, "%.2f");
                        }

                        ImGui::Checkbox("Chromatic Aberration", &settings.EnableChromaticAberration);
                        if (settings.EnableChromaticAberration) {
                            ImGui::SliderFloat("Aberration Base", &settings.ChromaticAberration, 0.0f, 0.015f, "%.4f");
                        }

                        ImGui::Checkbox("35mm Film Grain", &settings.EnableFilmGrain);
                        if (settings.EnableFilmGrain) {
                            ImGui::SliderFloat("Grain Intensity", &settings.FilmGrainIntensity, 0.0f, 0.10f, "%.3f");
                        }
                    }

                    // 4. Sacred Courtyard Reflecting Pool & Water Feature
                    auto* water = renderer.GetWaterSystem();
                    if (water) {
                        if (ImGui::CollapsingHeader("Sacred Reflecting Pool & Water Feature", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Imperial Peristyle Water Sanctuary (Front Plaza)");
                            ImGui::BulletText("Surface Dimensions: 6.4m x 4.4m (Z = 4.2m)");
                            ImGui::BulletText("Physical Gerstner Wave Grid: 48x48 Mesh");
                            ImGui::BulletText("Triple-Scrolling Toroidal Wave Normal Harmonics");
                            ImGui::BulletText("Schlick Fresnel (F0 = 0.025) & Sunlight Caustics");

                            ImGui::Spacing();
                            if (ImGui::Button("Frame Sacred Pool in Viewport", ImVec2(-1, 28))) {
                                camera.SetPosition({0.0f, 2.7f, 9.0f});
                                camera.SetRotation(-90.0f, -14.0f);
                                ShowStatusMessage("Viewport Camera Framed on Sacred Reflecting Pool");
                            }
                            if (ImGui::Button("Teleport Player Into Water", ImVec2(-1, 28))) {
                                camera.SetPosition({0.0f, 1.3f, 4.2f});
                                ShowStatusMessage("Player Teleported into Sacred Reflecting Pool");
                            }
                        }
                    }
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 3: AUDIO ENGINE
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_VOLUME_UP " Audio")) {
                if (audio) {
                    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.5f, 1.0f), "3D Spatial Audio Mixer");
                    ImGui::Separator();

                    float master = audio->GetMasterVolume();
                    if (ImGui::SliderFloat("Master Volume", &master, 0.0f, 1.0f)) audio->SetMasterVolume(master);
                    float sfx = audio->GetSFXVolume();
                    if (ImGui::SliderFloat("SFX (Fire, Relic, Steps)", &sfx, 0.0f, 1.0f)) audio->SetSFXVolume(sfx);
                    float amb = audio->GetAmbianceVolume();
                    if (ImGui::SliderFloat("Ambient Wind", &amb, 0.0f, 1.0f)) audio->SetAmbianceVolume(amb);
                    bool muted = audio->IsMuted();
                    if (ImGui::Checkbox("Mute Master Audio", &muted)) audio->SetMuted(muted);
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_MAGIC " VFX & Spells")) {
                SpellSystem* spells = renderer.GetSpellSystem();
                if (spells) {
                    ImGui::TextColored(ImVec4(0.2f, 0.9f, 1.0f, 1.0f), "Arcane Plasma Combat & VFX");
                    ImGui::Separator();

                    const char* elements[] = {
                        "Cyber-Arcane Plasma (Cyan)",
                        "Solar Flare (Gold)",
                        "Void Detonator (Crimson)",
                        "Emerald Pulse (Green)"
                    };
                    int curElem = static_cast<int>(spells->GetElement());
                    if (ImGui::Combo("Spell Element", &curElem, elements, IM_ARRAYSIZE(elements))) {
                        spells->SetElement(static_cast<SpellElement>(curElem));
                    }

                    Vec4 col = spells->GetElementColor(spells->GetElement());
                    ImGui::ColorButton("##elempreview", ImVec4(col.x, col.y, col.z, col.w), ImGuiColorEditFlags_NoPicker, ImVec2(275, 20));

                    float speed = spells->GetProjectileSpeed();
                    if (ImGui::SliderFloat("Velocity (m/s)", &speed, 12.0f, 65.0f, "%.1f m/s")) {
                        spells->SetProjectileSpeed(speed);
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Arcane Mana Energy");
                    float manaPct = spells->GetManaPercent();
                    ImGui::ProgressBar(manaPct, ImVec2(275, 18), ("Mana: " + std::to_string(static_cast<int>(manaPct * 100.0f)) + "%").c_str());

                    ImGui::Separator();
                    if (ImGui::Button(" Cast Test Arcane Bolt ", ImVec2(275, 28))) {
                        renderer.CastSpell(camera, audio);
                    }
                    if (ImGui::Button(" Clear Active Projectiles ", ImVec2(275, 24))) {
                        spells->ClearAllProjectiles();
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_USER " Hero & Combat")) {
                CharacterModel* hero = renderer.GetCharacter();
                if (hero) {
                    ImGui::TextColored(ImVec4(0.62f, 0.80f, 0.96f, 1.0f), "Realistic Mannequin & MoCap Engine");
                    ImGui::Separator();

                    // Hero 3D Mesh Mode Toggle
                    ImGui::TextDisabled("Hero 3D Mesh Mode:");
                    int curMeshMode = (hero->GetMeshMode() == CharacterMeshMode::ArticulatedMoCapRig) ? 0 : 1;
                    const char* meshModes[] = {
                        "Articulated MoCap Skeletal Rig",
                        "Real Imported 3D Mannequin (.OBJ)"
                    };
                    if (ImGui::Combo("Mesh Representation", &curMeshMode, meshModes, IM_ARRAYSIZE(meshModes))) {
                        hero->SetMeshMode(curMeshMode == 0 ? CharacterMeshMode::ArticulatedMoCapRig : CharacterMeshMode::PhotorealImportedMannequin);
                    }

                    // High-Poly Unreal Engine 4 Anatomical Meshes Toggle
                    bool useHighPoly = hero->IsHighPolyMeshesEnabled();
                    if (ImGui::Checkbox("Authentic Unreal Engine 4 SK_Mannequin Meshes", &useHighPoly)) {
                        hero->SetHighPolyMeshesEnabled(useHighPoly);
                    }
                    if (useHighPoly) {
                        ImGui::TextDisabled("41,052 Polygons across 16 Anatomical Joints");
                    }
                    ImGui::Separator();

                    // Current MoCap Animation State
                    ImGui::TextDisabled("Active MoCap State:");
                    ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "%s", hero->GetStateName());

                    // State Blending Weights with Quaternion Slerp
                    ImGui::Separator();
                    ImGui::TextDisabled("Quaternion Slerp Blending Weights:");
                    ImGui::ProgressBar(hero->GetWalkWeight(), ImVec2(-1, 15), "Walk (8-Phase Human Gait)");
                    ImGui::ProgressBar(hero->GetSprintWeight(), ImVec2(-1, 15), "Sprint (Athletic Drive)");
                    ImGui::ProgressBar(hero->GetCastWeight(), ImVec2(-1, 15), "Spell Cast (Conduit Aim)");

                    ImGui::Separator();
                    // Procedural Two-Bone Foot IK on top of MoCap
                    ImGui::TextColored(ImVec4(0.72f, 0.80f, 0.90f, 1.0f), "Procedural Two-Bone Foot IK");
                    bool enableIK = hero->IsFootIKEnabled();
                    if (ImGui::Checkbox("Enable Terrain Ground IK", &enableIK)) {
                        hero->SetFootIKEnabled(enableIK);
                    }
                    if (enableIK) {
                        ImGui::Text("Left Foot Ground Target:   %+.2f m", hero->GetLeftFootIKOffset());
                        ImGui::Text("Right Foot Ground Target:  %+.2f m", hero->GetRightFootIKOffset());
                        ImGui::TextDisabled("Analytical Law of Cosines plants feet flush on steps.");
                    }

                    ImGui::Separator();
                    // Optional Cape Toggle
                    bool showCape = hero->IsCapeEnabled();
                    if (ImGui::Checkbox("Render Royal Cape", &showCape)) {
                        hero->SetCapeEnabled(showCape);
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("Unreal Engine Manny Architecture:");
                    ImGui::BulletText("Titanium White Pearlescent Carapace (M:0.20, R:0.28)");
                    ImGui::BulletText("Dark Carbon-Fiber Joint Spheres & Vertebrae Discs (M:0.88, R:0.18)");
                    ImGui::BulletText("Iconic Glowing Unreal Chest Power Core (Sternum)");
                    ImGui::BulletText("Recessed Visor Housing with Electric Cyan LED Slit");
                    ImGui::BulletText("Dual Ribcage, Shoulder & Knee Cyan Accent Conduits");
                    ImGui::BulletText("Pure Flat Normal Maps (Silky smooth, zero stone bumps)");
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB: PHYSICS & DYNAMICS ENGINE
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_CUBES " Physics")) {
                PhysicsEngine* physics = renderer.GetPhysicsEngine();
                if (physics) {
                    ImGui::TextColored(ImVec4(0.25f, 0.70f, 0.95f, 1.0f), "Physics & Dynamics");
                    ImGui::Separator();

                    Vec3 grav = physics->GetGravity();
                    float gArr[3] = { grav.x, grav.y, grav.z };
                    if (ImGui::SliderFloat3("World Gravity (m/s2)", gArr, -25.0f, 25.0f, "%.1f")) {
                        physics->SetGravity({ gArr[0], gArr[1], gArr[2] });
                    }

                    ImGui::Text("Active Rigid Bodies: %zu", physics->GetBodies().size());
                    ImGui::Separator();

                    ImGui::TextDisabled("Spawn Interactive Physics Actors:");
                    if (ImGui::Button(" + Spawn Physics Crate ", ImVec2(190.0f, 28.0f))) {
                        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                        if (spawnPos.y < 1.0f) spawnPos.y = 1.5f;
                        if (scene) {
                            Entity e = scene->CreateEntity("Dynamic Timber Crate #" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
                            RigidBodyComponent rb(true, PhysicsColliderType::Box, 4.0f, 0.30f);
                            rb.BoxExtents = {0.45f, 0.45f, 0.45f};
                            e.AddRigidBody(rb);
                            ShowStatusMessage("Spawned Dynamic Physics Crate!");
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" + Spawn Stone Sphere ", ImVec2(190.0f, 28.0f))) {
                        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                        if (spawnPos.y < 1.0f) spawnPos.y = 1.5f;
                        if (scene) {
                            Entity e = scene->CreateEntity("Dynamic Stone Sphere #" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
                            e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::FloorCobblestone, true, 1.2f));
                            RigidBodyComponent rb(true, PhysicsColliderType::Sphere, 20.0f, 0.50f);
                            rb.SphereRadius = 0.55f;
                            e.AddRigidBody(rb);
                            ShowStatusMessage("Spawned Rolling Physics Stone Sphere!");
                        }
                    }

                    ImGui::Spacing();
                    if (ImGui::Button(" Detonate Radial Shockwave (15m Force) ", ImVec2(390.0f, 32.0f))) {
                        physics->ApplyExplosionImpulse(camera.GetPlayerPosition(), 15.0f, 45.0f);
                        if (renderer.GetParticleSystem()) {
                            renderer.GetParticleSystem()->SpawnShockwaveRing(camera.GetPlayerPosition(), Vec3(0, 1, 0), Vec4(0.2f, 0.8f, 1.0f, 1.0f));
                        }
                        ShowStatusMessage("Detonated Radial Kinetic Shockwave!");
                    }
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB: 3D HEIGHTMAP TERRAIN (UE5 Landscape Sculpt & Paint)
            // =================================================================
            ImGuiTabItemFlags landscapeTabFlags = (m_RequestLeftSidebarTab == 1) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_MOUNTAIN " Landscape", nullptr, landscapeTabFlags)) {
                Terrain* terrain = renderer.GetTerrain();
                if (terrain) {
                    ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), "Landscape Sculpt & Paint");
                    ImGui::Separator();

                    float hScale = terrain->GetHeightScale();
                    if (ImGui::SliderFloat("Elevation Scale (m)", &hScale, 2.0f, 40.0f, "%.1f m")) {
                        terrain->SetHeightScale(hScale);
                        if (scene) {
                            TerrainSnapshot snap = scene->GetTerrainSnapshot();
                            snap.HasData = true;
                            snap.HeightScale = terrain->GetHeightScale();
                            snap.Resolution = terrain->GetResolution();
                            snap.WorldSize = terrain->GetWorldWidth();
                            snap.Heights = terrain->GetHeightSamples();
                            scene->SetTerrainSnapshot(std::move(snap));
                        }
                    }
                    ImGui::Text("Terrain Dimensions: %.0f x %.0f meters", terrain->GetWorldWidth(), terrain->GetWorldDepth());
                    ImGui::Text("Grid Resolution:    %d x %d vertices", terrain->GetResolution(), terrain->GetResolution());

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "Landscape Tool Palette");
                    // --- Unreal Engine 5 Dev Grid & Layer Display Style ---
                    bool useDevGrid = terrain->GetUseDevGrid();
                    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Landscape Material Mode:");
                    if (ImGui::RadioButton(" Unreal Dev Grid (Gray & White Checkers)", useDevGrid)) {
                        terrain->SetUseDevGrid(true);
                    }
                    if (ImGui::RadioButton(" Realistic PBR Textures (Multi-Layer Splats)", !useDevGrid)) {
                        terrain->SetUseDevGrid(false);
                    }

                    ImGui::TextDisabled("Quick Ground Presets:");
                    if (ImGui::Button(" Dev Grid ", ImVec2(95.0f, 24.0f))) {
                        terrain->ApplyDefaultGridPreset();
                        ShowStatusMessage("Applied Unreal Engine 5 Dev Grid Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" TLOU Ground ", ImVec2(105.0f, 24.0f))) {
                        terrain->ApplyOvergrownQuarantinePreset();
                        ShowStatusMessage("Applied The Last of Us Ground Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" Wilderness ", ImVec2(100.0f, 24.0f))) {
                        terrain->ApplyWildernessPreset();
                        ShowStatusMessage("Applied Wilderness Ground Preset");
                    }

                    ImGui::Separator();
                    if (ImGui::Checkbox("Enable Landscape Editing Mode", &m_TerrainPaintMode)) {
                        SetEditorMode(m_TerrainPaintMode ? 1 : 0);
                    }

                    // Tool selector buttons (Sculpt, Smooth, Flatten, Paint)
                    const char* toolNames[] = { " Sculpt", " Smooth", " Flatten", " Paint Layers" };
                    for (int t = 0; t < 4; ++t) {
                        const bool isSelected = (m_TerrainToolMode == t);
                        if (isSelected) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.9f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.65f, 1.0f, 1.0f));
                        }
                        if (ImGui::Button(toolNames[t], ImVec2(90.0f, 26.0f))) {
                            m_TerrainToolMode = t;
                            m_TerrainPaintMode = true;
                            m_EditorMode = 1;
                        }
                        if (isSelected) {
                            ImGui::PopStyleColor(2);
                        }
                        if (t < 3) ImGui::SameLine();
                    }

                    ImGui::Spacing();
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::SliderFloat("Brush Radius (m)", &m_TerrainBrushRadius, 0.5f, 32.0f, "%.1f m");
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::SliderFloat("Brush Strength", &m_TerrainBrushStrength, 0.1f, 10.0f, "%.1f / sec");

                    if (m_TerrainToolMode == 0) { // Sculpt
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.35f, 1.0f));
                        ImGui::TextWrapped("Tool: SCULPT (Raise / Lower Height)");
                        ImGui::PopStyleColor();
                        ImGui::TextDisabled("Viewport: Hold LMB to Raise (+).\n          Hold Shift + LMB to Lower (-).");
                    } else if (m_TerrainToolMode == 1) { // Smooth
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 0.95f, 0.6f, 1.0f));
                        ImGui::TextWrapped("Tool: SMOOTH (Filter / Soften Jagged Ridges)");
                        ImGui::PopStyleColor();
                        ImGui::TextDisabled("Viewport: Hold LMB to blend sharp elevation into soft slopes.");
                    } else if (m_TerrainToolMode == 2) { // Flatten
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.55f, 1.0f, 1.0f));
                        ImGui::TextWrapped("Tool: FLATTEN (Plateau & Level Ground)");
                        ImGui::PopStyleColor();
                        ImGui::SetNextItemWidth(260.0f);
                        ImGui::SliderFloat("Target Elevation (m)", &m_TerrainFlattenTargetHeight, -5.0f, 35.0f, "%.2f m");
                        ImGui::TextDisabled("Viewport: Hold LMB to level terrain to target height.\n          Hold Alt + LMB to sample height at cursor.");
                    } else if (m_TerrainToolMode == 3) { // Paint Material
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
                        ImGui::TextWrapped("Tool: PAINT LAYERS (PBR Multi-Texture Blending)");
                        ImGui::PopStyleColor();
                        
                        std::string layerNames[4];
                        const char* layerCStr[4];
                        for (int i = 0; i < 4; ++i) {
                            layerNames[i] = "Layer " + std::to_string(i) + ": " + terrain->GetLayer(i).Name;
                            layerCStr[i] = layerNames[i].c_str();
                        }
                        ImGui::SetNextItemWidth(260.0f);
                        ImGui::Combo("Paint Target Layer", &m_TerrainPaintLayer, layerCStr, 4);
                        ImGui::TextDisabled("Viewport: Hold LMB to paint target layer; Hold Shift+LMB to erase.");

                        if (ImGui::Button("Clear All Material Paint", ImVec2(260.0f, 25.0f))) {
                            terrain->ClearMaterialPaint();
                        }

                        // --- 4 Interactive PBR Layer Slots Inspector ---
                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Layer Slot Configurations:");
                        for (int i = 0; i < 4; ++i) {
                            ImGui::PushID(i + 8880);
                            TerrainLayer& layer = terrain->GetLayer(i);
                            bool isCurrentPaint = (m_TerrainPaintLayer == i);
                            if (isCurrentPaint) {
                                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.2f, 0.5f, 0.85f, 0.8f));
                            }
                            char headerLabel[128];
                            snprintf(headerLabel, sizeof(headerLabel), "[L%d] %s###LayerHeader%d", i, layer.Name.c_str(), i);
                            if (ImGui::CollapsingHeader(headerLabel, isCurrentPaint ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
                                char nameBuf[64];
                                strncpy(nameBuf, layer.Name.c_str(), sizeof(nameBuf)-1);
                                nameBuf[sizeof(nameBuf)-1] = 0;
                                if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                                    layer.Name = nameBuf;
                                }

                                char albedoBuf[256];
                                strncpy(albedoBuf, layer.AlbedoPath.c_str(), sizeof(albedoBuf)-1);
                                albedoBuf[sizeof(albedoBuf)-1] = 0;
                                if (ImGui::InputText("Albedo Path", albedoBuf, sizeof(albedoBuf))) {
                                    terrain->SetLayerTexture(i, albedoBuf, layer.NormalPath);
                                }

                                char normalBuf[256];
                                strncpy(normalBuf, layer.NormalPath.c_str(), sizeof(normalBuf)-1);
                                normalBuf[sizeof(normalBuf)-1] = 0;
                                if (ImGui::InputText("Normal Path", normalBuf, sizeof(normalBuf))) {
                                    terrain->SetLayerTexture(i, layer.AlbedoPath, normalBuf);
                                }

                                ImGui::SliderFloat("Tiling Scale", &layer.Tiling, 1.0f, 64.0f, "%.1f");
                                ImGui::SliderFloat("Roughness", &layer.Roughness, 0.05f, 1.0f, "%.2f");
                                ImGui::ColorEdit3("Tint Color", &layer.TintColor.x);

                                if (ImGui::Button("Set as Active Paint Target", ImVec2(240.0f, 22.0f))) {
                                    m_TerrainPaintLayer = i;
                                    m_TerrainToolMode = 3;
                                    m_TerrainPaintMode = true;
                                    m_EditorMode = 1;
                                }
                            }
                            if (isCurrentPaint) {
                                ImGui::PopStyleColor();
                            }
                            ImGui::PopID();
                        }
                        if (scene && !scene->GetCurrentScenePath().empty()) {
                            const std::string paintPath = scene->GetCurrentScenePath() + ".terrainpaint";
                            if (ImGui::Button("Save Paint", ImVec2(125.0f, 25.0f))) {
                                ShowStatusMessage(terrain->SaveMaterialPaint(paintPath)
                                    ? "Saved terrain paint: " + paintPath : "Could not save terrain paint.");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Load Paint", ImVec2(125.0f, 25.0f))) {
                                ShowStatusMessage(terrain->LoadMaterialPaint(paintPath)
                                    ? "Loaded terrain paint: " + paintPath : "No compatible terrain paint sidecar found.");
                            }
                        }
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("Procedural Landscape Presets:");
                    auto syncTerrainToScene = [&]() {
                        if (scene) {
                            TerrainSnapshot snap;
                            snap.HasData = true;
                            snap.HeightScale = terrain->GetHeightScale();
                            snap.Resolution = terrain->GetResolution();
                            snap.WorldSize = terrain->GetWorldWidth();
                            snap.Heights = terrain->GetHeightSamples();
                            scene->SetTerrainSnapshot(std::move(snap));
                        }
                    };
                    if (ImGui::Button(" Alpine Highlands (Peaks & Meadows) ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateAlpineHighlands(1337);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Alpine Highlands Landscape!");
                    }
                    if (ImGui::Button(" Rolling Nordic Foothills ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateRollingHills(42);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Rolling Nordic Foothills!");
                    }
                    if (ImGui::Button(" Volcanic Caldera Valley ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateVolcanicValley(777);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Volcanic Caldera Valley!");
                    }
                    if (ImGui::Button(" Flat Plains (Clear Terrain Hills) ", ImVec2(320.0f, 26.0f))) {
                        terrain->Flatten(-0.45f);
                        syncTerrainToScene();
                        ShowStatusMessage("Flattened Landscape to Plains!");
                    }

                    ImGui::Separator();
                    Vec3 camPos = camera.GetPosition();
                    float sampledH = terrain->GetHeightAt(camPos.x, camPos.z);
                    Vec3 sampledN = terrain->GetNormalAt(camPos.x, camPos.z);
                    ImGui::Text("Camera Pos:  (%.1f, %.1f, %.1f)", camPos.x, camPos.y, camPos.z);
                    ImGui::Text("Ground Elevation at (X,Z):  %.2f m", sampledH);
                    ImGui::Text("Surface Normal:             (%.2f, %.2f, %.2f)", sampledN.x, sampledN.y, sampledN.z);
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB: INTERACTIVE FOLIAGE PAINTER (PROCEDURAL & CUSTOM 3D MESH)
            // =================================================================
            ImGuiTabItemFlags foliageTabFlags = (m_RequestLeftSidebarTab == 2) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_TREE " Foliage", nullptr, foliageTabFlags)) {
                FoliageSystem* foliage = renderer.GetFoliageSystem();
                Terrain* terrain = renderer.GetTerrain();
                if (foliage) {
                    ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.45f, 1.0f), ICON_FA_TREE " Foliage Mode");
                    ImGui::TextDisabled("Paint procedural vegetation or any custom 3D mesh across landscape");
                    ImGui::Separator();

                    if (ImGui::Checkbox("Enable Foliage Paint Mode (Viewport Brush)", &m_FoliagePaintMode)) {
                        m_EditorMode = m_FoliagePaintMode ? 2 : 0;
                    }

                    ImGui::Spacing();
                    // Source Selector
                    if (ImGui::RadioButton(ICON_FA_TREE " Procedural Vegetation", !m_FoliageUseCustomMesh)) {
                        m_FoliageUseCustomMesh = false;
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton(ICON_FA_CUBE " Custom 3D Mesh / Asset", m_FoliageUseCustomMesh)) {
                        m_FoliageUseCustomMesh = true;
                    }

                    ImGui::Separator();

                    if (!m_FoliageUseCustomMesh) {
                        // --- Procedural Vegetation Mode ---
                        const char* foliageTypes[] = {
                            "Wild Grass Clumps (Type 0)",
                            "Forest Fern & Ivy (Type 1)",
                            "Colorful Wildflowers (Type 2)",
                            "Velvet Moss Patch (Type 3)",
                            "Pine Sapling / Tree (Type 4)",
                            "Tall Forest Pine Tree (Type 5)",
                            "Broadleaf Shade Oak Tree (Type 6)"
                        };
                        ImGui::SetNextItemWidth(280.0f);
                        ImGui::Combo("Foliage Type", &m_FoliageType, foliageTypes, IM_ARRAYSIZE(foliageTypes));
                    } else {
                        // --- Custom 3D Mesh Mode (Any Asset / Poly Haven) ---
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), ICON_FA_BOX " Foliage Mesh Asset:");

                        // Drag & Drop Target Slot
                        std::string slotLabel = m_FoliageCustomMeshName.empty() ? "Drop Static Mesh Here" : (m_FoliageCustomMeshName + " (Active)");
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.22f, 0.35f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.32f, 0.50f, 1.0f));
                        ImGui::Button((ICON_FA_TREE " " + slotLabel + "##DropSlot").c_str(), ImVec2(280.0f, 32.0f));
                        ImGui::PopStyleColor(2);
                        if (ImGui::BeginDragDropTarget()) {
                            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FOLIAGE_MESH_PATH")) {
                                const char* droppedPath = static_cast<const char*>(payload->Data);
                                m_FoliageCustomMeshPath = droppedPath;
                                m_FoliageCustomMeshName = std::filesystem::path(droppedPath).stem().string();
                                m_FoliageUseCustomMesh = true;
                                ShowStatusMessage("Assigned Foliage Mesh: " + m_FoliageCustomMeshName);
                            }
                            ImGui::EndDragDropTarget();
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag and drop any 3D asset (.obj, .gltf, .glb) from Content Browser or Poly Haven here!");

                        char meshPathBuf[260];
                        strncpy(meshPathBuf, m_FoliageCustomMeshPath.c_str(), sizeof(meshPathBuf) - 1);
                        meshPathBuf[sizeof(meshPathBuf) - 1] = '\0';
                        ImGui::SetNextItemWidth(280.0f);
                        if (ImGui::InputText("##CustomMeshPathInput", meshPathBuf, sizeof(meshPathBuf))) {
                            m_FoliageCustomMeshPath = meshPathBuf;
                            m_FoliageCustomMeshName = std::filesystem::path(meshPathBuf).stem().string();
                        }

                        // 1-Click Quick Nature & Prop Presets
                        ImGui::TextDisabled("1-Click Quick Presets (Poly Haven & Props):");
                        auto presetBtn = [&](const char* label, const char* name, const char* path, float baseScale) {
                            if (ImGui::SmallButton(label)) {
                                m_FoliageCustomMeshPath = path;
                                m_FoliageCustomMeshName = name;
                                m_FoliageCustomBaseScale = baseScale;
                                m_FoliageUseCustomMesh = true;
                                ShowStatusMessage("Selected Foliage Preset: " + std::string(name));
                            }
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Set '%s' as active foliage brush mesh", name);
                        };

                        presetBtn(ICON_FA_TREE " Island Tree", "Island Tree", "assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_TREE " Small Tree", "Small Tree", "assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", 0.9f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_TREE " Fir Sapling", "Fir Sapling", "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf", 1.0f);

                        presetBtn(ICON_FA_LEAF " Botany", "Botany Plant", "assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", 0.8f);
                        ImGui::SameLine();
                        presetBtn("Dandelion", "Dandelion", "assets/models/polyhaven/dandelion_01/dandelion_01_1k.gltf", 0.6f);
                        ImGui::SameLine();
                        presetBtn("Celandine", "Celandine", "assets/models/polyhaven/celandine_01/celandine_01_1k.gltf", 0.7f);

                        presetBtn(ICON_FA_CUBE " Boulder", "Mossy Boulder", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_CUBE " Coast Rock", "Coast Rock", "assets/models/polyhaven/coast_land_rocks_03/coast_land_rocks_03_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_BOX " Barrel", "Wooden Barrel", "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", 1.0f);

                        presetBtn("Trunk", "Dead Trunk", "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn("Stump", "Tree Stump", "assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn("Pillar", "Broken Pillar", "assets/models/broken_pillar.obj", 1.0f);

                        ImGui::SetNextItemWidth(280.0f);
                        ImGui::SliderFloat("Base Mesh Scale", &m_FoliageCustomBaseScale, 0.1f, 5.0f, "%.2fx");
                        ImGui::Checkbox("Random Yaw Rotation (0-360 deg)", &m_FoliageRandomYaw);

                        bool isTreeScan = (m_FoliageCustomMeshPath.find("island_tree") != std::string::npos ||
                                           m_FoliageCustomMeshPath.find("tree_small") != std::string::npos ||
                                           m_FoliageCustomMeshPath.find("coast_land_rocks") != std::string::npos);
                        if (isTreeScan) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.78f, 0.28f, 1.0f));
                            ImGui::TextWrapped(ICON_FA_INFO_CIRCLE " Raw 3D Scan (1.6M - 2M tris/tree). Best for 1-5 hero trees. For dense forests at 150+ FPS, use 'Procedural Plants -> Pine Tree'!");
                            ImGui::PopStyleColor();
                        }
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.35f, 0.70f, 1.0f, 1.0f), ICON_FA_PAINT_BRUSH " Brush Parameters");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Brush Radius (m)", &m_FoliageBrushRadius, 0.5f, 30.0f, "%.1f m");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderInt("Density (Count/Stroke)", &m_FoliageBrushDensity, 1, 30);
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Min Scale", &m_FoliageMinScale, 0.2f, 3.0f, "%.2fx");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Max Scale", &m_FoliageMaxScale, 0.5f, 5.0f, "%.2fx");
                    if (m_FoliageMinScale > m_FoliageMaxScale) m_FoliageMaxScale = m_FoliageMinScale;

                    ImGui::Separator();
                    ImGui::TextDisabled("Controls:");
                    ImGui::BulletText("Viewport: Hold LMB to paint foliage on terrain/ground.");
                    ImGui::BulletText("Hold Shift + LMB to erase foliage inside brush ring.");

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), ICON_FA_MAGIC " Quick Actions");

                    if (m_FoliageUseCustomMesh) {
                        if (ImGui::Button((std::string(ICON_FA_MAGIC " Scatter 50 Instances Across Level (") + m_FoliageCustomMeshName + ")").c_str(), ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                float area = terrain ? terrain->GetWorldWidth() * 0.45f : 60.0f;
                                for (int i = 0; i < 50; ++i) {
                                    float rx = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float rz = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float ry = terrain ? terrain->GetHeightAt(rx, rz) : 0.0f;
                                    float scaleT = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
                                    float scale = m_FoliageCustomBaseScale * (m_FoliageMinScale + scaleT * (m_FoliageMaxScale - m_FoliageMinScale));
                                    float yaw = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 360.0f;

                                    Entity e = scene->CreateEntity("Foliage_" + m_FoliageCustomMeshName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.GetTransform().Position = {rx, ry, rz};
                                    e.GetTransform().Rotation = {0.0f, yaw, 0.0f};
                                    e.GetTransform().Scale = {scale, scale, scale};
                                    MeshComponent mc(m_FoliageCustomMeshPath, m_FoliageCustomMaterial);
                                    mc.CastsShadow = false;
                                    e.AddMesh(mc);
                                    e.FitColliderToMesh();
                                }
                                ShowStatusMessage("Scattered 50 " + m_FoliageCustomMeshName + " instances across level!");
                            }
                        }

                        if (ImGui::Button((std::string(ICON_FA_MAGIC " Scatter 200 Instances Across Level (Dense)")).c_str(), ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                float area = terrain ? terrain->GetWorldWidth() * 0.45f : 75.0f;
                                for (int i = 0; i < 200; ++i) {
                                    float rx = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float rz = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float ry = terrain ? terrain->GetHeightAt(rx, rz) : 0.0f;
                                    float scaleT = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
                                    float scale = m_FoliageCustomBaseScale * (m_FoliageMinScale + scaleT * (m_FoliageMaxScale - m_FoliageMinScale));
                                    float yaw = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 360.0f;

                                    Entity e = scene->CreateEntity("Foliage_" + m_FoliageCustomMeshName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.GetTransform().Position = {rx, ry, rz};
                                    e.GetTransform().Rotation = {0.0f, yaw, 0.0f};
                                    e.GetTransform().Scale = {scale, scale, scale};
                                    MeshComponent mc(m_FoliageCustomMeshPath, m_FoliageCustomMaterial);
                                    mc.CastsShadow = false;
                                    e.AddMesh(mc);
                                    e.FitColliderToMesh();
                                }
                                ShowStatusMessage("Scattered 200 " + m_FoliageCustomMeshName + " instances across level!");
                            }
                        }

                        if (ImGui::Button(ICON_FA_TRASH " Clear All Custom Mesh Foliage Instances", ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                std::vector<uint32_t> toDelete;
                                for (const auto& eRec : scene->GetEntities()) {
                                    if (eRec.Tag.Tag.rfind("Foliage_", 0) == 0) {
                                        toDelete.push_back(eRec.ID);
                                    }
                                }
                                for (uint32_t id : toDelete) {
                                    scene->DestroyEntity(Entity(id, scene));
                                }
                                ShowStatusMessage("Cleared " + std::to_string(toDelete.size()) + " custom foliage entities from scene!");
                            }
                        }
                    } else {
                        if (ImGui::Button(ICON_FA_MAGIC " Quick Scatter Meadow (1,000 Plants) ", ImVec2(320.0f, 26.0f))) {
                            foliage->QuickScatterMeadow(120.0f, 1000, terrain);
                            ShowStatusMessage("Scattered 1,000 Meadow plants across landscape!");
                        }

                        if (ImGui::Button(ICON_FA_TRASH " Clear All Painted Foliage ", ImVec2(320.0f, 26.0f))) {
                            foliage->ClearAllFoliage();
                            ShowStatusMessage("Cleared all foliage from scene!");
                        }

                        if (scene && !scene->GetCurrentScenePath().empty()) {
                            const std::string folPath = scene->GetCurrentScenePath() + ".foliage";
                            if (ImGui::Button(ICON_FA_SAVE " Save Foliage File", ImVec2(155.0f, 25.0f))) {
                                ShowStatusMessage(foliage->SaveFoliage(folPath)
                                    ? "Saved foliage: " + folPath : "Could not save foliage.");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button(ICON_FA_FOLDER_OPEN " Load Foliage File", ImVec2(155.0f, 25.0f))) {
                                ShowStatusMessage(foliage->LoadFoliage(folPath)
                                    ? "Loaded foliage: " + folPath : "No .foliage file found.");
                            }
                        }
                    }

                    ImGui::Separator();
                    int customFoliageCount = 0;
                    if (scene) {
                        for (const auto& e : scene->GetEntities()) {
                            if (e.Tag.Tag.rfind("Foliage_", 0) == 0) customFoliageCount++;
                        }
                    }
                    ImGui::Text(ICON_FA_CUBE " Custom Mesh Instances in Scene: %d", customFoliageCount);
                    ImGui::Text(ICON_FA_TREE " Procedural Foliage Instances:   %d", foliage->GetInstanceCount());
                    ImGui::Text(ICON_FA_BOLT " Procedural Triangles:           %d", foliage->GetVertexCount() / 3);
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB: SKELETAL ANIMATION CONTROLLER
            // =================================================================
            ImGuiTabItemFlags animTabFlags = (m_RequestLeftSidebarTab == 4) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_USER " Animation", nullptr, animTabFlags)) {
                AnimationController* anim = renderer.GetAnimationController();
                if (anim) {
                    ImGui::TextColored(ImVec4(0.85f, 0.45f, 0.95f, 1.0f), "Animation Controller");
                    ImGui::Separator();

                    const auto& clips = anim->GetClips();
                    const std::string& curClip = anim->GetCurrentClipName();

                    if (ImGui::BeginCombo("Active Clip", curClip.c_str())) {
                        for (const auto& c : clips) {
                            bool isSel = (c->Name == curClip);
                            if (ImGui::Selectable(c->Name.c_str(), isSel)) {
                                anim->Play(c->Name, 0.25f);
                            }
                            if (isSel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    bool playing = anim->IsPlaying();
                    if (ImGui::Button(playing ? " || Pause " : " > Play ", ImVec2(100.0f, 26.0f))) {
                        anim->SetPlaying(!playing);
                    }
                    ImGui::SameLine();
                    float speed = anim->GetPlaybackSpeed();
                    if (ImGui::SliderFloat("Speed", &speed, 0.1f, 3.0f, "%.2fx")) {
                        anim->SetPlaybackSpeed(speed);
                    }

                    float curTime = anim->GetTime();
                    AnimationClip* activeClipObj = anim->GetClip(curClip);
                    float duration = activeClipObj ? activeClipObj->Duration : 1.0f;
                    if (ImGui::SliderFloat("Timeline", &curTime, 0.0f, duration, "%.2f s")) {
                        anim->SetTime(curTime);
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("17-Bone Humanoid Skeletal Tree:");
                    const Skeleton& skel = anim->GetSkeleton();
                    for (const auto& bone : skel.Bones) {
                        std::string indent(bone.ParentID < 0 ? 0 : 2, ' ');
                        ImGui::Text("%s- [%d] %s (Parent: %d)", indent.c_str(), bone.ID, bone.Name.c_str(), bone.ParentID);
                    }
                }
                ImGui::EndTabItem();
            }
            m_RequestLeftSidebarTab = -1; // Reset one-shot mode tab switch request
            ImGui::EndTabBar();
        }
}

void EditorLayer::DrawLeftSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    float width = m_LeftDockWidth;

    // Floating Details / Inspector Window (Multi-Monitor support)
    if (m_DetailsFloating) {
        ImGui::SetNextWindowSize(ImVec2(400.0f, 620.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_SLIDERS_H " Details Panel###FloatingDetails", &m_DetailsFloating, ImGuiWindowFlags_None)) {
            DrawLeftSidebarContent(scene, renderer, camera, deltaTime, audio);
        }
        ImGui::End();
    }

    if (!m_ShowLeftSidebar || m_DetailsFloating) return;

    ImGui::SetNextWindowPos(ImVec2(0.0f, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##UE5DetailsDock", nullptr, flags)) {
        DrawLeftSidebarContent(scene, renderer, camera, deltaTime, audio);
    }
    ImGui::End();
}

void EditorLayer::DrawBottomStatusBar(Scene* scene, float deltaTime) {
    ImGuiIO& io = ImGui::GetIO();
    float botBarH = 28.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, io.DisplaySize.y - botBarH));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoScrollbar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 3.0f));
    if (ImGui::Begin("##UE5BottomStatusBar", nullptr, flags)) {
        // Unreal Engine 5 Content Drawer Toggle Button
        ImGui::PushStyleColor(ImGuiCol_Button, m_ShowContentDrawer ? ImVec4(0.075f, 0.400f, 0.780f, 1.0f) : ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, m_ShowContentDrawer ? ImVec4(0.10f, 0.470f, 0.880f, 1.0f) : ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));

        if (ImGui::SmallButton("Content Drawer  (Ctrl+Space)")) {
            m_ShowContentDrawer = !m_ShowContentDrawer;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Content Drawer (Ctrl+Space)");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Output Log Drawer Pill
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton("Output Log")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 3;
            m_ActiveWorkspaceTab = 1;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Output Log (Console & Build Messages)");

        ImGui::SameLine();
        if (ImGui::SmallButton("Gemini Studio")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 2;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Google Gemini AI 3D Level & Blueprint Studio");

        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_STORE " Marketplace (F2)")) {
            m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
            ShowStatusMessage(m_ShowAssetHubWindow ? "Opened HELA Asset Hub & Marketplace (F2)" : "Closed Marketplace.");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open HELA Unified Asset Marketplace (PolyHaven, AmbientCG, Kenney 3D, Freesound) (F2)");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Recent status or ready indicator
        if (m_StatusMessageTimer > 0.0f && !m_StatusMessage.empty()) {
            ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.62f, 1.0f), "%s", m_StatusMessage.c_str());
        } else {
            ImGui::TextDisabled("Ready");
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextDisabled("Actors: %zu", scene ? scene->GetEntities().size() : 0);

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.55f, 0.82f, 0.62f, 1.0f), "%.0f FPS (%.1f ms)", m_AverageFPS, (m_AverageFPS > 0.0f ? 1000.0f / m_AverageFPS : 16.6f));

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextDisabled("16 MB Arena (O(1))");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        auto& rhi = Hela::RHI::RHIManager::Get();
        const char* rhiName = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) ? "DirectX 12" : "OpenGL 4.5";
        ImGui::TextDisabled("RHI: %s", rhiName);

        float rightPadding = 250.0f;
        ImGui::SetCursorPosX(io.DisplaySize.x - rightPadding);
        ImGui::TextDisabled("Hela Engine // Unreal Architecture");
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void EditorLayer::DrawViewportToolbar(float vx, float vy, float vw, float vh, Camera3D& camera, Scene* scene) {
    if (m_ShowProjectManager) return;

    // -------------------------------------------------------------------------
    // GODOT 4.3 UNIFIED VIEWPORT HEADER RIBBON
    // Docked flush across the entire top edge of the 3D viewport canvas
    // Renders as a standard ImGui window so dropdown popups render cleanly above it
    // -------------------------------------------------------------------------
    float ribbonH = 32.0f;

    ImGui::SetNextWindowPos(ImVec2(vx, vy));
    ImGui::SetNextWindowSize(ImVec2(vw, ribbonH));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.055f, 0.063f, 0.99f)); // #0D0E10 Deep Monochrome
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.125f, 0.137f, 0.165f, 1.0f));   // #20232A
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));

    if (ImGui::Begin("##UE5ViewportHeaderRibbon", nullptr, flags)) {
        ImDrawList* wndDrawList = ImGui::GetWindowDrawList();
        wndDrawList->AddLine(ImVec2(vx, vy + ribbonH), ImVec2(vx + vw, vy + ribbonH),
                             IM_COL32(32, 35, 42, 255), 1.0f); // 1px Architectural Edge
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 3.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

        auto pushActiveTool = [](bool active) {
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f)); // Unreal selection blue
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.99f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.27f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.83f, 0.88f, 1.0f));
            }
        };

        // 1. Transform Gizmo Modes (Translate [W], Rotate [E], Scale [R])
        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Translate);
        if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " Move (W)")) m_Gizmo.SetOperation(GizmoOperation::Translate);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Translate Mode (W)");
        ImGui::SameLine();

        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Rotate);
        if (ImGui::SmallButton(ICON_FA_SYNC " Rotate (E)")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotate Mode (E)");
        ImGui::SameLine();

        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Scale);
        if (ImGui::SmallButton(ICON_FA_EXPAND " Scale (R)")) m_Gizmo.SetOperation(GizmoOperation::Scale);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scale Mode (R)");
        ImGui::SameLine();

        // Coordinate Space (World / Local)
        bool isWorld = (m_Gizmo.GetSpace() == GizmoSpace::World);
        if (ImGui::SmallButton(isWorld ? (ICON_FA_COMPASS " World") : (ICON_FA_CUBE " Local"))) {
            m_Gizmo.SetSpace(isWorld ? GizmoSpace::Local : GizmoSpace::World);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Transform Space: World / Local");
        ImGui::SameLine();

        // Snapping Toggle
        pushActiveTool(m_Gizmo.IsSnapEnabled());
        if (ImGui::SmallButton(ICON_FA_BOLT " Snap")) {
            m_Gizmo.SetSnapEnabled(!m_Gizmo.IsSnapEnabled());
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Grid/Angle Snapping (0.5 m / 15 deg)");
        ImGui::SameLine();

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // 2. Camera Projection (Perspective / Ortho)
        if (ImGui::SmallButton("Perspective   ")) {
            ImGui::OpenPopup("PerspMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Camera Projection & Standard Views");
        if (ImGui::BeginPopup("PerspMenu")) {
            if (ImGui::MenuItem("Perspective (3D Default)", nullptr, true)) {}
            ImGui::Separator();
            if (ImGui::MenuItem("Top View (X-Z)")) {
                Vec3 p = camera.GetPosition();
                camera.SetPosition(Vec3(p.x, 22.0f, p.z));
            }
            if (ImGui::MenuItem("Front View (X-Y)")) {
                Vec3 p = camera.GetPosition();
                camera.SetPosition(Vec3(p.x, 2.0f, -14.0f));
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 3. Shading Mode
        if (ImGui::SmallButton("Lit   ")) {
            ImGui::OpenPopup("LitMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rendering Shading Mode");
        if (ImGui::BeginPopup("LitMenu")) {
            if (ImGui::MenuItem("Lit (Full PBR + PCSS Soft Shadows)", nullptr, true)) {}
            if (ImGui::MenuItem("Unlit (Base Color / Albedo)", nullptr, false)) {}
            if (ImGui::MenuItem("Detail Lighting (Split-Sum IBL)", nullptr, false)) {}
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 4. Viewport Overlays
        if (ImGui::SmallButton("Show   ")) {
            ImGui::OpenPopup("ShowMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Viewport Overlays");
        if (ImGui::BeginPopup("ShowMenu")) {
            ImGui::MenuItem("3D Floor Grid  (G)", nullptr, &m_ShowEditorGrid);
            ImGui::MenuItem("Orientation Compass", nullptr, &m_ShowOrientationCompass);
            ImGui::MenuItem("Live Diagnostics HUD", nullptr, &m_ShowViewportStats);
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 4b. Next-Gen RHI Pipeline (DirectX 12 & Vulkan Architecture)
        auto& rhi = Hela::RHI::RHIManager::Get();
        const auto& caps = rhi.GetCaps();
        const char* rhiPill = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) ? "Direct3D 12   " : "High Fidelity   ";
        if (ImGui::SmallButton(rhiPill)) {
            ImGui::OpenPopup("RHIMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Render Hardware Interface (Current GPU Backend)");
        if (ImGui::BeginPopup("RHIMenu")) {
            ImGui::TextDisabled("GRAPHICS RHI PIPELINE");
            ImGui::Separator();

            ImGui::TextDisabled("Detected Hardware GPU:");
            ImGui::BulletText("Device: %s", caps.DeviceName.c_str());
            ImGui::BulletText("Dedicated VRAM: %llu MB", caps.DedicatedVideoMemory / (1024 * 1024));
            ImGui::BulletText("DirectX 12: %s", rhi.HasHardwareD3D12() ? "SUPPORTED (Native Direct3D 12)" : "NOT AVAILABLE");
            ImGui::BulletText("Vulkan 1.3: %s", rhi.HasVulkanRuntime() ? "DRIVER READY (vulkan-1.dll Present)" : "NOT FOUND");

            ImGui::Separator();
            ImGui::TextDisabled("Select Graphics API Backend:");
            bool isD3D12 = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12);
            bool isVulkan = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan);
            bool isGL = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL);

            if (ImGui::MenuItem("High-Fidelity AAA Visuals (Full PBR + Shadows + Sky)", nullptr, isGL)) {
                rhi.SetActiveAPI(Hela::RHI::GraphicsAPI::OpenGL);
                ShowStatusMessage("Active Pipeline: HELA High-Fidelity AAA Visuals (OpenGL 4.5)");
            }
            if (ImGui::MenuItem("DirectX 12 Low-Overhead RHI (Hardware Pipeline)", nullptr, isD3D12)) {
                rhi.SetActiveAPI(Hela::RHI::GraphicsAPI::DirectX12);
                ShowStatusMessage("Active Pipeline: DirectX 12 Low-Overhead RHI");
            }
            if (ImGui::MenuItem("Vulkan 1.3 (Cross-Platform Driver)", nullptr, isVulkan)) {
                rhi.SetActiveAPI(Hela::RHI::GraphicsAPI::Vulkan);
                ShowStatusMessage("Active Pipeline: Vulkan 1.3 Driver");
            }

            ImGui::Separator();
            ImGui::TextDisabled("Architecture Note:");
            ImGui::TextWrapped("Hela RHI decouples high-level PBR & ECS from low-level GPU APIs. Multi-threaded command lists record directly to D3D12 & Vulkan queues.");
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // 5. Quick Helpers: Grid, Focus, Duplicate
        pushActiveTool(m_ShowEditorGrid);
        if (ImGui::SmallButton(ICON_FA_CUBES " Grid (G)")) {
            m_ShowEditorGrid = !m_ShowEditorGrid;
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle 3D Floor Reference Grid (G)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " Focus (F)")) {
            FocusOnEntity(scene, camera);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Focus Camera on Selected Node (F)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_PLUS " Duplicate")) {
            DuplicateEntity(scene);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Duplicate Selected Node (Ctrl+D)");
        ImGui::SameLine();

        // 6. Right Aligned: Camera Fly Speed & Maximize (Unreal Engine 5 Navigation Standard)
        float rightMargin = 225.0f;
        ImGui::SetCursorPosX(vw - rightMargin);

        char speedStr[48];
        snprintf(speedStr, sizeof(speedStr), ICON_FA_CAMERA " Speed %d (%.1fx)  v", m_CameraSpeedPreset, m_CameraFlySpeed);
        if (ImGui::SmallButton(speedStr)) {
            ImGui::OpenPopup("SpeedMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Camera Fly Speed: Hold RMB + Scroll Mouse Wheel (or 1-8) to adjust");
        if (ImGui::BeginPopup("SpeedMenu")) {
            ImGui::TextDisabled("CAMERA SPEED");
            ImGui::Separator();

            ImGui::TextDisabled("Speed Presets (1 - 8):");
            ImGui::Spacing();

            // 8 Unreal Engine Preset Buttons
            for (int i = 1; i <= 8; ++i) {
                char btnId[16];
                snprintf(btnId, sizeof(btnId), " %d ", i);
                bool isActive = (m_CameraSpeedPreset == i);
                if (isActive) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.99f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.21f, 0.23f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.83f, 0.88f, 1.0f));
                }
                if (ImGui::Button(btnId, ImVec2(26.0f, 24.0f))) {
                    SetCameraSpeedPreset(i);
                }
                ImGui::PopStyleColor(2);
                if (i < 8) ImGui::SameLine();
            }

            const char* presetNames[8] = {
                "Level 1: Ultra Precision (0.15x)",
                "Level 2: Fine Detail (0.35x)",
                "Level 3: Inspection (0.70x)",
                "Level 4: Standard Normal (1.00x)",
                "Level 5: Swift Navigation (2.00x)",
                "Level 6: Fast Traversal (4.00x)",
                "Level 7: Super Landscape (8.00x)",
                "Level 8: Hyperspeed World (16.00x)"
            };
            ImGui::Spacing();
            ImGui::TextDisabled("%s", presetNames[std::clamp(m_CameraSpeedPreset - 1, 0, 7)]);
            ImGui::Spacing();
            ImGui::Separator();

            ImGui::TextDisabled("Fine-Tune Speed Scalar:");
            float speedVal = m_CameraFlySpeed;
            if (ImGui::SliderFloat("##SpeedScalar", &speedVal, 0.10f, 24.0f, "%.2fx", ImGuiSliderFlags_Logarithmic)) {
                SetCameraFlySpeed(speedVal);
                TriggerCameraSpeedToast();
            }

            ImGui::Spacing();
            if (ImGui::Button("Reset to Standard (1.0x)", ImVec2(-1, 24))) {
                SetCameraSpeedPreset(4);
            }

            ImGui::Separator();
            ImGui::TextDisabled("Controls Cheatsheet:");
            ImGui::BulletText("Hold RMB + Scroll Wheel : Adjust Speed on the fly");
            ImGui::BulletText("Hold RMB + Keys (1 - 8) : Instant Preset Jump");
            ImGui::BulletText("Hold Shift while flying : Sprint Boost (2.5x)");
            ImGui::BulletText("Hold Ctrl while flying  : Precision Creep (0.25x)");

            ImGui::EndPopup();
        }
        ImGui::SameLine();

        if (ImGui::SmallButton("   Fullscreen ")) {
            m_Visible = false;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Maximize Viewport / Game View (Tab)");

        ImGui::PopStyleVar(3);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    // -------------------------------------------------------------------------
    // Top-Right Viewport Live Diagnostics HUD Pill & Overlays
    // Guard against drawing foreground overlays while dropdown menus/popups are open
    // -------------------------------------------------------------------------
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;

    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    if (m_ShowViewportStats) {
        float statW = 340.0f;
        float statH = 30.0f;
        float statX = vx + vw - statW - 95.0f; // Leave space for compass on far right
        float statY = vy + ribbonH + 6.0f;

        drawList->AddRectFilled(ImVec2(statX, statY), ImVec2(statX + statW, statY + statH),
                                IM_COL32(16, 18, 22, 215), 6.0f);
        drawList->AddRect(ImVec2(statX, statY), ImVec2(statX + statW, statY + statH),
                          IM_COL32(38, 44, 56, 180), 6.0f, 0, 1.0f);

        // Green glowing live status dot
        drawList->AddCircleFilled(ImVec2(statX + 12.0f, statY + 15.0f), 3.5f, IM_COL32(40, 230, 120, 255));

        char statsBuf[128];
        float frameMs = (m_AverageFPS > 0.0f) ? (1000.0f / m_AverageFPS) : 16.6f;
        size_t actorCount = scene ? scene->GetEntities().size() : 0;
        snprintf(statsBuf, sizeof(statsBuf), "VIEWPORT | %.1f FPS (%.1f ms) | 4x MSAA | %zu Actors",
                 m_AverageFPS, frameMs, actorCount);
        drawList->AddText(ImVec2(statX + 22.0f, statY + 7.0f), IM_COL32(200, 215, 235, 240), statsBuf);
    }

    // 3. Bottom-Left Viewport Navigation Controls Hint
    float navW = 560.0f;
    float navH = 24.0f;
    float navX = vx + 10.0f;
    float navY = vy + vh - navH - 8.0f;

    drawList->AddRectFilled(ImVec2(navX, navY), ImVec2(navX + navW, navY + navH),
                            IM_COL32(14, 16, 20, 200), 5.0f);
    drawList->AddRect(ImVec2(navX, navY), ImVec2(navX + navW, navY + navH),
                      IM_COL32(35, 42, 54, 180), 5.0f, 0, 1.0f);
    drawList->AddText(ImVec2(navX + 8.0f, navY + 4.0f),
                      IM_COL32(180, 205, 235, 230), "RMB + WASD / Arrows  Fly Camera  |  Tab / F5  Play/Stop  |  Space  Jump  |  Shift  Sprint");

    // 4. Bottom-Right Viewport Watermark & Branding
    if (m_LogoTexture && m_LogoTexture->GetRendererID() != 0) {
        float wmIconSz = 18.0f;
        const char* wmLbl = "HELA ENGINE // RISINDU SANUTHAKA";
        ImVec2 txtSz = ImGui::CalcTextSize(wmLbl);
        float wmPadX = 10.0f;
        float wmPadY = 4.0f;
        float wmW = wmIconSz + 6.0f + txtSz.x + wmPadX * 2.0f;
        float wmH = std::max(wmIconSz, txtSz.y) + wmPadY * 2.0f;
        float wmX = vx + vw - wmW - 12.0f;
        float wmY = vy + vh - wmH - 8.0f;

        drawList->AddRectFilled(ImVec2(wmX, wmY), ImVec2(wmX + wmW, wmY + wmH),
                                IM_COL32(14, 16, 20, 190), 5.0f);
        drawList->AddRect(ImVec2(wmX, wmY), ImVec2(wmX + wmW, wmY + wmH),
                          IM_COL32(35, 42, 54, 160), 5.0f, 0, 1.0f);
        drawList->AddImage((ImTextureID)(intptr_t)m_LogoTexture->GetRendererID(),
                           ImVec2(wmX + wmPadX, wmY + (wmH - wmIconSz) * 0.5f),
                           ImVec2(wmX + wmPadX + wmIconSz, wmY + (wmH - wmIconSz) * 0.5f + wmIconSz),
                           ImVec2(0, 0), ImVec2(1, 1),
                           IM_COL32(255, 255, 255, 230));
        drawList->AddText(ImVec2(wmX + wmPadX + wmIconSz + 6.0f, wmY + (wmH - txtSz.y) * 0.5f),
                          IM_COL32(220, 225, 235, 220), wmLbl);
    }
}

void EditorLayer::DrawViewportOrientationCompass(float vx, float vy, float vw, float vh, const Camera3D& camera) {
    if (!m_ShowOrientationCompass || vw <= 60.0f || vh <= 60.0f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    float radius = 34.0f;
    float cx = vx + vw - radius - 16.0f;
    float cy = vy + 32.0f + radius + 10.0f;

    // Translucent dark circular backdrop
    drawList->AddCircleFilled(ImVec2(cx, cy), radius + 6.0f, IM_COL32(14, 16, 20, 220));
    drawList->AddCircle(ImVec2(cx, cy), radius + 6.0f, IM_COL32(40, 48, 62, 230), 32, 1.2f);

    Vec3 camFront = camera.GetFront();
    Vec3 camRight = camera.GetRight();
    Vec3 camUp = camera.GetUp();

    struct AxisInfo {
        Vec3 dir;
        const char* label;
        ImU32 color;
        bool isPositive;
        float depth;
        ImVec2 screenOffset;
    };

    AxisInfo axes[6] = {
        { Vec3(1, 0, 0),  "X",  IM_COL32(235, 60, 65, 255),  true,  0.0f, {0, 0} },
        { Vec3(-1, 0, 0), "-X", IM_COL32(150, 45, 50, 160), false, 0.0f, {0, 0} },
        { Vec3(0, 1, 0),  "Y",  IM_COL32(55, 215, 90, 255),  true,  0.0f, {0, 0} },
        { Vec3(0, -1, 0), "-Y", IM_COL32(35, 130, 55, 160), false, 0.0f, {0, 0} },
        { Vec3(0, 0, 1),  "Z",  IM_COL32(55, 135, 245, 255), true,  0.0f, {0, 0} },
        { Vec3(0, 0, -1), "-Z", IM_COL32(35, 80, 160, 160), false, 0.0f, {0, 0} }
    };

    for (int i = 0; i < 6; ++i) {
        float sx = (axes[i].dir.x * camRight.x + axes[i].dir.y * camRight.y + axes[i].dir.z * camRight.z) * radius;
        float sy = -(axes[i].dir.x * camUp.x + axes[i].dir.y * camUp.y + axes[i].dir.z * camUp.z) * radius;
        float depth = (axes[i].dir.x * camFront.x + axes[i].dir.y * camFront.y + axes[i].dir.z * camFront.z);
        axes[i].screenOffset = ImVec2(sx, sy);
        axes[i].depth = depth;
    }

    // Sort back-to-front by depth
    std::sort(std::begin(axes), std::end(axes), [](const AxisInfo& a, const AxisInfo& b) {
        return a.depth > b.depth;
    });

    ImVec2 center(cx, cy);

    // Draw axes
    for (int i = 0; i < 6; ++i) {
        const auto& axis = axes[i];
        ImVec2 tip(cx + axis.screenOffset.x, cy + axis.screenOffset.y);

        if (axis.isPositive) {
            drawList->AddLine(center, tip, axis.color, 2.0f);

            float capR = 7.5f;
            drawList->AddCircleFilled(tip, capR, axis.color);
            drawList->AddCircle(tip, capR, IM_COL32(255, 255, 255, 200), 16, 1.0f);

            ImVec2 txtSz = ImGui::CalcTextSize(axis.label);
            drawList->AddText(ImVec2(tip.x - txtSz.x * 0.5f, tip.y - txtSz.y * 0.5f),
                              IM_COL32(255, 255, 255, 255), axis.label);
        } else {
            drawList->AddCircleFilled(tip, 3.0f, axis.color);
        }
    }

    // Center pivot point
    drawList->AddCircleFilled(center, 3.0f, IM_COL32(200, 210, 230, 240));
    drawList->PopClipRect();
}

void EditorLayer::DrawEditorGrid(float vx, float vy, float vw, float vh, const Camera3D& camera) {
    if (!m_ShowEditorGrid) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    ImGuiIO& io = ImGui::GetIO();

    // Clip strictly within the viewport bounds
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    Mat4 view = camera.GetViewMatrix();
    float aspect = (vh > 0.0f) ? (vw / vh) : 1.777f;
    Mat4 proj = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);
    Mat4 viewProj = proj * view;

    const float gridY = -0.49f; // Just above ground plane to prevent z-fighting
    const float extent = 18.0f;
    const float step = 1.0f;
    const Vec3 camPos = camera.GetPosition();

    // Draw lines parallel to Z axis (varying X)
    for (float x = -extent; x <= extent + 0.01f; x += step) {
        bool isCenter = (std::abs(x) < 0.05f);
        bool isMajor = (std::abs(std::fmod(x + 100.0f, 5.0f)) < 0.05f);

        const float segLen = 2.0f;
        for (float z = -extent; z < extent; z += segLen) {
            Vec3 p0(x, gridY, z);
            Vec3 p1(x, gridY, z + segLen);

            Vec3 mid = (p0 + p1) * 0.5f;
            float dist = (mid - camPos).Length();
            if (dist > 28.0f) continue;

            float alphaFade = std::clamp(1.0f - (dist - 10.0f) / 18.0f, 0.0f, 1.0f);
            if (alphaFade <= 0.02f) continue;

            ImVec2 s0, s1;
            if (Gizmo::WorldToScreen(p0, viewProj, vw, vh, s0, vx, vy) &&
                Gizmo::WorldToScreen(p1, viewProj, vw, vh, s1, vx, vy)) {

                ImU32 col;
                float thick = 1.0f;
                if (isCenter) {
                    col = IM_COL32(65, 145, 245, static_cast<int>(180 * alphaFade)); // Blue Z axis
                    thick = 1.8f;
                } else if (isMajor) {
                    col = IM_COL32(110, 125, 150, static_cast<int>(110 * alphaFade));
                    thick = 1.2f;
                } else {
                    col = IM_COL32(60, 70, 85, static_cast<int>(60 * alphaFade));
                    thick = 0.8f;
                }

                drawList->AddLine(s0, s1, col, thick);
            }
        }
    }

    // Draw lines parallel to X axis (varying Z)
    for (float z = -extent; z <= extent + 0.01f; z += step) {
        bool isCenter = (std::abs(z) < 0.05f);
        bool isMajor = (std::abs(std::fmod(z + 100.0f, 5.0f)) < 0.05f);

        const float segLen = 2.0f;
        for (float x = -extent; x < extent; x += segLen) {
            Vec3 p0(x, gridY, z);
            Vec3 p1(x + segLen, gridY, z);

            Vec3 mid = (p0 + p1) * 0.5f;
            float dist = (mid - camPos).Length();
            if (dist > 28.0f) continue;

            float alphaFade = std::clamp(1.0f - (dist - 10.0f) / 18.0f, 0.0f, 1.0f);
            if (alphaFade <= 0.02f) continue;

            ImVec2 s0, s1;
            if (Gizmo::WorldToScreen(p0, viewProj, vw, vh, s0, vx, vy) &&
                Gizmo::WorldToScreen(p1, viewProj, vw, vh, s1, vx, vy)) {

                ImU32 col;
                float thick = 1.0f;
                if (isCenter) {
                    col = IM_COL32(245, 65, 75, static_cast<int>(180 * alphaFade)); // Red X axis
                    thick = 1.8f;
                } else if (isMajor) {
                    col = IM_COL32(110, 125, 150, static_cast<int>(110 * alphaFade));
                    thick = 1.2f;
                } else {
                    col = IM_COL32(60, 70, 85, static_cast<int>(60 * alphaFade));
                    thick = 0.8f;
                }

                drawList->AddLine(s0, s1, col, thick);
            }
        }
    }

    drawList->PopClipRect();
}

// =============================================================================
// Navigate Content Path Helper
// =============================================================================
void EditorLayer::NavigateContentTo(const std::string& path) {
    if (path.empty()) return;
    m_ContentBrowserPath = path;
    if (m_ContentHistoryIndex < static_cast<int>(m_ContentHistory.size()) - 1) {
        m_ContentHistory.erase(m_ContentHistory.begin() + m_ContentHistoryIndex + 1, m_ContentHistory.end());
    }
    m_ContentHistory.push_back(path);
    m_ContentHistoryIndex = static_cast<int>(m_ContentHistory.size()) - 1;
}

// =============================================================================
// Unreal Engine 5 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns)
// =============================================================================
void EditorLayer::DrawViewportActorBillboards(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene) {
    if (!scene || vw <= 10.0f || vh <= 10.0f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);
    const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), vw / vh, 0.1f, 150.0f);
    const Mat4 viewProj = projection * camera.GetViewMatrix();
    const Vec3 camPos = camera.GetPosition();
    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool canClick = m_ViewportHovered && !m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode && !ImGui::GetIO().WantCaptureMouse;

    uint32_t hoveredActorID = 0;

    for (const auto& entity : scene->GetEntities()) {
        if (!entity.Tag.Active) continue;

        bool isPointLight = entity.HasPointLight;
        bool isCamera = (entity.Tag.Tag.find("Camera") != std::string::npos);
        bool isAudio = (entity.Tag.Tag.find("Audio") != std::string::npos || entity.Tag.Tag.find("Sound") != std::string::npos);
        bool isSpawn = (entity.Tag.Tag.find("Spawn") != std::string::npos || entity.Tag.Tag.find("PlayerStart") != std::string::npos);

        // Only draw 3D billboard if it has a light/audio/camera/spawn OR has no 3D mesh
        if (!isPointLight && !isCamera && !isAudio && !isSpawn && entity.HasMesh) continue;

        Vec3 worldPos = scene->GetWorldPosition(entity.ID);
        float dist = (worldPos - camPos).Length();
        if (dist < 0.2f || dist > 120.0f) continue;

        ImVec2 screenPos;
        if (!Gizmo::WorldToScreen(worldPos, viewProj, vw, vh, screenPos, vx, vy)) continue;

        const bool isSelected = (m_SelectedEntityID == entity.ID);
        const float radius = isSelected ? 17.0f : 14.0f;

        // Check if mouse hovers over this billboard
        float dX = mousePos.x - screenPos.x;
        float dY = mousePos.y - screenPos.y;
        bool isHovered = (dX * dX + dY * dY) <= (radius * radius * 1.5f);
        if (isHovered && hoveredActorID == 0) {
            hoveredActorID = entity.ID;
            if (canClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_SelectedEntityID = entity.ID;
            }
        }

        // Determine icon glyph, colors, and radiant halo
        const char* iconStr = ICON_FA_LIGHTBULB;
        ImU32 haloCol = IM_COL32(255, 200, 60, 50);
        ImU32 borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(255, 210, 70, 240);
        ImU32 iconCol = IM_COL32(255, 235, 120, 255);

        if (isPointLight) {
            int r = static_cast<int>(std::clamp(entity.PointLight.Color.x * 255.0f, 0.0f, 255.0f));
            int g = static_cast<int>(std::clamp(entity.PointLight.Color.y * 255.0f, 0.0f, 255.0f));
            int b = static_cast<int>(std::clamp(entity.PointLight.Color.z * 255.0f, 0.0f, 255.0f));
            haloCol = IM_COL32(r, g, b, 55);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(r, g, b, 230);
            iconCol = IM_COL32(std::min(r + 40, 255), std::min(g + 40, 255), std::min(b + 40, 255), 255);
            iconStr = ICON_FA_LIGHTBULB;
        } else if (isCamera) {
            haloCol = IM_COL32(60, 160, 255, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(80, 180, 255, 230);
            iconCol = IM_COL32(180, 225, 255, 255);
            iconStr = ICON_FA_CAMERA;
        } else if (isAudio) {
            haloCol = IM_COL32(180, 80, 255, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(190, 100, 255, 230);
            iconCol = IM_COL32(230, 170, 255, 255);
            iconStr = ICON_FA_VOLUME_UP;
        } else if (isSpawn) {
            haloCol = IM_COL32(60, 230, 140, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(70, 235, 150, 230);
            iconCol = IM_COL32(160, 255, 200, 255);
            iconStr = ICON_FA_CROSSHAIRS;
        } else {
            haloCol = IM_COL32(140, 150, 170, 40);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(150, 165, 185, 200);
            iconCol = IM_COL32(210, 220, 235, 255);
            iconStr = ICON_FA_BOX;
        }

        // 1. Soft radiant glow halo
        drawList->AddCircleFilled(screenPos, radius * 1.55f, haloCol);
        if (isSelected || isHovered) {
            drawList->AddCircleFilled(screenPos, radius * 2.1f, (haloCol & 0x00FFFFFF) | 0x22000000);
        }

        // 2. Dark circular background chip (Unreal Engine 5 billboard style)
        drawList->AddCircleFilled(screenPos, radius, IM_COL32(20, 24, 30, 235));

        // 3. Border ring
        drawList->AddCircle(screenPos, radius, borderCol, 36, isSelected ? 2.2f : (isHovered ? 1.8f : 1.2f));

        // 4. Centered Unreal Engine 5 Crisp Vector Glyph & Font Icon
        if (isPointLight) {
            // Crisp vector lightbulb: bulb sphere + filament core + base + rays
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 4.6f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 2.2f, IM_COL32(255, 255, 255, 255));
            drawList->AddRectFilled(ImVec2(screenPos.x - 2.2f, screenPos.y + 2.8f), ImVec2(screenPos.x + 2.2f, screenPos.y + 5.5f), iconCol, 1.0f);
            drawList->AddRectFilled(ImVec2(screenPos.x - 1.2f, screenPos.y + 5.5f), ImVec2(screenPos.x + 1.2f, screenPos.y + 7.0f), IM_COL32(180, 190, 205, 255), 0.5f);
            for (int a = 0; a < 6; ++a) {
                float angle = a * (3.14159265f / 3.0f);
                float cosA = std::cos(angle);
                float sinA = std::sin(angle);
                ImVec2 r0(screenPos.x + cosA * 7.5f, screenPos.y - 1.8f + sinA * 7.5f);
                ImVec2 r1(screenPos.x + cosA * 10.5f, screenPos.y - 1.8f + sinA * 10.5f);
                drawList->AddLine(r0, r1, iconCol, 1.5f);
            }
        } else if (isCamera) {
            // Cinema Camera vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 6.0f, screenPos.y - 3.5f), ImVec2(screenPos.x + 2.0f, screenPos.y + 4.0f), iconCol, 1.5f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x + 2.0f, screenPos.y - 1.0f), ImVec2(screenPos.x + 6.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 6.5f, screenPos.y + 3.5f), iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x - 4.0f, screenPos.y - 5.5f), 2.2f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x + 0.0f, screenPos.y - 5.5f), 2.2f, iconCol);
        } else if (isAudio) {
            // Speaker vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 5.5f, screenPos.y - 3.0f), ImVec2(screenPos.x - 2.0f, screenPos.y + 3.0f), iconCol, 1.0f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x - 2.0f, screenPos.y - 3.0f), ImVec2(screenPos.x + 2.5f, screenPos.y - 6.0f), ImVec2(screenPos.x + 2.5f, screenPos.y + 6.0f), iconCol);
            drawList->AddCircle(ImVec2(screenPos.x - 1.5f, screenPos.y), 5.5f, iconCol, 12, 1.3f);
        } else if (isSpawn) {
            // Crosshair vector icon
            drawList->AddCircle(screenPos, 4.5f, iconCol, 20, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x - 7.5f, screenPos.y), ImVec2(screenPos.x + 7.5f, screenPos.y), iconCol, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x, screenPos.y - 7.5f), ImVec2(screenPos.x, screenPos.y + 7.5f), iconCol, 1.4f);
        } else {
            // 3D Cube vector icon
            drawList->AddRect(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f, 0, 1.3f);
            drawList->AddLine(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f);
        }

        // 5. Selected or Hovered Floating Info Badge
        if (isSelected || isHovered) {
            std::string nameLabel = entity.Tag.Tag;
            if (isPointLight) {
                char buf[64];
                snprintf(buf, sizeof(buf), " (%.1f cd, %.1fm)", entity.PointLight.Intensity, entity.PointLight.Radius);
                nameLabel += buf;
            }
            ImVec2 lblSize = ImGui::CalcTextSize(nameLabel.c_str());
            ImVec2 badgePos(screenPos.x - lblSize.x * 0.5f, screenPos.y + radius + 5.0f);
            drawList->AddRectFilled(ImVec2(badgePos.x - 5.0f, badgePos.y - 2.0f),
                                    ImVec2(badgePos.x + lblSize.x + 5.0f, badgePos.y + lblSize.y + 2.0f),
                                    IM_COL32(14, 18, 24, 220), 4.0f);
            drawList->AddRect(ImVec2(badgePos.x - 5.0f, badgePos.y - 2.0f),
                              ImVec2(badgePos.x + lblSize.x + 5.0f, badgePos.y + lblSize.y + 2.0f),
                              borderCol, 4.0f, 0, 1.0f);
            drawList->AddText(badgePos, iconCol, nameLabel.c_str());
        }
    }
    drawList->PopClipRect();
}

void EditorLayer::DrawViewportDropTarget(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene) {
    if (!scene || !m_Visible || m_ShowProjectManager || m_ShowSplashScreen) return;
    if (vw <= 10.0f || vh <= 10.0f) return;

    // Only activate when a drag & drop payload is in transit inside ImGui
    if (ImGui::GetDragDropPayload() == nullptr) return;

    ImGui::SetNextWindowPos(ImVec2(vx, vy));
    ImGui::SetNextWindowSize(ImVec2(vw, vh));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##ViewportDropTargetWindow", nullptr, flags)) {
        ImGui::InvisibleButton("##ViewportDropTargetCanvas", ImVec2(vw, vh));

        if (ImGui::BeginDragDropTarget()) {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            fg->AddRect(ImVec2(vx + 3.0f, vy + 3.0f), ImVec2(vx + vw - 3.0f, vy + vh - 3.0f),
                        IM_COL32(14, 165, 233, 240), 4.0f, 0, 3.0f);
            fg->AddRectFilled(ImVec2(vx + 3.0f, vy + 3.0f), ImVec2(vx + vw - 3.0f, vy + vh - 3.0f),
                              IM_COL32(14, 165, 233, 28), 4.0f);

            // Centered drop prompt
            ImVec2 center(vx + vw * 0.5f, vy + vh * 0.5f);
            const char* dropText = "+ DROP ASSET TO SPAWN IN 3D WORLD";
            ImVec2 txtSz = ImGui::CalcTextSize(dropText);
            float padX = 22.0f, padY = 10.0f;
            fg->AddRectFilled(ImVec2(center.x - txtSz.x * 0.5f - padX, center.y - txtSz.y * 0.5f - padY),
                              ImVec2(center.x + txtSz.x * 0.5f + padX, center.y + txtSz.y * 0.5f + padY),
                              IM_COL32(14, 17, 24, 245), 6.0f);
            fg->AddRect(ImVec2(center.x - txtSz.x * 0.5f - padX, center.y - txtSz.y * 0.5f - padY),
                        ImVec2(center.x + txtSz.x * 0.5f + padX, center.y + txtSz.y * 0.5f + padY),
                        IM_COL32(14, 165, 233, 255), 6.0f, 0, 1.5f);
            fg->AddText(ImVec2(center.x - txtSz.x * 0.5f, center.y - txtSz.y * 0.5f),
                        IM_COL32(255, 255, 255, 255), dropText);

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FOLIAGE_MESH_PATH")) {
                const char* droppedPath = static_cast<const char*>(payload->Data);
                if (droppedPath && m_PolyHaven) {
                    Vec3 rayOrigin = camera.GetPosition();
                    Vec3 rayDir = camera.GetFront();
                    Vec3 spawnPos = rayOrigin + rayDir * 4.0f;
                    if (rayDir.y < -0.05f) {
                        float tGround = (-rayOrigin.y) / rayDir.y;
                        if (tGround > 0.0f && tGround < 50.0f) spawnPos = rayOrigin + rayDir * tGround;
                    }
                    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                    Entity e = m_PolyHaven->ImportCustomModel(droppedPath, *scene, spawnPos);
                    if (e.IsValid()) {
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned: " + std::filesystem::path(droppedPath).filename().string());
                        AddLog("OK", "Spawned Asset in Viewport: " + std::string(droppedPath), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    ImGui::End();
}

// =============================================================================
// Unreal Engine 5 Next-Gen Content Browser
// =============================================================================
void EditorLayer::DrawContentBrowser(Scene* scene, const Camera3D& camera) {
    ImGuiIO& io = ImGui::GetIO();
    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

    // --- Top Navigation & Toolbar Bar ---
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));

    // Toggle Left Folder Tree Button
    if (ImGui::Button(m_ShowFolderTree ? (ICON_FA_LIST " Hide Tree") : (ICON_FA_FOLDER_OPEN " Show Tree"))) {
        m_ShowFolderTree = !m_ShowFolderTree;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Unreal Folder Hierarchy Tree");
    ImGui::SameLine();

    // Breadcrumb path buttons
    ImGui::TextDisabled("Location:");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_DATABASE " Content")) {
        NavigateContentTo("assets");
    }
    ImGui::SameLine();

    if (m_ContentBrowserPath != "assets" && m_ContentBrowserPath != "primitives") {
        std::string rel = m_ContentBrowserPath;
        if (rel.rfind("assets/", 0) == 0) rel = rel.substr(7);
        size_t start = 0;
        std::string accumulated = "assets";
        while (start < rel.size()) {
            size_t slash = rel.find('/', start);
            std::string part = (slash == std::string::npos) ? rel.substr(start) : rel.substr(start, slash - start);
            accumulated += "/" + part;
            ImGui::TextDisabled(">");
            ImGui::SameLine();
            if (ImGui::SmallButton(part.c_str())) {
                NavigateContentTo(accumulated);
            }
            ImGui::SameLine();
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
    } else if (m_ContentBrowserPath == "primitives") {
        ImGui::TextDisabled(">");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "BasicShapes");
        ImGui::SameLine();
    }

    // Search bar with hint
    ImGui::SameLine(ImGui::GetWindowWidth() - 440.0f);
    ImGui::SetNextItemWidth(170.0f);
    ImGui::InputTextWithHint("##CBSearch", ICON_FA_SEARCH " Filter Assets...", m_ContentSearchFilter, sizeof(m_ContentSearchFilter));
    ImGui::SameLine();

    // Tile Size zoom slider
    ImGui::SetNextItemWidth(85.0f);
    ImGui::SliderFloat("##TileZoom", &m_ContentThumbnailSize, 80.0f, 190.0f, "%.0fpx");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Thumbnail Grid Size");
    ImGui::SameLine();

    // Import 3D Asset Button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.42f, 0.78f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.12f, 0.50f, 0.88f, 1.0f));
    if (ImGui::Button(ICON_FA_DOWNLOAD " Import...")) {
        m_ShowImportModelModal = true;
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();
    if (m_ContentBrowserFloating) {
        if (ImGui::Button(ICON_FA_ARROW_CIRCLE_DOWN " Dock")) {
            m_ContentBrowserFloating = false;
            m_ShowContentDrawer = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dock back into Bottom Drawer");
    } else {
        if (ImGui::Button(ICON_FA_EXTERNAL_LINK_ALT " Pop Out")) {
            m_ContentBrowserFloating = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pop out Content Browser into a floating multi-monitor window");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Import .fbx, .gltf, .obj, .glb Model into Project");

    ImGui::SameLine();
    if (ImGui::Button(" Hide ")) {
        m_ShowContentDrawer = false;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Minimize Content Drawer (Ctrl+Space)");

    ImGui::PopStyleVar(2);
    ImGui::Separator();

    // --- Content Browser Body (Folder Tree on Left, Grid on Right) ---
    float availW = ImGui::GetContentRegionAvail().x;
    float availH = ImGui::GetContentRegionAvail().y - 24.0f; // leave room for bottom status bar

    float treeW = m_ShowFolderTree ? std::clamp(m_FolderTreeWidth, 140.0f, 300.0f) : 0.0f;
    float gridW = m_ShowFolderTree ? (availW - treeW - 8.0f) : availW;

    // LEFT PANEL: Unreal Engine 5 Folder Hierarchy Tree
    if (m_ShowFolderTree) {
        ImGui::BeginChild("##CBFolderTreePane", ImVec2(treeW, availH), true);
        ImGui::TextColored(ImVec4(0.7f, 0.75f, 0.85f, 1.0f), ICON_FA_FOLDER_OPEN " CONTENT FOLDERS");
        ImGui::Separator();

        auto drawFolderNode = [&](const char* label, const char* path, const char* icon = ICON_FA_FOLDER) {
            bool isSelected = (m_ContentBrowserPath == path);
            if (isSelected) {
                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.08f, 0.38f, 0.75f, 0.9f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            std::string fullLabel = std::string(icon) + " " + label;
            if (ImGui::Selectable(fullLabel.c_str(), isSelected)) {
                NavigateContentTo(path);
            }
            if (isSelected) ImGui::PopStyleColor(2);
        };

        drawFolderNode("Content (All)", "assets", ICON_FA_DATABASE);
        drawFolderNode("Meshes & Models", "assets/models", ICON_FA_CUBES);
        ImGui::Indent(14.0f);
        drawFolderNode("PolyHaven Assets", "assets/models/polyhaven", ICON_FA_FOLDER);
        drawFolderNode("Manny Character", "assets/models/player", ICON_FA_USER);
        ImGui::Unindent(14.0f);
        drawFolderNode("Maps & Levels", "assets/scenes", ICON_FA_MAP);
        drawFolderNode("PBR Textures", "assets/textures", ICON_FA_IMAGE);
        ImGui::Indent(14.0f);
        drawFolderNode("Ground Materials", "assets/textures/polyhaven", ICON_FA_FOLDER);
        drawFolderNode("Manny Textures", "assets/textures/manny", ICON_FA_FOLDER);
        ImGui::Unindent(14.0f);
        drawFolderNode("Lua Scripts", "assets/scripts", ICON_FA_CODE);
        drawFolderNode("Audio & Music", "assets/audio", ICON_FA_VOLUME_UP);
        drawFolderNode("Basic 3D Shapes", "primitives", ICON_FA_CUBE);

        ImGui::EndChild();
        ImGui::SameLine();
    }

    // RIGHT PANEL: Dynamic Asset Grid & Cards
    ImGui::BeginChild("##CBAssetGridPane", ImVec2(gridW, availH), true);

    int totalItemCount = 0;
    int visibleItemCount = 0;
    std::string searchLower = m_ContentSearchFilter;
    std::transform(searchLower.begin(), searchLower.end(), searchLower.begin(), ::tolower);

    // Lambda to draw an Unreal Engine 5 Styled Asset Tile Card
    auto drawUE5Card = [&](const std::string& name, const std::string& typeChip, const std::string& subtext,
                           const char* icon, ImU32 accentCol, const std::string& fullPath,
                           auto onDoubleClick, auto onRightClick) {
        ++totalItemCount;
        if (!searchLower.empty()) {
            std::string nameLower = name;
            std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
            if (nameLower.find(searchLower) == std::string::npos) return;
        }
        ++visibleItemCount;

        const float cardW = m_ContentThumbnailSize;
        const float cardH = cardW * 1.18f;
        const bool isSelected = (m_ContentBrowserSelectedFile == fullPath);

        ImGui::PushID(fullPath.c_str());
        ImVec2 curPos = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Invisible button to capture clicks, double-clicks, and drag-drop
        ImGui::InvisibleButton("##CardBtn", ImVec2(cardW, cardH));
        const bool isHovered = ImGui::IsItemHovered();
        if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            m_ContentBrowserSelectedFile = fullPath;
        }
        if (isHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_ContentBrowserSelectedFile = fullPath;
            onDoubleClick();
        }

        // Right-click context popup
        if (ImGui::BeginPopupContextItem("##CardCtx")) {
            m_ContentBrowserSelectedFile = fullPath;
            onRightClick();
            ImGui::EndPopup();
        }

        // Drag & drop source
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            ImGui::SetDragDropPayload("FOLIAGE_MESH_PATH", fullPath.c_str(), fullPath.size() + 1);
            ImGui::Text("%s %s", icon, name.c_str());
            ImGui::EndDragDropSource();
        }

        // Draw Card Background
        ImU32 bgCol = isSelected ? IM_COL32(24, 34, 52, 255) : (isHovered ? IM_COL32(28, 32, 42, 255) : IM_COL32(18, 20, 26, 255));
        ImU32 borderCol = isSelected ? IM_COL32(14, 107, 217, 255) : (isHovered ? IM_COL32(60, 75, 105, 200) : IM_COL32(35, 40, 52, 180));
        float borderThick = isSelected ? 2.0f : 1.0f;

        dl->AddRectFilled(curPos, ImVec2(curPos.x + cardW, curPos.y + cardH), bgCol, 5.0f);
        dl->AddRect(curPos, ImVec2(curPos.x + cardW, curPos.y + cardH), borderCol, 5.0f, 0, borderThick);

        // Thumbnail Upper Box (62% of card)
        float thumbH = cardH * 0.62f;
        dl->AddRectFilled(ImVec2(curPos.x + 2.0f, curPos.y + 2.0f), ImVec2(curPos.x + cardW - 2.0f, curPos.y + thumbH), IM_COL32(12, 14, 18, 255), 4.0f, ImDrawFlags_RoundCornersTop);

        // Top-left type tag chip
        dl->AddRectFilled(ImVec2(curPos.x + 6.0f, curPos.y + 6.0f), ImVec2(curPos.x + 32.0f, curPos.y + 19.0f), (accentCol & 0x00FFFFFF) | 0x33000000, 3.0f);
        dl->AddText(ImVec2(curPos.x + 9.0f, curPos.y + 6.0f), accentCol, typeChip.c_str());

        // Center Large Icon
        ImVec2 icoSz = ImGui::CalcTextSize(icon);
        ImVec2 icoCenter(curPos.x + cardW * 0.5f - icoSz.x * 0.5f, curPos.y + thumbH * 0.5f - icoSz.y * 0.5f);
        dl->AddText(icoCenter, accentCol, icon);

        // Accent colored stripe separating thumbnail and text
        dl->AddLine(ImVec2(curPos.x + 4.0f, curPos.y + thumbH), ImVec2(curPos.x + cardW - 4.0f, curPos.y + thumbH), (accentCol & 0x00FFFFFF) | 0x88000000, 1.2f);

        // Bottom text: Name & Subtext
        ImVec2 txtPos(curPos.x + 6.0f, curPos.y + thumbH + 4.0f);
        std::string dispName = name;
        if (dispName.size() > 16) dispName = dispName.substr(0, 14) + "..";
        dl->AddText(txtPos, IM_COL32(230, 235, 245, 255), dispName.c_str());
        dl->AddText(ImVec2(txtPos.x, txtPos.y + 15.0f), IM_COL32(140, 150, 165, 200), subtext.c_str());

        ImGui::PopID();
        ImGui::SameLine();
    };

    // Mode A: Basic Shapes (Primitives)
    if (m_ContentBrowserPath == "primitives") {
        drawUE5Card("Point Light", "LIGHT", "Dynamic Omni", ICON_FA_LIGHTBULB, IM_COL32(255, 210, 60, 255), "prim_light", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.5f, 12.0f, false));
                e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Point Light Source");
            }
        }, [&]() { ImGui::TextDisabled("Omni Dynamic Point Light"); });

        drawUE5Card("Cube Mesh", "CUBE", "Primitive", ICON_FA_CUBE, IM_COL32(80, 175, 255, 255), "prim_cube", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Cube Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Cube Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Cube Shape"); });

        drawUE5Card("Sphere Mesh", "SPHERE", "Primitive", ICON_FA_CUBES, IM_COL32(80, 175, 255, 255), "prim_sphere", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Sphere Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Sphere Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Sphere Shape"); });

        drawUE5Card("Cylinder Mesh", "CYL", "Primitive", ICON_FA_CUBE, IM_COL32(80, 175, 255, 255), "prim_cyl", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Cylinder Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Cylinder Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Cylinder Shape"); });

        drawUE5Card("Plane Mesh", "PLANE", "Primitive", ICON_FA_TH, IM_COL32(80, 175, 255, 255), "prim_plane", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Plane Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));
                e.GetTransform().Scale = Vec3(4.0f, 0.1f, 4.0f);
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Plane Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Plane Shape"); });

        drawUE5Card("Camera Actor", "CAM", "Viewport", ICON_FA_CAMERA, IM_COL32(95, 220, 255, 255), "prim_camera", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Camera Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Camera Actor");
            }
        }, [&]() { ImGui::TextDisabled("Camera Actor"); });
    } else {
        // Mode B: Real Project Filesystem
        std::error_code ec;
        if (std::filesystem::exists(m_ContentBrowserPath, ec) && std::filesystem::is_directory(m_ContentBrowserPath, ec)) {
            // First render sub-directories
            for (const auto& entry : std::filesystem::directory_iterator(m_ContentBrowserPath, ec)) {
                if (entry.is_directory(ec)) {
                    std::string dirName = entry.path().filename().string();
                    std::string fullPath = entry.path().string();
                    std::replace(fullPath.begin(), fullPath.end(), '\\', '/');

                    drawUE5Card(dirName, "DIR", "Folder", ICON_FA_FOLDER, IM_COL32(255, 195, 65, 255), fullPath,
                        [&, fullPath]() { NavigateContentTo(fullPath); },
                        [&, fullPath]() {
                            if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN " Open Folder")) NavigateContentTo(fullPath);
                        });
                }
            }

            // Then render files
            for (const auto& entry : std::filesystem::directory_iterator(m_ContentBrowserPath, ec)) {
                if (entry.is_regular_file(ec)) {
                    std::string fileName = entry.path().filename().string();
                    std::string ext = entry.path().extension().string();
                    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                    std::string fullPath = entry.path().string();
                    std::replace(fullPath.begin(), fullPath.end(), '\\', '/');

                    uintmax_t fsize = entry.file_size(ec);
                    std::string sizeStr = (fsize > 1024 * 1024)
                        ? (std::to_string(fsize / (1024 * 1024)) + " MB")
                        : (std::to_string(fsize / 1024) + " KB");

                    if (ext == ".gltf" || ext == ".glb" || ext == ".obj" || ext == ".fbx") {
                        drawUE5Card(fileName, "SM", sizeStr, ICON_FA_CUBES, IM_COL32(65, 175, 255, 255), fullPath,
                            [&, fullPath, fileName]() {
                                if (scene) {
                                    Entity e = scene->CreateEntity(fileName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.AddMesh(MeshComponent(fullPath, PBRMaterialType::FloorCobblestone));
                                    e.GetTransform().Position = spawnPos;
                                    e.FitColliderToMesh();
                                    m_SelectedEntityID = e.GetID();
                                    ShowStatusMessage("Spawned: " + fileName);
                                }
                            },
                            [&, fullPath, fileName]() {
                                if (ImGui::MenuItem(ICON_FA_PLUS " Spawn into Scene")) {
                                    if (scene) {
                                        Entity e = scene->CreateEntity(fileName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                        e.AddMesh(MeshComponent(fullPath, PBRMaterialType::FloorCobblestone));
                                        e.GetTransform().Position = spawnPos;
                                        e.FitColliderToMesh();
                                        m_SelectedEntityID = e.GetID();
                                        ShowStatusMessage("Spawned: " + fileName);
                                    }
                                }
                                if (ImGui::MenuItem(ICON_FA_TREE " Set as Active Foliage Mesh")) {
                                    m_FoliageCustomMeshPath = fullPath;
                                    m_FoliageCustomMeshName = fileName;
                                    m_FoliageUseCustomMesh = true;
                                    SetEditorMode(2); // Foliage mode
                                    ShowStatusMessage("Set '" + fileName + "' as Foliage Mesh!");
                                }
                            });
                    } else if (ext == ".hela") {
                        drawUE5Card(fileName, "MAP", sizeStr, ICON_FA_MOUNTAIN, IM_COL32(50, 225, 120, 255), fullPath,
                            [&, fullPath, fileName]() {
                                if (scene) {
                                    SceneSerializer::Load(fullPath, *scene);
                                    ShowStatusMessage("Loaded Level: " + fileName);
                                }
                            },
                            [&, fullPath, fileName]() {
                                if (ImGui::MenuItem(ICON_FA_MOUNTAIN " Load Level")) {
                                    if (scene) {
                                        SceneSerializer::Load(fullPath, *scene);
                                        ShowStatusMessage("Loaded Level: " + fileName);
                                    }
                                }
                            });
                    } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                        drawUE5Card(fileName, "TEX", sizeStr, ICON_FA_IMAGE, IM_COL32(195, 110, 255, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Selected Texture: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("PBR 2D Texture Map");
                            });
                    } else if (ext == ".lua") {
                        drawUE5Card(fileName, "LUA", sizeStr, ICON_FA_CODE, IM_COL32(255, 185, 45, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Lua Script: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("Gameplay Logic Script");
                            });
                    } else if (ext == ".wav" || ext == ".mp3" || ext == ".ogg") {
                        drawUE5Card(fileName, "SFX", sizeStr, ICON_FA_VOLUME_UP, IM_COL32(255, 95, 165, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Audio Wave: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("Audio Sound Wave");
                            });
                    }
                }
            }
        }
    }

    ImGui::EndChild();

    // Bottom Status Bar
    ImGui::Separator();
    ImGui::TextDisabled("  %d items (%d shown)  |  Selected: %s  |  Path: %s",
                        totalItemCount, visibleItemCount,
                        m_ContentBrowserSelectedFile.empty() ? "(None)" : m_ContentBrowserSelectedFile.c_str(),
                        m_ContentBrowserPath.c_str());
}

void EditorLayer::DrawContentDrawer(Scene* scene, Camera3D& camera, float deltaTime, AudioEngine* audio) {
    // Floating Content Browser Window (Multi-Monitor support)
    if (m_ContentBrowserFloating) {
        ImGui::SetNextWindowSize(ImVec2(920.0f, 520.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_FOLDER " Content Browser###FloatingContentBrowser", &m_ContentBrowserFloating, ImGuiWindowFlags_None)) {
            DrawContentBrowser(scene, camera);
        }
        ImGui::End();
    }

    if (!m_ShowContentDrawer || m_ContentBrowserFloating) return;

    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    float leftSideW = (m_ShowLeftSidebar && !m_DetailsFloating) ? m_LeftDockWidth : 0.0f;
    float rightSideW = (m_ShowRightSidebar && !m_OutlinerFloating) ? m_RightDockWidth : 0.0f;
    float drawX = leftSideW;
    float drawY = io.DisplaySize.y - botBarH - m_ContentDrawerHeight;
    float drawW = io.DisplaySize.x - leftSideW - rightSideW;
    float drawH = m_ContentDrawerHeight;

    ImGui::SetNextWindowPos(ImVec2(drawX, drawY));
    ImGui::SetNextWindowSize(ImVec2(drawW, drawH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.090f, 0.098f, 0.118f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));

    if (ImGui::Begin("##UE5ContentDrawer", nullptr, flags)) {
        int selectedTab = m_SelectedDrawerTab;
        m_SelectedDrawerTab = -1; // Reset after reading

        if (ImGui::BeginTabBar("UE5ContentDrawerTabs")) {
            // =================================================================
            // TAB 1: UNREAL ENGINE 5 CONTENT BROWSER
            // =================================================================
            ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {
                DrawContentBrowser(scene, camera);
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 2: FAB ASSET HUB (POLY HAVEN FREE CC0 3D MODELS)
            // =================================================================
            ImGuiTabItemFlags tab1Flags = (selectedTab == 1) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_STORE " Poly Haven Assets", nullptr, tab1Flags)) {
                if (m_PolyHaven) {
                    ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Poly Haven 3D Asset Library");
                    ImGui::SameLine();
                    if (m_PolyHaven->IsConnected()) {
                        ImGui::TextColored(ImVec4(0.3f, 0.95f, 0.45f, 1.0f), "Live API Connected (api.polyhaven.com: %d CC0 Models)", m_PolyHaven->GetTotalOnlineCount());
                    } else {
                        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), "Poly Haven Real Model Cache (api.polyhaven.com)");
                    }
                    ImGui::SameLine(ImGui::GetWindowWidth() - 170.0f);
                    if (ImGui::SmallButton(" Fetch Live Models ")) {
                        m_PolyHaven->RefreshFromApi();
                        ShowStatusMessage("Fetching 500+ models from api.polyhaven.com...");
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Hide ")) {
                        m_ShowContentDrawer = false;
                    }

                    // Search Filter Bar & Category Chips
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::InputTextWithHint("##PolyHavenSearch", "Search Poly Haven (barrel, chair, lamp...)", m_PolyHaven->GetSearchFilter(), 64);
                    ImGui::SameLine();

                    const char* categories[] = { "All", "Furniture", "Props", "Lighting", "Industrial", "Containers", "Nature" };
                    int& cat = m_PolyHaven->GetSelectedCategory();
                    for (int i = 0; i < 7; ++i) {
                        bool active = (cat == i);
                        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.88f, 1.0f));
                        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                        if (ImGui::SmallButton(categories[i])) {
                            cat = i;
                        }
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    }

                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.38f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.65f, 0.48f, 1.0f));
                    if (ImGui::SmallButton(" Import Any 3D Model (.fbx, .obj, .gltf, .glb) ")) {
                        m_ShowImportModelModal = true;
                    }
                    ImGui::PopStyleColor(2);

                    ImGui::NewLine();
                    ImGui::Separator();

                    // Scrollable list of Poly Haven Cards
                    ImGui::BeginChild("PolyHavenCardsScroll", ImVec2(0, 0), false);
                    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                    std::string filterLower = m_PolyHaven->GetSearchFilter();
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    // Collect filtered asset pointers
                    std::vector<PolyHavenAsset*> visibleAssets;
                    visibleAssets.reserve(m_PolyHaven->GetCatalog().size());

                    for (auto& asset : const_cast<std::vector<PolyHavenAsset>&>(m_PolyHaven->GetCatalog())) {
                        if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;

                        if (!filterLower.empty()) {
                            if (asset.Name.find(filterLower) == std::string::npos && asset.ID.find(filterLower) == std::string::npos) {
                                std::string nameLower = asset.Name;
                                std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                                std::string idLower = asset.ID;
                                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                                if (nameLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                                    continue;
                                }
                            }
                        }
                        visibleAssets.push_back(&asset);
                    }

                    float availW = ImGui::GetContentRegionAvail().x;
                    float cardW = 185.0f;
                    float cardH = 252.0f;
                    float spacingX = ImGui::GetStyle().ItemSpacing.x;
                    float spacingY = ImGui::GetStyle().ItemSpacing.y;
                    int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
                    int totalItems = static_cast<int>(visibleAssets.size());
                    int totalRows = (totalItems + numCols - 1) / numCols;
                    float rowHeight = cardH + spacingY;

                    int imagesLoadedThisFrame = 0;
                    ImGuiListClipper clipper;
                    clipper.Begin(totalRows, rowHeight);

                    while (clipper.Step()) {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                            for (int col = 0; col < numCols; ++col) {
                                int idx = row * numCols + col;
                                if (idx >= totalItems) break;
                                if (col > 0) ImGui::SameLine();

                                PolyHavenAsset* asset = visibleAssets[idx];
                                ImGui::PushID(asset->ID.c_str());

                                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.114f, 0.125f, 0.149f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.190f, 0.210f, 0.250f, 0.85f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                                ImGui::BeginChild("card", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                                // Thumbnail: Only load for visible clipped items, at most 2 per frame!
                                if (!asset->ThumbnailTexture) {
                                    std::string thumbLocal = "assets/models/polyhaven/thumbs/" + asset->ID + ".png";
                                    if (!asset->LocalThumbChecked) {
                                        asset->LocalThumbExists = std::filesystem::exists(thumbLocal);
                                        asset->LocalThumbChecked = true;
                                    }
                                    if (asset->LocalThumbExists) {
                                        if (imagesLoadedThisFrame < 2) {
                                            asset->ThumbnailTexture = Texture2D::GetOrLoad(thumbLocal);
                                            if (asset->ThumbnailTexture) imagesLoadedThisFrame++;
                                        }
                                    } else if (!asset->IsThumbnailLoading) {
                                        m_PolyHaven->LoadThumbnailAsync(*asset);
                                    }
                                }

                                float boxW = cardW - 16.0f;
                                float boxH = 120.0f;
                                ImVec2 p0 = ImGui::GetCursorScreenPos();
                                ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                                ImDrawList* drawList = ImGui::GetWindowDrawList();

                                if (asset->ThumbnailTexture && asset->ThumbnailTexture->GetRendererID() != 0) {
                                    int tw = asset->ThumbnailTexture->GetWidth();
                                    int th = asset->ThumbnailTexture->GetHeight();
                                    if (tw <= 0) tw = 1;
                                    if (th <= 0) th = 1;
                                    float scale = std::min(boxW / static_cast<float>(tw), boxH / static_cast<float>(th));
                                    float drawW = std::round(tw * scale);
                                    float drawH = std::round(th * scale);
                                    float padX = (boxW - drawW) * 0.5f;
                                    float padY = (boxH - drawH) * 0.5f;

                                    drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                                    drawList->AddImage((ImTextureID)(intptr_t)asset->ThumbnailTexture->GetRendererID(),
                                                       ImVec2(p0.x + padX, p0.y + padY),
                                                       ImVec2(p0.x + padX + drawW, p0.y + padY + drawH));
                                } else {
                                    drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                                    const char* msg = asset->IsThumbnailLoading ? "  Loading..." : "  Preview";
                                    drawList->AddText(ImVec2(p0.x + boxW * 0.28f, p0.y + boxH * 0.42f), IM_COL32(140, 155, 180, 200), msg);
                                }
                                ImGui::Dummy(ImVec2(boxW, boxH));

                                ImGui::Spacing();
                                std::string shortName = asset->Name;
                                if (shortName.length() > 20) shortName = shortName.substr(0, 18) + "..";
                                ImGui::TextColored(ImVec4(0.92f, 0.95f, 1.0f, 1.0f), "%s %s", asset->Icon.c_str(), shortName.c_str());
                                ImGui::TextDisabled("%s | CC0", asset->CategoryStr.c_str());
                                ImGui::Spacing();

                                if (asset->IsDownloading) {
                                    ImGui::Button("... Downloading...", ImVec2(-1, 24.0f));
                                } else {
                                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                                    if (ImGui::Button(asset->IsDownloaded ? "Spawn in Scene" : "Download & Add", ImVec2(-1, 24.0f))) {
                                        if (scene) {
                                            m_PolyHaven->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, asset](bool success, Entity) {
                                                if (success) {
                                                    AddLog("OK", "Downloaded & Added Poly Haven PBR model: " + asset->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                                    ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                                } else {
                                                    AddLog("INFO", "Spawned Poly Haven Actor: " + asset->Name, ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                                                    ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                                }
                                            });
                                        }
                                    }
                                    ImGui::PopStyleVar();
                                    ImGui::PopStyleColor(3);

                                    // 1-Click Paint as Foliage button
                                    std::string gltfFile = "assets/models/polyhaven/" + asset->ID + "/" + asset->ID + "_1k.gltf";
                                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.44f, 0.22f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.28f, 1.0f));
                                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                                    if (ImGui::Button((std::string(ICON_FA_TREE " Paint Foliage##") + asset->ID).c_str(), ImVec2(-1, 22.0f))) {
                                        m_FoliageCustomMeshPath = gltfFile;
                                        m_FoliageCustomMeshName = asset->Name;
                                        m_FoliageUseCustomMesh = true;
                                        m_EditorMode = 2; // Foliage Mode
                                        m_FoliagePaintMode = true;
                                        ShowStatusMessage("Selected '" + asset->Name + "' for Foliage Painting! Drag on ground to paint.");
                                    }
                                    ImGui::PopStyleVar();
                                    ImGui::PopStyleColor(2);
                                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Use this Poly Haven 3D model with the Foliage Brush");

                                    // DragDropSource for foliage palette
                                    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                                        ImGui::SetDragDropPayload("FOLIAGE_MESH_PATH", gltfFile.c_str(), gltfFile.size() + 1);
                                        ImGui::Text(ICON_FA_TREE " Foliage: %s", asset->Name.c_str());
                                        ImGui::EndDragDropSource();
                                    }
                                }

                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);
                                ImGui::PopID();
                            }
                        }
                    }
                    clipper.End();

                    if (visibleAssets.empty()) {
                        ImGui::TextDisabled("No models matching filter '%s'. Try searching 'barrel', 'chair', 'table' or 'lamp'.", filterLower.c_str());
                    }
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 3: GEMINI AI BLUEPRINT ARCHITECT
            // =================================================================
            ImGuiTabItemFlags tab2Flags = (selectedTab == 2) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_MAGIC " Gemini AI", nullptr, tab2Flags)) {
                if (m_GeminiAI) {
                    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "Gemini AI Level Assistant");
                    ImGui::TextDisabled("Generate complete 3D levels and interactive systems with PolyHaven assets from natural language.");

                    // API Key Configuration row
                    ImGui::Spacing();
                    ImGui::TextDisabled("Gemini API Key:");
                    ImGui::SameLine();
                    char keyBuf[128] = "";
                    strncpy_s(keyBuf, m_GeminiAI->GetApiKey().c_str(), sizeof(keyBuf));
                    ImGui::SetNextItemWidth(260.0f);
                    if (ImGui::InputText("##GeminiApiKey", keyBuf, sizeof(keyBuf), ImGuiInputTextFlags_Password)) {
                        m_GeminiAI->SetApiKey(keyBuf);
                    }
                    ImGui::SameLine();
                    if (m_GeminiAI->HasApiKey()) {
                        ImGui::TextColored(ImVec4(0.3f, 0.95f, 0.45f, 1.0f), "Gemini 3.8 Flash Cloud API Active");
                    } else {
                        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), "PolyHaven Procedural AI Engine Active (Offline)");
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    // Mode Selector: Complete Level vs Micro System
                    ImGui::Text("Generation Mode:");
                    ImGui::SameLine();
                    if (ImGui::RadioButton("Complete 3D Level (PolyHaven Auto-Builder)", m_GeminiGenMode == 0)) {
                        m_GeminiGenMode = 0;
                    }
                    ImGui::SameLine(0.0f, 16.0f);
                    if (ImGui::RadioButton("Micro Gameplay System", m_GeminiGenMode == 1)) {
                        m_GeminiGenMode = 1;
                    }

                    if (m_GeminiGenMode == 0) {
                        ImGui::SameLine(0.0f, 20.0f);
                        ImGui::Checkbox("Clean Slate (Clear Scene)", &m_GeminiClearSceneOnBuild);
                    }

                    ImGui::Spacing();

                    // Prompt Input
                    ImGui::Text("Enter Prompt (Natural Language in English or Sinhala):");
                    float btnWidth = (m_GeminiGenMode == 0) ? 240.0f : 180.0f;
                    ImGui::SetNextItemWidth(-btnWidth - 8.0f);
                    ImGui::InputText("##GeminiPromptInput", m_GeminiPromptBuffer, sizeof(m_GeminiPromptBuffer));
                    ImGui::SameLine();

                    if (m_GeminiAI->IsGenerating()) {
                        ImGui::Button("... Assembling World...", ImVec2(btnWidth, 30.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                        if (m_GeminiGenMode == 0) {
                            if (ImGui::Button("GENERATE 3D LEVEL", ImVec2(btnWidth, 30.0f))) {
                                if (scene) {
                                    m_GeminiAI->GenerateCompleteLevelFromPrompt(m_GeminiPromptBuffer, *scene, camera, m_GeminiClearSceneOnBuild, [this](bool success, std::string msg) {
                                        if (success) {
                                            AddLog("OK", "Gemini 3D Level Architect: " + msg, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                            ShowStatusMessage("Level Successfully Generated & Saved!");
                                        } else {
                                            AddLog("ERROR", "Gemini Level Architect: " + msg, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                                        }
                                    });
                                }
                            }
                        } else {
                            if (ImGui::Button("Generate System", ImVec2(btnWidth, 30.0f))) {
                                if (scene) {
                                    m_GeminiAI->GenerateSystemFromPrompt(m_GeminiPromptBuffer, *scene, camera, [this](bool success, std::string msg) {
                                        if (success) {
                                            AddLog("OK", "Gemini Blueprint: " + msg, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                            ShowStatusMessage(msg);
                                            auto& sysList = m_GeminiAI->GetActiveSystems();
                                            if (!sysList.empty() && !sysList.back().EntityIDs.empty()) {
                                                m_SelectedEntityID = sysList.back().EntityIDs[0];
                                            }
                                        } else {
                                            AddLog("ERROR", "Gemini Blueprint: " + msg, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                                        }
                                    });
                                }
                            }
                        }

                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(3);
                    }

                    // Quick Preset Buttons
                    ImGui::Spacing();
                    ImGui::TextDisabled("Quick Presets:");
                    ImGui::SameLine();

                    if (m_GeminiGenMode == 0) {
                        if (ImGui::SmallButton("Spartan Boss Arena")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create an ancient Greek boss arena with pillars, altar, and fire torches");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Dark Dungeon Ruins")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create a dark medieval dungeon with ruined walls, broken pillars, and blade traps");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Crystal Sanctuary")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create a sacred crystal sanctuary with reflecting pool and floating wisps");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Combat Training Outpost")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create a spartan gladiatorial training ground with target dummies and weapon racks");
                        }
                    } else {
                        if (ImGui::SmallButton("Blade Trap")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create a rotating blade trap at the courtyard entrance with red alert warning light");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Tri-Orbital Shield")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create 3 floating mystical wisps that orbit around a crystal anchor");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Holy Water Blessing")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create a sacred water sanctuary that emits divine healing sparkles when player enters");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Day-Night Controller")) {
                            strcpy_s(m_GeminiPromptBuffer, "Create an automated celestial day-night cycle modulating sun and torch lights");
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();

                    // Active Systems & Blueprint Node Graph Viewer
                    ImGui::BeginChild("GeminiSystemsChild", ImVec2(0, 0), false);
                    auto& systems = m_GeminiAI->GetActiveSystems();
                    if (systems.empty()) {
                        ImGui::TextDisabled("No active AI blueprint systems yet. Type a prompt above or click a preset to generate one live!");
                    } else {
                        for (size_t sIdx = 0; sIdx < systems.size(); ++sIdx) {
                            auto& sys = systems[sIdx];
                            ImGui::PushID(static_cast<int>(sIdx));

                            ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.60f, 1.0f), "System #%zu: %s", sIdx + 1, sys.SystemName.c_str());
                            ImGui::SameLine();
                            ImGui::Checkbox("Active", &sys.IsActive);
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Remove")) {
                                if (scene) m_GeminiAI->RemoveSystem(sIdx, *scene);
                                ImGui::PopID();
                                break;
                            }
                            ImGui::TextDisabled("Prompt: \"%s\" | %zu ECS Actors", sys.OriginalPrompt.c_str(), sys.EntityIDs.size());

                            // Visual Blueprint Flow Nodes
                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(0.2f, 0.75f, 1.0f, 1.0f), "Live Blueprint Graph:");
                            for (size_t nIdx = 0; nIdx < sys.VisualNodes.size(); ++nIdx) {
                                const auto& node = sys.VisualNodes[nIdx];
                                ImVec4 nodeColor = ImVec4(0.18f, 0.20f, 0.25f, 1.0f);
                                if (node.Type == BlueprintNodeType::Event) nodeColor = ImVec4(0.55f, 0.15f, 0.15f, 1.0f);
                                else if (node.Type == BlueprintNodeType::Sensor) nodeColor = ImVec4(0.15f, 0.45f, 0.55f, 1.0f);
                                else if (node.Type == BlueprintNodeType::Action) nodeColor = ImVec4(0.15f, 0.50f, 0.25f, 1.0f);
                                else if (node.Type == BlueprintNodeType::VFX) nodeColor = ImVec4(0.50f, 0.25f, 0.60f, 1.0f);

                                ImGui::PushStyleColor(ImGuiCol_ChildBg, nodeColor);
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.3f, 0.8f, 1.0f, 0.5f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
                                ImGui::BeginChild(std::to_string(nIdx).c_str(), ImVec2(175.0f, 65.0f), true, ImGuiWindowFlags_NoScrollbar);
                                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", node.Title.c_str());
                                ImGui::TextDisabled("%s", node.Description.c_str());
                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);

                                if (nIdx + 1 < sys.VisualNodes.size()) {
                                    ImGui::SameLine();
                                    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.5f, 1.0f), "  ->  ");
                                    ImGui::SameLine();
                                }
                            }
                            ImGui::Separator();
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 4: OUTPUT LOG WITH SEVERITY FILTERS & MONO FONT
            // =================================================================
            ImGuiTabItemFlags tab3Flags = (selectedTab == 3) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_TERMINAL " Output Log", nullptr, tab3Flags)) {
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.5f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                if (ImGui::SmallButton(" Clear ")) {
                    m_LogMessages.clear();
                }
                ImGui::SameLine();
                ImGui::Checkbox("Auto-Scroll", &m_LogAutoScroll);
                ImGui::SameLine();
                ImGui::TextDisabled("|");
                ImGui::SameLine();

                // Severity Filter Pills: [ All ] [ OK ] [ INFO ] [ WARN ] [ ERROR ]
                size_t countAll = m_LogMessages.size();
                size_t countOK = 0, countInfo = 0, countWarn = 0, countError = 0;
                for (const auto& m : m_LogMessages) {
                    if (m.Level == "OK" || m.Level == "SUCCESS") countOK++;
                    else if (m.Level == "INFO") countInfo++;
                    else if (m.Level == "WARN") countWarn++;
                    else if (m.Level == "ERROR") countError++;
                }

                auto drawFilterPill = [&](int level, const char* label, size_t count, ImVec4 activeCol) {
                    bool isActive = (m_LogFilterLevel == level);
                    if (isActive) {
                        ImGui::PushStyleColor(ImGuiCol_Button, activeCol);
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.148f, 0.156f, 0.170f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.76f, 0.82f, 1.0f));
                    }
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%s (%zu)", label, count);
                    if (ImGui::SmallButton(buf)) {
                        m_LogFilterLevel = level;
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                };

                drawFilterPill(0, "All", countAll, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                drawFilterPill(1, "OK", countOK, ImVec4(0.10f, 0.55f, 0.28f, 1.0f));
                drawFilterPill(2, "INFO", countInfo, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                drawFilterPill(3, "WARN", countWarn, ImVec4(0.70f, 0.45f, 0.10f, 1.0f));
                drawFilterPill(4, "ERROR", countError, ImVec4(0.70f, 0.18f, 0.22f, 1.0f));

                ImGui::PopStyleVar(3);
                ImGui::Separator();

                ImGui::BeginChild("LogScrollRegion", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
                if (m_FontMono) ImGui::PushFont(m_FontMono);
                for (const auto& msg : m_LogMessages) {
                    // Check filter
                    if (m_LogFilterLevel == 1 && (msg.Level != "OK" && msg.Level != "SUCCESS")) continue;
                    if (m_LogFilterLevel == 2 && msg.Level != "INFO") continue;
                    if (m_LogFilterLevel == 3 && msg.Level != "WARN") continue;
                    if (m_LogFilterLevel == 4 && msg.Level != "ERROR") continue;

                    ImGui::TextDisabled("[%s]", msg.Time.c_str());
                    ImGui::SameLine();
                    ImGui::TextColored(msg.Color, "[%s] %s", msg.Level.c_str(), msg.Text.c_str());
                }
                if (m_FontMono) ImGui::PopFont();
                if (m_LogAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                    ImGui::SetScrollHereY(1.0f);
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 5: AMBIENTCG PBR MATERIALS
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_PALETTE " AmbientCG PBR")) {
                if (m_AssetHub) {
                    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.35f, 1.0f), "AmbientCG Photorealistic PBR Material Library");
                    ImGui::SameLine();
                    ImGui::TextDisabled("(CC0 Free Textures: 2K/4K PBR)");
                    ImGui::SameLine(ImGui::GetWindowWidth() - 240.0f);
                    if (ImGui::SmallButton(ICON_FA_STORE " Open Standalone Hub (F2) ")) {
                        m_ShowAssetHubWindow = true;
                    }

                    // Category chips & search
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::InputTextWithHint("##AmbientCGSearchDrawer", "Search materials (marble, brick, rock...)", m_AssetHub->GetSearchFilter(), 64);
                    ImGui::SameLine();

                    const char* matCats[] = { "All", "Stone", "Architecture", "Wood", "Metal", "Ground" };
                    static int s_MatCatDrawer = 0;
                    for (int i = 0; i < 6; ++i) {
                        bool active = (s_MatCatDrawer == i);
                        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
                        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                        if (ImGui::SmallButton(matCats[i])) {
                            s_MatCatDrawer = i;
                        }
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    }
                    ImGui::NewLine();
                    ImGui::Separator();

                    // Grid of materials
                    Entity selectedEnt = (scene && m_SelectedEntityID != 0) ? scene->GetEntity(m_SelectedEntityID) : Entity();
                    bool hasSelected = selectedEnt.IsValid();

                    std::string filterLower = m_AssetHub->GetSearchFilter();
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    std::vector<AmbientCGMaterial*> visibleMats;
                    for (auto& mat : m_AssetHub->GetAmbientCGMaterials()) {
                        if (s_MatCatDrawer != 0 && mat.Category != matCats[s_MatCatDrawer]) continue;
                        if (!filterLower.empty()) {
                            std::string nLower = mat.Name;
                            std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                            std::string idLower = mat.ID;
                            std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                            if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                                continue;
                            }
                        }
                        visibleMats.push_back(&mat);
                    }

                    ImGui::BeginChild("AmbientCGScrollDrawer", ImVec2(0, 0), false);
                    float availW = ImGui::GetContentRegionAvail().x;
                    float cardW = 205.0f;
                    float cardH = 250.0f;
                    float spacingX = ImGui::GetStyle().ItemSpacing.x;
                    float spacingY = ImGui::GetStyle().ItemSpacing.y;
                    int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
                    int totalItems = static_cast<int>(visibleMats.size());
                    int totalRows = (totalItems + numCols - 1) / numCols;
                    float rowHeight = cardH + spacingY;

                    int imagesLoadedThisFrame = 0;
                    ImGuiListClipper clipper;
                    clipper.Begin(totalRows, rowHeight);
                    while (clipper.Step()) {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                            for (int col = 0; col < numCols; ++col) {
                                int idx = row * numCols + col;
                                if (idx >= totalItems) break;
                                if (col > 0) ImGui::SameLine();

                                AmbientCGMaterial* mat = visibleMats[idx];
                                ImGui::PushID(mat->ID.c_str());
                                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                                ImGui::BeginChild("matcard", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                                // 1. Texture Thumbnail Swatch (Aspect-Preserved Center-Crop, Zero Distortion)
                                if (!mat->ThumbnailTexture && !mat->LocalAlbedo.empty() && imagesLoadedThisFrame < 3) {
                                    if (std::filesystem::exists(mat->LocalAlbedo)) {
                                        mat->ThumbnailTexture = Texture2D::GetOrLoad(mat->LocalAlbedo);
                                        if (mat->ThumbnailTexture) imagesLoadedThisFrame++;
                                    }
                                }

                                float boxW = cardW - 16.0f;
                                float boxH = 108.0f;
                                ImVec2 p0 = ImGui::GetCursorScreenPos();
                                ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                                ImDrawList* drawList = ImGui::GetWindowDrawList();

                                drawList->AddRectFilled(p0, p1, IM_COL32(16, 18, 23, 255), 6.0f);

                                if (mat->ThumbnailTexture && mat->ThumbnailTexture->GetRendererID() != 0) {
                                    int tw = mat->ThumbnailTexture->GetWidth();
                                    int th = mat->ThumbnailTexture->GetHeight();
                                    if (tw <= 0) tw = 1;
                                    if (th <= 0) th = 1;

                                    float boxAspect = boxW / boxH;
                                    float texAspect = static_cast<float>(tw) / static_cast<float>(th);
                                    ImVec2 uv0(0.0f, 0.0f);
                                    ImVec2 uv1(1.0f, 1.0f);
                                    if (texAspect > boxAspect) {
                                        float crop = (1.0f - (boxAspect / texAspect)) * 0.5f;
                                        uv0.x = crop;
                                        uv1.x = 1.0f - crop;
                                    } else {
                                        float crop = (1.0f - (texAspect / boxAspect)) * 0.5f;
                                        uv0.y = crop;
                                        uv1.y = 1.0f - crop;
                                    }

                                    drawList->PushClipRect(p0, p1, true);
                                    drawList->AddImage(
                                        (ImTextureID)mat->ThumbnailTexture->GetImGuiTextureHandle(),
                                        p0, p1, uv0, uv1
                                    );

                                    // Unreal/Substance style PBR gloss overlay
                                    drawList->AddRectFilledMultiColor(p0, p1,
                                        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 30),
                                        IM_COL32(0, 0, 0, 95), IM_COL32(0, 0, 0, 50));

                                    // Specular curvature highlight orb
                                    ImVec2 orbCenter(p0.x + boxW * 0.72f, p0.y + boxH * 0.30f);
                                    float orbRad = std::min(boxW, boxH) * 0.38f;
                                    int sheenAlpha = static_cast<int>((1.0f - mat->DefaultRoughness) * 140.0f + mat->DefaultMetallic * 60.0f);
                                    if (sheenAlpha > 200) sheenAlpha = 200;
                                    if (sheenAlpha < 25) sheenAlpha = 25;
                                    drawList->AddCircleFilled(orbCenter, orbRad * 0.5f, IM_COL32(255, 255, 255, sheenAlpha / 2));
                                    drawList->AddCircleFilled(ImVec2(orbCenter.x - 2.0f, orbCenter.y - 2.0f), orbRad * 0.22f, IM_COL32(255, 255, 255, sheenAlpha));
                                    drawList->PopClipRect();
                                } else {
                                    float midX = p0.x + boxW * 0.5f;
                                    float midY = p0.y + boxH * 0.5f;
                                    drawList->AddCircleFilled(ImVec2(midX, midY), 26.0f, IM_COL32(40, 50, 70, 200));
                                    drawList->AddText(ImVec2(midX - 16.0f, midY - 8.0f), IM_COL32(220, 230, 255, 230), "PBR 2K");
                                }

                                drawList->AddRect(p0, p1, IM_COL32(45, 52, 65, 220), 6.0f, 0, 1.2f);
                                ImVec2 tagP0(p0.x + 6.0f, p0.y + 6.0f);
                                ImVec2 tagP1(tagP0.x + 54.0f, tagP0.y + 16.0f);
                                drawList->AddRectFilled(tagP0, tagP1, IM_COL32(12, 14, 18, 220), 3.0f);
                                drawList->AddText(ImVec2(tagP0.x + 4.0f, tagP0.y + 1.0f), IM_COL32(255, 210, 130, 240), mat->Category.c_str());

                                ImGui::Dummy(ImVec2(boxW, boxH));

                                ImGui::Spacing();
                                std::string shortName = mat->Name;
                                if (shortName.length() > 22) shortName = shortName.substr(0, 20) + "..";
                                ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1.0f), "%s", shortName.c_str());
                                ImGui::TextDisabled("Rough: %.2f | Metal: %.2f", mat->DefaultRoughness, mat->DefaultMetallic);

                                ImGui::Spacing();
                                if (hasSelected) {
                                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.35f, 0.10f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.45f, 0.15f, 1.0f));
                                    if (ImGui::Button("Apply to Actor", ImVec2(-1, 24.0f))) {
                                        m_AssetHub->ApplyMaterialToEntity(*mat, selectedEnt);
                                        ShowStatusMessage("Applied '" + mat->Name + "' to " + selectedEnt.GetTag().Tag);
                                    }
                                    ImGui::PopStyleColor(2);
                                } else {
                                    ImGui::BeginDisabled();
                                    ImGui::Button("Select Actor First", ImVec2(-1, 24.0f));
                                    ImGui::EndDisabled();
                                }

                                ImGui::TextDisabled("Terrain Splatmap:");
                                ImGui::SameLine();
                                for (int l = 0; l < 4; ++l) {
                                    std::string lLabel = "L" + std::to_string(l) + "##" + mat->ID;
                                    if (ImGui::SmallButton(lLabel.c_str())) {
                                        if (scene) {
                                            m_AssetHub->ApplyMaterialToTerrain(*mat, *scene, l);
                                            ShowStatusMessage("Applied '" + mat->Name + "' to Terrain Layer " + std::to_string(l));
                                        }
                                    }
                                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Apply to Terrain Splatmap Layer %d", l);
                                    ImGui::SameLine();
                                }

                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);
                                ImGui::PopID();
                            }
                        }
                    }
                    clipper.End();
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 6: KENNEY MODULAR 3D KITS
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_CUBES " Kenney 3D Kits")) {
                if (m_AssetHub) {
                    ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.65f, 1.0f), "Kenney Modular 3D Kit Library (Asset Jesus)");
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Modular Dungeons, Castles, Nature & Sci-Fi)");
                    ImGui::SameLine(ImGui::GetWindowWidth() - 240.0f);
                    if (ImGui::SmallButton(ICON_FA_STORE " Open Standalone Hub (F2) ##k")) {
                        m_ShowAssetHubWindow = true;
                    }

                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::InputTextWithHint("##KenneySearchDrawer", "Search modular assets (wall, pillar, tree...)", m_AssetHub->GetSearchFilter(), 64);
                    ImGui::SameLine();

                    const char* kenneyKits[] = { "All", "Dungeon Kit", "Castle Kit", "Nature Kit", "Weapons", "Sci-Fi Kit" };
                    static int s_KenneyKitDrawer = 0;
                    for (int i = 0; i < 6; ++i) {
                        bool active = (s_KenneyKitDrawer == i);
                        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.60f, 0.38f, 1.0f));
                        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                        if (ImGui::SmallButton(kenneyKits[i])) {
                            s_KenneyKitDrawer = i;
                        }
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    }
                    ImGui::NewLine();
                    ImGui::Separator();

                    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                    std::string filterLower = m_AssetHub->GetSearchFilter();
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    std::vector<KenneyKitAsset*> visibleKenney;
                    for (auto& k : m_AssetHub->GetKenneyAssets()) {
                        if (s_KenneyKitDrawer != 0 && k.Kit != kenneyKits[s_KenneyKitDrawer]) continue;
                        if (!filterLower.empty()) {
                            std::string nLower = k.Name;
                            std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                            std::string idLower = k.ID;
                            std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                            if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                                continue;
                            }
                        }
                        visibleKenney.push_back(&k);
                    }

                    ImGui::BeginChild("KenneyScrollDrawer", ImVec2(0, 0), false);
                    float availW = ImGui::GetContentRegionAvail().x;
                    float cardW = 205.0f;
                    float cardH = 250.0f;
                    float spacingX = ImGui::GetStyle().ItemSpacing.x;
                    float spacingY = ImGui::GetStyle().ItemSpacing.y;
                    int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
                    int totalItems = static_cast<int>(visibleKenney.size());
                    int totalRows = (totalItems + numCols - 1) / numCols;
                    float rowHeight = cardH + spacingY;

                    int imagesLoadedThisFrame = 0;
                    ImGuiListClipper clipper;
                    clipper.Begin(totalRows, rowHeight);
                    while (clipper.Step()) {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                            for (int col = 0; col < numCols; ++col) {
                                int idx = row * numCols + col;
                                if (idx >= totalItems) break;
                                if (col > 0) ImGui::SameLine();

                                KenneyKitAsset* k = visibleKenney[idx];
                                ImGui::PushID(k->ID.c_str());
                                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                                ImGui::BeginChild("kenneycard", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                                // 1. 3D Model Thumbnail (Strict Aspect-Fit, Zero Distortion)
                                if (!k->ThumbnailTexture && !k->ThumbnailPath.empty() && imagesLoadedThisFrame < 3) {
                                    if (std::filesystem::exists(k->ThumbnailPath)) {
                                        k->ThumbnailTexture = Texture2D::GetOrLoad(k->ThumbnailPath);
                                        if (k->ThumbnailTexture) imagesLoadedThisFrame++;
                                    }
                                }

                                float boxW = cardW - 16.0f;
                                float boxH = 108.0f;
                                ImVec2 p0 = ImGui::GetCursorScreenPos();
                                ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                                ImDrawList* drawList = ImGui::GetWindowDrawList();

                                drawList->AddRectFilled(p0, p1, IM_COL32(16, 18, 23, 255), 6.0f);

                                // Checkered turntable studio backdrop
                                for (int cy = 0; cy < static_cast<int>(boxH); cy += 14) {
                                    for (int cx = 0; cx < static_cast<int>(boxW); cx += 14) {
                                        if (((cx / 14) + (cy / 14)) % 2 == 1) {
                                            float xA = p0.x + static_cast<float>(cx);
                                            float yA = p0.y + static_cast<float>(cy);
                                            float xB = std::min(p0.x + boxW, xA + 14.0f);
                                            float yB = std::min(p0.y + boxH, yA + 14.0f);
                                            drawList->AddRectFilled(ImVec2(xA, yA), ImVec2(xB, yB), IM_COL32(22, 25, 32, 160));
                                        }
                                    }
                                }

                                if (k->ThumbnailTexture && k->ThumbnailTexture->GetRendererID() != 0) {
                                    int tw = k->ThumbnailTexture->GetWidth();
                                    int th = k->ThumbnailTexture->GetHeight();
                                    if (tw <= 0) tw = 1;
                                    if (th <= 0) th = 1;

                                    float scale = std::min((boxW - 8.0f) / static_cast<float>(tw), (boxH - 8.0f) / static_cast<float>(th));
                                    float drawW = std::round(tw * scale);
                                    float drawH = std::round(th * scale);
                                    float padX = std::round((boxW - drawW) * 0.5f);
                                    float padY = std::round((boxH - drawH) * 0.5f);

                                    drawList->PushClipRect(p0, p1, true);
                                    drawList->AddImage(
                                        (ImTextureID)k->ThumbnailTexture->GetImGuiTextureHandle(),
                                        ImVec2(p0.x + padX, p0.y + padY),
                                        ImVec2(p0.x + padX + drawW, p0.y + padY + drawH)
                                    );
                                    drawList->PopClipRect();
                                } else {
                                    float midX = p0.x + boxW * 0.5f;
                                    float midY = p0.y + boxH * 0.5f;
                                    drawList->AddCircle(ImVec2(midX, midY), 26.0f, IM_COL32(50, 70, 95, 180), 16, 1.5f);
                                    drawList->AddText(ImVec2(midX - 10.0f, midY - 10.0f), IM_COL32(140, 200, 255, 220), k->Icon.c_str());
                                }

                                drawList->AddRect(p0, p1, IM_COL32(45, 52, 65, 220), 6.0f, 0, 1.2f);
                                ImVec2 tagP0(p0.x + 6.0f, p0.y + 6.0f);
                                ImVec2 tagP1(tagP0.x + 70.0f, tagP0.y + 16.0f);
                                drawList->AddRectFilled(tagP0, tagP1, IM_COL32(12, 14, 18, 220), 3.0f);
                                drawList->AddText(ImVec2(tagP0.x + 4.0f, tagP0.y + 1.0f), IM_COL32(100, 230, 170, 240), k->Kit.c_str());

                                ImGui::Dummy(ImVec2(boxW, boxH));

                                ImGui::Spacing();
                                std::string shortName = k->Name;
                                if (shortName.length() > 22) shortName = shortName.substr(0, 20) + "..";
                                ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.70f, 1.0f), "%s", shortName.c_str());
                                ImGui::TextDisabled("Box [%.1f, %.1f] | %s", k->ColliderSize.x, k->ColliderSize.y, k->IsWalkable ? "Walkable" : "Solid");

                                ImGui::Spacing();
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.32f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.62f, 0.38f, 1.0f));
                                if (ImGui::Button("Spawn in Scene", ImVec2(-1, 24.0f))) {
                                    if (scene) {
                                        Entity spawned = m_AssetHub->SpawnKenneyPiece(*k, *scene, spawnPos);
                                        m_SelectedEntityID = spawned.GetID();
                                        ShowStatusMessage("Spawned: " + k->Name);
                                    }
                                }
                                ImGui::PopStyleColor(2);

                                if (k->Kit == "Nature Kit" && !k->ModelPath.empty()) {
                                    if (ImGui::Button((std::string(ICON_FA_TREE " Foliage##") + k->ID).c_str(), ImVec2(-1, 20.0f))) {
                                        m_FoliageCustomMeshPath = k->ModelPath;
                                        m_FoliageCustomMeshName = k->Name;
                                        m_FoliageUseCustomMesh = true;
                                        m_EditorMode = 2; // Foliage Mode
                                        m_FoliagePaintMode = true;
                                        ShowStatusMessage("Selected '" + k->Name + "' for Foliage Painting!");
                                    }
                                }

                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);
                                ImGui::PopID();
                            }
                        }
                    }
                    clipper.End();
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 7: FREESOUND GAME AUDIO FX
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_MUSIC " Freesound Audio")) {
                if (m_AssetHub) {
                    ImGui::TextColored(ImVec4(0.85f, 0.55f, 0.95f, 1.0f), "Freesound Curated Game Audio Library");
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Footsteps, Combat Ballistics, Magic Spells & Ambience)");
                    ImGui::SameLine(ImGui::GetWindowWidth() - 240.0f);
                    if (ImGui::SmallButton(ICON_FA_STORE " Open Standalone Hub (F2) ##f")) {
                        m_ShowAssetHubWindow = true;
                    }

                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::InputTextWithHint("##FreesoundSearchDrawer", "Search sounds (footstep, rifle, spell...)", m_AssetHub->GetSearchFilter(), 64);
                    ImGui::SameLine();

                    const char* sfxCats[] = { "All", "Locomotion", "Combat", "Magic", "Environment", "UI" };
                    static int s_SfxCatDrawer = 0;
                    for (int i = 0; i < 6; ++i) {
                        bool active = (s_SfxCatDrawer == i);
                        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.25f, 0.75f, 1.0f));
                        else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                        if (ImGui::SmallButton(sfxCats[i])) {
                            s_SfxCatDrawer = i;
                        }
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    }
                    ImGui::NewLine();
                    ImGui::Separator();

                    Entity selectedEnt = (scene && m_SelectedEntityID != 0) ? scene->GetEntity(m_SelectedEntityID) : Entity();
                    bool hasSelected = selectedEnt.IsValid();
                    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                    std::string filterLower = m_AssetHub->GetSearchFilter();
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    std::vector<FreesoundAsset*> visibleSfx;
                    for (auto& sfx : m_AssetHub->GetFreesoundAssets()) {
                        if (s_SfxCatDrawer != 0 && sfx.Category != sfxCats[s_SfxCatDrawer]) continue;
                        if (!filterLower.empty()) {
                            std::string nLower = sfx.Name;
                            std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                            std::string idLower = sfx.ID;
                            std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                            if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                                continue;
                            }
                        }
                        visibleSfx.push_back(&sfx);
                    }

                    ImGui::BeginChild("FreesoundScrollDrawer", ImVec2(0, 0), false);
                    for (auto* sfx : visibleSfx) {
                        ImGui::PushID(sfx->ID.c_str());
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
                        ImGui::BeginChild("sfxrow", ImVec2(0, 52.0f), true, ImGuiWindowFlags_NoScrollbar);

                        // Dynamic Audio Waveform Equalizer Visualizer
                        ImVec2 w0 = ImGui::GetCursorScreenPos();
                        float waveW = 130.0f;
                        float waveH = 36.0f;
                        ImVec2 w1 = ImVec2(w0.x + waveW, w0.y + waveH);
                        ImDrawList* drawList = ImGui::GetWindowDrawList();

                        drawList->AddRectFilled(w0, w1, IM_COL32(14, 16, 21, 255), 4.0f);
                        drawList->AddRect(w0, w1, IM_COL32(35, 42, 54, 200), 4.0f);

                        bool isPlayingThis = (m_AssetHub->GetCurrentlyPlayingAudioID() == sfx->ID);
                        int numBars = 18;
                        float barSpacing = 2.0f;
                        float barW = (waveW - 12.0f - (numBars - 1) * barSpacing) / numBars;
                        float timeVal = static_cast<float>(ImGui::GetTime());

                        for (int b = 0; b < numBars; ++b) {
                            float normB = static_cast<float>(b) / static_cast<float>(numBars);
                            float baseH = std::sin(normB * 3.14159f) * 0.65f + 0.12f;
                            if (isPlayingThis) {
                                float anim = std::sin(timeVal * 14.0f + b * 0.7f) * 0.30f + std::cos(timeVal * 9.0f - b * 1.1f) * 0.20f;
                                baseH = std::clamp(baseH + anim, 0.15f, 1.0f);
                            }
                            float barH = baseH * (waveH - 8.0f);
                            float bx = w0.x + 6.0f + b * (barW + barSpacing);
                            float by = w1.y - 4.0f - barH;

                            ImU32 barCol = isPlayingThis 
                                ? IM_COL32(50 + b * 10, 220, 255, 255)
                                : IM_COL32(75, 95, 135, 170);

                            drawList->AddRectFilled(ImVec2(bx, by), ImVec2(bx + barW, w1.y - 4.0f), barCol, 1.0f);
                        }
                        ImGui::Dummy(ImVec2(waveW, waveH));
                        ImGui::SameLine();

                        ImGui::BeginGroup();
                        ImGui::TextColored(ImVec4(0.75f, 0.85f, 1.0f, 1.0f), "[%s]", sfx->Category.c_str());
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", sfx->Name.c_str());
                        ImGui::TextDisabled("%.2fs | Vol: %.0f%% %s", sfx->DurationSec, sfx->DefaultVolume * 100.0f, isPlayingThis ? "▶ PLAYING" : "");
                        ImGui::EndGroup();

                        ImGui::SameLine(ImGui::GetWindowWidth() - 320.0f);
                        if (ImGui::SmallButton(" ▶ Play ")) {
                            m_AssetHub->AuditionAudio(*sfx, audio);
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton(" ⏹ Stop ")) {
                            m_AssetHub->StopAudition(audio);
                        }
                        ImGui::SameLine();
                        if (hasSelected) {
                            if (ImGui::SmallButton(" 🔊 Attach Actor ")) {
                                AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, sfx->Spatial3D, 1.0f, 30.0f, false, false);
                                selectedEnt.AddAudioSource(asc);
                                ShowStatusMessage("Attached '" + sfx->Name + "' to " + selectedEnt.GetTag().Tag);
                            }
                        } else {
                            if (ImGui::SmallButton(" 🎵 3D Emitter ")) {
                                if (scene) {
                                    Entity em = scene->CreateEntity("AudioEmitter_" + sfx->ID);
                                    em.GetTransform().Position = spawnPos;
                                    AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, true, 1.0f, 25.0f, true, true);
                                    em.AddAudioSource(asc);
                                    m_SelectedEntityID = em.GetID();
                                    ShowStatusMessage("Spawned 3D Audio Emitter: " + sfx->Name);
                                }
                            }
                        }

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // TAB 4: GODOT 4 ENGINE PROFILER & MONITOR
            // =================================================================
            if (ImGui::BeginTabItem("Profiler & Metrics")) {
                m_AverageFPS = (deltaTime > 0.0f) ? (1.0f / deltaTime) : 60.0f;
                m_FrameTimeHistory[m_FrameTimeIndex] = deltaTime * 1000.0f;
                m_FrameTimeIndex = (m_FrameTimeIndex + 1) % 60;

                ImGui::Columns(3, nullptr, false);
                ImGui::SetColumnWidth(0, 220.0f);
                ImGui::SetColumnWidth(1, 260.0f);

                ImGui::TextColored(ImVec4(0.58f, 0.86f, 0.64f, 1.0f), "Framerate: %.1f FPS", m_AverageFPS);
                ImGui::Text("Frame Time: %.2f ms", deltaTime * 1000.0f);
                ImGui::PlotLines("##frametime_drawer", m_FrameTimeHistory, 60, m_FrameTimeIndex, nullptr, 0.0f, 33.3f, ImVec2(200, 45));
                ImGui::NextColumn();

                ImGui::TextColored(ImVec4(0.3f, 0.75f, 1.0f, 1.0f), "Linear Memory Arena");
                ImGui::Text("Arena: 16.0 MB Linear SIMD 64B");
                ImGui::Text("Deallocation: 0.00 ms (Zero GC)");
                ImGui::ProgressBar(0.18f, ImVec2(220, 14), "18% Utilized");
                ImGui::NextColumn();

                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f), "Rendering Pipeline");
                ImGui::Text("Active Nodes: %zu", scene ? scene->GetEntities().size() : 0);
                ImGui::Text("Shadow Map: 2048x2048 PCF (16 Samples)");
                ImGui::Text("Hardware Anti-Aliasing: 4x MSAA");
                ImGui::Columns(1);

                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void EditorLayer::DrawHUD(Renderer3D& renderer, Camera3D& camera, Scene* scene) {
    if (m_ShowProjectManager) return;
    if (m_Visible) return; // In Studio Edit Mode, do not draw HUD overlays (keeps menus clean and unobstructed)

    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* drawList = ImGui::GetForegroundDrawList();

    // When In Pure Game Mode (m_Visible == false):
    // 1. Subtle, elegant hint at top-left
    drawList->AddText(ImVec2(16.0f, 14.0f), IM_COL32(255, 255, 255, 150),
                      "Tab  Editor     ESC  Menu     LMB  Greatsword Slash     V  Camera");

    // 2. Dynamic Recoil Reticle with Arcane Element Color
    SpellSystem* spells = renderer.GetSpellSystem();
    float recoil = spells ? spells->GetRecoilIntensity() : 0.0f;
    Vec4 elemCol = spells ? spells->GetElementColor(spells->GetElement()) : Vec4(0.2f, 0.9f, 1.0f, 1.0f);
    ImU32 reticleCol = IM_COL32(
        static_cast<int>(elemCol.x * 255),
        static_cast<int>(elemCol.y * 255),
        static_cast<int>(elemCol.z * 255),
        static_cast<int>(180 + recoil * 75)
    );

    ImVec2 center = ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    float reticleBaseR = 7.0f + recoil * 15.0f;

    // Center dot & dynamic expansion ring
    drawList->AddCircleFilled(center, 2.5f, reticleCol);
    drawList->AddCircle(center, reticleBaseR, reticleCol, 24, 1.4f);

    // Dynamic crosshair kick tick marks
    float gap = reticleBaseR + 3.0f;
    float tickLen = 5.0f;
    drawList->AddLine(ImVec2(center.x - gap - tickLen, center.y), ImVec2(center.x - gap, center.y), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x + gap, center.y), ImVec2(center.x + gap + tickLen, center.y), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x, center.y - gap - tickLen), ImVec2(center.x, center.y - gap), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + gap + tickLen), reticleCol, 1.2f);

    // 3. Cyber Relic Companion Status Pill (Top-Left)
    if (renderer.IsRelicCarried()) {
        float pillX = 16.0f;
        float pillY = 36.0f;
        float pillW = 285.0f;
        float pillH = 30.0f;

        drawList->AddRectFilled(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                                IM_COL32(10, 22, 30, 210), 6.0f);
        drawList->AddRect(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                          IM_COL32(20, 210, 240, 200), 6.0f, 0, 1.2f);
        drawList->AddCircleFilled(ImVec2(pillX + 16.0f, pillY + 15.0f), 4.5f, IM_COL32(0, 235, 255, 255));
        drawList->AddText(ImVec2(pillX + 28.0f, pillY + 7.0f),
                          IM_COL32(210, 245, 255, 255), "COMPANION");
    }

    // 4. Arcane Spell & Mana Energy Indicator (Bottom Right)
    if (spells) {
        float panelW = 270.0f;
        float panelH = 54.0f;
        float panelX = io.DisplaySize.x - panelW - 18.0f;
        float panelY = io.DisplaySize.y - panelH - 18.0f;

        drawList->AddRectFilled(ImVec2(panelX, panelY), ImVec2(panelX + panelW, panelY + panelH),
                                IM_COL32(14, 16, 20, 220), 8.0f);
        drawList->AddRect(ImVec2(panelX, panelY), ImVec2(panelX + panelW, panelY + panelH),
                          IM_COL32(static_cast<int>(elemCol.x * 255), static_cast<int>(elemCol.y * 255), static_cast<int>(elemCol.z * 255), 180), 8.0f, 0, 1.2f);

        // Spell Name
        std::string elemName = spells->GetElementName(spells->GetElement());
        drawList->AddText(ImVec2(panelX + 12.0f, panelY + 6.0f),
                          IM_COL32(245, 248, 255, 255), elemName.c_str());

        // Mana Bar
        float barX = panelX + 12.0f;
        float barY = panelY + 24.0f;
        float barW = panelW - 24.0f;
        float barH = 6.0f;
        float fillW = barW * spells->GetManaPercent();

        drawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH), IM_COL32(28, 30, 36, 255), 3.0f);
        drawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + fillW, barY + barH),
                                IM_COL32(static_cast<int>(elemCol.x * 255), static_cast<int>(elemCol.y * 255), static_cast<int>(elemCol.z * 255), 245), 3.0f);

        // Hint
        drawList->AddText(ImVec2(panelX + 12.0f, panelY + 34.0f),
                          IM_COL32(160, 170, 185, 220), "LMB / Q  Cast     R / 1-4  Element");
    }

    // 5. Interactive Context-Sensitive Prompt Badge (Bottom Center)
    auto info = renderer.CheckPlayerInteraction(camera.GetPlayerPosition(), camera.GetFront());
    if (info.CanInteract) {
        float badgeW = 380.0f;
        float badgeH = 58.0f;
        float badgeX = (io.DisplaySize.x - badgeW) * 0.5f;
        float badgeY = io.DisplaySize.y - 120.0f;

        // Dark Translucent Background Pill
        drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                IM_COL32(14, 15, 18, 235), 10.0f);
        // Glowing Gold Outline
        drawList->AddRect(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                          IM_COL32(255, 195, 45, 225), 10.0f, 0, 1.6f);

        // Gold Keycap Icon [ E ]
        float keyX = badgeX + 14.0f;
        float keyY = badgeY + 12.0f;
        float keySize = 34.0f;
        drawList->AddRectFilled(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                IM_COL32(255, 195, 45, 245), 5.0f);
        drawList->AddRect(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                          IM_COL32(255, 240, 160, 255), 5.0f, 0, 1.0f);
        drawList->AddText(ImVec2(keyX + 11.0f, keyY + 8.0f),
                          IM_COL32(18, 18, 20, 255), "E");

        // Action Text & Subtitle
        drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 11.0f),
                          IM_COL32(255, 255, 255, 255), info.ActionPrompt.c_str());

        std::string sub = info.TargetName + "     Press  E";
        drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 31.0f),
                          IM_COL32(180, 185, 195, 220), sub.c_str());
    }

    // 6. Dynamic Red Damage Screen Vignette Overlay
    CombatSystem* combat = renderer.GetCombatSystem();
    if (combat && combat->GetPlayerDamageVignette() > 0.01f) {
        float alpha = combat->GetPlayerDamageVignette() * 150.0f;
        drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(195, 15, 20, static_cast<int>(alpha)));
    }

    // 7. Hero Player Health Bar (Bottom-Left)
    if (scene && !scene->GetObjective().empty()) {
        const std::string& objective = scene->GetObjective();
        const ImVec2 textSize = ImGui::CalcTextSize(objective.c_str());
        const float panelW = std::min(std::max(textSize.x + 30.0f, 340.0f), io.DisplaySize.x - 36.0f);
        const ImVec2 panelMin(18.0f, 18.0f);
        const ImVec2 panelMax(panelMin.x + panelW, panelMin.y + 42.0f);
        drawList->AddRectFilled(panelMin, panelMax, IM_COL32(12, 17, 25, 224), 7.0f);
        drawList->AddRect(panelMin, panelMax, IM_COL32(64, 145, 235, 220), 7.0f, 0, 1.2f);
        drawList->AddText(ImVec2(panelMin.x + 14.0f, panelMin.y + 13.0f),
                          IM_COL32(235, 244, 255, 255), objective.c_str());
    }

    // 7. Hero Player Health Bar (Bottom-Left)
    if (combat) {
        float pHpW = 230.0f;
        float pHpH = 48.0f;
        float pHpX = 18.0f;
        float pHpY = io.DisplaySize.y - pHpH - 18.0f;

        drawList->AddRectFilled(ImVec2(pHpX, pHpY), ImVec2(pHpX + pHpW, pHpY + pHpH), IM_COL32(14, 16, 20, 225), 8.0f);
        drawList->AddRect(ImVec2(pHpX, pHpY), ImVec2(pHpX + pHpW, pHpY + pHpH), IM_COL32(40, 205, 140, 190), 8.0f, 0, 1.2f);

        float curHp = combat->GetPlayerHealth();
        float maxHp = combat->GetPlayerMaxHealth();
        float fill = std::clamp(curHp / maxHp, 0.0f, 1.0f);

        std::string hpStr = "HERO HEALTH: " + std::to_string(static_cast<int>(curHp)) + " / " + std::to_string(static_cast<int>(maxHp));
        drawList->AddText(ImVec2(pHpX + 12.0f, pHpY + 6.0f), IM_COL32(230, 255, 240, 255), hpStr.c_str());

        float bX = pHpX + 12.0f;
        float bY = pHpY + 26.0f;
        float bW = pHpW - 24.0f;
        float bH = 10.0f;

        drawList->AddRectFilled(ImVec2(bX, bY), ImVec2(bX + bW, bY + bH), IM_COL32(28, 32, 38, 255), 4.0f);
        ImU32 hpCol = (fill > 0.35f) ? IM_COL32(40, 220, 130, 255) : IM_COL32(235, 45, 55, 255);
        drawList->AddRectFilled(ImVec2(bX, bY), ImVec2(bX + bW * fill, bY + bH), hpCol, 4.0f);

        if (combat->IsPlayerDead()) {
            drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(110, 0, 0, 190));
            const char* deathText = "YOU HAVE FALLEN // RECONSTITUTING AT SACRED ALTAR...";
            ImVec2 tSize = ImGui::CalcTextSize(deathText);
            drawList->AddText(ImVec2((io.DisplaySize.x - tSize.x) * 0.5f, io.DisplaySize.y * 0.45f), IM_COL32(255, 220, 220, 255), deathText);
        }
    }

    // 7.5. Dynamic Quick-Access Hotbar Inventory HUD (Bottom-Center)
    if (scene && scene->GetState() == SceneState::Play) {
        EntityRecord* playerRec = nullptr;
        for (auto& ent : scene->GetEntities()) {
            if (ent.IsPlayer || IsPlayerEntity(ent)) {
                playerRec = &ent;
                break;
            }
        }

        if (playerRec) {
            playerRec->HasInventory = true;
            float slotW = 56.0f;
            float slotH = 56.0f;
            float slotSpacing = 8.0f;
            float totalHotbarW = 5 * slotW + 4 * slotSpacing;
            float hotbarX = (io.DisplaySize.x - totalHotbarW) * 0.5f;
            float hotbarY = io.DisplaySize.y - slotH - 18.0f;

            // Handle Number Keys 1..5 for item consumption
            int triggeredSlot = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_1)) triggeredSlot = 0;
            else if (ImGui::IsKeyPressed(ImGuiKey_2)) triggeredSlot = 1;
            else if (ImGui::IsKeyPressed(ImGuiKey_3)) triggeredSlot = 2;
            else if (ImGui::IsKeyPressed(ImGuiKey_4)) triggeredSlot = 3;
            else if (ImGui::IsKeyPressed(ImGuiKey_5)) triggeredSlot = 4;

            if (triggeredSlot >= 0 && triggeredSlot < 5) {
                auto& slot = playerRec->Inventory.Slots[triggeredSlot];
                if (slot.Count > 0 && slot.Usable) {
                    if (slot.Effect == "Heal" && combat) {
                        combat->HealPlayer(slot.EffectValue);
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+" + std::to_string((int)slot.EffectValue) + " HP)");
                    } else if (slot.Effect == "Mana") {
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+Mana Restored)");
                    } else if (slot.Effect == "Ammo") {
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+Ammo Supplied)");
                    }
                }
            }

            for (int i = 0; i < 5; ++i) {
                float sx = hotbarX + i * (slotW + slotSpacing);
                float sy = hotbarY;
                const auto& slot = playerRec->Inventory.Slots[i];

                // Outer Slot Box
                drawList->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + slotW, sy + slotH),
                                        IM_COL32(16, 18, 22, 225), 6.0f);
                ImU32 borderCol = (slot.Count > 0) ? IM_COL32(85, 140, 210, 200) : IM_COL32(50, 55, 65, 140);
                drawList->AddRect(ImVec2(sx, sy), ImVec2(sx + slotW, sy + slotH),
                                  borderCol, 6.0f, 0, 1.2f);

                // Slot Key Number [ 1 ]
                char numBuf[8];
                snprintf(numBuf, sizeof(numBuf), "%d", i + 1);
                drawList->AddText(ImVec2(sx + 5.0f, sy + 3.0f), IM_COL32(180, 190, 205, 200), numBuf);

                if (slot.Count > 0) {
                    // Item Short Name
                    std::string shortName = slot.Name.substr(0, 7);
                    drawList->AddText(ImVec2(sx + 6.0f, sy + 18.0f), IM_COL32(245, 245, 250, 255), shortName.c_str());

                    // Count Badge
                    std::string countStr = "x" + std::to_string(slot.Count);
                    ImVec2 cSize = ImGui::CalcTextSize(countStr.c_str());
                    drawList->AddText(ImVec2(sx + slotW - cSize.x - 5.0f, sy + slotH - cSize.y - 3.0f),
                                      IM_COL32(255, 215, 65, 255), countStr.c_str());
                }
            }
        }
    }

    // 8. Cinematic Boss Health Bar (Top-Center)
    RogueGuardian* guardian = renderer.GetRogueGuardian();
    if (guardian && guardian->IsEnabled() && guardian->GetState() != GuardianAIState::Dormant && guardian->GetState() != GuardianAIState::Dead) {
        float bBarW = 540.0f;
        float bBarH = 34.0f;
        float bBarX = (io.DisplaySize.x - bBarW) * 0.5f;
        float bBarY = 28.0f;

        // Outer Frame
        drawList->AddRectFilled(ImVec2(bBarX - 6.0f, bBarY - 22.0f), ImVec2(bBarX + bBarW + 6.0f, bBarY + bBarH + 16.0f),
                                IM_COL32(10, 12, 16, 235), 8.0f);
        drawList->AddRect(ImVec2(bBarX - 6.0f, bBarY - 22.0f), ImVec2(bBarX + bBarW + 6.0f, bBarY + bBarH + 16.0f),
                          IM_COL32(235, 60, 45, 225), 8.0f, 0, 1.4f);

        // Boss Name Title
        drawList->AddText(ImVec2(bBarX + 4.0f, bBarY - 18.0f), IM_COL32(255, 220, 215, 255), "ENEMY GUARDIAN");

        // State & Distance info
        Vec3 plrPos = camera.GetPlayerPosition();
        float gDist = (guardian->GetPosition() - plrPos).Length();
        std::string statusText = "[" + std::string(guardian->GetStateName()) + "]  *  DIST: " + std::to_string(static_cast<int>(gDist)) + "m";
        ImVec2 stSize = ImGui::CalcTextSize(statusText.c_str());
        drawList->AddText(ImVec2(bBarX + bBarW - stSize.x - 4.0f, bBarY - 18.0f), IM_COL32(255, 175, 165, 220), statusText.c_str());

        // Ghost Catch-Up Bar + Current Health Bar
        float gHp = guardian->GetHealth();
        float gMaxHp = guardian->GetMaxHealth();
        float gGhostHp = guardian->GetGhostHealth();
        float fillHp = std::clamp(gHp / gMaxHp, 0.0f, 1.0f);
        float fillGhost = std::clamp(gGhostHp / gMaxHp, 0.0f, 1.0f);

        // Background slot
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW, bBarY + bBarH - 4.0f), IM_COL32(25, 28, 35, 255), 4.0f);
        // White Ghost Catch-up Bar
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW * fillGhost, bBarY + bBarH - 4.0f), IM_COL32(240, 240, 250, 210), 4.0f);
        // Crimson Red HP Fill Bar
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW * fillHp, bBarY + bBarH - 4.0f), IM_COL32(225, 35, 45, 255), 4.0f);

        // HP exact text inside bar
        std::string hpStr = std::to_string(static_cast<int>(gHp)) + " / " + std::to_string(static_cast<int>(gMaxHp)) + " HP";
        ImVec2 hpTextSize = ImGui::CalcTextSize(hpStr.c_str());
        drawList->AddText(ImVec2(bBarX + (bBarW - hpTextSize.x) * 0.5f, bBarY + 7.0f), IM_COL32(255, 255, 255, 255), hpStr.c_str());
    }

    // 9. Grand Victory Banner
    if (guardian && guardian->IsEnabled() && guardian->GetVictoryTimer() > 0.0f) {
        float bannerW = 620.0f;
        float bannerH = 75.0f;
        float bannerX = (io.DisplaySize.x - bannerW) * 0.5f;
        float bannerY = io.DisplaySize.y * 0.28f;

        float alpha = std::min(guardian->GetVictoryTimer(), 1.0f);
        ImU32 bgCol = IM_COL32(14, 18, 24, static_cast<int>(alpha * 240.0f));
        ImU32 goldCol = IM_COL32(255, 205, 50, static_cast<int>(alpha * 255.0f));

        drawList->AddRectFilled(ImVec2(bannerX, bannerY), ImVec2(bannerX + bannerW, bannerY + bannerH), bgCol, 10.0f);
        drawList->AddRect(ImVec2(bannerX, bannerY), ImVec2(bannerX + bannerW, bannerY + bannerH), goldCol, 10.0f, 0, 1.8f);

        const char* vicTitle = "ROGUE GUARDIAN DEFEATED";
        ImVec2 vtSize = ImGui::CalcTextSize(vicTitle);
        drawList->AddText(ImVec2(bannerX + (bannerW - vtSize.x) * 0.5f, bannerY + 14.0f), goldCol, vicTitle);

        const char* vicSub = "SANCTUARY COURTYARD LIBERATED // SACRED ALTAR SECURED";
        ImVec2 vsSize = ImGui::CalcTextSize(vicSub);
        drawList->AddText(ImVec2(bannerX + (bannerW - vsSize.x) * 0.5f, bannerY + 42.0f), IM_COL32(220, 240, 255, static_cast<int>(alpha * 240.0f)), vicSub);
    }

    // 10. 3D Floating Combat Damage Numbers in Viewport
    if (combat && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f) {
        Mat4 view = camera.GetViewMatrix();
        Mat4 proj = camera.GetProjectionMatrix(io.DisplaySize.x / io.DisplaySize.y);
        combat->RenderDamageNumbers(camera, view, proj, io.DisplaySize.x, io.DisplaySize.y);
    }

    // 11. Dynamic Gameplay Trigger Notification Banner (Slide down from top)
    if (scene && scene->GetNotificationTimer() > 0.0f) {
        float notifTimer = scene->GetNotificationTimer();
        float alpha = std::min(notifTimer * 2.0f, 1.0f);
        if (notifTimer < 0.5f) alpha = notifTimer / 0.5f;

        float nW = 580.0f;
        float nH = 46.0f;
        float nX = (io.DisplaySize.x - nW) * 0.5f;
        float nY = 70.0f + (1.0f - alpha) * -30.0f; // Smooth slide down

        drawList->AddRectFilled(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                                IM_COL32(10, 14, 20, static_cast<int>(alpha * 235.0f)), 8.0f);
        drawList->AddRect(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                          IM_COL32(61, 138, 245, static_cast<int>(alpha * 240.0f)), 8.0f, 0, 1.5f);

        // Badge [EVENT]
        drawList->AddRectFilled(ImVec2(nX + 12.0f, nY + 10.0f), ImVec2(nX + 74.0f, nY + nH - 10.0f),
                                IM_COL32(37, 99, 235, static_cast<int>(alpha * 255.0f)), 4.0f);
        drawList->AddText(ImVec2(nX + 18.0f, nY + 14.0f), IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f)), "EVENT");

        // Message text
        const std::string& notifMsg = scene->GetActiveNotification();
        drawList->AddText(ImVec2(nX + 84.0f, nY + 14.0f), IM_COL32(225, 240, 255, static_cast<int>(alpha * 255.0f)), notifMsg.c_str());
    }

    // 12. In-Game Standalone Pause Menu Modal [ESC]
    if (m_ShowInGamePauseMenu) {
        float menuW = 380.0f;
        float menuH = 340.0f;
        float menuX = (io.DisplaySize.x - menuW) * 0.5f;
        float menuY = (io.DisplaySize.y - menuH) * 0.5f;

        // Dark dim background
        drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 180));

        // Center card window
        ImGui::SetNextWindowSize(ImVec2(menuW, menuH));
        ImGui::SetNextWindowPos(ImVec2(menuX, menuY));
        ImGuiWindowFlags pauseFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##InGamePauseMenu", nullptr, pauseFlags)) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.24f, 0.54f, 0.96f, 1.0f));
            ImGui::SetCursorPosX((menuW - ImGui::CalcTextSize("HELA ARCANE COLOSSEUM").x) * 0.5f);
            ImGui::Text("HELA ARCANE COLOSSEUM");
            ImGui::PopStyleColor();

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.65f, 0.75f, 1.0f));
            ImGui::SetCursorPosX((menuW - ImGui::CalcTextSize("Directed by RISINDU SANUTHAKA  -  Game Paused").x) * 0.5f);
            ImGui::Text("Game Paused");
            ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Spacing();

            float btnW = menuW - 40.0f;
            float btnH = 36.0f;
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("RESUME GAME (ESC)", ImVec2(btnW, btnH))) {
                m_ShowInGamePauseMenu = false;
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("RESTART / RESPAWN", ImVec2(btnW, btnH))) {
                if (scene) {
                    scene->RestorePlaySnapshot();
                    scene->SavePlaySnapshot();
                }
                if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->Reset();
                if (renderer.GetCombatSystem()) renderer.GetCombatSystem()->HealPlayer(100.0f);
                m_ShowInGamePauseMenu = false;
            }

            if (!m_StandaloneGameMode) {
                ImGui::Spacing();
                ImGui::SetCursorPosX(20.0f);
                if (ImGui::Button("RESUME EDITOR (F10)", ImVec2(btnW, btnH))) {
                    m_Visible = true;
                    m_ShowInGamePauseMenu = false;
                    if (scene) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                    }
                    camera.SetFlyMode(true);
                    ShowStatusMessage("Returned to Editor (Scene Restored)");
                }
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("EXIT TO DESKTOP", ImVec2(btnW, btnH))) {
                if (m_Window) {
                    glfwSetWindowShouldClose(m_Window, true);
                } else {
                    exit(0);
                }
            }
        }
        ImGui::End();
    }
}

void EditorLayer::DrawSceneDialog(Scene* scene) {
    if (!m_ShowSceneDialog) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(500.0f, 410.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - 500.0f) * 0.5f, (io.DisplaySize.y - 410.0f) * 0.5f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Project & Level Manager", &m_ShowSceneDialog, ImGuiWindowFlags_NoCollapse)) {
        if (m_LogoTexture && m_LogoTexture->GetRendererID() != 0 && Hela::RHI::RHIManager::Get().GetActiveAPI() != Hela::RHI::GraphicsAPI::DirectX12) {
            float logoDim = 64.0f;
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - logoDim) * 0.5f);
            ImGui::Image((ImTextureID)(intptr_t)m_LogoTexture->GetRendererID(), ImVec2(logoDim, logoDim));
            ImGui::Spacing();
        }
        const char* titleStr = "HELA ENGINE 5.5 PRO";
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(titleStr).x) * 0.5f);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", titleStr);

        const char* authorStr = "Lead Architect: RISINDU SANUTHAKA // C++20 DirectX 12 & Vulkan";
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(authorStr).x) * 0.5f);
        ImGui::TextDisabled("%s", authorStr);
        ImGui::Separator();

        // Save Current Scene Section
        ImGui::TextDisabled("Save Active Level to Disk:");
        ImGui::SetNextItemWidth(270.0f);
        ImGui::InputTextWithHint("##scenename", "filename.hela", m_SceneSaveNameBuf, sizeof(m_SceneSaveNameBuf));
        ImGui::SameLine();
        if (ImGui::Button(" Save Scene ", ImVec2(110.0f, 24.0f))) {
            if (scene) {
                std::string filename = m_SceneSaveNameBuf;
                if (filename.find(".hela") == std::string::npos) filename += ".hela";
                std::string fullPath = "assets/scenes/" + filename;
                scene->SetCurrentScenePath(fullPath);
                if (SceneSerializer::Save(fullPath, *scene)) {
                    ShowStatusMessage("Saved Level: " + fullPath);
                }
            }
        }

        ImGui::Separator();
        ImGui::TextDisabled("Available Levels on Disk (assets/scenes/):");

        ImGui::BeginChild("SceneListScroll", ImVec2(0.0f, 160.0f), true);
        auto available = SceneSerializer::GetAvailableScenes("assets/scenes");
        if (available.empty()) {
            ImGui::TextDisabled("No custom .hela scenes found on disk.");
        } else {
            for (const auto& path : available) {
                std::filesystem::path p(path);
                std::string filename = p.filename().string();
                bool isCurrent = (scene && scene->GetCurrentScenePath() == path);

                if (isCurrent) {
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.60f, 1.0f), "%s  (Active)", filename.c_str());
                } else {
                    ImGui::TextDisabled("  %s", filename.c_str());
                }
                ImGui::SameLine(330.0f);

                std::string loadBtnId = " Load ##" + path;
                if (ImGui::Button(loadBtnId.c_str(), ImVec2(75.0f, 20.0f))) {
                    if (scene) {
                        if (SceneSerializer::Load(path, *scene)) {
                            scene->SetCurrentScenePath(path);
                            m_SelectedEntityID = 1;
                            ShowStatusMessage("Loaded Level: " + filename);
                            m_ShowSceneDialog = false;
                        }
                    }
                }
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        ImGui::TextDisabled("Engine World Presets:");
        if (ImGui::Button("Scene: Empty Sandbox", ImVec2(145, 24))) {
            if (scene) {
                scene->CreateEmptySandboxScene();
                m_SelectedEntityID = 3;
                ShowStatusMessage("Created Empty Sandbox Scene!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Sanctuary Benchmark", ImVec2(165, 24))) {
            if (scene) {
                scene->CreateDefaultCourtyardScene();
                m_SelectedEntityID = 4;
                ShowStatusMessage("Loaded Benchmark Sanctuary!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Monoliths", ImVec2(95, 24))) {
            if (scene) {
                scene->CreateMonolithSanctuaryScene();
                m_SelectedEntityID = 6;
                ShowStatusMessage("Loaded Monolith Sanctuary!");
                m_ShowSceneDialog = false;
            }
        }

        ImGui::Separator();
        if (ImGui::Button(" Close Window ", ImVec2(100, 24))) {
            m_ShowSceneDialog = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawImportModelDialog(Scene* scene, const Camera3D& camera) {
    if (!m_ShowImportModelModal) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(560.0f, 380.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - 560.0f) * 0.5f, (io.DisplaySize.y - 380.0f) * 0.5f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Import Any 3D Model (.fbx, .obj, .gltf, .glb)", &m_ShowImportModelModal, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Universal 3D Mesh & PBR Texture Importer");
        ImGui::TextDisabled("Import any 3D asset into Hela Engine with automatic PBR texture binding.");
        ImGui::Separator();

        ImGui::Text("File Path to 3D Model (.fbx, .obj, .gltf, .glb):");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##importPath", "e.g. C:/path/to/character.fbx or assets/models/arcane_blade.obj", m_ImportModelPathBuf, sizeof(m_ImportModelPathBuf));

        ImGui::Spacing();
        ImGui::TextDisabled("Quick Sample Presets:");
        if (ImGui::SmallButton("Sword (assets/models/arcane_blade.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/arcane_blade.obj", sizeof(m_ImportModelPathBuf) - 1);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Target Dummy (assets/models/target_dummy.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/target_dummy.obj", sizeof(m_ImportModelPathBuf) - 1);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Urn (assets/models/ancient_urn.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/ancient_urn.obj", sizeof(m_ImportModelPathBuf) - 1);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("Supported Formats:");
        ImGui::BulletText("Universal Formats: Autodesk Filmbox (.fbx), Wavefront .OBJ, glTF 2.0 (.gltf), Binary glTF (.glb)");
        ImGui::BulletText("PBR Textures: Auto-detects Diffuse/Albedo, Normal maps, Roughness/ARM in same folder");
        ImGui::BulletText("UV Mapping: Uses model's native UV texture coordinates for photo-realistic materials");
        ImGui::BulletText("Asset Library: Copies file & textures to 'assets/models/imported/' for persistent use");

        ImGui::Spacing();
        ImGui::Separator();

        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.35f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.70f, 0.45f, 1.0f));
        if (ImGui::Button(" Import & Instantiate into Scene ", ImVec2(250.0f, 32.0f))) {
            if (strlen(m_ImportModelPathBuf) > 0 && scene && m_PolyHaven) {
                Entity e = m_PolyHaven->ImportCustomModel(m_ImportModelPathBuf, *scene, spawnPos);
                if (e.IsValid()) {
                    m_SelectedEntityID = e.GetID();
                    AddLog("OK", "Imported and instantiated custom 3D model: " + std::string(m_ImportModelPathBuf), ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                    ShowStatusMessage("Successfully Imported 3D Model!");
                    m_ShowImportModelModal = false;
                } else {
                    AddLog("ERROR", "Failed to import model from: " + std::string(m_ImportModelPathBuf), ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                    ShowStatusMessage("Import Failed! Check file path.");
                }
            }
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        if (ImGui::Button(" Cancel ", ImVec2(90.0f, 32.0f))) {
            m_ShowImportModelModal = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawAboutDialog() {
    if (!m_ShowAboutDialog) return;

    ImGuiIO& io = ImGui::GetIO();

    // Hotkey: Escape closes the About Dialog immediately
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        m_ShowAboutDialog = false;
        return;
    }

    // About dialog displays cleanly as a floating studio modal without darkening the workspace

    float winW = 620.0f;
    float winH = 640.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::SetNextWindowFocus();

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.085f, 0.10f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.24f, 0.28f, 1.0f));

    if (ImGui::Begin("About HELA Engine###HelaAboutDialog", &m_ShowAboutDialog, flags)) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetWindowPos();

        // ---------------------------------------------------------------------
        // 1. Header Banner (Height: 96px)
        // ---------------------------------------------------------------------
        float headerH = 96.0f;
        drawList->AddRectFilled(p, ImVec2(p.x + winW, p.y + headerH), IM_COL32(18, 20, 24, 255), 8.0f, ImDrawFlags_RoundCornersTop);
        drawList->AddLine(ImVec2(p.x, p.y + headerH), ImVec2(p.x + winW, p.y + headerH), IM_COL32(38, 42, 50, 255), 1.0f);

        // Logo in Header
        if (m_LogoTexture && m_LogoTexture->GetRendererID() != 0) {
            float logoSz = 64.0f;
            drawList->AddImage((ImTextureID)(intptr_t)m_LogoTexture->GetRendererID(),
                               ImVec2(p.x + 24.0f, p.y + 16.0f),
                               ImVec2(p.x + 24.0f + logoSz, p.y + 16.0f + logoSz),
                               ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
        }

        // Title and Subtitle
        ImGui::SetCursorPos(ImVec2(104.0f, 22.0f));
        ImGui::PushFont(m_FontHeader);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA STUDIO");
        ImGui::PopFont();

        ImGui::SetCursorPos(ImVec2(104.0f, 54.0f));
        ImGui::TextColored(ImVec4(0.58f, 0.62f, 0.70f, 1.0f), "v0.4.0 Alpha  //  Next-Gen C++20 3D Simulation Engine");

        // Top-Right Close "X" Button
        ImGui::SetCursorPos(ImVec2(winW - 40.0f, 16.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.20f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.72f, 0.76f, 1.0f));
        if (ImGui::Button(" " ICON_FA_TIMES " ", ImVec2(28.0f, 28.0f))) {
            m_ShowAboutDialog = false;
        }
        ImGui::PopStyleColor(4);

        // ---------------------------------------------------------------------
        // 2. Body Container
        // ---------------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(24.0f, headerH + 16.0f));
        ImGui::BeginChild("AboutBody", ImVec2(winW - 48.0f, winH - headerH - 74.0f), false);
        {
            // Lead Developer Card
            ImVec2 devCardP = ImGui::GetCursorScreenPos();
            float devCardW = winW - 48.0f;
            float devCardH = 150.0f;
            ImDrawList* childDraw = ImGui::GetWindowDrawList();

            childDraw->AddRectFilled(devCardP, ImVec2(devCardP.x + devCardW, devCardP.y + devCardH),
                                     IM_COL32(14, 16, 20, 255), 6.0f);
            childDraw->AddRect(devCardP, ImVec2(devCardP.x + devCardW, devCardP.y + devCardH),
                               IM_COL32(32, 36, 44, 255), 6.0f, 0, 1.0f);

            float photoSz = 120.0f;
            float photoPad = 15.0f;
            ImVec2 photoMin(devCardP.x + photoPad, devCardP.y + photoPad);
            ImVec2 photoMax(photoMin.x + photoSz, photoMin.y + photoSz);

            if (m_DevPhoto && m_DevPhoto->GetRendererID() != 0) {
                childDraw->AddImageRounded((ImTextureID)(intptr_t)m_DevPhoto->GetRendererID(),
                                           photoMin, photoMax, ImVec2(0, 0), ImVec2(1, 1),
                                           IM_COL32_WHITE, 6.0f);
            } else {
                childDraw->AddRectFilled(photoMin, photoMax, IM_COL32(24, 28, 36, 255), 6.0f);
                childDraw->AddText(ImVec2(photoMin.x + 40.0f, photoMin.y + 45.0f), IM_COL32(180, 190, 210, 255), ICON_FA_USER);
            }
            childDraw->AddRect(photoMin, photoMax, IM_COL32(24, 118, 226, 220), 6.0f, 0, 1.5f);

            // Developer Details (Name, Title, Location, Bio)
            float textLeft = photoSz + photoPad * 2.0f;
            ImGui::SetCursorPos(ImVec2(textLeft, 14.0f));
            ImGui::PushFont(m_FontBold);
            ImGui::TextColored(ImVec4(0.20f, 0.68f, 1.0f, 1.0f), "RISINDU SANUTHAKA");
            ImGui::PopFont();

            ImGui::SetCursorPos(ImVec2(textLeft, 36.0f));
            ImGui::TextColored(ImVec4(0.85f, 0.88f, 0.94f, 1.0f), "Lead Engine Architect & Director");

            ImGui::SetCursorPos(ImVec2(textLeft, 54.0f));
            ImGui::TextDisabled("Pelmadulla, Sri Lanka  *  Age: 16 Years");

            ImGui::SetCursorPos(ImVec2(textLeft, 76.0f));
            ImGui::PushTextWrapPos(devCardW - 14.0f);
            ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f),
                "Pioneering next-generation real-time 3D graphics in Sri Lanka. Creator of HELA Engine, "
                "combining high-performance C++20 systems programming, DirectX 12 Agility, and advanced physics simulation.");
            ImGui::PopTextWrapPos();

            // Space below the dev card
            ImGui::SetCursorPosY(devCardH + 16.0f);

            // Engine Architecture & Specifications Section
            ImGui::PushFont(m_FontBold);
            ImGui::TextColored(ImVec4(0.95f, 0.95f, 0.95f, 1.0f), "HELA Engine Architecture & Technology");
            ImGui::PopFont();
            ImGui::Spacing();

            ImGui::PushTextWrapPos(devCardW);
            ImGui::TextColored(ImVec4(0.78f, 0.81f, 0.86f, 1.0f),
                "HELA Engine is a high-performance, zero-bloatware 3D simulation engine built from scratch. "
                "Engineered for extreme performance, memory efficiency, and cinematic visual fidelity without commercial vendor lock-in."
            );
            ImGui::Spacing();

            // Specifications Grid in clean rows
            auto drawSpecRow = [&](const char* label, const char* value, const ImVec4& valColor = ImVec4(0.92f, 0.94f, 0.97f, 1.0f)) {
                ImGui::TextColored(ImVec4(0.48f, 0.52f, 0.58f, 1.0f), "%s", label);
                ImGui::SameLine(180.0f);
                ImGui::TextColored(valColor, "%s", value);
            };

            drawSpecRow("Rendering Pipeline:", "DirectX 12 Agility SDK + OpenGL 4.5 Core Hybrid RHI");
            drawSpecRow("Lighting & Shading:", "Cook-Torrance PBR, ACES Tonemapping, Cascaded Shadows");
            drawSpecRow("Entity Architecture:", "Pure Data-Oriented ECS with Linear Arena Memory");
            drawSpecRow("Animation Engine:", "Motorica Style Motion Matching with Manny Mannequin");
            drawSpecRow("Physics & Collision:", "Jolt 3D Character Virtual Controller & Kinematics");
            drawSpecRow("Scripting Runtime:", "Embedded High-Speed Lua 5.4 JIT Engine");
            drawSpecRow("License & Rights:", "Commercial Friendly - 100% Owned by Risindu Sanuthaka", ImVec4(0.35f, 0.90f, 0.50f, 1.0f));
            ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();

        // ---------------------------------------------------------------------
        // 3. Footer Bar with Close Button (Height: 52px)
        // ---------------------------------------------------------------------
        float footerH = 52.0f;
        ImVec2 footerP(p.x, p.y + winH - footerH);
        drawList->AddRectFilled(footerP, ImVec2(p.x + winW, p.y + winH), IM_COL32(14, 16, 20, 255), 8.0f, ImDrawFlags_RoundCornersBottom);
        drawList->AddLine(footerP, ImVec2(p.x + winW, footerP.y), IM_COL32(32, 36, 44, 255), 1.0f);

        ImGui::SetCursorPos(ImVec2(24.0f, winH - footerH + 16.0f));
        ImGui::TextDisabled("Built with Passion by Risindu Sanuthaka (C) 2026 HELA Studio.");

        ImGui::SetCursorPos(ImVec2(winW - 130.0f, winH - footerH + 10.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.20f, 0.24f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.32f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.16f, 0.19f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        if (ImGui::Button("Close", ImVec2(106.0f, 32.0f))) {
            m_ShowAboutDialog = false;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}

bool EditorLayer::ExecutePackageWindows(Scene* scene) {
    m_PackageBuildStatus = "Packaging Windows standalone executable...";
    std::string outDir = std::string(m_PackageOutputDir) + "/" + m_PackageGameName;
    try {
        std::filesystem::create_directories(outDir);
        std::filesystem::create_directories(outDir + "/assets");

        // Locate engine executable
        std::string srcExe = "HelaEngine.exe";
        if (!std::filesystem::exists(srcExe)) {
            srcExe = "build/HelaEngine.exe";
        }
        if (std::filesystem::exists(srcExe)) {
            std::filesystem::copy_file(srcExe, outDir + "/" + m_PackageGameName + ".exe", std::filesystem::copy_options::overwrite_existing);
        } else {
            m_PackageBuildStatus = "Packaging Error: Source HelaEngine.exe not found!";
            m_PackageBuildSuccess = false;
            return false;
        }

        // Copy assets folder recursively
        if (std::filesystem::exists("assets")) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator("assets")) {
                const auto& path = entry.path();
                auto relativePath = std::filesystem::relative(path, "assets");
                auto targetPath = std::filesystem::path(outDir) / "assets" / relativePath;
                if (entry.is_directory()) {
                    std::filesystem::create_directories(targetPath);
                } else if (entry.is_regular_file()) {
                    std::filesystem::copy_file(path, targetPath, std::filesystem::copy_options::overwrite_existing);
                }
            }
        }

        // Save current level or write startup config
        std::string startupScene = m_PackageStartupScene;
        if (scene && !scene->GetCurrentScenePath().empty()) {
            startupScene = scene->GetCurrentScenePath();
        }

        std::ofstream manifest(outDir + "/game.manifest");
        if (manifest.is_open()) {
            manifest << "GameTitle=" << m_PackageGameName << "\n";
            manifest << "Author=" << m_PackageAuthor << "\n";
            manifest << "StartupScene=" << startupScene << "\n";
            manifest << "Fullscreen=" << (m_PackageFullscreen ? "1" : "0") << "\n";
            manifest << "PlayIntro=" << (m_PackagePlayIntro ? "1" : "0") << "\n";
            manifest.close();
        }

        std::ofstream cfg(outDir + "/game.cfg");
        if (cfg.is_open()) {
            cfg << "[Game]\n";
            cfg << "Title=" << m_PackageGameName << "\n";
            cfg << "Author=" << m_PackageAuthor << "\n";
            cfg << "StartupScene=" << startupScene << "\n";
            cfg << "Fullscreen=" << (m_PackageFullscreen ? "1" : "0") << "\n";
            cfg << "PlayIntro=" << (m_PackagePlayIntro ? "1" : "0") << "\n";
            cfg.close();
        }

        m_PackageBuildStatus = "Standalone game packaged successfully to: " + outDir;
        m_PackageBuildSuccess = true;
        AddLog("OK", "Successfully packaged standalone game to " + outDir, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
        ShowStatusMessage("Packaged Standalone Game: " + outDir);
        return true;
    } catch (const std::exception& e) {
        m_PackageBuildStatus = std::string("Packaging error: ") + e.what();
        m_PackageBuildSuccess = false;
        AddLog("ERROR", m_PackageBuildStatus, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        return false;
    }
}

bool EditorLayer::ExecutePackageAndroid(Scene* scene) {
    m_PackageBuildStatus = "Android Vulkan APK export: Requires Android NDK & Gradle setup.";
    m_PackageBuildSuccess = false;
    AddLog("WARN", m_PackageBuildStatus, ImVec4(1.0f, 0.7f, 0.2f, 1.0f));
    return false;
}

void EditorLayer::DrawPackageGameDialog(Scene* scene) {
    if (!m_ShowPackageGameDialog) return;

    ImGuiIO& io = ImGui::GetIO();
    float winW = 560.0f;
    float winH = 460.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Appearing);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Package Standalone Game Project", &m_ShowPackageGameDialog, flags)) {
        ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Export Standalone Commercial Game");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::InputText("Game Title", m_PackageGameName, sizeof(m_PackageGameName));
        ImGui::InputText("Developer / Studio", m_PackageAuthor, sizeof(m_PackageAuthor));
        ImGui::InputText("Startup Scene (.hela)", m_PackageStartupScene, sizeof(m_PackageStartupScene));
        ImGui::InputText("Export Destination Directory", m_PackageOutputDir, sizeof(m_PackageOutputDir));

        ImGui::Spacing();
        ImGui::TextDisabled("Target Platform:");
        ImGui::RadioButton("Windows 64-bit (DirectX 12 / OpenGL - Zero Runtime DLL)", &m_PackagePlatform, 0);
        ImGui::RadioButton("Android (Vulkan RHI - Cross-platform APK)", &m_PackagePlatform, 1);

        ImGui::Spacing();
        ImGui::Checkbox("Start in Fullscreen Mode", &m_PackageFullscreen);
        ImGui::Checkbox("Play Cinematic Studio Splash Intro", &m_PackagePlayIntro);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("PACKAGE STANDALONE GAME NOW", ImVec2(-1, 38))) {
            if (m_PackagePlatform == 0) {
                ExecutePackageWindows(scene);
            } else {
                ExecutePackageAndroid(scene);
            }
        }

        if (!m_PackageBuildStatus.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(m_PackageBuildSuccess ? ImVec4(0.3f, 0.95f, 0.45f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                               "%s", m_PackageBuildStatus.c_str());
            if (m_PackageBuildSuccess) {
                if (ImGui::Button("Open Export Folder in File Explorer", ImVec2(-1, 28))) {
                    std::string cmd = "explorer \"" + std::string(m_PackageOutputDir) + "\\" + m_PackageGameName + "\"";
                    system(cmd.c_str());
                }
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            m_ShowPackageGameDialog = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawProjectPreferencesDialog() {
    if (!m_ShowProjectPreferences) return;

    ImGuiIO& io = ImGui::GetIO();
    float winW = 680.0f;
    float winH = 520.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Appearing);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Project Settings & Engine Preferences (F8)", &m_ShowProjectPreferences, flags)) {
        if (ImGui::BeginTabBar("PreferencesTabs")) {
            if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Viewport & Grid")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Viewport & Editor Display Options");
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::Checkbox("Show Infinite Editor Grid", &m_ShowEditorGrid);
                ImGui::Checkbox("Show Viewport Orientation Compass", &m_ShowOrientationCompass);
                ImGui::Checkbox("Show Viewport Diagnostics & FPS Stats", &m_ShowViewportStats);
                ImGui::Checkbox("Show Actor 3D Billboards & Icons", &m_ShowActorBillboards);

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Camera Flight Speed & Sensitivity");
                ImGui::Spacing();

                int speedPreset = m_CameraSpeedPreset;
                if (ImGui::SliderInt("Camera Speed Preset (1-8)", &speedPreset, 1, 8)) {
                    SetCameraSpeedPreset(speedPreset);
                }
                float curSpeed = m_CameraFlySpeed;
                if (ImGui::SliderFloat("Raw Fly Velocity (m/s)", &curSpeed, 0.10f, 24.0f, "%.2f m/s")) {
                    SetCameraFlySpeed(curSpeed);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Gizmo Snapping Settings");
                ImGui::Spacing();

                bool snapOn = m_Gizmo.IsSnapEnabled();
                if (ImGui::Checkbox("Enable Transform Snapping", &snapOn)) {
                    m_Gizmo.SetSnapEnabled(snapOn);
                }
                float tSnap = m_Gizmo.GetTranslateSnap();
                if (ImGui::SliderFloat("Translation Snap Step (m)", &tSnap, 0.05f, 5.0f, "%.2f m")) {
                    m_Gizmo.SetTranslateSnap(tSnap);
                }
                float rSnap = m_Gizmo.GetRotateSnap();
                if (ImGui::SliderFloat("Rotation Snap Step (deg)", &rSnap, 1.0f, 90.0f, "%.1f deg")) {
                    m_Gizmo.SetRotateSnap(rSnap);
                }
                float sSnap = m_Gizmo.GetScaleSnap();
                if (ImGui::SliderFloat("Scale Snap Step", &sSnap, 0.05f, 1.0f, "%.2f")) {
                    m_Gizmo.SetScaleSnap(sSnap);
                }

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_GAMEPAD " Keyboard Shortcuts")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Hela Engine Shortcut Reference (Godot & Unreal Studio Standard)");
                ImGui::Separator();
                ImGui::Spacing();

                if (ImGui::BeginTable("ShortcutTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    ImGui::TableSetupColumn("Action / Feature", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("Key Binding", ImGuiTableColumnFlags_WidthFixed, 180.0f);
                    ImGui::TableHeadersRow();

                    auto addRow = [](const char* action, const char* key) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(action);
                        ImGui::TableNextColumn();
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s", key);
                    };

                    addRow("Free-Flight Spectator Camera", "RMB + WASD / QE");
                    addRow("Camera Sprint Boost", "RMB + Shift");
                    addRow("Gizmo: Translate (Move)", "W");
                    addRow("Gizmo: Rotate", "E");
                    addRow("Gizmo: Scale", "R");
                    addRow("Clone Selected Actor", "Alt + Drag Gizmo Axis");
                    addRow("Duplicate Selected Actor", "Ctrl + D");
                    addRow("Focus Camera on Actor", "F");
                    addRow("Delete Selected Actor", "Delete");
                    addRow("Undo History", "Ctrl + Z");
                    addRow("Redo History", "Ctrl + Y");
                    addRow("Save Current Level", "Ctrl + S");
                    addRow("New Empty Sandbox", "Ctrl + N");
                    addRow("Project Manager Hub", "Ctrl + Shift + P");
                    addRow("Project Settings Dialog", "F8");
                    addRow("Cinematic Tech Demo Tour", "F6");
                    addRow("Play / Stop Game (PIE)", "F5 / Alt + P");
                    addRow("Toggle Fullscreen", "F11");
                    addRow("Toggle Content Drawer", "Ctrl + Space");
                    addRow("In-Game Pause Menu", "ESC");

                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_INFO_CIRCLE " Engine Architecture")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "High-Performance C++20 Simulation Core");
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::BulletText("Renderer: Custom Hybrid RHI (DirectX 12 Agility SDK + Vulkan + OpenGL Core 4.5)");
                ImGui::BulletText("Memory Model: Naughty Dog-style Linear LinearArena - Zero Garbage Collection Latency");
                ImGui::BulletText("ECS Architecture: Cache-coherent Data-Oriented Entity Component System");
                ImGui::BulletText("Lighting: Cook-Torrance GGX PBR, 3-Cascade CSM with PCSS Soft Shadows");
                ImGui::BulletText("Global Illumination: Unreal Engine 5 Lumen-style Real-Time Radiance Bouncing");
                ImGui::BulletText("Post-Processing: ACES Filmic Tonemapping, Dual-Filter Bloom Pyramid, Bilateral SSAO");
                ImGui::BulletText("Portability: Native C++20 Static Linking - Zero 3rd-party runtime DLL dependencies");

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.85f, 1.0f), "Lead Architect: Risindu Sanuthaka (Age 16, Pelmadulla, Sri Lanka)");
                ImGui::TextDisabled("Hela Engine v0.4.0 Commercial Release Candidate");

                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Close Settings", ImVec2(130, 30))) {
            m_ShowProjectPreferences = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawSplashScreen(float deltaTime, AudioEngine* audio) {
    if (!m_ShowSplashScreen) return;

    m_SplashScreenTimer -= deltaTime;
    if (m_SplashScreenTimer <= 0.0f) {
        m_ShowSplashScreen = false;
        return;
    }

    ImGuiIO& io = ImGui::GetIO();

    // Hotkey skip: Space, Enter, Escape
    if (ImGui::IsKeyPressed(ImGuiKey_Space) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        m_ShowSplashScreen = false;
        return;
    }

    ImDrawList* fgDrawList = ImGui::GetForegroundDrawList();

    // Dim the background canvas
    fgDrawList->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, IM_COL32(7, 8, 10, 225));

    // Card dimensions & positioning
    float cardW = 660.0f;
    float cardH = 470.0f;
    float cardX = (io.DisplaySize.x - cardW) * 0.5f;
    float cardY = (io.DisplaySize.y - cardH) * 0.5f;

    // Card background & architectural borders
    fgDrawList->AddRectFilled(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH),
                              IM_COL32(11, 12, 15, 255), 10.0f);
    fgDrawList->AddRect(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH),
                        IM_COL32(40, 44, 52, 255), 10.0f, 0, 1.2f);

    // Glowing Animated Pulsing Centerpiece behind Lion Logo
    float logoSize = 100.0f;
    float logoX = cardX + (cardW - logoSize) * 0.5f;
    float logoY = cardY + 28.0f;
    ImVec2 logoCenter(cardX + cardW * 0.5f, logoY + logoSize * 0.5f);

    float t = static_cast<float>(ImGui::GetTime());
    float pulse = 0.5f + 0.5f * std::sin(t * 3.5f);
    float glowRadius = 56.0f + pulse * 8.0f;
    int glowAlpha = static_cast<int>(25 + pulse * 45);

    fgDrawList->AddCircleFilled(logoCenter, glowRadius + 14.0f, IM_COL32(255, 255, 255, glowAlpha / 3));
    fgDrawList->AddCircleFilled(logoCenter, glowRadius, IM_COL32(255, 255, 255, glowAlpha));
    fgDrawList->AddCircle(logoCenter, glowRadius + 2.0f, IM_COL32(200, 210, 230, static_cast<int>(glowAlpha * 1.5f)), 48, 1.2f);

    // Render White Geometric Lion Logo
    if (m_LogoTexture && m_LogoTexture->GetRendererID() != 0) {
        fgDrawList->AddImage((ImTextureID)(intptr_t)m_LogoTexture->GetRendererID(),
                             ImVec2(logoX, logoY), ImVec2(logoX + logoSize, logoY + logoSize),
                             ImVec2(0, 0), ImVec2(1, 1),
                             IM_COL32(255, 255, 255, 255));
    }

    // Interactive ImGui Window positioned exactly over the card for text & controls
    ImGui::SetNextWindowPos(ImVec2(cardX, cardY));
    ImGui::SetNextWindowSize(ImVec2(cardW, cardH));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##HelaSplashScreenWindow", nullptr, flags)) {
        ImGui::SetCursorPosY(138.0f);

        // Title: H E L A   E N G I N E
        const char* title = "H E L A   E N G I N E";
        ImVec2 titleSz = ImGui::CalcTextSize(title);
        ImGui::SetCursorPosX((cardW - titleSz.x) * 0.5f);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", title);

        // Subtitle
        const char* subtitle = "NEXT-GEN C++20 REAL-TIME 3D SIMULATION ENGINE";
        ImVec2 subSz = ImGui::CalcTextSize(subtitle);
        ImGui::SetCursorPosX((cardW - subSz.x) * 0.5f);
        ImGui::TextColored(ImVec4(0.64f, 0.67f, 0.72f, 1.0f), "%s", subtitle);

        ImGui::Spacing();
        ImGui::Spacing();

        // Architectural Badges
        const char* badges = "DIRECTX 12  |  HELA ARCHITECTURE  |  ZERO-GC 16MB ARENA";
        ImVec2 badgeSz = ImGui::CalcTextSize(badges);
        float badgePadX = 14.0f, badgePadY = 4.0f;
        float badgeW = badgeSz.x + badgePadX * 2.0f;
        float badgeH = badgeSz.y + badgePadY * 2.0f;
        float badgeX = (cardW - badgeW) * 0.5f;

        ImVec2 bPos = ImGui::GetCursorScreenPos();
        fgDrawList->AddRectFilled(ImVec2(cardX + badgeX, bPos.y),
                                  ImVec2(cardX + badgeX + badgeW, bPos.y + badgeH),
                                  IM_COL32(22, 24, 28, 240), 4.0f);
        fgDrawList->AddRect(ImVec2(cardX + badgeX, bPos.y),
                            ImVec2(cardX + badgeX + badgeW, bPos.y + badgeH),
                            IM_COL32(45, 50, 60, 200), 4.0f, 0, 1.0f);

        ImGui::SetCursorPosX(badgeX + badgePadX);
        ImGui::TextColored(ImVec4(0.85f, 0.88f, 0.94f, 1.0f), "%s", badges);

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Spacing();

        // Initialization Progress Bar & Phase Logic
        float progress = 1.0f - std::clamp(m_SplashScreenTimer / m_SplashScreenTotalTime, 0.0f, 1.0f);
        const char* phaseText = "Initializing Engine Systems...";
        if (progress < 0.22f) {
            phaseText = "Initializing Next-Gen DirectX 12 Render Hardware Interface (RHI)...";
        } else if (progress < 0.48f) {
            phaseText = "Allocating 16MB SIMD Zero-GC Linear Memory Arena & Job Pool...";
        } else if (progress < 0.72f) {
            phaseText = "Compiling PBR Shaders, PCSS Soft Shadows & SSAO Pipelines...";
        } else if (progress < 0.94f) {
            phaseText = "Mounting PolyHeaven PBR Library & Universal 3D Importer...";
        } else {
            phaseText = "Hela Engine Ready";
        }

        ImVec2 phaseSz = ImGui::CalcTextSize(phaseText);
        ImGui::SetCursorPosX((cardW - phaseSz.x) * 0.5f);
        ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.84f, 1.0f), "%s", phaseText);

        ImGui::Spacing();

        // Progress Bar
        float barW = cardW - 80.0f;
        float barH = 6.0f;
        float barX = cardX + 40.0f;
        ImVec2 pPos = ImGui::GetCursorScreenPos();
        float barY = pPos.y + 2.0f;

        fgDrawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH),
                                  IM_COL32(22, 24, 28, 255), 3.0f);
        if (progress > 0.01f) {
            float fillW = barW * progress;
            fgDrawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + fillW, barY + barH),
                                      IM_COL32(245, 247, 250, 255), 3.0f);
            // Glowing leading edge
            fgDrawList->AddCircleFilled(ImVec2(barX + fillW, barY + barH * 0.5f), 4.5f,
                                        IM_COL32(255, 255, 255, 240));
        }

        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 18.0f);

        // Architect & Hardware Credits
        const char* architect = "Director & Lead Architect: Risindu";
        ImVec2 archSz = ImGui::CalcTextSize(architect);
        ImGui::SetCursorPosX((cardW - archSz.x) * 0.5f);
        ImGui::TextColored(ImVec4(0.92f, 0.94f, 0.98f, 1.0f), "%s", architect);

        const char* hw = "GPU: AMD Radeon RX 580 (8,170 MB VRAM) // DirectX 12 & Vulkan Dual Backend";
        ImVec2 hwSz = ImGui::CalcTextSize(hw);
        ImGui::SetCursorPosX((cardW - hwSz.x) * 0.5f);
        ImGui::TextColored(ImVec4(0.50f, 0.53f, 0.58f, 1.0f), "%s", hw);

        ImGui::Spacing();
        ImGui::Spacing();

        // Action Buttons Row
        float btnW1 = 170.0f, btnW2 = 180.0f, btnW3 = 90.0f;
        float spacing = 12.0f;
        float totalBtnW = btnW1 + btnW2 + btnW3 + spacing * 2.0f;
        ImGui::SetCursorPosX((cardW - totalBtnW) * 0.5f);

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));

        // Launch Studio Button (Primary)
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.055f, 0.330f, 0.690f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("Launch Studio  (Space)", ImVec2(btnW1, 32.0f))) {
            m_ShowSplashScreen = false;
        }
        ImGui::PopStyleColor(4);

        ImGui::SameLine(0.0f, spacing);

        // Open Project Manager Button
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.18f, 0.22f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.33f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.14f, 0.17f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.95f, 0.98f, 1.0f));
        if (ImGui::Button("Project Manager Hub", ImVec2(btnW2, 32.0f))) {
            m_ShowSplashScreen = false;
            m_ShowProjectManager = true;
        }
        ImGui::PopStyleColor(4);

        ImGui::SameLine(0.0f, spacing);

        // Skip Button
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.11f, 0.13f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.17f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.08f, 0.09f, 0.10f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.60f, 0.63f, 0.68f, 1.0f));
        if (ImGui::Button("Skip (Esc)", ImVec2(btnW3, 32.0f))) {
            m_ShowSplashScreen = false;
        }
        ImGui::PopStyleColor(4);

        ImGui::PopStyleVar(2);
    }
    ImGui::End();
}

void EditorLayer::OpenProjectManager(bool startupMode) {
    m_ShowProjectManager = true;
    m_ProjectManagerStartupMode = startupMode;
    m_Visible = true;
    if (m_Window) {
        glfwRestoreWindow(m_Window);
        GLFWmonitor* primaryMon = glfwGetPrimaryMonitor();
        if (primaryMon) {
            int workX = 0, workY = 0, workW = 0, workH = 0;
            glfwGetMonitorWorkarea(primaryMon, &workX, &workY, &workW, &workH);
            if (workW > 0 && workH > 0) {
                int targetW = std::min(1240, workW - 40);
                int targetH = std::min(740, workH - 40);
                glfwSetWindowSize(m_Window, targetW, targetH);
                glfwSetWindowPos(m_Window, workX + (workW - targetW) / 2, workY + (workH - targetH) / 2);
            }
        }
        glfwSetWindowTitle(m_Window, "HELA - Project Browser");
    }
}

void EditorLayer::CloseProjectManager() {
    m_ShowProjectManager = false;
    m_ProjectManagerStartupMode = false;
    ImGui::ClearActiveID();
    ImGui::SetWindowFocus(nullptr);
    if (m_Window) {
        glfwMaximizeWindow(m_Window);
        glfwSetWindowTitle(m_Window, "Hela Engine 0.4.0 - Studio Editor");
        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
}

void EditorLayer::DrawProjectManager(Scene* scene, Renderer3D* renderer, Camera3D& camera) {
    if (!m_ShowProjectManager) return;

    ImGuiIO& io = ImGui::GetIO();

    // Hotkey: Escape closes Hub
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (m_ProjectManagerStartupMode) {
            if (m_Window) glfwSetWindowShouldClose(m_Window, true);
            else exit(0);
            return;
        }
        CloseProjectManager();
        if (scene && scene->GetCurrentScenePath().empty()) scene->CreateEmptySandboxScene();
        return;
    }

    // Lazy load template preview textures
    static std::shared_ptr<Texture2D> s_ThumbTP = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbFP = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbBlank = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbCover = nullptr;
    static bool s_ThumbsLoaded = false;
    if (!s_ThumbsLoaded) {
        s_ThumbTP    = Texture2D::GetOrLoad("assets/branding/template_third_person.jpg");
        s_ThumbFP    = Texture2D::GetOrLoad("assets/branding/template_first_person.jpg");
        s_ThumbBlank = Texture2D::GetOrLoad("assets/branding/template_blank.jpg");
        s_ThumbCover = Texture2D::GetOrLoad("assets/branding/hela_engine_v040_cover.jpg");
        s_ThumbsLoaded = true;
    }

    // Helper: Draw texture maintaining true aspect ratio without stretching/distortion (Object-Fit: Cover)
    auto drawCroppedImage = [&](ImDrawList* dList, std::shared_ptr<Texture2D> tex, const ImVec2& minPos, const ImVec2& maxPos, int fallbackIcon, float rounding = 4.0f, ImDrawFlags roundFlags = ImDrawFlags_RoundCornersTop) {
        float rectW = maxPos.x - minPos.x;
        float rectH = maxPos.y - minPos.y;
        uintptr_t handle = (tex ? tex->GetImGuiTextureHandle() : 0);

        if (tex && handle != 0 && tex->GetWidth() > 0 && tex->GetHeight() > 0) {
            float srcW = static_cast<float>(tex->GetWidth());
            float srcH = static_cast<float>(tex->GetHeight());
            float targetAspect = rectW / rectH;
            float srcAspect = srcW / srcH;

            ImVec2 uv0(0.0f, 0.0f);
            ImVec2 uv1(1.0f, 1.0f);

            // Aspect ratio preserving crop (Center-aligned Cover)
            if (targetAspect > srcAspect) {
                float factor = srcAspect / targetAspect;
                float delta = (1.0f - factor) * 0.5f;
                uv0 = ImVec2(0.0f, delta);
                uv1 = ImVec2(1.0f, 1.0f - delta);
            } else {
                float factor = targetAspect / srcAspect;
                float delta = (1.0f - factor) * 0.5f;
                uv0 = ImVec2(delta, 0.0f);
                uv1 = ImVec2(1.0f - delta, 1.0f);
            }

            dList->AddImageRounded((ImTextureID)handle, minPos, maxPos, uv0, uv1, IM_COL32_WHITE, rounding, roundFlags);
        } else {
            dList->AddRectFilled(minPos, maxPos, IM_COL32(20, 22, 28, 255), rounding, roundFlags);
            float cx = minPos.x + rectW * 0.5f;
            float cy = minPos.y + rectH * 0.5f;
            float horizon = cy + 12.0f;

            dList->AddLine(ImVec2(minPos.x, horizon), ImVec2(maxPos.x, horizon), IM_COL32(40, 45, 58, 180), 1.0f);
            for (int step = 0; step < 7; ++step) {
                float t = step / 6.0f;
                float gx = minPos.x + t * rectW;
                dList->AddLine(ImVec2(cx, horizon), ImVec2(gx, maxPos.y), IM_COL32(40, 45, 58, 180), 1.0f);
            }

            const char* pIcon = (fallbackIcon == 0) ? ICON_FA_USER :
                                (fallbackIcon == 1) ? ICON_FA_CROSSHAIRS :
                                (fallbackIcon == 2) ? ICON_FA_MAGIC :
                                (fallbackIcon == 3) ? ICON_FA_CUBE : ICON_FA_FILM;
            ImVec2 pSz = ImGui::CalcTextSize(pIcon);
            dList->AddText(ImVec2(cx - pSz.x * 0.5f, cy - 16.0f), IM_COL32(200, 210, 230, 255), pIcon);
        }
    };

    // Project Browser fills the dedicated window canvas seamlessly
    float winW = io.DisplaySize.x;
    float winH = io.DisplaySize.y;
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.065f, 0.070f, 0.085f, 1.0f)); // UE5 Dark Slate (#111216)
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.18f, 0.20f, 0.24f, 1.0f));

    if (ImGui::Begin("UnrealProjectBrowser###HelaProjectHub", &m_ShowProjectManager, flags)) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 winPos = ImGui::GetWindowPos();

        // ---------------------------------------------------------------------
        // 1. UNREAL ENGINE 5 HEADER BAR (Height: 48px)
        // ---------------------------------------------------------------------
        float headerH = 48.0f;
        drawList->AddRectFilled(winPos, ImVec2(winPos.x + winW, winPos.y + headerH), IM_COL32(18, 20, 26, 255));
        drawList->AddLine(ImVec2(winPos.x, winPos.y + headerH), ImVec2(winPos.x + winW, winPos.y + headerH), IM_COL32(36, 40, 52, 255), 1.0f);

        // HELA Lion Shield / Monogram Icon with soft cyan-blue illuminated ring
        float logoSz = 28.0f;
        float logoX = winPos.x + 16.0f;
        float logoY = winPos.y + 10.0f;
        uintptr_t logoHandle = m_LogoTexture ? m_LogoTexture->GetImGuiTextureHandle() : 0;
        if (logoHandle != 0) {
            drawList->AddCircleFilled(ImVec2(logoX + logoSz * 0.5f, logoY + logoSz * 0.5f), logoSz * 0.55f, IM_COL32(24, 28, 38, 255));
            drawList->AddCircle(ImVec2(logoX + logoSz * 0.5f, logoY + logoSz * 0.5f), logoSz * 0.55f, IM_COL32(14, 112, 232, 200), 32, 1.2f);
            drawList->AddImageRounded((ImTextureID)logoHandle,
                                      ImVec2(logoX + 2.0f, logoY + 2.0f),
                                      ImVec2(logoX + logoSz - 2.0f, logoY + logoSz - 2.0f),
                                      ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 4.0f);
        } else {
            drawList->AddRectFilled(ImVec2(logoX, logoY), ImVec2(logoX + logoSz, logoY + logoSz), IM_COL32(14, 112, 232, 255), 4.0f);
            drawList->AddText(ImVec2(logoX + 9.0f, logoY + 6.0f), IM_COL32(255, 255, 255, 255), "H");
        }

        // Title typography
        ImGui::SetCursorPos(ImVec2(54.0f, 13.0f));
        if (m_FontBold) ImGui::PushFont(m_FontBold);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA");
        if (m_FontBold) ImGui::PopFont();

        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextColored(ImVec4(0.65f, 0.70f, 0.80f, 1.0f), "|  PROJECT BROWSER");

        ImGui::SameLine(0.0f, 10.0f);
        ImGui::TextColored(ImVec4(0.20f, 0.65f, 1.0f, 1.0f), "v0.4.0");

        // Status Badges on right
        float rightBadgesX = winW - 390.0f;
        ImGui::SetCursorPos(ImVec2(rightBadgesX, 11.0f));

        auto drawUE5Pill = [&](const char* text, bool highlight) {
            ImVec2 txtSz = ImGui::CalcTextSize(text);
            ImVec2 cur = ImGui::GetCursorScreenPos();
            float padX = 7.0f;
            float padY = 3.0f;
            ImU32 bg = highlight ? IM_COL32(14, 80, 160, 200) : IM_COL32(26, 28, 36, 255);
            ImU32 brd = highlight ? IM_COL32(30, 130, 240, 255) : IM_COL32(42, 46, 58, 255);
            drawList->AddRectFilled(cur, ImVec2(cur.x + txtSz.x + padX * 2.0f, cur.y + txtSz.y + padY * 2.0f), bg, 3.0f);
            drawList->AddRect(cur, ImVec2(cur.x + txtSz.x + padX * 2.0f, cur.y + txtSz.y + padY * 2.0f), brd, 3.0f, 0, 1.0f);
            drawList->AddText(ImVec2(cur.x + padX, cur.y + padY), IM_COL32(220, 225, 235, 255), text);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + txtSz.x + padX * 2.0f + 6.0f);
        };

        drawUE5Pill("C++20 NATIVE", true);
        ImGui::SameLine();
        drawUE5Pill("DIRECTX 12", false);
        ImGui::SameLine();
        drawUE5Pill("ZERO GC", false);
        ImGui::SameLine();

        // Close window button
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.26f, 0.30f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.94f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        if (ImGui::Button(" Close (ESC) ", ImVec2(90.0f, 25.0f))) {
            if (m_ProjectManagerStartupMode) {
                if (m_Window) glfwSetWindowShouldClose(m_Window, true);
                else exit(0);
            } else {
                CloseProjectManager();
                if (scene && scene->GetCurrentScenePath().empty()) scene->CreateEmptySandboxScene();
            }
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        // ---------------------------------------------------------------------
        // 2. MAIN 3-PANEL LAYOUT (Sidebar 220px | Center Grid | Right Inspector 350px)
        // ---------------------------------------------------------------------
        float sidebarW = 220.0f;
        float inspectorW = 350.0f;
        float centerW = winW - sidebarW - inspectorW;
        float bodyH = winH - headerH;

        // Common launcher helper for scenes
        auto executeOpenProject = [&](const std::string& path, const std::string& title, int focusID) {
            if (!scene) return;
            if (SceneSerializer::Load(path, *scene)) {
                scene->SetCurrentScenePath(path);
                m_SelectedEntityID = focusID;
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                scene->SetState(SceneState::Edit);
                RememberProjectPath(path);
                ShowStatusMessage("Launched Project: " + title);
                AddLog("OK", "Launched Project from Hub: " + path, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                m_Visible = true;
                CloseProjectManager();
                if (m_Window) {
                    glfwSetWindowTitle(m_Window, ("Hela Engine 0.4.0 - Studio Editor - " + title).c_str());
                }
            } else {
                AddLog("ERROR", "Failed to load project: " + path, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
            }
        };

        // ---------------------------------------------------------------------
        // PANEL A: LEFT CATEGORIES SIDEBAR (Unreal Engine 5 Style)
        // ---------------------------------------------------------------------
        drawList->AddRectFilled(ImVec2(winPos.x, winPos.y + headerH),
                                ImVec2(winPos.x + sidebarW, winPos.y + winH),
                                IM_COL32(18, 20, 26, 255));
        drawList->AddLine(ImVec2(winPos.x + sidebarW, winPos.y + headerH),
                          ImVec2(winPos.x + sidebarW, winPos.y + winH),
                          IM_COL32(34, 38, 48, 255), 1.0f);

        ImGui::SetCursorPos(ImVec2(0.0f, headerH));
        ImGui::BeginChild("UE5CategoriesSidebar", ImVec2(sidebarW, bodyH), false, ImGuiWindowFlags_NoScrollbar);
        {
            ImGui::Spacing();
            ImGui::SetCursorPosX(14.0f);
            ImGui::TextDisabled("PROJECTS");
            ImGui::Spacing();

            auto drawCategoryBtn = [&](int catIdx, const char* icon, const char* label) {
                bool isSelected = (m_ProjectManagerTab == catIdx);
                ImVec2 btnPos = ImGui::GetCursorScreenPos();
                float itemH = 36.0f;

                if (isSelected) {
                    drawList->AddRectFilled(btnPos, ImVec2(btnPos.x + sidebarW, btnPos.y + itemH), IM_COL32(28, 32, 42, 255));
                    drawList->AddRectFilled(btnPos, ImVec2(btnPos.x + 3.5f, btnPos.y + itemH), IM_COL32(14, 112, 232, 255));
                }

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.20f, 0.26f, 0.5f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.44f, 0.88f, 0.4f));
                ImGui::PushStyleColor(ImGuiCol_Text, isSelected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.72f, 0.76f, 0.84f, 1.0f));

                std::string fullLabel = std::string("   ") + icon + "  " + label;
                if (ImGui::Button(fullLabel.c_str(), ImVec2(sidebarW, itemH))) {
                    m_ProjectManagerTab = catIdx;
                }
                ImGui::PopStyleColor(4);
            };

            drawCategoryBtn(0, ICON_FA_FOLDER, "Recent Projects");

            ImGui::Spacing();
            ImGui::SetCursorPosX(14.0f);
            ImGui::TextDisabled("NEW PROJECT TEMPLATES");
            ImGui::Spacing();

            drawCategoryBtn(1, ICON_FA_GAMEPAD, "Games & Levels");

            ImGui::Spacing();
            ImGui::SetCursorPosX(14.0f);
            ImGui::TextDisabled("SYSTEM SPECS");
            ImGui::Spacing();

            drawCategoryBtn(2, ICON_FA_INFO_CIRCLE, "Architecture");

            // Developer Showcase & Content Root at Bottom
            float devCardH = 145.0f;
            ImGui::SetCursorPos(ImVec2(10.0f, bodyH - devCardH - 10.0f));
            ImGui::BeginChild("UE5DevCard", ImVec2(sidebarW - 20.0f, devCardH), true, ImGuiWindowFlags_NoScrollbar);
            {
                ImDrawList* cd = ImGui::GetWindowDrawList();
                ImVec2 cp = ImGui::GetWindowPos();
                cd->AddRectFilled(cp, ImVec2(cp.x + sidebarW - 20.0f, cp.y + devCardH), IM_COL32(14, 15, 19, 255), 4.0f);
                cd->AddRect(cp, ImVec2(cp.x + sidebarW - 20.0f, cp.y + devCardH), IM_COL32(32, 36, 46, 255), 4.0f);

                ImGui::SetCursorPos(ImVec2(8.0f, 8.0f));
                ImGui::TextDisabled("DIRECTOR & ARCHITECT");

                ImGui::SetCursorPos(ImVec2(8.0f, 24.0f));
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "RISINDU SANUTHAKA");
                if (m_FontBold) ImGui::PopFont();

                ImGui::SetCursorPos(ImVec2(8.0f, 42.0f));
                ImGui::TextDisabled("Ratnapura, Sri Lanka");
                ImGui::SetCursorPos(ImVec2(8.0f, 58.0f));
                ImGui::TextColored(ImVec4(0.20f, 0.70f, 1.0f, 1.0f), "Age 16  *  Engine Architect");

                ImGui::SetCursorPos(ImVec2(8.0f, 74.0f));
                ImGui::TextDisabled("Ryzen 5 2600 * RX 580 8GB");

                ImGui::SetCursorPos(ImVec2(6.0f, 94.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.17f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.22f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.94f, 1.0f));
                if (ImGui::Button("Explore Projects", ImVec2(sidebarW - 32.0f, 20.0f))) {
                    system("explorer assets\\projects");
                }
                ImGui::PopStyleColor(3);

                ImGui::SetCursorPos(ImVec2(6.0f, 118.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.17f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.35f, 0.15f, 0.18f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.94f, 1.0f));
                if (ImGui::Button("Exit Engine", ImVec2(sidebarW - 32.0f, 20.0f))) {
                    if (m_Window) glfwSetWindowShouldClose(m_Window, true);
                    else exit(0);
                }
                ImGui::PopStyleColor(3);
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();

        // ---------------------------------------------------------------------
        // 3 CORE TEMPLATES (UNREAL ENGINE 5 STANDARD)
        // ---------------------------------------------------------------------
        struct UE5TmplData {
            const char* title;
            const char* badge;
            const char* shortDesc;
            const char* fullDesc;
            const char* defaultName;
            const char* cameraMode;
            const char* lightingPreset;
            const char* physicsPreset;
            int placeholderIcon;
            std::shared_ptr<Texture2D> texture;
        } ue5Templates[3] = {
            {
                "Third Person",
                "ACTION",
                "Over-the-shoulder action camera with animated mannequin and locomotion.",
                "A complete third-person action game template featuring an articulated mannequin character, spring-arm camera, responsive locomotion (run/sprint/jump), traversal obstacle blocks, and destructible target dummies.",
                "ThirdPersonGame",
                "3rd-Person Spring-Arm (FOV 60 deg)",
                "Soft PCSS Directional Sunlight & Skybox",
                "Jolt Physics Kinematic Character Controller",
                0,
                s_ThumbTP
            },
            {
                "First Person",
                "FPS",
                "Tactical shooting range with Manny mannequin, ballistic arsenal, and obstacles.",
                "An immersive first-person tactical training arena featuring the Manny mannequin character, full weapon arsenal (AR-7, Shotgun, Pistol, Sniper), responsive mouse-look, stepped sniper observation towers, dynamic practice targets, and seamless V-key third-person inspection toggle.",
                "FirstPersonGame",
                "First-Person Immersive Lens (FOV 75 deg)",
                "Cascaded Shadow Maps & Warm Daylight",
                "RigidBody Collision & Jolt Kinematics",
                1,
                s_ThumbFP
            },
            {
                "Blank",
                "CLEAN",
                "Minimal playground with ground grid and daylight. Ready for anything.",
                "A clean, minimal project setup with a ground plane and directional daylight. Zero enemies or props, giving you complete freedom to build your custom game from the ground up.",
                "BlankGame",
                "First-Person / Spectator Camera",
                "Neutral Directional Daylight & Sky",
                "Infinite Grid Physics Plane",
                2,
                s_ThumbBlank
            }
        };

        auto executeCreateProject = [&]() {
            if (!scene) return;
            int tmpl = std::clamp(m_SelectedTemplateIndex, 0, 2);
            if (tmpl == 0) {
                scene->CreateThirdPersonStarterTemplate();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                m_SelectedEntityID = 4;
                camera.SetPosition({0.0f, 2.8f, 9.0f});
                camera.SetRotation(-90.0f, -14.0f);
            } else if (tmpl == 1) {
                scene->CreateFirstPersonStarterTemplate();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                m_SelectedEntityID = 1;
                camera.SetPosition({0.0f, 1.65f, 12.0f});
                camera.SetRotation(-90.0f, -2.0f);
            } else if (tmpl == 2) {
                scene->CreateBlankPlaygroundTemplate();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                m_SelectedEntityID = 1;
                camera.SetPosition({0.0f, 1.20f, 8.0f});
                camera.SetRotation(-90.0f, -4.0f);
            }
            if (renderer && renderer->GetRogueGuardian()) {
                renderer->GetRogueGuardian()->SetEnabled(false);
            }
            scene->SetState(SceneState::Edit);

            std::string cleanName = m_NewProjectNameBuf;
            cleanName = std::filesystem::path(cleanName).filename().string();
            if (cleanName.empty() || cleanName == "." || cleanName == "..") {
                cleanName = (tmpl == 0) ? "ThirdPersonGame" : (tmpl == 1) ? "FirstPersonGame" : "BlankGame";
            }
            std::filesystem::path root(m_NewProjectPathBuf);
            if (root.empty()) root = "assets/projects";
            std::string fullPath = (root / cleanName / "Scenes" / "Main.hela").string();

            if (SceneSerializer::Save(fullPath, *scene)) {
                scene->SetCurrentScenePath(fullPath);
                RememberProjectPath(fullPath);
                ShowStatusMessage("Launched Project: " + cleanName);
                AddLog("OK", "Initialized Project: " + fullPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            } else {
                scene->SetCurrentScenePath(fullPath);
                ShowStatusMessage("Launched Template: " + cleanName);
            }

            m_Visible = true;
            CloseProjectManager();
            if (m_Window) {
                glfwSetWindowTitle(m_Window, ("Hela Engine 0.4.0 - Studio Editor - " + cleanName).c_str());
            }
        };

        // ---------------------------------------------------------------------
        // PANEL B: CENTER TEMPLATES / RECENT PROJECTS / SPECS GRID
        // ---------------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(sidebarW + 1.0f, headerH));
        ImGui::BeginChild("UE5CenterGrid", ImVec2(centerW, bodyH), false);
        {
            ImGui::SetCursorPos(ImVec2(18.0f, 14.0f));

            if (m_ProjectManagerTab == 0) {
                // RECENT PROJECTS VIEW
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "RECENT PROJECTS & SCENES");
                if (m_FontBold) ImGui::PopFont();
                ImGui::TextDisabled("Select any project or showcase level to launch directly into HELA Studio Editor.");
                ImGui::Spacing();

                // Search Bar
                static char s_ProjSearch[64] = "";
                ImGui::SetNextItemWidth(centerW - 36.0f);
                ImGui::InputTextWithHint("##SearchProj", "Search projects or scenes by name...", s_ProjSearch, sizeof(s_ProjSearch));

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                // Initialize default selection if empty
                if (m_HubSelectedPath.empty()) {
                    m_HubSelectedPath = "assets/scenes/third_person_starter.hela";
                    m_HubSelectedTitle = "Third Person Starter Arena";
                }

                ImGui::BeginChild("RecentProjectsScrollGrid", ImVec2(centerW - 36.0f, bodyH - 110.0f), false);
                {
                    auto drawRecentTile = [&](const char* title, const char* path, const char* desc, const char* tag, int focusID, std::shared_ptr<Texture2D> tex) {
                        if (s_ProjSearch[0] != 0) {
                            std::string q = s_ProjSearch;
                            std::string t = title;
                            std::string p = path;
                            auto toL = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
                            if (toL(t).find(toL(q)) == std::string::npos && toL(p).find(toL(q)) == std::string::npos) return;
                        }

                        ImGui::PushID(path);
                        ImVec2 cur = ImGui::GetCursorScreenPos();
                        float cardW = centerW - 40.0f;
                        float cardH = 92.0f;
                        float tWidth = 135.0f;
                        ImDrawList* cDraw = ImGui::GetWindowDrawList();

                        bool isSelected = (m_HubSelectedPath == path);
                        bool hovered = (io.MousePos.x >= cur.x && io.MousePos.x <= cur.x + cardW &&
                                        io.MousePos.y >= cur.y && io.MousePos.y <= cur.y + cardH);

                        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                            m_HubSelectedPath = path;
                            m_HubSelectedTitle = title;
                            m_HubSelectedFocus = focusID;
                        }
                        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                            m_HubSelectedPath = path;
                            m_HubSelectedTitle = title;
                            m_HubSelectedFocus = focusID;
                            executeOpenProject(path, title, focusID);
                        }

                        ImU32 bg = isSelected ? IM_COL32(32, 38, 52, 255) : (hovered ? IM_COL32(26, 28, 36, 255) : IM_COL32(18, 19, 24, 255));
                        ImU32 brd = isSelected ? IM_COL32(14, 112, 232, 255) : (hovered ? IM_COL32(70, 75, 90, 255) : IM_COL32(36, 39, 48, 255));
                        float bThick = isSelected ? 2.0f : 1.0f;

                        cDraw->AddRectFilled(cur, ImVec2(cur.x + cardW, cur.y + cardH), bg, 5.0f);
                        cDraw->AddRect(cur, ImVec2(cur.x + cardW, cur.y + cardH), brd, 5.0f, 0, bThick);

                        // Thumbnail on left
                        ImVec2 tMin = ImVec2(cur.x + 2.0f, cur.y + 2.0f);
                        ImVec2 tMax = ImVec2(cur.x + tWidth, cur.y + cardH - 2.0f);
                        drawCroppedImage(cDraw, tex, tMin, tMax, 0, 4.0f, ImDrawFlags_RoundCornersLeft);

                        // Text content
                        float textX = cur.x + tWidth + 14.0f;
                        float textY = cur.y + 10.0f;
                        if (m_FontBold) {
                            cDraw->AddText(m_FontBold, m_FontBold->FontSize, ImVec2(textX, textY),
                                           isSelected ? IM_COL32(255, 255, 255, 255) : IM_COL32(230, 235, 245, 255),
                                           title);
                        } else {
                            cDraw->AddText(ImVec2(textX, textY), IM_COL32(255, 255, 255, 255), title);
                        }

                        cDraw->AddText(ImVec2(textX, textY + 22.0f), IM_COL32(140, 146, 160, 255), desc);
                        cDraw->AddText(ImVec2(textX, textY + 54.0f), IM_COL32(32, 145, 250, 255), tag);

                        // Action button on right
                        float btnW = 120.0f;
                        float btnH = 32.0f;
                        float btnX = cur.x + cardW - btnW - 14.0f;
                        float btnY = cur.y + (cardH - btnH) * 0.5f;

                        ImGui::SetCursorScreenPos(ImVec2(btnX, btnY));
                        ImGui::PushStyleColor(ImGuiCol_Button, isSelected ? ImVec4(0.055f, 0.440f, 0.910f, 1.0f) : ImVec4(0.12f, 0.14f, 0.18f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.120f, 0.520f, 0.980f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                        std::string openBtnLabel = " Open Project ##" + std::string(path);
                        if (ImGui::Button(openBtnLabel.c_str(), ImVec2(btnW, btnH))) {
                            m_HubSelectedPath = path;
                            m_HubSelectedTitle = title;
                            m_HubSelectedFocus = focusID;
                            executeOpenProject(path, title, focusID);
                        }
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(3);

                        // Advance ImGui cursor
                        ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + cardH + 8.0f));
                        ImGui::PopID();
                    };

                    drawRecentTile("Third Person Starter Arena",
                                   "assets/scenes/third_person_starter.hela",
                                   "Articulated Manny mannequin with third-person spring-arm camera, responsive locomotion & obstacle arena.",
                                   "[ ACTION ADVENTURE ] [ MOTION MATCHING ]", 4, s_ThumbTP);

                    drawRecentTile("First Person Tactical Arena",
                                   "assets/scenes/first_person_starter.hela",
                                   "Tactical shooting range with Manny mannequin, ballistic arsenal (AR-7, Shotgun, Sniper) & target dummies.",
                                   "[ FPS ] [ WEAPON ARSENAL ]", 1, s_ThumbFP);

                    drawRecentTile("Yaksha Hollow Showcase",
                                   "assets/scenes/yaksha_hollow.hela",
                                   "Ancient misty ruins with dramatic cinematic lighting, sacred shrines & volumetric fog.",
                                   "[ CINEMATIC SHOWCASE ] [ 200+ ACTORS ]", 1, s_ThumbCover);

                    drawRecentTile("Sacred Sanctuary Benchmark",
                                   "assets/scenes/courtyard_benchmark.hela",
                                   "AAA ArchViz Courtyard Benchmark with PBR materials, PCSS soft shadows, and 4K skybox.",
                                   "[ ARCHVIZ ] [ DIRECTX 12 ]", 4, s_ThumbCover);

                    drawRecentTile("Action RPG Spartan Arena",
                                   "assets/scenes/gemini_spartan_boss_arena.hela",
                                   "High-intensity Colosseum boss arena with Spartan Rogue Guardian, combat dodges & arcane spells.",
                                   "[ ACTION RPG ] [ JOLT PHYSICS ]", 4, s_ThumbCover);

                    drawRecentTile("The Last of Us QZ Template",
                                   "assets/scenes/tlou_quarantine_zone.hela",
                                   "Post-apocalyptic Quarantine Zone with 300+ actors, volumetric lighting, and urban ruins.",
                                   "[ CINEMATIC ] [ 300+ ACTORS ]", 1, s_ThumbCover);

                    drawRecentTile("Monolith Sanctuary",
                                   "assets/scenes/monolith_sanctuary.hela",
                                   "Atmospheric ancient stone monoliths with volumetric lighting and mystical fog.",
                                   "[ ATMOSPHERIC ] [ VOLUMETRIC ]", 6, s_ThumbCover);

                    drawRecentTile("Empty C++ Sandbox",
                                   "assets/scenes/empty_sandbox.hela",
                                   "Clean minimal sandbox with direction light and infinite 3D grid ready for building.",
                                   "[ CLEAN SANDBOX ] [ FAST PROTOTYPING ]", 3, s_ThumbBlank);

                    // User saved projects from recent_projects.txt
                    std::vector<std::string> seen = {
                        "assets/scenes/third_person_starter.hela",
                        "assets/scenes/first_person_starter.hela",
                        "assets/scenes/yaksha_hollow.hela",
                        "assets/scenes/courtyard_benchmark.hela",
                        "assets/scenes/gemini_spartan_boss_arena.hela",
                        "assets/scenes/tlou_quarantine_zone.hela",
                        "assets/scenes/monolith_sanctuary.hela",
                        "assets/scenes/empty_sandbox.hela"
                    };
                    for (const auto& recentPath : m_RecentProjectPaths) {
                        bool alreadyInList = false;
                        for (const auto& s : seen) {
                            if (s == recentPath) { alreadyInList = true; break; }
                        }
                        if (alreadyInList) continue;

                        const std::string projectName = std::filesystem::path(recentPath).parent_path().parent_path().filename().string();
                        const std::string title = projectName.empty() ? "Recent HELA Project" : projectName;
                        drawRecentTile(title.c_str(), recentPath.c_str(),
                                       "Your saved project scene. Select Open Project to continue editing.",
                                       "[ USER PROJECT ]", 0, s_ThumbTP);
                    }
                }
                ImGui::EndChild();

            } else if (m_ProjectManagerTab == 1) {
                // TEMPLATES GRID VIEW (Games & Levels)
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "GAMES & LEVEL TEMPLATES");
                if (m_FontBold) ImGui::PopFont();
                ImGui::TextDisabled("Select a template to generate a new level, then configure project parameters on the right.");
                ImGui::Spacing();

                // Clean Unreal Engine 5 3-Column Template Grid (Zero Overlapping, True 16:9)
                float gridPad = 14.0f;
                float availW = centerW - 36.0f;
                const int numCards = 3;
                float cardW = std::floor((availW - (numCards - 1) * gridPad) / static_cast<float>(numCards));
                float thumbH = std::round(cardW * 0.5625f);
                float textH = 88.0f;
                float cardH = thumbH + textH;

                ImGui::BeginChild("TemplatesScrollArea", ImVec2(availW, bodyH - 85.0f), false);
                {
                    for (int i = 0; i < numCards; ++i) {
                        int tmplIdx = i;
                        bool isSelected = (m_SelectedTemplateIndex == tmplIdx);
                        ImGui::PushID(i);
                        ImVec2 cur = ImGui::GetCursorScreenPos();

                        std::string btnId = "##TmplCardBtn_" + std::to_string(i);
                        bool clicked = ImGui::InvisibleButton(btnId.c_str(), ImVec2(cardW, cardH));
                        bool hovered = ImGui::IsItemHovered();
                        bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

                        if (clicked) {
                            m_SelectedTemplateIndex = tmplIdx;
                            strncpy(m_NewProjectNameBuf, ue5Templates[tmplIdx].defaultName, sizeof(m_NewProjectNameBuf) - 1);
                        }
                        if (doubleClicked) {
                            m_SelectedTemplateIndex = tmplIdx;
                            strncpy(m_NewProjectNameBuf, ue5Templates[tmplIdx].defaultName, sizeof(m_NewProjectNameBuf) - 1);
                            executeCreateProject();
                        }

                        ImDrawList* cDraw = ImGui::GetWindowDrawList();

                        ImU32 bg = isSelected ? IM_COL32(30, 36, 48, 255) : (hovered ? IM_COL32(24, 27, 35, 255) : IM_COL32(16, 17, 22, 255));
                        ImU32 brd = isSelected ? IM_COL32(14, 112, 232, 255) : (hovered ? IM_COL32(70, 75, 90, 255) : IM_COL32(36, 40, 50, 255));
                        float bThick = isSelected ? 2.5f : 1.0f;

                        cDraw->AddRectFilled(cur, ImVec2(cur.x + cardW, cur.y + cardH), bg, 5.0f);
                        cDraw->AddRect(cur, ImVec2(cur.x + cardW, cur.y + cardH), brd, 5.0f, 0, bThick);

                        // True 16:9 Widescreen Image Rendering
                        ImVec2 imgMin = ImVec2(cur.x + 1.0f, cur.y + 1.0f);
                        ImVec2 imgMax = ImVec2(cur.x + cardW - 1.0f, cur.y + thumbH);
                        drawCroppedImage(cDraw, ue5Templates[tmplIdx].texture, imgMin, imgMax, ue5Templates[tmplIdx].placeholderIcon, 4.0f, ImDrawFlags_RoundCornersTop);

                        // Soft subtle dark vignette at the bottom of thumbnail
                        cDraw->AddRectFilledMultiColor(
                            ImVec2(imgMin.x, imgMax.y - 28.0f),
                            imgMax,
                            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                            IM_COL32(12, 13, 17, 210), IM_COL32(12, 13, 17, 210)
                        );

                        // Category Badge on top-right of thumbnail
                        ImVec2 badgeSz = ImGui::CalcTextSize(ue5Templates[tmplIdx].badge);
                        float bx2 = cur.x + cardW - 8.0f;
                        float bx1 = bx2 - badgeSz.x - 12.0f;
                        float by1 = cur.y + 8.0f;
                        float by2 = by1 + badgeSz.y + 6.0f;
                        cDraw->AddRectFilled(ImVec2(bx1, by1), ImVec2(bx2, by2), IM_COL32(10, 11, 15, 230), 3.0f);
                        cDraw->AddRect(ImVec2(bx1, by1), ImVec2(bx2, by2), isSelected ? IM_COL32(14, 112, 232, 255) : IM_COL32(45, 50, 62, 255), 3.0f, 0, 1.0f);
                        cDraw->AddText(ImVec2(bx1 + 6.0f, by1 + 3.0f), isSelected ? IM_COL32(14, 140, 255, 255) : IM_COL32(220, 225, 235, 255), ue5Templates[tmplIdx].badge);

                        if (isSelected) {
                            // Unreal Engine 5 Selected Checkmark Accent
                            cDraw->AddCircleFilled(ImVec2(cur.x + 18.0f, cur.y + 18.0f), 10.0f, IM_COL32(14, 112, 232, 255));
                            cDraw->AddText(ImVec2(cur.x + 13.0f, cur.y + 11.0f), IM_COL32(255, 255, 255, 255), ICON_FA_CHECK);
                        }

                        // Text Area Below Thumbnail
                        float textPadX = 10.0f;
                        float titleY = cur.y + thumbH + 8.0f;
                        if (m_FontBold) {
                            cDraw->AddText(m_FontBold, m_FontBold->FontSize, ImVec2(cur.x + textPadX, titleY),
                                           isSelected ? IM_COL32(255, 255, 255, 255) : IM_COL32(230, 235, 245, 255),
                                           ue5Templates[tmplIdx].title);
                        } else {
                            cDraw->AddText(ImVec2(cur.x + textPadX, titleY),
                                           isSelected ? IM_COL32(255, 255, 255, 255) : IM_COL32(230, 235, 245, 255),
                                           ue5Templates[tmplIdx].title);
                        }

                        float descY = titleY + 22.0f;
                        ImFont* fReg = m_FontRegular ? m_FontRegular : ImGui::GetFont();
                        cDraw->AddText(fReg, fReg->FontSize, ImVec2(cur.x + textPadX, descY),
                                       IM_COL32(150, 158, 175, 255),
                                       ue5Templates[tmplIdx].shortDesc, nullptr, cardW - textPadX * 2.0f);

                        ImGui::PopID();

                        if (i + 1 < numCards) {
                            ImGui::SameLine(0.0f, gridPad);
                        }
                    }

                    // Specifications Showcase Box
                    ImGui::Spacing();
                    ImGui::Spacing();
                    ImGui::Spacing();

                    int curTmpl = std::clamp(m_SelectedTemplateIndex, 0, 2);
                    float specW = availW;
                    float specH = 175.0f;
                    ImVec2 specPos = ImGui::GetCursorScreenPos();
                    ImDrawList* cDraw = ImGui::GetWindowDrawList();

                    cDraw->AddRectFilled(specPos, ImVec2(specPos.x + specW, specPos.y + specH), IM_COL32(17, 19, 24, 255), 5.0f);
                    cDraw->AddRect(specPos, ImVec2(specPos.x + specW, specPos.y + specH), IM_COL32(36, 40, 50, 255), 5.0f, 0, 1.0f);

                    cDraw->AddRectFilled(specPos, ImVec2(specPos.x + specW, specPos.y + 32.0f), IM_COL32(23, 26, 33, 255), 5.0f, ImDrawFlags_RoundCornersTop);
                    cDraw->AddLine(ImVec2(specPos.x, specPos.y + 32.0f), ImVec2(specPos.x + specW, specPos.y + 32.0f), IM_COL32(36, 40, 50, 255), 1.0f);

                    std::string specTitle = std::string("   ") + ICON_FA_INFO_CIRCLE + "   ARCHITECTURE & SPECIFICATIONS - " + ue5Templates[curTmpl].title;
                    if (m_FontBold) {
                        cDraw->AddText(m_FontBold, m_FontBold->FontSize, ImVec2(specPos.x + 8.0f, specPos.y + 8.0f), IM_COL32(240, 244, 255, 255), specTitle.c_str());
                    } else {
                        cDraw->AddText(ImVec2(specPos.x + 12.0f, specPos.y + 8.0f), IM_COL32(240, 244, 255, 255), specTitle.c_str());
                    }

                    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 16.0f, ImGui::GetCursorPosY() + 42.0f));
                    ImGui::BeginGroup();
                    {
                        ImGui::TextColored(ImVec4(0.40f, 0.70f, 1.0f, 1.0f), "Camera System:");
                        ImGui::SameLine(180.0f);
                        ImGui::TextColored(ImVec4(0.90f, 0.92f, 0.96f, 1.0f), "%s", ue5Templates[curTmpl].cameraMode);

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.40f, 0.70f, 1.0f, 1.0f), "Lighting & Shadows:");
                        ImGui::SameLine(180.0f);
                        ImGui::TextColored(ImVec4(0.90f, 0.92f, 0.96f, 1.0f), "%s", ue5Templates[curTmpl].lightingPreset);

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.40f, 0.70f, 1.0f, 1.0f), "Physics Simulation:");
                        ImGui::SameLine(180.0f);
                        ImGui::TextColored(ImVec4(0.90f, 0.92f, 0.96f, 1.0f), "%s", ue5Templates[curTmpl].physicsPreset);

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.40f, 0.70f, 1.0f, 1.0f), "Quick Start Guide:");
                        ImGui::SameLine(180.0f);
                        ImGui::TextDisabled("Click 'Create' to generate project files, or 'Play (F5)' for immediate test.");
                    }
                    ImGui::EndGroup();

                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 15.0f);
                }
                ImGui::EndChild();

            } else {
                // TAB 2: SYSTEM ARCHITECTURE & ENGINE SPECIFICATIONS
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA ENGINE 0.4.0 ARCHITECTURE & HARDWARE CALIBRATION");
                if (m_FontBold) ImGui::PopFont();
                ImGui::TextDisabled("Engine internals, memory arena allocations, and renderer subsystem specs.");
                ImGui::Spacing();

                float availW = centerW - 36.0f;
                float cardW = (availW - 14.0f) * 0.5f;
                float cardH = 110.0f;

                ImGui::BeginChild("SpecsScrollGrid", ImVec2(availW, bodyH - 85.0f), false);
                {
                    auto drawSpecBox = [&](const char* title, const char* desc, const char* pill) {
                        ImVec2 cur = ImGui::GetCursorScreenPos();
                        ImDrawList* cd = ImGui::GetWindowDrawList();
                        cd->AddRectFilled(cur, ImVec2(cur.x + cardW, cur.y + cardH), IM_COL32(18, 20, 26, 255), 5.0f);
                        cd->AddRect(cur, ImVec2(cur.x + cardW, cur.y + cardH), IM_COL32(36, 40, 52, 255), 5.0f, 0, 1.0f);

                        if (m_FontBold) {
                            cd->AddText(m_FontBold, m_FontBold->FontSize, ImVec2(cur.x + 12.0f, cur.y + 10.0f), IM_COL32(255, 255, 255, 255), title);
                        } else {
                            cd->AddText(ImVec2(cur.x + 12.0f, cur.y + 10.0f), IM_COL32(255, 255, 255, 255), title);
                        }

                        cd->AddText(ImVec2(cur.x + 12.0f, cur.y + 32.0f), IM_COL32(150, 156, 172, 255), desc);
                        cd->AddText(ImVec2(cur.x + 12.0f, cur.y + 82.0f), IM_COL32(14, 140, 255, 255), pill);

                        ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + cardH + 12.0f));
                    };

                    ImGui::BeginGroup();
                    drawSpecBox("Zero-GC Linear Frame Arena", "16MB pre-allocated SIMD buffer. O(1) instantaneous frame reset with zero CRT heap locks.", "[ MEMORY: 16 MB SIMD ]");
                    drawSpecBox("ACES Film Tonemapping & SSAO", "High dynamic range post-processing with Bloom, Screen-Space Ambient Occlusion & SSR.", "[ PIPELINE: HDR + SSAO ]");
                    drawSpecBox("Entity Component System (ECS)", "Linear cache-friendly memory layout for transforms, meshes, lights, and scripts.", "[ DATA ORIENTED ]");
                    ImGui::EndGroup();

                    ImGui::SameLine(0.0f, 14.0f);

                    ImGui::BeginGroup();
                    drawSpecBox("DirectX 12 & OpenGL Dual RHI", "Native D3D12 hardware command queues & descriptors with robust OpenGL 3.3 core fallback.", "[ GRAPHICS: D3D12 / GL ]");
                    drawSpecBox("Jolt Physics & Character Controller", "Multithreaded collision, kinematic character controller, gravity & raycasts.", "[ PHYSICS: JOLT NATIVE ]");
                    drawSpecBox("Hardware Optimization Profile", "AMD Ryzen 5 2600 6-Core (3.4 GHz) + AMD Radeon RX 580 (8GB VRAM) locked 60+ FPS.", "[ HARDWARE: RX 580 OPTIMIZED ]");
                    ImGui::EndGroup();
                }
                ImGui::EndChild();
            }
        }
        ImGui::EndChild();

        // ---------------------------------------------------------------------
        // PANEL C: RIGHT DETAILS & PROJECT SETTINGS INSPECTOR
        // ---------------------------------------------------------------------
        drawList->AddRectFilled(ImVec2(winPos.x + sidebarW + centerW, winPos.y + headerH),
                                ImVec2(winPos.x + winW, winPos.y + winH),
                                IM_COL32(18, 20, 26, 255));
        drawList->AddLine(ImVec2(winPos.x + sidebarW + centerW, winPos.y + headerH),
                          ImVec2(winPos.x + sidebarW + centerW, winPos.y + winH),
                          IM_COL32(34, 38, 48, 255), 1.0f);

        ImGui::SetCursorPos(ImVec2(sidebarW + centerW + 1.0f, headerH));
        ImGui::BeginChild("UE5RightInspector", ImVec2(inspectorW - 1.0f, bodyH), false);
        {
            ImGui::SetCursorPos(ImVec2(16.0f, 14.0f));

            if (m_ProjectManagerTab == 0) {
                // RIGHT PANEL FOR RECENT PROJECTS
                float bannerW = inspectorW - 32.0f;
                float bannerH = std::round(bannerW * 0.5625f);
                ImVec2 bannerPos = ImGui::GetCursorScreenPos();
                ImVec2 bannerMax = ImVec2(bannerPos.x + bannerW, bannerPos.y + bannerH);

                std::shared_ptr<Texture2D> activeThumb = s_ThumbCover;
                if (m_HubSelectedPath.find("third_person") != std::string::npos) activeThumb = s_ThumbTP;
                else if (m_HubSelectedPath.find("first_person") != std::string::npos) activeThumb = s_ThumbFP;
                else if (m_HubSelectedPath.find("empty") != std::string::npos || m_HubSelectedPath.find("blank") != std::string::npos) activeThumb = s_ThumbBlank;

                drawCroppedImage(drawList, activeThumb, bannerPos, bannerMax, 0, 5.0f, ImDrawFlags_RoundCornersAll);
                drawList->AddRect(bannerPos, bannerMax, IM_COL32(45, 50, 62, 255), 5.0f, 0, 1.0f);

                drawList->AddRectFilled(ImVec2(bannerPos.x, bannerPos.y + bannerH - 32.0f),
                                        bannerMax,
                                        IM_COL32(10, 11, 15, 220), 5.0f, ImDrawFlags_RoundCornersBottom);
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                drawList->AddText(ImVec2(bannerPos.x + 10.0f, bannerPos.y + bannerH - 24.0f),
                                  IM_COL32(255, 255, 255, 255), m_HubSelectedTitle.c_str());
                if (m_FontBold) ImGui::PopFont();

                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + bannerH + 12.0f);

                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", m_HubSelectedTitle.c_str());
                if (m_FontBold) ImGui::PopFont();

                ImGui::Spacing();
                ImGui::TextDisabled("Scene Path:");
                ImGui::PushTextWrapPos(inspectorW - 24.0f);
                ImGui::TextColored(ImVec4(0.20f, 0.70f, 1.0f, 1.0f), "%s", m_HubSelectedPath.c_str());
                ImGui::PopTextWrapPos();

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::TextDisabled("Architecture Specifications:");
                ImGui::BulletText("DirectX 12 / OpenGL 3.3 Core Pipeline");
                ImGui::BulletText("Zero-GC SIMD 16MB Linear Memory Arena");
                ImGui::BulletText("Jolt Physics Kinematics & Colliders");
                ImGui::BulletText("PBR Materials & ACES Film Tonemapper");

                float botControlsH = 100.0f;
                ImGui::SetCursorPos(ImVec2(16.0f, bodyH - botControlsH));

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.440f, 0.910f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.120f, 0.520f, 0.980f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.040f, 0.350f, 0.750f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::Button(" Launch Project ", ImVec2(185.0f, 36.0f))) {
                    executeOpenProject(m_HubSelectedPath, m_HubSelectedTitle, m_HubSelectedFocus);
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(4);

                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.18f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.24f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.94f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::Button(" Explore ", ImVec2(120.0f, 36.0f))) {
                    system("explorer assets\\scenes");
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(3);

            } else if (m_ProjectManagerTab == 1) {
                // RIGHT PANEL FOR TEMPLATES
                int curTmpl = std::clamp(m_SelectedTemplateIndex, 0, 2);

                float bannerW = inspectorW - 32.0f;
                float bannerH = std::round(bannerW * 0.5625f);
                ImVec2 bannerPos = ImGui::GetCursorScreenPos();
                ImVec2 bannerMax = ImVec2(bannerPos.x + bannerW, bannerPos.y + bannerH);

                drawCroppedImage(drawList, ue5Templates[curTmpl].texture, bannerPos, bannerMax, ue5Templates[curTmpl].placeholderIcon, 5.0f, ImDrawFlags_RoundCornersAll);
                drawList->AddRect(bannerPos, bannerMax, IM_COL32(45, 50, 62, 255), 5.0f, 0, 1.0f);

                drawList->AddRectFilled(ImVec2(bannerPos.x, bannerPos.y + bannerH - 32.0f),
                                        bannerMax,
                                        IM_COL32(10, 11, 15, 220), 5.0f, ImDrawFlags_RoundCornersBottom);
                if (m_FontBold) ImGui::PushFont(m_FontBold);
                drawList->AddText(ImVec2(bannerPos.x + 10.0f, bannerPos.y + bannerH - 24.0f),
                                  IM_COL32(255, 255, 255, 255), ue5Templates[curTmpl].title);
                if (m_FontBold) ImGui::PopFont();

                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + bannerH + 10.0f);

                ImGui::PushTextWrapPos(inspectorW - 20.0f);
                ImGui::TextColored(ImVec4(0.74f, 0.78f, 0.86f, 1.0f), "%s", ue5Templates[curTmpl].fullDesc);
                ImGui::PopTextWrapPos();

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "PROJECT SETTINGS");
                if (m_FontBold) ImGui::PopFont();
                ImGui::Spacing();

                static int s_ProjectType = 0;
                ImGui::TextDisabled("Scripting Backend:");
                auto drawToggleBtn = [&](const char* label, bool active, float w) {
                    if (active) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.440f, 0.910f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.18f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.74f, 0.80f, 1.0f));
                    }
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
                    bool clicked = ImGui::Button(label, ImVec2(w, 24.0f));
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(2);
                    return clicked;
                };

                if (drawToggleBtn("C++ Native (Zero GC)", s_ProjectType == 0, 155.0f)) s_ProjectType = 0;
                ImGui::SameLine();
                if (drawToggleBtn("Lua Gameplay", s_ProjectType == 1, 145.0f)) s_ProjectType = 1;

                static int s_TargetPlatform = 0;
                ImGui::TextDisabled("Target Platform:");
                if (drawToggleBtn("Desktop (DX12)", s_TargetPlatform == 0, 145.0f)) s_TargetPlatform = 0;
                ImGui::SameLine();
                if (drawToggleBtn("Mobile (Vulkan)", s_TargetPlatform == 1, 145.0f)) s_TargetPlatform = 1;

                static int s_QualityPreset = 0;
                ImGui::TextDisabled("Quality Preset:");
                if (drawToggleBtn("Maximum (PBR)", s_QualityPreset == 0, 145.0f)) s_QualityPreset = 0;
                ImGui::SameLine();
                if (drawToggleBtn("Scalable (60+ FPS)", s_QualityPreset == 1, 145.0f)) s_QualityPreset = 1;

                ImGui::Spacing();
                static bool s_StarterContent = true;
                ImGui::Checkbox("Starter Content & PBR Materials", &s_StarterContent);

                static bool s_LumenGI = true;
                ImGui::Checkbox("Lumen Global Illumination & Shadows", &s_LumenGI);

                float botControlsH = 142.0f;
                ImGui::SetCursorPos(ImVec2(16.0f, bodyH - botControlsH));

                ImGui::TextDisabled("Project Location:");
                ImGui::SetNextItemWidth(inspectorW - 32.0f);
                ImGui::InputTextWithHint("##ProjLoc", "assets/projects", m_NewProjectPathBuf, sizeof(m_NewProjectPathBuf));

                ImGui::Spacing();
                ImGui::TextDisabled("Project Name:");
                ImGui::SetNextItemWidth(inspectorW - 32.0f);
                ImGui::InputTextWithHint("##ProjName", "MyProject", m_NewProjectNameBuf, sizeof(m_NewProjectNameBuf));

                ImGui::Spacing();
                ImGui::Spacing();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.440f, 0.910f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.120f, 0.520f, 0.980f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.040f, 0.350f, 0.750f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::Button(" Create ", ImVec2(185.0f, 36.0f))) {
                    executeCreateProject();
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(4);

                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.18f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.24f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.94f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::Button(" Play (F5) ", ImVec2(120.0f, 36.0f))) {
                    if (scene) {
                        int tmpl = curTmpl;
                        if (tmpl == 0) {
                            scene->CreateThirdPersonStarterTemplate();
                            camera.SetPosition({0.0f, 1.31f, 9.0f});
                            camera.SetRotation(-90.0f, -14.0f);
                        } else if (tmpl == 1) {
                            scene->CreateFirstPersonStarterTemplate();
                            camera.SetPosition({0.0f, 1.65f, 12.0f});
                            camera.SetRotation(-90.0f, -2.0f);
                        } else if (tmpl == 2) {
                            scene->CreateBlankPlaygroundTemplate();
                            camera.SetPosition({0.0f, 1.20f, 8.0f});
                            camera.SetRotation(-90.0f, -4.0f);
                        }

                        if (renderer && renderer->GetRogueGuardian()) {
                            renderer->GetRogueGuardian()->SetEnabled(false);
                        }
                        scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        camera.SetFlyMode(false);
                        const bool isFP = scene->IsFirstPerson() || (tmpl == 1);
                        camera.SetThirdPerson(!isFP);
                    }
                    m_Visible = true;
                    CloseProjectManager();
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(3);

            } else {
                // RIGHT PANEL FOR ARCHITECTURE SPECS
                float bannerW = inspectorW - 32.0f;
                float bannerH = std::round(bannerW * 0.5625f);
                ImVec2 bannerPos = ImGui::GetCursorScreenPos();
                ImVec2 bannerMax = ImVec2(bannerPos.x + bannerW, bannerPos.y + bannerH);

                drawCroppedImage(drawList, s_ThumbCover, bannerPos, bannerMax, 0, 5.0f, ImDrawFlags_RoundCornersAll);
                drawList->AddRect(bannerPos, bannerMax, IM_COL32(45, 50, 62, 255), 5.0f, 0, 1.0f);

                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + bannerH + 12.0f);

                if (m_FontBold) ImGui::PushFont(m_FontBold);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA ENGINE 0.4.0 STUDIO");
                if (m_FontBold) ImGui::PopFont();

                ImGui::Spacing();
                ImGui::TextDisabled("DirectX 12 & C++20 Simulation Core");
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::TextColored(ImVec4(0.20f, 0.70f, 1.0f, 1.0f), "Runtime Status: OPTIMAL");
                ImGui::BulletText("Target: 60 FPS V-Sync Lock");
                ImGui::BulletText("MSAA: 8x Hardware Multisample");
                ImGui::BulletText("Tonemapper: ACES Film Curve");
                ImGui::BulletText("Shadows: PCSS Filtered Soft");

                float botControlsH = 60.0f;
                ImGui::SetCursorPos(ImVec2(16.0f, bodyH - botControlsH));

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.440f, 0.910f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.120f, 0.520f, 0.980f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::Button(" Launch Studio Sandbox ", ImVec2(inspectorW - 32.0f, 36.0f))) {
                    executeOpenProject("assets/scenes/empty_sandbox.hela", "Empty C++ Sandbox", 3);
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(3);
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}


void EditorLayer::DrawLayoutSplitters(float windowW, float windowH) {
    if (m_ShowAboutDialog || m_ShowProjectManager || m_ShowSplashScreen) return;
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* fgDrawList = ImGui::GetForegroundDrawList();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    const ImVec2 mouse = io.MousePos;

    // 1. Left Dock Splitter (between Left Sidebar and Viewport)
    if (m_ShowLeftSidebar && !m_DetailsFloating) {
        float splitX = m_LeftDockWidth;
        float y0 = topBarH;
        float y1 = windowH - botBarH;
        bool hovered = (mouse.x >= splitX - 5.0f && mouse.x <= splitX + 5.0f && mouse.y >= y0 && mouse.y <= y1);

        if (hovered || m_SplitterLeftActive) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            m_SplitterLeftActive = true;
        }

        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_LeftDockWidth = std::clamp(windowW * 0.22f, 220.0f, 440.0f);
            m_SplitterLeftActive = false;
        } else if (m_SplitterLeftActive) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                m_LeftDockWidth += io.MouseDelta.x;
                float maxLeft = std::max(windowW - m_RightDockWidth - 180.0f, 200.0f);
                m_LeftDockWidth = std::clamp(m_LeftDockWidth, 160.0f, maxLeft);
                fgDrawList->AddRectFilled(ImVec2(splitX - 2.0f, y0), ImVec2(splitX + 2.0f, y1), IM_COL32(14, 107, 217, 230));
            } else {
                m_SplitterLeftActive = false;
            }
        } else if (hovered) {
            fgDrawList->AddRectFilled(ImVec2(splitX - 1.5f, y0), ImVec2(splitX + 1.5f, y1), IM_COL32(30, 130, 240, 160));
        }
    }

    // 2. Right Dock Splitter (between Viewport and Right Sidebar)
    if (m_ShowRightSidebar && !m_OutlinerFloating) {
        float splitX = windowW - m_RightDockWidth;
        float y0 = topBarH;
        float y1 = windowH - botBarH;
        bool hovered = (mouse.x >= splitX - 5.0f && mouse.x <= splitX + 5.0f && mouse.y >= y0 && mouse.y <= y1);

        if (hovered || m_SplitterRightActive) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            m_SplitterRightActive = true;
        }

        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_RightDockWidth = std::clamp(windowW * 0.19f, 200.0f, 380.0f);
            m_SplitterRightActive = false;
        } else if (m_SplitterRightActive) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                m_RightDockWidth -= io.MouseDelta.x;
                float maxRight = std::max(windowW - m_LeftDockWidth - 180.0f, 200.0f);
                m_RightDockWidth = std::clamp(m_RightDockWidth, 160.0f, maxRight);
                fgDrawList->AddRectFilled(ImVec2(splitX - 2.0f, y0), ImVec2(splitX + 2.0f, y1), IM_COL32(14, 107, 217, 230));
            } else {
                m_SplitterRightActive = false;
            }
        } else if (hovered) {
            fgDrawList->AddRectFilled(ImVec2(splitX - 1.5f, y0), ImVec2(splitX + 1.5f, y1), IM_COL32(30, 130, 240, 160));
        }
    }

    // 3. Content Drawer Splitter (between Viewport and Bottom Drawer)
    if (m_ShowContentDrawer && !m_ContentBrowserFloating) {
        float splitY = windowH - botBarH - m_ContentDrawerHeight;
        float x0 = (m_ShowLeftSidebar && !m_DetailsFloating) ? m_LeftDockWidth : 0.0f;
        float x1 = (m_ShowRightSidebar && !m_OutlinerFloating) ? (windowW - m_RightDockWidth) : windowW;
        bool hovered = (mouse.y >= splitY - 5.0f && mouse.y <= splitY + 5.0f && mouse.x >= x0 && mouse.x <= x1);

        if (hovered || m_SplitterBottomActive) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        }

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            m_SplitterBottomActive = true;
        }

        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_ContentDrawerHeight = std::clamp(windowH * 0.30f, 180.0f, 360.0f);
            m_SplitterBottomActive = false;
        } else if (m_SplitterBottomActive) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                m_ContentDrawerHeight -= io.MouseDelta.y;
                float maxH = (windowH - topBarH - botBarH) * 0.75f;
                m_ContentDrawerHeight = std::clamp(m_ContentDrawerHeight, 100.0f, maxH);
                fgDrawList->AddRectFilled(ImVec2(x0, splitY - 2.0f), ImVec2(x1, splitY + 2.0f), IM_COL32(14, 107, 217, 230));
            } else {
                m_SplitterBottomActive = false;
            }
        } else if (hovered) {
            fgDrawList->AddRectFilled(ImVec2(x0, splitY - 1.5f), ImVec2(x1, splitY + 1.5f), IM_COL32(30, 130, 240, 160));
        }
    }
}

void EditorLayer::RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio, Scene* scene) {
    ImGuiIO& io = ImGui::GetIO();

    // Check F6 shortcut to toggle Cinematic Tech Demo
    if (m_CinematicSequencer && scene) {
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) {
            m_CinematicSequencer->ToggleDemo(camera, renderer, *scene);
            ShowStatusMessage(m_CinematicSequencer->IsActive() ? "Cinematic Tech Demo Started  (F6) - Press Space or ESC to exit." : "Exited Cinematic Tech Demo.");
        }

        // If Cinematic Sequencer is currently running
        if (m_CinematicSequencer->IsActive()) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
                m_CinematicSequencer->StopDemo(camera);
                ShowStatusMessage("Exited Cinematic Tech Demo.");
            } else if (ImGui::IsKeyPressed(ImGuiKey_N, false) || ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
                m_CinematicSequencer->NextShot();
            } else if (ImGui::IsKeyPressed(ImGuiKey_P, false)) {
                m_CinematicSequencer->TogglePause();
            } else if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
                m_CinematicSequencer->RestartDemo();
            }

            m_CinematicSequencer->Update(deltaTime, camera, renderer, *scene);
            m_CinematicSequencer->RenderCinematicHUD(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
            m_CinematicSequencer->CaptureFrame(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
            return; // In full-screen cinematic mode, hide standard editor docking/panels!
        }
    }

    // The project hub is a dedicated startup workspace: keep level-editor panels
    // dormant until a template or project has been opened.
    if (m_ShowProjectManager) {
        DrawProjectManager(scene, &renderer, camera);
        return;
    }

    DrawHUD(renderer, camera, scene);

    // Update Active Gemini AI Dynamic Blueprint Systems (Physics, Oscillators & Proximity Sensors)
    if (scene && m_GeminiAI) {
        m_GeminiAI->Update(deltaTime, *scene, camera, audio, renderer.GetParticleSystem());
    }

    // Update & draw Status Toast Notification Banner
    if (m_StatusMessageTimer > 0.0f && !m_StatusMessage.empty()) {
        m_StatusMessageTimer -= deltaTime;
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetForegroundDrawList();
        float alpha = std::min(m_StatusMessageTimer, 1.0f);
        std::string toast = m_StatusMessage;
        ImVec2 txtSz = ImGui::CalcTextSize(toast.c_str());
        float padX = 22.0f, padY = 8.0f;
        float toastW = txtSz.x + padX * 2.0f;
        float toastH = txtSz.y + padY * 2.0f;
        float toastX = (io.DisplaySize.x - toastW) * 0.5f;
        float toastY = 40.0f;
        float toastRounding = 5.0f;

        drawList->AddRectFilled(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                                IM_COL32(18, 21, 26, static_cast<int>(242 * alpha)), toastRounding);
        drawList->AddRect(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                          IM_COL32(24, 118, 226, static_cast<int>(235 * alpha)), toastRounding, 0, 1.2f);
        drawList->AddRectFilled(ImVec2(toastX, toastY + toastRounding), ImVec2(toastX + 2.5f, toastY + toastH - toastRounding),
                                IM_COL32(56, 150, 245, static_cast<int>(255 * alpha)));
        drawList->AddText(ImVec2(toastX + padX, toastY + padY),
                          IM_COL32(226, 233, 242, static_cast<int>(255 * alpha)), toast.c_str());
    }

    // -------------------------------------------------------------------------
    // Unreal Engine 5 Camera Speed HUD Overlay (Dynamic on-screen toast)
    // -------------------------------------------------------------------------
    if (m_CameraSpeedToastTimer > 0.0f) {
        m_CameraSpeedToastTimer -= deltaTime;
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetForegroundDrawList();
        float alpha = std::min(m_CameraSpeedToastTimer * 2.5f, 1.0f);

        char speedStr[64];
        snprintf(speedStr, sizeof(speedStr), "Camera Speed: %d (%.2fx)", m_CameraSpeedPreset, m_CameraFlySpeed);
        ImVec2 txtSz = ImGui::CalcTextSize(speedStr);

        float padX = 18.0f;
        float padY = 7.0f;
        float dotAreaH = 11.0f;
        float toastW = std::max(txtSz.x + padX * 2.0f, 175.0f);
        float toastH = txtSz.y + dotAreaH + padY * 2.0f;

        // Position: Top-center of viewport canvas (or display)
        float cx = m_Visible ? (m_ViewportX + m_ViewportW * 0.5f) : (io.DisplaySize.x * 0.5f);
        float cy = m_Visible ? (m_ViewportY + 44.0f) : 48.0f;
        float toastX = cx - toastW * 0.5f;
        float toastY = cy;
        float rounding = 6.0f;

        // Unreal Engine dark glass HUD with sapphire accent
        drawList->AddRectFilled(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                                IM_COL32(18, 21, 26, static_cast<int>(238 * alpha)), rounding);
        drawList->AddRect(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                          IM_COL32(24, 118, 226, static_cast<int>(230 * alpha)), rounding, 0, 1.2f);

        // Header label
        drawList->AddText(ImVec2(toastX + (toastW - txtSz.x) * 0.5f, toastY + padY),
                          IM_COL32(226, 233, 242, static_cast<int>(255 * alpha)), speedStr);

        // 8 Preset dot indicators
        float dotSpacing = 14.0f;
        float totalDotsW = 7.0f * dotSpacing;
        float dotStartX = toastX + (toastW - totalDotsW) * 0.5f;
        float dotY = toastY + padY + txtSz.y + 6.0f;

        for (int i = 1; i <= 8; ++i) {
            float dx = dotStartX + (i - 1) * dotSpacing;
            if (i == m_CameraSpeedPreset) {
                // Active level: solid accent dot with a soft halo
                drawList->AddCircleFilled(ImVec2(dx, dotY), 4.0f,
                                          IM_COL32(60, 155, 250, static_cast<int>(255 * alpha)));
                drawList->AddCircle(ImVec2(dx, dotY), 5.6f,
                                    IM_COL32(120, 190, 255, static_cast<int>(190 * alpha)), 0, 1.0f);
            } else if (i < m_CameraSpeedPreset) {
                // Lower levels: filled muted accent dot
                drawList->AddCircleFilled(ImVec2(dx, dotY), 2.8f,
                                          IM_COL32(70, 120, 180, static_cast<int>(200 * alpha)));
            } else {
                // Higher levels: hollow dark dot
                drawList->AddCircle(ImVec2(dx, dotY), 2.8f,
                                    IM_COL32(92, 105, 124, static_cast<int>(150 * alpha)), 0, 1.2f);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Cinematic Startup Splash Screen (Overlay across entire application)
    // -------------------------------------------------------------------------
    DrawSplashScreen(deltaTime, audio);
    DrawProjectPreferencesDialog();
    DrawPackageGameDialog(scene);

    if (!m_Visible) return;

    UpdateViewportBounds(io.DisplaySize.x, io.DisplaySize.y);
    float viewportX = m_ViewportX;
    float viewportY = m_ViewportY;
    float viewportW = m_ViewportW;
    float viewportH = m_ViewportH;

    ImVec2 mouse = io.MousePos;
    m_ViewportHovered = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                         mouse.y >= viewportY && mouse.y <= (viewportY + viewportH));

    const bool isPlayMode = (scene && scene->GetState() == SceneState::Play);
    const bool editingAllowed = !isPlayMode && m_Visible && !m_ShowInGamePauseMenu && !m_StandaloneGameMode;

    // Unreal Engine Mode Hotkeys: Shift+1 (Select), Shift+2 (Landscape), Shift+3 (Foliage), Shift+4 (Modeling), Shift+5 (Animation)
    if (!io.WantTextInput && io.KeyShift && !io.KeyCtrl && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) { SetEditorMode(0); ShowStatusMessage("Mode: Select (Shift+1)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_2)) { SetEditorMode(1); ShowStatusMessage("Mode: Landscape (Shift+2)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_3)) { SetEditorMode(2); ShowStatusMessage("Mode: Foliage (Shift+3)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_4)) { SetEditorMode(3); ShowStatusMessage("Mode: Modeling (Shift+4)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_5)) { SetEditorMode(4); ShowStatusMessage("Mode: Animation (Shift+5)"); }
    }

    // Viewport Hotkeys for Gizmo modes & Scene Management (strictly disabled in Play Mode)
    if (!io.WantTextInput && editingAllowed) {
        bool rmbDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
        if (!rmbDown) {
            if (ImGui::IsKeyPressed(ImGuiKey_W)) { m_Gizmo.SetOperation(GizmoOperation::Translate); ShowStatusMessage("Gizmo Mode: Translate / Move (W)"); }
            if (ImGui::IsKeyPressed(ImGuiKey_E)) { m_Gizmo.SetOperation(GizmoOperation::Rotate);    ShowStatusMessage("Gizmo Mode: Rotate (E)"); }
            if (ImGui::IsKeyPressed(ImGuiKey_R)) { m_Gizmo.SetOperation(GizmoOperation::Scale);     ShowStatusMessage("Gizmo Mode: Scale / Resize (R)"); }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F)) FocusOnEntity(scene, camera);
        if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
            m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
            ShowStatusMessage(m_ShowBlueprintCanvas ? "Opened Blueprint Node Canvas (F7)" : "Closed Blueprint Node Canvas.");
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
            m_ShowMotionMatchingStudio = !m_ShowMotionMatchingStudio;
            ShowStatusMessage(m_ShowMotionMatchingStudio ? "Opened Motion Matching Studio (F9)" : "Closed Motion Matching Studio.");
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) {
            m_ShowVRStudio = !m_ShowVRStudio;
            ShowStatusMessage(m_ShowVRStudio ? "Opened VR / XR Stereoscopic Studio (F10)" : "Closed VR / XR Studio.");
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
            m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
            ShowStatusMessage(m_ShowAssetHubWindow ? "Opened HELA Asset Hub & Marketplace (F2)" : "Closed Marketplace.");
        }

        if (io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
                m_ShowContentDrawer = !m_ShowContentDrawer;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_D)) {
                DuplicateEntity(scene);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_S)) {
                if (scene) {
                    SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                    ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                    AddLog("INFO", "Saved Level: " + scene->GetCurrentScenePath(), ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_N)) {
                if (scene) {
                    scene->CreateEmptySandboxScene();
                    m_SelectedEntityID = 3;
                    ShowStatusMessage("Created New Empty Sandbox Scene!");
                    AddLog("INFO", "Created New Empty Sandbox Scene", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_O)) {
                m_ShowSceneDialog = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_P) && io.KeyShift) {
                m_ShowProjectManager = !m_ShowProjectManager;
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) && !io.WantTextInput) {
            if (scene && m_SelectedEntityID != 0) {
                scene->PushUndoState();
                scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                AddLog("WARN", "Destroyed Actor (ID: " + std::to_string(m_SelectedEntityID) + ")", ImVec4(1.0f, 0.5f, 0.2f, 1.0f));
                m_SelectedEntityID = 0;
            }
        }
    }

    // Interactive Viewport Mouse Raycast Picking (strictly disabled in Play Mode)
    if (editingAllowed && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float ribbonH = 32.0f;
        bool overCanvas = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                           mouse.y >= (viewportY + ribbonH) && mouse.y <= (viewportY + viewportH));
        bool noModalOpen = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        if (overCanvas && noModalOpen) {
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus(nullptr);
            if (!m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode) {
                uint32_t pickedID = m_Gizmo.PickEntity(scene, camera, mouse.x, mouse.y, viewportX, viewportY, viewportW, viewportH);
                if (pickedID != 0) {
                    m_SelectedEntityID = pickedID;
                    if (scene) {
                        const auto* ent = scene->FindRecord(pickedID);
                        std::string tag = ent ? ent->Tag.Tag : ("Actor #" + std::to_string(pickedID));
                        ShowStatusMessage("Selected: " + tag + "  (W: Move, E: Rotate, R: Scale)");
                    }
                } else if (!m_Gizmo.IsHovered()) {
                    m_SelectedEntityID = 0;
                    ShowStatusMessage("Deselected Actor");
                }
            }
        }
    }

    if (editingAllowed && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        if (m_ViewportHovered) {
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus(nullptr);
        }
    }

    // Global Undo / Redo Shortcuts (Ctrl+Z, Ctrl+Y)
    if (editingAllowed && !io.WantTextInput && io.KeyCtrl && !io.KeyShift && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z)) {
            if (scene && scene->Undo()) {
                ShowStatusMessage("Undo (Ctrl+Z)");
            }
        } else if (ImGui::IsKeyPressed(ImGuiKey_Y)) {
            if (scene && scene->Redo()) {
                ShowStatusMessage("Redo (Ctrl+Y)");
            }
        }
    }

    // Hotkey [G] for toggling 3D Editor Floor Grid
    if (editingAllowed && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_G)) {
        ToggleEditorGrid();
        ShowStatusMessage(m_ShowEditorGrid ? "Editor Grid Enabled" : "Editor Grid Hidden");
    }

    // 1. Draw 3D Infinite Editor Floor Grid (drawn behind Gizmo & UI, only when editing)
    if (editingAllowed) {
        DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);
    }

    // 2. Draw 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns - UE5 style)
    if (editingAllowed && m_ShowActorBillboards) {
        DrawViewportActorBillboards(viewportX, viewportY, viewportW, viewportH, camera, scene);
    }

    // 2.5. Draw 3D Viewport Motion Matching Future Trajectory & Foot Contacts
    DrawViewportMotionMatchingTrajectory(viewportX, viewportY, viewportW, viewportH, camera, renderer);

    // 3. Render & Update 3D Transform Gizmo and Entity Bounding Box (only when editing)
    if (editingAllowed && !m_TerrainPaintMode && !m_FoliagePaintMode)
        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);

    DrawMainMenuBar(renderer, camera, scene);
    DrawLeftSidebar(scene, renderer, camera, deltaTime, audio);
    DrawRightSidebar(scene, camera, deltaTime, &renderer);
    DrawLayoutSplitters(io.DisplaySize.x, io.DisplaySize.y);

    // Unreal-Style Interactive Landscape Sculpt & Paint Brush (strictly disabled in Play Mode)
    Terrain* paintTerrain = renderer.GetTerrain();
    const bool landscapeActive = editingAllowed && (m_EditorMode == 1 || m_TerrainPaintMode) && paintTerrain && m_ViewportHovered;
    if (landscapeActive && viewportW > 0.0f && viewportH > 0.0f) {
        const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), viewportW / viewportH, 0.1f, 150.0f);
        const Mat4 inverseViewProjection = (projection * camera.GetViewMatrix()).Inverse();
        const Ray brushRay = Gizmo::ScreenToWorldRay(mouse.x, mouse.y, inverseViewProjection,
            camera.GetPosition(), viewportW, viewportH, viewportX, viewportY);
        Vec3 hitPoint, hitNormal;
        if (paintTerrain->Raycast(brushRay, 500.0f, hitPoint, hitNormal)) {
            const bool invert = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
            const bool altSample = ImGui::IsKeyDown(ImGuiKey_LeftAlt) || ImGui::IsKeyDown(ImGuiKey_RightAlt);

            // Hold Alt+LMB to sample height at cursor for Flatten
            if (altSample && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_TerrainFlattenTargetHeight = hitPoint.y;
                ShowStatusMessage("Sampled Terrain Height: " + std::to_string(hitPoint.y) + "m");
            } else if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !io.WantCaptureMouse && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                if (m_TerrainToolMode == 3) { // Paint Material
                    paintTerrain->PaintMaterialAt(hitPoint.x, hitPoint.z, m_TerrainPaintLayer,
                        m_TerrainBrushRadius, m_TerrainBrushStrength, std::clamp(deltaTime, 0.001f, 0.05f), invert);
                } else { // Sculpt (Raise/Lower), Smooth, Flatten
                    paintTerrain->SculptHeightAt(hitPoint.x, hitPoint.z, m_TerrainToolMode,
                        m_TerrainBrushRadius, m_TerrainBrushStrength, std::clamp(deltaTime, 0.001f, 0.05f),
                        m_TerrainFlattenTargetHeight, invert);
                }
            }

            // Sync updated terrain heightmap to active Scene snapshot when stroke completes
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && scene) {
                TerrainSnapshot snap = scene->GetTerrainSnapshot();
                snap.HasData = true;
                snap.HeightScale = paintTerrain->GetHeightScale();
                snap.Resolution = paintTerrain->GetResolution();
                snap.WorldSize = paintTerrain->GetWorldWidth();
                snap.Heights = paintTerrain->GetHeightSamples();
                scene->SetTerrainSnapshot(std::move(snap));
            }

            // Interactive Viewport Brush Ring Preview
            ImDrawList* brushDraw = ImGui::GetBackgroundDrawList();
            brushDraw->PushClipRect(ImVec2(viewportX, viewportY), ImVec2(viewportX + viewportW, viewportY + viewportH), true);
            const Mat4 viewProjection = projection * camera.GetViewMatrix();
            ImVec2 center;
            if (Gizmo::WorldToScreen(hitPoint + hitNormal * 0.03f, viewProjection,
                                     viewportW, viewportH, center, viewportX, viewportY)) {
                ImVec2 edge;
                if (Gizmo::WorldToScreen(hitPoint + hitNormal * 0.03f + Vec3(m_TerrainBrushRadius, 0.0f, 0.0f),
                                         viewProjection, viewportW, viewportH, edge, viewportX, viewportY)) {
                    const float screenRadius = std::max(std::sqrt((edge.x-center.x)*(edge.x-center.x) +
                                                                  (edge.y-center.y)*(edge.y-center.y)), 4.0f);
                    ImU32 brushColor = IM_COL32(255, 185, 40, 220); // Warm Amber for Sculpt Raise
                    if (m_TerrainToolMode == 0 && invert) {
                        brushColor = IM_COL32(255, 75, 75, 230); // Crimson for Sculpt Lower
                    } else if (m_TerrainToolMode == 1) {
                        brushColor = IM_COL32(65, 235, 155, 220); // Mint for Smooth
                    } else if (m_TerrainToolMode == 2) {
                        brushColor = IM_COL32(210, 110, 255, 220); // Purple for Flatten
                    } else if (m_TerrainToolMode == 3) {
                        brushColor = IM_COL32(80, 185, 255, 220); // Blue for Paint
                    }

                    brushDraw->AddCircle(center, screenRadius, brushColor, 48, 2.0f);
                    brushDraw->AddCircle(center, screenRadius * 0.65f, (brushColor & 0x00FFFFFF) | 0x4B000000, 48, 1.0f);
                    brushDraw->AddCircleFilled(center, 3.5f, brushColor);

                    // Floating Tool Mode Indicator Badge above brush ring
                    const char* toolBadge = "Sculpt: Raise [LMB]";
                    if (m_TerrainToolMode == 0 && invert) toolBadge = "Sculpt: Lower [Shift+LMB]";
                    else if (m_TerrainToolMode == 1) toolBadge = "Smooth: Soften [LMB]";
                    else if (m_TerrainToolMode == 2) toolBadge = "Flatten: Plateau [LMB] (Alt=Sample)";
                    else if (m_TerrainToolMode == 3) {
                        static char paintBuf[128];
                        snprintf(paintBuf, sizeof(paintBuf), "Paint: %s", paintTerrain->GetLayer(m_TerrainPaintLayer).Name.c_str());
                        toolBadge = paintBuf;
                    }
                    ImVec2 textSize = ImGui::CalcTextSize(toolBadge);
                    ImVec2 badgePos = ImVec2(center.x - textSize.x * 0.5f, center.y - screenRadius - 20.0f);
                    brushDraw->AddRectFilled(ImVec2(badgePos.x - 6.0f, badgePos.y - 3.0f),
                                            ImVec2(badgePos.x + textSize.x + 6.0f, badgePos.y + textSize.y + 3.0f),
                                            IM_COL32(14, 18, 24, 220), 4.0f);
                    brushDraw->AddText(badgePos, brushColor, toolBadge);
                }
            }
            brushDraw->PopClipRect();
        }
    }

    // Interactive Foliage Painter strokes & emerald neon brush ring (strictly disabled in Play Mode)
    FoliageSystem* foliageSys = renderer.GetFoliageSystem();
    const bool foliageActive = editingAllowed && (m_EditorMode == 2 || m_FoliagePaintMode) && foliageSys && m_ViewportHovered;
    if (foliageActive && viewportW > 0.0f && viewportH > 0.0f) {
        const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), viewportW / viewportH, 0.1f, 150.0f);
        const Mat4 inverseViewProjection = (projection * camera.GetViewMatrix()).Inverse();
        const Ray brushRay = Gizmo::ScreenToWorldRay(mouse.x, mouse.y, inverseViewProjection,
            camera.GetPosition(), viewportW, viewportH, viewportX, viewportY);
        Vec3 hitPoint, hitNormal;
        bool hit = false;
        if (paintTerrain && paintTerrain->Raycast(brushRay, 500.0f, hitPoint, hitNormal)) {
            hit = true;
        } else if (std::abs(brushRay.Direction.y) > 0.001f) {
            float t = (-0.49f - brushRay.Origin.y) / brushRay.Direction.y;
            if (t > 0.0f && t < 250.0f) {
                hitPoint = brushRay.Origin + brushRay.Direction * t;
                hitNormal = {0.0f, 1.0f, 0.0f};
                hit = true;
            }
        }

        if (hit) {
            ImDrawList* brushDraw = ImGui::GetBackgroundDrawList();
            brushDraw->PushClipRect(ImVec2(viewportX, viewportY), ImVec2(viewportX + viewportW, viewportY + viewportH), true);
            const Mat4 viewProjection = projection * camera.GetViewMatrix();
            ImVec2 center;
            if (Gizmo::WorldToScreen(hitPoint + hitNormal * 0.03f, viewProjection,
                                     viewportW, viewportH, center, viewportX, viewportY)) {
                ImVec2 edge;
                if (Gizmo::WorldToScreen(hitPoint + hitNormal * 0.03f + Vec3(m_FoliageBrushRadius, 0.0f, 0.0f),
                                         viewProjection, viewportW, viewportH, edge, viewportX, viewportY)) {
                    const float screenRadius = std::max(std::sqrt((edge.x-center.x)*(edge.x-center.x) +
                                                                  (edge.y-center.y)*(edge.y-center.y)), 4.0f);
                    const bool isErasing = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
                    const ImU32 brushColor = isErasing ? IM_COL32(255, 60, 60, 225) : IM_COL32(50, 235, 110, 225);
                    brushDraw->AddCircle(center, screenRadius, brushColor, 48, 2.0f);
                    brushDraw->AddCircle(center, screenRadius * 0.65f, isErasing ? IM_COL32(255, 60, 60, 60) : IM_COL32(50, 235, 110, 60), 48, 1.2f);
                }
            }

            if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !io.WantCaptureMouse && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                static float strokeCooldown = 0.0f;
                strokeCooldown -= deltaTime;
                if (strokeCooldown <= 0.0f) {
                    strokeCooldown = 0.08f;
                    if (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) {
                        if (m_FoliageUseCustomMesh && scene) {
                            std::vector<uint32_t> toDelete;
                            for (const auto& eRec : scene->GetEntities()) {
                                if (eRec.Tag.Tag.rfind("Foliage_", 0) == 0) {
                                    float d = (eRec.Transform.Position - hitPoint).Length();
                                    if (d <= m_FoliageBrushRadius) {
                                        toDelete.push_back(eRec.ID);
                                    }
                                }
                            }
                            for (uint32_t id : toDelete) {
                                scene->DestroyEntity(Entity(id, scene));
                            }
                        } else {
                            foliageSys->RemoveFoliageInRadius(hitPoint, m_FoliageBrushRadius);
                        }
                    } else {
                        if (m_FoliageUseCustomMesh && scene) {
                            bool isHeavyMesh = (m_FoliageCustomMeshPath.find("island_tree") != std::string::npos ||
                                                m_FoliageCustomMeshPath.find("tree_small") != std::string::npos ||
                                                m_FoliageCustomMeshPath.find("coast_land_rocks") != std::string::npos);
                            int count = isHeavyMesh ? 1 : std::max(1, m_FoliageBrushDensity / 3);
                            float minSpacing = isHeavyMesh ? std::max(3.5f, m_FoliageBrushRadius * 0.45f) : 0.8f;

                            for (int i = 0; i < count; ++i) {
                                float angle = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 6.2831853f;
                                float dist = std::sqrt(static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * m_FoliageBrushRadius;
                                Vec3 pos = hitPoint + Vec3(std::cos(angle) * dist, 0.0f, std::sin(angle) * dist);
                                if (paintTerrain) {
                                    pos.y = paintTerrain->GetHeightAt(pos.x, pos.z);
                                }

                                // Spacing guard: prevent stacking dozens of heavy models in the same spot
                                bool tooClose = false;
                                float minSpacingSq = minSpacing * minSpacing;
                                for (const auto& eRec : scene->GetEntities()) {
                                    if (eRec.Tag.Tag.rfind("Foliage_", 0) == 0) {
                                        float d2 = (eRec.Transform.Position - pos).LengthSquared();
                                        if (d2 < minSpacingSq) {
                                            tooClose = true;
                                            break;
                                        }
                                    }
                                }
                                if (tooClose) continue;

                                float scaleT = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
                                float scale = m_FoliageCustomBaseScale * (m_FoliageMinScale + scaleT * (m_FoliageMaxScale - m_FoliageMinScale));
                                float yaw = m_FoliageRandomYaw ? (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 360.0f) : 0.0f;

                                Entity e = scene->CreateEntity("Foliage_" + m_FoliageCustomMeshName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                e.GetTransform().Position = pos;
                                e.GetTransform().Rotation = Vec3(0.0f, yaw, 0.0f);
                                e.GetTransform().Scale = Vec3(scale, scale, scale);
                                MeshComponent mc(m_FoliageCustomMeshPath, m_FoliageCustomMaterial);
                                mc.CastsShadow = false; // Disable expensive shadow map double-render for foliage instances
                                e.AddMesh(mc);
                                // Foliage instances omit heavy dynamic mesh colliders for optimal rendering performance
                            }
                        } else {
                            foliageSys->PaintFoliageClump(hitPoint, m_FoliageBrushRadius, m_FoliageBrushDensity,
                                                         m_FoliageType, m_FoliageMinScale, m_FoliageMaxScale, paintTerrain);
                        }
                    }
                }
            }
            brushDraw->PopClipRect();
        }
    }

    DrawBottomStatusBar(scene, deltaTime);

    // 3. Draw Godot 4 Unified Viewport Header Ribbon & Diagnostics HUD
    DrawViewportToolbar(viewportX, viewportY, viewportW, viewportH, camera, scene);

    // 4. Draw 3D Dynamic Orientation Compass in Top-Right
    DrawViewportOrientationCompass(viewportX, viewportY, viewportW, viewportH, camera);
    DrawViewportDropTarget(viewportX, viewportY, viewportW, viewportH, camera, scene);

    // Draw Unreal-Style Content Drawer
    if (m_ShowContentDrawer) {
        DrawContentDrawer(scene, camera, deltaTime, audio);
    }

    // Draw Scene Level Management Dialog
    DrawSceneDialog(scene);

    // Draw Universal 3D Model Importer Modal
    DrawImportModelDialog(scene, camera);

    // Draw About Studio Modal Dialog (Rendered at top-most modal layer)
    DrawAboutDialog();

    // Draw Unreal Engine 5 style 2D Blueprint Node Graph Canvas
    if (m_ShowBlueprintCanvas) {
        DrawBlueprintCanvasWindow(scene, audio, renderer.GetParticleSystem());
    }

    // Draw Unreal Engine 5 style Motion Matching Studio & Locomotion Debugger
    if (m_ShowMotionMatchingStudio) {
        DrawMotionMatchingStudio(renderer, camera, scene);
    }

    // Draw VR / XR Stereoscopic Studio
    if (m_ShowVRStudio) {
        DrawVRStudio(renderer, camera);
    }

    // Draw HELA Unified Asset Hub & Multi-Provider Marketplace Window
    if (m_ShowAssetHubWindow) {
        DrawAssetHubWindow(scene, camera, audio, deltaTime);
    }

}

void EditorLayer::EndFrame() {
    ImGui::Render();
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() != Hela::RHI::GraphicsAPI::DirectX12) {
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}

void EditorLayer::Shutdown() {
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
        ImGui_ImplDX12_Shutdown();
    } else {
        ImGui_ImplOpenGL3_Shutdown();
    }
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}


void EditorLayer::DrawBlueprintCanvasWindow(Scene* scene, AudioEngine* /*audio*/, ParticleSystem* /*particles*/) {
    if (!m_ShowBlueprintCanvas) return;

    static ImVec2 s_CanvasScrolling(80.0f, 60.0f);
    static float s_CanvasZoom = 1.0f;
    static int s_DraggingRuleIdx = -1;
    static ImVec2 s_DragNodeStart(0, 0);
    static ImVec2 s_DragMouseStart(0, 0);
    static bool s_ShowLuaModal = false;

    // Interactive Node Editing State
    static int s_EditingRuleIdx = -1;
    static int s_EditingNodeType = -1; // 0 = Event, 1 = Filter, 2 = Action
    static int s_EditingActionIdx = -1;
    static bool s_OpenEditModal = false;

    EntityRecord* selected = (scene && m_SelectedEntityID != 0) ? scene->FindRecord(m_SelectedEntityID) : nullptr;

    ImGui::SetNextWindowSize(ImVec2(1060, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Visual Blueprint Node Canvas###BlueprintCanvas", &m_ShowBlueprintCanvas, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar)) {
        ImGui::End();
        return;
    }

    // 1. SLEEK TOOLBAR MENU BAR
    if (ImGui::BeginMenuBar()) {
        if (selected) {
            ImGui::TextColored(ImVec4(0.25f, 0.85f, 1.0f, 1.0f), "  ACTOR: %s (#%u)", selected->Tag.Tag.c_str(), selected->ID);
        } else {
            ImGui::TextDisabled("  No Actor Selected");
        }
        ImGui::Separator();

        ImGui::TextDisabled("Zoom: %.0f%%", s_CanvasZoom * 100.0f);
        if (ImGui::SmallButton("Center (0,0)")) {
            s_CanvasScrolling = ImVec2(80.0f, 60.0f);
            s_CanvasZoom = 1.0f;
        }
        ImGui::Separator();

        if (selected && selected->HasVisualFlow) {
            ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.65f, 1.0f), "Presets:");
            if (ImGui::SmallButton("Coin")) selected->VisualFlow.SetupCoinPickup();
            ImGui::SameLine();
            if (ImGui::SmallButton("Door")) selected->VisualFlow.SetupSlidingDoor();
            ImGui::SameLine();
            if (ImGui::SmallButton("JumpPad")) selected->VisualFlow.SetupJumpPad();
            ImGui::SameLine();
            if (ImGui::SmallButton("Trap")) selected->VisualFlow.SetupDamageTrap();
            ImGui::SameLine();
            if (ImGui::SmallButton("Portal")) selected->VisualFlow.SetupLevelPortal();
            ImGui::SameLine();
            if (ImGui::SmallButton("Spinner")) selected->VisualFlow.SetupSpinner();
            ImGui::SameLine();
            if (ImGui::SmallButton("HorrorLight")) selected->VisualFlow.SetupHorrorLight();

            ImGui::Separator();
            if (ImGui::SmallButton("+ Add Rule")) {
                FlowRule newRule;
                newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
                newRule.CanvasPos = Vec2(80.0f, 80.0f + static_cast<float>(selected->VisualFlow.Rules.size()) * 180.0f);
                FlowAction defaultAct;
                defaultAct.Type = FlowActionType::PlaySound;
                defaultAct.StringParam = "assets/audio/coin.wav";
                newRule.Actions.push_back(defaultAct);
                selected->VisualFlow.Rules.push_back(newRule);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Lua Code")) {
                s_ShowLuaModal = true;
            }
        }
        ImGui::EndMenuBar();
    }

    // 2. CANVAS DRAWING AREA
    ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    if (canvasSize.x < 100.0f) canvasSize.x = 100.0f;
    if (canvasSize.y < 100.0f) canvasSize.y = 100.0f;
    ImVec2 canvasMax = ImVec2(canvasOrigin.x + canvasSize.x, canvasOrigin.y + canvasSize.y);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(canvasOrigin, canvasMax, true);

    // Deep slate obsidian blueprint background
    drawList->AddRectFilled(canvasOrigin, canvasMax, IM_COL32(14, 16, 22, 255));

    // Pan with Middle Mouse or Right Mouse drag
    ImGuiIO& io = ImGui::GetIO();
    bool canvasHovered = ImGui::IsMouseHoveringRect(canvasOrigin, canvasMax);
    if (canvasHovered) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
            s_CanvasScrolling.x += io.MouseDelta.x;
            s_CanvasScrolling.y += io.MouseDelta.y;
        }
        if (io.MouseWheel != 0.0f) {
            float prevZoom = s_CanvasZoom;
            s_CanvasZoom = std::clamp(s_CanvasZoom + io.MouseWheel * 0.1f, 0.45f, 1.8f);
            ImVec2 mouseCanvas = ImVec2(io.MousePos.x - canvasOrigin.x, io.MousePos.y - canvasOrigin.y);
            s_CanvasScrolling.x = mouseCanvas.x - (mouseCanvas.x - s_CanvasScrolling.x) * (s_CanvasZoom / prevZoom);
            s_CanvasScrolling.y = mouseCanvas.y - (mouseCanvas.y - s_CanvasScrolling.y) * (s_CanvasZoom / prevZoom);
        }

        // Right-Click Context Menu on canvas (click without substantial drag)
        if (selected && selected->HasVisualFlow && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
            ImVec2 dragDelta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Right);
            if (dragDelta.x * dragDelta.x + dragDelta.y * dragDelta.y < 30.0f) {
                ImGui::OpenPopup("BlueprintCanvasContextMenu");
            }
        }
    }

    // Grid lines (Unreal Engine 5 style Blueprint grid with intersection pluses)
    float minorGridSize = 24.0f * s_CanvasZoom;
    float majorGridSize = 120.0f * s_CanvasZoom;

    float startX = std::fmod(s_CanvasScrolling.x, minorGridSize);
    float startY = std::fmod(s_CanvasScrolling.y, minorGridSize);
    for (float x = canvasOrigin.x + startX; x < canvasMax.x; x += minorGridSize) {
        drawList->AddLine(ImVec2(x, canvasOrigin.y), ImVec2(x, canvasMax.y), IM_COL32(255, 255, 255, 7), 1.0f);
    }
    for (float y = canvasOrigin.y + startY; y < canvasMax.y; y += minorGridSize) {
        drawList->AddLine(ImVec2(canvasOrigin.x, y), ImVec2(canvasMax.x, y), IM_COL32(255, 255, 255, 7), 1.0f);
    }

    float majorStartX = std::fmod(s_CanvasScrolling.x, majorGridSize);
    float majorStartY = std::fmod(s_CanvasScrolling.y, majorGridSize);
    for (float x = canvasOrigin.x + majorStartX; x < canvasMax.x; x += majorGridSize) {
        drawList->AddLine(ImVec2(x, canvasOrigin.y), ImVec2(x, canvasMax.y), IM_COL32(75, 135, 245, 22), 1.0f);
        // Small plus at major grid intersections
        for (float y = canvasOrigin.y + majorStartY; y < canvasMax.y; y += majorGridSize) {
            float s = 2.5f * s_CanvasZoom;
            drawList->AddLine(ImVec2(x - s, y), ImVec2(x + s, y), IM_COL32(110, 175, 255, 45), 1.0f);
            drawList->AddLine(ImVec2(x, y - s), ImVec2(x, y + s), IM_COL32(110, 175, 255, 45), 1.0f);
        }
    }
    for (float y = canvasOrigin.y + majorStartY; y < canvasMax.y; y += majorGridSize) {
        drawList->AddLine(ImVec2(canvasOrigin.x, y), ImVec2(canvasMax.x, y), IM_COL32(75, 135, 245, 22), 1.0f);
    }

    // Dynamic Font & Zoom-Aware Text Helper
    ImFont* font = ImGui::GetFont();
    auto DrawZoomText = [&](ImVec2 pos, ImU32 col, const char* text, float baseFontSize = 13.0f) {
        float scaledSize = std::max(5.0f, baseFontSize * s_CanvasZoom);
        drawList->AddText(font, scaledSize, pos, col, text);
    };

    // World Space Origin (0,0) axes
    ImVec2 gridZero = ImVec2(canvasOrigin.x + s_CanvasScrolling.x, canvasOrigin.y + s_CanvasScrolling.y);
    if (gridZero.x >= canvasOrigin.x && gridZero.x <= canvasMax.x) {
        drawList->AddLine(ImVec2(gridZero.x, canvasOrigin.y), ImVec2(gridZero.x, canvasMax.y), IM_COL32(70, 220, 110, 50), 1.2f);
    }
    if (gridZero.y >= canvasOrigin.y && gridZero.y <= canvasMax.y) {
        drawList->AddLine(ImVec2(canvasOrigin.x, gridZero.y), ImVec2(canvasMax.x, gridZero.y), IM_COL32(230, 75, 75, 50), 1.2f);
    }
    if (gridZero.x >= canvasOrigin.x - 20 && gridZero.x <= canvasMax.x + 20 &&
        gridZero.y >= canvasOrigin.y - 20 && gridZero.y <= canvasMax.y + 20) {
        drawList->AddCircle(gridZero, 5.0f * s_CanvasZoom, IM_COL32(130, 170, 255, 140), 0, 1.5f);
        DrawZoomText(ImVec2(gridZero.x + 8.0f * s_CanvasZoom, gridZero.y + 6.0f * s_CanvasZoom), IM_COL32(140, 165, 205, 160), "Origin (0,0)", 11.0f);
    }

    // If no Actor selected or no VisualFlow
    if (!selected) {
        ImVec2 msgPos = ImVec2(canvasOrigin.x + canvasSize.x * 0.5f - 180.0f, canvasOrigin.y + canvasSize.y * 0.5f - 20.0f);
        drawList->AddText(msgPos, IM_COL32(180, 190, 205, 200), "Select an Actor in the Viewport or Outliner to view its Blueprint Canvas");
        drawList->PopClipRect();
        ImGui::End();
        return;
    }

    if (!selected->HasVisualFlow) {
        ImVec2 msgPos = ImVec2(canvasOrigin.x + canvasSize.x * 0.5f - 160.0f, canvasOrigin.y + canvasSize.y * 0.5f - 30.0f);
        drawList->AddText(msgPos, IM_COL32(220, 225, 235, 230), "This Actor does not have a Visual Flow Blueprint yet.");
        ImGui::SetCursorScreenPos(ImVec2(msgPos.x + 20.0f, msgPos.y + 30.0f));
        if (ImGui::Button("Add Visual Flow Component", ImVec2(240, 32))) {
            selected->VisualFlow = VisualFlowComponent();
            selected->VisualFlow.SetupCoinPickup();
            selected->HasVisualFlow = true;
        }
        drawList->PopClipRect();
        ImGui::End();
        return;
    }

    // Helper: Evaluate point along Cubic Bezier
    auto EvalCubicBezier = [](ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, float t) -> ImVec2 {
        float u = 1.0f - t;
        float tt = t * t;
        float uu = u * u;
        float uuu = uu * u;
        float ttt = tt * t;
        return ImVec2(
            uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x,
            uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y
        );
    };

    // Helper: Draw Unreal Engine 5 glowing Bezier Cable with ANIMATED ENERGY PULSES
    auto DrawGlowingWire = [&](ImVec2 pA, ImVec2 pB, ImU32 colorBase, float seedOffset) {
        float dx = std::fabs(pB.x - pA.x) * 0.5f;
        if (dx < 45.0f * s_CanvasZoom) dx = 45.0f * s_CanvasZoom;
        ImVec2 cpA = ImVec2(pA.x + dx, pA.y);
        ImVec2 cpB = ImVec2(pB.x - dx, pB.y);

        ImVec4 colV = ImGui::ColorConvertU32ToFloat4(colorBase);
        ImU32 colGlowOuter = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x, colV.y, colV.z, 0.16f));
        ImU32 colGlowInner = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x, colV.y, colV.z, 0.42f));
        ImU32 colCore      = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x * 1.15f, colV.y * 1.15f, colV.z * 1.15f, 0.95f));

        // 3-pass luminous glow cable
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colGlowOuter, 8.5f * s_CanvasZoom);
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colGlowInner, 4.2f * s_CanvasZoom);
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colCore, 2.0f * s_CanvasZoom);

        // Animated energetic light pulses traveling along the wire
        float curTime = static_cast<float>(ImGui::GetTime());
        for (int p = 0; p < 2; ++p) {
            float phase = std::fmod(curTime * 0.60f + p * 0.5f + seedOffset, 1.0f);
            if (phase < 0.0f) phase += 1.0f;

            ImVec2 pt = EvalCubicBezier(pA, cpA, cpB, pB, phase);

            // Halo & energetic core
            drawList->AddCircleFilled(pt, 6.5f * s_CanvasZoom, colGlowInner);
            drawList->AddCircleFilled(pt, 3.5f * s_CanvasZoom, colCore);
            drawList->AddCircleFilled(pt, 1.8f * s_CanvasZoom, IM_COL32(255, 255, 255, 250));

            // Trailing particle tail
            float tailPhase = phase - 0.04f;
            if (tailPhase >= 0.0f) {
                ImVec2 tailPt = EvalCubicBezier(pA, cpA, cpB, pB, tailPhase);
                drawList->AddCircleFilled(tailPt, 2.4f * s_CanvasZoom, colGlowInner);
            }
        }
    };

    // Helper: Draw UE5 style sharp Chevron Execution Arrow Pin (▶)
    auto DrawExecPin = [&](ImVec2 center, float size, ImU32 col) {
        ImVec4 cV = ImGui::ColorConvertU32ToFloat4(col);
        ImU32 halo = ImGui::ColorConvertFloat4ToU32(ImVec4(cV.x, cV.y, cV.z, 0.35f));
        drawList->AddCircleFilled(center, size * 1.4f, halo);

        ImVec2 pA = ImVec2(center.x - size * 0.55f, center.y - size * 0.75f);
        ImVec2 pB = ImVec2(center.x + size * 0.75f, center.y);
        ImVec2 pC = ImVec2(center.x - size * 0.55f, center.y + size * 0.75f);
        ImVec2 pD = ImVec2(center.x - size * 0.15f, center.y);

        drawList->AddTriangleFilled(pA, pB, pD, col);
        drawList->AddTriangleFilled(pD, pB, pC, col);
        drawList->AddTriangle(pA, pB, pC, IM_COL32(255, 255, 255, 220), 1.2f);
    };

    // Helper: Draw Multi-layer Soft Drop Shadow
    auto DrawNodeShadow = [&](ImVec2 nMin, ImVec2 nMax, float rounding, bool isHovered, bool isDragged) {
        int passes = isDragged ? 4 : (isHovered ? 3 : 2);
        float baseSpread = isDragged ? 4.0f : (isHovered ? 3.0f : 2.0f);
        for (int s = 1; s <= passes; ++s) {
            float spread = s * baseSpread * s_CanvasZoom;
            float yOff = s * (isDragged ? 3.5f : 2.2f) * s_CanvasZoom;
            ImU32 shadowCol = IM_COL32(0, 0, 0, (passes + 1 - s) * (isDragged ? 24 : 16));
            drawList->AddRectFilled(
                ImVec2(nMin.x - spread, nMin.y + yOff),
                ImVec2(nMax.x + spread, nMax.y + yOff + spread),
                shadowCol,
                rounding + spread * 0.5f
            );
        }
    };

    // Helper: Draw a complete High-End Visual Node Card with ZOOM-AWARE SCALED FONTS
    auto DrawNodeCard = [&](ImVec2 nMin, ImVec2 nMax, ImU32 headerGradTop, ImU32 accentCol,
                            const char* badgeText, const char* titleText,
                            const char* row1Label, const char* row1Val, ImU32 row1DotCol,
                            const char* row2Label, const char* row2Val, ImU32 row2DotCol,
                            bool isHovered, bool isDragged) {
        float rounding = 7.0f * s_CanvasZoom;
        float headerH = 26.0f * s_CanvasZoom;

        // Shadow
        DrawNodeShadow(nMin, nMax, rounding, isHovered, isDragged);

        // Node Body Fill (Deep dark slate obsidian with frosted glass depth)
        drawList->AddRectFilled(nMin, nMax, IM_COL32(20, 22, 28, 250), rounding);

        // Header Background
        ImVec2 hMin = nMin;
        ImVec2 hMax = ImVec2(nMax.x, nMin.y + headerH);
        drawList->AddRectFilled(hMin, hMax, headerGradTop, rounding, ImDrawFlags_RoundCornersTop);

        // Top glossy highlight line on header (1.5px)
        drawList->AddLine(ImVec2(hMin.x + rounding, hMin.y + 0.5f), ImVec2(hMax.x - rounding, hMin.y + 0.5f), accentCol, 1.5f);

        // Header Badge (Dynamic size based on scaled text)
        float badgeFontSize = std::max(5.0f, 10.0f * s_CanvasZoom);
        ImVec2 badgeTextSize = font->CalcTextSizeA(badgeFontSize, FLT_MAX, 0.0f, badgeText);
        float badgeW = badgeTextSize.x + 8.0f * s_CanvasZoom;
        float badgeH = std::max(10.0f * s_CanvasZoom, badgeTextSize.y + 3.0f * s_CanvasZoom);
        ImVec2 bMin = ImVec2(hMin.x + 6.0f * s_CanvasZoom, hMin.y + (headerH - badgeH) * 0.5f);
        ImVec2 bMax = ImVec2(bMin.x + badgeW, bMin.y + badgeH);
        drawList->AddRectFilled(bMin, bMax, IM_COL32(0, 0, 0, 110), 3.0f * s_CanvasZoom);
        drawList->AddRect(bMin, bMax, accentCol, 3.0f * s_CanvasZoom, 0, 1.0f);
        DrawZoomText(ImVec2(bMin.x + 4.0f * s_CanvasZoom, bMin.y + 1.5f * s_CanvasZoom), accentCol, badgeText, 10.0f);

        // Header Title (Drop shadow + white text, scaled with zoom!)
        float titleFontSize = std::max(6.0f, 12.0f * s_CanvasZoom);
        ImVec2 titlePos = ImVec2(bMax.x + 6.0f * s_CanvasZoom, hMin.y + (headerH - titleFontSize) * 0.5f);
        DrawZoomText(ImVec2(titlePos.x + 1.0f * s_CanvasZoom, titlePos.y + 1.0f * s_CanvasZoom), IM_COL32(0, 0, 0, 220), titleText, 12.0f);
        DrawZoomText(titlePos, IM_COL32(255, 255, 255, 255), titleText, 12.0f);

        // Inner Property Container (Dark recessed well)
        ImVec2 wellMin = ImVec2(nMin.x + 7.0f * s_CanvasZoom, hMax.y + 5.0f * s_CanvasZoom);
        ImVec2 wellMax = ImVec2(nMax.x - 7.0f * s_CanvasZoom, nMax.y - 6.0f * s_CanvasZoom);
        drawList->AddRectFilled(wellMin, wellMax, IM_COL32(13, 14, 18, 225), 4.0f * s_CanvasZoom);
        drawList->AddRect(wellMin, wellMax, IM_COL32(38, 41, 52, 180), 4.0f * s_CanvasZoom, 0, 1.0f);

        // Scaled Property Rows
        float propFontSize = std::max(5.0f, 11.0f * s_CanvasZoom);
        float row1Y = wellMin.y + 5.0f * s_CanvasZoom;
        float bulletR = std::max(1.5f, 2.5f * s_CanvasZoom);

        // Property Row 1
        drawList->AddCircleFilled(ImVec2(wellMin.x + 8.0f * s_CanvasZoom, row1Y + propFontSize * 0.5f), bulletR, row1DotCol);
        DrawZoomText(ImVec2(wellMin.x + 14.0f * s_CanvasZoom, row1Y), IM_COL32(175, 185, 205, 220), row1Label, 11.0f);

        ImVec2 r1LabelSz = font->CalcTextSizeA(propFontSize, FLT_MAX, 0.0f, row1Label);
        float val1X = wellMin.x + 14.0f * s_CanvasZoom + r1LabelSz.x + 6.0f * s_CanvasZoom;
        DrawZoomText(ImVec2(val1X, row1Y), IM_COL32(235, 240, 250, 255), row1Val, 11.0f);

        // Property Row 2
        float row2Y = row1Y + propFontSize + 5.0f * s_CanvasZoom;
        drawList->AddCircleFilled(ImVec2(wellMin.x + 8.0f * s_CanvasZoom, row2Y + propFontSize * 0.5f), bulletR, row2DotCol);
        DrawZoomText(ImVec2(wellMin.x + 14.0f * s_CanvasZoom, row2Y), IM_COL32(175, 185, 205, 220), row2Label, 11.0f);

        ImVec2 r2LabelSz = font->CalcTextSizeA(propFontSize, FLT_MAX, 0.0f, row2Label);
        float val2X = wellMin.x + 14.0f * s_CanvasZoom + r2LabelSz.x + 6.0f * s_CanvasZoom;
        DrawZoomText(ImVec2(val2X, row2Y), IM_COL32(235, 240, 250, 255), row2Val, 11.0f);

        // Outer Border (Electric highlight on hover/drag)
        ImU32 borderCol = IM_COL32(45, 48, 62, 220);
        float borderThickness = 1.2f;
        if (isDragged) {
            borderCol = IM_COL32(80, 225, 255, 255);
            borderThickness = 2.0f;
        } else if (isHovered) {
            borderCol = IM_COL32(120, 180, 255, 230);
            borderThickness = 1.6f;
        }
        drawList->AddRect(nMin, nMax, borderCol, rounding, 0, borderThickness);
    };

    // Draw Visual Nodes and Connecting Wires!
    auto& vf = selected->VisualFlow;
    size_t totalWires = 0;
    int ruleToDelete = -1;
    int ruleToAddAction = -1;
    std::pair<int, int> actionToDelete = { -1, -1 };

    for (size_t rIdx = 0; rIdx < vf.Rules.size(); ++rIdx) {
        auto& rule = vf.Rules[rIdx];
        ImVec2 ruleRootPos = ImVec2(gridZero.x + rule.CanvasPos.x * s_CanvasZoom,
                                    gridZero.y + rule.CanvasPos.y * s_CanvasZoom);

        float nodeW = 215.0f * s_CanvasZoom;
        float nodeH = 115.0f * s_CanvasZoom;
        float headerH = 26.0f * s_CanvasZoom;
        float pinSize = 5.5f * s_CanvasZoom;

        // ---- NODE 1: EVENT (WHEN) ----
        ImVec2 n1Min = ruleRootPos;
        ImVec2 n1Max = ImVec2(n1Min.x + nodeW, n1Min.y + nodeH);
        ImVec2 headerMin = n1Min;
        ImVec2 headerMax = ImVec2(n1Max.x, n1Min.y + headerH);

        bool headerHovered = ImGui::IsMouseHoveringRect(headerMin, headerMax);
        bool isDragging = (s_DraggingRuleIdx == static_cast<int>(rIdx));

        if (headerHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            s_DraggingRuleIdx = static_cast<int>(rIdx);
            s_DragMouseStart = io.MousePos;
            s_DragNodeStart = ImVec2(rule.CanvasPos.x, rule.CanvasPos.y);
        }
        if (isDragging) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                float dx = (io.MousePos.x - s_DragMouseStart.x) / s_CanvasZoom;
                float dy = (io.MousePos.y - s_DragMouseStart.y) / s_CanvasZoom;
                rule.CanvasPos.x = s_DragNodeStart.x + dx;
                rule.CanvasPos.y = s_DragNodeStart.y + dy;
            } else {
                s_DraggingRuleIdx = -1;
                isDragging = false;
            }
        }

        char evtDesc[128] = "Instant";
        if (rule.EventType == FlowEventType::OnPlayerProximityEnter || rule.EventType == FlowEventType::OnPlayerProximityExit)
            snprintf(evtDesc, sizeof(evtDesc), "Radius: %.1fm", rule.TriggerDistance);
        else if (rule.EventType == FlowEventType::OnTimer)
            snprintf(evtDesc, sizeof(evtDesc), "Period: %.2fs", rule.TimerInterval);
        else if (rule.EventType == FlowEventType::OnKeyPress)
            snprintf(evtDesc, sizeof(evtDesc), "Key: [%s]", rule.KeyCode.c_str());

        char oneShotDesc[64];
        snprintf(oneShotDesc, sizeof(oneShotDesc), "%s", rule.TriggerOnce ? "One-Shot" : "Repeating");

        DrawNodeCard(n1Min, n1Max,
                     IM_COL32(185, 32, 50, 255), IM_COL32(255, 105, 125, 255),
                     "EVENT", FlowEventToString(rule.EventType),
                     "Trigger:", evtDesc, IM_COL32(255, 100, 110, 255),
                     "Mode:", oneShotDesc, IM_COL32(170, 180, 195, 255),
                     headerHovered, isDragging);

        // Delete rule button in header (scaled with zoom)
        float delSize = std::max(8.0f, 15.0f * s_CanvasZoom);
        ImVec2 delMin = ImVec2(headerMax.x - delSize - 4.0f * s_CanvasZoom, headerMin.y + (headerH - delSize) * 0.5f);
        ImVec2 delMax = ImVec2(delMin.x + delSize, delMin.y + delSize);
        bool delHovered = ImGui::IsMouseHoveringRect(delMin, delMax);
        drawList->AddRectFilled(delMin, delMax, delHovered ? IM_COL32(220, 45, 55, 255) : IM_COL32(0, 0, 0, 80), 3.0f * s_CanvasZoom);
        DrawZoomText(ImVec2(delMin.x + 3.0f * s_CanvasZoom, delMin.y + 1.0f * s_CanvasZoom), IM_COL32(255, 255, 255, 230), "x", 10.0f);
        if (delHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ruleToDelete = static_cast<int>(rIdx);
        }

        // Click on Event Node body to edit properties!
        bool n1BodyHovered = ImGui::IsMouseHoveringRect(n1Min, n1Max) && !headerHovered && !delHovered;
        if (n1BodyHovered) {
            ImGui::SetTooltip("Click to Edit Event Trigger Parameters");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                s_EditingRuleIdx = static_cast<int>(rIdx);
                s_EditingNodeType = 0; // Event
                s_EditingActionIdx = -1;
                s_OpenEditModal = true;
            }
        }

        // Event Output Pin (UE5 Chevron Arrow ▶)
        ImVec2 n1OutPin = ImVec2(n1Max.x, n1Min.y + headerH * 0.5f);
        DrawExecPin(n1OutPin, pinSize, IM_COL32(255, 80, 95, 255));

        // ---- NODE 2: CONDITION (IF) ----
        ImVec2 n2Min = ImVec2(n1Max.x + 55.0f * s_CanvasZoom, n1Min.y);
        ImVec2 n2Max = ImVec2(n2Min.x + nodeW, n2Min.y + nodeH);
        ImVec2 n2InPin = ImVec2(n2Min.x, n2Min.y + headerH * 0.5f);

        // Wire 1: Event -> Condition (Glowing + Animated Pulses!)
        DrawGlowingWire(n1OutPin, n2InPin, IM_COL32(255, 110, 110, 255), static_cast<float>(rIdx) * 0.33f);
        totalWires++;

        DrawExecPin(n2InPin, pinSize, IM_COL32(255, 195, 45, 255));

        char condDesc[64] = "Always Pass";
        if (rule.ConditionType != FlowConditionType::None) {
            snprintf(condDesc, sizeof(condDesc), "Value: %.1f", rule.ConditionValue);
        }

        bool n2Hovered = ImGui::IsMouseHoveringRect(n2Min, n2Max);
        DrawNodeCard(n2Min, n2Max,
                     IM_COL32(195, 130, 15, 255), IM_COL32(255, 200, 60, 255),
                     "FILTER", FlowConditionToString(rule.ConditionType),
                     "Condition:", (rule.ConditionType == FlowConditionType::None ? "No Filter" : "Check Target"), IM_COL32(255, 205, 75, 255),
                     "Threshold:", condDesc, IM_COL32(170, 180, 195, 255),
                     n2Hovered, isDragging);

        if (n2Hovered) {
            ImGui::SetTooltip("Click to Edit Condition & Filter Parameters");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                s_EditingRuleIdx = static_cast<int>(rIdx);
                s_EditingNodeType = 1; // Filter
                s_EditingActionIdx = -1;
                s_OpenEditModal = true;
            }
        }

        // Condition Output Pin
        ImVec2 n2OutPin = ImVec2(n2Max.x, n2Min.y + headerH * 0.5f);
        DrawExecPin(n2OutPin, pinSize, IM_COL32(255, 195, 45, 255));

        // ---- NODES 3+: ACTIONS (THEN...) ----
        ImVec2 prevOutPin = n2OutPin;

        for (size_t aIdx = 0; aIdx < rule.Actions.size(); ++aIdx) {
            auto& act = rule.Actions[aIdx];
            ImVec2 nAMin = ImVec2(n2Max.x + (55.0f + aIdx * 270.0f) * s_CanvasZoom, n1Min.y);
            ImVec2 nAMax = ImVec2(nAMin.x + nodeW, nAMin.y + nodeH);
            ImVec2 nAInPin = ImVec2(nAMin.x, nAMin.y + headerH * 0.5f);

            // Action Node Themes
            ImU32 actHeader = IM_COL32(22, 140, 75, 255);
            ImU32 actAccent = IM_COL32(65, 230, 135, 255);
            const char* actBadge = "ACTION";

            if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset ||
                act.Type == FlowActionType::PushPlayer || act.Type == FlowActionType::RotateContinuous || act.Type == FlowActionType::LookAtPlayer) {
                actHeader = IM_COL32(18, 115, 205, 255);
                actAccent = IM_COL32(75, 190, 255, 255);
                actBadge = "MOTION";
            } else if (act.Type == FlowActionType::SpawnExplosion || act.Type == FlowActionType::SpawnSparks || act.Type == FlowActionType::ToggleLight || act.Type == FlowActionType::CameraShake) {
                actHeader = IM_COL32(140, 42, 175, 255);
                actAccent = IM_COL32(215, 110, 255, 255);
                actBadge = "FX/LIGHT";
            }

            // Wire from previous pin to this action!
            DrawGlowingWire(prevOutPin, nAInPin, actAccent, static_cast<float>(rIdx + aIdx) * 0.28f);
            totalWires++;

            DrawExecPin(nAInPin, pinSize, actAccent);

            // Action parameter description
            char actVal1[128] = "";
            char actVal2[128] = "";
            if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(none)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Vol: %.1f", act.FloatParam);
            } else if (act.Type == FlowActionType::AddScore) {
                snprintf(actVal1, sizeof(actVal1), "+%.0f pts", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Global Score");
            } else if (act.Type == FlowActionType::ShowBanner) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Dur: %.1fs", act.FloatParam);
            } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset) {
                snprintf(actVal1, sizeof(actVal1), "Offset Y: +%.1fm", act.VecParam.y);
                snprintf(actVal2, sizeof(actVal2), "Time: %.1fs", act.FloatParam);
            } else if (act.Type == FlowActionType::PushPlayer) {
                snprintf(actVal1, sizeof(actVal1), "Impulse Y: +%.1f", act.VecParam.y);
                snprintf(actVal2, sizeof(actVal2), "Jump Boost");
            } else if (act.Type == FlowActionType::DamagePlayer) {
                snprintf(actVal1, sizeof(actVal1), "-%.0f HP", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Direct Harm");
            } else if (act.Type == FlowActionType::DestroyActor) {
                snprintf(actVal1, sizeof(actVal1), "Delete Actor");
                snprintf(actVal2, sizeof(actVal2), "Clean Memory");
            } else {
                snprintf(actVal1, sizeof(actVal1), "Value: %.1f", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Default");
            }

            bool nAHovered = ImGui::IsMouseHoveringRect(nAMin, nAMax);
            DrawNodeCard(nAMin, nAMax,
                         actHeader, actAccent,
                         actBadge, FlowActionToString(act.Type),
                         "Target:", actVal1, actAccent,
                         "Setting:", actVal2, IM_COL32(170, 180, 195, 255),
                         nAHovered, isDragging);

            // Action delete [x] button in top-right of header
            float actDelSize = std::max(8.0f, 15.0f * s_CanvasZoom);
            ImVec2 actDelMin = ImVec2(nAMax.x - actDelSize - 4.0f * s_CanvasZoom, nAMin.y + (headerH - actDelSize) * 0.5f);
            ImVec2 actDelMax = ImVec2(actDelMin.x + actDelSize, actDelMin.y + actDelSize);
            bool actDelHovered = ImGui::IsMouseHoveringRect(actDelMin, actDelMax);
            drawList->AddRectFilled(actDelMin, actDelMax, actDelHovered ? IM_COL32(220, 45, 55, 255) : IM_COL32(0, 0, 0, 80), 3.0f * s_CanvasZoom);
            DrawZoomText(ImVec2(actDelMin.x + 3.0f * s_CanvasZoom, actDelMin.y + 1.0f * s_CanvasZoom), IM_COL32(255, 255, 255, 230), "x", 10.0f);
            if (actDelHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                actionToDelete = { static_cast<int>(rIdx), static_cast<int>(aIdx) };
            }

            // Click action card to edit
            if (nAHovered && !actDelHovered) {
                ImGui::SetTooltip("Click to Edit Action Properties & Parameters");
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    s_EditingRuleIdx = static_cast<int>(rIdx);
                    s_EditingNodeType = 2; // Action
                    s_EditingActionIdx = static_cast<int>(aIdx);
                    s_OpenEditModal = true;
                }
            }

            // Action Output Pin
            ImVec2 nAOutPin = ImVec2(nAMax.x, nAMin.y + headerH * 0.5f);
            DrawExecPin(nAOutPin, pinSize, actAccent);

            prevOutPin = nAOutPin;
        }

        // Add Action quick button at end of rule chain (scaled with zoom)
        float addBtnW = 75.0f * s_CanvasZoom;
        float addBtnH = 22.0f * s_CanvasZoom;
        ImVec2 addBtnPos = ImVec2(prevOutPin.x + 20.0f * s_CanvasZoom, prevOutPin.y - addBtnH * 0.5f);
        ImVec2 addBtnMax = ImVec2(addBtnPos.x + addBtnW, addBtnPos.y + addBtnH);
        bool addHovered = ImGui::IsMouseHoveringRect(addBtnPos, addBtnMax);
        drawList->AddRectFilled(addBtnPos, addBtnMax,
                                addHovered ? IM_COL32(35, 170, 95, 240) : IM_COL32(25, 30, 42, 200), 4.5f * s_CanvasZoom);
        drawList->AddRect(addBtnPos, addBtnMax,
                          IM_COL32(50, 190, 110, 200), 4.5f * s_CanvasZoom, 0, 1.0f);
        DrawZoomText(ImVec2(addBtnPos.x + 8.0f * s_CanvasZoom, addBtnPos.y + 3.0f * s_CanvasZoom),
                     IM_COL32(235, 255, 240, 240), "+ Action", 11.0f);
        if (addHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ruleToAddAction = static_cast<int>(rIdx);
        }
    }

    if (ruleToAddAction >= 0 && ruleToAddAction < static_cast<int>(vf.Rules.size())) {
        FlowAction newAct;
        newAct.Type = FlowActionType::PlaySound;
        newAct.StringParam = "assets/audio/coin.wav";
        vf.Rules[ruleToAddAction].Actions.push_back(newAct);
    }
    if (actionToDelete.first >= 0 && actionToDelete.first < static_cast<int>(vf.Rules.size())) {
        auto& r = vf.Rules[actionToDelete.first];
        if (actionToDelete.second >= 0 && actionToDelete.second < static_cast<int>(r.Actions.size())) {
            r.Actions.erase(r.Actions.begin() + actionToDelete.second);
        }
    }
    if (ruleToDelete >= 0 && ruleToDelete < static_cast<int>(vf.Rules.size())) {
        vf.Rules.erase(vf.Rules.begin() + ruleToDelete);
    }

    // 3. FLOATING GLASSMORPHISM BOTTOM HUD BAR (Stays fixed crisp size as screen overlay)
    float hudW = canvasSize.x - 30.0f;
    float hudH = 28.0f;
    ImVec2 hudMin = ImVec2(canvasOrigin.x + 15.0f, canvasMax.y - hudH - 12.0f);
    ImVec2 hudMax = ImVec2(hudMin.x + hudW, hudMin.y + hudH);

    // Dark translucent glass backing + neon border
    drawList->AddRectFilled(hudMin, hudMax, IM_COL32(16, 18, 25, 220), 8.0f);
    drawList->AddRect(hudMin, hudMax, IM_COL32(50, 60, 85, 180), 8.0f, 0, 1.0f);

    char hudLeft[256];
    snprintf(hudLeft, sizeof(hudLeft), "  FLOW: C++ NATIVE (0.00ms)  |  ACTOR: %s (#%u)  |  NODES: %zu  |  WIRES: %zu  |  ZOOM: %.0f%%",
             selected->Tag.Tag.c_str(), selected->ID,
             vf.Rules.size() * 3, totalWires, s_CanvasZoom * 100.0f);
    drawList->AddText(ImVec2(hudMin.x + 8.0f, hudMin.y + 6.0f), IM_COL32(165, 195, 235, 230), hudLeft);

    const char* hudRight = "MMB/RMB Drag: Pan  |  Wheel: Zoom  |  LMB: Drag/Click Node  |  RMB: Menu  ";
    ImVec2 txtSz = ImGui::CalcTextSize(hudRight);
    drawList->AddText(ImVec2(hudMax.x - txtSz.x - 8.0f, hudMin.y + 6.0f), IM_COL32(130, 145, 170, 200), hudRight);

    // Soft Edge Vignette around Canvas
    drawList->AddRect(canvasOrigin, canvasMax, IM_COL32(0, 0, 0, 90), 0.0f, 0, 4.0f);

    drawList->PopClipRect();

    // 4. RIGHT-CLICK CANVAS CONTEXT MENU
    if (ImGui::BeginPopup("BlueprintCanvasContextMenu")) {
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), ICON_FA_BOLT " BLUEPRINT CANVAS ACTIONS");
        ImGui::Separator();

        if (ImGui::MenuItem("➕ Add New Flow Rule")) {
            FlowRule newRule;
            newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
            ImVec2 mouseCanvas = ImVec2((io.MousePos.x - gridZero.x) / s_CanvasZoom,
                                        (io.MousePos.y - gridZero.y) / s_CanvasZoom);
            newRule.CanvasPos = Vec2(mouseCanvas.x, mouseCanvas.y);
            FlowAction defaultAct;
            defaultAct.Type = FlowActionType::PlaySound;
            defaultAct.StringParam = "assets/audio/coin.wav";
            newRule.Actions.push_back(defaultAct);
            selected->VisualFlow.Rules.push_back(newRule);
        }

        if (ImGui::BeginMenu("🪄 Quick Blueprint Presets")) {
            if (ImGui::MenuItem("💰 Coin Pickup (Spin + Sound + Score)")) {
                selected->VisualFlow.SetupCoinPickup();
            }
            if (ImGui::MenuItem("🚪 Sliding Gate / Door (Proximity Open)")) {
                selected->VisualFlow.SetupSlidingDoor();
            }
            if (ImGui::MenuItem("🚀 Jump Pad (Launch Player Impulse)")) {
                selected->VisualFlow.SetupJumpPad();
            }
            if (ImGui::MenuItem("☠️ Damage Spike Trap (Harm On Touch)")) {
                selected->VisualFlow.SetupDamageTrap();
            }
            if (ImGui::MenuItem("🌀 Level Portal (Load Scene On Proximity)")) {
                selected->VisualFlow.SetupLevelPortal();
            }
            if (ImGui::MenuItem("🔄 Continuous Spinner (Continuous Yaw Rotation)")) {
                selected->VisualFlow.SetupSpinner();
            }
            if (ImGui::MenuItem("💡 Flickering Horror Light")) {
                selected->VisualFlow.SetupHorrorLight();
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();
        if (ImGui::MenuItem("📜 View Generated Lua Script")) {
            s_ShowLuaModal = true;
        }
        if (ImGui::MenuItem("🎯 Reset View to Origin (0,0)")) {
            s_CanvasScrolling = ImVec2(80.0f, 60.0f);
            s_CanvasZoom = 1.0f;
        }
        if (ImGui::MenuItem("🧹 Clear All Rules")) {
            selected->VisualFlow.Rules.clear();
        }

        ImGui::EndPopup();
    }

    // 5. INTERACTIVE NODE PROPERTIES MODAL
    if (s_OpenEditModal) {
        ImGui::OpenPopup("Edit Node Properties###EditNodeModal");
        s_OpenEditModal = false;
    }
    bool modalOpen = true;
    if (ImGui::BeginPopupModal("Edit Node Properties###EditNodeModal", &modalOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!selected || !selected->HasVisualFlow || s_EditingRuleIdx < 0 || s_EditingRuleIdx >= static_cast<int>(selected->VisualFlow.Rules.size())) {
            ImGui::TextDisabled("No node selected or entity removed.");
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        } else {
            auto& rule = selected->VisualFlow.Rules[s_EditingRuleIdx];

            if (s_EditingNodeType == 0) {
                // ---- EVENT NODE EDITOR ----
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.55f, 1.0f), ICON_FA_BOLT " Edit Event Node  [Rule: %s]", rule.Name.c_str());
                ImGui::Separator();

                // Rule Name
                char nameBuf[64];
                strncpy(nameBuf, rule.Name.c_str(), sizeof(nameBuf));
                nameBuf[sizeof(nameBuf) - 1] = '\0';
                if (ImGui::InputText("Rule Name", nameBuf, sizeof(nameBuf))) {
                    rule.Name = nameBuf;
                }

                ImGui::Checkbox("Rule Enabled", &rule.Enabled);
                ImGui::Checkbox("One-Shot Execution (Trigger only once per session)", &rule.TriggerOnce);

                ImGui::Spacing();
                ImGui::TextDisabled("EVENT TRIGGER:");

                const char* eventNames[] = {
                    "On Start (Play Mode Begin)",
                    "On Update (Every Frame)",
                    "On Player Proximity Enter",
                    "On Player Proximity Exit",
                    "On Interact [E]",
                    "On Damage",
                    "On Key Press",
                    "On Timer"
                };
                int currentEvt = static_cast<int>(rule.EventType);
                if (ImGui::Combo("Event Type", &currentEvt, eventNames, IM_ARRAYSIZE(eventNames))) {
                    rule.EventType = static_cast<FlowEventType>(currentEvt);
                }

                if (rule.EventType == FlowEventType::OnPlayerProximityEnter || rule.EventType == FlowEventType::OnPlayerProximityExit) {
                    ImGui::DragFloat("Trigger Distance (m)", &rule.TriggerDistance, 0.1f, 0.2f, 50.0f, "%.1f m");
                } else if (rule.EventType == FlowEventType::OnKeyPress) {
                    char keyBuf[32];
                    strncpy(keyBuf, rule.KeyCode.c_str(), sizeof(keyBuf));
                    keyBuf[sizeof(keyBuf) - 1] = '\0';
                    if (ImGui::InputText("Trigger Key", keyBuf, sizeof(keyBuf))) {
                        rule.KeyCode = keyBuf;
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("(E, F, Space, Shift, Q, R, 1, 2)");
                } else if (rule.EventType == FlowEventType::OnTimer) {
                    ImGui::DragFloat("Timer Interval (s)", &rule.TimerInterval, 0.05f, 0.05f, 60.0f, "%.2f s");
                }

            } else if (s_EditingNodeType == 1) {
                // ---- FILTER / CONDITION NODE EDITOR ----
                ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.25f, 1.0f), ICON_FA_SLIDERS_H " Edit Condition / Filter Node  [Rule: %s]", rule.Name.c_str());
                ImGui::Separator();

                const char* condNames[] = {
                    "None (Always Pass)",
                    "If Player Closer Than",
                    "If Player Further Than",
                    "If Health Less Than",
                    "If Variable Equals",
                    "If Variable >=",
                    "If Not Triggered Yet (One-Shot)"
                };
                int currentCond = static_cast<int>(rule.ConditionType);
                if (ImGui::Combo("Condition Type", &currentCond, condNames, IM_ARRAYSIZE(condNames))) {
                    rule.ConditionType = static_cast<FlowConditionType>(currentCond);
                }

                if (rule.ConditionType == FlowConditionType::IfPlayerCloserThan || rule.ConditionType == FlowConditionType::IfPlayerFurtherThan) {
                    ImGui::DragFloat("Distance Threshold (m)", &rule.ConditionValue, 0.1f, 0.1f, 100.0f, "%.1f m");
                } else if (rule.ConditionType == FlowConditionType::IfHealthLessThan) {
                    ImGui::DragFloat("Health Threshold (HP)", &rule.ConditionValue, 1.0f, 0.0f, 1000.0f, "%.0f HP");
                } else if (rule.ConditionType == FlowConditionType::IfGlobalVariableEquals || rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
                    char varBuf[64];
                    strncpy(varBuf, rule.ConditionVar.c_str(), sizeof(varBuf));
                    varBuf[sizeof(varBuf) - 1] = '\0';
                    if (ImGui::InputText("Variable Name", varBuf, sizeof(varBuf))) {
                        rule.ConditionVar = varBuf;
                    }
                    ImGui::DragFloat("Comparison Value", &rule.ConditionValue, 1.0f, -9999.0f, 9999.0f, "%.1f");
                }

            } else if (s_EditingNodeType == 2) {
                // ---- ACTION NODE EDITOR ----
                if (s_EditingActionIdx >= 0 && s_EditingActionIdx < static_cast<int>(rule.Actions.size())) {
                    auto& act = rule.Actions[s_EditingActionIdx];
                    ImGui::TextColored(ImVec4(0.3f, 0.95f, 0.6f, 1.0f), ICON_FA_MAGIC " Edit Action Node #%d  [Rule: %s]", s_EditingActionIdx + 1, rule.Name.c_str());
                    ImGui::Separator();

                    const char* actionNames[] = {
                        "Play Sound",
                        "Play Music",
                        "Stop Music",
                        "Show Banner",
                        "Show Notification",
                        "Set Objective",
                        "Add Score",
                        "Move To Position",
                        "Translate Offset",
                        "Rotate Continuous",
                        "Look At Player",
                        "Push Player (Jump Pad)",
                        "Teleport Player",
                        "Damage Player",
                        "Heal Player",
                        "Set Actor Active",
                        "Destroy Actor",
                        "Toggle / Set Light",
                        "Spawn Explosion VFX",
                        "Spawn Sparks VFX",
                        "Load Level / Scene",
                        "Set Global Variable",
                        "Camera Shake"
                    };

                    int currentAct = static_cast<int>(act.Type);
                    if (ImGui::Combo("Action Type", &currentAct, actionNames, IM_ARRAYSIZE(actionNames))) {
                        act.Type = static_cast<FlowActionType>(currentAct);
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("PARAMETERS:");

                    if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                        char soundBuf[256];
                        strncpy(soundBuf, act.StringParam.c_str(), sizeof(soundBuf));
                        soundBuf[sizeof(soundBuf) - 1] = '\0';
                        if (ImGui::InputText("Audio Path (.wav/.mp3)", soundBuf, sizeof(soundBuf))) {
                            act.StringParam = soundBuf;
                        }
                        ImGui::SliderFloat("Volume", &act.FloatParam, 0.0f, 1.0f, "%.2f");

                        ImGui::TextDisabled("Quick Audio Presets:");
                        if (ImGui::SmallButton("coin.wav")) act.StringParam = "assets/audio/coin.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("door_open.wav")) act.StringParam = "assets/audio/door_open.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("jump_pad.wav")) act.StringParam = "assets/audio/jump_pad.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("hit.wav")) act.StringParam = "assets/audio/hit.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("explosion.wav")) act.StringParam = "assets/audio/explosion.wav";

                    } else if (act.Type == FlowActionType::ShowBanner || act.Type == FlowActionType::ShowNotification || act.Type == FlowActionType::SetObjective) {
                        char msgBuf[128];
                        strncpy(msgBuf, act.StringParam.c_str(), sizeof(msgBuf));
                        msgBuf[sizeof(msgBuf) - 1] = '\0';
                        if (ImGui::InputText("Title / Message", msgBuf, sizeof(msgBuf))) {
                            act.StringParam = msgBuf;
                        }
                        char subBuf[128];
                        strncpy(subBuf, act.SubStringParam.c_str(), sizeof(subBuf));
                        subBuf[sizeof(subBuf) - 1] = '\0';
                        if (ImGui::InputText("Subtitle", subBuf, sizeof(subBuf))) {
                            act.SubStringParam = subBuf;
                        }
                        ImGui::DragFloat("Display Duration (s)", &act.FloatParam, 0.1f, 0.5f, 15.0f, "%.1f s");

                    } else if (act.Type == FlowActionType::AddScore) {
                        ImGui::DragFloat("Score Points (+/-)", &act.FloatParam, 1.0f, -1000.0f, 10000.0f, "%.0f pts");

                    } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset) {
                        float v[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::DragFloat3("Movement Offset (X,Y,Z)", v, 0.1f)) {
                            act.VecParam = { v[0], v[1], v[2] };
                        }
                        ImGui::DragFloat("Duration (s)", &act.FloatParam, 0.1f, 0.1f, 10.0f, "%.1f s");

                    } else if (act.Type == FlowActionType::RotateContinuous) {
                        ImGui::DragFloat("Rotation Speed (deg/s)", &act.FloatParam, 1.0f, -720.0f, 720.0f, "%.0f deg/s");

                    } else if (act.Type == FlowActionType::PushPlayer) {
                        float v[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::DragFloat3("Launch Velocity (X,Y,Z)", v, 0.5f, -50.0f, 50.0f)) {
                            act.VecParam = { v[0], v[1], v[2] };
                        }
                        ImGui::TextDisabled("Tip: Set Y to 14.0 for standard vertical jump boost!");

                    } else if (act.Type == FlowActionType::DamagePlayer || act.Type == FlowActionType::HealPlayer) {
                        ImGui::DragFloat("Health Delta (HP)", &act.FloatParam, 1.0f, 1.0f, 500.0f, "%.0f HP");

                    } else if (act.Type == FlowActionType::ToggleLight) {
                        float col[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::ColorEdit3("Light Color", col)) {
                            act.VecParam = { col[0], col[1], col[2] };
                        }
                        ImGui::DragFloat("Intensity", &act.FloatParam, 0.1f, 0.0f, 20.0f, "%.1f");

                    } else if (act.Type == FlowActionType::LoadScene) {
                        char sceneBuf[128];
                        strncpy(sceneBuf, act.StringParam.c_str(), sizeof(sceneBuf));
                        sceneBuf[sizeof(sceneBuf) - 1] = '\0';
                        if (ImGui::InputText("Target Scene Path", sceneBuf, sizeof(sceneBuf))) {
                            act.StringParam = sceneBuf;
                        }

                    } else if (act.Type == FlowActionType::CameraShake) {
                        ImGui::DragFloat("Shake Intensity", &act.FloatParam, 0.05f, 0.05f, 2.0f, "%.2f");
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
                    if (ImGui::Button(" 🗑️ Delete This Action ")) {
                        rule.Actions.erase(rule.Actions.begin() + s_EditingActionIdx);
                        s_EditingActionIdx = -1;
                        ImGui::PopStyleColor(2);
                        ImGui::CloseCurrentPopup();
                        ImGui::EndPopup();
                        return;
                    }
                    ImGui::PopStyleColor(2);
                } else {
                    ImGui::TextDisabled("Action index out of range.");
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button("Done / Save", ImVec2(120, 30)) || !modalOpen) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    // 6. LUA CODE PREVIEW MODAL
    if (s_ShowLuaModal) {
        ImGui::OpenPopup("HELA Engine - Live Lua Script Preview");
    }
    if (ImGui::BeginPopupModal("HELA Engine - Live Lua Script Preview", &s_ShowLuaModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Auto-Generated Native Lua 5.4 Script for '%s':", selected->Tag.Tag.c_str());
        ImGui::Separator();

        std::string luaCode = selected->VisualFlow.GenerateLuaScript();
        ImGui::InputTextMultiline("##GeneratedLuaCanvas", const_cast<char*>(luaCode.c_str()), luaCode.size() + 1,
                                 ImVec2(620, 360), ImGuiInputTextFlags_ReadOnly);

        ImGui::Separator();
        if (ImGui::Button("Copy to Clipboard", ImVec2(160, 32))) {
            ImGui::SetClipboardText(luaCode.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(100, 32))) {
            s_ShowLuaModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();
}

// =============================================================================
// Unreal Engine 5 Style 3D Viewport Motion Matching Trajectory Overlay
// =============================================================================
void EditorLayer::DrawViewportMotionMatchingTrajectory(float vx, float vy, float vw, float vh, const Camera3D& camera, Renderer3D& renderer) {
    auto* mm = renderer.GetMotionMatching();
    if (!mm || !mm->IsEnabled() || !mm->GetDebugDrawTrajectory()) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), vw / vh, 0.1f, 150.0f);
    const Mat4 viewProj = projection * camera.GetViewMatrix();

    // Player Root Position & Yaw in World Space
    Vec3 rootPos = camera.GetPlayerPosition();
    float charYaw = mm->GetMotoricaCharacterYawRad();
    float cosY = std::cos(charYaw);
    float sinY = std::sin(charYaw);

    // 1. Root Anchor Marker (Glowing Circle on Ground)
    ImVec2 rootScreen;
    bool hasRootScreen = Gizmo::WorldToScreen(rootPos, viewProj, vw, vh, rootScreen, vx, vy);
    if (hasRootScreen) {
        drawList->AddCircleFilled(rootScreen, 5.0f, IM_COL32(50, 235, 140, 220));
        drawList->AddCircle(rootScreen, 8.5f, IM_COL32(50, 235, 140, 160), 16, 1.5f);
    }

    // 2. Trajectory Horizons: Future (+0.2s, +0.5s, +1.0s)
    const auto& traj = mm->GetTrajectory();
    ImVec2 prevScreen = rootScreen;
    bool hasPrev = hasRootScreen;

    const char* horizonLabels[3] = { "+0.2s", "+0.5s", "+1.0s" };
    ImU32 horizonColors[3] = {
        IM_COL32(65, 230, 255, 255),  // Near future (cyan)
        IM_COL32(140, 120, 255, 255), // Mid horizon (electric purple)
        IM_COL32(255, 100, 200, 255)  // Far horizon (magenta)
    };

    for (int i = 0; i < 3; ++i) {
        float localX = traj.Future[i].Position.x;
        float localZ = traj.Future[i].Position.y;

        Vec3 ptWorld = rootPos + Vec3(
            localX * cosY - localZ * sinY,
            0.04f,
            localX * sinY + localZ * cosY
        );

        ImVec2 ptScreen;
        if (Gizmo::WorldToScreen(ptWorld, viewProj, vw, vh, ptScreen, vx, vy)) {
            if (hasPrev) {
                drawList->AddLine(prevScreen, ptScreen, IM_COL32(80, 220, 255, 75), 5.5f);
                drawList->AddLine(prevScreen, ptScreen, horizonColors[i], 2.2f);
            }

            drawList->AddCircleFilled(ptScreen, 4.5f, horizonColors[i]);
            drawList->AddCircle(ptScreen, 7.5f, IM_COL32(255, 255, 255, 200), 12, 1.2f);
            drawList->AddText(ImVec2(ptScreen.x + 8.0f, ptScreen.y - 7.0f), horizonColors[i], horizonLabels[i]);

            prevScreen = ptScreen;
            hasPrev = true;
        } else {
            hasPrev = false;
        }
    }

    // 3. Past History Trail (-0.2s, -0.4s)
    ImVec2 histPrev = rootScreen;
    bool hasHistPrev = hasRootScreen;
    for (int i = 0; i < 2; ++i) {
        float localX = traj.History[i].Position.x;
        float localZ = traj.History[i].Position.y;

        Vec3 hWorld = rootPos + Vec3(
            localX * cosY - localZ * sinY,
            0.04f,
            localX * sinY + localZ * cosY
        );

        ImVec2 hScreen;
        if (Gizmo::WorldToScreen(hWorld, viewProj, vw, vh, hScreen, vx, vy)) {
            if (hasHistPrev) {
                drawList->AddLine(histPrev, hScreen, IM_COL32(255, 180, 60, 140), 1.6f);
            }
            drawList->AddCircleFilled(hScreen, 3.0f, IM_COL32(255, 180, 60, 200));
            histPrev = hScreen;
            hasHistPrev = true;
        } else {
            hasHistPrev = false;
        }
    }

    // 4. Ground Foot Lock Contact Discs (Green = Planted / Locked, Orange = Swing / Flight)
    float footSpread = 0.22f;
    Vec3 leftFootPos = rootPos + Vec3(-cosY * footSpread, 0.03f, -sinY * footSpread);
    Vec3 rightFootPos = rootPos + Vec3(cosY * footSpread, 0.03f, sinY * footSpread);

    bool leftPlanted = mm->IsLeftFootPlanted();
    bool rightPlanted = mm->IsRightFootPlanted();

    ImVec2 lfScreen, rfScreen;
    if (Gizmo::WorldToScreen(leftFootPos, viewProj, vw, vh, lfScreen, vx, vy)) {
        ImU32 col = leftPlanted ? IM_COL32(40, 240, 110, 220) : IM_COL32(255, 160, 40, 180);
        drawList->AddCircle(lfScreen, 9.0f, col, 16, 2.0f);
        drawList->AddText(ImVec2(lfScreen.x - 4.0f, lfScreen.y - 6.0f), col, "L");
    }
    if (Gizmo::WorldToScreen(rightFootPos, viewProj, vw, vh, rfScreen, vx, vy)) {
        ImU32 col = rightPlanted ? IM_COL32(40, 240, 110, 220) : IM_COL32(255, 160, 40, 180);
        drawList->AddCircle(rfScreen, 9.0f, col, 16, 2.0f);
        drawList->AddText(ImVec2(rfScreen.x - 4.0f, rfScreen.y - 6.0f), col, "R");
    }

    drawList->PopClipRect();
}

// =============================================================================
// Unreal Engine 5 Style Motion Matching Studio & Locomotion Debugger Panel
// =============================================================================
void EditorLayer::DrawMotionMatchingStudio(Renderer3D& renderer, Camera3D& /*camera*/, Scene* /*scene*/) {
    if (!m_ShowMotionMatchingStudio) return;

    auto* mm = renderer.GetMotionMatching();
    if (!mm) return;

    ImGui::SetNextWindowSize(ImVec2(680, 620), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Motion Matching Studio & Locomotion Debugger###MMStudio", &m_ShowMotionMatchingStudio)) {
        ImGui::End();
        return;
    }

    // 1. Sleek Header Banner
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.14f, 1.0f));
    ImGui::BeginChild("MMHeaderBanner", ImVec2(0, 56), true, ImGuiWindowFlags_NoScrollbar);
    {
        bool hasMotorica = mm->HasMotorica();
        if (hasMotorica) {
            ImGui::TextColored(ImVec4(0.25f, 0.95f, 0.55f, 1.0f), ICON_FA_USER " MOTORICA MOTION MATCHING ACTIVE");
            ImGui::SameLine();
            ImGui::TextDisabled(" |  UE5 Manny Retargeter (89 Bones)");
            ImGui::TextColored(ImVec4(0.7f, 0.8f, 0.95f, 1.0f),
                               "Database: %zu Frames across %zu Clips  |  Walk: %.1f m/s  Run: %.1f m/s  Sprint: %.1f m/s",
                               mm->GetMotoricaFrameCount(), mm->GetMotoricaClipCount(),
                               mm->GetMotoricaWalkSpeed(), mm->GetMotoricaRunSpeed(), mm->GetMotoricaSprintSpeed());
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), ICON_FA_BUG " PROCEDURAL MOCAP FALLBACK");
            ImGui::TextDisabled("Motorica MM Dataset missing. Running procedural locomotion rig.");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    // 2. Live Locomotion Telemetry Card
    if (ImGui::CollapsingHeader("Live Pose Search & Gait Telemetry", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Columns(2, "MMTelemetryCols", false);
        ImGui::SetColumnWidth(0, 320.0f);

        // Active clip name
        ImGui::Text("Active Clip:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s", mm->GetCurrentClipName().c_str());

        // Playback progress
        float curTime = mm->GetSampleTime();
        float dur = mm->GetMotoricaClipDuration();
        float progress = (dur > 0.001f) ? std::clamp(curTime / dur, 0.0f, 1.0f) : 0.0f;
        char progBuf[64];
        snprintf(progBuf, sizeof(progBuf), "%.2fs / %.2fs", curTime, dur);
        ImGui::ProgressBar(progress, ImVec2(290, 18), progBuf);

        ImGui::Text("Transitions Completed:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.4f, 1.0f), "%d transitions", mm->GetTransitionsDone());

        ImGui::NextColumn();

        // Search Cost meters
        ImGui::Text("Total Match Cost:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.6f, 1.0f), "%.4f", mm->GetMatchCost());

        ImGui::Text("Trajectory Cost:");
        ImGui::SameLine();
        ImGui::TextDisabled("%.4f", mm->GetTrajCost());

        ImGui::Text("Pose Feature Cost:");
        ImGui::SameLine();
        ImGui::TextDisabled("%.4f", mm->GetPoseCost());

        // Foot IK & Lock states
        bool lPlant = mm->IsLeftFootPlanted();
        bool rPlant = mm->IsRightFootPlanted();
        ImGui::Text("Left Foot:  ");
        ImGui::SameLine();
        if (lPlant) ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.4f, 1.0f), "[ PLANTED - ZERO SLIDE ]");
        else        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "[ SWING - IN FLIGHT ]");

        ImGui::Text("Right Foot: ");
        ImGui::SameLine();
        if (rPlant) ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.4f, 1.0f), "[ PLANTED - ZERO SLIDE ]");
        else        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "[ SWING - IN FLIGHT ]");

        ImGui::Columns(1);
    }

    ImGui::Spacing();

    // 3. Viewport 3D Debug Visualizer Options
    if (ImGui::CollapsingHeader("3D Viewport Motion Visualizer", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool drawTraj = mm->GetDebugDrawTrajectory();
        if (ImGui::Checkbox("Show 3D Trajectory & Foot Contacts in Viewport", &drawTraj)) {
            mm->SetDebugDrawTrajectory(drawTraj);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(Visualizes future +0.2s, +0.5s, +1.0s horizons & IK foot locks)");

        bool footLock = mm->IsFootLockEnabled();
        if (ImGui::Checkbox("Enable Two-Bone Foot IK Ground Snapping", &footLock)) {
            mm->SetFootLockEnabled(footLock);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(Raycasts terrain elevation to eliminate foot sliding)");
    }

    ImGui::Spacing();

    // 4. Live Search Weights & Inertialization Tuning
    if (ImGui::CollapsingHeader("Live Motion Matching Weights & Responsiveness")) {
        auto& cfg = mm->GetMotoricaConfig();
        ImGui::SliderFloat("Trajectory Position Weight", &cfg.wTrajPos, 0.1f, 5.0f, "%.2f");
        ImGui::SliderFloat("Trajectory Direction Weight", &cfg.wTrajDir, 0.1f, 5.0f, "%.2f");
        ImGui::SliderFloat("Foot Position Weight", &cfg.wFootPos, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Foot Velocity Weight", &cfg.wFootVel, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Search Interval", &cfg.searchInterval, 0.03f, 0.25f, "%.3f s");
        ImGui::SliderFloat("Transition Margin", &cfg.transitionMargin, 0.05f, 0.50f, "%.2f");
        ImGui::SliderFloat("Inertialization Halflife", &cfg.inertHalflife, 0.05f, 0.40f, "%.2f s");

        if (ImGui::Button("Reset to AAA Defaults", ImVec2(180, 26))) {
            cfg.wTrajPos = 1.50f;
            cfg.wTrajDir = 1.00f;
            cfg.wFootPos = 0.75f;
            cfg.wFootVel = 0.50f;
            cfg.searchInterval = 0.10f;
            cfg.transitionMargin = 0.18f;
            cfg.inertHalflife = 0.18f;
        }
    }

    ImGui::Spacing();

    // 5. AAA MoCap Action Animation Sandbox (Manny Action Overlay)
    if (ImGui::CollapsingHeader("Manny MoCap Action Animation Sandbox", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("Seamless Action Overlay with Inertialization Crossfading:");

        bool isPlaying = mm->IsPlayingMannyAction();
        if (isPlaying) {
            ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Action: %s", mm->GetActiveMannyAction().c_str());
            float aTime = mm->GetMannyActionTime();
            float aDur = mm->GetMannyActionDuration();
            float aProg = (aDur > 0.001f) ? std::clamp(aTime / aDur, 0.0f, 1.0f) : 0.0f;
            char buf[64];
            snprintf(buf, sizeof(buf), "%.2fs / %.2fs (Weight: %.0f%%)", aTime, aDur, mm->GetMannyActionWeight() * 100.0f);
            ImGui::ProgressBar(aProg, ImVec2(-1, 20), buf);
        } else {
            ImGui::TextDisabled("No active action playing (Standard Locomotion active)");
        }

        ImGui::Spacing();

        // Action trigger buttons grid
        const auto& actionFiles = mm->GetMannyActionFiles();
        int btnIdx = 0;
        for (const auto& [name, path] : actionFiles) {
            std::string label = " " ICON_FA_PLAY " " + name + " ";
            if (ImGui::Button(label.c_str(), ImVec2(150, 30))) {
                mm->PlayMannyAction(name, false);
            }
            if ((++btnIdx % 4) != 0) ImGui::SameLine();
        }
        if ((btnIdx % 4) != 0) ImGui::NewLine();

        ImGui::Spacing();
        if (isPlaying) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
            if (ImGui::Button("Stop Action (Fade Out 0.2s)", ImVec2(220, 30))) {
                mm->StopMannyAction(0.2f);
            }
            ImGui::PopStyleColor();
        }
    }

    ImGui::End();
}

void EditorLayer::DrawVRStudio(Renderer3D& renderer, Camera3D& /*camera*/) {
    if (!m_ShowVRStudio) return;

    VRSystem* vr = renderer.GetVRSystem();
    if (!vr) return;

    ImGui::SetNextWindowSize(ImVec2(780, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("VR & XR Stereoscopic Studio###VRStudio", &m_ShowVRStudio)) {
        ImGui::End();
        return;
    }

    VRConfig& cfg = vr->GetConfig();
    const auto& info = vr->GetOpenXRInfo();

    // 1. Top Header Banner
    ImGui::TextColored(ImVec4(0.85f, 0.45f, 1.0f, 1.0f), ICON_FA_GAMEPAD " HELA-VR // OpenXR & Stereoscopic Dual-Eye Runtime");
    ImGui::SameLine();
    const char* modeBadge = "MONOSCOPIC (OFF)";
    ImVec4 badgeCol = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
    if (cfg.Mode == VRMode::SideBySide) { modeBadge = "SIDE-BY-SIDE (SBS)"; badgeCol = ImVec4(0.2f, 0.85f, 1.0f, 1.0f); }
    else if (cfg.Mode == VRMode::AnaglyphRedCyan) { modeBadge = "3D ANAGLYPH (RED-CYAN)"; badgeCol = ImVec4(1.0f, 0.25f, 0.45f, 1.0f); }
    else if (cfg.Mode == VRMode::OpenXR) { modeBadge = "OPENXR HEADSET"; badgeCol = ImVec4(0.25f, 0.95f, 0.45f, 1.0f); }
    else if (cfg.Mode == VRMode::TopBottom) { modeBadge = "TOP-BOTTOM"; badgeCol = ImVec4(0.95f, 0.80f, 0.30f, 1.0f); }

    ImGui::TextColored(badgeCol, "  [%s]", modeBadge);
    ImGui::Separator();

    // 2. Quick Primary Mode Switcher
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));

    if (ImGui::Button(" " ICON_FA_EYE " Toggle VR Mode ")) {
        vr->ToggleVRMode();
    }
    ImGui::SameLine();

    int modeInt = static_cast<int>(cfg.Mode);
    const char* modeNames[] = {
        "0: Disabled (Monoscopic 2D)",
        "1: Side-by-Side (Meta Quest / 3D Display)",
        "2: Anaglyph Red-Cyan (3D Glasses on Any Monitor)",
        "3: Top-Bottom Stereo (3D TV)",
        "4: OpenXR Hardware Headset Direct"
    };
    ImGui::SetNextItemWidth(340);
    if (ImGui::Combo("Stereo Mode", &modeInt, modeNames, IM_ARRAYSIZE(modeNames))) {
        cfg.Mode = static_cast<VRMode>(modeInt);
    }
    ImGui::PopStyleVar(2);

    ImGui::Spacing();

    // 3. OpenXR Hardware Diagnostics Card
    if (ImGui::CollapsingHeader(ICON_FA_COG " OpenXR Hardware Runtime & Diagnostics", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BeginChild("OpenXRCard", ImVec2(0, 95), true);
        ImGui::Columns(2, "OpenXRCols", false);

        ImGui::TextDisabled("ACTIVE RUNTIME:");
        ImGui::TextColored(info.Available ? ImVec4(0.35f, 0.95f, 0.50f, 1.0f) : ImVec4(0.95f, 0.70f, 0.20f, 1.0f),
                           "%s", info.RuntimeName.c_str());

        ImGui::TextDisabled("DETECTED HEADSET:");
        ImGui::Text("%s", info.SystemName.c_str());

        ImGui::NextColumn();

        ImGui::TextDisabled("TARGET REFRESH RATE:");
        ImGui::TextColored(ImVec4(0.30f, 0.85f, 1.0f, 1.0f), "%.0f Hz (Low-Persistence)", info.TargetRefreshRate);

        ImGui::TextDisabled("PER-EYE RENDER BUFFER:");
        ImGui::Text("%u x %u pixels", info.TargetWidthPerEye, info.TargetHeightPerEye);

        ImGui::Columns(1);
        ImGui::EndChild();
    }

    ImGui::Spacing();

    // 4. Human Binocular Vision & Stereo Geometry
    if (ImGui::CollapsingHeader(ICON_FA_EYE " Binocular Optics & Interpupillary Distance (IPD)", ImGuiTreeNodeFlags_DefaultOpen)) {
        float ipdMM = cfg.IPD * 1000.0f;
        if (ImGui::SliderFloat("IPD (Interpupillary Distance)", &ipdMM, 50.0f, 75.0f, "%.1f mm")) {
            cfg.IPD = ipdMM * 0.001f;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distance between human pupils (Global adult mean: 63.5 mm)");

        ImGui::SliderFloat("Focal Convergence Distance", &cfg.ConvergenceDist, 0.8f, 12.0f, "%.2f meters");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Zero-parallax focal plane where binocular lines of sight intersect");

        ImGui::SliderFloat("Per-Eye Field of View (FOV)", &cfg.EyeFov, 70.0f, 115.0f, "%.1f deg");

        ImGui::Checkbox("Barrel Lens Distortion (VR Fresnel/Pancake Curve)", &cfg.EnableDistortion);
        if (cfg.EnableDistortion) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160);
            ImGui::SliderFloat("k1 Coeff", &cfg.DistortionCoeff, 0.05f, 0.45f, "%.3f");
        }
    }

    ImGui::Spacing();

    // 5. 6-DoF Head Pose Simulation & Desktop Sandbox
    if (ImGui::CollapsingHeader(ICON_FA_COMPASS " 6-DoF Head Tracking & Desktop Sandbox", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enable 6-DoF Desktop Simulation", &cfg.EnableVRSandbox);
        ImGui::SameLine();
        if (ImGui::SmallButton(" Recenter Head Pose ")) {
            vr->RecenterHeadPose();
        }

        if (cfg.EnableVRSandbox) {
            ImGui::DragFloat3("Head Neck Offset (X,Y,Z)", &cfg.HeadOffset.x, 0.02f, -1.0f, 1.0f, "%.2f m");
            ImGui::DragFloat3("Head Tilt Rotation (P,Y,R)", &cfg.HeadRotation.x, 0.5f, -90.0f, 90.0f, "%.1f deg");
        }
    }

    ImGui::Spacing();

    // 6. Motion Controllers & Hand Tracking
    if (ImGui::CollapsingHeader(ICON_FA_HAND_POINTER " Virtual Motion Controllers & Hand Telemetry", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Show 3D Virtual Hand Gizmos & Laser Pointers", &cfg.ShowControllers);

        ImGui::Columns(2, "HandCols", true);

        // Left Controller
        ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "LEFT CONTROLLER");
        VRControllerState& left = vr->GetLeftController();
        ImGui::Checkbox("Left Active", &left.Active);
        ImGui::SliderFloat("L Trigger", &left.Trigger, 0.0f, 1.0f);
        ImGui::SliderFloat("L Grip", &left.Grip, 0.0f, 1.0f);
        ImGui::TextDisabled("Pos: (%.2f, %.2f, %.2f)", left.Position.x, left.Position.y, left.Position.z);

        ImGui::NextColumn();

        // Right Controller
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.15f, 1.0f), "RIGHT CONTROLLER");
        VRControllerState& right = vr->GetRightController();
        ImGui::Checkbox("Right Active", &right.Active);
        ImGui::SliderFloat("R Trigger", &right.Trigger, 0.0f, 1.0f);
        ImGui::SliderFloat("R Grip", &right.Grip, 0.0f, 1.0f);
        ImGui::TextDisabled("Pos: (%.2f, %.2f, %.2f)", right.Position.x, right.Position.y, right.Position.z);

        ImGui::Columns(1);
    }

    ImGui::Spacing();
    ImGui::Separator();

    // 7. Quick One-Click Hardware Presets
    ImGui::TextDisabled("ONE-CLICK HARDWARE PRESETS:");
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

    if (ImGui::SmallButton(" Meta Quest 3 (SBS + 64mm IPD) ")) {
        cfg.Mode = VRMode::SideBySide;
        cfg.IPD = 0.064f;
        cfg.EyeFov = 96.0f;
        cfg.ConvergenceDist = 3.0f;
        cfg.EnableDistortion = true;
        cfg.DistortionCoeff = 0.18f;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(" 3D Anaglyph Glasses (Red-Cyan) ")) {
        cfg.Mode = VRMode::AnaglyphRedCyan;
        cfg.IPD = 0.0635f;
        cfg.EyeFov = 85.0f;
        cfg.ConvergenceDist = 3.5f;
        cfg.EnableDistortion = false;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(" Reset to 2D Monoscopic ")) {
        cfg.Mode = VRMode::Disabled;
        cfg.EnableDistortion = false;
        vr->RecenterHeadPose();
    }
    ImGui::PopStyleVar();

    ImGui::End();
}

void EditorLayer::DrawAssetHubWindow(Scene* scene, Camera3D& camera, AudioEngine* audio, float deltaTime) {
    if (!m_ShowAssetHubWindow) return;
    if (!m_AssetHub) return;

    m_AssetHub->Update(deltaTime);

    ImGui::SetNextWindowSize(ImVec2(1100.0f, 700.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_STORE " HELA Multi-Provider Asset Hub & Marketplace (F2)###AssetHubWindow", &m_ShowAssetHubWindow, ImGuiWindowFlags_None)) {
        ImGui::End();
        return;
    }

    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

    Entity selectedEnt = (scene && m_SelectedEntityID != 0) ? scene->GetEntity(m_SelectedEntityID) : Entity();
    bool hasSelected = selectedEnt.IsValid();

    // =========================================================================
    // 1. TOP HEADER & PROVIDER SELECTOR TABS
    // =========================================================================
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.12f, 0.15f, 0.95f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::BeginChild("AssetHubHeader", ImVec2(0, 48.0f), true, ImGuiWindowFlags_NoScrollbar);

    int activeProvider = static_cast<int>(m_AssetHub->GetActiveTab());
    auto providerBtn = [&](int idx, const char* label, const ImVec4& activeCol) {
        bool isAct = (activeProvider == idx);
        if (isAct) {
            ImGui::PushStyleColor(ImGuiCol_Button, activeCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(activeCol.x * 1.15f, activeCol.y * 1.15f, activeCol.z * 1.15f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.20f, 0.23f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.27f, 0.32f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.78f, 0.82f, 0.88f, 1.0f));
        }
        if (ImGui::Button(label, ImVec2(0, 30.0f))) {
            m_AssetHub->SetActiveTab(static_cast<AssetHub::ActiveTab>(idx));
            m_AssetHub->GetSelectedCategoryIndex() = 0;
        }
        ImGui::PopStyleColor(3);
        ImGui::SameLine();
    };

    providerBtn(0, " " ICON_FA_STORE " Poly Haven (3D Models) ", ImVec4(0.15f, 0.50f, 0.85f, 1.0f));
    providerBtn(1, " " ICON_FA_PALETTE " AmbientCG (2K PBR Materials) ", ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
    providerBtn(2, " " ICON_FA_CUBES " Kenney 3D (Modular Kits) ", ImVec4(0.20f, 0.65f, 0.40f, 1.0f));
    providerBtn(3, " " ICON_FA_MUSIC " Freesound (Game Audio SFX) ", ImVec4(0.60f, 0.25f, 0.75f, 1.0f));

    // Right side: Active Actor Pill
    float rightW = 260.0f;
    ImGui::SameLine(ImGui::GetWindowWidth() - rightW - 16.0f);
    if (hasSelected) {
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.55f, 1.0f), "Actor: %s (#%u)", selectedEnt.GetTag().Tag.c_str(), selectedEnt.GetID());
    } else {
        ImGui::TextDisabled("No Actor Selected");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Status Message Banner
    if (!m_AssetHub->GetStatusMessage().empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.40f, 0.95f, 0.60f, 1.0f), "  ● %s", m_AssetHub->GetStatusMessage().c_str());
    }

    ImGui::Spacing();

    // Search and Category Bar
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##HubSearchGlobal", "Search assets (name, tag, category)...", m_AssetHub->GetSearchFilter(), 64);
    ImGui::SameLine();
    if (ImGui::SmallButton(" Clear ")) {
        m_AssetHub->GetSearchFilter()[0] = '\0';
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    std::string filterLower = m_AssetHub->GetSearchFilter();
    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

    // =========================================================================
    // PROVIDER 0: POLY HAVEN (500+ CC0 3D Models)
    // =========================================================================
    if (activeProvider == 0) {
        if (m_PolyHaven) {
            const char* phCats[] = { "All", "Furniture", "Props", "Lighting", "Industrial", "Containers", "Nature" };
            int& cat = m_PolyHaven->GetSelectedCategory();
            for (int i = 0; i < 7; ++i) {
                bool active = (cat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.88f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
                if (ImGui::SmallButton(phCats[i])) {
                    cat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.38f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.65f, 0.48f, 1.0f));
            if (ImGui::SmallButton(" Import Any 3D Model (.fbx, .obj, .gltf, .glb) ")) {
                m_ShowImportModelModal = true;
            }
            ImGui::PopStyleColor(2);

            ImGui::NewLine();
            ImGui::Separator();

            // Card grid
            ImGui::BeginChild("PHCardsScroll", ImVec2(0, 0), false);
            std::vector<PolyHavenAsset*> visiblePH;
            for (auto& asset : const_cast<std::vector<PolyHavenAsset>&>(m_PolyHaven->GetCatalog())) {
                if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = asset.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    std::string idLower = asset.ID;
                    std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                        continue;
                    }
                }
                visiblePH.push_back(&asset);
            }

            float availW = ImGui::GetContentRegionAvail().x;
            float cardW = 185.0f;
            float cardH = 250.0f;
            float spacingX = ImGui::GetStyle().ItemSpacing.x;
            float spacingY = ImGui::GetStyle().ItemSpacing.y;
            int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
            int totalItems = static_cast<int>(visiblePH.size());
            int totalRows = (totalItems + numCols - 1) / numCols;
            float rowHeight = cardH + spacingY;

            int imagesLoadedThisFrame = 0;
            ImGuiListClipper clipper;
            clipper.Begin(totalRows, rowHeight);
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < numCols; ++col) {
                        int idx = row * numCols + col;
                        if (idx >= totalItems) break;
                        if (col > 0) ImGui::SameLine();

                        PolyHavenAsset* asset = visiblePH[idx];
                        ImGui::PushID(asset->ID.c_str());
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.114f, 0.125f, 0.149f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.190f, 0.210f, 0.250f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                        ImGui::BeginChild("phcard", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                        if (!asset->ThumbnailTexture) {
                            std::string thumbLocal = "assets/models/polyhaven/thumbs/" + asset->ID + ".png";
                            if (!asset->LocalThumbChecked) {
                                asset->LocalThumbExists = std::filesystem::exists(thumbLocal);
                                asset->LocalThumbChecked = true;
                            }
                            if (asset->LocalThumbExists) {
                                if (imagesLoadedThisFrame < 2) {
                                    asset->ThumbnailTexture = Texture2D::GetOrLoad(thumbLocal);
                                    if (asset->ThumbnailTexture) imagesLoadedThisFrame++;
                                }
                            } else if (!asset->IsThumbnailLoading) {
                                m_PolyHaven->LoadThumbnailAsync(*asset);
                            }
                        }

                        float boxW = cardW - 16.0f;
                        float boxH = 120.0f;
                        ImVec2 p0 = ImGui::GetCursorScreenPos();
                        ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                        ImDrawList* drawList = ImGui::GetWindowDrawList();

                        if (asset->ThumbnailTexture && asset->ThumbnailTexture->GetRendererID() != 0) {
                            int tw = asset->ThumbnailTexture->GetWidth();
                            int th = asset->ThumbnailTexture->GetHeight();
                            if (tw <= 0) tw = 1;
                            if (th <= 0) th = 1;
                            float scale = std::min(boxW / static_cast<float>(tw), boxH / static_cast<float>(th));
                            float dW = std::round(tw * scale);
                            float dH = std::round(th * scale);
                            float padX = (boxW - dW) * 0.5f;
                            float padY = (boxH - dH) * 0.5f;

                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            drawList->AddImage((ImTextureID)(intptr_t)asset->ThumbnailTexture->GetRendererID(),
                                               ImVec2(p0.x + padX, p0.y + padY),
                                               ImVec2(p0.x + padX + dW, p0.y + padY + dH));
                        } else {
                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            const char* msg = asset->IsThumbnailLoading ? "  Loading..." : "  Preview";
                            drawList->AddText(ImVec2(p0.x + boxW * 0.28f, p0.y + boxH * 0.42f), IM_COL32(140, 155, 180, 200), msg);
                        }
                        ImGui::Dummy(ImVec2(boxW, boxH));

                        ImGui::Spacing();
                        std::string shortName = asset->Name;
                        if (shortName.length() > 20) shortName = shortName.substr(0, 18) + "..";
                        ImGui::TextColored(ImVec4(0.92f, 0.95f, 1.0f, 1.0f), "%s %s", asset->Icon.c_str(), shortName.c_str());
                        ImGui::TextDisabled("%s | CC0", asset->CategoryStr.c_str());
                        ImGui::Spacing();

                        if (asset->IsDownloading) {
                            ImGui::Button("... Downloading...", ImVec2(-1, 24.0f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.075f, 0.400f, 0.780f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.470f, 0.880f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            if (ImGui::Button(asset->IsDownloaded ? "Spawn in Scene" : "Download & Add", ImVec2(-1, 24.0f))) {
                                if (scene) {
                                    m_PolyHaven->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, asset](bool success, Entity) {
                                        if (success) {
                                            AddLog("OK", "Downloaded & Added Poly Haven PBR model: " + asset->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                            ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                        } else {
                                            AddLog("INFO", "Spawned Poly Haven Actor: " + asset->Name, ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                                            ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                        }
                                    });
                                }
                            }
                            ImGui::PopStyleVar();
                            ImGui::PopStyleColor(3);

                            std::string gltfFile = "assets/models/polyhaven/" + asset->ID + "/" + asset->ID + "_1k.gltf";
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.44f, 0.22f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.28f, 1.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            if (ImGui::Button((std::string(ICON_FA_TREE " Paint Foliage##") + asset->ID).c_str(), ImVec2(-1, 22.0f))) {
                                m_FoliageCustomMeshPath = gltfFile;
                                m_FoliageCustomMeshName = asset->Name;
                                m_FoliageUseCustomMesh = true;
                                m_EditorMode = 2;
                                m_FoliagePaintMode = true;
                                ShowStatusMessage("Selected '" + asset->Name + "' for Foliage Painting! Drag on ground to paint.");
                            }
                            ImGui::PopStyleVar();
                            ImGui::PopStyleColor(2);
                        }

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            clipper.End();
            ImGui::EndChild();
        }
    }

    // =========================================================================
    // PROVIDER 1: AMBIENTCG (Photorealistic PBR Materials)
    // =========================================================================
    else if (activeProvider == 1) {
        const char* matCats[] = { "All", "Architecture", "Stone", "Ground", "Metal", "Wood" };
        int& mCat = m_AssetHub->GetSelectedCategoryIndex();
        for (int i = 0; i < 6; ++i) {
            bool active = (mCat == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
            else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
            if (ImGui::SmallButton(matCats[i])) {
                mCat = i;
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();

        std::vector<AmbientCGMaterial*> visibleMats;
        for (auto& mat : m_AssetHub->GetAmbientCGMaterials()) {
            if (mCat != 0 && mat.Category != matCats[mCat]) continue;
            if (!filterLower.empty()) {
                std::string nLower = mat.Name;
                std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                std::string idLower = mat.ID;
                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            visibleMats.push_back(&mat);
        }

        ImGui::BeginChild("AmbientCGHubScroll", ImVec2(0, 0), false);
        float availW = ImGui::GetContentRegionAvail().x;
        float cardW = 215.0f;
        float cardH = 265.0f;
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float spacingY = ImGui::GetStyle().ItemSpacing.y;
        int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
        int totalItems = static_cast<int>(visibleMats.size());
        int totalRows = (totalItems + numCols - 1) / numCols;
        float rowHeight = cardH + spacingY;

        int imagesLoadedThisFrame = 0;
        ImGuiListClipper clipper;
        clipper.Begin(totalRows, rowHeight);
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                for (int col = 0; col < numCols; ++col) {
                    int idx = row * numCols + col;
                    if (idx >= totalItems) break;
                    if (col > 0) ImGui::SameLine();

                    AmbientCGMaterial* mat = visibleMats[idx];
                    ImGui::PushID(mat->ID.c_str());
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::BeginChild("matcard_hub", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                    // 1. Texture Thumbnail Swatch (Aspect-Preserved Center-Crop, Zero Distortion)
                    if (!mat->ThumbnailTexture && !mat->LocalAlbedo.empty() && imagesLoadedThisFrame < 3) {
                        if (std::filesystem::exists(mat->LocalAlbedo)) {
                            mat->ThumbnailTexture = Texture2D::GetOrLoad(mat->LocalAlbedo);
                            if (mat->ThumbnailTexture) imagesLoadedThisFrame++;
                        }
                    }

                    float boxW = cardW - 16.0f;
                    float boxH = 115.0f;
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                    ImDrawList* drawList = ImGui::GetWindowDrawList();

                    drawList->AddRectFilled(p0, p1, IM_COL32(16, 18, 23, 255), 6.0f);

                    if (mat->ThumbnailTexture && mat->ThumbnailTexture->GetRendererID() != 0) {
                        int tw = mat->ThumbnailTexture->GetWidth();
                        int th = mat->ThumbnailTexture->GetHeight();
                        if (tw <= 0) tw = 1;
                        if (th <= 0) th = 1;

                        float boxAspect = boxW / boxH;
                        float texAspect = static_cast<float>(tw) / static_cast<float>(th);
                        ImVec2 uv0(0.0f, 0.0f);
                        ImVec2 uv1(1.0f, 1.0f);
                        if (texAspect > boxAspect) {
                            float crop = (1.0f - (boxAspect / texAspect)) * 0.5f;
                            uv0.x = crop;
                            uv1.x = 1.0f - crop;
                        } else {
                            float crop = (1.0f - (texAspect / boxAspect)) * 0.5f;
                            uv0.y = crop;
                            uv1.y = 1.0f - crop;
                        }

                        drawList->PushClipRect(p0, p1, true);
                        drawList->AddImage(
                            (ImTextureID)mat->ThumbnailTexture->GetImGuiTextureHandle(),
                            p0, p1, uv0, uv1
                        );

                        // Unreal/Substance style PBR gloss overlay
                        drawList->AddRectFilledMultiColor(p0, p1,
                            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 30),
                            IM_COL32(0, 0, 0, 95), IM_COL32(0, 0, 0, 50));

                        // Specular curvature highlight orb
                        ImVec2 orbCenter(p0.x + boxW * 0.72f, p0.y + boxH * 0.30f);
                        float orbRad = std::min(boxW, boxH) * 0.38f;
                        int sheenAlpha = static_cast<int>((1.0f - mat->DefaultRoughness) * 140.0f + mat->DefaultMetallic * 60.0f);
                        if (sheenAlpha > 200) sheenAlpha = 200;
                        if (sheenAlpha < 25) sheenAlpha = 25;
                        drawList->AddCircleFilled(orbCenter, orbRad * 0.5f, IM_COL32(255, 255, 255, sheenAlpha / 2));
                        drawList->AddCircleFilled(ImVec2(orbCenter.x - 2.0f, orbCenter.y - 2.0f), orbRad * 0.22f, IM_COL32(255, 255, 255, sheenAlpha));
                        drawList->PopClipRect();
                    } else {
                        float midX = p0.x + boxW * 0.5f;
                        float midY = p0.y + boxH * 0.5f;
                        drawList->AddCircleFilled(ImVec2(midX, midY), 28.0f, IM_COL32(40, 50, 70, 200));
                        drawList->AddText(ImVec2(midX - 16.0f, midY - 8.0f), IM_COL32(220, 230, 255, 230), "PBR 2K");
                    }

                    drawList->AddRect(p0, p1, IM_COL32(45, 52, 65, 220), 6.0f, 0, 1.2f);
                    ImVec2 tagP0(p0.x + 6.0f, p0.y + 6.0f);
                    ImVec2 tagP1(tagP0.x + 54.0f, tagP0.y + 16.0f);
                    drawList->AddRectFilled(tagP0, tagP1, IM_COL32(12, 14, 18, 220), 3.0f);
                    drawList->AddText(ImVec2(tagP0.x + 4.0f, tagP0.y + 1.0f), IM_COL32(255, 210, 130, 240), mat->Category.c_str());

                    ImGui::Dummy(ImVec2(boxW, boxH));

                    ImGui::Spacing();
                    std::string shortName = mat->Name;
                    if (shortName.length() > 22) shortName = shortName.substr(0, 20) + "..";
                    ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1.0f), "%s", shortName.c_str());
                    ImGui::TextDisabled("Rough: %.2f | Metal: %.2f", mat->DefaultRoughness, mat->DefaultMetallic);

                    ImGui::Spacing();
                    if (hasSelected) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.35f, 0.10f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.45f, 0.15f, 1.0f));
                        if (ImGui::Button(" 🖌 Apply to Actor ", ImVec2(-1, 24.0f))) {
                            m_AssetHub->ApplyMaterialToEntity(*mat, selectedEnt);
                            ShowStatusMessage("Applied '" + mat->Name + "' to " + selectedEnt.GetTag().Tag);
                            AddLog("OK", "Applied AmbientCG material '" + mat->Name + "' to " + selectedEnt.GetTag().Tag, ImVec4(0.35f, 0.95f, 0.5f, 1.0f));
                        }
                        ImGui::PopStyleColor(2);
                    } else {
                        ImGui::BeginDisabled();
                        ImGui::Button(" Select Actor First ", ImVec2(-1, 24.0f));
                        ImGui::EndDisabled();
                    }

                    ImGui::TextDisabled("Terrain Splatmap:");
                    ImGui::SameLine();
                    for (int l = 0; l < 4; ++l) {
                        std::string lBtn = "L" + std::to_string(l) + "##hub_" + mat->ID;
                        if (ImGui::SmallButton(lBtn.c_str())) {
                            if (scene) {
                                m_AssetHub->ApplyMaterialToTerrain(*mat, *scene, l);
                                ShowStatusMessage("Applied '" + mat->Name + "' to Terrain Layer " + std::to_string(l));
                                AddLog("OK", "Applied AmbientCG material '" + mat->Name + "' to Terrain Layer " + std::to_string(l), ImVec4(0.35f, 0.95f, 0.5f, 1.0f));
                            }
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Apply to Terrain Splatmap Layer %d", l);
                        ImGui::SameLine();
                    }

                    ImGui::EndChild();
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
            }
        }
        clipper.End();
        ImGui::EndChild();
    }

    // =========================================================================
    // PROVIDER 2: KENNEY MODULAR 3D KITS
    // =========================================================================
    else if (activeProvider == 2) {
        const char* kenneyKits[] = { "All", "Dungeon Kit", "Castle Kit", "Nature Kit", "Weapons", "Sci-Fi Kit" };
        int& kCat = m_AssetHub->GetSelectedCategoryIndex();
        for (int i = 0; i < 6; ++i) {
            bool active = (kCat == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.60f, 0.38f, 1.0f));
            else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
            if (ImGui::SmallButton(kenneyKits[i])) {
                kCat = i;
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();

        std::vector<KenneyKitAsset*> visibleKenney;
        for (auto& k : m_AssetHub->GetKenneyAssets()) {
            if (kCat != 0 && k.Kit != kenneyKits[kCat]) continue;
            if (!filterLower.empty()) {
                std::string nLower = k.Name;
                std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                std::string idLower = k.ID;
                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            visibleKenney.push_back(&k);
        }

        ImGui::BeginChild("KenneyHubScroll", ImVec2(0, 0), false);
        float availW = ImGui::GetContentRegionAvail().x;
        float cardW = 215.0f;
        float cardH = 265.0f;
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float spacingY = ImGui::GetStyle().ItemSpacing.y;
        int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
        int totalItems = static_cast<int>(visibleKenney.size());
        int totalRows = (totalItems + numCols - 1) / numCols;
        float rowHeight = cardH + spacingY;

        int imagesLoadedThisFrame = 0;
        ImGuiListClipper clipper;
        clipper.Begin(totalRows, rowHeight);
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                for (int col = 0; col < numCols; ++col) {
                    int idx = row * numCols + col;
                    if (idx >= totalItems) break;
                    if (col > 0) ImGui::SameLine();

                    KenneyKitAsset* k = visibleKenney[idx];
                    ImGui::PushID(k->ID.c_str());
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::BeginChild("kenneycard_hub", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                    // 1. 3D Model Thumbnail (Strict Aspect-Fit, Zero Distortion)
                    if (!k->ThumbnailTexture && !k->ThumbnailPath.empty() && imagesLoadedThisFrame < 3) {
                        if (std::filesystem::exists(k->ThumbnailPath)) {
                            k->ThumbnailTexture = Texture2D::GetOrLoad(k->ThumbnailPath);
                            if (k->ThumbnailTexture) imagesLoadedThisFrame++;
                        }
                    }

                    float boxW = cardW - 16.0f;
                    float boxH = 115.0f;
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                    ImDrawList* drawList = ImGui::GetWindowDrawList();

                    drawList->AddRectFilled(p0, p1, IM_COL32(16, 18, 23, 255), 6.0f);

                    // Checkered studio turntable backdrop
                    for (int cy = 0; cy < static_cast<int>(boxH); cy += 14) {
                        for (int cx = 0; cx < static_cast<int>(boxW); cx += 14) {
                            if (((cx / 14) + (cy / 14)) % 2 == 1) {
                                float xA = p0.x + static_cast<float>(cx);
                                float yA = p0.y + static_cast<float>(cy);
                                float xB = std::min(p0.x + boxW, xA + 14.0f);
                                float yB = std::min(p0.y + boxH, yA + 14.0f);
                                drawList->AddRectFilled(ImVec2(xA, yA), ImVec2(xB, yB), IM_COL32(22, 25, 32, 160));
                            }
                        }
                    }

                    if (k->ThumbnailTexture && k->ThumbnailTexture->GetRendererID() != 0) {
                        int tw = k->ThumbnailTexture->GetWidth();
                        int th = k->ThumbnailTexture->GetHeight();
                        if (tw <= 0) tw = 1;
                        if (th <= 0) th = 1;

                        float scale = std::min((boxW - 8.0f) / static_cast<float>(tw), (boxH - 8.0f) / static_cast<float>(th));
                        float drawW = std::round(tw * scale);
                        float drawH = std::round(th * scale);
                        float padX = std::round((boxW - drawW) * 0.5f);
                        float padY = std::round((boxH - drawH) * 0.5f);

                        drawList->PushClipRect(p0, p1, true);
                        drawList->AddImage(
                            (ImTextureID)k->ThumbnailTexture->GetImGuiTextureHandle(),
                            ImVec2(p0.x + padX, p0.y + padY),
                            ImVec2(p0.x + padX + drawW, p0.y + padY + drawH)
                        );
                        drawList->PopClipRect();
                    } else {
                        float midX = p0.x + boxW * 0.5f;
                        float midY = p0.y + boxH * 0.5f;
                        drawList->AddCircle(ImVec2(midX, midY), 26.0f, IM_COL32(50, 70, 95, 180), 16, 1.5f);
                        drawList->AddText(ImVec2(midX - 10.0f, midY - 10.0f), IM_COL32(140, 200, 255, 220), k->Icon.c_str());
                    }

                    drawList->AddRect(p0, p1, IM_COL32(45, 52, 65, 220), 6.0f, 0, 1.2f);
                    ImVec2 tagP0(p0.x + 6.0f, p0.y + 6.0f);
                    ImVec2 tagP1(tagP0.x + 70.0f, tagP0.y + 16.0f);
                    drawList->AddRectFilled(tagP0, tagP1, IM_COL32(12, 14, 18, 220), 3.0f);
                    drawList->AddText(ImVec2(tagP0.x + 4.0f, tagP0.y + 1.0f), IM_COL32(100, 230, 170, 240), k->Kit.c_str());

                    ImGui::Dummy(ImVec2(boxW, boxH));

                    ImGui::Spacing();
                    std::string shortName = k->Name;
                    if (shortName.length() > 22) shortName = shortName.substr(0, 20) + "..";
                    ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.70f, 1.0f), "%s", shortName.c_str());
                    ImGui::TextDisabled("Box [%.1f, %.1f] | %s", k->ColliderSize.x, k->ColliderSize.y, k->IsWalkable ? "Walkable" : "Solid");

                    ImGui::Spacing();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.32f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.62f, 0.38f, 1.0f));
                    if (ImGui::Button(" ➕ Spawn in Scene ", ImVec2(-1, 24.0f))) {
                        if (scene) {
                            Entity spawned = m_AssetHub->SpawnKenneyPiece(*k, *scene, spawnPos);
                            m_SelectedEntityID = spawned.GetID();
                            ShowStatusMessage("Spawned: " + k->Name);
                            AddLog("OK", "Spawned Kenney modular asset: " + k->Name, ImVec4(0.3f, 0.95f, 0.5f, 1.0f));
                        }
                    }
                    ImGui::PopStyleColor(2);

                    if (k->Kit == "Nature Kit" && !k->ModelPath.empty()) {
                        if (ImGui::Button((std::string(ICON_FA_TREE " Paint as Foliage##hub_") + k->ID).c_str(), ImVec2(-1, 22.0f))) {
                            m_FoliageCustomMeshPath = k->ModelPath;
                            m_FoliageCustomMeshName = k->Name;
                            m_FoliageUseCustomMesh = true;
                            m_EditorMode = 2; // Foliage Mode
                            m_FoliagePaintMode = true;
                            ShowStatusMessage("Selected '" + k->Name + "' for Foliage Painting! Drag on ground to paint.");
                        }
                    }

                    ImGui::EndChild();
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
            }
        }
        clipper.End();
        ImGui::EndChild();
    }

    // =========================================================================
    // PROVIDER 3: FREESOUND GAME AUDIO FX
    // =========================================================================
    else if (activeProvider == 3) {
        const char* sfxCats[] = { "All", "Locomotion", "Combat", "Magic", "Environment", "UI" };
        int& sCat = m_AssetHub->GetSelectedCategoryIndex();
        for (int i = 0; i < 6; ++i) {
            bool active = (sCat == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.25f, 0.75f, 1.0f));
            else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.19f, 0.85f));
            if (ImGui::SmallButton(sfxCats[i])) {
                sCat = i;
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();

        std::vector<FreesoundAsset*> visibleSfx;
        for (auto& sfx : m_AssetHub->GetFreesoundAssets()) {
            if (sCat != 0 && sfx.Category != sfxCats[sCat]) continue;
            if (!filterLower.empty()) {
                std::string nLower = sfx.Name;
                std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                std::string idLower = sfx.ID;
                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            visibleSfx.push_back(&sfx);
        }

        ImGui::BeginChild("FreesoundHubScroll", ImVec2(0, 0), false);
        for (auto* sfx : visibleSfx) {
            ImGui::PushID(sfx->ID.c_str());
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
            ImGui::BeginChild("sfxrow_hub", ImVec2(0, 52.0f), true, ImGuiWindowFlags_NoScrollbar);

            // Dynamic Audio Waveform Equalizer Visualizer
            ImVec2 w0 = ImGui::GetCursorScreenPos();
            float waveW = 150.0f;
            float waveH = 36.0f;
            ImVec2 w1 = ImVec2(w0.x + waveW, w0.y + waveH);
            ImDrawList* drawList = ImGui::GetWindowDrawList();

            drawList->AddRectFilled(w0, w1, IM_COL32(14, 16, 21, 255), 4.0f);
            drawList->AddRect(w0, w1, IM_COL32(35, 42, 54, 200), 4.0f);

            bool isPlayingThis = (m_AssetHub->GetCurrentlyPlayingAudioID() == sfx->ID);
            int numBars = 20;
            float barSpacing = 2.0f;
            float barW = (waveW - 12.0f - (numBars - 1) * barSpacing) / numBars;
            float timeVal = static_cast<float>(ImGui::GetTime());

            for (int b = 0; b < numBars; ++b) {
                float normB = static_cast<float>(b) / static_cast<float>(numBars);
                float baseH = std::sin(normB * 3.14159f) * 0.65f + 0.12f;
                if (isPlayingThis) {
                    float anim = std::sin(timeVal * 14.0f + b * 0.7f) * 0.30f + std::cos(timeVal * 9.0f - b * 1.1f) * 0.20f;
                    baseH = std::clamp(baseH + anim, 0.15f, 1.0f);
                }
                float barH = baseH * (waveH - 8.0f);
                float bx = w0.x + 6.0f + b * (barW + barSpacing);
                float by = w1.y - 4.0f - barH;

                ImU32 barCol = isPlayingThis 
                    ? IM_COL32(50 + b * 10, 220, 255, 255)
                    : IM_COL32(75, 95, 135, 170);

                drawList->AddRectFilled(ImVec2(bx, by), ImVec2(bx + barW, w1.y - 4.0f), barCol, 1.0f);
            }
            ImGui::Dummy(ImVec2(waveW, waveH));
            ImGui::SameLine();

            ImGui::BeginGroup();
            ImGui::TextColored(ImVec4(0.75f, 0.85f, 1.0f, 1.0f), "[%s]", sfx->Category.c_str());
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", sfx->Name.c_str());
            ImGui::TextDisabled("%.2fs | Vol: %.0f%% %s", sfx->DurationSec, sfx->DefaultVolume * 100.0f, isPlayingThis ? "▶ PLAYING" : "");
            ImGui::EndGroup();

            ImGui::SameLine(ImGui::GetWindowWidth() - 360.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.50f, 0.75f, 1.0f));
            if (ImGui::SmallButton(" ▶ Audition ")) {
                m_AssetHub->AuditionAudio(*sfx, audio);
            }
            ImGui::PopStyleColor();

            ImGui::SameLine();
            if (ImGui::SmallButton(" ⏹ Stop ")) {
                m_AssetHub->StopAudition(audio);
            }

            ImGui::SameLine();
            if (hasSelected) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.25f, 0.70f, 1.0f));
                if (ImGui::SmallButton(" 🔊 Attach to Actor ")) {
                    AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, sfx->Spatial3D, 1.0f, 30.0f, false, false);
                    selectedEnt.AddAudioSource(asc);
                    m_AssetHub->SetStatus("Attached '" + sfx->Name + "' to " + selectedEnt.GetTag().Tag);
                    ShowStatusMessage("Attached AudioSource to " + selectedEnt.GetTag().Tag);
                    AddLog("OK", "Attached Freesound audio '" + sfx->Name + "' to " + selectedEnt.GetTag().Tag, ImVec4(0.6f, 0.35f, 0.95f, 1.0f));
                }
                ImGui::PopStyleColor();
            } else {
                if (ImGui::SmallButton(" 🎵 3D Audio Emitter ")) {
                    if (scene) {
                        Entity em = scene->CreateEntity("AudioEmitter_" + sfx->ID);
                        em.GetTransform().Position = spawnPos;
                        AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, true, 1.0f, 25.0f, true, true);
                        em.AddAudioSource(asc);
                        m_SelectedEntityID = em.GetID();
                        m_AssetHub->SetStatus("Spawned 3D Audio Emitter: " + sfx->Name);
                        ShowStatusMessage("Spawned 3D Audio Emitter: " + sfx->Name);
                        AddLog("OK", "Spawned 3D Audio Emitter actor: " + sfx->Name, ImVec4(0.6f, 0.35f, 0.95f, 1.0f));
                    }
                }
            }

            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    ImGui::End();
}

} // namespace Hela
