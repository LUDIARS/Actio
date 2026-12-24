// Domain: team-management
#pragma once
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <memory>
#include <map>
#include <mutex>
#include <optional>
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
// Requests are recorded under the mutex. A test replaces `answer` only while none is running.
// Thread-safety: thread-compatible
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
            // Taken before the test can see the request, because it may set the next answer as soon as it does.
            std::unique_lock lock(mutex);
            const auto reply = answer;
            requests.push_back(call);
            lock.unlock();
            arrived.notify_all();
            return reply(call);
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

// Answers each query through `answer` and keeps the statements, their parameters and the transaction calls.
struct ScriptedPool final : portus::DbPool {
    struct Query { std::string sql; std::vector<std::optional<std::string>> params; };
    std::function<void(const Query&, portus::DbResult&)> answer = [](const Query&, portus::DbResult&) {};
    std::vector<Query> queries;
    std::vector<std::string> transactions;
    int open = 0;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(ScriptedPool& pool) : pool_(pool) { ++pool_.open; }
        ~Connection() override { --pool_.open; }
        void begin(portus::DbDeadline) override { pool_.transactions.emplace_back("begin"); }
        void commit(portus::DbDeadline) override { pool_.transactions.emplace_back("commit"); }
        void rollback(portus::DbDeadline) override { pool_.transactions.emplace_back("rollback"); }

    private:
        ScriptedPool& pool_;
        void execute(const portus::DbQuery& request, portus::DbDeadline, portus::DbResult& result) override {
            Query query{std::string(request.sql), {}};
            for (const auto& value : request.params)
                query.params.push_back(value ? std::optional(std::string(*value)) : std::nullopt);
            pool_.queries.push_back(query);
            pool_.answer(query, result);
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }
    std::vector<Query> matching(std::string_view part) const {
        std::vector<Query> found;
        for (const auto& query : queries) if (query.sql.contains(part)) found.push_back(query);
        return found;
    }
};

struct FixedIdentity final : actio::Identity {
    actio::Principal principal{"actio-local", "", "", "general", actio::Access::Loopback};
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

inline portus::Reply send(const portus::Router& router, const std::string& method, const std::string& target,
                          const std::string& body = "") {
    const auto path = target.substr(0, target.find('?'));
    const auto match = router.match(method, target);
    require(match.has_value(), "route missing");
    portus::RequestContext request;
    request.method = method;
    request.path = path;
    request.target = target;
    request.params = match->params;
    request.body = body;
    request.remote_addr = "127.0.0.1";
    request.headers.add("Host", "127.0.0.1:17880");
    return match->def->handler(request);
}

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
