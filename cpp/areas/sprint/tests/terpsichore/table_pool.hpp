// Domain: sprint-human-gates
#pragma once
// A database that answers each read with fixed rows per table, records every write, and
// remembers stored outcomes.
#include <map>
#include <stdexcept>
#include <vector>
#include "actio/app.hpp"
#include "terpsichore/sprint_phase.hpp"

inline void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct TablePool final : portus::DbPool {
    struct Write {
        std::string sql;
        std::vector<std::string> values;
    };
    std::map<std::string, std::vector<portus::Json>> rows;  // by the table named right after the first FROM
    std::vector<Write> writes;
    std::string sent;  // every bound value, to prove what never reaches the database
    std::string failOn;  // a write starting like this fails
    int open = 0;
    portus::DbDeadline deadline;  // of the newest lease

    std::size_t written(std::string_view statement) const {
        std::size_t count = 0;
        for (const auto& write : writes) count += write.sql.starts_with(statement);
        return count;
    }

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(TablePool& pool) : pool_(pool) { ++pool_.open; }
        ~Connection() override { --pool_.open; }
        void begin(portus::DbDeadline) override { kept_ = pool_.writes.size(); }
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override { pool_.writes.resize(kept_); }

    private:
        TablePool& pool_;
        std::size_t kept_ = 0;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const std::string sql(query.sql);
            Write write{sql, {}};
            for (const auto& value : query.params) write.values.emplace_back(value.value_or("NULL"));
            for (const auto& value : write.values) pool_.sent += value + "\n";
            if (sql.contains("pg_advisory_xact_lock")) result.append({""});
            if (sql.starts_with("SELECT row_to_json")) {
                if (sql.contains("status = 'active'")) return;  // No other sprint is running.
                auto table = sql.substr(sql.find("FROM ", sql.find("SELECT", 7)) + 5);
                table.resize(table.find_first_of(" \n"));
                if (sql.contains("payload_json")) {
                    // One row at a time, found by its key.
                    for (const auto& row : pool_.rows[table])
                        if (row.at("sprintId").as_string() == write.values.at(1)) result.append({row.dump()});
                    return;
                }
                for (auto row : pool_.rows[table]) {
                    if (row.find("payloadJson")) row.set("payloadJson", nullptr);  // Not selected.
                    result.append({row.dump()});
                    if (sql.contains(" LIMIT 1)") || sql.contains(" LIMIT 1 FOR")) return;
                }
                return;
            }
            if (!sql.starts_with("INSERT") && !sql.starts_with("UPDATE") && !sql.starts_with("DELETE")) return;
            if (!pool_.failOn.empty() && sql.starts_with(pool_.failOn)) throw std::runtime_error("write failed");
            if (sql.starts_with("INSERT INTO sprint_gate_events"))
                pool_.rows["sprint_gate_events"].push_back(
                    portus::Json::object({{"outcome", write.values.at(4)}, {"reason", write.values.at(5)}}));
            pool_.writes.push_back(std::move(write));
            if (sql.contains("RETURNING")) result.append({"1"});
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline until) override {
        deadline = until;
        return std::make_unique<Connection>(*this);
    }
};

// A team with one sprint, one AI task and a loop bound to the client "dots".
struct SprintFixture {
    std::shared_ptr<TablePool> pool = std::make_shared<TablePool>();
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::map<std::string, std::string> settings{{"CONCORDIA_URL", "http://cc.example/"}};

    SprintFixture() {
        using portus::Json;
        services->setting = [this](const std::string& key) { return settings.contains(key) ? settings.at(key) : std::string(); };
        pool->rows["autonomous_sprint_runs"] = {Json::parse(R"({"id":"run","teamId":"team","sprintId":"sprint","clientId":"dots",
            "status":"running","revision":1,"cycle":1,"stalledAfterMinutes":60,"nextSprintId":null,"claimId":null,"taskId":null,
            "claimedAt":null,"warning":null})")};
        pool->rows["api_clients"] = {Json::parse(R"({"scopes":["autonomous-sprint"]})")};
        pool->rows["sprints"] = {Json::parse(R"({"id":"sprint","teamId":"team","name":"S","goal":"G","startsOn":"2026-12-01",
            "endsOn":"2026-12-07","originalEndsOn":"2026-12-07","cadenceDays":7,"bufferEndsOn":"2026-12-08","status":"active",
            "capacityMinutes":60,"revision":0})")};
        pool->rows["tasks"] = {Json::parse(R"({"id":"task","teamId":"team","title":"T","description":"D","requirements":null,
            "status":"open","priority":"medium","assigneeId":"person","projectId":"At","deadline":null,"estimatedMinutes":null,
            "sprintId":"sprint","category":null,"executorType":"ai","groupId":null,"position":0,"updatedAt":null,
            "completionEvidence":null,"blockedBy":[]})")};
        setPhase("implementation");
    }
    void set(const char* table, const char* column, const portus::Json& value) { pool->rows[table].at(0).set(column, value); }
    void setPhase(const char* phase) {
        using portus::Json;
        auto state = terpsichore::phase::initialState("sprint");
        state.set("phase", phase);
        state.set("revision", 1);
        pool->rows["sprint_gates"] = {Json::object({{"teamId", "team"}, {"sprintId", "sprint"}, {"revision", 1},
            {"stateJson", state.dump()}, {"retrospective", ""}, {"nextSprintId", nullptr}})};
    }
    actio::Call call() { return {*services, {}, std::chrono::steady_clock::now() + std::chrono::seconds(5)}; }
};
