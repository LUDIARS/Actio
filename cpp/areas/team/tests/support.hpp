#pragma once
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include "actio/app.hpp"

namespace team_test {
using portus::Json;

inline void require(bool condition, const char* why) {
    if (!condition) throw std::runtime_error(why);
}

// Records outbound requests and answers them with `answer`. Deferred work runs on another thread.
struct Outside {
    struct Request { std::string url, method, body; };
    std::function<portus::FetchResponse(const Request&)> answer = [](const Request&) { return reply(200, "{}"); };

    static portus::FetchResponse reply(int status, std::string body) {
        portus::FetchResponse response;
        response.status = status;
        response.body = std::move(body);
        return response;
    }
    actio::Fetch fetch() {
        return [this](const std::string& url, const portus::FetchRequest& request) {
            Request call{url, request.method, request.body};
            {
                const std::lock_guard lock(mutex);
                requests.push_back(call);
            }
            arrived.notify_all();
            return answer(call);
        };
    }
    std::vector<Request> wait(std::size_t count) {
        std::unique_lock lock(mutex);
        require(arrived.wait_for(lock, std::chrono::seconds(5), [&] { return requests.size() >= count; }),
            "expected request did not arrive");
        return requests;
    }

    std::mutex mutex;
    std::condition_variable arrived;
    std::vector<Request> requests;
};

inline actio::Setting settings(std::map<std::string, std::string> values) {
    return [values = std::move(values)](const std::string& key) {
        const auto found = values.find(key);
        return found == values.end() ? std::string() : found->second;
    };
}

inline int run(const std::vector<void (*)()>& checks) {
    try {
        for (const auto check : checks) check();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
}
