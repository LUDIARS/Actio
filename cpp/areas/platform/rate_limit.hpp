// Domain: service-runtime
#pragma once
// Fixed-window limit per caller address, kept in memory.
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include "portus/http.hpp"

namespace actio::platform {
struct RateVerdict {
    bool allowed = true;
    int remaining = 0;
    std::int64_t retryAfterSeconds = 0;
};

// Thread-safety: thread-safe
class RateLimit {
public:
    RateLimit(int maxRequests, std::chrono::milliseconds window) : max_(maxRequests), window_(window.count()) {}
    RateVerdict count(const std::string& caller, std::int64_t now);
    int max() const { return max_; }

private:
    struct Entry { int count; std::int64_t resetAt; };
    const int max_;
    const std::int64_t window_;
    std::mutex mutex_;
    std::int64_t sweptAt_ = 0;
    std::map<std::string, Entry> entries_;
};

// First X-Forwarded-For element, else X-Real-IP, else "unknown". Direct local callers all share "unknown".
std::string rateLimitCaller(const portus::Headers& headers);
}
