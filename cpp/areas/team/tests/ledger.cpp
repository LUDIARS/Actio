// Domain: team-management
// The Concordia change ledger: what becomes an event, and that sending never reaches the caller.
#include <cstdlib>
#include "actio/team/ledger.hpp"
#include "contracts/ledger_event_contract.hpp"
#include "support.hpp"
#include "task_notifications.hpp"

namespace {
using namespace team_test;
using actio::team::recordLedgerEvent;
using actio::team::taskStatusLedgerEvent;

Json task(std::string_view status, Json project = "Cc", std::string title = "敵の出現を調整") {
    return Json::object({{"id", "task-1"}, {"title", std::move(title)}, {"status", status}, {"projectId", std::move(project)},
        {"source", "concordia.gen5.v1"}, {"sourceRef", "ref"}, {"updatedAt", "2026-12-14T00:00:00.123Z"}});
}

void checkEvents() {
    const auto event = taskStatusLedgerEvent(task("open"), task("in_progress"), "human");
    require(event.dump() == R"({"event_key":"at:task-status:task-1:in_progress:1797206400123","source":"at","kind":"task-status",)"
        R"("project_code":"Cc","target_key":"actio-task:task-1","origin":"human",)"
        R"~("summary":"Actio のタスクの状態 open → in_progress: 敵の出現を調整 (起点 concordia.gen5.v1 ref)"})~", "event shape differs");
    require(actio::contracts::ledger_event.post(event, task("open"), task("in_progress"), "human"), "contract rejects a valid event");
    require(!actio::contracts::ledger_event.post(event, task("open"), task("done"), "human"), "contract accepts another status");
    require(taskStatusLedgerEvent(task("open"), task("open", "Cc", "改名"), "human").is_null(), "unchanged status recorded");
    for (const auto& project : {Json(), Json(""), Json("bad code"), Json(".x"), Json(std::string(65, 'a'))})
        require(taskStatusLedgerEvent(task("open"), task("done", project), "system").is_null(), "task without a project recorded");

    auto bare = task("done");
    bare.set("source", Json());
    require(taskStatusLedgerEvent(task("open"), bare, "ai").at("summary") == "Actio のタスクの状態 open → done: 敵の出現を調整",
        "summary without a source differs");
}

void checkClipping() {
    const auto summary = [](std::string title) {
        return taskStatusLedgerEvent(task("open"), task("done", "Cc", std::move(title)), "human").at("summary").dump();
    };
    std::string text;
    for (int index = 0; index < 200; ++index) text += "長";
    require(!summary(text).contains("…") && summary(text + "い").contains("長… (起点"), "title limit differs");
    // Node cuts by UTF-16 unit, so an emoji across the limit leaves its first half.
    require(summary(std::string(199, 'a') + "😀b").contains(R"(a\ud83d… (起点)"), "split pair differs");
}

void checkSending() {
    Outside outside;
    auto services = actio::makeServices(true, {});
    services->setting = settings({{"CONCORDIA_URL", "http://cc.test//"}});
    services->fetch = outside.fetch();
    recordLedgerEvent(*services, Json());
    const auto event = taskStatusLedgerEvent(task("open"), task("done"), "human");
    recordLedgerEvent(*services, event);
    const auto sent = outside.wait(1).front();
    require(sent.url == "http://cc.test/v1/management/events" && sent.method == "POST" && sent.body == event.dump(),
        "ledger request differs");
    // A refusal and a lost connection stay inside the deferred work, and the next event still goes out.
    outside.answer = [](const Outside::Request&) { return Outside::reply(409, "{}"); };
    recordLedgerEvent(*services, event);
    outside.wait(2);
    outside.answer = [](const Outside::Request&) -> portus::FetchResponse { throw portus::FetchError("secret-host"); };
    recordLedgerEvent(*services, event);
    recordLedgerEvent(*services, event);
    require(outside.wait(4).size() == 4, "a failed event stopped the ledger");
    services->finish();
}

void checkUnset() {
    auto services = actio::makeServices(true, {});
    services->setting = settings({});
    services->fetch = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse { std::abort(); };
    recordLedgerEvent(*services, taskStatusLedgerEvent(task("open"), task("done"), "human"));
    services->finish();
}

// A task route tells the ledger through the hook the area registers.
void checkHook() {
    Outside outside;
    auto services = actio::makeServices(true, {});
    services->setting = settings({{"CONCORDIA_URL", "http://cc.test"}});
    services->fetch = outside.fetch();
    actio::assembleApp("test", services);
    actio::observeTaskUpdate(task("open"), task("done", Json()));
    actio::observeTaskUpdate(task("open"), task("done"));
    const auto sent = outside.wait(1);
    require(sent.size() == 1 && Json::parse(sent.front().body).at("origin") == "human", "task update not recorded once");
    services->finish();
    services.reset();
    actio::observeTaskUpdate(task("open"), task("done"));
}
}

int main() { return run({checkEvents, checkClipping, checkSending, checkUnset, checkHook}); }
