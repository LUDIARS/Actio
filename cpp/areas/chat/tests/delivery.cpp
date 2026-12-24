// Domain: external-modules
// Delivery never repeats a request whose outcome is unknown, and a sprint channel closes only after its log is complete.
#include "delivery.hpp"
#include "discord_transport.hpp"
#include "discussion.hpp"
#include "fixture.hpp"
#include "intake_store.hpp"
#include "outbox.hpp"
#include "sprint_publication.hpp"

#include <algorithm>

namespace {
using namespace actio::chat;
using test::require;
using portus::Json;
constexpr std::int64_t now = 1796083200000;  // 2026-12-01T00:00:00Z
const Now clock_ = [] { return now; };
const OwnsLease owned = [] { return true; };

// Discord as this process sees it, called directly.
struct FakeDiscord {
    std::vector<Json> posts;
    std::vector<std::string> writes;
    int failPosts = 0;
    bool loseAnswer = false;

    portus::FetchResponse answer(const std::string& url, const portus::FetchRequest& request) {
        const std::string base = "https://discord.com/api/v10";
        require(url.starts_with(base), "left discord.com: " + url);
        require(std::ranges::count(request.headers, std::pair<std::string, std::string>("authorization", "Bot fixture-token")) == 1,
            "Bot credentials missing");
        const auto path = url.substr(base.size());
        portus::FetchResponse response;
        response.status = 200;
        if (request.method != "GET") writes.push_back(request.method + ' ' + path);
        if (path == "/users/@me") response.body = R"({"id":"50001"})";
        else if (path.contains("/messages?")) response.body = Json(posts).dump();
        else if (request.method == "POST" && path.ends_with("/messages")) {
            if (failPosts) {
                response.status = failPosts;
                return response;
            }
            posts.push_back(with(Json::parse(request.body), {{"id", std::to_string(900 + posts.size())}, {"timestamp", "2026-12-01T00:00:01.000000+00:00"},
                {"author", Json::object({{"id", "50001"}})}}));
            if (loseAnswer) throw portus::FetchError("connection reset by https://discord.com");
            response.body = posts.back().dump();
        } else response.body = R"({"id":"200000","guild_id":"100000","type":0,"permission_overwrites":[]})";
        return response;
    }
};

struct Scene {
    test::Fixture fixture;
    FakeDiscord discord;
    Records records{*fixture.services};
    DiscordTransport transport{DiscordRest::direct({[this](const std::string& url, const portus::FetchRequest& request) {
        return discord.answer(url, request);
    }, {}}, "fixture-token")};
    Json connection = test::connection();

    Scene() { fixture.pool->put("team", "connection", "discord", connection); }
    std::string queue(const char* key, const std::string& text = "本文") {
        Outbox(records).enqueue("team", key, messageOperation("200000", text), now);
        return operationId(key);
    }
    void run() { deliverPending(records, connection, transport, clock_, owned); }
    Json operation(const std::string& id) { return fixture.pool->record("team", "outbox", id); }
};

void checkUnknownOutcome() {
    Scene scene;
    scene.discord.loseAnswer = true;
    const auto id = scene.queue("a");
    scene.run();
    require(scene.operation(id).at("state") == "unknown" && scene.operation(id).at("lastError") == "fetch failed"
        && scene.discord.writes.size() == 1, "lost answer not recorded as unknown");
    scene.discord.loseAnswer = false;
    scene.run();
    require(scene.operation(id).at("state") == "sent" && scene.operation(id).at("resultId") == "900" && scene.discord.writes.size() == 1,
        "posted message not reconciled");

    // The post never arrived: it stays unknown until a person requeues it.
    Scene lost;
    lost.discord.failPosts = 502;
    const auto other = lost.queue("b");
    lost.run();
    lost.discord.failPosts = 0;
    lost.run();
    lost.run();
    require(lost.operation(other).at("state") == "unknown" && lost.discord.writes.size() == 1, "unknown post was repeated");

    Scene interrupted;
    const auto stopped = interrupted.queue("c");
    Outbox(interrupted.records).claim(interrupted.operation(stopped), now);
    interrupted.run();
    require(interrupted.operation(stopped).at("state") == "unknown" && interrupted.discord.writes.empty(), "interrupted post was repeated");

    Scene refused;
    refused.discord.failPosts = 403;
    const auto denied = refused.queue("d");
    refused.run();
    refused.run();
    require(refused.operation(denied).at("state") == "failed" && refused.discord.writes.size() == 1, "refused post was repeated");
}

void checkPieces() {
    Scene scene;
    const auto id = scene.queue("long", std::string(1750, 'a') + std::string(10, 'b'));
    scene.run();
    require(scene.discord.posts.size() == 2 && textAt(scene.discord.posts[1], "content") == std::string(10, 'b') + "\n\n[actio:" + id + ":1]"
        && scene.discord.posts[0].at("allowed_mentions").dump() == R"({"parse":[]})", "pieces differ");
    require(scene.queue("long") == id && scene.fixture.pool->all("team", "outbox").size() == 1 && scene.operation(id).at("state") == "sent",
        "a repeated key queued a second operation");
}

void checkStops() {
    Scene scene;
    scene.queue("a");
    deliverPending(scene.records, scene.connection, scene.transport, clock_, [] { return false; });
    require(scene.discord.writes.empty(), "delivered without the lease");
    scene.fixture.pool->put("team", "connection", "discord", with(scene.connection, {{"enabled", false}}));
    scene.run();
    require(scene.discord.writes.empty(), "delivered for a stopped connection");
}

Json sprintView(const char* status, int revision) {
    return with(Json::parse(R"({"sprint":{"id":"s 1","teamId":"team","name":"S1","goal":"","startsOn":"2026-12-01","endsOn":"2026-12-07"},
        "tasks":[{"title":"A","status":"open","assigneeId":null,"deadline":1796083199,"completionEvidence":null},
                 {"title":"B","status":"done","assigneeId":"u1","deadline":null,"completionEvidence":"PR"}],
        "history":[{"phase":"plan","action":"approve","reason":"r1"},{"phase":"plan","action":"hold","reason":"r2"},
                   {"phase":"plan","action":"hold","reason":"r3"},{"phase":"plan","action":"hold","reason":"r4"},
                   {"phase":"plan","action":"hold","reason":"r5"},{"phase":"plan","action":"hold","reason":"r6"}],"retrospective":""})"),
        {{"state", Json::object({{"phase", "implementation"}, {"revision", revision}})},
         {"sprint", Json::object({{"id", "s 1"}, {"teamId", "team"}, {"name", "S1"}, {"goal", ""}, {"status", status},
                                  {"startsOn", "2026-12-01"}, {"endsOn", "2026-12-07"}})}});
}

void checkPublication() {
    // The text Node's sprintSummary returns for the same view.
    require(sprintSummary(sprintView("active", 4), "https://actio.example", "見出し") == 
        "見出し\n"
        "S1 / implementation\n"
        "目標: 未設定\n"
        "期間: 2026-12-01 〜 2026-12-07\n"
        "期日: 2026-12-07\n"
        "タスク一覧 (2件):\n"
        "・[open] A / 担当: 未設定 / 期日: 2026-11-30\n"
        "  完了証跡: 未記入\n"
        "・[done] B / 担当: u1 / 期日: 未設定\n"
        "  完了証跡: PR\n"
        "直近のレビュー・評価・判断:\n"
        "・plan / approve: r1\n"
        "・plan / hold: r2\n"
        "・plan / hold: r3\n"
        "・plan / hold: r4\n"
        "・plan / hold: r5\n"
        "振り返り: 未記入\n"
        "確認・操作: https://actio.example/tasks/planning?teamId=team&sprintId=s%201", "summary differs");
    Scene scene;
    auto& pool = *scene.fixture.pool;
    const auto publish = [&](const char* status, int revision) {
        publishSprint(scene.records, scene.connection, sprintView(status, revision), now, "https://actio.example");
    };
    const auto kinds = [&](const char* kind) {
        return std::ranges::count_if(pool.all("team", "outbox"), [&](const Json& entry) { return entry.at("payload").at("kind") == kind; });
    };
    publish("closed", 1);
    require(pool.all("team", "surface").empty(), "an old sprint was provisioned");
    publish("active", 1);
    publish("active", 1);
    require(kinds("channel") == 1 && kinds("message") == 0, "channel requested twice or posted to too early");
    const auto channel = operationId("sprint-channel:team:s 1");
    Outbox(scene.records).sent(scene.operation(channel), "200000", now);
    require(pool.record("team", "surface", "s 1").at("state") == "active", "surface not activated");
    publish("active", 2);
    publish("active", 2);
    require(kinds("message") == 2, "one phase post and one daily summary expected");
    publish("closed", 3);
    require(kinds("archive") == 0 && pool.record("team", "surface", "s 1").at("state") == "archive_pending", "archived before the summary was sent");
    const auto summary = operationId("sprint-final:team:s 1");
    Outbox(scene.records).sent(scene.operation(summary), "901", now);
    pool.put("team", "message", "901", Json::object({{"id", "901"}}));
    publish("closed", 3);
    require(kinds("archive") == 0, "archived before the log was complete");
    pool.put("team", "surface", "s 1", with(pool.record("team", "surface", "s 1"), {{"logCaughtUp", true}}));
    publish("closed", 3);
    publish("closed", 3);
    require(kinds("archive") == 1, "archive not requested once");
}

void checkDiscussion() {
    test::Fixture fixture;
    auto& pool = *fixture.pool;
    fixture.settings = {{"DISCUTERE_URL", "https://di.example/base/"}, {"DISCUTERE_EXTERNAL_DISCUSSION_SECRET", "di"}};
    const auto connection = test::connection();
    const auto setting = Json::object({{"channelId", "200000"}, {"enabled", true}, {"revision", 1}, {"enabledAt", "2026-12-01T00:00:00.000Z"}});
    const auto person = Json::object({{"id", "7"}, {"channelId", "200000"}, {"content", "どう？"}, {"bot", false}, {"deleted", false},
                                      {"occurredAt", "2026-12-01T00:00:01.000Z"}});
    pool.put("team", "connection", "discord", connection);
    pool.put("team", "discussion-setting", "200000", setting);
    pool.put("team", "message", "7", person);
    Records records(*fixture.services);
    std::string answer;
    std::function<void()> meanwhile;
    const Remote remote{[&](const std::string& url, const portus::FetchRequest& request) {
        require(url == "https://di.example/base/internal/external-discussion/consider" && request.timeout_ms == 100'000, "request differs");
        if (meanwhile) meanwhile();
        portus::FetchResponse response;
        response.status = 200;
        response.body = answer;
        return response;
    }, {}};
    const auto consider = [&] { considerDiscussion(records, remote, connection, setting, now); };
    const auto proposal = [](const std::string& source, const std::string& id) {
        return Json::object({{"status", "proposal"}, {"proposalId", id}, {"text", "案"}, {"sourceMessageId", source}}).dump();
    };
    for (const char* status : {"disabled", "waiting", "busy", "skipped"}) {
        answer = Json::object({{"status", status}}).dump();
        consider();
    }
    answer = R"({"status":"other"})";
    test::requireError(consider, "unexpected discussion reply");
    answer = proposal("7", std::string(64, 'A'));
    test::requireError(consider, "unexpected discussion reply");
    answer = proposal("6", std::string(64, 'a'));
    test::requireError(consider, "現在の会話に対応していません", 503);
    require(pool.all("team", "outbox").empty(), "queued without a valid proposal");
    answer = proposal("7", std::string(64, 'a'));
    meanwhile = [&] { pool.put("team", "message", "7", with(person, {{"content", "変えた"}})); };
    consider();
    require(pool.all("team", "outbox").empty(), "answered a changed message");
    pool.put("team", "message", "7", person);
    meanwhile = {};
    consider();
    require(pool.all("team", "outbox").size() == 1 && pool.all("team", "discussion-delivery").size() == 1, "proposal not queued");
}

void checkIntake() {
    test::Fixture fixture;
    auto& pool = *fixture.pool;
    Records records(*fixture.services);
    IntakeStore store(records);
    const auto message = Json::object({{"id", "1"}, {"channelId", "channel"}, {"parentId", nullptr}, {"content", "++バックログ追加 検索機能"},
        {"bot", false}, {"deleted", false}, {"occurredAt", "2026-12-01T00:00:00.000Z"}, {"editedAt", nullptr}, {"url", "https://example.invalid"},
        {"attachments", Json::array()}, {"teamId", "team"}, {"actorId", nullptr}});
    store.receive(with(message, {{"content", "普通の会話"}}), {"channel", ""}, now);
    require(pool.all("team", "intake").empty(), "ordinary message opened an intake");
    store.receive(message, {"channel", ""}, now);
    store.receive(message, {"channel", ""}, now);
    const auto intakes = pool.all("team", "intake");
    require(intakes.size() == 1 && intakes[0].at("revision") == Json(1) && pool.all("team", "outbox").size() == 2, "receipt not deduplicated");
    store.receive(with(message, {{"content", std::string(24001, 'x')}}), {"channel", ""}, now);
    require(pool.all("team", "intake")[0].at("state") == "needs_review", "an oversized intake went to review");
    store.receive(with(message, {{"content", ""}, {"deleted", true}}), {"channel", ""}, now);
    const auto deleted = pool.all("team", "intake")[0];
    require(deleted.at("sourceDeleted") == Json(true) && deleted.at("content") == "", "deleted text kept");
    require(requireIntakeInformation(Json::parse(R"({"purpose":" ","change":"","acceptance":[],"questions":["a","a"]})")).at("questions").items().size() == 4,
        "essential questions lost");
}
}

int main() {
    return test::runTests([] {
        checkUnknownOutcome();
        checkPieces();
        checkStops();
        checkPublication();
        checkDiscussion();
        checkIntake();
    });
}
