// Domain: team-management
#include "sprint_transfer.hpp"
#include <algorithm>
#include <array>
#include <set>
#include "actio/area.hpp"
#include "planning_scope.hpp"
#include "planning_unicode.hpp"
#include "portus/id.hpp"
#include "portus/postgres_transaction.hpp"
#include "portus/util.hpp"
#include "rows.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:4cad0ffc */
#include "contracts/sprint_transfer_contract.hpp" /* augur-inject:contract-predicate:7f86080a */

namespace actio::team {
namespace {
using portus::DbConnection;
using portus::DbDeadline;
using portus::Json;

struct Period { std::string id, status, startsOn, endsOn; };

struct Moved {
    std::vector<std::string> sprints, tasks, groups;
};

Json strings(const std::vector<std::string>& values) {
    auto list = Json::array();
    for (const auto& value : values) list.push_back(value);
    return list;
}

// The key order of the stored receipt. Reversing compares the text, so it must not change.
Json receipt(const Moved& moved) {
    return Json::object({{"sprintIds", strings(moved.sprints)}, {"taskIds", strings(moved.tasks)},
                         {"groupIds", strings(moved.groups)}});
}

[[noreturn]] void conflict(const std::string& message) { throw HttpReject(409, message); }

std::vector<Period> readPeriods(DbConnection& connection, DbDeadline deadline, std::string_view team, bool openOnly) {
    std::vector<Period> periods;
    const std::string sql = std::string("SELECT id, status, starts_on, ends_on FROM sprints WHERE id > $1 AND team_id = $2")
        + (openOnly ? " AND status <> 'closed'" : "") + " ORDER BY id LIMIT 1024";
    forEachRow(connection, deadline, sql, {team}, [&](const portus::DbRow& row) {
        periods.push_back({row.at(0).value(), row.at(1).value(), row.at(2).value(), row.at(3).value()});
    });
    return periods;
}

void refuseOverlap(DbConnection& connection, DbDeadline deadline, std::string_view to, const std::vector<Period>& sprints) {
    const auto destination = readPeriods(connection, deadline, to, true);
    for (const auto& sprint : sprints) {
        if (sprint.status == "closed") continue;
        for (const auto& other : destination) {
            if (other.startsOn <= sprint.endsOn && sprint.startsOn <= other.endsOn)
                conflict("移管先に期間が重なるスプリントがあります");
        }
    }
}

// Sprint pairs of one table: the sprint and the one planned after it.
template<class Visit>
void forEachLink(DbConnection& connection, DbDeadline deadline, std::string_view table, std::string_view team, Visit visit) {
    const auto sql = "SELECT sprint_id, next_sprint_id FROM " + std::string(table)
        + " WHERE sprint_id > $1 AND team_id = $2 ORDER BY sprint_id LIMIT 1024";
    forEachRow(connection, deadline, sql, {team}, [&](const portus::DbRow& row) { visit(row.at(0).value(), row.at(1)); });
}

void refuseSplitLinks(DbConnection& connection, DbDeadline deadline, std::string_view from, const std::set<std::string>& selected) {
    forEachLink(connection, deadline, "autonomous_sprint_runs", from, [&](const std::string& sprint, const auto& next) {
        if (selected.contains(sprint) || (next && selected.contains(*next)))
            conflict("先に自律スプリントの実行を解除してください");
    });
    forEachLink(connection, deadline, "sprint_gates", from, [&](const std::string& sprint, const auto& next) {
        if (next && selected.contains(sprint) != selected.contains(*next))
            conflict("現スプリントと次スプリントを同じチームに残してください");
    });
}

Moved planTransfer(DbConnection& connection, DbDeadline deadline, std::string_view from, std::string_view to,
                   const std::vector<Period>& sprints) {
    Moved moved;
    for (const auto& sprint : sprints) moved.sprints.push_back(sprint.id);
    if (moved.sprints.empty()) return moved;
    refuseOverlap(connection, deadline, to, sprints);
    refuseSplitLinks(connection, deadline, from, {moved.sprints.begin(), moved.sprints.end()});

    std::set<std::string> tasks, groups;
    for (const auto& sprint : moved.sprints) {
        forEachRow(connection, deadline, "SELECT id, team_id FROM tasks WHERE id > $1 AND sprint_id = $2 "
            "ORDER BY id LIMIT 1024 FOR UPDATE", {sprint}, [&](const portus::DbRow& row) {
            if (row.at(1) != from) conflict("スプリントの所属とタスクのチームが一致しません");
            tasks.insert(row.at(0).value());
        });
        forEachRow(connection, deadline, R"sql(
            SELECT DISTINCT g.id, g.team_id FROM backlog_groups g
            JOIN backlog_placements p ON p.group_id = g.id JOIN tasks t ON t.id = p.task_id
            WHERE g.id > $1 AND t.sprint_id = $2 ORDER BY g.id LIMIT 1024
            )sql", {sprint}, [&](const portus::DbRow& row) {
            if (row.at(1) != from) conflict("タスクとグループのチームが一致しません");
            groups.insert(row.at(0).value());
        });
    }
    const auto selected = strings(moved.sprints).dump();
    const auto listed = strings({groups.begin(), groups.end()}).dump();
    const auto shared = connection.query({R"sql(
        SELECT p.group_id FROM backlog_placements p LEFT JOIN tasks t ON t.id = p.task_id
        WHERE p.group_id IN (SELECT json_array_elements_text($1::json))
            AND (t.sprint_id IS NULL OR t.sprint_id NOT IN (SELECT json_array_elements_text($2::json)))
        ORDER BY p.group_id LIMIT 1
        )sql", {listed, selected}, 1}, deadline);
    if (!shared.empty()) conflict("移管対象外のタスクがグループに含まれています (" + shared.front().at(0).value() + ")");
    moved.tasks.assign(tasks.begin(), tasks.end());
    moved.groups.assign(groups.begin(), groups.end());
    return moved;
}

// The receipt to undo, or nothing when it was already undone.
std::optional<Json> recordedTransfer(DbConnection& connection, DbDeadline deadline, const SprintTransfer& input) {
    const auto& id = *input.reverseTransferId;
    const auto rows = connection.query({"SELECT from_team_id, to_team_id, moved_ids_json FROM sprint_transfers WHERE id = $1",
                                        {id}, 1}, deadline);
    if (rows.empty()) throw HttpReject(404, "移管の記録が見つかりません");
    if (rows.front().at(0) != input.toTeamId || rows.front().at(1) != input.fromTeamId)
        throw HttpReject(400, "移管記録と逆方向のチームを指定してください");
    if (!connection.query({"SELECT 1 FROM sprint_transfers WHERE reverses_id = $1", {id}, 1}, deadline).empty()) return std::nullopt;
    return Json::parse(rows.front().at(2).value());
}

void moveRows(DbConnection& connection, DbDeadline deadline, const SprintTransfer& input, const Moved& moved,
              const std::string& at) {
    const auto sprints = strings(moved.sprints).dump();
    const auto groups = strings(moved.groups).dump();
    // The table lock keeps these the same tasks that were just checked.
    connection.query({"UPDATE tasks SET team_id = $1, updated_at = $2::timestamp "
        "WHERE sprint_id IN (SELECT json_array_elements_text($3::json))", {input.toTeamId, at, sprints}, 0}, deadline);
    connection.query({"UPDATE backlog_groups SET team_id = $1 WHERE id IN (SELECT json_array_elements_text($2::json))",
                      {input.toTeamId, groups}, 0}, deadline);
    connection.query({"UPDATE sprints SET team_id = $1, revision = revision + 1, updated_at = $2::timestamptz "
        "WHERE id IN (SELECT json_array_elements_text($3::json))", {input.toTeamId, at, sprints}, 0}, deadline);
    for (const auto* table : {"sprint_gates", "sprint_gate_history", "sprint_scrum_master_events", "autonomous_sprint_events"}) {
        const auto sql = std::string("UPDATE ") + table + " SET team_id = $1 WHERE team_id = $2 "
            "AND sprint_id IN (SELECT json_array_elements_text($3::json))";
        connection.query({sql, {input.toTeamId, input.fromTeamId, sprints}, 0}, deadline);
    }
}

bool hexadecimal(std::string_view text) {
    return std::ranges::all_of(text, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}

// zod's z.uuid(): versions 1 to 8 with the RFC variant, or the nil and max values.
bool uuidText(std::string_view text) {
    if (text == "00000000-0000-0000-0000-000000000000" || text == "ffffffff-ffff-ffff-ffff-ffffffffffff") return true;
    if (text.size() != 36) return false;
    constexpr std::array<std::pair<std::size_t, std::size_t>, 5> parts{{{0, 8}, {9, 4}, {14, 4}, {19, 4}, {24, 12}}};
    for (const auto& [from, length] : parts) {
        if (!hexadecimal(text.substr(from, length)) || (from && text[from - 1] != '-')) return false;
    }
    return text[14] >= '1' && text[14] <= '8' && std::string_view("89abAB").contains(text[19]);
}
}

TransferInput parseSprintTransfer(const Json& body) {
    auto issues = Json::array();
    const auto reject = [&](std::string_view code, std::string_view key, std::string_view message) {
        issues.push_back(Json::object({{"code", code}, {"path", key.empty() ? Json::array() : Json::array({key})},
                                       {"message", message}}));
    };
    if (!body.is_object()) {
        reject("invalid_type", "", "Expected object");
        return {std::nullopt, std::move(issues)};
    }
    SprintTransfer transfer;
    const auto team = [&](const char* key, std::string& target) {
        const auto& value = body.at(key);
        if (validString(value)) target = trimPlanningInput(value.as_string());
        if (target.empty() || utf16Length(target) > 200) reject("invalid_value", key, "must be 1 to 200 characters");
    };
    team("fromTeamId", transfer.fromTeamId);
    team("toTeamId", transfer.toTeamId);
    if (const auto* apply = body.find("apply")) {
        if (!apply->is_bool()) reject("invalid_type", "apply", "must be a boolean");
        transfer.apply = apply->as_bool();
    }
    if (const auto* reverse = body.find("reverseTransferId")) {
        if (!uuidText(reverse->as_string())) reject("invalid_format", "reverseTransferId", "must be a UUID");
        transfer.reverseTransferId = reverse->as_string();
    }
    for (const auto& [key, value] : body.members()) {
        if (key != "fromTeamId" && key != "toTeamId" && key != "apply" && key != "reverseTransferId")
            reject("unrecognized_keys", key, "Unrecognized key");
    }
    if (!issues.items().empty()) return {std::nullopt, std::move(issues)};
    return {std::move(transfer), {}};
}

Json transferTeamSprints(DbConnection& connection, DbDeadline deadline, const SprintTransfer& input, std::string_view actor) { return ::augur::invoke_observed(::augur::ContractSpec{"C-197", "afdefc7e", "areas/team/sprint_transfer.cpp:201"}, actio::contracts::sprint_transfer, [&]() -> Json { /* augur-inject:contract-wrap:afdefc7e */
    if (input.fromTeamId == input.toTeamId) throw HttpReject(400, "移管元と移管先は別のチームを指定してください");
    const auto report = [&](const Json& transferId, const Moved& moved) {
        return Json::object({{"fromTeamId", input.fromTeamId}, {"toTeamId", input.toTeamId}, {"dryRun", !input.apply},
                             {"transferId", transferId}, {"sprintIds", strings(moved.sprints)},
                             {"taskIds", strings(moved.tasks)}, {"groupIds", strings(moved.groups)}});
    };
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) -> Json {
        lockPlanScopes(connection, deadline, {input.fromTeamId, input.toTeamId}, TaskLock::Exclusive);
        for (const auto& team : {std::min(input.fromTeamId, input.toTeamId), std::max(input.fromTeamId, input.toTeamId)}) {
            if (connection.query({"SELECT id FROM team_refs WHERE id = $1 FOR SHARE", {team}, 1}, deadline).empty())
                throw HttpReject(404, "チームが見つかりません (" + team + ")");
        }
        std::optional<Json> original;
        if (input.reverseTransferId) {
            original = recordedTransfer(connection, deadline, input);
            if (!original) return report(Json(), {});
        }
        auto sprints = readPeriods(connection, deadline, input.fromTeamId, false);
        if (original) {
            const auto& recorded = original->at("sprintIds").items();
            std::erase_if(sprints, [&](const Period& sprint) { return std::ranges::find(recorded, Json(sprint.id)) == recorded.end(); });
        }
        const auto moved = planTransfer(connection, deadline, input.fromTeamId, input.toTeamId, sprints);
        const auto document = receipt(moved).dump();
        if (original && document != original->dump())
            conflict("移管対象が記録から変わっています。現在の所属とグループを確認してください");
        if (!input.apply || moved.sprints.empty()) return report(Json(), moved);

        const auto id = portus::uuidv4();
        const auto at = portus::iso_time(portus::now_ms());
        moveRows(connection, deadline, input, moved, at);
        const auto reverses = input.reverseTransferId ? portus::DbText(*input.reverseTransferId) : portus::DbText();
        connection.query({"INSERT INTO sprint_transfers (id, from_team_id, to_team_id, actor_id, moved_ids_json, created_at, reverses_id) "
                          "VALUES ($1, $2, $3, $4, $5, $6, $7)",
                          {id, input.fromTeamId, input.toTeamId, actor, document, at, reverses}, 0}, deadline);
        return report(id, moved);
    });
}, connection, deadline, input, actor); /* augur-inject:contract-end:afdefc7e */ }
}
