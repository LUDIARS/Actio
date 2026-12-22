#include "issue_links.hpp"
#include "actio/local_owner.hpp"
#include "json_query.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:9517217e */
#include "../../contracts/issue_links_contract.hpp" /* augur-inject:contract-predicate:c630abef */

namespace actio {
namespace {
using portus::DbConnection;
using portus::DbDeadline;
using portus::Json;
constexpr std::string_view linkProjection = R"sql(
    SELECT json_build_object(
        'id', id, 'fromType', from_type, 'fromId', from_id, 'toType', to_type, 'toId', to_id,
        'linkType', link_type, 'createdBy', created_by,
        'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
    FROM issue_links
    )sql";

IssueTarget inputTarget(const Json& input, std::string_view typeKey, std::string_view idKey) {
    const auto& type = input.at(typeKey).as_string();
    const auto& id = input.at(idKey).as_string();
    if ((type != "event" && type != "task") || id.empty() || id.contains('\0')) throw WriteError("invalid body");
    return {type, id};
}

bool insertLink(DbConnection& connection, DbDeadline deadline, std::string_view id, const IssueTarget& from,
                const IssueTarget& to, std::string_view kind) {
    return !connection.query({R"sql(
        INSERT INTO issue_links(id, from_type, from_id, to_type, to_id, link_type, created_by, created_at)
        VALUES ($1, $2, $3, $4, $5, $6, $7, statement_timestamp() AT TIME ZONE 'UTC')
        ON CONFLICT (from_type, from_id, to_type, to_id, link_type) DO NOTHING RETURNING id
        )sql", {id, from.type, from.id, to.type, to.id, kind, local_owner_id}, 1}, deadline).empty();
}
}

Json readIssueLinks(DbConnection& connection, DbDeadline deadline, const IssueTarget& target) { return ::augur::invoke_observed(::augur::ContractSpec{"C-85", "b461a8d2", "src/db/issue_links.cpp:38"}, actio::contracts::issue_links, [&]() -> Json { /* augur-inject:contract-wrap:b461a8d2 */
    requireIssueTarget(connection, deadline, target);
    const auto outgoing = std::string(linkProjection) + " WHERE from_type = $1 AND from_id = $2";
    const auto incoming = std::string(linkProjection) + " WHERE to_type = $1 AND to_id = $2";
    return Json::object({
        {"outgoing", queryJsonRows(connection, deadline, {outgoing, {target.type, target.id}, portus::db_max_rows})},
        {"incoming", queryJsonRows(connection, deadline, {incoming, {target.type, target.id}, portus::db_max_rows})}
    });
}, connection, deadline, target); /* augur-inject:contract-end:b461a8d2 */ }

Json createIssueLink(DbConnection& connection, DbDeadline deadline, const Json& input) {
    const auto from = inputTarget(input, "fromType", "fromId");
    const auto to = inputTarget(input, "toType", "toId");
    const auto& kind = input.at("linkType").as_string();
    if (kind != "blocks" && kind != "blocked_by" && kind != "relates_to" && kind != "duplicates")
        throw WriteError("invalid body");
    if (from == to) throw WriteError("self-link not allowed");
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        // Serialize inverse inserts too. The unique index still enforces deduplication.
        connection.query({"LOCK TABLE issue_links IN SHARE ROW EXCLUSIVE MODE", {}, 0}, deadline);
        requireIssueTarget(connection, deadline, from);
        requireIssueTarget(connection, deadline, to);
        const auto id = portus::uuidv4();
        if (!insertLink(connection, deadline, id, from, to, kind))
            return Json::object({{"ok", true}, {"deduped", true}});
        if (kind == "blocks" || kind == "blocked_by")
            insertLink(connection, deadline, portus::uuidv4(), to, from, kind == "blocks" ? "blocked_by" : "blocks");
        return Json::object({{"ok", true}, {"id", id}});
    });
}

Json deleteIssueLink(DbConnection& connection, DbDeadline deadline, std::string_view id) {
    if (id.empty() || id.contains('\0')) throw WriteError("not found", 404);
    const auto rows = connection.query({R"sql(
        DELETE FROM issue_links AS link WHERE link.id = $1
          AND (link.from_type <> 'task' OR EXISTS (SELECT 1 FROM tasks WHERE id = link.from_id))
          AND (link.to_type <> 'task' OR EXISTS (SELECT 1 FROM tasks WHERE id = link.to_id))
        RETURNING id
        )sql", {id}, 1}, deadline);
    if (rows.empty()) throw WriteError("not found", 404);
    return Json::object({{"ok", true}});
}
}
