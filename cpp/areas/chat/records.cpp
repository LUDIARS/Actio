// Domain: chat-integration
#include "records.hpp"
#include <algorithm>
#include "all_rows.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:0d8a1121 */
#include "contracts/lease_contract.hpp" /* augur-inject:contract-predicate:5403b744 */

namespace actio::chat {
namespace {
using portus::Json;
// Bodies are small, but one query may return 16 MiB at most.
constexpr std::size_t page_size = 50;

void refuseNul(const std::vector<portus::DbText>& params) {
    for (const auto& value : params) {
        if (value && value->contains('\0')) throw std::invalid_argument("chat SQL parameter holds NUL");
    }
}
}

std::vector<portus::DbRow> Tx::query(std::string_view sql, std::vector<portus::DbText> params, std::size_t maxRows) {
    refuseNul(params);
    return connection_.query({sql, std::move(params), maxRows}, deadline_);
}

std::vector<portus::DbRow> Tx::queryAll(std::string_view sql, std::vector<portus::DbText> params) {
    refuseNul(params);
    return readAllRows(connection_, deadline_, sql, std::move(params));
}

Json Tx::get(std::string_view team, std::string_view kind, std::string_view id) {
    const auto rows = query("SELECT body FROM task_chat_records WHERE team_id=$1 AND kind=$2 AND id=$3", {team, kind, id});
    return rows.empty() ? Json() : parseJson(rows.front().at(0).value());
}

void Tx::put(std::string_view team, std::string_view kind, std::string_view id, const Json& value, std::int64_t now,
             std::string_view state, double revision) {
    const auto body = value.dump(), at = portus::iso_time(now), version = Json(revision).dump();
    run("INSERT INTO task_chat_records(team_id,kind,id,state,revision,body,updated_at) VALUES($1,$2,$3,$4,$5,$6,$7) "
        "ON CONFLICT(team_id,kind,id) DO UPDATE SET state=excluded.state,revision=excluded.revision,"
        "body=excluded.body,updated_at=excluded.updated_at", {team, kind, id, state, version, body, at});
}

std::vector<Json> Tx::all(std::string_view team, std::string_view kind) {
    std::vector<Json> result;
    for (const auto& row : queryAll("SELECT body FROM task_chat_records WHERE team_id=$1 AND kind=$2 ORDER BY id", {team, kind}))
        result.push_back(parseJson(row.at(0).value()));
    return result;
}

std::vector<Json> Tx::newest(std::string_view team, std::string_view kind, std::size_t limit) {
    std::vector<Json> result;
    limit = std::min<std::size_t>(limit, 200);
    while (result.size() < limit) {
        const auto size = std::min(page_size, limit - result.size());
        const auto count = std::to_string(size), offset = std::to_string(result.size());
        const auto rows = query("SELECT body FROM task_chat_records WHERE team_id=$1 AND kind=$2 "
                                "ORDER BY updated_at DESC,id LIMIT $3 OFFSET $4", {team, kind, count, offset}, size);
        for (const auto& row : rows) result.push_back(parseJson(row.at(0).value()));
        if (rows.size() < size) break;
    }
    return result;
}

std::unique_ptr<portus::DbConnection> Records::acquire(portus::DbDeadline deadline) {
    if (!services_.pool) throw portus::DbDisconnected("database is not configured");
    return services_.pool->acquire(deadline);
}

Json Records::get(std::string_view team, std::string_view kind, std::string_view id) {
    return transaction(team, [&](Tx& tx) { return tx.get(team, kind, id); });
}

std::vector<Json> Records::newest(std::string_view team, std::string_view kind, std::size_t limit) {
    return transaction(team, [&](Tx& tx) { return tx.newest(team, kind, limit); });
}

std::vector<Json> Records::allForTeam(std::string_view team, std::string_view kind) {
    return transaction(team, [&](Tx& tx) { return tx.all(team, kind); });
}

void Records::save(std::string_view team, std::string_view kind, std::string_view id, const Json& value,
                   std::int64_t now, std::string_view state) {
    transaction(team, [&](Tx& tx) { tx.put(team, kind, id, value, now, state); });
}

std::vector<Json> Records::connections() {
    return transaction("chat-catalog", [&](Tx& tx) {
        std::vector<Json> result;
        for (const auto& row : tx.queryAll("SELECT body FROM task_chat_records WHERE kind='connection' ORDER BY team_id,id",
                                           {})) result.push_back(parseJson(row.at(0).value()));
        return result;
    });
}

std::vector<Json> Records::catalog(std::string_view team, std::string_view kind) {
    return transaction("chat-catalog", [&](Tx& tx) { return tx.all(team, kind); });
}

bool leaseAvailable(const Lease& current, std::string_view owner, std::string_view now) { return ::augur::invoke_observed(::augur::ContractSpec{"C-261", "b73330d7", "areas/chat/records.cpp:100"}, actio::chat::contracts::chat_lease, [&]() -> bool { /* augur-inject:contract-wrap:b73330d7 */
    return current.owner == owner || current.expiresAt <= now;
}, current, owner, now); /* augur-inject:contract-end:b73330d7 */ }

bool Records::lease(std::string_view owner, std::int64_t now, std::int64_t duration) {
    return transaction("chat-runtime", [&](Tx& tx) {
        const auto rows = tx.query("SELECT owner,expires_at FROM task_chat_lease WHERE id='runtime'", {});
        if (!rows.empty()
            && !leaseAvailable({rows.front().at(0).value(), rows.front().at(1).value()}, owner, portus::iso_time(now)))
            return false;
        const auto expires = portus::iso_time(now + duration);
        tx.run("INSERT INTO task_chat_lease(id,owner,expires_at) VALUES('runtime',$1,$2) ON CONFLICT(id) DO UPDATE "
               "SET owner=excluded.owner,expires_at=excluded.expires_at", {owner, expires});
        return true;
    });
}

void Records::releaseLease(std::string_view owner) {
    transaction("chat-runtime", [&](Tx& tx) {
        tx.run("DELETE FROM task_chat_lease WHERE id='runtime' AND owner=$1", {owner});
    });
}

void Records::abandonLease(std::string_view owner) {
    if (request_) request_->releaseDb();
    Records(services_).releaseLease(owner);
}

void requireRevision(double actual, double expected) {
    if (actual != expected) throw ChatError("内容が更新されています。再読み込みして確認してください");
}
}
