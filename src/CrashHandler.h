#pragma once
// HELA Engine — unhandled-exception crash handler (Windows).
// On an unhandled crash the engine writes a minidump to:
//     %LOCALAPPDATA%\HelaEngine\crashes\hela_crash_<YYYYMMDD_HHMMSS>.dmp
// then shows one message box and exits cleanly. This makes postmortem
// diagnoses possible without any developer-side repro.

#include <string>
#include <filesystem>
#include <chrono>
#include <ctime>
#include <iostream>
#include <cstdlib>
#include <cstdio>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>

namespace Hela {

inline std::string CrashTimestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    localtime_s(&tmv, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tmv);
    return buf;
}

inline LONG WINAPI HelaUnhandledExceptionFilter(EXCEPTION_POINTERS* ep) {
    std::error_code ec;
    const char* local = std::getenv("LOCALAPPDATA");
    const std::filesystem::path dir = local ? std::filesystem::path(local) / "HelaEngine" / "crashes"
                                            : std::filesystem::current_path() / "crashes";
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path dump = dir / ("hela_crash_" + CrashTimestamp() + ".dmp");

    HANDLE hFile = CreateFileA(dump.string().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = ep;
        info.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
                          MiniDumpWithDataSegs, ep ? &info : nullptr, nullptr, nullptr);
        CloseHandle(hFile);
    }

    const unsigned long code = ep ? ep->ExceptionRecord->ExceptionCode : 0UL;
    std::cerr << "\n[HELA CRASH] Unhandled exception 0x" << std::hex << code << std::dec
              << " - dump written to " << dump.string() << std::endl;

    char boxText[1024];
    std::snprintf(boxText, sizeof(boxText),
                  "The engine crashed unexpectedly (exception 0x%08lX).\n\n"
                  "Diagnostics were saved to:\n%s\n\n"
                  "Please attach this file when reporting the problem.",
                  code, dump.string().c_str());
    MessageBoxA(nullptr, boxText, "HELA Engine - Crash report", MB_OK | MB_ICONERROR | MB_TASKMODAL);
    return EXCEPTION_EXECUTE_HANDLER;
}

inline void InstallCrashHandler() {
    // We become responsible for the crash UI; no default Windows error box.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter(HelaUnhandledExceptionFilter);
}

inline void UninstallCrashHandler() {
    SetUnhandledExceptionFilter(nullptr);
}

} // namespace Hela
#else
namespace Hela {
    inline void InstallCrashHandler() {}
    inline void UninstallCrashHandler() {}
}
#endif
