// Domain: external-modules
#include "implementation.hpp"
#include <algorithm>
#include "../input/js_order.hpp"
#include "../input/js_text.hpp"
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "../store/executor.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:3af719b3 */
#include "../contracts/implementation_state_contract.hpp" /* augur-inject:contract-predicate:c0f7920d */

namespace actio::plansupport {
namespace {
using portus::Json;

Json readReview(const Sql& sql, const ImplementationScope& scope, const Json& subject) {
    const auto& kind = subject.at("kind").as_string();
    const auto& id = subject.at("id").as_string();
    const auto tasks = sql.documents(R"sql(
        SELECT json_build_object('id', l.task_id, 'title', COALESCE(t.title, '削除済み・所属変更'),
            'status', COALESCE(t.status, 'missing'), 'revision', COALESCE(v.revision, 0),
            'specificationRevision', l.specification_revision, 'isBacklog', l.is_backlog <> 0)
        FROM pf_implementation_links l LEFT JOIN tasks t ON t.id = l.task_id AND t.team_id = l.team_id
        LEFT JOIN pf_implementation_task_versions v ON v.task_id = l.task_id
        WHERE l.team_id = $1 AND l.project_id = $2 AND l.subject_kind = $3 AND l.subject_id = $4 ORDER BY l.task_id
        )sql", {scope.team, scope.project, kind, id});
    const auto fingerprint = implementationFingerprint(subject, tasks);
    const auto confirmed = sql.row(R"sql(
        SELECT json_build_object('actorId', actor_id, 'confirmedAt', confirmed_at, 'note', note)
        FROM pf_implementation_reviews
        WHERE team_id = $1 AND project_id = $2 AND subject_kind = $3 AND subject_id = $4 AND fingerprint = $5
        )sql", {scope.team, scope.project, kind, id, fingerprint});
    return Json::object({{"kind", kind}, {"id", id}, {"title", subject.at("title")},
        {"specificationRevision", subject.at("revision")}, {"fingerprint", fingerprint}, {"tasks", tasks},
        {"confirmation", confirmed ? Json::parse(confirmed->at(0).value()) : Json()},
        {"state", implementationState(subject, tasks, confirmed.has_value())}});
}

std::string createBacklogTask(const Sql& sql, const ImplementationScope& scope, const Json& subject,
                              const std::string& actor, const Json& input, const std::string& timestamp) {
    const auto& assignee = input.at("assigneeId").as_string();
    if (!sql.row("SELECT 1 FROM team_members WHERE team_id = $1 AND user_id = $2", {scope.team, assignee}))
        throw WriteError("チームの担当者を指定してください", 400);
    const auto executor = alignExecutor(assignee, {}, {});
    auto id = portus::uuidv4();
    sql.run(R"sql(
        INSERT INTO tasks (id, owner_id, assignee_id, project_id, team_id, lane, title, description, requirements,
            status, priority, deadline, estimated_minutes, creator_type, kind, created_at, updated_at, executor_type, ai_executor)
        VALUES ($1, $2, $3, $4, $5, 'backlog', $6, $7, $8, 'open', 'medium', $9, $10, 'human', 'task', $11, $11, $12, $13)
        )sql", {id, actor, assignee, "pf:" + scope.project, scope.team, input.at("title").as_string(), input.at("note").as_string(),
            "Pf " + subject.at("kind").as_string() + '/' + subject.at("id").as_string() + "\n仕様版: "
                + subject.at("revision").as_string() + '\n' + subject.at("description").as_string(),
            portus::iso_time(isoInstant(input.at("deadline").as_string()).value()), input.at("estimatedMinutes").dump(),
            timestamp, executor.type, executor.ai});
    return id;
}
}

const shape::Type& manifestShape() {
    using namespace shape;
    static const auto type = object({{"projectId", text()}, {"teamId", text()},
        {"subjects", array(object({{"kind", oneOf({"spec", "scenario"})}, {"id", text().min(1)}, {"title", text()},
            {"revision", text().min(1)}, {"description", text()}}))}});
    return type;
}

const shape::Type& implementationActionShape() {
    using namespace shape;
    static const auto type = [] {
        const auto action = [](const char* name, Fields more) {
            Fields fields{{"action", constant(name)}, {"fingerprint", text().min(1)}, {"note", text().trim().min(1).max(5000)}};
            fields.insert(fields.end(), more.begin(), more.end());
            return std::pair<std::string, Type>(name, object(std::move(fields), Extra::Reject));
        };
        return tagged("action", {
            action("link", {{"taskId", text().min(1)}}),
            action("backlog", {{"title", text().trim().min(1).max(200)}, {"assigneeId", text().min(1)},
                {"deadline", instant()}, {"estimatedMinutes", number().integer().positive()}}),
            action("confirm", {})});
    }();
    return type;
}

std::string implementationState(const Json& subject, const Json& tasks, bool confirmed) { return ::augur::invoke_observed(::augur::ContractSpec{"C-215", "6c637961", "areas/plansupport/praeforma/implementation.cpp:84"}, actio::contracts::implementation_state, [&]() -> std::string { /* augur-inject:contract-wrap:6c637961 */
    const auto& items = tasks.items();
    if (items.empty()) return "unregistered";
    if (std::ranges::none_of(items, [&](const Json& task) { return task.at("specificationRevision") == subject.at("revision"); }))
        return "specification_changed";
    bool unfinished = false;
    for (const auto& task : items) {
        if (task.at("status") == Json("done")) continue;
        if (task.at("isBacklog").as_bool()) return "returned";
        unfinished = true;
    }
    return unfinished ? "in_progress" : confirmed ? "completed" : "awaiting_confirmation";
}, subject, tasks, confirmed); /* augur-inject:contract-end:6c637961 */ }

std::string implementationFingerprint(const Json& subject, const Json& tasks) {
    auto sorted = tasks.items();
    std::ranges::stable_sort(sorted, [](const Json& a, const Json& b) {
        return localeCompare(a.at("id").as_string(), b.at("id").as_string()) < 0;
    });
    const auto source = Json::object({{"revision", subject.at("revision")}, {"tasks", Json(std::move(sorted))}});
    return portus::hex(portus::sha256(source.dump()));
}

Json listImplementation(const Sql& sql, const ImplementationScope& scope, const Json& subjects) {
    return sql.plan(scope.team, false, [&](const Sql& locked) {
        auto reviews = Json::array();
        for (const auto& subject : subjects.items()) reviews.push_back(readReview(locked, scope, subject));
        return reviews;
    });
}

Json changeImplementation(const Sql& sql, const ImplementationScope& scope, const Json& subject,
                          const std::string& actor, const Json& input, std::int64_t now) {
    return sql.plan(scope.team, true, [&](const Sql& locked) {
        const auto before = readReview(locked, scope, subject);
        if (before.at("fingerprint") != input.at("fingerprint"))
            throw WriteError("仕様またはタスクが変更されています。再読み込みしてください", 409);
        const auto timestamp = portus::iso_time(now);
        const auto& action = input.at("action").as_string();
        const auto& kind = subject.at("kind").as_string();
        const auto& id = subject.at("id").as_string();
        const auto& note = input.at("note").as_string();
        if (action == "confirm") {
            if (before.at("state") != Json("awaiting_confirmation"))
                throw WriteError("現行仕様のタスク完了後に人間が確認してください", 409);
            locked.run("INSERT INTO pf_implementation_reviews VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9)",
                {portus::uuidv4(), scope.team, scope.project, kind, id, before.at("fingerprint").as_string(), actor, note, timestamp});
            return readReview(locked, scope, subject);
        }
        std::string task;
        if (action == "backlog") {
            task = createBacklogTask(locked, scope, subject, actor, input, timestamp);
        } else {
            task = input.at("taskId").as_string();
            if (!locked.row("SELECT id FROM tasks WHERE id = $1 AND team_id = $2 AND kind = 'task' FOR UPDATE", {task, scope.team}))
                throw WriteError("同じチームのタスクを指定してください", 400);
        }
        const bool returned = action == "backlog" && !before.at("tasks").items().empty();
        locked.run(R"sql(
            INSERT INTO pf_implementation_links VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10)
            ON CONFLICT(team_id, project_id, subject_kind, subject_id, task_id) DO UPDATE SET
                specification_revision = excluded.specification_revision, actor_id = excluded.actor_id,
                note = excluded.note, linked_at = excluded.linked_at
            )sql", {scope.team, scope.project, kind, id, task, subject.at("revision").as_string(), returned ? "1" : "0", actor, note, timestamp});
        return readReview(locked, scope, subject);
    });
}
}
