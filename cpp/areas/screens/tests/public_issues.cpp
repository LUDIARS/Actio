// Domain: web-frontend
// /public/issues for a reader nobody knows: only the public fields appear, whatever the API or the visitor adds.
#include <cstdio>
#include <exception>
#include "../../platform/tests/harness.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;

std::vector<std::string> asked;
int status = 200;

const Json& listing() {
    static const Json value = Json::parse(R"json({"projects":[
      {"project":"At","ownerId":"内部","bounty":{"available":true,"issues":[
        {"reportId":"r-1","title":"<b>報告</b>","summary":"要約\n2 行目","severity":"s2","status":"open","taskStatus":"in_progress",
         "publicName":"Aki","rewardTokens":30,"receivedAt":"2026-12-02T15:00:00Z","deployedAt":null,"body":"内部の本文","discordId":"内部"},
        {"reportId":"r-2","title":"二","summary":null,"severity":null,"status":"新しい語","taskStatus":null,"publicName":null,"rewardTokens":null,"receivedAt":null,"deployedAt":"x"}]},
       "issues":[{"id":"task-9","title":"題","summary":null,"status":"done","priority":"critical","createdAt":"2026-12-01T00:00:00Z","completedAt":"2026-12-31T16:00:00Z",
         "description":"内部の説明","assigneeId":"内部"}]},
      {"project":"Bt","bounty":{"available":false},"issues":[]}]})json");
    return value;
}

void addApi(actio::Area& area) {
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        asked.push_back(request.target);
        return status == 200 ? portus::json(listing()) : portus::json(Json::object({{"error", "内部の理由"}}), status);
    });
}

Client client(actio::Principal reader) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = std::move(reader);
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}
}

int main() try {
    const auto screens = client({});
    const auto page = screens.get("/public/issues");
    const auto has = [&](std::string_view text) { return page.body.contains(text); };
    require(page.status == 200 && header(page, "cache-control") == "no-store" && asked == std::vector<std::string>{"/api/public/issues"}, "the page did not open");
    require(has("<strong>&lt;b&gt;報告&lt;/b&gt;</strong><div class=\"note\">要約\n2 行目</div></td><td>重大</td><td>対応中</td><td>Aki</td><td>30</td><td>2026/12/3</td><td>—</td>"),
            "a report differs");
    require(has("<td>—</td><td>新しい語</td><td>—</td><td>—</td><td>—</td><td>—</td>"), "an empty report differs");
    require(has("<strong>題</strong></td><td>完了</td><td>緊急</td><td>2026/12/1</td><td>2027/1/1</td>"), "an issue differs");
    require(has("取得できません") && has("ありません"), "an empty project says nothing");
    require(!has("内部") && !has("task-9") && !has("r-1"), "a field that is not public was shown");
    // No menu, no script, and no way into the other screens.
    require(!has("sidebar") && !has("<script") && !has("<form") && !has("<a ") && !has("/tasks") && !has("/admin"), "the page leads into Actio");
    const auto known = client({"u1", "山田 名前", "mail@example.test", "admin", actio::Access::Token}).get("/public/issues");
    require(known.body == page.body, "the page tells who reads it");

    asked.clear();
    screens.get("/public/issues?project=At");
    screens.get("/public/issues?project=a%26b%2F");
    require(asked == std::vector<std::string>{"/api/public/issues?project=At", "/api/public/issues"}, "a project was passed on unchecked");
    status = 503;
    const auto broken = screens.get("/public/issues");
    require(broken.status == 503 && broken.body.contains("取得できません") && !broken.body.contains("内部"), "a failure shows its reason");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
