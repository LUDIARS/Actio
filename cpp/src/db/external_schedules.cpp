// Domain: external-modules
#include "external_schedules.hpp"
#include <string>
#include <vector>
#include "all_rows.hpp"
#include "portus/id.hpp"
#include "external_input.hpp"
#include "external_rows.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:fcb626e3 */
#include "../../contracts/external_plan_create_contract.hpp" /* augur-inject:contract-predicate:d7af3e94 */
#include "../../contracts/external_plan_delete_contract.hpp" /* augur-inject:contract-predicate:781b7a99 */
#include "../../contracts/external_myplan_list_contract.hpp" /* augur-inject:contract-predicate:d7a4105d */
#include "../../contracts/external_myplan_create_contract.hpp" /* augur-inject:contract-predicate:6b93c219 */

namespace actio {
namespace {
using portus::Json;
using portus::DbConnection;
using portus::DbDeadline;

constexpr std::string_view planJson = R"sql(json_build_object(
    'id', id, 'userId', user_id, 'name', name, 'description', description, 'days', days,
    'startPeriod', start_period, 'duration', duration, 'eventType', event_type, 'isPrivate', is_private,
    'isActive', is_active,
    'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
    'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')))sql";

constexpr std::string_view myPlanJson = R"sql(json_build_object(
    'id', id, 'userId', user_id, 'groupId', group_id, 'name', name, 'patternType', pattern_type,
    'validFrom', valid_from, 'validUntil', valid_until, 'weeklySchedule', weekly_schedule, 'isActive', is_active,
    'priority', priority,
    'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
    'updatedAt', to_char(updated_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')))sql";

Json inserted(const std::vector<portus::DbRow>& rows) { return Json::parse(rows.at(0).at(0).value()); }
}

Json listPlans(DbConnection& connection, DbDeadline deadline, std::string_view user) {
    const auto sql = "SELECT " + std::string(planJson) + " FROM plans WHERE user_id = $1 ORDER BY created_at, id";
    return Json::object({{"plans", parseRows(readAllRows(connection, deadline, sql, {user}))}});
}

Json createPlan(DbConnection& connection, DbDeadline deadline, std::string_view user, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-60", "f0bf8a36", "src/db/external_schedules.cpp:39"}, actio::contracts::external_plan_create, [&]() -> Json { /* augur-inject:contract-wrap:f0bf8a36 */
    const auto plan = planCreate(input);
    const std::vector<std::optional<std::string>> values{
        portus::uuidv4(), std::string(user), plan.name, plan.description, plan.days, plan.startPeriod,
        plan.duration, plan.eventType, plan.isPrivate};
    const auto sql = R"sql(
        INSERT INTO plans(id, user_id, name, description, days, start_period, duration, event_type, is_private,
            is_active, created_at, updated_at)
        VALUES ($1, $2, $3, $4, $5::jsonb, $6::integer, $7::integer, $8, $9::boolean, true,
            statement_timestamp() AT TIME ZONE 'UTC', statement_timestamp() AT TIME ZONE 'UTC')
        RETURNING )sql" + std::string(planJson);
    return inserted(connection.query({sql, bindText(values), 1}, deadline));
}, connection, deadline, user, input); /* augur-inject:contract-end:f0bf8a36 */ }

Json listMyPlans(DbConnection& connection, DbDeadline deadline, std::string_view user) { return ::augur::invoke_observed(::augur::ContractSpec{"C-62", "ee17cd84", "src/db/external_schedules.cpp:53"}, actio::contracts::external_myplan_list, [&]() -> Json { /* augur-inject:contract-wrap:ee17cd84 */
    // Node sorts special patterns first and then by priority, keeping the database order for ties.
    const auto sql = "SELECT " + std::string(myPlanJson) + R"sql( FROM my_plans WHERE user_id = $1
        ORDER BY (pattern_type = 'special') DESC, priority DESC, created_at, id)sql";
    return Json::object({{"plans", parseRows(readAllRows(connection, deadline, sql, {user}))}});
}, connection, deadline, user); /* augur-inject:contract-end:ee17cd84 */ }

Json createMyPlan(DbConnection& connection, DbDeadline deadline, std::string_view user, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-63", "ed9b241e", "src/db/external_schedules.cpp:60"}, actio::contracts::external_myplan_create, [&]() -> Json { /* augur-inject:contract-wrap:ed9b241e */
    const auto plan = myPlanCreate(input);
    const std::vector<std::optional<std::string>> values{
        portus::uuidv4(), std::string(user), plan.groupId, plan.name, plan.patternType, plan.validFrom,
        plan.validUntil, plan.weeklySchedule, plan.priority};
    const auto sql = R"sql(
        INSERT INTO my_plans(id, user_id, group_id, name, pattern_type, valid_from, valid_until, weekly_schedule,
            is_active, priority, created_at, updated_at)
        VALUES ($1, $2, $3, $4, $5, $6, $7, $8::jsonb, true, $9::integer,
            statement_timestamp() AT TIME ZONE 'UTC', statement_timestamp() AT TIME ZONE 'UTC')
        RETURNING )sql" + std::string(myPlanJson);
    return inserted(connection.query({sql, bindText(values), 1}, deadline));
}, connection, deadline, user, input); /* augur-inject:contract-end:ed9b241e */ }

Json deletePlan(DbConnection& connection, DbDeadline deadline, std::string_view user, std::string_view plan,
                PlanKind kind) { return ::augur::invoke_observed(::augur::ContractSpec{"C-61", "48a277f2", "src/db/external_schedules.cpp:74"}, actio::contracts::external_plan_delete, [&]() -> Json { /* augur-inject:contract-wrap:48a277f2 */
    const bool mine = kind == PlanKind::MyPlan;
    const auto* missing = mine ? "MyPlan not found" : "Plan not found";
    if (plan.empty() || plan.contains('\0')) throw WriteError(missing, 404);
    // Node deletes the generated events and then the plan; one statement keeps both or neither.
    const std::string sql = std::string("WITH plan AS (DELETE FROM ") + (mine ? "my_plans" : "plans")
        + R"sql( WHERE id = $1 AND user_id = $2 RETURNING id),
        events AS (DELETE FROM personal_events WHERE user_id = $2 AND plan_id IN (SELECT id FROM plan))
        SELECT id FROM plan)sql";
    if (connection.query({sql, {plan, user}, 1}, deadline).empty()) throw WriteError(missing, 404);
    return Json::object({{"message", mine ? "MyPlan and associated events deleted"
                                          : "Plan and associated events deleted"}});
}, connection, deadline, user, plan, kind); /* augur-inject:contract-end:48a277f2 */ }
}
