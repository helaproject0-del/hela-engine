#pragma once

#include <string>
#include <iostream>

namespace Hela {

enum class LogLevel { Info, Warning, Error, Success };

class Logger {
public:
    static void Log(LogLevel level, const std::string& message);
};

} // namespace Hela
