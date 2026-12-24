// Domain: service-runtime
#include "backend.hpp"
#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>
#include <vector>
#include "portus/net.hpp"
#include "portus/socket.hpp"

namespace actio::replay {
namespace {
using namespace std::chrono_literals;
namespace fs = std::filesystem;

int freePort() {
    const auto listener = portus::listen_tcp("127.0.0.1", 0);
    portus::close_socket(listener.fd);
    return listener.port;
}

std::string tail(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    return text.substr(text.size() - std::min<std::size_t>(text.size(), 3000));
}
}

Backend::Backend(const fs::path& program, const fs::path& folder, std::map<std::string, std::string> env) {
    const auto port = std::to_string(freePort());
    origin_ = "http://127.0.0.1:" + port;
    env["ACTIO_PORT"] = port;
    process_ = std::make_unique<Process>(program, std::vector<std::string>{}, folder, "backend.log", std::move(env));
    for (int attempt = 0; attempt < 300 && process_->running(); ++attempt) {
        try {
            // Another process may have taken the port: this one must still live after the answer.
            if (portus::fetch(origin_ + "/api/health/live", {.timeout_ms = 1000}).ok()) {
                std::this_thread::sleep_for(50ms);
                if (process_->running()) return;
            }
        } catch (const portus::FetchError&) {
            // Not listening yet.
        }
        std::this_thread::sleep_for(50ms);
    }
    stop();
    throw std::runtime_error("the backend does not start:\n" + tail(folder / "backend.log"));
}

void Backend::stop() { process_.reset(); }
}
