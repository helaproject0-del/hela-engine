#include "EditorHelpers.h"
#include "../Core/Log.h"
#include "../Gameplay/GameplayManager.h"

namespace Hela {

void EditorLayer::ApplyStudioTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    // -------------------------------------------------------------------------
    // HELA STUDIO // NEXUS FUTURISTIC SURFACE
    // Deep-space navy glass panels, holographic cyan (#38BDF8 - the same neon the
    // HELA project hub already uses), soft violet counter-glow, hairline chrome
    // and generously rounded tactile geometry.
    // -------------------------------------------------------------------------
    const ImVec4 c_WindowBg        = ImVec4(0.039f, 0.059f, 0.094f, 1.00f); // #0A0F18 Void panel
    const ImVec4 c_ChildBg         = ImVec4(0.063f, 0.090f, 0.141f, 1.00f); // #101724 Glass card
    const ImVec4 c_PopupBg         = ImVec4(0.055f, 0.082f, 0.133f, 0.98f); // #0E1522 Floating hologram
    const ImVec4 c_HeaderBg        = ImVec4(0.024f, 0.035f, 0.063f, 1.00f); // #060910 Command bar
    const ImVec4 c_InputBg         = ImVec4(0.020f, 0.031f, 0.063f, 1.00f); // #050810 Inset field
    const ImVec4 c_InputHovered    = ImVec4(0.047f, 0.078f, 0.125f, 1.00f);
    const ImVec4 c_InputActive     = ImVec4(0.071f, 0.118f, 0.188f, 1.00f);

    // Holographic Cyan plasma accent (matches the HELA project hub glow)
    const ImVec4 c_Accent          = ImVec4(0.220f, 0.741f, 0.973f, 1.00f); // #38BDF8
    const ImVec4 c_AccentHovered   = ImVec4(0.490f, 0.827f, 0.988f, 1.00f); // #7DD3FC
    const ImVec4 c_AccentActive    = ImVec4(0.055f, 0.647f, 0.914f, 1.00f); // #0EA5E9
    const ImVec4 c_AccentMuted     = ImVec4(0.220f, 0.741f, 0.973f, 0.24f);
    const ImVec4 c_Secondary       = ImVec4(0.655f, 0.545f, 0.980f, 1.00f); // #A78BFA Violet counter-glow

    const ImVec4 c_TextPrimary     = ImVec4(0.902f, 0.933f, 0.973f, 1.00f); // #E6EEF8
    const ImVec4 c_TextDisabled    = ImVec4(0.447f, 0.533f, 0.651f, 1.00f); // #7288A6 Legible secondary
    const ImVec4 c_BorderSubtle    = ImVec4(0.110f, 0.153f, 0.224f, 1.00f); // #1C2739 Hairline
    const ImVec4 c_ButtonBg        = ImVec4(0.086f, 0.125f, 0.180f, 1.00f); // #16202E Graphite button
    const ImVec4 c_ButtonHovered   = ImVec4(0.122f, 0.180f, 0.271f, 1.00f); // #1F2E45

    colors[ImGuiCol_Text]                  = c_TextPrimary;
    colors[ImGuiCol_TextDisabled]          = c_TextDisabled;
    colors[ImGuiCol_WindowBg]              = c_WindowBg;
    colors[ImGuiCol_ChildBg]               = c_ChildBg;
    colors[ImGuiCol_PopupBg]               = c_PopupBg;
    colors[ImGuiCol_Border]                = c_BorderSubtle;
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    // Frames & Text Inputs (inset wells that light up cyan on focus)
    colors[ImGuiCol_FrameBg]               = c_InputBg;
    colors[ImGuiCol_FrameBgHovered]        = c_InputHovered;
    colors[ImGuiCol_FrameBgActive]         = c_InputActive;

    // Title & Header Bars
    colors[ImGuiCol_TitleBg]               = c_HeaderBg;
    colors[ImGuiCol_TitleBgActive]         = c_HeaderBg;
    colors[ImGuiCol_TitleBgCollapsed]      = c_HeaderBg;
    colors[ImGuiCol_MenuBarBg]             = c_HeaderBg;

    // Scrollbar (slim translucent rail, cyan only while dragging)
    colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.180f, 0.239f, 0.322f, 0.80f);
    colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.263f, 0.353f, 0.467f, 0.95f);
    colors[ImGuiCol_ScrollbarGrabActive]   = c_Accent;

    // CheckMarks & Sliders
    colors[ImGuiCol_CheckMark]             = c_AccentHovered;
    colors[ImGuiCol_SliderGrab]            = c_Accent;
    colors[ImGuiCol_SliderGrabActive]      = c_AccentHovered;

    // Buttons (flat graphite; plasma accent reserved for the selected state)
    colors[ImGuiCol_Button]                = c_ButtonBg;
    colors[ImGuiCol_ButtonHovered]         = c_ButtonHovered;
    colors[ImGuiCol_ButtonActive]          = c_AccentActive;

    // Headers & Tree Selectables
    colors[ImGuiCol_Header]                = ImVec4(0.098f, 0.145f, 0.204f, 0.85f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.141f, 0.204f, 0.278f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = c_AccentMuted;

    // Separators (hairlines that glow cyan on interaction)
    colors[ImGuiCol_Separator]             = c_BorderSubtle;
    colors[ImGuiCol_SeparatorHovered]      = c_AccentHovered;
    colors[ImGuiCol_SeparatorActive]       = c_Accent;

    // Tabs (inactive sinks into the command bar, active lifts into a glass card)
    colors[ImGuiCol_Tab]                   = ImVec4(0.031f, 0.047f, 0.078f, 1.00f);
    colors[ImGuiCol_TabHovered]            = ImVec4(0.094f, 0.145f, 0.220f, 1.00f);
    colors[ImGuiCol_TabActive]             = ImVec4(0.071f, 0.106f, 0.165f, 1.00f);
    colors[ImGuiCol_TabUnfocused]          = ImVec4(0.024f, 0.035f, 0.059f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive]    = ImVec4(0.051f, 0.078f, 0.125f, 1.00f);

    // Navigation & Tables
    colors[ImGuiCol_NavHighlight]          = c_Accent;
    colors[ImGuiCol_TableHeaderBg]         = ImVec4(0.055f, 0.086f, 0.133f, 1.00f);
    colors[ImGuiCol_TableBorderStrong]     = c_BorderSubtle;
    colors[ImGuiCol_TableBorderLight]      = ImVec4(0.086f, 0.118f, 0.169f, 0.60f);
    colors[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt]         = ImVec4(0.220f, 0.741f, 0.973f, 0.030f);

    // Selection, Plots, Drag & Drop and Modal Dimming
    colors[ImGuiCol_TextSelectedBg]        = ImVec4(0.220f, 0.741f, 0.973f, 0.40f);
    colors[ImGuiCol_PlotLines]             = c_Accent;
    colors[ImGuiCol_PlotLinesHovered]      = c_AccentHovered;
    colors[ImGuiCol_PlotHistogram]         = c_Secondary;
    colors[ImGuiCol_PlotHistogramHovered]  = ImVec4(0.760f, 0.678f, 1.000f, 1.00f);
    colors[ImGuiCol_DragDropTarget]        = c_AccentHovered;
    colors[ImGuiCol_NavWindowingHighlight] = c_AccentHovered;
    colors[ImGuiCol_NavWindowingDimBg]     = ImVec4(0.01f, 0.02f, 0.04f, 0.60f);
    colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.01f, 0.02f, 0.04f, 0.70f);

    // -------------------------------------------------------------------------
    // GEOMETRY: NEXUS ROUNDED GLASS SHELL
    // -------------------------------------------------------------------------
    style.WindowRounding    = 0.0f;   // Docked panels sit flush against the window edges
    style.ChildRounding     = 9.0f;   // Holographic glass cards
    style.FrameRounding     = 6.0f;   // Buttons / inputs
    style.PopupRounding     = 9.0f;
    style.ScrollbarRounding = 9.0f;
    style.GrabRounding      = 6.0f;
    style.TabRounding       = 6.0f;

    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.FrameBorderSize   = 1.0f;   // Crisp 1px hairline around controls
    style.PopupBorderSize   = 1.0f;
    style.TabBorderSize     = 0.0f;

    style.WindowPadding     = ImVec2(10.0f, 8.0f);
    style.FramePadding      = ImVec2(8.0f, 5.0f);
    style.CellPadding       = ImVec2(7.0f, 5.0f);
    style.ItemSpacing       = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    style.IndentSpacing     = 18.0f;
    style.ScrollbarSize     = 12.0f;
    style.GrabMinSize       = 11.0f;
    style.WindowTitleAlign  = ImVec2(0.0f, 0.5f);
    style.ButtonTextAlign   = ImVec2(0.5f, 0.5f);
    style.SelectableTextAlign = ImVec2(0.0f, 0.5f);
    style.AntiAliasedLines  = true;
    style.AntiAliasedFill   = true;
}

void EditorLayer::ToggleFullscreen() {
    if (!m_Window) return;
    GLFWmonitor* currentMonitor = glfwGetWindowMonitor(m_Window);
    if (currentMonitor != nullptr) {
        // Exit Fullscreen -> Return to Windowed Mode
        int targetW = m_SavedWindowW > 200 ? m_SavedWindowW : 1280;
        int targetH = m_SavedWindowH > 200 ? m_SavedWindowH : 720;
        int targetX = m_SavedWindowX >= 0 ? m_SavedWindowX : 50;
        int targetY = m_SavedWindowY >= 0 ? m_SavedWindowY : 50;
        glfwSetWindowMonitor(m_Window, nullptr, targetX, targetY, targetW, targetH, 0);
        if (m_SavedWindowMaximized) {
            glfwMaximizeWindow(m_Window);
        }
        ShowStatusMessage("Restored Windowed Mode (F11)");
        AddLog("INFO", "Windowed mode restored (F11)", ImVec4(0.4f, 0.8f, 1.0f, 1.0f));
    } else {
        // Enter Fullscreen
        m_SavedWindowMaximized = (glfwGetWindowAttrib(m_Window, GLFW_MAXIMIZED) == GLFW_TRUE);
        glfwGetWindowPos(m_Window, &m_SavedWindowX, &m_SavedWindowY);
        glfwGetWindowSize(m_Window, &m_SavedWindowW, &m_SavedWindowH);

        // Find active monitor containing center of the window
        int wx = m_SavedWindowX + m_SavedWindowW / 2;
        int wy = m_SavedWindowY + m_SavedWindowH / 2;

        int monitorCount = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
        GLFWmonitor* targetMonitor = glfwGetPrimaryMonitor();

        if (monitors && monitorCount > 0) {
            for (int i = 0; i < monitorCount; ++i) {
                int mx = 0, my = 0;
                glfwGetMonitorPos(monitors[i], &mx, &my);
                const GLFWvidmode* vmode = glfwGetVideoMode(monitors[i]);
                if (vmode) {
                    if (wx >= mx && wx < mx + vmode->width &&
                        wy >= my && wy < my + vmode->height) {
                        targetMonitor = monitors[i];
                        break;
                    }
                }
            }
        }

        if (targetMonitor) {
            const GLFWvidmode* mode = glfwGetVideoMode(targetMonitor);
            if (mode) {
                glfwSetWindowMonitor(m_Window, targetMonitor, 0, 0, mode->width, mode->height, mode->refreshRate);
                ShowStatusMessage("Fullscreen Mode Active (F11 to Exit)");
                AddLog("INFO", "Switched to Fullscreen Mode (F11)", ImVec4(0.3f, 0.95f, 0.5f, 1.0f));
            }
        }
    }
}

bool EditorLayer::IsFullscreen() const noexcept {
    return m_Window && glfwGetWindowMonitor(m_Window) != nullptr;
}

bool EditorLayer::Initialize(GLFWwindow* window) {
    m_Window = window;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    {
        std::ifstream recent(GetReadableDataPath("assets/projects/recent_projects.txt"));
        std::string path;
        while (std::getline(recent, path)) {
            if (!path.empty() && std::filesystem::exists(path)) m_RecentProjectPaths.push_back(path);
        }
    }

    LoadEngineSettings("hela_settings.ini");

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

    const char* regularPath = "assets/fonts/Roboto-Regular.ttf";
    if (!std::filesystem::exists(regularPath)) {
        regularPath = "assets/fonts/segoeui.ttf";
    }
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

    // Merge Sinhala Unicode Glyphs (U+0D80..U+0DFF), ZWNJ (U+200C), ZWJ (U+200D) via Google Noto Sans Sinhala (OFL)
    static const ImWchar sinhala_ranges[] = {
        0x0D80, 0x0DFF, // Sinhala Unicode block
        0x200C, 0x200D, // ZWNJ, ZWJ
        0x25CC, 0x25CC, // Dotted circle
        0
    };
    ImFontConfig sinhalaConfig;
    sinhalaConfig.MergeMode = true;
    sinhalaConfig.OversampleH = 2;
    sinhalaConfig.OversampleV = 2;

    const char* sinhalaFontPath = "assets/fonts/NotoSansSinhala-Regular.ttf";
    const char* sinhalaBoldPath = "assets/fonts/NotoSansSinhala-Bold.ttf";
    if (!std::filesystem::exists(sinhalaFontPath)) {
        sinhalaFontPath = "C:\\Windows\\Fonts\\Nirmala.ttc";
        sinhalaBoldPath = "C:\\Windows\\Fonts\\Nirmala.ttc";
    }
    if (std::filesystem::exists(sinhalaFontPath)) {
        io.Fonts->AddFontFromFileTTF(sinhalaFontPath, 15.0f, &sinhalaConfig, sinhala_ranges);
    }

    const char* boldPath = "assets/fonts/Roboto-Bold.ttf";
    if (!std::filesystem::exists(boldPath)) {
        boldPath = "assets/fonts/segoeuib.ttf";
    }
    if (!std::filesystem::exists(boldPath)) {
        boldPath = "C:\\Windows\\Fonts\\segoeuib.ttf";
    }
    if (std::filesystem::exists(boldPath)) {
        m_FontBold = io.Fonts->AddFontFromFileTTF(boldPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        }
        if (std::filesystem::exists(sinhalaBoldPath)) {
            io.Fonts->AddFontFromFileTTF(sinhalaBoldPath, 15.0f, &sinhalaConfig, sinhala_ranges);
        }
        m_FontHeader = io.Fonts->AddFontFromFileTTF(boldPath, 17.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 15.5f, &faConfig, fa_ranges);
        }
        if (std::filesystem::exists(sinhalaBoldPath)) {
            io.Fonts->AddFontFromFileTTF(sinhalaBoldPath, 17.5f, &sinhalaConfig, sinhala_ranges);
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
    m_SplashCoverTexture = Texture2D::GetOrLoad("assets/branding/hela_engine_v040_cover.jpg");

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        std::cerr << "[HELA ERROR] Failed to initialize ImGui GLFW backend!" << std::endl;
        return false;
    }

    const auto activeApi = Hela::RHI::RHIManager::Get().GetActiveAPI();
    if (activeApi == Hela::RHI::GraphicsAPI::DirectX12 || activeApi == Hela::RHI::GraphicsAPI::Vulkan) {
        auto* rhiDev = Hela::RHI::RHIManager::Get().GetDevice();
        if (!rhiDev || !rhiDev->InitImGuiBackend()) {
            std::cerr << "[HELA ERROR] Failed to initialize ImGui RHI backend!" << std::endl;
            return false;
        }
        m_UsingDX12ImGuiBackend = true;
        std::cout << "[EditorLayer] ImGui RHI (" << Hela::RHI::GraphicsAPIToString(activeApi) << ") native backend initialized successfully!" << std::endl;
    } else {
        if (!ImGui_ImplOpenGL3_Init("#version 330")) {
            std::cerr << "[HELA ERROR] Failed to initialize ImGui OpenGL3 backend!" << std::endl;
            return false;
        }
        m_UsingDX12ImGuiBackend = false;
    }

    // Populate initial engine boot log entries
    AddLog("OK", "HELA Studio Workspace loaded (docked professional layout).", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
    AddLog("OK", "Segoe UI High-DPI Typography Engine active with subpixel anti-aliasing.", ImVec4(0.2f, 0.75f, 1.0f, 1.0f));
    AddLog("OK", "Linear Memory Arena allocated: 16.0 MB with 64-byte SIMD cache alignment.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
    AddLog("INFO", "Renderer, physics and character animation load after a project is selected.", ImVec4(0.3f, 0.78f, 1.0f, 1.0f));
    AddLog("INFO", "No level opened. Choose First Person, Third Person, or Blank in Project Manager.", ImVec4(0.3f, 0.78f, 1.0f, 1.0f));
    AddLog("INFO", "Ready. Hold RMB or hover Viewport to Fly (WASD); Press [> PLAY] or Alt+P to test gameplay.", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));

    // Initialize Poly Haven, Sketchfab, Fab, Objaverse & 3DGS Reality Hub Asset Bridges
    m_PolyHaven = std::make_unique<PolyHavenBridge>();
    m_PolyHaven->Initialize();
    AddLog("OK", "Poly Haven 3D Asset Bridge active (CC0 Models).", ImVec4(0.2f, 0.85f, 1.0f, 1.0f));

    m_Sketchfab = std::make_unique<SketchfabBridge>();
    m_Sketchfab->Initialize();
    AddLog("OK", "Sketchfab 3D Asset Bridge active (Free CC Models & Live Search).", ImVec4(0.1f, 0.65f, 0.95f, 1.0f));

    m_Fab = std::make_unique<FabBridge>();
    m_Fab->Initialize();
    AddLog("OK", "Epic Games Fab & Quixel Megascans Bridge active.", ImVec4(0.85f, 0.35f, 0.85f, 1.0f));

    m_Objaverse = std::make_unique<ObjaverseBridge>();
    m_Objaverse->Initialize();
    AddLog("OK", "Objaverse 800K+ Open 3D Dataset Bridge active.", ImVec4(0.35f, 0.75f, 0.95f, 1.0f));

    m_Splats = std::make_unique<SplatsBridge>();
    m_Splats->Initialize();
    AddLog("OK", "3DGS Reality Hub active (Photoreal Scans & HCOL Collision).", ImVec4(1.0f, 0.85f, 0.25f, 1.0f));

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

    // Initialize Hela RealityForge Video-to-3D Reconstruction Studio
    m_RealityPipeline = std::make_unique<RealityForge::RealityForgePipeline>();
    AddLog("OK", "Hela RealityForge Studio (Video -> 3DGS + Jolt Colliders) initialized.", ImVec4(0.25f, 0.90f, 0.85f, 1.0f));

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
        const std::string recentPath = GetWritableDataPath("assets/projects/recent_projects.txt");
        std::ofstream recent(recentPath, std::ios::trunc);
        for (const auto& path : m_RecentProjectPaths) recent << path << '\n';
    } catch (...) {
        AddLog("WARN", "Could not update the recent-project list.", ImVec4(1.0f, 0.65f, 0.25f, 1.0f));
    }
}

void EditorLayer::AddLog(const std::string& level, const std::string& text, const ImVec4& color) {
    LogLevel logLv = LogLevel::Info;
    if (level == "OK" || level == "SUCCESS") logLv = LogLevel::Success;
    else if (level == "WARN" || level == "WARNING") logLv = LogLevel::Warning;
    else if (level == "ERROR") logLv = LogLevel::Error;
    Logger::RecordQuiet(logLv, text);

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
    if (src->HasPostProcessVolume) newEnt.AddPostProcessVolume(src->PostProcessVolume);
    if (src->HasParticleEmitter) newEnt.AddParticleEmitter(src->ParticleEmitter);
    if (src->HasGaussianSplat) newEnt.AddGaussianSplat(src->GaussianSplat);
    if (src->HasDecal) newEnt.AddDecal(src->Decal);

    SetSelectedEntityID(newEnt.GetID());
    AddLog("INFO", "Duplicated Actor: " + newTag, ImVec4(0.2f, 0.85f, 1.0f, 1.0f));
    ShowStatusMessage("Duplicated: " + newTag);
}

void EditorLayer::GroupSelectedActors(Scene* scene) {
    if (!scene || m_MultiSelectedIDs.size() < 2) {
        ShowStatusMessage("Select at least 2 actors to group (Ctrl+Click)");
        return;
    }

    scene->PushUndoState();

    Vec3 centroid = {0.0f, 0.0f, 0.0f};
    int count = 0;
    for (uint32_t id : m_MultiSelectedIDs) {
        if (const EntityRecord* rec = scene->FindRecord(id)) {
            centroid += rec->Transform.Position;
            count++;
        }
    }
    if (count > 0) centroid = centroid / static_cast<float>(count);

    Entity group = scene->CreateEntity("ActorGroup");
    group.GetTransform().Position = centroid;
    uint32_t groupID = group.GetID();

    for (uint32_t id : m_MultiSelectedIDs) {
        if (EntityRecord* rec = scene->FindRecord(id)) {
            rec->ParentID = groupID;
        }
    }

    SetSelectedEntityID(groupID);
    AddLog("INFO", "Grouped " + std::to_string(count) + " actors under ActorGroup", ImVec4(0.2f, 0.85f, 1.0f, 1.0f));
    ShowStatusMessage("Grouped " + std::to_string(count) + " actors (Ctrl+G)");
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

void EditorLayer::SnapSelectedToFloor(Scene* scene, Renderer3D* renderer) {
    if (!scene || m_SelectedEntityID == 0) return;
    EntityRecord* sel = scene->FindRecord(m_SelectedEntityID);
    if (!sel) return;

    Renderer3D* activeR = renderer ? renderer : m_ActiveRenderer;
    const Vec3 pos = sel->Transform.Position;
    float groundY = -0.5f;

    if (activeR && activeR->GetTerrain() && activeR->GetTerrain()->IsInitialized()) {
        bool hasTerrainComp = false;
        for (const auto& e : scene->GetEntities()) {
            if (e.Tag.Active && e.HasTerrainComponent) { hasTerrainComp = true; break; }
        }
        if (hasTerrainComp) {
            groundY = activeR->GetTerrain()->GetHeightAt(pos.x, pos.z);
        }
    }

    // Also check static walkable floor/platform entities underneath the selected actor
    for (const auto& other : scene->GetEntities()) {
        if (!other.Tag.Active || other.ID == sel->ID) continue;
        if (!other.HasMesh && !other.HasCollider) continue;
        Vec3 oPos = other.Transform.Position;
        Vec3 halfExt = other.Transform.Scale * 0.5f;
        if (other.HasCollider && other.Collider.Enabled) {
            halfExt = Vec3(other.Collider.BoxSize.x * other.Transform.Scale.x * 0.5f,
                           other.Collider.BoxSize.y * other.Transform.Scale.y * 0.5f,
                           other.Collider.BoxSize.z * other.Transform.Scale.z * 0.5f);
            oPos += other.Collider.CenterOffset;
            if (other.Collider.AlignBottom) oPos.y += halfExt.y;
        }
        if (pos.x >= oPos.x - halfExt.x && pos.x <= oPos.x + halfExt.x &&
            pos.z >= oPos.z - halfExt.z && pos.z <= oPos.z + halfExt.z) {
            float topY = oPos.y + halfExt.y;
            if (topY <= pos.y + 1.5f && topY > groundY) {
                groundY = topY;
            }
        }
    }

    // Compute bottom offset of the selected actor in world units
    float bottomOffset = 0.0f;
    const bool isChar = sel->IsPlayer || sel->HasSkeletalMesh ||
                        (sel->HasMesh && (sel->Mesh.ModelPath.find("manny") != std::string::npos ||
                                          sel->Mesh.ModelPath.find("mannequin") != std::string::npos)) ||
                        sel->Tag.Tag.find("PlayerStart") != std::string::npos ||
                        sel->Tag.Tag.find("Spawn") != std::string::npos;

    if (isChar) {
        bottomOffset = 0.0f;
    } else if (sel->HasCollider && sel->Collider.Enabled) {
        if (sel->Collider.AlignBottom) {
            bottomOffset = -sel->Collider.CenterOffset.y * sel->Transform.Scale.y;
        } else if (sel->Collider.Type == ColliderType::Sphere) {
            bottomOffset = (sel->Collider.SphereRadius - sel->Collider.CenterOffset.y) * sel->Transform.Scale.y;
        } else {
            bottomOffset = (sel->Collider.BoxSize.y * 0.5f - sel->Collider.CenterOffset.y) * sel->Transform.Scale.y;
        }
    } else if (sel->HasMesh) {
        if (sel->Mesh.Shape == MeshShape::Cube || sel->Mesh.Shape == MeshShape::Sphere) {
            bottomOffset = 0.5f * sel->Transform.Scale.y;
        } else if (sel->Mesh.Shape == MeshShape::Cylinder) {
            bottomOffset = 1.0f * sel->Transform.Scale.y;
        } else if (sel->Mesh.Shape == MeshShape::CustomModel && !sel->Mesh.ModelPath.empty()) {
            if (auto mdl = ModelManager::GetOrLoadModel(sel->Mesh.ModelPath)) {
                bottomOffset = std::max(0.0f, -mdl->GetBounds().min.y * sel->Transform.Scale.y);
            }
        }
    } else if (sel->HasCamera || sel->Tag.Tag.find("Camera") != std::string::npos) {
        bottomOffset = 0.16f * sel->Transform.Scale.y;
    } else if (sel->HasTriggerVolume) {
        bottomOffset = sel->TriggerVolume.Extents.y;
    }

    scene->PushUndoState();
    sel->Transform.Position.y = groundY + bottomOffset;
    AddLog("OK", "Snapped '" + sel->Tag.Tag + "' to Floor (Y = " + std::to_string(sel->Transform.Position.y) + ")", ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
    ShowStatusMessage("Snapped '" + sel->Tag.Tag + "' to Floor (End)");
}

void EditorLayer::BeginFrame() {
    const auto activeApi = Hela::RHI::RHIManager::Get().GetActiveAPI();
    if (activeApi == Hela::RHI::GraphicsAPI::Vulkan) {
        ImGui_ImplVulkan_NewFrame();
    } else if (m_UsingDX12ImGuiBackend) {
        ImGui_ImplDX12_NewFrame();
    } else {
        ImGui_ImplOpenGL3_NewFrame();
    }
    ImGui_ImplGlfw_NewFrame();

    // Responsive UI scale: the same layout is used fullscreen and windowed. Fonts, paddings and
    // spacing scale together with the window (1920x1080 = 100%), so shrinking the window never
    // makes text overflow or overlap.
    {
        static ImGuiStyle s_BaseStyle;
        static bool s_BaseCaptured = false;
        static float s_AppliedScale = 1.0f;
        ImGuiIO& uiIo = ImGui::GetIO();
        if (!s_BaseCaptured) {
            s_BaseStyle = ImGui::GetStyle();
            s_BaseCaptured = true;
        }
        if (uiIo.DisplaySize.x > 0.0f && uiIo.DisplaySize.y > 0.0f) {
            const float refW = m_ShowProjectManager ? 1240.0f : 1536.0f;
            const float refH = m_ShowProjectManager ? 740.0f  : 864.0f;
            float target = std::min(uiIo.DisplaySize.x / refW, uiIo.DisplaySize.y / refH);
            target = std::clamp(target, 0.85f, 1.12f);
            target = std::round(target * 50.0f) / 50.0f; // 2% steps avoid constant style rebuilds while dragging
            if (std::fabs(target - s_AppliedScale) > 0.001f) {
                const float ratio = target / s_AppliedScale;
                ImGuiStyle& st = ImGui::GetStyle();
                st = s_BaseStyle;
                st.ScaleAllSizes(target);
                uiIo.FontGlobalScale = target;
                m_LeftDockWidth *= ratio;
                m_RightDockWidth *= ratio;
                m_ContentDrawerHeight *= ratio;
                s_AppliedScale = target;
            }
        }
    }

    ImGui::NewFrame();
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

void EditorLayer::DrawLayoutSplitters(float windowW, float windowH) {
    if (m_ShowOptionsMenu || m_ShowProjectPreferences || m_ShowAboutDialog || m_ShowProjectManager || m_ShowSplashScreen) return;
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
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

void EditorLayer::RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio, Scene* scene, float wallDeltaTime) {
    ImGuiIO& io = ImGui::GetIO();
    m_ActiveRenderer = &renderer;
    m_ActiveScene = scene;

    if (m_FSRSettingsLoaded && renderer.GetFSRSystem()) {
        if (!std::getenv("HELA_FSR")) {
            auto* fsr = renderer.GetFSRSystem();
            fsr->SetEnabled(m_FSREnabledSetting);
            if (m_FSRQualitySetting >= 1 && m_FSRQualitySetting <= 5) {
                fsr->SetQualityMode(static_cast<FSR3QualityMode>(m_FSRQualitySetting));
            }
            fsr->SetSharpness(m_FSRSharpnessSetting);
            fsr->SetEnableFrameGeneration(m_FSRFrameGenSetting);
        }
        m_FSRSettingsLoaded = false;
    }

    // Wire runtime Audio / Dialogue / Script systems into CinematicSequencer so cues execute in every mode
    if (m_CinematicSequencer) {
        DialogueManager* dlg = (Engine::HasInstance() && Engine::Get().GetGameplayManager())
            ? Engine::Get().GetGameplayManager()->GetDialogueManager()
            : nullptr;
        m_CinematicSequencer->SetRuntimeSystems(audio, dlg, m_ScriptEngine);
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
        m_ShowHumanStudioWindow = !m_ShowHumanStudioWindow;
        ShowStatusMessage(m_ShowHumanStudioWindow ? "HELA Human Studio Opened (Ctrl+H)" : "HELA Human Studio Closed");
    }

    // F6 toggles Cinematic Tech Demo ONLY in Edit mode (in Play mode F6 is Quick Save)
    const bool isPlayOrPause = (scene && (scene->GetState() == SceneState::Play || scene->GetState() == SceneState::Pause));
    if (m_CinematicSequencer && scene && !m_StandaloneGameMode && !isPlayOrPause) {
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) {
            m_CinematicSequencer->ToggleDemo(camera, renderer, *scene);
            ShowStatusMessage(m_CinematicSequencer->IsActive() ? "Cinematic Tech Demo Started  (F6) - Press Space or ESC to exit." : "Exited Cinematic Tech Demo.");
        }
    }

    // Update & render Cinematic Sequencer whenever active across Edit, Play, AND Standalone modes!
    if (m_CinematicSequencer && scene && m_CinematicSequencer->IsActive()) {
        const bool canSkip = m_CinematicSequencer->IsSkippable() || !isPlayOrPause;
        if (canSkip && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false))) {
            if (m_CinematicSequencer->GetPlaybackMode() == CutscenePlaybackMode::MidGameCutscene) {
                m_CinematicSequencer->StopCutscene(camera, scene, true);
                ShowStatusMessage("Cutscene skipped.");
            } else {
                m_CinematicSequencer->StopDemo(camera);
                ShowStatusMessage("Exited Cinematic Sequencer.");
            }
        } else if (ImGui::IsKeyPressed(ImGuiKey_N, false) || (!isPlayOrPause && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false))) {
            m_CinematicSequencer->NextShot();
        } else if (ImGui::IsKeyPressed(ImGuiKey_P, false)) {
            m_CinematicSequencer->TogglePause();
        } else if (!isPlayOrPause && ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            m_CinematicSequencer->RestartDemo();
        }

        if (m_CinematicSequencer->IsActive()) {
            m_CinematicSequencer->Update(wallDeltaTime >= 0.0f ? wallDeltaTime : deltaTime, camera, renderer, *scene);
            m_CinematicSequencer->RenderCinematicHUD(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
            if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL) {
                m_CinematicSequencer->CaptureFrame(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
            }
            return;
        }
    }

    if (!m_EasyStudioEnvChecked) {
        m_EasyStudioEnvChecked = true;
        if (const char* es = std::getenv("HELA_EASY_STUDIO")) {
            if (std::strcmp(es, "1") == 0 || std::strcmp(es, "true") == 0) {
                m_EasyStudio.active = true;
            }
        }
    }

    // F8 toggles the separate Scratch-style + Universal AI Agent Easy Studio UI (default UI stays untouched!)
    if (scene && !m_StandaloneGameMode && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F8, false)) {
        m_EasyStudio.active = !m_EasyStudio.active;
        ShowStatusMessage(m_EasyStudio.active
            ? "HELA Easy Studio ON (Scratch Blocks + Universal AI Agents | Press F8 for Default UI)"
            : "Back to Default HELA Editor UI (Press F8 for Easy Studio)");
    }

    // F9 flips between the one-glance Simple Mode and the full Studio UI at any time.
    if (scene && !m_StandaloneGameMode && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F9, false)) {
        m_SimpleMode = !m_SimpleMode;
        m_ShowLeftSidebar = !m_SimpleMode;
        m_ShowRightSidebar = !m_SimpleMode;
        if (m_SimpleMode) m_ShowContentDrawer = false;
        ShowStatusMessage(m_SimpleMode
            ? "Simple Mode ON - big buttons, one-glance game making (F9 for Studio UI)"
            : "Studio UI ON - full toolset (F9 for Simple Mode)");
        SaveEngineSettings("hela_settings.ini");
    }

    // The project hub is a dedicated startup workspace: keep level-editor panels
    // dormant until a template or project has been opened.
    if (m_ShowProjectManager) {
        m_ViewportHovered = false;
        DrawProjectManager(scene, &renderer, camera);
        return;
    }

    if (m_ShowSplashScreen) {
        m_ViewportHovered = false;
        DrawSplashScreen(deltaTime, audio);
        return;
    }

    DrawHUD(renderer, camera, scene);

    // Draw built-in cinematic dialogue & subtitle HUD overlay
    if (m_ScriptEngine && m_ScriptEngine->GetDialogueManager() && m_ScriptEngine->GetDialogueManager()->IsActive()) {
        ImGuiIO& io = ImGui::GetIO();
        m_ScriptEngine->GetDialogueManager()->RenderHUD(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y), m_ScriptEngine->GetQuestManager());
    }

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
    // Camera Speed HUD Overlay (Dynamic on-screen toast)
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

        // Dark glass HUD with sapphire accent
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

    DrawProjectPreferencesDialog(renderer);
    DrawPackageGameDialog(scene);

    if (m_ShowOptionsMenu) {
        DrawOptionsMenu(renderer, audio, camera);
    }

    if (!m_Visible) return;

    UpdateViewportBounds(io.DisplaySize.x, io.DisplaySize.y);
    if (m_EasyStudio.active) {
        m_ViewportX = 0.0f;
        m_ViewportY = 0.0f;
        m_ViewportW = io.DisplaySize.x;
        m_ViewportH = io.DisplaySize.y;
    }
    float viewportX = m_ViewportX;
    float viewportY = m_ViewportY;
    float viewportW = m_ViewportW;
    float viewportH = m_ViewportH;

    ImVec2 mouse = io.MousePos;
    const bool isOverImGui = io.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemHovered();
    m_ViewportHovered = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                         mouse.y >= viewportY && mouse.y <= (viewportY + viewportH)) && !isOverImGui;

    const bool isPlayMode = (scene && scene->GetState() == SceneState::Play);
    const bool editingAllowed = !isPlayMode && m_Visible && !m_ShowInGamePauseMenu && !m_StandaloneGameMode;

    // Mode Hotkeys: Shift+1 (Select), Shift+2 (Landscape), Shift+3 (Foliage), Shift+4 (Modeling), Shift+5 (Animation)
    if (editingAllowed && !io.WantTextInput && io.KeyShift && !io.KeyCtrl && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) { SetEditorMode(0); ShowStatusMessage("Mode: Select (Shift+1)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_2)) { SetEditorMode(1); ShowStatusMessage("Mode: Landscape (Shift+2)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_3)) { SetEditorMode(2); ShowStatusMessage("Mode: Foliage (Shift+3)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_4)) { SetEditorMode(3); ShowStatusMessage("Mode: Modeling (Shift+4)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_5)) { SetEditorMode(4); ShowStatusMessage("Mode: Animation (Shift+5)"); }
    }

    // Viewport Hotkeys for Gizmo modes & Scene Management (strictly disabled in Play Mode)
    if (!io.WantTextInput && editingAllowed) {
        bool rmbDown = ImGui::IsMouseDown(ImGuiMouseButton_Right) || (m_Window && glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
        if (!rmbDown && m_SelectedEntityID != 0) {
            if (ImGui::IsKeyPressed(ImGuiKey_W)) { m_Gizmo.SetOperation(GizmoOperation::Translate); ShowStatusMessage("Gizmo Mode: Translate / Move (W)"); }
            if (ImGui::IsKeyPressed(ImGuiKey_E)) { m_Gizmo.SetOperation(GizmoOperation::Rotate);    ShowStatusMessage("Gizmo Mode: Rotate (E)"); }
            if (ImGui::IsKeyPressed(ImGuiKey_R)) { m_Gizmo.SetOperation(GizmoOperation::Scale);     ShowStatusMessage("Gizmo Mode: Scale / Resize (R)"); }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F)) FocusOnEntity(scene, camera);
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
            if (renderer.ReloadShaders()) {
                ShowStatusMessage("Hot-reloaded PBR shaders from assets/shaders/ (F5)");
                AddLog("OK", "Hot-reloaded PBR shaders from assets/shaders/ (F5)", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            } else {
                ShowStatusMessage("Shader reload failed - check log for compile errors.");
                AddLog("ERROR", "Shader reload failed - kept previous shader pipeline.", ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) {
            if (scene) {
                ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                    m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                    m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                ShowStatusMessage("Game Saved Successfully to Slot " + std::to_string(ScriptEngine::GetSaveSlot()) + " (F6)");
                AddLog("OK", "Quick Saved Game to Slot " + std::to_string(ScriptEngine::GetSaveSlot()) + " (F6)", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
            ToggleFullscreen();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F4, false) || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_U, false))) {
            m_ShowUICanvasEditor = !m_ShowUICanvasEditor;
            ShowStatusMessage(m_ShowUICanvasEditor ? "Opened UI Canvas Designer (F4)" : "Closed UI Canvas Designer.");
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
            m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
            ShowStatusMessage(m_ShowBlueprintCanvas ? "Opened Blueprint Node Canvas (F7)" : "Closed Blueprint Node Canvas.");
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F8, false)) {
            m_ShowCutsceneTimelineEditor = !m_ShowCutsceneTimelineEditor;
            ShowStatusMessage(m_ShowCutsceneTimelineEditor ? "Opened Cutscene Sequencer Timeline (F8)" : "Closed Cutscene Sequencer Timeline.");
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
            if (ImGui::IsKeyPressed(ImGuiKey_G)) {
                GroupSelectedActors(scene);
            }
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
                    SetSelectedEntityID(3);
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
                SetSelectedEntityID(0);
            }
        }
        // Unreal Engine 5 [End] Key: Snap Selected Actor to Floor / Terrain Below
        if (editingAllowed && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_End)) {
            SnapSelectedToFloor(scene, &renderer);
        }
        // Unreal Engine 5 Viewport ViewMode Shortcuts (Alt+2 Wireframe, Alt+3 Unlit, Alt+4 Lit, Alt+5 Detail Lighting, Alt+C Player Collision) & Alt+S Simulate
        if (editingAllowed && !io.WantTextInput && io.KeyAlt && !io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_S)) {
                if (scene) {
                    if (scene->GetState() == SceneState::Simulate) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                        camera.SetFlyMode(true);
                        ShowStatusMessage("Stopped Physics Simulation");
                    } else if (scene->GetState() == SceneState::Edit) {
                        scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Simulate);
                        camera.SetFlyMode(true);
                        ShowStatusMessage("Viewport Physics Simulation Started (Alt+S)");
                    }
                }
            } else if (ImGui::IsKeyPressed(ImGuiKey_2)) {
                renderer.SetViewMode(ViewportViewMode::Wireframe);
                ShowStatusMessage("View Mode: Wireframe (Alt+2)");
            } else if (ImGui::IsKeyPressed(ImGuiKey_3)) {
                renderer.SetViewMode(ViewportViewMode::Unlit);
                ShowStatusMessage("View Mode: Unlit (Alt+3)");
            } else if (ImGui::IsKeyPressed(ImGuiKey_4)) {
                renderer.SetViewMode(ViewportViewMode::Lit);
                ShowStatusMessage("View Mode: Lit (Alt+4)");
            } else if (ImGui::IsKeyPressed(ImGuiKey_5)) {
                renderer.SetViewMode(ViewportViewMode::DetailLighting);
                ShowStatusMessage("View Mode: Detail Lighting (Alt+5)");
            } else if (ImGui::IsKeyPressed(ImGuiKey_C)) {
                renderer.SetViewMode(renderer.GetViewMode() == ViewportViewMode::PlayerCollision
                                     ? ViewportViewMode::Lit : ViewportViewMode::PlayerCollision);
                ShowStatusMessage(renderer.GetViewMode() == ViewportViewMode::PlayerCollision
                                  ? "View Mode: Player Collision (All Colliders Visible)" : "View Mode: Lit");
            }
        }
        // Unreal Engine 5 Camera Bookmarks: Ctrl + 1..9 to Save, 1..9 (when not holding RMB) to Jump
        if (editingAllowed && !io.WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !io.KeyAlt) {
            for (int b = 1; b <= 9; ++b) {
                ImGuiKey key = static_cast<ImGuiKey>(ImGuiKey_0 + b);
                if (ImGui::IsKeyPressed(key, false)) {
                    if (io.KeyCtrl) {
                        m_CameraBookmarks[b] = { true, camera.GetPosition(), camera.GetYaw(), camera.GetPitch() };
                        ShowStatusMessage("Saved Camera Bookmark " + std::to_string(b) + " (Ctrl+" + std::to_string(b) + ")");
                    } else if (m_CameraBookmarks[b].Valid) {
                        camera.SetFlyMode(true);
                        camera.SetPosition(m_CameraBookmarks[b].Position);
                        camera.SetRotation(m_CameraBookmarks[b].Yaw, m_CameraBookmarks[b].Pitch);
                        ShowStatusMessage("Jumped to Camera Bookmark " + std::to_string(b));
                    }
                }
            }
        }
        // Unreal Engine 5 [Ctrl + L] Interactive Atmospheric Sun Rotation & Intensity Dragging
        if (editingAllowed && !io.WantTextInput && io.KeyCtrl && ImGui::IsKeyDown(ImGuiKey_L)) {
            if (std::abs(io.MouseDelta.x) > 0.01f) {
                renderer.AdjustTime(io.MouseDelta.x * 0.025f);
                m_CustomTimeOfDay = renderer.GetTimeOfDay();
            }
            if (std::abs(io.MouseDelta.y) > 0.01f) {
                float newInt = std::clamp(renderer.GetSunIntensityMultiplier() - io.MouseDelta.y * 0.008f, 0.05f, 3.5f);
                renderer.SetSunIntensityMultiplier(newInt);
                m_CustomSunIntensity = newInt;
            }
            // Draw Interactive UE5 Sun Compass Overlay in the center of the Viewport
            ImDrawList* sunDL = ImGui::GetForegroundDrawList();
            ImVec2 center(viewportX + viewportW * 0.5f, viewportY + viewportH * 0.5f);
            sunDL->AddCircleFilled(center, 62.0f, IM_COL32(12, 16, 24, 215), 36);
            sunDL->AddCircle(center, 62.0f, IM_COL32(255, 195, 65, 235), 36, 2.2f);
            float sunAngle = ((renderer.GetTimeOfDay() - 6.0f) / 24.0f) * 2.0f * PI;
            ImVec2 sunRayEnd(center.x + std::cos(sunAngle) * 46.0f, center.y - std::sin(sunAngle) * 46.0f);
            sunDL->AddLine(center, sunRayEnd, IM_COL32(255, 215, 80, 255), 3.0f);
            sunDL->AddCircleFilled(sunRayEnd, 9.0f, IM_COL32(255, 230, 110, 255));
            char sunHud[128];
            snprintf(sunHud, sizeof(sunHud), "SUN RIG [Ctrl+L + Mouse]  |  %s  |  Intensity %.2fx",
                     renderer.GetTimeString().c_str(), renderer.GetSunIntensityMultiplier());
            ImVec2 ts = ImGui::CalcTextSize(sunHud);
            sunDL->AddRectFilled(ImVec2(center.x - ts.x * 0.5f - 10.0f, center.y + 72.0f),
                                 ImVec2(center.x + ts.x * 0.5f + 10.0f, center.y + 72.0f + ts.y + 8.0f),
                                 IM_COL32(12, 16, 24, 230), 5.0f);
            sunDL->AddText(ImVec2(center.x - ts.x * 0.5f, center.y + 76.0f), IM_COL32(255, 225, 120, 255), sunHud);
        }
    }

    // Interactive Viewport Mouse Raycast Picking (strictly disabled in Play Mode and when interacting with ImGui UI)
    if (editingAllowed && !isOverImGui && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float ribbonH = 32.0f;
        bool overCanvas = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                           mouse.y >= (viewportY + ribbonH) && mouse.y <= (viewportY + viewportH));
        if (overCanvas) {
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus(nullptr);
            if (!m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode) {
                uint32_t pickedID = m_Gizmo.PickEntity(scene, camera, mouse.x, mouse.y, viewportX, viewportY, viewportW, viewportH);
                if (pickedID != 0) {
                    SelectEntity(pickedID, io.KeyCtrl);
                    if (scene) {
                        const auto* ent = scene->FindRecord(pickedID);
                        std::string tag = ent ? ent->Tag.Tag : ("Actor #" + std::to_string(pickedID));
                        if (io.KeyCtrl && m_MultiSelectedIDs.size() > 1) {
                            ShowStatusMessage("Multi-Selected " + std::to_string(m_MultiSelectedIDs.size()) + " actors (Ctrl+G to group)");
                        } else {
                            ShowStatusMessage("Selected: " + tag + "  (W: Move, E: Rotate, R: Scale)");
                        }
                    }
                } else if (!m_Gizmo.IsHovered()) {
                    if (!io.KeyCtrl) {
                        SetSelectedEntityID(0);
                        ShowStatusMessage("Deselected Actor");
                    }
                }
            }
        }
    }

    if (editingAllowed && !isOverImGui && (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle))) {
        ImGui::ClearActiveID();
        ImGui::SetWindowFocus(nullptr);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            m_ViewportRmbDownPos = { mouse.x, mouse.y };
        }
    }

    // Unreal Engine 5 Right-Click Viewport Context Menu ("Play From Here", "Place Actor Here", "Add Spline Point Here")
    if (editingAllowed && !isOverImGui && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        float ribbonH = 32.0f;
        bool overCanvas = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                           mouse.y >= (viewportY + ribbonH) && mouse.y <= (viewportY + viewportH));
        float dragDistSq = (mouse.x - m_ViewportRmbDownPos.x) * (mouse.x - m_ViewportRmbDownPos.x) +
                           (mouse.y - m_ViewportRmbDownPos.y) * (mouse.y - m_ViewportRmbDownPos.y);
        if (overCanvas && dragDistSq < 36.0f) {
            Mat4 view = camera.GetViewMatrix();
            float aspect = (viewportH > 0.0f) ? (viewportW / viewportH) : 1.777f;
            Mat4 proj = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 350.0f);
            Mat4 invVP = (proj * view).Inverse();
            Ray clickRay = Gizmo::ScreenToWorldRay(mouse.x, mouse.y, invVP, camera.GetPosition(), viewportW, viewportH, viewportX, viewportY);
            Vec3 hitPos = camera.GetPosition() + clickRay.Direction * 6.0f;
            hitPos.y = -0.5f;
            if (std::abs(clickRay.Direction.y) > 0.001f) {
                float tFloor = (-0.5f - clickRay.Origin.y) / clickRay.Direction.y;
                if (tFloor > 0.2f && tFloor < 120.0f) {
                    hitPos = clickRay.Origin + clickRay.Direction * tFloor;
                }
            }
            if (renderer.GetTerrain() && renderer.GetTerrain()->IsInitialized() && scene) {
                for (const auto& e : scene->GetEntities()) {
                    if (e.Tag.Active && e.HasTerrainComponent) {
                        hitPos.y = renderer.GetTerrain()->GetHeightAt(hitPos.x, hitPos.z);
                        break;
                    }
                }
            }
            m_ViewportContextWorldPos = hitPos;
            ImGui::OpenPopup("HelaViewportContextMenu");
        }
    }

    if (ImGui::BeginPopup("HelaViewportContextMenu")) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), ICON_FA_CROSSHAIRS "  HELA VIEWPORT CONTEXT MENU");
        ImGui::TextDisabled("World Target: (%.1f, %.1f, %.1f)", m_ViewportContextWorldPos.x, m_ViewportContextWorldPos.y, m_ViewportContextWorldPos.z);
        ImGui::Separator();

        if (ImGui::MenuItem(ICON_FA_PLAY "  Play From Here (Spawn Player at Cursor)")) {
            if (scene) {
                if (!scene->IsPlaying()) scene->SavePlaySnapshot();
                for (auto& ent : scene->GetEntities()) {
                    if (ent.Tag.Active && ent.IsPlayer) {
                        ent.Transform.Position = m_ViewportContextWorldPos;
                        break;
                    }
                }
                camera.SetPlayerFeetPosition(m_ViewportContextWorldPos);
                scene->SetState(SceneState::Play);
                camera.SetFlyMode(false);
                const bool isFP = (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                camera.SetThirdPerson(!isFP);
                ShowStatusMessage("Play From Here Started!");
            }
        }
        if (ImGui::MenuItem(ICON_FA_ARROW_CIRCLE_DOWN "  Snap Selected Actor to Floor", "End", false, m_SelectedEntityID != 0)) {
            SnapSelectedToFloor(scene, &renderer);
        }
        ImGui::Separator();

        if (ImGui::BeginMenu(ICON_FA_PLUS "  Place Actor Here")) {
            if (ImGui::MenuItem(ICON_FA_CAMERA "  Place Camera Actor Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("CameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                    CameraComponent camComp;
                    camComp.FOV = 60.0f;
                    e.AddCamera(camComp);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.5f, 0.0f);
                    e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed 3D Camera Actor at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_BOLT "  Place SpotLight Actor Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("SpotLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                    PointLightComponent spot({1.0f, 0.90f, 0.65f}, 4.2f, 14.0f, false);
                    spot.IsSpotLight = true;
                    spot.InnerConeAngle = 20.0f;
                    spot.OuterConeAngle = 36.0f;
                    e.AddPointLight(spot);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 2.5f, 0.0f);
                    e.GetTransform().Rotation = { -45.0f, -(camera.GetYaw() + 90.0f), 0.0f };
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed 3D SpotLight Actor at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_LIGHTBULB "  Place PointLight Actor Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("PointLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                    e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.2f, 11.0f, false));
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.5f, 0.0f);
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed PointLight Actor at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_CROSSHAIRS "  Place Player Start Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("PlayerStart_" + std::to_string(scene->GetEntities().size() + 1));
                    e.GetTransform().Position = m_ViewportContextWorldPos;
                    e.GetTransform().Rotation = { 0.0f, -(camera.GetYaw() + 90.0f), 0.0f };
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed 3D Player Start Actor at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_BOX "  Place Trigger Volume Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("TriggerVolume_" + std::to_string(scene->GetEntities().size() + 1));
                    if (auto* rec = scene->FindRecord(e.GetID())) {
                        rec->HasTriggerVolume = true;
                        rec->TriggerVolume.Extents = {2.0f, 1.5f, 2.0f};
                        rec->TriggerVolume.Action = TriggerAction::ShowNotification;
                        rec->TriggerVolume.EventMessage = "Entered Trigger Zone";
                    }
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.5f, 0.0f);
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed 3D Trigger Volume at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_FIRE "  Place KillZ / Damage Volume Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("KillZ_DamageVolume_" + std::to_string(scene->GetEntities().size() + 1));
                    if (auto* rec = scene->FindRecord(e.GetID())) {
                        rec->HasTriggerVolume = true;
                        rec->TriggerVolume.Extents = {3.0f, 1.2f, 3.0f};
                        rec->TriggerVolume.Action = TriggerAction::ExecuteScript;
                        rec->TriggerVolume.EventMessage = "KillZ Hazard Zone";
                        rec->TriggerVolume.TriggerOnce = false;
                    }
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.2f, 0.0f);
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Placed KillZ / Damage Volume at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_PAINT_BRUSH "  Place Surface Decal Here")) {
                if (scene) {
                    Entity e = scene->CreateEntity("SurfaceDecal_" + std::to_string(scene->GetEntities().size() + 1));
                    e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 0.02f, 0.0f);
                    e.GetTransform().Scale = {2.2f, 0.025f, 2.2f};
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed Surface Decal at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_SLIDERS_H "  Place Post Process Volume (3D Box)")) {
                if (scene) {
                    Entity e = scene->CreateEntity("PostProcessVolume_" + std::to_string(scene->GetEntities().size() + 1));
                    PostProcessVolumeComponent pp;
                    pp.Extents = {6.0f, 4.0f, 6.0f};
                    e.AddPostProcessVolume(pp);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 2.0f, 0.0f);
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed 3D Post Process Volume at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_SUN "  Place Global Post Process (Unbound)")) {
                if (scene) {
                    Entity e = scene->CreateEntity("GlobalPostProcess_" + std::to_string(scene->GetEntities().size() + 1));
                    PostProcessVolumeComponent pp;
                    pp.IsUnbound = true;
                    e.AddPostProcessVolume(pp);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.0f, 0.0f);
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed Global Unbound Post Process Volume");
                }
            }
            if (ImGui::MenuItem(ICON_FA_VOLUME_UP "  Place Ambient Sound (3D Spatial)")) {
                if (scene) {
                    Entity e = scene->CreateEntity("AmbientSound_" + std::to_string(scene->GetEntities().size() + 1));
                    AudioSourceComponent asc("assets/audio/fire.wav", 1.0f, true);
                    asc.Spatial3D = true;
                    asc.MinDistance = 1.5f;
                    asc.MaxDistance = 20.0f;
                    e.AddAudioSource(asc);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 1.0f, 0.0f);
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed 3D Spatial Audio Actor at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_MAGIC "  Place Campfire Particle Emitter")) {
                if (scene) {
                    Entity e = scene->CreateEntity("CampfireFX_" + std::to_string(scene->GetEntities().size() + 1));
                    ParticleEmitterComponent pe;
                    pe.Type = EmitterEffectType::CampfireFlame;
                    pe.SpawnRate = 45.0f;
                    e.AddParticleEmitter(pe);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 0.1f, 0.0f);
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed Campfire Particle Emitter at Cursor");
                }
            }
            if (ImGui::MenuItem(ICON_FA_MAGIC "  Place Magic Portal Emitter")) {
                if (scene) {
                    Entity e = scene->CreateEntity("MagicPortalFX_" + std::to_string(scene->GetEntities().size() + 1));
                    ParticleEmitterComponent pe;
                    pe.Type = EmitterEffectType::MagicPortal;
                    pe.SpawnRate = 50.0f;
                    e.AddParticleEmitter(pe);
                    e.GetTransform().Position = m_ViewportContextWorldPos + Vec3(0.0f, 0.1f, 0.0f);
                    SetSelectedEntityID(e.GetID());
                    ShowStatusMessage("Placed Magic Portal Emitter at Cursor");
                }
            }
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem(ICON_FA_MAP "  Add 3D Spline Control Point Here")) {
            m_SplinePoints.push_back(m_ViewportContextWorldPos);
            m_ShowSplineGeneratorWindow = true;
            ShowStatusMessage("Added Spline Control Point #" + std::to_string(m_SplinePoints.size()));
        }
        ImGui::EndPopup();
    }

    if (editingAllowed && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::ClearActiveID();
        ImGui::SetWindowFocus(nullptr);
        if (m_SelectedEntityID != 0) {
            m_SelectedEntityID = 0;
            ShowStatusMessage("Deselected Actor (ESC)");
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

    // 1. Draw 3D Infinite Editor Floor Grid & Atmosphere (only in Edit mode — never in Play mode!)
    if (editingAllowed) {
        DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);
    }

    // 2. Draw 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns - UE5 style)
    if (editingAllowed && m_ShowActorBillboards) {
        DrawViewportActorBillboards(viewportX, viewportY, viewportW, viewportH, camera, scene);
    }

    // 2.5. Draw 3D Viewport Motion Matching Future Trajectory & Foot Contacts (only in Edit mode)
    if (editingAllowed) {
        DrawViewportMotionMatchingTrajectory(viewportX, viewportY, viewportW, viewportH, camera, renderer);
    }

    // 3. Render & Update 3D Transform Gizmo and Entity Bounding Box (only when editing)
    if (editingAllowed && !m_TerrainPaintMode && !m_FoliagePaintMode && m_PilotedCameraEntityID == 0) {
        Vec3 prevPos = {0.0f, 0.0f, 0.0f};
        Vec3 prevRot = {0.0f, 0.0f, 0.0f};
        Vec3 prevScale = {1.0f, 1.0f, 1.0f};
        EntityRecord* prim = scene ? scene->FindRecord(m_SelectedEntityID) : nullptr;
        if (prim) {
            prevPos = prim->Transform.Position;
            prevRot = prim->Transform.Rotation;
            prevScale = prim->Transform.Scale;
        }

        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);

        if (prim && m_MultiSelectedIDs.size() > 1 && m_Gizmo.IsDragging()) {
            Vec3 dPos = prim->Transform.Position - prevPos;
            Vec3 dRot = prim->Transform.Rotation - prevRot;
            Vec3 dScale = prim->Transform.Scale - prevScale;
            if (dPos.LengthSquared() > 1e-6f || dRot.LengthSquared() > 1e-6f || dScale.LengthSquared() > 1e-6f) {
                for (uint32_t extraID : m_MultiSelectedIDs) {
                    if (extraID != m_SelectedEntityID) {
                        if (EntityRecord* extra = scene->FindRecord(extraID)) {
                            extra->Transform.Position += dPos;
                            extra->Transform.Rotation += dRot;
                            extra->Transform.Scale += dScale;
                        }
                    }
                }
            }
        }

        // Draw bounding boxes around other multi-selected entities
        if (scene && m_MultiSelectedIDs.size() > 1 && viewportW > 0.0f && viewportH > 0.0f) {
            float aspect = viewportW / viewportH;
            Mat4 proj = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 350.0f);
            Mat4 viewProj = proj * camera.GetViewMatrix();
            for (uint32_t extraID : m_MultiSelectedIDs) {
                if (extraID != m_SelectedEntityID) {
                    if (const EntityRecord* extra = scene->FindRecord(extraID)) {
                        m_Gizmo.DrawEntityBoundingBox(*extra, viewProj, viewportX, viewportY, viewportW, viewportH);
                    }
                }
            }
        }
    }

    // 3.2. Unreal Engine 5 "Player Collision" View Mode: Show 3D Colliders for ALL Active Scene Entities
    if (scene && renderer.GetViewMode() == ViewportViewMode::PlayerCollision && viewportW > 0.0f && viewportH > 0.0f) {
        const float aspect = viewportW / std::max(viewportH, 1.0f);
        const Mat4 viewProj = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 150.0f) * camera.GetViewMatrix();
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || ent.ID == m_SelectedEntityID) continue;
            if (!ent.HasMesh && !ent.HasCollider && !ent.HasTriggerVolume) continue;
            m_Gizmo.DrawEntityBoundingBox(ent, viewProj, viewportX, viewportY, viewportW, viewportH);
        }
    }

    // 3.3. Draw UE5 3D Spline Generator Window (if open)
    DrawSplineGeneratorWindow(scene, camera, &renderer);

    // 3.4. Draw Hela RealityForge Studio (Video-to-3D Reconstruction) Window (if open)
    DrawRealityForgeWindow(scene, camera, &renderer);
    // 3.5. Draw HELA AI 3D Generator Studio (Prompt -> PBR Mesh / 3DGS) Window (if open)
    DrawAI3DGeneratorWindow(scene, camera, &renderer);

    // 3.4b. Draw HELA Human Studio (MetaHuman & Digital Human Creator) Window (if open)
    DrawHumanStudioWindow(scene, camera, &renderer);

    // 3.4c. Draw Procedural Biome & Wave Function Collapse (WFC) World Generator Window
    DrawWorldGeneratorWindow(scene, camera, &renderer);

    // 3.5. Unreal Engine-Style Live Camera Actor Picture-in-Picture (PiP) Preview & Piloting
    if (scene && editingAllowed) {
        // Handle active Camera Actor Piloting (locks viewport camera to Camera Actor)
        if (m_PilotedCameraEntityID != 0) {
            EntityRecord* pilotedCam = scene->FindRecord(m_PilotedCameraEntityID);
            if (!pilotedCam || !pilotedCam->Tag.Active) {
                m_PilotedCameraEntityID = 0;
            } else {
                pilotedCam->Transform.Position = camera.GetPosition();
                pilotedCam->Transform.Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };

                ImGui::SetNextWindowPos(ImVec2(viewportX + 14.0f, viewportY + 42.0f));
                ImGui::SetNextWindowBgAlpha(0.88f);
                ImGuiWindowFlags pilotFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                              ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
                ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.14f, 0.08f, 0.08f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.35f, 0.22f, 0.90f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
                if (ImGui::Begin("##HelaCameraPilotBanner", nullptr, pilotFlags)) {
                    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.32f, 1.0f), ICON_FA_CAMERA " PILOTING CAMERA: %s", pilotedCam->Tag.Tag.c_str());
                    ImGui::SameLine(0.0f, 12.0f);
                    if (ImGui::SmallButton("Eject / Stop Piloting")) {
                        m_PilotedCameraEntityID = 0;
                        ShowStatusMessage("Stopped Piloting Camera Actor");
                    }
                }
                ImGui::End();
                ImGui::PopStyleVar(2);
                ImGui::PopStyleColor(2);
            }
        }

        // Determine if the selected or pinned entity is a Camera Actor for Picture-in-Picture (PiP) preview
        static uint32_t s_PinnedCameraEntityID = 0;
        static bool s_PinCameraPreview = true;
        EntityRecord* selCam = (m_SelectedEntityID != 0) ? scene->FindRecord(m_SelectedEntityID) : nullptr;
        bool isSelectedCamera = selCam && selCam->Tag.Active &&
                                (selCam->HasCamera || selCam->Tag.Tag.find("Camera") != std::string::npos);
        if (isSelectedCamera) {
            s_PinnedCameraEntityID = selCam->ID;
        } else if (s_PinCameraPreview) {
            // Keep the last selected (or first active) Camera Actor pinned in the PiP feed
            EntityRecord* pinnedCam = (s_PinnedCameraEntityID != 0) ? scene->FindRecord(s_PinnedCameraEntityID) : nullptr;
            if (pinnedCam && pinnedCam->Tag.Active &&
                (pinnedCam->HasCamera || pinnedCam->Tag.Tag.find("Camera") != std::string::npos)) {
                selCam = pinnedCam;
                isSelectedCamera = true;
            } else {
                for (auto& rec : scene->GetEntities()) {
                    if (rec.Tag.Active && (rec.HasCamera || rec.Tag.Tag.find("Camera") != std::string::npos)) {
                        selCam = &rec;
                        s_PinnedCameraEntityID = rec.ID;
                        isSelectedCamera = true;
                        break;
                    }
                }
            }
        }
        renderer.SetPreviewCameraEntityID((isSelectedCamera && m_PilotedCameraEntityID == 0) ? selCam->ID : 0);
        renderer.SetPilotedCameraEntityID(m_PilotedCameraEntityID);
        renderer.SetSelectedCameraEntityID(isSelectedCamera ? selCam->ID : 0);

        if (isSelectedCamera && m_PilotedCameraEntityID == 0 && viewportW > 360.0f && viewportH > 280.0f) {
            if (!selCam->HasCamera) {
                selCam->Camera = CameraComponent();
                selCam->HasCamera = true;
            }
            const float pipScale = io.FontGlobalScale;
            const float imgW = std::round(272.0f * pipScale);
            const float imgH = std::round(153.0f * pipScale);
            const float winW = imgW + 18.0f * pipScale;
            const float winH = imgH + 68.0f * pipScale;
            const float pipX = viewportX + viewportW - winW - 14.0f;
            const float pipY = viewportY + viewportH - winH - 14.0f;

            ImGui::SetNextWindowPos(ImVec2(pipX, pipY));
            ImGui::SetNextWindowSize(ImVec2(winW, winH));
            ImGuiWindowFlags pipFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                                        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;

            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.07f, 0.09f, 0.94f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.18f, 0.68f, 0.96f, 0.85f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 7.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(9.0f * pipScale, 7.0f * pipScale));

            if (ImGui::Begin("##HelaCameraPiPPreview", nullptr, pipFlags)) {
                ImGui::TextColored(ImVec4(0.30f, 0.85f, 1.0f, 1.0f), ICON_FA_CAMERA " %s", selCam->Tag.Tag.c_str());
                ImGui::SameLine(winW - 92.0f * pipScale);
                ImGui::TextDisabled("%.0f° | 16:9", selCam->Camera.FOV);

                unsigned int previewTex = renderer.GetCameraPreviewTexture();
                ImVec2 imgMin = ImGui::GetCursorScreenPos();
                ImVec2 imgMax = ImVec2(imgMin.x + imgW, imgMin.y + imgH);
                if (previewTex != 0 && Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL) {
                    ImGui::Image((ImTextureID)(intptr_t)previewTex, ImVec2(imgW, imgH), ImVec2(0, 1), ImVec2(1, 0));
                } else {
                    ImGui::Dummy(ImVec2(imgW, imgH));
                    ImDrawList* bgDL = ImGui::GetWindowDrawList();
                    bgDL->PushClipRect(imgMin, imgMax, true);

                    const Vec3 cPos = scene->GetWorldPosition(selCam->ID);
                    const float pitchR = ToRadians(selCam->Transform.Rotation.x);
                    const float yawR   = ToRadians(selCam->Transform.Rotation.y);
                    const Vec3 cFwd = Vec3(-std::sin(yawR) * std::cos(pitchR),
                                            std::sin(pitchR),
                                           -std::cos(yawR) * std::cos(pitchR)).Normalized();
                    const Vec3 worldUp = {0.0f, 1.0f, 0.0f};
                    Vec3 cRight = Vec3::Cross(cFwd, worldUp);
                    if (cRight.LengthSquared() < 1e-5f) cRight = {1.0f, 0.0f, 0.0f};
                    else cRight = cRight.Normalized();
                    const Vec3 cUp = Vec3::Cross(cRight, cFwd).Normalized();

                    const float fovRad = ToRadians(std::clamp(selCam->Camera.FOV, 15.0f, 140.0f));
                    const float tanHalfFovY = std::tan(fovRad * 0.5f);
                    const float aspect = imgW / std::max(imgH, 1.0f);
                    const float tanHalfFovX = tanHalfFovY * aspect;

                    auto worldToCam = [&](const Vec3& wp) -> Vec3 {
                        Vec3 d = wp - cPos;
                        return { Vec3::Dot(d, cRight), Vec3::Dot(d, cUp), Vec3::Dot(d, cFwd) };
                    };
                    auto camToScreen = [&](const Vec3& cp) -> ImVec2 {
                        float invZ = 1.0f / std::max(cp.z, 0.08f);
                        float ndcX = (cp.x * invZ) / tanHalfFovX;
                        float ndcY = (cp.y * invZ) / tanHalfFovY;
                        return ImVec2(imgMin.x + (ndcX * 0.5f + 0.5f) * imgW,
                                      imgMin.y + (0.5f - ndcY * 0.5f) * imgH);
                    };
                    auto drawLine3D = [&](const Vec3& a, const Vec3& b, ImU32 col, float thick = 1.0f) {
                        Vec3 ca = worldToCam(a);
                        Vec3 cb = worldToCam(b);
                        const float zNear = 0.12f;
                        if (ca.z < zNear && cb.z < zNear) return;
                        if (ca.z < zNear) {
                            float t = (zNear - ca.z) / (cb.z - ca.z);
                            ca = Vec3::Lerp(ca, cb, t);
                        } else if (cb.z < zNear) {
                            float t = (zNear - cb.z) / (ca.z - cb.z);
                            cb = Vec3::Lerp(cb, ca, t);
                        }
                        bgDL->AddLine(camToScreen(ca), camToScreen(cb), col, thick);
                    };

                    const float tod = renderer.GetTimeOfDay();
                    const float dayT = std::clamp(std::sin((tod - 6.0f) / 12.0f * 3.14159265f), 0.0f, 1.0f);
                    const ImU32 skyTopCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                        std::lerp(0.03f, 0.16f, dayT), std::lerp(0.05f, 0.42f, dayT), std::lerp(0.11f, 0.82f, dayT), 1.0f));
                    const ImU32 skyHorCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                        std::lerp(0.08f, 0.62f, dayT), std::lerp(0.11f, 0.76f, dayT), std::lerp(0.20f, 0.92f, dayT), 1.0f));
                    const ImU32 gndTopCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                        std::lerp(0.06f, 0.24f, dayT), std::lerp(0.08f, 0.28f, dayT), std::lerp(0.07f, 0.20f, dayT), 1.0f));
                    const ImU32 gndBotCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                        std::lerp(0.03f, 0.14f, dayT), std::lerp(0.04f, 0.16f, dayT), std::lerp(0.04f, 0.12f, dayT), 1.0f));

                    const float horizonNdcY = std::sin(pitchR) / std::max(std::cos(pitchR) * tanHalfFovY, 0.05f);
                    const float horizonY = std::clamp(imgMin.y + (0.5f + horizonNdcY * 0.5f) * imgH, imgMin.y, imgMax.y);
                    bgDL->AddRectFilledMultiColor(imgMin, ImVec2(imgMax.x, horizonY), skyTopCol, skyTopCol, skyHorCol, skyHorCol);
                    bgDL->AddRectFilledMultiColor(ImVec2(imgMin.x, horizonY), imgMax, gndTopCol, gndTopCol, gndBotCol, gndBotCol);

                    const float sunAngle = ((tod - 6.0f) / 24.0f) * 2.0f * 3.14159265f;
                    const Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.32f).Normalized();
                    Vec3 sunCam = worldToCam(cPos + sunDir * 100.0f);
                    if (sunCam.z > 0.2f && sunDir.y > -0.1f) {
                        ImVec2 sunScr = camToScreen(sunCam);
                        bgDL->AddCircleFilled(sunScr, 16.0f * pipScale, IM_COL32(255, 225, 140, 65), 20);
                        bgDL->AddCircleFilled(sunScr, 6.5f * pipScale, IM_COL32(255, 248, 215, 235), 16);
                    }

                    Terrain* ter = renderer.GetTerrain();
                    const bool hasTer = (ter && ter->IsInitialized() && scene->HasAnyTerrain());
                    const float gridCenterX = std::round(cPos.x / 4.0f) * 4.0f;
                    const float gridCenterZ = std::round(cPos.z / 4.0f) * 4.0f;
                    auto sampleFloorY = [&](float x, float z) {
                        return hasTer ? ter->GetHeightAt(x, z) : 0.0f;
                    };
                    for (int gz = -8; gz <= 8; ++gz) {
                        float z = gridCenterZ + gz * 3.0f;
                        for (int gx = -8; gx < 8; ++gx) {
                            float x0 = gridCenterX + gx * 3.0f;
                            float x1 = x0 + 3.0f;
                            drawLine3D({x0, sampleFloorY(x0, z), z}, {x1, sampleFloorY(x1, z), z}, IM_COL32(190, 215, 200, 48), 1.0f);
                        }
                    }
                    for (int gx = -8; gx <= 8; ++gx) {
                        float x = gridCenterX + gx * 3.0f;
                        for (int gz = -8; gz < 8; ++gz) {
                            float z0 = gridCenterZ + gz * 3.0f;
                            float z1 = z0 + 3.0f;
                            drawLine3D({x, sampleFloorY(x, z0), z0}, {x, sampleFloorY(x, z1), z1}, IM_COL32(190, 215, 200, 48), 1.0f);
                        }
                    }

                    struct PipBox {
                        Vec3 center;
                        Vec3 halfExt;
                        Vec3 rotDeg;
                        Vec3 color;
                        float distSq;
                    };
                    std::vector<PipBox> boxes;
                    boxes.reserve(scene->GetEntities().size() + 2);

                    for (const auto& ent : scene->GetEntities()) {
                        if (!ent.Tag.Active || ent.ID == selCam->ID) continue;
                        if (!ent.HasMesh && !ent.HasSkeletalMesh) continue;
                        Vec3 wp = (ent.ParentID != 0) ? scene->GetWorldPosition(ent.ID) : ent.Transform.Position;
                        Vec3 scl = ent.Transform.Scale;
                        Vec3 he = { std::max(scl.x * 0.5f, 0.15f), std::max(scl.y * 0.5f, 0.15f), std::max(scl.z * 0.5f, 0.15f) };
                        if (ent.HasMesh && ent.Mesh.Shape == MeshShape::CustomModel) {
                            if (auto mdl = ModelManager::GetOrLoadModel(ent.Mesh.ModelPath)) {
                                const AABB& b = mdl->GetBounds();
                                Vec3 ext = (b.max - b.min) * 0.5f;
                                Vec3 mid = (b.min + b.max) * 0.5f;
                                wp += Vec3(mid.x * scl.x, mid.y * scl.y, mid.z * scl.z);
                                he = { std::max(ext.x * scl.x, 0.2f), std::max(ext.y * scl.y, 0.2f), std::max(ext.z * scl.z, 0.2f) };
                            }
                        }
                        Vec3 col = ent.HasMesh ? ent.Mesh.BaseColor : Vec3{0.75f, 0.78f, 0.82f};
                        float dSq = (wp - cPos).LengthSquared();
                        if (dSq < 180.0f * 180.0f) {
                            boxes.push_back({wp, he, ent.Transform.Rotation, col, dSq});
                        }
                    }

                    Vec3 playerFeet = camera.GetPlayerPosition();
                    Vec3 playerCenter = playerFeet + Vec3{0.0f, 0.90f, 0.0f};
                    boxes.push_back({playerCenter, {0.32f, 0.90f, 0.24f}, {0.0f, 0.0f, 0.0f}, {0.72f, 0.76f, 0.82f}, (playerCenter - cPos).LengthSquared()});

                    std::sort(boxes.begin(), boxes.end(), [](const PipBox& a, const PipBox& b) {
                        return a.distSq > b.distSq;
                    });

                    static const int kFaces[6][4] = {
                        {0, 1, 2, 3}, {4, 7, 6, 5}, {0, 4, 5, 1},
                        {3, 2, 6, 7}, {1, 5, 6, 2}, {0, 3, 7, 4}
                    };
                    static const Vec3 kFaceNormals[6] = {
                        {0, 0, -1}, {0, 0, 1}, {0, -1, 0},
                        {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}
                    };

                    for (const auto& bx : boxes) {
                        const float ry = ToRadians(bx.rotDeg.y);
                        const float cy = std::cos(ry), sy = std::sin(ry);
                        auto rotY = [&](const Vec3& v) -> Vec3 {
                            return { v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy };
                        };
                        const Vec3 hx = bx.halfExt;
                        const Vec3 localC[8] = {
                            {-hx.x, -hx.y, -hx.z}, { hx.x, -hx.y, -hx.z}, { hx.x,  hx.y, -hx.z}, {-hx.x,  hx.y, -hx.z},
                            {-hx.x, -hx.y,  hx.z}, { hx.x, -hx.y,  hx.z}, { hx.x,  hx.y,  hx.z}, {-hx.x,  hx.y,  hx.z}
                        };
                        Vec3 camVerts[8];
                        bool allBehind = true;
                        for (int i = 0; i < 8; ++i) {
                            camVerts[i] = worldToCam(bx.center + rotY(localC[i]));
                            if (camVerts[i].z > 0.15f) allBehind = false;
                        }
                        if (allBehind) continue;

                        for (int f = 0; f < 6; ++f) {
                            const Vec3 v0 = camVerts[kFaces[f][0]];
                            const Vec3 v1 = camVerts[kFaces[f][1]];
                            const Vec3 v2 = camVerts[kFaces[f][2]];
                            const Vec3 v3 = camVerts[kFaces[f][3]];
                            if (v0.z < 0.15f || v1.z < 0.15f || v2.z < 0.15f || v3.z < 0.15f) continue;

                            ImVec2 s0 = camToScreen(v0);
                            ImVec2 s1 = camToScreen(v1);
                            ImVec2 s2 = camToScreen(v2);
                            ImVec2 s3 = camToScreen(v3);

                            float cross2D = (s1.x - s0.x) * (s2.y - s0.y) - (s1.y - s0.y) * (s2.x - s0.x);
                            if (cross2D >= 0.0f) continue;

                            Vec3 wn = rotY(kFaceNormals[f]);
                            float lit = std::clamp(Vec3::Dot(wn, sunDir) * 0.55f + 0.45f, 0.22f, 1.05f);
                            ImU32 fCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                                std::clamp(bx.color.x * lit, 0.0f, 1.0f),
                                std::clamp(bx.color.y * lit, 0.0f, 1.0f),
                                std::clamp(bx.color.z * lit, 0.0f, 1.0f),
                                0.96f));
                            ImVec2 pts[4] = { s0, s1, s2, s3 };
                            bgDL->AddConvexPolyFilled(pts, 4, fCol);
                            bgDL->AddPolyline(pts, 4, IM_COL32(20, 26, 34, 140), ImDrawFlags_Closed, 1.0f);
                        }
                    }

                    bgDL->PopClipRect();
                }

                // Draw cinematic viewfinder guides & REC badge over the live 3D camera feed
                ImDrawList* pipDL = ImGui::GetWindowDrawList();
                pipDL->AddRect(imgMin, imgMax, IM_COL32(70, 195, 255, 140), 3.0f, 0, 1.2f);
                // Rule-of-thirds subtle hairlines
                pipDL->AddLine(ImVec2(imgMin.x + imgW * 0.333f, imgMin.y), ImVec2(imgMin.x + imgW * 0.333f, imgMax.y), IM_COL32(255, 255, 255, 28), 1.0f);
                pipDL->AddLine(ImVec2(imgMin.x + imgW * 0.666f, imgMin.y), ImVec2(imgMin.x + imgW * 0.666f, imgMax.y), IM_COL32(255, 255, 255, 28), 1.0f);
                pipDL->AddLine(ImVec2(imgMin.x, imgMin.y + imgH * 0.333f), ImVec2(imgMax.x, imgMin.y + imgH * 0.333f), IM_COL32(255, 255, 255, 28), 1.0f);
                pipDL->AddLine(ImVec2(imgMin.x, imgMin.y + imgH * 0.666f), ImVec2(imgMax.x, imgMin.y + imgH * 0.666f), IM_COL32(255, 255, 255, 28), 1.0f);
                // Live indicator dot
                pipDL->AddCircleFilled(ImVec2(imgMin.x + 10.0f, imgMin.y + 10.0f), 4.0f, IM_COL32(45, 235, 135, 240));
                pipDL->AddText(ImVec2(imgMin.x + 18.0f, imgMin.y + 3.0f), IM_COL32(220, 245, 255, 220), "LIVE CINE FEED");

                // Quick Controls bar below live image
                if (ImGui::SmallButton(ICON_FA_CAMERA " Pilot")) {
                    m_PilotedCameraEntityID = selCam->ID;
                    camera.SetFlyMode(true);
                    camera.SetPosition(selCam->Transform.Position);
                    camera.SetRotation(-90.0f - selCam->Transform.Rotation.y, selCam->Transform.Rotation.x);
                    ShowStatusMessage("Piloting Camera: " + selCam->Tag.Tag);
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lock Viewport to this Camera Actor (RMB+WASD to aim)");
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " Snap Here")) {
                    selCam->Transform.Position = camera.GetPosition();
                    selCam->Transform.Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                    ShowStatusMessage("Snapped Camera Actor to current Viewport view!");
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(winW - ImGui::GetCursorPosX() - 10.0f * pipScale);
                ImGui::SliderFloat("##PiPFOV", &selCam->Camera.FOV, 20.0f, 120.0f, "FOV %.0f°");
            }
            ImGui::End();
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(2);
        }
    } else {
        renderer.SetPreviewCameraEntityID(0);
        renderer.SetPilotedCameraEntityID(0);
        renderer.SetSelectedCameraEntityID(0);
        m_PilotedCameraEntityID = 0;
    }

    if (m_EasyStudio.active) {
        m_EasyStudio.Draw(scene, renderer, camera, m_McpServer);
    } else if (m_SimpleMode) {
        // Simple Mode: no menu bar, no sidebars - just the game view and one short row of big buttons.
        DrawSimpleTopBar(scene, renderer, camera, audio);
    } else {
        DrawMainMenuBar(renderer, camera, scene);
        DrawLeftSidebar(scene, renderer, camera, deltaTime, audio);
        DrawRightSidebar(scene, camera, deltaTime, &renderer);
        DrawLayoutSplitters(io.DisplaySize.x, io.DisplaySize.y);
    }

    // Interactive Landscape Sculpt & Paint Brush (strictly disabled in Play Mode)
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

    // 3. Draw Unified Viewport Header Ribbon & Diagnostics HUD (Edit/Simulate mode only — Play mode is a clean UMG game canvas!)
    const bool hideEditorChromeInPlay = (scene && scene->GetState() == SceneState::Play) || m_EasyStudio.active;
    if (!hideEditorChromeInPlay) {
        DrawViewportToolbar(viewportX, viewportY, viewportW, viewportH, camera, scene);

        // 4. Draw 3D Dynamic Orientation Compass in Top-Right
        DrawViewportOrientationCompass(viewportX, viewportY, viewportW, viewportH, camera);
    }
    DrawViewportDropTarget(viewportX, viewportY, viewportW, viewportH, camera, scene);
    DrawViewportUICanvases(viewportX, viewportY, viewportW, viewportH, scene, deltaTime);

    // Draw Content Drawer
    if (!m_SimpleMode && !m_EasyStudio.active && m_ShowContentDrawer) {
        DrawContentDrawer(scene, camera, deltaTime, audio);
    }

    // Draw Scene Level Management Dialog
    DrawSceneDialog(scene);

    // Draw Universal 3D Model Importer Modal
    DrawImportModelDialog(scene, camera);

    // Draw About Studio Modal Dialog (Rendered at top-most modal layer)
    DrawAboutDialog();

    // Draw Visual Blueprint Node Graph Canvas (F7)
    if (m_ShowBlueprintCanvas) {
        DrawBlueprintCanvasWindow(scene, audio, renderer.GetParticleSystem());
    }

    // Draw Unreal UMG-Style UI Canvas Designer (F4 / Ctrl+U)
    if (m_ShowUICanvasEditor) {
        DrawUICanvasEditorTab(scene);
    }

    // Draw Cinematic Sequencer Timeline Editor (F8)
    if (m_ShowCutsceneTimelineEditor) {
        DrawCutsceneTimelineEditor(camera, renderer, scene, deltaTime);
    }

    // Simple Mode "Start here" card (follows the viewport, never blocks it in Play mode)
    if (m_SimpleMode && !m_EasyStudio.active) {
        DrawSimpleStartPanel(scene, renderer, camera);
    }

    // Draw Motion Matching Studio & Locomotion Debugger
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

    // Draw Interactive AI Co-Director (Gemini API + Antigravity MCP) Window
    if (m_ShowAICoDirectorWindow) {
        DrawAICoDirectorWindow(scene, camera);
    }

}

void EditorLayer::EndFrame() {
    ImGui::Render();
    if (!m_UsingDX12ImGuiBackend) {
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}

void EditorLayer::ReplayLastFrameUI() {
    if (!m_UsingDX12ImGuiBackend) {
        if (ImDrawData* drawData = ImGui::GetDrawData()) {
            ImGui_ImplOpenGL3_RenderDrawData(drawData);
        }
    }
}

bool EditorLayer::SwitchImGuiRendererBackend(bool toDX12, bool alreadyShutdownDX12) {
    ImGuiIO& io = ImGui::GetIO();
    if (toDX12) {
        if (m_UsingDX12ImGuiBackend) return true;
        auto* rhiDev = Hela::RHI::RHIManager::Get().GetDevice();
        if (!rhiDev) return false;

        if (io.BackendRendererUserData != nullptr) {
            ImGui_ImplOpenGL3_Shutdown();
        }
        io.Fonts->SetTexID(0);
        if (!rhiDev->InitImGuiBackend()) {
            if (glfwGetCurrentContext() != nullptr) {
                ImGui_ImplOpenGL3_Init("#version 330");
            }
            m_UsingDX12ImGuiBackend = false;
            return false;
        }
        m_UsingDX12ImGuiBackend = true;
        if (rhiDev->GetAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
            m_PreferredGraphicsAPI = "Vulkan";
        } else {
            m_PreferredGraphicsAPI = "DirectX12";
        }
        SaveEngineSettings("hela_settings.ini");
        return true;
    }

    if (!m_UsingDX12ImGuiBackend) return true;
    if (!alreadyShutdownDX12 && io.BackendRendererUserData != nullptr) {
        auto* rhiDev = Hela::RHI::RHIManager::Get().GetDevice();
        if (rhiDev && rhiDev->GetAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
            ImGui_ImplVulkan_Shutdown();
        } else {
            ImGui_ImplDX12_Shutdown();
        }
    }
    io.Fonts->SetTexID(0);
    if (glfwGetCurrentContext() == nullptr || !ImGui_ImplOpenGL3_Init("#version 330")) {
        return false;
    }
    m_UsingDX12ImGuiBackend = false;
    m_PreferredGraphicsAPI = "OpenGL";
    SaveEngineSettings("hela_settings.ini");
    return true;
}

void EditorLayer::SaveEngineSettings(const std::string& path) {
    const std::string resolvedPath = GetWritableDataPath(path);
    std::ofstream out(resolvedPath, std::ios::trunc);
    if (!out.is_open()) return;
    out << "[Settings]\n";
    out << "Language=" << Hela::Localization::Get().GetLanguage() << "\n";
    out << "Quality=" << m_GraphicsQualityIndex << "\n";
    out << "GraphicsAPI=" << m_PreferredGraphicsAPI << "\n";
    out << "VSync=" << (m_VSyncSetting ? "1" : "0") << "\n";
    out << "TargetFPS=" << m_TargetFPS << "\n";
    out << "MuteInEditor=" << (m_MuteInEditor ? "1" : "0") << "\n";
    out << "MasterVolume=" << m_MasterVolumeSetting << "\n";
    out << "SFXVolume=" << m_SFXVolumeSetting << "\n";
    out << "MusicVolume=" << m_MusicVolumeSetting << "\n";
    out << "MouseSensitivity=" << m_MouseSensitivitySetting << "\n";
    out << "InvertY=" << (m_InvertYSetting ? "1" : "0") << "\n";
    out << "SimpleMode=" << (m_SimpleMode ? "1" : "0") << "\n";
    if (m_ActiveRenderer && m_ActiveRenderer->GetFSRSystem()) {
        auto* fsr = m_ActiveRenderer->GetFSRSystem();
        out << "FSREnabled=" << (fsr->IsEnabled() ? "1" : "0") << "\n";
        out << "FSRQuality=" << static_cast<int>(fsr->GetQualityMode()) << "\n";
        out << "FSRSharpness=" << fsr->GetSharpness() << "\n";
        out << "FSRFrameGen=" << (fsr->IsFrameGenerationEnabled() ? "1" : "0") << "\n";
    } else {
        out << "FSREnabled=" << (m_FSREnabledSetting ? "1" : "0") << "\n";
        out << "FSRQuality=" << m_FSRQualitySetting << "\n";
        out << "FSRSharpness=" << m_FSRSharpnessSetting << "\n";
        out << "FSRFrameGen=" << (m_FSRFrameGenSetting ? "1" : "0") << "\n";
    }
    if (m_Sketchfab && m_Sketchfab->HasApiToken()) {
        out << "SketchfabApiToken=" << m_Sketchfab->GetApiToken() << "\n";
    }
    if (m_Fab && m_Fab->HasApiToken()) {
        out << "FabApiToken=" << m_Fab->GetApiToken() << "\n";
    }
}

void EditorLayer::LoadEngineSettings(const std::string& path, Renderer3D* renderer, AudioEngine* audio, Camera3D* camera) {
    const std::string resolvedPath = GetReadableDataPath(path);
    std::ifstream in(resolvedPath);
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if (k == "Language") {
            Hela::Localization::Get().SetLanguage(v);
        } else if (k == "Quality") {
            try {
                m_GraphicsQualityIndex = std::stoi(v);
                if (renderer) {
                    if (m_GraphicsQualityIndex == 0) renderer->ApplyQualityPreset("low");
                    else if (m_GraphicsQualityIndex == 1) renderer->ApplyQualityPreset("medium");
                    else if (m_GraphicsQualityIndex == 2) renderer->ApplyQualityPreset("high");
                    else renderer->ApplyQualityPreset("ultra");
                }
            } catch (...) {}
        } else if (k == "GraphicsAPI") {
            if (!v.empty() && v.back() == '\r') v.pop_back();
            if (v == "DirectX12") m_PreferredGraphicsAPI = "DirectX12";
            else if (v == "Vulkan") m_PreferredGraphicsAPI = "Vulkan";
            else m_PreferredGraphicsAPI = "OpenGL";
        } else if (k == "VSync") {
            m_VSyncSetting = (v == "1");
            if (m_Window && glfwGetCurrentContext() != nullptr) {
                glfwSwapInterval(m_VSyncSetting ? 1 : 0);
            }
            Hela::RHI::RHIManager::Get().SetVSync(m_VSyncSetting);
        } else if (k == "TargetFPS") {
            try { m_TargetFPS = std::stoi(v); } catch (...) {}
        } else if (k == "MuteInEditor") {
            m_MuteInEditor = (v == "1");
        } else if (k == "MasterVolume") {
            try {
                m_MasterVolumeSetting = std::stof(v);
                if (audio) audio->SetMasterVolume(m_MasterVolumeSetting);
            } catch (...) {}
        } else if (k == "SFXVolume") {
            try {
                m_SFXVolumeSetting = std::stof(v);
                if (audio) audio->SetSFXVolume(m_SFXVolumeSetting);
            } catch (...) {}
        } else if (k == "MusicVolume") {
            try {
                m_MusicVolumeSetting = std::stof(v);
                if (audio) audio->SetAmbianceVolume(m_MusicVolumeSetting);
            } catch (...) {}
        } else if (k == "MouseSensitivity") {
            try {
                m_MouseSensitivitySetting = std::stof(v);
                if (camera) camera->SetSensitivity(m_MouseSensitivitySetting);
            } catch (...) {}
        } else if (k == "InvertY") {
            m_InvertYSetting = (v == "1");
            if (camera) camera->SetInvertY(m_InvertYSetting);
        } else if (k == "SimpleMode") {
            m_SimpleMode = (v == "1");
        } else if (k == "FSREnabled") {
            m_FSREnabledSetting = (v == "1");
            if (!std::getenv("HELA_FSR")) {
                m_FSRSettingsLoaded = true;
                if (renderer && renderer->GetFSRSystem()) {
                    renderer->GetFSRSystem()->SetEnabled(m_FSREnabledSetting);
                }
            }
        } else if (k == "FSRQuality") {
            try {
                m_FSRQualitySetting = std::stoi(v);
                if (!std::getenv("HELA_FSR")) {
                    m_FSRSettingsLoaded = true;
                    if (renderer && renderer->GetFSRSystem() && m_FSRQualitySetting >= 1 && m_FSRQualitySetting <= 5) {
                        renderer->GetFSRSystem()->SetQualityMode(static_cast<FSR3QualityMode>(m_FSRQualitySetting));
                    }
                }
            } catch (...) {}
        } else if (k == "FSRSharpness") {
            try {
                m_FSRSharpnessSetting = std::stof(v);
                m_FSRSettingsLoaded = true;
                if (renderer && renderer->GetFSRSystem()) {
                    renderer->GetFSRSystem()->SetSharpness(m_FSRSharpnessSetting);
                }
            } catch (...) {}
        } else if (k == "FSRFrameGen") {
            m_FSRFrameGenSetting = (v == "1");
            m_FSRSettingsLoaded = true;
            if (renderer && renderer->GetFSRSystem()) {
                renderer->GetFSRSystem()->SetEnableFrameGeneration(m_FSRFrameGenSetting);
            }
        } else if (k == "SketchfabApiToken") {
            if (m_Sketchfab) m_Sketchfab->SetApiToken(v);
        } else if (k == "FabApiToken") {
            if (m_Fab) m_Fab->SetApiToken(v);
        }
    }
}

void EditorLayer::Shutdown() {
    if (m_RealityPipeline) {
        m_RealityPipeline->Cancel();
        m_RealityPipeline.reset();
    }
    ReleaseRealityPreviewTextures();
    SaveEngineSettings("hela_settings.ini");
    if (m_UsingDX12ImGuiBackend) {
        if (ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().BackendRendererUserData != nullptr) {
            if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
                ImGui_ImplVulkan_Shutdown();
            } else {
                ImGui_ImplDX12_Shutdown();
            }
        }
        m_UsingDX12ImGuiBackend = false;
    } else if (ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().BackendRendererUserData != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
    }
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}


} // namespace Hela
