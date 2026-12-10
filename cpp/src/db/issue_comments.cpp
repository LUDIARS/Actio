#include "issue_comments.hpp"
#include "actio/local_owner.hpp"
#include "json_query.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:7c532562 */
#include "../../contracts/issue_comments_contract.hpp" /* augur-inject:contract-predicate:17c693a9 */
#include "../../contracts/issue_comment_created.hpp" /* augur-inject:contract-predicate:7e7ddc35 */

namespace actio {
namespace {
using portus::DbConnection;
using portus::DbDeadline;
using portus::Json;

const std::string& commentBody(const Json& input) {
    const auto& body = input.at("body").as_string();
    if (!validString(input.at("body")) || body.empty() || utf16Length(body) > 10'000)
        throw WriteError("invalid body");
    return body;
}

void requireCommentId(std::string_view id) {
    if (id.empty() || id.contains('\0')) throw WriteError("not found or not author", 404);
}

Json commentMutation(const std::vector<portus::DbRow>& rows) {
    if (rows.empty()) throw WriteError("not found or not author", 404);
    return Json::object({{"ok", true}});
}
}

Json readIssueComments(DbConnection& connection, DbDeadline deadline, const IssueTarget& target) { return ::augur::invoke_observed(::augur::ContractSpec{"C-86", "9100ab06", "src/db/issue_comments.cpp:29"}, actio::contracts::issue_comments, [&]() -> Json { /* augur-inject:contract-wrap:9100ab06 */
    requireIssueTarget(connection, deadline, target);
    return Json::object({{"comments", queryJsonRows(connection, deadline, {R"sql(
        SELECT json_build_object(
            'id', id, 'targetType', target_type, 'targetId', target_id, 'authorId', author_id,
            'body', body, 'replyTo', reply_to,
            'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
            'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
        FROM comments WHERE target_type = $1 AND target_id = $2 ORDER BY created_at
        )sql", {target.type, target.id}, portus::db_max_rows})}});
}, connection, deadline, target); /* augur-inject:contract-end:9100ab06 */ }

Json issueCommentCreated(std::string_view id, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-81", "82de6ff1", "src/db/issue_comments.cpp:44"}, actio::contracts::issue_comment_created, [&]() -> Json { /* augur-inject:contract-wrap:82de6ff1 */
    return Json::object({{"id", id}, {"targetType", input.at("targetType")},
        {"targetId", input.at("targetId")}, {"authorId", local_owner_id}, {"body", input.at("body")}});
}, id, input); /* augur-inject:contract-end:82de6ff1 */ }

Json createIssueComment(DbConnection& connection, DbDeadline deadline, const Json& input) {
    const auto& type = input.at("targetType").as_string();
    const auto& targetId = input.at("targetId").as_string();
    const auto& body = commentBody(input);
    const auto* reply = input.find("replyTo");
    if ((type != "event" && type != "task") || targetId.empty() || targetId.contains('\0')
        || (reply && (!validString(*reply) || reply->as_string().empty())))
        throw WriteError("invalid body");
    requireIssueTarget(connection, deadline, {type, targetId});
    const auto id = portus::uuidv4();
    const auto replyId = reply ? portus::DbText(reply->as_string()) : std::nullopt;
    connection.query({R"sql(
        INSERT INTO comments(id, target_type, target_id, author_id, body, reply_to, created_at, updated_at)
        VALUES ($1, $2, $3, $4, $5, $6, statement_timestamp() AT TIME ZONE 'UTC', statement_timestamp() AT TIME ZONE 'UTC')
        )sql", {id, type, targetId, local_owner_id, body, replyId}, 0}, deadline);
    return Json::object({{"ok", true}, {"id", id}});
}

Json updateIssueComment(DbConnection& connection, DbDeadline deadline, std::string_view id, const Json& input) {
    const auto& body = commentBody(input);
    requireCommentId(id);
    return commentMutation(connection.query({R"sql(
        UPDATE comments SET body = $3, updated_at = statement_timestamp() AT TIME ZONE 'UTC'
        WHERE id = $1 AND author_id = $2 RETURNING id
        )sql", {id, local_owner_id, body}, 1}, deadline));
}

Json deleteIssueComment(DbConnection& connection, DbDeadline deadline, std::string_view id) {
    requireCommentId(id);
    return commentMutation(connection.query({
        "DELETE FROM comments WHERE id = $1 AND author_id = $2 RETURNING id", {id, local_owner_id}, 1
    }, deadline));
}
}
