// Domain: external-modules
#pragma once
// A database that answers by statement, and an app assembled around it. No test here opens a connection.
#include <algorithm>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include "actio/app.hpp"

namespace fakes {
using portus::Json;

inline void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct Statement {
    std::string sql;
    std::vector<std::optional<std::string>> params;
};

// Rows for the first rule whose text the statement contains. A statement without a rule returns no row.
class Pool final : public portus::DbPool {
public:
    struct Rule {
        std::string contains;
        std::function<std::vector<std::vector<std::optional<std::string>>>(const Statement&)> rows;
        std::vector<portus::DbColumnView> columns;
    };
    std::vector<Rule> rules;
    std::vector<Statement> log;
    int open = 0;

    // Positions let a test check the order in which locks and writes were taken.
    std::size_t position(std::string_view text) const {
        for (std::size_t at = 0; at < log.size(); ++at) if (log[at].sql.contains(text)) return at;
        return std::string::npos;
    }
    std::size_t count(std::string_view text) const {
        return static_cast<std::size_t>(std::ranges::count_if(log, [&](const Statement& entry) { return entry.sql.contains(text); }));
    }

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }

private:
    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(Pool& pool) : pool_(pool) { ++pool_.open; }
        ~Connection() override { --pool_.open; }
        void begin(portus::DbDeadline) override { pool_.log.push_back({"BEGIN", {}}); }
        void commit(portus::DbDeadline) override { pool_.log.push_back({"COMMIT", {}}); }
        void rollback(portus::DbDeadline) override { pool_.log.push_back({"ROLLBACK", {}}); }

    private:
        Pool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            Statement statement{std::string(query.sql), {}};
            for (const auto& param : query.params)
                statement.params.push_back(param ? std::optional(std::string(*param)) : std::nullopt);
            pool_.log.push_back(statement);
            for (const auto& rule : pool_.rules) {
                if (!statement.sql.contains(rule.contains)) continue;
                if (result.wants_metadata()) result.describe(rule.columns);
                const auto rows = rule.rows(statement);
                for (const auto& row : rows) {
                    std::vector<portus::DbText> fields;
                    for (const auto& field : row) fields.push_back(field ? portus::DbText(*field) : portus::DbText());
                    result.append(fields);
                }
                return;
            }
        }
    };
};

struct Identity final : actio::Identity {
    actio::Principal principal;
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

// Outbound calls answered by a function; any call while a database connection is held fails the test.
struct Harness {
    std::shared_ptr<Pool> pool = std::make_shared<Pool>();
    std::shared_ptr<Identity> identity = std::make_shared<Identity>();
    std::vector<std::pair<std::string, portus::FetchRequest>> sent;
    std::function<portus::FetchResponse(const std::string&, const portus::FetchRequest&)> answer;
    std::function<std::string(const std::string&)> setting = [](const std::string&) { return std::string(); };
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::unique_ptr<portus::Router> router;

    explicit Harness(void (*add)(actio::Area&)) {
        identity->principal = {"actio-local", "Local user", "", "general", actio::Access::Loopback};
        services->identity = identity;
        services->setting = [this](const std::string& key) { return setting(key); };
        services->fetch = [this](const std::string& url, const portus::FetchRequest& request) {
            require(pool->open == 0, "a database connection was held during an outbound call");
            sent.emplace_back(url, request);
            return answer(url, request);
        };
        router = std::make_unique<portus::Router>(actio::assembleApp("test", services, {{"plansupport", add}}).options.routes);
    }

    portus::Reply send(const std::string& method, const std::string& path, const std::string& body = "",
                       std::initializer_list<std::pair<const char*, std::string>> headers = {}) {
        const auto match = router->match(method, path);
        require(match.has_value(), "route missing: " + method + ' ' + path);
        portus::RequestContext request;
        request.method = method;
        request.path = path.substr(0, path.find('?'));
        request.target = path;
        request.params = match->params;
        request.body = body;
        request.remote_addr = "127.0.0.1";
        request.headers.add("Host", "127.0.0.1:17880");
        for (const auto& [name, value] : headers) request.headers.add(name, value);
        return match->def->handler(request);
    }
};

inline portus::FetchResponse json(const Json& body, int status = 200) {
    portus::FetchResponse response;
    response.status = status;
    response.headers.add("content-type", "application/json");
    response.body = body.dump();
    return response;
}

inline int run(const char* name, const std::function<void()>& test) {
    try {
        test();
        return 0;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s: %s\n", name, failure.what());
        return 1;
    }
}
}
