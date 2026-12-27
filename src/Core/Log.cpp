#include "Log.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <ctime>
#include <deque>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <fstream>

namespace Hela {

namespace {

constexpr size_t kMaxLogHistory = 500;
std::mutex g_LogMutex;
std::deque<LogEntry> g_LogHistory;
uint64_t g_NextSeq = 1;
std::atomic<bool> g_RedirectToStdErr{false};

std::string CurrentTimeString() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    struct tm tmInfo {};
#if defined(_WIN32)
    localtime_s(&tmInfo, &t);
#else
    localtime_r(&t, &tmInfo);
#endif
    std::ostringstream ss;
    ss << std::put_time(&tmInfo, "%H:%M:%S");
    return ss.str();
}

std::string LevelToUpper(LogLevel level) {
    switch (level) {
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error:   return "ERROR";
        case LogLevel::Success: return "OK";
    }
    return "INFO";
}

void AppendHistory(LogLevel level, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_LogMutex);
    const std::string timeStr = CurrentTimeString();
    LogEntry entry;
    entry.Seq = g_NextSeq++;
    entry.Level = level;
    entry.Time = timeStr;
    entry.Message = message;
    g_LogHistory.push_back(std::move(entry));
    while (g_LogHistory.size() > kMaxLogHistory) {
        g_LogHistory.pop_front();
    }

    try {
        std::ofstream logFile("hela_runtime.log", std::ios::out | std::ios::app);
        if (logFile.is_open()) {
            std::string prefix;
            switch (level) {
                case LogLevel::Info:    prefix = "[INFO] "; break;
                case LogLevel::Warning: prefix = "[WARN] "; break;
                case LogLevel::Error:   prefix = "[ERROR]"; break;
                case LogLevel::Success: prefix = "[OK]   "; break;
            }
            logFile << "[" << timeStr << "] " << prefix << " " << message << "\n";
            logFile.flush();
        }
    } catch (...) {}
}

} // namespace

void Logger::Log(LogLevel level, const std::string& message) {
    AppendHistory(level, message);

    std::string prefix;
    switch (level) {
        case LogLevel::Info:    prefix = "[HELA INFO] "; break;
        case LogLevel::Warning: prefix = "[HELA WARN] "; break;
        case LogLevel::Error:   prefix = "[HELA ERROR]"; break;
        case LogLevel::Success: prefix = "[HELA OK]   "; break;
    }
    std::ostream& out = g_RedirectToStdErr.load(std::memory_order_relaxed) ? std::cerr : std::cout;
    out << prefix << " " << message << "\n";
}

void Logger::RecordQuiet(LogLevel level, const std::string& message) {
    AppendHistory(level, message);
}

void Logger::SetRedirectToStdErr(bool redirect) noexcept {
    g_RedirectToStdErr.store(redirect, std::memory_order_relaxed);
}

bool Logger::IsRedirectedToStdErr() noexcept {
    return g_RedirectToStdErr.load(std::memory_order_relaxed);
}

std::vector<LogEntry> Logger::GetRecentLogs(size_t maxCount, const std::string& levelFilter, uint64_t afterSeq) {
    std::string filterUpper = levelFilter;
    std::transform(filterUpper.begin(), filterUpper.end(), filterUpper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (filterUpper == "WARNING") filterUpper = "WARN";
    if (filterUpper == "SUCCESS") filterUpper = "OK";
    if (filterUpper == "ALL") filterUpper.clear();

    std::lock_guard<std::mutex> lock(g_LogMutex);
    std::vector<LogEntry> result;
    for (const auto& entry : g_LogHistory) {
        if (entry.Seq <= afterSeq) continue;
        if (!filterUpper.empty() && LevelToUpper(entry.Level) != filterUpper) continue;
        result.push_back(entry);
    }
    if (maxCount > 0 && result.size() > maxCount) {
        result.erase(result.begin(), result.end() - static_cast<std::ptrdiff_t>(maxCount));
    }
    return result;
}

uint64_t Logger::GetLatestSequence() noexcept {
    std::lock_guard<std::mutex> lock(g_LogMutex);
    return g_NextSeq > 1 ? (g_NextSeq - 1) : 0;
}

void Logger::ClearHistory() noexcept {
    std::lock_guard<std::mutex> lock(g_LogMutex);
    g_LogHistory.clear();
}

} // namespace Hela
