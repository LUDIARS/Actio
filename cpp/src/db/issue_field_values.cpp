#include "issue_field_values.hpp"
#include "issue_fields.hpp"
#include "portus/id.hpp"
#include "json_query.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:6f29d807 */
#include "../../contracts/issue_field_values_contract.hpp" /* augur-inject:contract-predicate:aacca161 */

namespace actio {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;

Json putIssueFieldValue(DbConnection& connection, DbDeadline deadline, const IssueTarget& target,
                        std::string_view module, std::string_view field, const Json& definition, const Json& input) {
    requireIssueTarget(connection, deadline, target);
    const auto* value = input.find("value");
    if (!value) throw WriteError("body must contain 'value'");
    const auto error = validateIssueField(definition, target.type, *value);
    if (!error.empty()) throw WriteError(error);
    const auto json = value->dump();
    connection.query({R"sql(
        INSERT INTO custom_field_values(id, module_id, field_id, target_type, target_id, value, updated_at)
        VALUES ($1, $2, $3, $4, $5, $6::jsonb, statement_timestamp() AT TIME ZONE 'UTC')
        ON CONFLICT (module_id, field_id, target_type, target_id) DO UPDATE
        SET value = EXCLUDED.value, updated_at = EXCLUDED.updated_at
        )sql", {portus::uuidv4(), module, field, target.type, target.id, json}, 0}, deadline);
    return Json::object({{"ok", true}});
}

Json readIssueFieldValues(DbConnection& connection, DbDeadline deadline, const IssueTarget& target) { return ::augur::invoke_observed(::augur::ContractSpec{"C-87", "dc4fef75", "src/db/issue_field_values.cpp:10"}, actio::contracts::issue_field_values, [&]() -> Json { /* augur-inject:contract-wrap:dc4fef75 */
    requireIssueTarget(connection, deadline, target);
    return Json::object({{"values", queryJsonRows(connection, deadline, {R"sql(
        SELECT json_build_object(
            'id', id, 'moduleId', module_id, 'fieldId', field_id,
            'targetType', target_type, 'targetId', target_id, 'value', value,
            'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
        FROM custom_field_values WHERE target_type = $1 AND target_id = $2
        )sql", {target.type, target.id}, portus::db_max_rows})}});
}, connection, deadline, target); /* augur-inject:contract-end:dc4fef75 */ }

Json deleteIssueFieldValue(DbConnection& connection, DbDeadline deadline, const IssueTarget& target,
                           std::string_view module, std::string_view field) {
    requireIssueTarget(connection, deadline, target);
    if (module.contains('\0') || field.contains('\0')) throw WriteError("not found", 404);
    const auto rows = connection.query({R"sql(
        DELETE FROM custom_field_values WHERE target_type = $1 AND target_id = $2
            AND module_id = $3 AND field_id = $4 RETURNING id
        )sql", {target.type, target.id, module, field}, 1}, deadline);
    if (rows.empty()) throw WriteError("not found", 404);
    return Json::object({{"ok", true}});
}
}
