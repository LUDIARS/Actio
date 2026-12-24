// Domain: service-runtime
#pragma once
// An outside service that answers what the record says it answered, and remembers what it was asked.
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "portus/http.hpp"
#include "portus/json.hpp"

namespace actio::replay {
// Thread-safety: thread-safe
class StandIn {
public:
    // `exchanges` as recorded: {method, path, body, delayMs?, compared?, reply: {status, type, headers?, text} | null}.
    StandIn(portus::EventLoop& loop, std::string name, const portus::Json& exchanges);
    ~StandIn();
    const std::string& name() const { return name_; }
    const std::string& url() const { return url_; }
    std::size_t asked();
    // The requests that the record compares: {method, path, headers, body}.
    std::vector<portus::Json> compared();

private:
    struct Exchange {
        portus::Json recorded;
        std::string address, body;
        bool used = false;
    };
    portus::Reply answer(const portus::RequestContext& request);
    std::string name_, url_;
    std::mutex mutex_;
    std::vector<Exchange> exchanges_;
    std::vector<portus::Json> compared_;
    std::size_t asked_ = 0;
    std::atomic<bool> ending_ = false;
    std::unique_ptr<portus::HttpServer> server_;
};
}
