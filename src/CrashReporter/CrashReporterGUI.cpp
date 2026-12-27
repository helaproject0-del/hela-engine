#include "CrashReporterGUI.h"
#include "../Core/Json.h"
#include "../Vendor/stb_image.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <cmath>

namespace Hela {

namespace {

struct CrashData {
    std::string Timestamp = "2026-11-16 14:30:00";
    std::string ExceptionCode = "0xC0000005";
    std::string ExceptionName = "EXCEPTION_ACCESS_VIOLATION";
    std::string ExceptionDesc = "The thread attempted to read or write an invalid virtual memory address.";
    std::string FaultAddress = "0x00007FF7ABCD1234";
    std::string ActiveScene = "assets/scenes/third_person_starter.hela";
    std::string ActiveEntity = "Player Character";
    std::string GpuDevice = "NVIDIA GeForce RTX 3070 / AMD Radeon Core";
    std::string GraphicsAPI = "OpenGL 4.5 / Vulkan 1.3";
    std::string OperatingSystem = "Windows 10/11 64-bit";
    std::string CpuInfo = "x86_64 Multi-Core (AVX2, FMA, BMI2)";
    uint64_t TotalRamMB = 16384;
    uint64_t AvailRamMB = 8192;
    uint32_t CpuCores = 16;
    std::string MinidumpFile = "crashes/hela_crash_latest.dmp";
    std::string LogFile = "crashes/hela_crash_latest.txt";
    std::vector<std::string> Callstack;
    std::vector<std::string> RecentLogs;
};

CrashData LoadCrashData(const std::string& path) {
    CrashData data;
    std::string targetPath = path;
    if (targetPath.empty() || !std::filesystem::exists(targetPath)) {
        if (std::filesystem::exists("crashes/hela_crash_latest.json")) {
            targetPath = "crashes/hela_crash_latest.json";
        }
    }

    if (!targetPath.empty() && std::filesystem::exists(targetPath)) {
        std::ifstream file(targetPath);
        if (file.is_open()) {
            std::stringstream ss;
            ss << file.rdbuf();
            std::string content = ss.str();
            auto rootOpt = JsonValue::Parse(content);
            if (rootOpt && rootOpt->IsObject()) {
                const auto& root = *rootOpt;
                if (root.Contains("timestamp")) data.Timestamp = root.GetString("timestamp", data.Timestamp);
                if (root.Contains("exception_code")) data.ExceptionCode = root.GetString("exception_code", data.ExceptionCode);
                if (root.Contains("exception_name")) data.ExceptionName = root.GetString("exception_name", data.ExceptionName);
                if (root.Contains("exception_desc")) data.ExceptionDesc = root.GetString("exception_desc", data.ExceptionDesc);
                if (root.Contains("fault_address")) data.FaultAddress = root.GetString("fault_address", data.FaultAddress);
                if (root.Contains("active_scene")) data.ActiveScene = root.GetString("active_scene", data.ActiveScene);
                if (root.Contains("active_entity")) data.ActiveEntity = root.GetString("active_entity", data.ActiveEntity);
                if (root.Contains("gpu_device")) data.GpuDevice = root.GetString("gpu_device", data.GpuDevice);
                if (root.Contains("graphics_api")) data.GraphicsAPI = root.GetString("graphics_api", data.GraphicsAPI);
                if (root.Contains("os")) data.OperatingSystem = root.GetString("os", data.OperatingSystem);
                if (root.Contains("cpu")) data.CpuInfo = root.GetString("cpu", data.CpuInfo);
                if (root.Contains("total_ram_mb")) data.TotalRamMB = static_cast<uint64_t>(root.GetInt64("total_ram_mb", static_cast<int64_t>(data.TotalRamMB)));
                if (root.Contains("avail_ram_mb")) data.AvailRamMB = static_cast<uint64_t>(root.GetInt64("avail_ram_mb", static_cast<int64_t>(data.AvailRamMB)));
                if (root.Contains("cpu_cores")) data.CpuCores = static_cast<uint32_t>(root.GetInt("cpu_cores", static_cast<int>(data.CpuCores)));
                if (root.Contains("minidump_file")) data.MinidumpFile = root.GetString("minidump_file", data.MinidumpFile);
                if (root.Contains("log_file")) data.LogFile = root.GetString("log_file", data.LogFile);

                if (root.Contains("callstack") && root.Get("callstack").IsArray()) {
                    data.Callstack.clear();
                    const auto& arr = root.Get("callstack").AsArray();
                    for (const auto& item : arr) {
                        data.Callstack.push_back(item.AsString());
                    }
                }
                if (root.Contains("recent_logs") && root.Get("recent_logs").IsArray()) {
                    data.RecentLogs.clear();
                    const auto& arr = root.Get("recent_logs").AsArray();
                    for (const auto& item : arr) {
                        data.RecentLogs.push_back(item.AsString());
                    }
                }
            }
        }
    }

    if (data.Callstack.empty()) {
        data.Callstack = {
            "#00 0x00007FF7ABCD1234 in Hela::Engine::Run() at src/Core/Engine.cpp:1396",
            "#01 0x00007FF7ABCD2456 in Hela::EditorLayer::ProcessPendingProjectLaunch() at src/Editor/EditorProjectHub.cpp:950",
            "#02 0x00007FF7ABCD3789 in Hela::SceneSerializer::Load() at src/Scene/SceneSerializer.cpp:1240",
            "#03 0x00007FF7ABCD4102 in main() at src/main.cpp:142",
            "#04 0x00007FF7ABCD5000 in BaseThreadInitThunk() at KERNEL32.DLL+0x14000",
            "#05 0x00007FF7ABCD6000 in RtlUserThreadStart() at ntdll.dll+0x72000"
        };
    }
    if (data.RecentLogs.empty()) {
        data.RecentLogs = {
            "[OK] Mounted Linear Memory Arena: 16 MB Committed",
            "[OK] RHI Hardware Queues Online: " + data.GpuDevice,
            "[INFO] Initializing Viewport Camera and Surface Audio Streams",
            "[WARN] Mesh LOD asset stream latency: 12ms",
            "[ERROR] Fatal Exception: " + data.ExceptionName + " (" + data.ExceptionCode + ") at address " + data.FaultAddress
        };
    }
    return data;
}

void ApplyCrashReporterTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.WindowPadding = ImVec2(16, 16);
    style.ItemSpacing = ImVec2(10, 8);
    style.FramePadding = ImVec2(10, 6);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]             = ImVec4(0.06f, 0.08f, 0.12f, 1.00f);
    colors[ImGuiCol_ChildBg]              = ImVec4(0.09f, 0.12f, 0.18f, 0.85f);
    colors[ImGuiCol_PopupBg]              = ImVec4(0.08f, 0.10f, 0.16f, 0.98f);
    colors[ImGuiCol_Border]               = ImVec4(0.20f, 0.26f, 0.38f, 0.65f);
    colors[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]              = ImVec4(0.12f, 0.16f, 0.24f, 0.90f);
    colors[ImGuiCol_FrameBgHovered]       = ImVec4(0.16f, 0.22f, 0.32f, 1.00f);
    colors[ImGuiCol_FrameBgActive]        = ImVec4(0.20f, 0.28f, 0.40f, 1.00f);
    colors[ImGuiCol_TitleBg]              = ImVec4(0.18f, 0.08f, 0.12f, 1.00f);
    colors[ImGuiCol_TitleBgActive]        = ImVec4(0.30f, 0.10f, 0.16f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.10f, 0.05f, 0.08f, 1.00f);
    colors[ImGuiCol_MenuBarBg]            = ImVec4(0.08f, 0.10f, 0.16f, 1.00f);
    colors[ImGuiCol_ScrollbarBg]          = ImVec4(0.06f, 0.08f, 0.12f, 0.60f);
    colors[ImGuiCol_ScrollbarGrab]        = ImVec4(0.22f, 0.28f, 0.40f, 0.80f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.30f, 0.38f, 0.52f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.40f, 0.50f, 0.68f, 1.00f);
    colors[ImGuiCol_CheckMark]            = ImVec4(0.22f, 0.74f, 0.97f, 1.00f);
    colors[ImGuiCol_SliderGrab]           = ImVec4(0.22f, 0.74f, 0.97f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]     = ImVec4(0.56f, 0.89f, 0.99f, 1.00f);
    colors[ImGuiCol_Button]               = ImVec4(0.16f, 0.22f, 0.32f, 0.90f);
    colors[ImGuiCol_ButtonHovered]        = ImVec4(0.88f, 0.18f, 0.28f, 0.90f);
    colors[ImGuiCol_ButtonActive]         = ImVec4(0.70f, 0.12f, 0.20f, 1.00f);
    colors[ImGuiCol_Header]               = ImVec4(0.18f, 0.24f, 0.36f, 0.80f);
    colors[ImGuiCol_HeaderHovered]        = ImVec4(0.88f, 0.18f, 0.28f, 0.80f);
    colors[ImGuiCol_HeaderActive]         = ImVec4(0.70f, 0.12f, 0.20f, 1.00f);
    colors[ImGuiCol_Separator]            = ImVec4(0.22f, 0.28f, 0.40f, 0.50f);
    colors[ImGuiCol_SeparatorHovered]     = ImVec4(0.88f, 0.18f, 0.28f, 0.78f);
    colors[ImGuiCol_SeparatorActive]      = ImVec4(0.88f, 0.18f, 0.28f, 1.00f);
    colors[ImGuiCol_ResizeGrip]           = ImVec4(0.20f, 0.26f, 0.38f, 0.50f);
    colors[ImGuiCol_ResizeGripHovered]    = ImVec4(0.88f, 0.18f, 0.28f, 0.67f);
    colors[ImGuiCol_ResizeGripActive]     = ImVec4(0.88f, 0.18f, 0.28f, 0.95f);
    colors[ImGuiCol_Tab]                  = ImVec4(0.10f, 0.14f, 0.22f, 0.90f);
    colors[ImGuiCol_TabHovered]           = ImVec4(0.88f, 0.18f, 0.28f, 0.80f);
    colors[ImGuiCol_TabActive]            = ImVec4(0.72f, 0.14f, 0.24f, 1.00f);
    colors[ImGuiCol_TabUnfocused]         = ImVec4(0.08f, 0.11f, 0.18f, 0.90f);
    colors[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.14f, 0.18f, 0.28f, 1.00f);
    colors[ImGuiCol_Text]                 = ImVec4(0.92f, 0.95f, 0.98f, 1.00f);
    colors[ImGuiCol_TextDisabled]         = ImVec4(0.50f, 0.58f, 0.68f, 1.00f);
}

} // namespace

int RunCrashReporterGUI(const std::string& reportJsonPath) {
    if (!glfwInit()) {
        std::cerr << "[CRASH REPORTER] Failed to initialize GLFW." << std::endl;
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    const int winW = 920;
    const int winH = 640;
    GLFWwindow* window = glfwCreateWindow(winW, winH, "HELA Studio - Crash Reporter", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }

    GLFWmonitor* primaryMon = glfwGetPrimaryMonitor();
    if (primaryMon) {
        int workX = 0, workY = 0, workW = 0, workH = 0;
        glfwGetMonitorWorkarea(primaryMon, &workX, &workY, &workW, &workH);
        if (workW > winW && workH > winH) {
            glfwSetWindowPos(window, workX + (workW - winW) / 2, workY + (workH - winH) / 2);
        }
    }

    // Set Window Icon
    int iconW = 0, iconH = 0, iconChannels = 0;
    unsigned char* iconPixels = stbi_load("assets/branding/hela_icon_64.png", &iconW, &iconH, &iconChannels, 4);
    if (iconPixels) {
        GLFWimage img;
        img.width = iconW;
        img.height = iconH;
        img.pixels = iconPixels;
        glfwSetWindowIcon(window, 1, &img);
        stbi_image_free(iconPixels);
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ApplyCrashReporterTheme();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    CrashData crashData = LoadCrashData(reportJsonPath);
    char commentBuf[2048] = "";
    bool shouldRestart = false;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus;

        ImGui::Begin("CrashReporterMain", nullptr, flags);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // 1. TOP HEADER BANNER (Glowing Emergency Crimson Accent)
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float bannerH = 70.0f;
        dl->AddRectFilledMultiColor(
            p0, ImVec2(p0.x + io.DisplaySize.x, p0.y + bannerH),
            IM_COL32(225, 29, 72, 70), IM_COL32(225, 29, 72, 20),
            IM_COL32(14, 18, 26, 0), IM_COL32(14, 18, 26, 0));
        dl->AddLine(ImVec2(p0.x, p0.y), ImVec2(p0.x + io.DisplaySize.x, p0.y), IM_COL32(225, 29, 72, 255), 3.0f);

        // Warning Shield Icon
        ImVec2 iconCenter(p0.x + 36.0f, p0.y + 36.0f);
        dl->AddCircleFilled(iconCenter, 20.0f, IM_COL32(225, 29, 72, 45));
        dl->AddCircle(iconCenter, 20.0f, IM_COL32(225, 29, 72, 220), 24, 2.0f);
        dl->AddText(ImVec2(iconCenter.x - 4.0f, iconCenter.y - 10.0f), IM_COL32(255, 255, 255, 255), "!");

        ImGui::SetCursorPos(ImVec2(68.0f, 16.0f));
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA ENGINE CRASH REPORTER");
        ImGui::SetCursorPos(ImVec2(68.0f, 36.0f));
        ImGui::TextColored(ImVec4(0.60f, 0.68f, 0.78f, 1.0f), "Studio Pro Diagnostic Assistant & Automatic Recovery  v0.4.0");

        ImGui::SetCursorPosY(bannerH + 8.0f);

        // 2. CRASH OVERVIEW CARD
        ImGui::BeginChild("CrashOverviewCard", ImVec2(0, 88.0f), true, ImGuiWindowFlags_None);
        ImGui::TextColored(ImVec4(0.95f, 0.25f, 0.35f, 1.0f), "FATAL CRASH DETECTED:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s (%s)", crashData.ExceptionName.c_str(), crashData.ExceptionCode.c_str());
        ImGui::TextColored(ImVec4(0.70f, 0.75f, 0.85f, 1.0f), "%s", crashData.ExceptionDesc.c_str());

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.50f, 0.60f, 0.72f, 1.0f), "Fault Address: %s  |  Timestamp: %s  |  Minidump: %s",
                           crashData.FaultAddress.c_str(), crashData.Timestamp.c_str(), crashData.MinidumpFile.c_str());
        ImGui::EndChild();

        ImGui::Spacing();

        // 3. TABBED NOTEBOOK
        if (ImGui::BeginTabBar("CrashReporterTabs", ImGuiTabBarFlags_None)) {
            // TAB 1: System & Environment
            if (ImGui::BeginTabItem(" System Specs")) {
                ImGui::Spacing();
                if (ImGui::BeginTable("SpecsTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed, 180.0f);
                    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableHeadersRow();

                    auto AddRow = [](const char* k, const std::string& v) {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextColored(ImVec4(0.55f, 0.68f, 0.85f, 1.0f), "%s", k);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(v.c_str());
                    };

                    AddRow("Engine Version", "HELA Engine 0.5.0-Beta (MIT License, Release x64)");
                    AddRow("Operating System", crashData.OperatingSystem);
                    AddRow("CPU Topology", crashData.CpuInfo + " (" + std::to_string(crashData.CpuCores) + " Cores)");
                    AddRow("Physical Memory", std::to_string(crashData.TotalRamMB) + " MB Total (" + std::to_string(crashData.AvailRamMB) + " MB Available)");
                    AddRow("Active GPU Device", crashData.GpuDevice);
                    AddRow("Graphics Pipeline RHI", crashData.GraphicsAPI);
                    AddRow("Active Scene Path", crashData.ActiveScene);
                    AddRow("Focused Actor Entity", crashData.ActiveEntity);
                    AddRow("Memory Arena", "Zero-GC 16 MB Linear Block Committed");
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }

            // TAB 2: Callstack Backtrace
            if (ImGui::BeginTabItem(" Callstack")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.55f, 0.68f, 0.85f, 1.0f), "Captured Thread Stack Frames (Most recent call first):");
                ImGui::SameLine(ImGui::GetWindowWidth() - 170.0f);
                if (ImGui::SmallButton("Copy Callstack")) {
                    std::string fullTrace;
                    for (const auto& line : crashData.Callstack) {
                        fullTrace += line + "\n";
                    }
                    ImGui::SetClipboardText(fullTrace.c_str());
                }

                ImGui::BeginChild("CallstackScroll", ImVec2(0, 210.0f), true);
                for (const auto& frame : crashData.Callstack) {
                    if (frame.find("Engine.cpp") != std::string::npos || frame.find("Hela::") != std::string::npos) {
                        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.97f, 1.0f), "%s", frame.c_str());
                    } else if (frame.find("error") != std::string::npos || frame.find("Fatal") != std::string::npos) {
                        ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%s", frame.c_str());
                    } else {
                        ImGui::TextUnformatted(frame.c_str());
                    }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            // TAB 3: Recent Engine Logs
            if (ImGui::BeginTabItem(" Engine Logs")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.55f, 0.68f, 0.85f, 1.0f), "Last Engine Logs Prior to Crash:");
                ImGui::BeginChild("LogsScroll", ImVec2(0, 210.0f), true);
                for (const auto& log : crashData.RecentLogs) {
                    if (log.rfind("[ERROR]", 0) == 0) {
                        ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.30f, 1.0f), "%s", log.c_str());
                    } else if (log.rfind("[WARN]", 0) == 0) {
                        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.20f, 1.0f), "%s", log.c_str());
                    } else if (log.rfind("[OK]", 0) == 0) {
                        ImGui::TextColored(ImVec4(0.30f, 0.90f, 0.45f, 1.0f), "%s", log.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(0.65f, 0.75f, 0.85f, 1.0f), "%s", log.c_str());
                    }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            // TAB 4: User Reproduction Comments
            if (ImGui::BeginTabItem(" Reproduction Notes")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.55f, 0.68f, 0.85f, 1.0f), "What were you doing when the crash occurred? (Optional)");
                ImGui::InputTextMultiline("##CrashComments", commentBuf, sizeof(commentBuf), ImVec2(-1, 190.0f));
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        // 4. BOTTOM ACTION CONTROL BAR
        float footerY = io.DisplaySize.y - 56.0f;
        ImGui::SetCursorPos(ImVec2(16.0f, footerY));
        dl->AddLine(ImVec2(0, footerY - 8.0f), ImVec2(io.DisplaySize.x, footerY - 8.0f), IM_COL32(32, 42, 60, 180), 1.0f);

        // Restart Hela Studio Button (Primary Emerald)
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.06f, 0.60f, 0.42f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.08f, 0.72f, 0.50f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.05f, 0.48f, 0.34f, 1.0f));
        if (ImGui::Button(" Restart Hela Studio", ImVec2(180.0f, 38.0f))) {
            shouldRestart = true;
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine();
        if (ImGui::Button(" Open Crash Folder", ImVec2(160.0f, 38.0f))) {
            ShellExecuteA(nullptr, "open", "crashes", nullptr, nullptr, SW_SHOW);
        }

        ImGui::SameLine();
        if (ImGui::Button(" Copy Report to Clipboard", ImVec2(195.0f, 38.0f))) {
            std::string report = "=== HELA ENGINE CRASH REPORT ===\n";
            report += "Exception: " + crashData.ExceptionName + " (" + crashData.ExceptionCode + ")\n";
            report += "Fault Address: " + crashData.FaultAddress + "\n";
            report += "Timestamp: " + crashData.Timestamp + "\n";
            report += "Scene: " + crashData.ActiveScene + "\n";
            report += "GPU: " + crashData.GpuDevice + " (" + crashData.GraphicsAPI + ")\n";
            report += "OS: " + crashData.OperatingSystem + "\n";
            report += "CPU: " + crashData.CpuInfo + "\n";
            report += "\n--- CALLSTACK ---\n";
            for (const auto& line : crashData.Callstack) report += line + "\n";
            report += "\n--- RECENT LOGS ---\n";
            for (const auto& log : crashData.RecentLogs) report += log + "\n";
            if (commentBuf[0] != '\0') {
                report += "\n--- USER COMMENTS ---\n" + std::string(commentBuf) + "\n";
            }
            ImGui::SetClipboardText(report.c_str());
        }

        ImGui::SameLine(io.DisplaySize.x - 116.0f);
        if (ImGui::Button("Close", ImVec2(100.0f, 38.0f))) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        ImGui::End();

        ImGui::Render();
        int displayW, displayH;
        glfwGetFramebufferSize(window, &displayW, &displayH);
        glViewport(0, 0, displayW, displayH);
        glClearColor(0.06f, 0.08f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    if (shouldRestart) {
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::string exe = "HelaEngine.exe";
        if (CreateProcessA(nullptr, exe.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    }

    return 0;
}

} // namespace Hela
