// Domain: chat-integration
#pragma once
// An in-memory stand-in for the chat tables, an identity the test chooses, and direct access to the routes.
#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <tuple>
#include "actio/app.hpp"
#include "records.hpp"
#include "text.hpp"
#include "actio/numeric.hpp"

namespace actio::chat::test {
using portus::Json;

inline void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

template <class Work>
void requireError(Work&& work, const std::string& text, int status = 0) {
    try {
        work();
    } catch (const ChatError& error) {
        require(std::string(error.what()).contains(text) && (!status || error.status == status), "another error: " + std::string(error.what()));
        return;
    } catch (const std::exception& error) {
        require(!status && std::string(error.what()).contains(text), "another error: " + std::string(error.what()));
        return;
    }
    throw std::runtime_error("no error: " + text);
}

struct Tables {
    struct Row { std::string state, body, updatedAt; };
    std::map<std::tuple<std::string, std::string, std::string>, Row> records;
    std::map<std::pair<std::string, std::string>, std::string> members;
    std::map<std::string, std::string> lease;  // owner, expires
    std::vector<std::string> teams;
    std::vector<std::vector<std::string>> tasks;
};

struct FakePool final : portus::DbPool {
    Tables tables;
    bool broken = false;
    // The statement during which the server drops the connection. Only a new connection works afterwards.
    std::string dropDuring;
    int open = 0;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FakePool& pool) : pool_(pool) { ++pool_.open; }
        ~Connection() override { --pool_.open; }
        void begin(portus::DbDeadline) override { saved_ = pool_.tables; }
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override { pool_.tables = saved_; }

    private:
        FakePool& pool_;
        Tables saved_;
        bool dropped_ = false;

        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const auto sql = query.sql;
            if (!pool_.dropDuring.empty() && sql.contains(pool_.dropDuring)) {
                pool_.dropDuring.clear();
                dropped_ = true;
            }
            if (pool_.broken || dropped_) throw portus::DbDisconnected("fixture");
            auto& tables = pool_.tables;
            const auto text = [&](std::size_t i) { return std::string(query.params.at(i).value_or("")); };
            if (sql.contains("pg_advisory_xact_lock")) return result.append({""});
            if (sql.starts_with("LOCK TABLE") || sql.contains("INTO users")) return;
            if (sql.starts_with("INSERT INTO task_chat_records")) {
                tables.records[{text(0), text(1), text(2)}] = {text(3), text(5), text(6)};
            } else if (sql.starts_with("SELECT body FROM task_chat_records WHERE team_id=$1 AND kind=$2 AND id=$3")) {
                const auto row = tables.records.find({text(0), text(1), text(2)});
                if (row != tables.records.end()) result.append({row->second.body});
            } else if (sql.starts_with("SELECT body FROM task_chat_records WHERE team_id=$1 AND kind=$2 ORDER BY id")) {
                for (const auto& [key, row] : tables.records) {
                    const auto& [team, kind, id] = key;
                    if (team == text(0) && kind == text(1)) result.append({row.body});
                }
            } else if (sql.contains("ORDER BY updated_at DESC,id")) {
                std::vector<std::pair<std::string, const Tables::Row*>> rows;
                for (const auto& [key, row] : tables.records) {
                    if (std::get<0>(key) == text(0) && std::get<1>(key) == text(1)) rows.emplace_back(std::get<2>(key), &row);
                }
                std::ranges::stable_sort(rows, [](const auto& a, const auto& b) { return a.second->updatedAt > b.second->updatedAt; });
                const auto start = actio::requireNumber<std::size_t>(text(3)), size = actio::requireNumber<std::size_t>(text(2));
                for (auto i = start; i < rows.size() && i < start + size; ++i) result.append({rows[i].second->body});
            } else if (sql.contains("WHERE kind='connection'")) {
                for (const auto& [key, row] : tables.records) {
                    if (std::get<1>(key) == "connection") result.append({row.body});
                }
            } else if (sql.contains("kind IN ('intake','surface')")) {
                for (const auto& [key, row] : tables.records) {
                    const auto& [team, kind, id] = key;
                    if (team == text(0) && (kind == "intake" || kind == "surface" || (kind == "outbox" && row.state != "sent")))
                        return result.append({id});
                }
            } else if (sql.starts_with("SELECT owner,expires_at FROM task_chat_lease")) {
                if (!tables.lease.empty()) result.append({tables.lease.begin()->first, tables.lease.begin()->second});
            } else if (sql.starts_with("INSERT INTO task_chat_lease")) {
                tables.lease = {{text(0), text(1)}};
            } else if (sql.starts_with("DELETE FROM task_chat_lease")) {
                tables.lease.erase(text(0));
            } else if (sql.contains("FROM team_refs WHERE id")) {
                if (std::ranges::find(tables.teams, text(0)) != tables.teams.end()) result.append({"1"});
            } else if (sql.contains("FROM team_members WHERE")) {
                const auto member = tables.members.find({text(0), text(1)});
                if (member != tables.members.end()) result.append({member->second});
            } else if (sql.starts_with("INSERT INTO tasks")) {
                std::vector<std::string> row;
                for (std::size_t i = 0; i < query.params.size(); ++i) row.push_back(text(i));
                tables.tasks.push_back(std::move(row));
            } else if (!sql.contains("FROM tasks") && !sql.contains("FROM sprints") && !sql.contains("FROM project_refs")) {
                throw std::runtime_error("unexpected SQL: " + std::string(sql));
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }

    Json record(const std::string& team, const std::string& kind, const std::string& id) const {
        const auto row = tables.records.find({team, kind, id});
        return row == tables.records.end() ? Json() : parseJson(row->second.body);
    }
    void put(const std::string& team, const std::string& kind, const std::string& id, const Json& body, std::string state = "saved") {
        tables.records[{team, kind, id}] = {std::move(state), body.dump(), "2026-12-01T00:00:00.000Z"};
    }
    std::vector<Json> all(const std::string& team, const std::string& kind) const {
        std::vector<Json> rows;
        for (const auto& [key, row] : tables.records) {
            if (std::get<0>(key) == team && std::get<1>(key) == kind) rows.push_back(parseJson(row.body));
        }
        return rows;
    }
};

struct ChosenIdentity final : Identity {
    Principal principal{"actio-local", "Local user", "", "general", Access::Loopback};
    Principal resolve(const portus::RequestContext&) override { return principal; }
};

struct Fixture {
    std::shared_ptr<FakePool> pool = std::make_shared<FakePool>();
    std::shared_ptr<Services> services = makeServices(true, pool);
    std::shared_ptr<ChosenIdentity> identity = std::make_shared<ChosenIdentity>();
    std::map<std::string, std::string> settings;

    Fixture() {
        services->identity = identity;
        services->setting = [this](const std::string& key) { return settings.contains(key) ? settings.at(key) : ""; };
        services->fetch = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse {
            throw std::logic_error("unexpected outbound request");
        };
        pool->tables.teams = {"team"};
    }
};

inline Json connection(std::initializer_list<Json::Member> changes = {}) {
    return with(Json::object({{"platform", "discord"}, {"workspaceId", "100000"}, {"backlogChannelId", "200000"},
        {"dailyAt", "09:00"}, {"timezone", "Asia/Tokyo"}, {"enabled", true}, {"joinDiscussion", false}, {"teamId", "team"},
        {"revision", 1}}), changes);
}

template <class Work>
int runTests(Work&& work) {
    try {
        work();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
}
