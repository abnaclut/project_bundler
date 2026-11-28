// Tiny console logger: info -> stdout, warn/error -> stderr.
#pragma once

#include <chrono>
#include <ctime>
#include <iostream>
#include <string>

namespace logger
{

  enum class Level
  {
    Info,
    Warn,
    Error
  };

  inline void log(Level level, const std::string& message)
  {
    std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm     tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char stamp[16];
    std::strftime(stamp, sizeof stamp, "%H:%M:%S", &tm);

    const char*   tag = level == Level::Info ? "INFO " : level == Level::Warn ? "WARN " : "ERROR";
    std::ostream& out = level == Level::Info ? std::cout : std::cerr;
    out << '[' << stamp << "] [" << tag << "] " << message << std::endl;
  }

  inline void info(const std::string& m) { log(Level::Info, m); }
  inline void warn(const std::string& m) { log(Level::Warn, m); }
  inline void error(const std::string& m) { log(Level::Error, m); }

} // namespace logger
