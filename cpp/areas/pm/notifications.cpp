#include "notifications.hpp"
#include <algorithm>
#include <cstdio>
#include "portus/id.hpp"
#include "portus/util.hpp"

namespace actio::pm {
namespace {
using portus::Json;

Notification make(std::string_view event, const TaskRef& task, std::string title, std::string body, std::string_view version) {
    const std::string name(event);
    return {name, task.id, std::move(title), std::move(body), name + ':' + task.id + ':' + std::string(version),
            "/pm/" + portus::percent_encode_component(task.project)};
}
}

std::string joined(std::span<const std::string> values) {
    std::string text;
    for (const auto& value : values) text += (text.empty() && &value == &values.front() ? "" : ", ") + value;
    return text;
}

Notification taskCreated(const TaskRef& task, std::string_view version) {
    return make("pm.task.created", task, "PM タスク追加: " + task.title, "外部ソースに新しいタスクが追加されました", version);
}

std::vector<Notification> externalChange(const TaskRef& task, const Json& base, const Json& external,
                                         std::string_view changeType, std::span<const std::string> fields,
                                         std::string_view version) {
    std::vector<Notification> news;
    if (changeType == "closed")
        news.push_back(make("pm.task.closed", task, "PM タスク完了: " + task.title, "外部ソースでクローズされました", version));
    else if (changeType == "reopened")
        news.push_back(make("pm.task.reopened", task, "PM タスク再オープン: " + task.title, "外部ソースで再オープンされました", version));
    else
        news.push_back(make("pm.task.updated", task, "PM タスク更新: " + task.title, "変更: " + joined(fields), version));
    std::vector<std::string> added;
    const auto& before = base.at("assignees").items();
    for (const auto& assignee : external.at("assignees").items())
        if (std::ranges::find(before, assignee) == before.end()) added.push_back(assignee.as_string());
    if (!added.empty())
        news.push_back(make("pm.task.assigned", task, "PM 担当変更: " + task.title, "追加: " + joined(added), version));
    return news;
}

Notification conflictNews(ConflictNews kind, const TaskRef& task, std::string detail, std::string_view version) {
    const auto [event, title] = [&]() -> std::pair<const char*, const char*> {
        switch (kind) {
        case ConflictNews::Pending: return {"pm.sync.conflict", "PM コンフリクト (解決待ち)"};
        case ConflictNews::AutoMerged: return {"pm.sync.auto_merged", "PM 自動マージ"};
        case ConflictNews::ModelMerged: return {"pm.sync.claude_merged", "PM LLM マージ"};
        case ConflictNews::ForcedExternal: break;
        }
        return {"pm.sync.force_external", "PM 外部優先で上書き"};
    }();
    return make(event, task, std::string(title) + ": " + task.title, std::move(detail), version);
}

Notification writebackNews(bool ok, const TaskRef& task, std::string detail, std::string_view version) {
    return make(ok ? "pm.writeback.success" : "pm.writeback.failed", task,
                (ok ? "PM 書き戻し成功: " : "PM 書き戻し失敗: ") + task.title, std::move(detail), version);
}

Notification deadlineNews(bool overdue, const TaskRef& task, std::string_view dueDate, std::string_view today) {
    const std::string due(dueDate);
    return make(overdue ? "pm.deadline.overdue" : "pm.deadline.warning", task,
                (overdue ? "PM 納期を過ぎています: " : "PM 納期が近づいています: ") + task.title,
                "納期 " + due, due + ':' + std::string(today));
}

Notification dailyReport(std::string_view project, std::string_view name, std::string_view today, std::string summary) {
    const std::string id(project);
    return {"pm.report.ready", std::nullopt, "PM 日次レポート: " + std::string(name), std::move(summary),
            "pm.report.ready:" + id + ':' + std::string(today),
            "/pm/" + portus::percent_encode_component(id) + "/analytics"};
}

Json deliveryPayload(const Notification& notification, std::string frontendUrl) {
    while (frontendUrl.ends_with('/')) frontendUrl.pop_back();
    auto payload = Json::object({{"title", notification.title}, {"body", notification.body},
                                 {"url", frontendUrl + notification.link}, {"source", "actio"},
                                 {"event", notification.event}});
    if (notification.task) payload.set("task_id", *notification.task);
    return payload;
}

void enqueue(Database& database, std::span<const Notification> notifications) {
    if (notifications.empty()) return;
    try {
        const auto frontend = database.services.setting("FRONTEND_URL");
        for (const auto& notification : notifications) {
            const auto id = portus::uuidv4();
            const auto payload = deliveryPayload(notification, frontend).dump();
            const portus::DbText task = notification.task ? portus::DbText(*notification.task) : std::nullopt;
            database.query(R"sql(
                INSERT INTO task_notifications(id,task_id,team_id,event,channel,dedupe_key,payload,status,attempts,created_at)
                VALUES($1,$2,NULL,$3,'memoria',$4,$5::jsonb,'pending',0,CURRENT_TIMESTAMP AT TIME ZONE 'UTC')
                ON CONFLICT(dedupe_key) DO NOTHING
                )sql", {id, task, notification.event, notification.dedupeKey, payload}, 0);
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[task-notify] 通知を送信箱に積めませんでした: %s\n", error.what());
    }
}
}
