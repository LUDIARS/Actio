// Domain: external-modules
#include "backlog.hpp"
#include <algorithm>
#include "../input/js_text.hpp"
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "../store/executor.hpp"
#include "write_input.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;
using Text = std::optional<std::string>;

constexpr const char* specSource = "praeforma-review";
constexpr const char* revisionSource = "praeforma-revision";

Text textOrNull(const Json& value) { return value.is_string() ? Text(value.as_string()) : Text(); }

std::optional<Json> specTask(const Sql& sql, const std::string& reference, const char* lock = "") {
    return sql.record(std::string("SELECT * FROM tasks WHERE source = $1 AND source_ref = $2") + lock, {specSource, reference});
}
Json taskRecord(const Sql& sql, const std::string& id) {
    return sql.record("SELECT * FROM tasks WHERE id = $1 FOR UPDATE", {id}).value_or(Json());
}
std::string fingerprintOf(const Json& row) { return portus::hex(portus::sha256(row.dump())); }

void requireAssignee(const Sql& sql, const std::string& team, const Registrar& registrar, const std::string& assignee) {
    if (registrar.localOwner && assignee == registrar.actor) return;
    if (!sql.row("SELECT 1 FROM team_members WHERE team_id = $1 AND user_id = $2", {team, assignee}))
        throw WriteError("チームの担当者を指定してください", 400);
}

void updateSpecTask(const Sql& sql, const Json& before, const std::string& actor, const Json& detail, const Json& input,
                    const std::string& requirements, const std::string& provenance, const std::string& timestamp) {
    const auto& id = before.at("id").as_string();
    const auto& status = before.at("status").as_string();
    if (status == "done" || status == "cancelled")
        throw WriteError("完了済みタスクの仕様は上書きできません。追加分を別のバックログとして登録してください", 409);
    const auto& assignee = input.at("assigneeId").as_string();
    Executor current;
    if (before.at("executor_type") == Json("ai")) current.type = "ai";
    current.ai = textOrNull(before.at("ai_executor"));
    const auto executor = alignExecutor(assignee, before.at("assignee_id").as_string(), current);
    const auto& spec = detail.at("spec");
    sql.run(R"sql(
        UPDATE tasks SET title = $1, description = $2, requirements = $3, assignee_id = $4, deadline = $5,
            estimated_minutes = $6, executor_type = $7, ai_executor = $8, plugin_payload = CAST($9 AS TEXT)::jsonb,
            updated_at = $10 WHERE id = $11
        )sql", {spec.at("title").as_string(), textOrNull(spec.at("description")), requirements, assignee,
            portus::iso_time(isoInstant(input.at("deadline").as_string()).value()), input.at("estimatedMinutes").dump(),
            executor.type, executor.ai, provenance, timestamp, id});
    const auto sprint = textOrNull(before.at("sprint_id"));
    if (!sprint || sprint->empty()) return;
    const auto after = taskRecord(sql, id);
    sql.run("UPDATE sprints SET revision = revision + 1, updated_at = $1 WHERE id = $2", {timestamp, sprint});
    sql.run(R"sql(
        INSERT INTO sprint_changes(id, sprint_id, kind, actor_id, reason, before_json, after_json, created_at)
        VALUES ($1, $2, 'spec_review', $3, $4, $5, $6, $7)
        )sql", {portus::uuidv4(), sprint, actor, input.at("reviewNote").as_string(), before.dump(), after.dump(), timestamp});
}

std::string createSpecTask(const Sql& sql, const std::string& team, const std::string& actor, const Json& detail,
                           const Json& input, const std::string& requirements, const std::string& provenance,
                           const std::string& reference, const std::string& timestamp) {
    const auto& spec = detail.at("spec");
    const auto& assignee = input.at("assigneeId").as_string();
    const auto executor = alignExecutor(assignee, {}, {});
    auto id = portus::uuidv4();
    sql.run(R"sql(
        INSERT INTO tasks(id, owner_id, assignee_id, project_id, team_id, lane, title, description, requirements,
            status, priority, deadline, estimated_minutes, source, source_ref, creator_type, kind, created_at, updated_at,
            plugin_payload, executor_type, ai_executor)
        VALUES ($1, $2, $3, $4, $5, 'backlog', $6, $7, $8, 'open', $9, $10, $11, $12, $13, 'human', 'task', $14, $14,
            CAST($15 AS TEXT)::jsonb, $16, $17)
        )sql", {id, actor, assignee, "pf:" + spec.at("projectId").as_string(), team, spec.at("title").as_string(),
            textOrNull(spec.at("description")), requirements, spec.at("priority") == Json("must") ? "high" : "medium",
            portus::iso_time(isoInstant(input.at("deadline").as_string()).value()), input.at("estimatedMinutes").dump(),
            specSource, reference, timestamp, provenance, executor.type, executor.ai});
    return id;
}
}

Json registeredSpecTask(const Sql& sql, const std::string& reference) {
    const auto row = specTask(sql, reference);
    if (!row) return {};
    return Json::object({{"id", row->at("id")}, {"fingerprint", fingerprintOf(*row)},
        {"requirements", row->at("requirements")}, {"estimatedMinutes", row->at("estimated_minutes")}});
}

std::string specRequirements(const Json& detail, const std::string& note) {
    const auto& spec = detail.at("spec");
    auto lines = "Pf " + spec.at("code").as_string() + " / version " + spec.at("version").dump() + " / "
        + spec.at("status").as_string() + "\n精査: " + note;
    for (const auto& item : detail.at("acceptance").items())
        if (item.at("enabled").as_bool()) lines += "\n- " + item.at("text").as_string();
    for (const auto& condition : spec.at("preconditions").items()) lines += "\n前提: " + condition.as_string();
    for (const auto& condition : spec.at("postconditions").items()) lines += "\n事後条件: " + condition.as_string();
    return lines;
}

Registration registerSpec(const Sql& sql, const std::string& team, const Registrar& registrar, const Json& detail,
                          const Json& input, std::int64_t now) {
    return sql.plan(team, false, [&](const Sql& locked) -> Registration {
        const auto& spec = detail.at("spec");
        if (detail.at("fingerprint") != input.at("fingerprint"))
            throw WriteError("確認後に Pf 仕様が変更されています。再精査してください", 409);
        if (spec.at("status") == Json("obsolete")) throw WriteError("廃止された仕様は登録できません", 400);
        requireAssignee(locked, team, registrar, input.at("assigneeId").as_string());
        const auto reference = team + ':' + spec.at("projectId").as_string() + ':' + spec.at("id").as_string();
        const auto before = specTask(locked, reference, " FOR UPDATE");
        // Schema: a string is never empty, so null and absent both mean "not reviewed against a registered task".
        const auto& reviewed = input.at("existingFingerprint");
        if (before && reviewed.is_null()) return {before->at("id").as_string(), false};
        if (!reviewed.is_null() && (!before || Json(fingerprintOf(*before)) != reviewed))
            throw WriteError("精査後に登録済みタスクが変更されています。再読み込みしてください", 409);

        const auto& note = input.at("reviewNote").as_string();
        const auto requirements = specRequirements(detail, note);
        const auto timestamp = portus::iso_time(now);
        const auto provenance = Json::object({{"praeforma", Json::object({{"projectId", spec.at("projectId")},
            {"specId", spec.at("id")}, {"version", spec.at("version")}, {"fingerprint", detail.at("fingerprint")},
            {"reviewedBy", registrar.actor}, {"reviewedAt", timestamp}, {"reviewNote", note}})}}).dump();
        std::string id;
        if (before) {
            id = before->at("id").as_string();
            updateSpecTask(locked, *before, registrar.actor, detail, input, requirements, provenance, timestamp);
        } else {
            id = createSpecTask(locked, team, registrar.actor, detail, input, requirements, provenance, reference, timestamp);
        }
        locked.run("INSERT INTO task_spec_reviews VALUES ($1, $2, $3, $4, $5, $6, $7, $8)", {portus::uuidv4(), id,
            registrar.actor, note, before ? before->dump() : "null", taskRecord(locked, id).dump(), detail.dump(), timestamp});
        return {id, !before};
    });
}

Json registeredRevisionTasks(const Sql& sql, const std::string& team, const std::string& project, std::vector<std::string> tasks) {
    auto found = Json::array();
    if (tasks.empty()) return found;
    const auto prefix = team + ':' + project + ':';
    auto references = Json::array();
    for (const auto& task : tasks) references.push_back(prefix + task);
    return sql.plan(team, false, [&](const Sql& locked) {
        const auto rows = locked.rows(R"sql(
            SELECT source_ref, id, status FROM tasks
            WHERE source = $1 AND source_ref IN (SELECT jsonb_array_elements_text($2::jsonb)) FOR UPDATE
            )sql", {revisionSource, references.dump()});
        for (const auto& row : rows)
            found.push_back(Json::object({{"pfTaskId", row.at(0).value().substr(prefix.size())},
                {"id", row.at(1).value()}, {"status", row.at(2).value()}}));
        return found;
    });
}

Registration registerRevisionTask(const Sql& sql, const std::string& team, const std::string& project, const std::string& task,
                                  const Registrar& registrar, const RevisionBacklog& backlog, const Json& input,
                                  std::int64_t now) {
    const auto reference = team + ':' + project + ':' + task;
    return sql.plan(team, false, [&](const Sql& locked) -> Registration {
        locked.row("SELECT pg_advisory_xact_lock(hashtextextended($1, 0))", {std::string(revisionSource) + ':' + reference});
        if (const auto existing = locked.row("SELECT id FROM tasks WHERE source = $1 AND source_ref = $2 FOR UPDATE",
                {revisionSource, reference})) return {existing->at(0).value(), false};
        const auto& assignee = input.at("assigneeId").as_string();
        requireAssignee(locked, team, registrar, assignee);
        const auto executor = alignExecutor(assignee, {}, {});
        const auto id = portus::uuidv4();
        locked.run(R"sql(
            INSERT INTO tasks(id, owner_id, assignee_id, project_id, team_id, lane, title, description, requirements,
                status, priority, deadline, estimated_minutes, source, source_ref, creator_type, kind, created_at, updated_at,
                executor_type, ai_executor)
            VALUES ($1, $2, $3, $4, $5, 'backlog', $6, $7, $8, 'open', 'medium', $9, $10, $11, $12, 'human', 'task',
                $13, $13, $14, $15)
            )sql", {id, registrar.actor, assignee, "pf:" + project, team, backlog.title, backlog.description,
                backlog.requirements, portus::iso_time(isoInstant(input.at("deadline").as_string()).value()),
                input.at("estimatedMinutes").dump(), revisionSource, reference, portus::iso_time(now), executor.type, executor.ai});
        return {id, true};
    });
}
}
