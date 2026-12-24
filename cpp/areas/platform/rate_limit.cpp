// Domain: service-runtime
#include "rate_limit.hpp"
#include "portus/util.hpp"

namespace actio::platform {
RateVerdict RateLimit::count(const std::string& caller, std::int64_t now) {
    constexpr std::int64_t sweep_every = 5 * 60 * 1000;
    const std::lock_guard lock(mutex_);
    if (now - sweptAt_ >= sweep_every) {
        std::erase_if(entries_, [&](const auto& entry) { return entry.second.resetAt <= now; });
        sweptAt_ = now;
    }
    const auto [found, added] = entries_.try_emplace(caller, Entry{1, now + window_});
    auto& entry = found->second;
    if (!added) {
        if (entry.resetAt <= now) entry = {1, now + window_};
        else ++entry.count;
    }
    if (entry.count > max_) return {false, 0, (entry.resetAt - now + 999) / 1000};
    return {true, max_ - entry.count, 0};
}

std::string rateLimitCaller(const portus::Headers& headers) {
    const auto forwarded = headers.combined("x-forwarded-for").value_or("");
    if (const auto first = portus::trim(std::string_view(forwarded).substr(0, forwarded.find(','))); !first.empty())
        return std::string(first);
    const auto real = headers.combined("x-real-ip").value_or("");
    return real.empty() ? "unknown" : real;
}
}
