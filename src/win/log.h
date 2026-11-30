#pragma once
#include <string>

namespace rl {
// %APPDATA%\RigLight\riglight.log: one timestamped line per call. logReset() starts a new log at
// startup and keeps the previous one as riglight.prev.log.
void logReset();
void logLine(const std::string& line);
}  // namespace rl
