// Domain: notification-delivery
#include "task_notify.hpp"
#include <algorithm>
#include <map>
#include "actio/log.hpp"
#include "actio/team/notifications.hpp"
#include "actio/numeric.hpp"
#include "portus/util.hpp"
#include "rows.hpp"
#include "service_post.hpp"
#include "team_settings.hpp"
#include "text.hpp"

namespace actio::team {
namespace {
using portus::Json;
// The largest notify_before_minutes a team can set. Later deadlines are not read.
constexpr std::int64_t max_notify_minutes = 1440;
constexpr int max_attempts = 5;
constexpr std::int64_t minute_ms = 60'000;

struct DueTask { std::string id, title, teamId, person, deadline; };
struct Pending { std::string id, channel, teamId, payload; int attempts; };

// The address of a delivery is not configured, so trying again cannot help.
struct MissingAddress : std::runtime_error { using std::runtime_error::runtime_error; };

// Stored settings that no longer fit the schema stop the whole run, as in Node.
double notifyBeforeMinutes(Call& call, const std::string& team) {
    std::vector<portus::DbRow> rows;
    if (!team.empty()) rows = call.db().query({"SELECT settings::text FROM team_refs WHERE id = $1", {team}, 1}, call.deadline);
    const auto stored = rows.empty() ? Json::object() : Json::parse(rows.front().at(0).value());
    return mergeTeamSettings(stored, Json::object()).at("notify_before_minutes").as_number();
}

std::vector<DueTask> dueTasks(Call& call, std::int64_t nowMs) {
    std::vector<DueTask> tasks;
    const auto from = portus::iso_time(nowMs);
    const auto to = portus::iso_time(nowMs + max_notify_minutes * minute_ms);
    forEachRow(call.db(), call.deadline, R"sql(
        SELECT id, title, COALESCE(team_id, ''), COALESCE(assignee_id, owner_id),
            to_char(deadline, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')
        FROM tasks WHERE id > $1 AND deadline >= $2::timestamp AND deadline <= $3::timestamp
            AND status NOT IN ('done', 'cancelled') ORDER BY id LIMIT 1024
        )sql", {from, to}, [&](const portus::DbRow& row) {
        tasks.push_back({row.at(0).value(), row.at(1).value(), row.at(2).value(), row.at(3).value_or(""), row.at(4).value()});
    });
    // Node leaves the order open. The nearest deadline is queued, and so delivered, first.
    std::ranges::stable_sort(tasks, {}, &DueTask::deadline);
    return tasks;
}

std::vector<Pending> pendingRows(Call& call) {
    std::vector<Pending> pending;
    const auto rows = call.db().query({"SELECT id, channel, COALESCE(team_id, ''), payload::text, attempts FROM task_notifications "
        "WHERE status = 'pending' ORDER BY created_at LIMIT 50", {}, 50}, call.deadline);
    for (const auto& row : rows)
        pending.push_back({row.at(0).value(), row.at(1).value(), row.at(2).value(), row.at(3).value(), requireNumber<int>(row.at(4).value())});
    return pending;
}

void deliver(const Services& services, const Pending& row) {
    const bool concordia = row.channel == "concordia";
    const std::string key = concordia ? "CONCORDIA_URL" : "MEMORIA_URL";
    const auto base = serviceBase(services, key);
    if (base.empty()) throw MissingAddress(key + " is not configured");
    if (concordia && row.teamId.empty()) throw MissingAddress("Concordia notifications require a team");
    postToService(services, concordia ? base + "/v1/teams/" + portus::percent_encode_component(row.teamId) + "/cards"
                                      : base + "/api/notifications",
                  Json::parse(row.payload), concordia ? "Concordia" : "Memoria");
}

void markFailed(Call& call, const std::string& id, const std::string& error, bool final) {
    const auto message = clipUtf16(error, 500);
    const auto limit = std::to_string(final ? 0 : max_attempts);
    call.db().query({"UPDATE task_notifications SET last_error = $2, attempts = attempts + 1, "
        "status = CASE WHEN attempts + 1 >= $3::integer THEN 'failed' ELSE 'pending' END WHERE id = $1",
        {id, message, limit}, 0}, call.deadline);
}
}

void scanDeadlines(Call& call, std::int64_t nowMs) {
    std::map<std::string, double> minutesByTeam;
    std::vector<Notification> notifications;
    for (const auto& task : dueTasks(call, nowMs)) {
        if (!minutesByTeam.contains(task.teamId)) minutesByTeam[task.teamId] = notifyBeforeMinutes(call, task.teamId);
        const auto remaining = epochMillis(task.deadline).value_or(nowMs) - nowMs;
        if (remaining <= 0 || static_cast<double>(remaining) > minutesByTeam[task.teamId] * minute_ms) continue;
        const auto minutes = std::max<std::int64_t>(1, (remaining + minute_ms / 2) / minute_ms);
        notifications.push_back({"task.deadline_soon", task.id,
            task.teamId.empty() ? std::nullopt : std::optional(task.teamId),
            task.person.empty() ? std::vector<std::string>{} : std::vector{task.person},
            "期限が近づいています: " + task.title,
            "残り約 " + std::to_string(minutes) + " 分 (期限 " + task.deadline + ")",
            "task.deadline_soon:" + task.id + ':' + task.deadline, {}});
    }
    enqueueNotifications(call.db(), call.deadline, notifications);
}

DeliveryResult deliverPending(Call& call) {
    DeliveryResult result;
    for (const auto& row : pendingRows(call)) {
        if (call.services.stopping()) break;
        if (row.channel != "concordia" && row.channel != "memoria") {
            markFailed(call, row.id, "unknown channel: " + row.channel, true);
            ++result.failed;
            continue;
        }
        std::string error;
        bool final = false;
        call.releaseDb();
        try {
            deliver(call.services, row);
        } catch (const MissingAddress& missing) {
            error = missing.what();
            final = true;
        } catch (const portus::FetchCancelled&) {
            break;
        } catch (const std::exception& failure) {
            error = failure.what();
        }
        if (error.empty()) {
            const auto at = portus::iso_time(portus::now_ms());
            call.db().query({"UPDATE task_notifications SET status = 'sent', sent_at = $2::timestamp, last_error = NULL WHERE id = $1",
                             {row.id, at}, 0}, call.deadline);
            ++result.sent;
            continue;
        }
        markFailed(call, row.id, error, final);
        ++(final || row.attempts + 1 >= max_attempts ? result.failed : result.retrying);
    }
    return result;
}

void runTaskNotify(Call& call) {
    scanDeadlines(call, portus::now_ms());
    if (const auto result = deliverPending(call); result.failed > 0)
        logWarn("[task-notify] " + std::to_string(result.failed) + " 件の通知が failed になりました (GET /api/tasks/notifications?status=failed)");
}
}
