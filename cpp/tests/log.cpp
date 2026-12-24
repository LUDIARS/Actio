// Domain: service-runtime
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>
#include "actio/log.hpp"
#include "portus/id.hpp"
#include "portus/json.hpp"

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Recorded final : portus::LogSink {
    std::vector<portus::LogRecord> lines;
    void write(const portus::LogRecord& record) override { lines.push_back(record); }
};

struct Broken final : portus::LogSink {
    void write(const portus::LogRecord&) override { throw std::runtime_error("the disk is full"); }
};

void keepsLevels() {
    actio::logInfo("before a file is set");
    const auto file = std::make_shared<Recorded>();
    actio::setServiceLog(file);
    actio::logInfo("[http] {}");
    actio::logWarn("[job] x failed: 100%s");
    actio::logError("[server] unhandled");
    require(file->lines.size() == 3, "a line was lost or came twice");
    require(file->lines[0].level == portus::LogLevel::Info && file->lines[1].level == portus::LogLevel::Warn
        && file->lines[2].level == portus::LogLevel::Error, "wrong level");
    require(file->lines[1].msg == "[job] x failed: 100%s" && file->lines[1].epoch_ms > 0, "wrong text or time");
    actio::setServiceLog(std::make_shared<Broken>());
    actio::logError("does not throw");
    actio::setServiceLog({});
}

void writesTheDayFile() {
    const auto folder = std::filesystem::temp_directory_path() / ("actio-log-" + portus::uuidv4());
    actio::setServiceLog(actio::openServiceLog(folder.string()));
    actio::logError("[server] 失敗");
    actio::setServiceLog({});
    std::vector<std::filesystem::path> days;
    for (const auto& entry : std::filesystem::directory_iterator(folder / "actio")) days.push_back(entry.path());
    require(days.size() == 1 && days[0].extension() == ".jsonl", "no file of the day");
    std::string text;
    {
        std::ifstream input(days[0], std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(input), {});
    }
    std::filesystem::remove_all(folder);
    const auto line = portus::Json::parse(text);
    require(line.at("service").as_string() == "actio" && line.at("level").as_string() == "error"
        && line.at("channel").as_string() == "stderr" && line.at("msg").as_string() == "[server] 失敗",
        "Concordia would not find this line");
}
}

int main() {
    keepsLevels();
    writesTheDayFile();
}
