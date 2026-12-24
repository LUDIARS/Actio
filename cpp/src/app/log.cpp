// Domain: service-runtime
#include "actio/log.hpp"
#include <cstdio>
#include <exception>
#include <mutex>
#include <utility>
#include "portus/util.hpp"
#include "portus/vestigium.hpp"

namespace actio {
namespace {
std::mutex fileMutex;
std::shared_ptr<portus::LogSink> serviceFile;
}

std::shared_ptr<portus::LogSink> openServiceLog(std::string folder) {
    portus::VestigiumSinkOptions options;
    options.service_code = "actio";
    options.logs_dir = std::move(folder);
    return std::make_shared<portus::VestigiumSink>(std::move(options));
}

void setServiceLog(std::shared_ptr<portus::LogSink> file) {
    const std::lock_guard lock(fileMutex);
    serviceFile = std::move(file);
}

void writeLog(portus::LogLevel level, std::string_view message) noexcept {
    try {
        auto* console = level >= portus::LogLevel::Warn ? stderr : stdout;
        // One write per record, so that threads never mix their lines.
        const auto line = std::string(message) + '\n';
        std::fwrite(line.data(), 1, line.size(), console);
        std::fflush(console);
        portus::LogRecord record;
        record.level = level;
        record.msg = message;
        record.epoch_ms = portus::now_ms();
        std::shared_ptr<portus::LogSink> file;
        {
            const std::lock_guard lock(fileMutex);
            file = serviceFile;
        }
        if (file) file->write(record);
    } catch (const std::exception&) {
        // A lost line must not fail the work it describes.
    }
}
}
