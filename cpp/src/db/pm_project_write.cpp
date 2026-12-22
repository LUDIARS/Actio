#include "pm_project_write.hpp"
#include "pm_project_read.hpp"
#include "pm_source_config.hpp"
#include "portus/env.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:7fb01162 */
#include "../../contracts/pm_project_created.hpp" /* augur-inject:contract-predicate:ba67a9c4 */
#include "../../contracts/pm_project_updated.hpp" /* augur-inject:contract-predicate:3a8c0c1b */

namespace actio {
namespace {
void validateProjectInput(const portus::Json& input, bool creating) {
    const auto* name = input.find("name");
    const auto* config = input.find("sourceConfig");
    const auto& source = input.at("source").as_string();
    const auto* interval = input.find("syncIntervalMinutes");
    if ((creating && (!name || !config || (source != "github" && source != "notion")))
        || (name && (!validString(*name) || name->as_string().empty() || utf16Length(name->as_string()) > 200))
        || (config && !config->is_object()) || (interval && !isInteger(*interval, 1, 1440)))
        throw WriteError("Invalid request");
}
}

portus::Json createPmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             const portus::Json& input, std::string_view owner,
                             std::string_view configKey) { return ::augur::invoke_observed(::augur::ContractSpec{"C-74", "6f1fe79e", "src/db/pm_project_write.cpp:24"}, actio::contracts::pm_project_created, [&]() -> portus::Json { /* augur-inject:contract-wrap:6f1fe79e */
    validateProjectInput(input, true);
    const auto& source = input.at("source").as_string();
    const auto config = sealPmSourceConfig(source, input.at("sourceConfig"), {},
                                           configKey.empty() ? portus::get_env("ACTIO_CONFIG_KEY") : std::string(configKey));
    const auto id = portus::uuidv4();
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        connection.query({R"sql(
            INSERT INTO pm_projects (id, name, source, source_config, sync_interval_minutes, owner_id, created_at, updated_at)
            VALUES ($1, $2, $3, $4::jsonb, $5::integer, $6,
                CURRENT_TIMESTAMP AT TIME ZONE 'UTC', CURRENT_TIMESTAMP AT TIME ZONE 'UTC')
            )sql", {id, input.at("name").as_string(), source, config.dump(),
                     std::to_string(static_cast<int>(input.at("syncIntervalMinutes").as_number(15))), owner}, 0},
            deadline);
        return readPmProject(connection, deadline, id);
    });
}, connection, deadline, input); /* augur-inject:contract-end:6f1fe79e */ }

portus::Json updatePmProject(portus::DbConnection& connection, portus::DbDeadline deadline,
                             std::string_view id, const portus::Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-75", "28d00eed", "src/db/pm_project_write.cpp:43"}, actio::contracts::pm_project_updated, [&]() -> portus::Json { /* augur-inject:contract-wrap:28d00eed */
    if (id.empty() || id.contains('\0')) throw WriteError("Project not found", 404);
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        const auto* proposed = input.find("sourceConfig");
        const bool retainsToken = proposed && !proposed->find("token");
        const auto rows = connection.query({R"sql(
            SELECT source, CASE WHEN $2::boolean THEN source_config->>'token' END
            FROM pm_projects WHERE id = $1 FOR UPDATE
            )sql", {id, retainsToken ? "true" : "false"}, 1}, deadline);
        if (rows.empty()) throw WriteError("Project not found", 404);
        validateProjectInput(input, false);
        std::optional<std::string> config;
        if (proposed) {
            const auto& row = rows.front();
            const auto previous = portus::Json::object({{"token", row.at(1).value_or("")}});
            config = sealPmSourceConfig(row.at(0).value(), *proposed, previous,
                                       portus::get_env("ACTIO_CONFIG_KEY")).dump();
        }
        const auto* name = input.find("name");
        const auto* interval = input.find("syncIntervalMinutes");
        connection.query({R"sql(
            UPDATE pm_projects SET name = coalesce($2, name), source_config = coalesce($3::jsonb, source_config),
                sync_interval_minutes = coalesce($4::integer, sync_interval_minutes),
                updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
            WHERE id = $1
            )sql", {id, name ? std::optional(name->as_string()) : std::nullopt, std::move(config),
                     interval ? std::optional(std::to_string(static_cast<int>(interval->as_number()))) : std::nullopt}, 0},
            deadline);
        return readPmProject(connection, deadline, id);
    });
}, connection, deadline, id, input); /* augur-inject:contract-end:28d00eed */ }
}
