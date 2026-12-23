#pragma once
// The log of the backend: every line goes to the console and, once a file is set, to the day's Vestigium file that
// Concordia and Excubitor read (`installVestigium` in src/index.ts). The levels are those of Node's console calls.
#include <memory>
#include <string>
#include <string_view>
#include "portus/log.hpp"

namespace actio {
// <folder>/actio/YYYY-MM-DD.jsonl. An empty folder means VESTIGIUM_LOGS_DIR, or ./logs without it. Files older than 14
// days are deleted, as in Node.
std::shared_ptr<portus::LogSink> openServiceLog(std::string folder = {});
// Null, as at the start, keeps the lines on the console only: actio_admin and the tests write no file.
void setServiceLog(std::shared_ptr<portus::LogSink> file);

// Never throws. Info goes to stdout, the rest to stderr.
void writeLog(portus::LogLevel level, std::string_view message) noexcept;
inline void logInfo(std::string_view message) noexcept { writeLog(portus::LogLevel::Info, message); }
inline void logWarn(std::string_view message) noexcept { writeLog(portus::LogLevel::Warn, message); }
inline void logError(std::string_view message) noexcept { writeLog(portus::LogLevel::Error, message); }
}
