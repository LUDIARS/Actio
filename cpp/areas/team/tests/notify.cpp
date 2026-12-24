// Domain: notification-delivery
// The task-notify job: which deadlines are announced, and how a delivery is retried or given up.
#include "portus/util.hpp"
#include "support.hpp"
#include "task_notify.hpp"

namespace {
using namespace team_test;
using namespace actio::team;
constexpr std::int64_t now = 1'797'206'400'000;  // 2026-12-14T00:00:00Z

struct Fixture {
    std::shared_ptr<ScriptedPool> pool = std::make_shared<ScriptedPool>();
    Outside outside;
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    actio::Call call{*services, {}, std::chrono::steady_clock::now() + std::chrono::seconds(5)};
    Fixture() {
        services->setting = settings({{"CONCORDIA_URL", "http://cc.test/"}, {"MEMORIA_URL", "http://memoria.test"}});
        services->fetch = outside.fetch();
    }
};

void checkDeadlines() {
    Fixture app;
    const auto due = [](double minutes) { return portus::iso_time(now + static_cast<std::int64_t>(minutes * 60'000)); };
    app.pool->answer = [&](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (query.sql.contains("FROM tasks")) {
            require(query.params.at(1) == portus::iso_time(now) && query.params.at(2) == due(1440), "deadline window differs");
            result.append({"exact", "ちょうど", "", "owner", due(60)});
            result.append({"late", "範囲の外", "", "owner", due(60.1)});
            result.append({"now", "いま", "", "owner", due(0)});
            result.append({"soon", "すぐ", "", "owner", due(0.2)});
            result.append({"wide", "広い", "team", "ai:dots", due(120)});
            result.append({"wide-2", "広い 2", "team", "alice", due(119.4)});
        } else if (query.sql.contains("FROM team_refs")) {
            result.append({R"({"notify_before_minutes":120})"});
        } else {
            result.append({"id"});
        }
    };
    scanDeadlines(app.call, now);
    const auto rows = app.pool->matching("INSERT INTO task_notifications");
    require(rows.size() == 4 && app.pool->matching("FROM team_refs").size() == 1, "announced deadlines differ");
    require(rows[0].params.at(1) == "soon" && rows[0].params.at(6)->contains("残り約 1 分 (期限 " + due(0.2) + ")")
        && rows[1].params.at(1) == "exact" && rows[1].params.at(5) == "task.deadline_soon:exact:" + due(60)
        && rows[2].params.at(6)->contains("残り約 119 分") && rows[3].params.at(7) == "skipped", "deadline notification differs");
}

void checkInvalidSettings() {
    Fixture app;
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (query.sql.contains("FROM tasks")) result.append({"t", "題", "team", "owner", portus::iso_time(portus::now_ms() + 60'000)});
        if (query.sql.contains("FROM team_refs")) result.append({R"({"notify_before_minutes":0})"});
    };
    bool stopped = false;
    try {
        runTaskNotify(app.call);
    } catch (const std::runtime_error&) {
        stopped = true;
    }
    require(stopped && app.outside.requests.empty(), "invalid team settings did not stop the run as in Node");
}

void checkDelivery() {
    Fixture app;
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (!query.sql.starts_with("SELECT")) return;
        result.append({"card", "concordia", "a b/c", R"({"kind": "task-kanban", "title": "題"})", "0"});
        result.append({"person", "memoria", "", R"({"title": "refuse"})", "3"});
        result.append({"last", "memoria", "", R"({"title": "refuse"})", "4"});
        result.append({"lost", "memoria", "", R"({"title": "lost"})", "0"});
        result.append({"teamless", "concordia", "", "{}", "0"});
        result.append({"odd", std::string(600, 'x'), "", "{}", "0"});
    };
    app.outside.answer = [&](const Outside::Request& request) {
        require(app.pool->open == 0, "a connection was held during a delivery");
        if (request.body.contains("lost")) throw portus::FetchError("secret-host");
        return Outside::reply(request.body.contains("refuse") ? 500 : 201, "");
    };
    const auto result = deliverPending(app.call);
    require(result.sent == 1 && result.retrying == 2 && result.failed == 3, "delivery counts differ");
    require(app.outside.requests.size() == 4 && app.outside.requests[0].url == "http://cc.test/v1/teams/a%20b%2Fc/cards"
        && app.outside.requests[0].body == R"({"kind":"task-kanban","title":"題"})"
        && app.outside.requests[1].url == "http://memoria.test/api/notifications", "delivery request differs");
    const auto updates = app.pool->matching("UPDATE task_notifications");
    const auto error = [&](std::size_t index) { return updates.at(index).params.at(1).value(); };
    const auto limit = [&](std::size_t index) { return updates.at(index).params.at(2).value(); };
    require(updates.size() == 6 && updates[0].sql.contains("'sent'") && error(1) == "Memoria returned HTTP 500" && limit(1) == "5"
        && error(3) == "Memoria is unreachable" && error(4) == "Concordia notifications require a team" && limit(4) == "0"
        && error(5).starts_with("unknown channel: x") && error(5).size() == 500, "delivery outcome differs");

    app.services->setting = settings({});
    app.outside.requests.clear();
    require(deliverPending(app.call).failed == 6 && app.outside.requests.empty(), "an unset address was retried");
}

// Stopping is not the receiver's failure: what was not delivered stays pending with its attempts as they were.
void checkStopDuringDelivery() {
    Fixture app;
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (!query.sql.starts_with("SELECT")) return;
        result.append({"delivered", "memoria", "", R"({"title": "ok"})", "0"});
        result.append({"interrupted", "memoria", "", R"({"title": "wait"})", "4"});
        result.append({"waiting", "memoria", "", R"({"title": "ok"})", "4"});
        result.append({"odd", "unknown", "", "{}", "0"});
    };
    app.outside.answer = [&](const Outside::Request& request) {
        if (request.body.contains("wait")) {
            app.services->stop();
            throw portus::FetchCancelled();
        }
        return Outside::reply(200, "");
    };
    const auto result = deliverPending(app.call);
    const auto updates = app.pool->matching("UPDATE task_notifications");
    require(result.sent == 1 && result.retrying == 0 && result.failed == 0 && app.outside.requests.size() == 2
        && updates.size() == 1 && updates[0].params.at(0) == "delivered", "stopping counted a failure or went on");
    require(deliverPending(app.call).sent == 0 && app.outside.requests.size() == 2, "a delivery started after the stop");
}

// The answer that arrived counts, even when the stop came while waiting for it.
void checkStopAfterDelivery() {
    Fixture app;
    app.pool->answer = [](const ScriptedPool::Query& query, portus::DbResult& result) {
        if (!query.sql.starts_with("SELECT")) return;
        result.append({"delivered", "memoria", "", "{}", "0"});
        result.append({"waiting", "memoria", "", "{}", "4"});
    };
    app.outside.answer = [&](const Outside::Request&) {
        app.services->stop();
        return Outside::reply(200, "");
    };
    require(deliverPending(app.call).sent == 1 && app.outside.requests.size() == 1
        && app.pool->matching("UPDATE task_notifications").size() == 1, "a delivered notification was not recorded");
}
}

int main() {
    return run({checkDeadlines, checkInvalidSettings, checkDelivery, checkStopDuringDelivery, checkStopAfterDelivery});
}
