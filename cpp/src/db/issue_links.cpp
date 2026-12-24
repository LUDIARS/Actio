// Domain: task-modules
#include "issue_links.hpp"
#include "json_query.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:9517217e */
#include "../../contracts/issue_links_contract.hpp" /* augur-inject:contract-predicate:3a907d42 */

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
                const IssueTarget& to, std::string_view kind, std::string_view author) {
    return !connection.query({R"sql(
        INSERT INTO issue_links(id, from_type, from_id, to_type, to_id, link_type, created_by, created_at)
        VALUES ($1, $2, $3, $4, $5, $6, $7, statement_timestamp() AT TIME ZONE 'UTC')
        ON CONFLICT (from_type, from_id, to_type, to_id, link_type) DO NOTHING RETURNING id
        )sql", {id, from.type, from.id, to.type, to.id, kind, author}, 1}, deadline).empty();
}
}

Json readIssueLinks(DbConnection& connection, DbDeadline deadline, const access::TaskViewer& viewer, const IssueTarget& target) { return ::augur::invoke_observed(::augur::ContractSpec{"C-85", "6c3f4fff", "src/db/issue_links.cpp:38"}, actio::contracts::issue_links, [&]() -> Json { /* augur-inject:contract-wrap:6c3f4fff */
    requireIssueTarget(connection, deadline, viewer, target);
    const auto outgoing = std::string(linkProjection) + " WHERE from_type = $1 AND from_id = $2";
    const auto incoming = std::string(linkProjection) + " WHERE to_type = $1 AND to_id = $2";
    return Json::object({
        {"outgoing", queryJsonRows(connection, deadline, outgoing, {target.type, target.id})},
        {"incoming", queryJsonRows(connection, deadline, incoming, {target.type, target.id})}
    });
}, connection, deadline, viewer, target); /* augur-inject:contract-end:6c3f4fff */ }

Json createIssueLink(DbConnection& connection, DbDeadline deadline, const access::TaskViewer& viewer, const Json& input) {
    const auto from = inputTarget(input, "fromType", "fromId");
    const auto to = inputTarget(input, "toType", "toId");
    const auto& kind = input.at("linkType").as_string();
    if (kind != "blocks" && kind != "blocked_by" && kind != "relates_to" && kind != "duplicates")
        throw WriteError("invalid body");
    if (from == to) throw WriteError("self-link not allowed");
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        // Serialize inverse inserts too. The unique index still enforces deduplication.
        connection.query({"LOCK TABLE issue_links IN SHARE ROW EXCLUSIVE MODE", {}, 0}, deadline);
        requireIssueTarget(connection, deadline, viewer, from);
        requireIssueTarget(connection, deadline, viewer, to);
        const auto id = portus::uuidv4();
        if (!insertLink(connection, deadline, id, from, to, kind, viewer.userId))
            return Json::object({{"ok", true}, {"deduped", true}});
        if (kind == "blocks" || kind == "blocked_by")
            insertLink(connection, deadline, portus::uuidv4(), to, from, kind == "blocks" ? "blocked_by" : "blocks", viewer.userId);
        return Json::object({{"ok", true}, {"id", id}});
    });
}

Json deleteIssueLink(DbConnection& connection, DbDeadline deadline, const access::TaskViewer& viewer, std::string_view id) {
    if (id.empty() || id.contains('\0')) throw WriteError("not found", 404);
    const auto links = connection.query({"SELECT from_type, from_id, to_type, to_id, link_type FROM issue_links WHERE id = $1", {id}, 1}, deadline);
    if (links.empty()) throw WriteError("not found", 404);
    const auto& link = links.front();
    try {
        requireIssueTarget(connection, deadline, viewer, {link.at(0).value(), link.at(1).value()});
        requireIssueTarget(connection, deadline, viewer, {link.at(2).value(), link.at(3).value()});
    } catch (const WriteError&) {
        // Never tell that a link exists between tasks the caller cannot see.
        throw WriteError("not found", 404);
    }
    // Creating "blocks" also wrote its inverse, so both rows go together.
    const auto& kind = link.at(4).value();
    const std::string inverse = kind == "blocks" ? "blocked_by" : kind == "blocked_by" ? "blocks" : "";
    if (connection.query({"DELETE FROM issue_links WHERE id = $1 OR (from_type = $2 AND from_id = $3 AND to_type = $4 "
                          "AND to_id = $5 AND link_type = $6) RETURNING id",
                          {id, link.at(2).value(), link.at(3).value(), link.at(0).value(), link.at(1).value(), inverse}, 2},
                         deadline).empty())
        throw WriteError("not found", 404);
    return Json::object({{"ok", true}});
}
}
