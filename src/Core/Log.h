#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <iostream>

namespace Hela {

enum class LogLevel { Info, Warning, Error, Success };

struct LogEntry {
    uint64_t Seq = 0;
    LogLevel Level = LogLevel::Info;
    std::string Time;
    std::string Message;
};

class Logger {
public:
    static void Log(LogLevel level, const std::string& message);

    // Stores a log entry in the thread-safe ring buffer without printing to stdout/stderr.
    static void RecordQuiet(LogLevel level, const std::string& message);

    // When true (e.g. in stdio MCP server mode), console output is routed to stderr
    // so stdout remains clean for JSON-RPC 2.0 messages.
    static void SetRedirectToStdErr(bool redirect) noexcept;
    [[nodiscard]] static bool IsRedirectedToStdErr() noexcept;

    [[nodiscard]] static std::vector<LogEntry> GetRecentLogs(size_t maxCount = 100,
                                                             const std::string& levelFilter = "",
                                                             uint64_t afterSeq = 0);
    [[nodiscard]] static uint64_t GetLatestSequence() noexcept;
    static void ClearHistory() noexcept;
};

} // namespace Hela
