// Domain: autonomous-sprint
#include "tasks.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <set>
#include "planning_unicode.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
// Only the stamps this area writes: YYYY-MM-DDTHH:MM:SS.mmmZ.
std::optional<std::int64_t> parseMoment(const std::string& iso) {
    int year = 0, millis = 0;
    unsigned month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (iso.size() != 24 || std::sscanf(iso.c_str(), "%4d-%2u-%2uT%2u:%2u:%2u.%3dZ", &year, &month, &day, &hour, &minute,
                                        &second, &millis) != 7) return std::nullopt;
    const std::chrono::year_month_day date{std::chrono::year(year), std::chrono::month(month), std::chrono::day(day)};
    if (!date.ok()) return std::nullopt;
    return std::chrono::sys_days(date).time_since_epoch().count() * 86'400'000LL
        + hour * 3'600'000LL + minute * 60'000LL + second * 1000LL + millis;
}

bool blank(const Json& text) { return trimPlanningInput(text.as_string()).empty(); }
}

Json summarizeLoopTasks(const Json& tasks, const Json& run, const Moment& now) {
    const auto cutoff = static_cast<double>(now.ms) - run.at("stalledAfterMinutes").as_number() * 60'000;
    int done = 0, cancelled = 0, blocked = 0;
    auto stalled = Json::array();
    for (const auto& task : tasks.items()) {
        const auto& status = task.at("status").as_string();
        done += status == "done";
        cancelled += status == "cancelled";
        blocked += status == "blocked";
        if (status != "open" && status != "in_progress" && status != "blocked") continue;
        const auto claimed = task.at("id") == run.at("taskId") ? parseMoment(run.at("claimedAt").as_string()) : std::nullopt;
        const auto& updated = task.at("updatedAt");
        if (updated.is_null() && !claimed) continue;
        if (std::max(updated.as_number() * 1000, static_cast<double>(claimed.value_or(0))) <= cutoff)
            stalled.push_back(task.at("id"));
    }
    return Json::object({{"total", tasks.items().size()}, {"done", done}, {"cancelled", cancelled}, {"blocked", blocked},
                         {"stalledTaskIds", std::move(stalled)}});
}

Json eligibleTask(Gate& gate, const Json& tasks, const Json& run, const std::string& id) {
    const auto found = std::ranges::find_if(tasks.items(), [&](const Json& task) { return task.at("id") == Json(id); });
    if (found == tasks.items().end() || found->at("status") != Json("open") || found->at("executorType") != Json("ai")
        || found->at("projectId").as_string().empty() || found->at("assigneeId").as_string().empty()
        || (blank(found->at("description")) && blank(found->at("requirements"))))
        throw PlanError("スプリント内の定義済み・割当済みの未着手 AI タスクを選択してください");
    const auto& team = run.at("teamId").as_string();
    const auto row = gate.one(R"sql(SELECT blocked_by AS "blockedBy" FROM tasks WHERE id = $1 AND team_id = $2)sql",
                              {id, team}, " FOR UPDATE");
    auto dependencies = row ? row->at("blockedBy") : Json();
    if (dependencies.is_string()) {
        try {
            dependencies = Json::parse(dependencies.as_string());
        } catch (const portus::JsonError&) {
            dependencies = nullptr;  // Unreadable dependencies never authorize work.
        }
    }
    if (!dependencies.is_array() || !std::ranges::all_of(dependencies.items(),
            [](const Json& entry) { return !entry.as_string().empty(); }))
        throw PlanError("タスクの依存関係を確認できません");
    std::set<std::string> checked;
    for (const auto& dependency : dependencies.items()) {
        if (!checked.insert(dependency.as_string()).second) continue;
        const auto parent = gate.one("SELECT status FROM tasks WHERE id = $1 AND team_id = $2",
                                     {dependency.as_string(), team}, " FOR UPDATE");
        if (!parent || parent->at("status") != Json("done")) throw PlanError("同じチームで依存先の完了を確認できません");
    }
    return *found;
}

void requireNoManualExecution(Gate& gate, const std::string& team, const Json& tasks) {
    if (tasks.items().empty()) return;
    std::set<std::string> scope;
    for (const auto& task : tasks.items()) scope.insert(task.at("id").as_string());
    const auto active = gate.all(R"sql(SELECT task_ids AS "taskIds" FROM terpsichore_runs
        WHERE team_id = $1 AND state IN ('submitting', 'running', 'unknown') ORDER BY id)sql", {team});
    for (const auto& row : active) {
        const auto reserved = Json::parse(row.at("taskIds").as_string());
        if (!reserved.is_array() || std::ranges::any_of(reserved.items(),
                [&](const Json& id) { return id.is_string() && scope.contains(id.as_string()); }))
            throw PlanError("対象タスクに手動委託が残っています。受付結果と完了を確認してください");
    }
}
}
