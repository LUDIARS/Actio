// Domain: group-collaboration
#pragma once
// A database answered by each test, plus the services a route or command needs. Nothing leaves the process.
#include <cstdio>
#include <functional>
#include <stdexcept>
#include "actio/app.hpp"
#include "write_input.hpp"

namespace actio {
void register_collab(Area& area);
}

namespace fixture {
using portus::Json;

inline void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct Pool final : portus::DbPool {
    using Answer = std::function<void(const portus::DbQuery&, portus::DbResult&)>;
    Answer answer = [](const portus::DbQuery&, portus::DbResult&) {};
    std::vector<std::string> writes;
    int open = 0, commits = 0, rollbacks = 0;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(Pool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override { ++pool_.open; }
        void commit(portus::DbDeadline) override { --pool_.open; ++pool_.commits; }
        void rollback(portus::DbDeadline) override { --pool_.open; ++pool_.rollbacks; }

    private:
        Pool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            if (query.sql.starts_with("INSERT INTO users")) return;
            if (!query.sql.starts_with("SELECT")) pool_.writes.emplace_back(query.sql);
            pool_.answer(query, result);
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        return std::make_unique<Connection>(*this);
    }
};

struct FixedIdentity final : actio::Identity {
    actio::Principal principal{"me", "Me", "", "general", actio::Access::Token};
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

struct Log final : actio::ActivityLog {
    std::vector<std::string> lines;
    void write(std::string_view user, std::string_view name, std::string_view action, std::string_view detail) override {
        lines.push_back(std::string(user) + '|' + std::string(name) + '|' + std::string(action) + '|' + std::string(detail));
    }
    Json recent(std::size_t) override { return Json::array(); }
};

struct App {
    std::shared_ptr<Pool> pool = std::make_shared<Pool>();
    std::shared_ptr<FixedIdentity> identity = std::make_shared<FixedIdentity>();
    std::shared_ptr<Log> log = std::make_shared<Log>();
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::vector<std::pair<std::vector<std::string>, Json>> pushes;
    actio::App app;
    portus::Router router;

    App() : app(assemble()), router(app.options.routes) {
        services->identity = identity;
        services->activity = log;
        services->push->connect([this](std::vector<std::string> users, Json message) {
            pushes.emplace_back(std::move(users), std::move(message));
        });
    }
    ~App() { services->push->connect({}); }

    portus::Reply send(const char* method, const std::string& path, std::string body = {},
                       std::vector<std::pair<const char*, std::string>> headers = {}) {
        const auto split = path.find('?');
        const auto match = router.match(method, path.substr(0, split));
        require(match.has_value(), "route missing: " + path);
        portus::RequestContext request;
        request.method = method;
        request.path = path.substr(0, split);
        request.params = match->params;
        request.body = std::move(body);
        request.remote_addr = "127.0.0.1";
        request.headers.add("Host", "127.0.0.1:17880");
        for (const auto& [name, value] : headers) request.headers.add(name, value);
        if (split != std::string::npos) {
            const auto pair = path.substr(split + 1);
            request.query.set(pair.substr(0, pair.find('=')), pair.substr(pair.find('=') + 1));
        }
        return match->def->handler(request);
    }

    // Require the status and body text of one answer.
    void expect(const char* method, const std::string& path, const std::string& body, int status, std::string_view text) {
        const auto reply = send(method, path, body);
        require(reply.status == status && reply.body.contains(text),
            std::string(method) + ' ' + path + ' ' + body + " answered " + std::to_string(reply.status) + ' ' + reply.body);
    }

    // The command's payload, or the message its caller receives.
    Json run(const std::string& action, const Json& payload) {
        for (const auto& command : app.commands) {
            if (command.module != "group" || command.action != action) continue;
            actio::Call call(*services, identity->principal, std::chrono::steady_clock::now() + std::chrono::seconds(5));
            try {
                return command.run(call, payload);
            } catch (const actio::WriteError& error) {
                return Json(error.what());
            }
        }
        throw std::runtime_error("command missing: " + action);
    }

private:
    actio::App assemble() {
        return actio::assembleApp("test", services, {{"collab", actio::register_collab}});
    }
};

inline int run(const std::function<void()>& checks) {
    try {
        checks();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
}
