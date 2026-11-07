#include "Log.h"

namespace Hela {

void Logger::Log(LogLevel level, const std::string& message) {
    std::string prefix;
    switch (level) {
        case LogLevel::Info:    prefix = "[HELA INFO] "; break;
        case LogLevel::Warning: prefix = "[HELA WARN] "; break;
        case LogLevel::Error:   prefix = "[HELA ERROR]"; break;
        case LogLevel::Success: prefix = "[HELA OK]   "; break;
    }
    std::cout << prefix << " " << message << "\n";
}

} // namespace Hela
