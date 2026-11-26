#pragma once

#include <string>

namespace Hela {

// Launches the standalone GUI Crash Reporter window using GLFW + ImGui.
// If reportJsonPath is empty or points to a non-existent file, attempts to load
// crashes/hela_crash_latest.json or presents a diagnostic system health view.
int RunCrashReporterGUI(const std::string& reportJsonPath = "");

} // namespace Hela
