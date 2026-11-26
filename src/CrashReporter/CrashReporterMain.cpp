#include "CrashReporterGUI.h"
#include <string>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
#if defined(_WIN32)
    FreeConsole();
#endif
    std::string reportPath = (argc >= 2) ? argv[1] : "";
    return Hela::RunCrashReporterGUI(reportPath);
}

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE /*hInstance*/, HINSTANCE /*hPrevInstance*/, LPSTR /*lpCmdLine*/, int /*nCmdShow*/) {
    return main(__argc, __argv);
}
#endif
