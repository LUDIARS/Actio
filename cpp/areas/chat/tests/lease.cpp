// Domain: external-modules
// The runtime lease: Node and this process share one row, and only its holder works.
#include "fixture.hpp"
#include "outbox.hpp"
#include "runtime.hpp"

namespace {
using namespace actio::chat;
using test::require;
using portus::Json;
constexpr std::int64_t now = 1790510400000;

void checkLease() {
    test::Fixture fixture;
    Records records(*fixture.services);
    require(records.lease("first", now, 1000) && !records.lease("second", now, 1000), "two holders at once");
    require(records.lease("first", now + 500, 1000) && !records.lease("second", now + 1400, 1000), "renewal lost");
    require(records.lease("second", now + 1500, 1000), "expired lease kept");
    records.releaseLease("first");
    require(!records.lease("first", now + 1500, 1000), "another holder's lease released");
    records.releaseLease("second");
    require(records.lease("first", now + 1500, 1000), "released lease kept");
}

struct SilentTransport final : Transport {
    int& calls;
    std::function<void()> onValidate;
    SilentTransport(int& calls, std::function<void()> action) : calls(calls), onValidate(std::move(action)) {}
    void validate(const Json&) override { ++calls; if (onValidate) onValidate(); }
    std::vector<std::string> threads(const Json&, const std::string&) override { ++calls; return {}; }
    MessagePage messages(const Json&, const std::string&, const Json&) override { ++calls; return {{}, Json("c"), true}; }
    std::vector<std::string> deleted(const Json&, const std::string&, const std::vector<std::string>&) override { return {}; }
    std::string deliver(const Json&, const Json&) override { ++calls; return "id"; }
};
struct NoReviewer final : IntakeReviewer {
    Json review(const std::string&, const std::vector<std::string>&) override { throw std::runtime_error("none"); }
};

RuntimeHooks hooksFor(int& calls, std::function<void()> onValidate = {}) {
    RuntimeHooks hooks;
    hooks.now = [] { return now; };
    hooks.phases.candidates = [](const std::string&) { return std::vector<std::string>(); };
    hooks.providers = [&calls, onValidate](const actio::Services&, const Json&) {
        return Providers{std::make_unique<SilentTransport>(calls, onValidate), std::make_unique<NoReviewer>()};
    };
    return hooks;
}

void checkTick() {
    test::Fixture fixture;
    fixture.settings["FRONTEND_URL"] = "https://actio.example/";
    fixture.pool->put("team", "connection", "discord", test::connection());
    Records records(*fixture.services);
    int calls = 0;
    records.lease("node", now, 1000);
    runChatTick(*fixture.services, "cpp", hooksFor(calls));
    require(calls == 0 && fixture.pool->record("team", "health", "discord").is_null(), "worked without the lease");
    records.releaseLease("node");
    runChatTick(*fixture.services, "cpp", hooksFor(calls));
    require(calls > 0 && fixture.pool->record("team", "health", "discord").at("error").is_null()
        && fixture.pool->tables.lease.empty() && fixture.pool->open == 0, "tick did not finish cleanly");
    const auto posts = fixture.pool->all("team", "outbox");
    require(posts.size() == 1 && textAt(posts[0].at("payload"), "text").contains("https://actio.example/tasks/planning?teamId=team")
        && posts[0].at("state") == "sent", "missing sprint not reported");

    // Losing the lease stops before the next external call.
    calls = 0;
    fixture.pool->tables.lease.clear();
    runChatTick(*fixture.services, "cpp", hooksFor(calls, [&] { fixture.pool->tables.lease = {{"node", "9999"}}; }));
    require(calls == 1 && fixture.pool->tables.lease.contains("node"), "went on without the lease");
}

void checkFailures() {
    test::Fixture fixture;
    fixture.settings["FRONTEND_URL"] = "https://actio.example";
    fixture.pool->put("a", "connection", "discord", test::connection({{"teamId", "a"}}));
    fixture.pool->put("b", "connection", "discord", test::connection({{"teamId", "b"}}));
    int calls = 0, failures = 0;
    const auto health = [&](const char* team) { return fixture.pool->record(team, "health", "discord"); };
    runChatTick(*fixture.services, "cpp", hooksFor(calls, [&] { if (!failures++) throw ChatError("token=secret", 400); }));
    require(health("a").at("visibilityBlocked") == Json(true) && !health("a").dump().contains("secret"), "refusal not recorded safely");
    require(health("b").at("error").is_null(), "one failure stopped the next connection");
    runChatTick(*fixture.services, "cpp", hooksFor(calls, [] { throw std::runtime_error("network"); }));
    require(health("a").at("visibilityBlocked") == Json(true) && health("b").at("visibilityBlocked") == Json(false),
        "visibility flag differs");
    fixture.settings.clear();
    runChatTick(*fixture.services, "cpp", hooksFor(calls));
    require(!health("b").at("error").is_null(), "missing FRONTEND_URL passed");
    fixture.pool->broken = true;
    runChatTick(*fixture.services, "cpp", hooksFor(calls));
}

// Once the process is ending, every request is cut off.
struct StoppingProvider final : Transport, IntakeReviewer {
    actio::Services& services;
    int& calls;
    std::vector<Json> page;
    StoppingProvider(actio::Services& services, int& calls) : services(services), calls(calls) {}
    [[noreturn]] void cutOff() { ++calls; services.stop(); throw std::runtime_error("This operation was aborted"); }
    bool refuse = false;
    void validate(const Json&) override { if (refuse) cutOff(); }
    std::vector<std::string> threads(const Json&, const std::string&) override { return {}; }
    MessagePage messages(const Json&, const std::string&, const Json&) override { return {page, Json("c"), true}; }
    Json sourceMessage(const Json&, const std::string&, const std::string&) override { cutOff(); }
    std::vector<std::string> deleted(const Json&, const std::string&, const std::vector<std::string>&) override { return {}; }
    std::string deliver(const Json&, const Json&) override { cutOff(); }
    Json review(const std::string&, const std::vector<std::string>&) override { cutOff(); }
};

std::map<std::string, int> states(const test::Fixture& fixture, const char* kind) {
    std::map<std::string, int> count;
    for (const auto& row : fixture.pool->all("team", kind)) ++count[textAt(row, "state")];
    return count;
}

// Only the request that was under way may end undecided; the rest waits for the next start.
void checkStopping() {
    const auto runUntilStopped = [](test::Fixture& fixture, std::vector<Json> page = {}, bool refuse = false) {
        fixture.settings["FRONTEND_URL"] = "https://actio.example";
        fixture.pool->put("team", "connection", "discord", test::connection({{"dailyAt", "23:59"}}));
        int calls = 0;
        auto hooks = hooksFor(calls);
        auto& services = *fixture.services;
        hooks.providers = [&](const actio::Services&, const Json&) {
            auto transport = std::make_unique<StoppingProvider>(services, calls);
            transport->page = page;
            transport->refuse = refuse;
            return Providers{std::move(transport), std::make_unique<StoppingProvider>(services, calls)};
        };
        runChatTick(*fixture.services, "cpp", hooks);
        require(calls == 1 && fixture.services->stopping(), "went on after the stop");
        require(fixture.pool->tables.lease.empty() && fixture.pool->open == 0, "lease kept after the stop");
        const auto health = fixture.pool->record("team", "health", "discord");
        require(health.is_null() || health.at("error").is_null(), "the stop was recorded as a failure");
    };
    test::Fixture connecting;
    runUntilStopped(connecting, {}, true);

    test::Fixture delivery;
    Records records(*delivery.services);
    for (const char* key : {"a", "b", "c"}) Outbox(records).enqueue("team", key, messageOperation("200000", key), now);
    runUntilStopped(delivery);
    require(states(delivery, "outbox") == std::map<std::string, int>{{"queued", 2}, {"unknown", 1}},
        "waiting posts were given up at the stop");

    test::Fixture review;
    for (const char* id : {"a", "b", "c"}) review.pool->put("team", "intake", id, Json::object({{"id", id}, {"teamId", "team"},
        {"state", "checking"}, {"threadId", "7"}, {"revision", 1}, {"content", "本文"}}), "checking");
    runUntilStopped(review);
    require(states(review, "intake")["checking"] == 2, "waiting reviews were given up at the stop");

    // A request whose source was being read is read again, not refused.
    test::Fixture import;
    runUntilStopped(import, {Json::object({{"id", "8"}, {"channelId", "200000"}, {"content", "++バックログ"}, {"deleted", false},
        {"occurredAt", "2026-12-01T00:00:08.000Z"}, {"url", "https://discord.com/channels/100000/200000/8"},
        {"intakeRequest", Json::object({{"target", Json::object({{"channelId", "200000"}, {"messageId", "7"}})}})}})});
    require(import.pool->all("team", "outbox").empty() && import.pool->record("team", "cursor", "200000").is_null(),
        "a request was refused at the stop");
}

// In a build without the judgment engine an open sprint is neither published nor reported as missing.
void checkUnlinkedPhases() {
    test::Fixture fixture;
    require(static_cast<bool>(runtimeHooks(*fixture.services).phases.view) == static_cast<bool>(ACTIO_HAS_TERPSICHORE),
        "phases linked without the engine, or missing with it");
    fixture.settings["FRONTEND_URL"] = "https://actio.example";
    fixture.pool->put("team", "connection", "discord", test::connection());
    int calls = 0;
    auto hooks = hooksFor(calls);
    hooks.phases.candidates = [](const std::string&) { return std::vector<std::string>{"s1"}; };
    runChatTick(*fixture.services, "cpp", hooks);
    require(fixture.pool->all("team", "outbox").empty() && fixture.pool->record("team", "health", "discord").at("error").is_null()
        && !fixture.pool->record("team", "cursor", "200000").is_null(), "unlinked phases stopped the import");
}
}

int main() {
    return test::runTests([] {
        checkLease();
        checkTick();
        checkFailures();
        checkStopping();
        checkUnlinkedPhases();
    });
}
