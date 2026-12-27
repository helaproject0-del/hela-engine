#include "CrashHandler.h"
#include "CrashReporter/CrashReporterGUI.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "FilamentBridge/FilamentRunner.h"

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <cstring>
#include <cstdlib>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>

#if defined(_WIN32)
// Laptop Dual-GPU Selection Exports: Force high-performance discrete GPU (NVIDIA / AMD) on laptops
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--crash-reporter") == 0 || std::strcmp(argv[i], "-crash-reporter") == 0) {
            std::string reportPath = (i + 1 < argc) ? argv[i + 1] : "";
            return Hela::RunCrashReporterGUI(reportPath);
        }
    }

    Hela::InstallCrashHandler(); // Capture any crash into a .dmp before anything else runs

#if defined(_WIN32)
    // Detach and close the CMD terminal window unless explicitly asked for via --console
    bool keepConsole = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--console") == 0 || std::strcmp(argv[i], "-console") == 0 || std::strcmp(argv[i], "-c") == 0) {
            keepConsole = true;
            break;
        }
    }
    if (!keepConsole) {
        FreeConsole();
    }

    // High-DPI Awareness for crisp rendering and accurate mouse input on laptops (125%, 150%, 200% scaling)
#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    #define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((DPI_AWARENESS_CONTEXT)-4)
#endif
    typedef BOOL(WINAPI* PFN_SetProcessDpiAwarenessContext)(DPI_AWARENESS_CONTEXT);
    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        auto pSetDpi = (PFN_SetProcessDpiAwarenessContext)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
        if (pSetDpi) {
            pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        } else {
            SetProcessDPIAware();
        }
    }
#endif

    // Resolve all bundled assets relative to the installed executable, even when
    // it is launched from a shortcut, build/ subdirectory, or another working directory.
    std::vector<wchar_t> executablePath(32768, L'\0');
    const DWORD pathLength = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
    if (pathLength > 0 && pathLength < executablePath.size()) {
        std::filesystem::path workingDir =
            std::filesystem::path(std::wstring(executablePath.data(), pathLength)).parent_path();
        if ((!std::filesystem::exists(workingDir / "assets" / "models") || workingDir.filename() == "build") &&
            workingDir.has_parent_path() &&
            std::filesystem::exists(workingDir.parent_path() / "assets")) {
            workingDir = workingDir.parent_path();
        }
        SetCurrentDirectoryW(workingDir.c_str());
    }

    bool isGameMode = false;
    bool isDemoMode = false;
    bool isRecordDemo = false;
    bool isStoryMode = false;
    bool isRecordStory = false;
    bool mTLOUMode = false;
    bool isSerendibMode = false;
    bool isHighlandsMode = false;
    bool isHybridMode = false;
    bool isFilamentMode = false;
    std::string customScenePath = "";
    bool isPackagedGame = std::filesystem::exists("game.manifest") || std::filesystem::exists("game.cfg");
    if (isPackagedGame) {
        isGameMode = true;
    }
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.size() >= 5 && arg.rfind(".hela") == arg.size() - 5) {
            customScenePath = arg;
        } else if (arg == "--game" || arg == "-game" || arg == "-g" || arg == "--play" || arg == "-play") {
            isGameMode = true;
        } else if (arg == "--story" || arg == "-story") {
            isStoryMode = true;
        } else if (arg == "--record-story" || arg == "-record-story") {
            isRecordStory = true;
            isStoryMode = true;
        } else if (arg == "--record-demo" || arg == "-record-demo" || arg == "--record" || arg == "-record") {
            isRecordDemo = true;
            isDemoMode = true;
        } else if (arg == "--demo" || arg == "-demo") {
            isDemoMode = true;
        } else if (arg == "--survival" || arg == "-survival" || arg == "--ashes" || arg == "--tlou" || arg == "-tlou") {
            isStoryMode = true;
            mTLOUMode = true;
        } else if (arg == "--serendib" || arg == "-serendib") {
            isStoryMode = true;
            isSerendibMode = true;
        } else if (arg == "--highlands" || arg == "-highlands") {
            isStoryMode = true;
            isHighlandsMode = true;
        } else if (arg == "--hybrid" || arg == "-hybrid" || arg == "--gaussian" || arg == "-gaussian") {
            isHybridMode = true;
        } else if (arg == "--seed" && i + 1 < argc) {
            _putenv(("HELA_HIGHLANDS_SEED=" + std::string(argv[i + 1])).c_str());
            ++i;
        } else if (arg.rfind("--seed=", 0) == 0) {
            _putenv(("HELA_HIGHLANDS_SEED=" + arg.substr(7)).c_str());
        } else if (arg == "--quality" && i + 1 < argc) {
            _putenv(("HELA_QUALITY=" + std::string(argv[i + 1])).c_str());
            ++i;
        } else if (arg.rfind("--quality=", 0) == 0) {
            _putenv(("HELA_QUALITY=" + arg.substr(10)).c_str());
        } else if (arg == "--fsr" && i + 1 < argc) {
            _putenv(("HELA_FSR=" + std::string(argv[i + 1])).c_str());
            ++i;
        } else if (arg.rfind("--fsr=", 0) == 0) {
            _putenv(("HELA_FSR=" + arg.substr(6)).c_str());
        } else if (arg == "--record-tlou" || arg == "-record-tlou") {
            isRecordStory = true;
            isStoryMode = true;
            mTLOUMode = true;
        } else if (arg == "--vulkan" || arg == "-vulkan" || arg == "--vk" || arg == "-vk") {
            _putenv("HELA_FORCE_API=Vulkan");
        } else if (arg == "--dx12" || arg == "-dx12" || arg == "--d3d12" || arg == "-d3d12") {
            _putenv("HELA_FORCE_API=DirectX12");
        } else if (arg == "--opengl" || arg == "-opengl" || arg == "--gl") {
            _putenv("HELA_FORCE_API=OpenGL");
        } else if (arg == "--filament" || arg == "-filament") {
            isFilamentMode = true;
        } else if (arg == "--easy-studio" || arg == "-easy-studio") {
            _putenv("HELA_EASY_STUDIO=1");
        }
    }

    if (isFilamentMode) {
        int rc = Hela::RunFilamentMode(customScenePath);
        Hela::UninstallCrashHandler();
#ifdef _WIN32
        if (SUCCEEDED(hrCom)) { CoUninitialize(); }
#endif
        return rc;
    }

    std::cout << "================================================================================\n";
    std::cout << "       HELA ENGINE (HELA-X) // 3D INTERACTIVE WORLD\n";
    if (isRecordStory && !mTLOUMode) {
        std::cout << "       >>> EXPORTING AETHERFALL CITADEL STORY TO MP4 (60 FPS) <<<\n";
    } else if (isRecordStory && mTLOUMode) {
        std::cout << "       >>> EXPORTING ASHES OF RUIN STORY TO MP4 (60 FPS) <<<\n";
    } else if (isStoryMode) {
        std::cout << "       >>> CINEMATIC STORY MODE: " << (isHighlandsMode ? "THE FORGOTTEN HIGHLANDS" : (isSerendibMode ? "SERENDIB SANCTUARY" : (mTLOUMode ? "ASHES OF RUIN" : "AETHERFALL CITADEL"))) << " <<<\n";
    } else if (isRecordDemo) {
        std::cout << "       >>> EXPORTING NEXT-GEN POLY HAVEN TECH DEMO TO MP4 (60 FPS) <<<\n";
    } else if (isDemoMode) {
        std::cout << "       >>> CINEMATIC TECH DEMO MODE ACTIVE: POLY HAVEN SHOWCASE <<<\n";
    } else if (isGameMode) {
        std::cout << "       >>> STANDALONE GAME MODE ACTIVE: ACTION RPG ARENA <<<\n";
        if (const char* q = std::getenv("HELA_QUALITY")) std::cout << "       >>> HELA_QUALITY=" << q << "\n";
    }
    std::cout << "       Player Physics, Gravity & Collision Active\n";
    std::cout << "       Directed by RISINDU SANUTHAKA\n";
    std::cout << "================================================================================\n\n";

    Hela::Engine engine;
    engine.Initialize(isGameMode, isDemoMode, isRecordDemo, isStoryMode, isRecordStory, mTLOUMode, customScenePath, isSerendibMode, isHighlandsMode, isHybridMode);
    engine.Run();
    engine.Shutdown();

    std::cout << "\n================================================================================\n";
    std::cout << "  HELA Engine session completed successfully!\n";
    std::cout << "================================================================================\n";
    Hela::UninstallCrashHandler();
#ifdef _WIN32
    if (SUCCEEDED(hrCom)) {
        CoUninitialize();
    }
#endif
    return 0;
}

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE /*hInstance*/, HINSTANCE /*hPrevInstance*/, LPSTR /*lpCmdLine*/, int /*nCmdShow*/) {
    return main(__argc, __argv);
}
#endif
