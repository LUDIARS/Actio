// WebSocket commands of src/ws/commands/pm.ts. A WriteError's message is the command_error the client sees.
#include "pm_conflict_write.hpp"
#include "pm_project_read.hpp"
#include "pm_resource_read.hpp"
#include "../../src/db/pm_source_config.hpp"  // contracts/ has a header of the same name
#include "pm_task_validation_write.hpp"
#include "portus/id.hpp"
#include "portus/postgres_transaction.hpp"
#include "routes.hpp"
#include "task_input.hpp"
#include "write_input.hpp"

namespace actio::pm {
namespace {
using portus::Json;

std::string requireText(const Json& payload, const char* name) {
    const auto& value = payload.at(name);
    if (!validString(value) || value.as_string().empty()) throw WriteError(std::string(name) + " is required");
    return value.as_string();
}

std::optional<std::string> interval(const Json& payload) {
    const auto* value = payload.find("syncIntervalMinutes");
    if (!value) return std::nullopt;
    if (!isInteger(*value, 1, 1440)) throw WriteError("syncIntervalMinutes must be an integer between 1 and 1440");
    return value->dump();
}

Json sealConfig(Call& call, const std::string& source, const Json& config, const Json& previous) {
    // Node reports the root of a value that is no object as an empty path.
    if (!config.is_object()) throw WriteError("sourceConfig が不正です: ");
    return sealPmSourceConfig(source, config, previous, call.services.setting("ACTIO_CONFIG_KEY"));
}

Project requireProject(Call& call, const Json& payload) {
    auto project = findProject(call.db(), call.deadline, requireText(payload, "id"));
    if (!project) throw WriteError("Project not found", 404);
    return std::move(*project);
}

Json requireTask(Call& call, const Json& payload) {
    auto task = readPmTask(call.db(), call.deadline, requireText(payload, "taskId"));
    if (task.is_null()) throw WriteError("Task not found", 404);
    return task;
}

Json createProject(Call& call, const Json& payload) {
    const auto name = requireText(payload, "name");
    const auto& source = payload.at("source").as_string();
    if (source != "github" && source != "notion") throw WriteError("source must be 'github' or 'notion'");
    const auto config = sealConfig(call, source, payload.at("sourceConfig"), {}).dump();
    const auto minutes = interval(payload).value_or("15");
    const auto id = portus::uuidv4();
    call.db().query({R"sql(
        INSERT INTO pm_projects (id, name, source, source_config, sync_interval_minutes, owner_id, created_at, updated_at)
        VALUES ($1, $2, $3, $4::jsonb, $5::integer, $6,
            CURRENT_TIMESTAMP AT TIME ZONE 'UTC', CURRENT_TIMESTAMP AT TIME ZONE 'UTC')
        )sql", {id, name, source, config, minutes, call.principal.id}, 0}, call.deadline);
    call.services.activity->write(call.principal.id, "", "PMプロジェクト作成", "「" + name + "」(" + source + ")");
    return readPmProject(call.db(), call.deadline, id);
}

Json updateProject(Call& call, const Json& payload) {
    const auto id = requireText(payload, "id");
    return portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction&) {
        const auto rows = call.db().query({"SELECT source, source_config->>'token' FROM pm_projects WHERE id = $1 FOR UPDATE",
                                           {id}, 1}, call.deadline);
        if (rows.empty()) throw WriteError("Project not found", 404);
        const auto& source = rows.front().at(0).value();
        if (source != "github" && source != "notion") throw WriteError("未対応のソースです: " + source);
        const auto minutes = interval(payload);
        std::optional<std::string> config;
        if (const auto* proposed = payload.find("sourceConfig"))
            config = sealConfig(call, source, *proposed, Json::object({{"token", rows.front().at(1).value_or("")}})).dump();
        const auto& name = payload.at("name").as_string();
        call.db().query({R"sql(
            UPDATE pm_projects SET name = coalesce(nullif($2, ''), name), source_config = coalesce($3::jsonb, source_config),
                sync_interval_minutes = coalesce($4::integer, sync_interval_minutes),
                updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC' WHERE id = $1
            )sql", {id, name, config, minutes}, 0}, call.deadline);
        return readPmProject(call.db(), call.deadline, id);
    });
}

Json deleteProjectCommand(Operations& operations, Call& call, const Json& payload) {
    const auto project = requireProject(call, payload);
    call.releaseDb();
    return delegatedToNode(call.services) ? askNode(call.services, "DELETE", project.id, "")
        : deleteAnswer(operations, call.services, project, call.principal.id);
}

Json syncCommand(Operations& operations, Call& call, const Json& payload) {
    const auto project = requireProject(call, payload);
    call.releaseDb();
    auto answer = delegatedToNode(call.services) ? askNode(call.services, "POST", project.id, "/sync")
        : syncAnswer(operations, call.services, project, call.principal.id);
    const auto& result = answer.at("result");
    if (!project.ownerId.empty() && project.ownerId != call.principal.id)
        call.services.push->notify({project.ownerId}, "pm.sync_completed", Json::object({
            {"projectId", project.id}, {"projectName", project.name}, {"created", result.at("created")},
            {"updated", result.at("updated")}, {"conflicts", result.at("conflicts")}}));
    return answer;
}

Json updateTaskCommand(Call& call, const Json& payload) {
    const auto task = requireTask(call, payload);
    const auto project = findProject(call.db(), call.deadline, task.at("projectId").as_string());
    call.releaseDb();
    auto updated = editTask(call.services, task, socketTaskPatch(payload));
    if (project && !project->ownerId.empty() && project->ownerId != call.principal.id) {
        const auto& title = updated.at("title").as_string().empty() ? task.at("title") : updated.at("title");
        call.services.push->notify({project->ownerId}, "pm.task_updated", Json::object({
            {"projectId", project->id}, {"taskId", task.at("id")}, {"title", title}}));
    }
    return updated;
}

Json resolveConflict(Call& call, const Json& payload) {
    const auto id = requireText(payload, "conflictId");
    const auto& resolution = payload.at("resolution").as_string();
    const auto& data = payload.at("resolvedData");
    const bool manual = resolution == "manual" && !data.is_null() && data != Json(false) && data != Json(0) && data != Json("");
    if (resolution != "force_external" && resolution != "keep_local" && !manual)
        throw WriteError("resolution must be force_external, keep_local, or manual with resolvedData");
    auto input = Json::object({{"resolution", resolution}});
    // An unknown field makes the merge refuse a value that is no object, after the 404 and 409 checks.
    if (manual) input.set("resolvedData", data.is_object() ? data : Json::object({{"", data}}));
    return resolvePmConflict(call.db(), call.deadline, id, input);
}
}

void addCommands(Area& area, const std::shared_ptr<Operations>& operations) {
    // Node waits for the whole sync, so this command may outlive the usual eight seconds.
    constexpr auto slow = std::chrono::seconds(120);
    area.command("pm", "create_project", createProject);
    area.command("pm", "update_project", updateProject);
    area.command("pm", "delete_project", [operations](Call& call, const Json& payload) {
        return deleteProjectCommand(*operations, call, payload);
    });
    area.command("pm", "sync", [operations](Call& call, const Json& payload) {
        return syncCommand(*operations, call, payload);
    }, {}, slow);
    area.command("pm", "update_task", updateTaskCommand);
    area.command("pm", "resolve_conflict", resolveConflict);
    area.command("pm", "validate_task", [](Call& call, const Json& payload) {
        return validatePmTask(call.db(), call.deadline, requireTask(call, payload).at("id").as_string());
    });
}
}
