#include "external_reminders.hpp"
#include <string>
#include "external_rows.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:b6da9982 */
#include "../../contracts/external_reminder_list_contract.hpp" /* augur-inject:contract-predicate:e9f65b91 */

namespace actio {
portus::Json listReminders(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                           bool pendingOnly) { return ::augur::invoke_observed(::augur::ContractSpec{"C-64", "4d80ff4f", "src/db/external_reminders.cpp:6"}, actio::contracts::external_reminder_list, [&]() -> portus::Json { /* augur-inject:contract-wrap:4d80ff4f */
    std::string sql = R"sql(SELECT json_build_object(
        'id', id, 'userId', user_id, 'title', title, 'description', description, 'remindAt', remind_at,
        'repeatRule', repeat_rule, 'status', status, 'source', source, 'originalText', original_text,
        'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
        'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
        FROM reminders WHERE user_id = $1)sql";
    // remind_at is ISO 8601 text, so the text order is the time order Node relies on.
    sql += pendingOnly ? " AND status = 'pending' ORDER BY remind_at, id" : " ORDER BY remind_at DESC, id";
    return portus::Json::object({{"reminders", parseRows(connection.query({sql, {user}, portus::db_max_rows},
                                                                           deadline))}});
}, connection, deadline, user, pendingOnly); /* augur-inject:contract-end:4d80ff4f */ }
}
