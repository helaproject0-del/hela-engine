#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <process.h>
#endif

namespace Hela {

namespace Detail {

inline std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

inline bool IsProtectedInstallDir(const std::filesystem::path& dir) {
    std::string lower = ToLowerAscii(dir.lexically_normal().string());
    std::replace(lower.begin(), lower.end(), '\\', '/');
    return lower.find("/program files/") != std::string::npos ||
           lower.find("/program files (x86)/") != std::string::npos ||
           lower.ends_with("/program files") ||
           lower.ends_with("/program files (x86)") ||
           lower.find("/windows/") != std::string::npos;
}

inline bool ProbeDirectoryWritable(const std::filesystem::path& dir) {
    std::error_code ec;
    if (dir.empty() || !std::filesystem::exists(dir, ec) || IsProtectedInstallDir(dir)) {
        return false;
    }
#ifdef _WIN32
    const int pid = _getpid();
#else
    const int pid = 0;
#endif
    const std::filesystem::path probe = dir / (".hela_write_probe_" + std::to_string(pid) + ".tmp");
    {
        std::ofstream f(probe, std::ios::out | std::ios::trunc);
        if (!f.is_open()) return false;
    }
    std::filesystem::remove(probe, ec);
    return true;
}

} // namespace Detail

// Returns %LOCALAPPDATA%\HelaEngine on Windows or ~/.config/HelaEngine on POSIX.
inline std::filesystem::path GetUserDataDirectory() {
#ifdef _WIN32
    if (const char* localAppData = std::getenv("LOCALAPPDATA")) {
        if (localAppData[0] != '\0') {
            return std::filesystem::path(localAppData) / "HelaEngine";
        }
    }
    if (const char* appData = std::getenv("APPDATA")) {
        if (appData[0] != '\0') {
            return std::filesystem::path(appData) / "HelaEngine";
        }
    }
#else
    if (const char* xdgConfig = std::getenv("XDG_CONFIG_HOME")) {
        if (xdgConfig[0] != '\0') {
            return std::filesystem::path(xdgConfig) / "HelaEngine";
        }
    }
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            return std::filesystem::path(home) / ".config" / "HelaEngine";
        }
    }
#endif
    std::error_code ec;
    return std::filesystem::current_path(ec);
}

// Pure path resolver testable with custom working/user directories.
inline std::filesystem::path ResolveDataWritePathIn(const std::filesystem::path& workingDir,
                                                   const std::filesystem::path& userDataDir,
                                                   const std::string& relativePath,
                                                   bool workingDirWritable) {
    const std::filesystem::path rel(relativePath);
    if (rel.is_absolute()) {
        std::error_code ec;
        if (rel.has_parent_path()) std::filesystem::create_directories(rel.parent_path(), ec);
        return rel;
    }

    const bool useWorking = workingDirWritable && !Detail::IsProtectedInstallDir(workingDir);
    const std::filesystem::path resolved = useWorking ? (workingDir / rel) : (userDataDir / rel);
    std::error_code ec;
    if (resolved.has_parent_path()) {
        std::filesystem::create_directories(resolved.parent_path(), ec);
    }
    return resolved;
}

inline std::filesystem::path ResolveDataReadPathIn(const std::filesystem::path& workingDir,
                                                  const std::filesystem::path& userDataDir,
                                                  const std::string& relativePath,
                                                  bool workingDirWritable) {
    const std::filesystem::path rel(relativePath);
    if (rel.is_absolute()) return rel;

    std::error_code ec;
    const std::filesystem::path userCandidate = userDataDir / rel;
    const std::filesystem::path workCandidate = workingDir / rel;
    if (!workingDirWritable || Detail::IsProtectedInstallDir(workingDir)) {
        if (std::filesystem::exists(userCandidate, ec)) return userCandidate;
        if (std::filesystem::exists(workCandidate, ec)) return workCandidate;
        return userCandidate;
    }
    if (std::filesystem::exists(workCandidate, ec)) return workCandidate;
    if (std::filesystem::exists(userCandidate, ec)) return userCandidate;
    return workCandidate;
}

inline bool IsWorkingDirectoryWritable() {
    static const bool s_Writable = []() {
        std::error_code ec;
        return Detail::ProbeDirectoryWritable(std::filesystem::current_path(ec));
    }();
    return s_Writable;
}

// Returns a writable path for engine configs/saves, redirecting from Program Files / read-only dirs to %LOCALAPPDATA%\HelaEngine.
inline std::string GetWritableDataPath(const std::string& relativePath) {
    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    return ResolveDataWritePathIn(cwd, GetUserDataDirectory(), relativePath, IsWorkingDirectoryWritable())
        .lexically_normal().string();
}

// Returns the best existing path to read config/save data from, checking user data or working directory.
inline std::string GetReadableDataPath(const std::string& relativePath) {
    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    return ResolveDataReadPathIn(cwd, GetUserDataDirectory(), relativePath, IsWorkingDirectoryWritable())
        .lexically_normal().string();
}

} // namespace Hela
