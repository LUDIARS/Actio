// Domain: sprint-human-gates
// People's answers from Concordia: who may decide, what survives a lost confirmation, and what is refused unread.
#include <cstdio>
#include "contracts/cc_admins_contract.hpp"
#include "dialogue/client.hpp"
#include "terpsichore/dialogue/cycle.hpp"
#include "table_pool.hpp"

namespace {
using portus::Json;
const std::string discordId = "123456789012345678";

struct Conversation : SprintFixture {
    Json event = Json::parse(R"({"eventId":"answer","dialogueKey":"actio:team:sprint","teamId":"team","sprintId":"sprint",
        "revision":1,"sourceFingerprint":")" + std::string(64, 'a') + R"(","action":"approve","reason":"R","taskIds":[],
        "actor":{"discordUserId":"123456789012345678","discordGuildId":"1"},"occurredAt":"2026-12-01T00:00:00Z"})");
    std::vector<Json> confirmed;
    bool loseConfirmation = false;
    int lookups = 0;
    actio::sprint::DiscordIdentity identity = [](actio::Call&, const std::string&) { return std::optional<std::string>("person"); };

    Conversation() {
        pool->rows["autonomous_sprint_runs"].clear();
        services->fetch = [this](const std::string& url, const portus::FetchRequest& request) {
            require(pool->open == 0, "lease held during outbound HTTP");
            portus::FetchResponse response;
            response.status = 200;
            response.body = "{}";
            if (url.ends_with("/events?limit=100")) {
                response.body = Json::object({{"events", Json::array({event})}}).dump();
            } else if (url == "http://cc.example/v1/sprint-dialogues/events/answer/ack") {
                confirmed.push_back(Json::parse(request.body));
                if (loseConfirmation) throw portus::FetchError("lost");
            }
            return response;
        };
    }
    bool run() {
        auto current = call();
        try {
            actio::sprint::runSprintGates(current, [this](actio::Call& call, const std::string& id) {
                ++lookups;
                require(pool->open == 0 && id == discordId, "identity looked up differently");
                return identity(call, id);
            });
            return true;
        } catch (const std::runtime_error&) {
            return false;
        }
    }
    // The stored outcome: event, team, sprint, request hash, outcome, reason.
    const std::vector<std::string>& stored() {
        for (const auto& write : pool->writes)
            if (write.sql.starts_with("INSERT INTO sprint_gate_events")) return write.values;
        throw std::runtime_error("outcome not stored");
    }
};

void checkActors() {
    {
        // An identified person still needs the leader row.
        Conversation c;
        c.pool->rows["team_members"] = {Json::parse(R"({"role":"member"})")};
        require(c.run() && c.stored().at(0) == "cc:answer" && c.stored().at(4) == "rejected"
            && c.confirmed.at(0).at("outcome") == Json("rejected")
            && c.confirmed.at(0).at("reason") == Json("このチームのリーダー権限がありません"), "member decided through Discord");
    }
    {
        Conversation c;
        c.event.set("dialogueKey", "actio:team:other");
        require(c.run() && c.lookups == 0 && c.stored().at(4) == "rejected", "mismatched conversation reached a decision");
    }
    const auto refused = [](Conversation& c, const char* reason) {
        return c.run() && c.confirmed.at(0).at("outcome") == Json("rejected")
            && c.confirmed.at(0).at("reason").as_string().contains(reason) && c.stored().at(4) == "rejected";
    };
    Conversation unlinked, unavailable, administrator;
    unlinked.identity = [](actio::Call&, const std::string&) { return std::optional<std::string>(); };
    require(refused(unlinked, "本人連携を確認できません"), "unlinked account not refused");
    unavailable.identity = [](actio::Call&, const std::string&) -> std::optional<std::string> { throw std::runtime_error("down"); };
    require(refused(unavailable, "本人照合を利用できません"), "unavailable identity not refused");

    // A configured administrator needs no leader row, so only the outdated fingerprint is refused here.
    administrator.identity = unlinked.identity;
    administrator.settings["ACTIO_SPRINT_CC_ADMINS"] = "boss:" + discordId;
    require(administrator.run() && !administrator.confirmed.at(0).at("reason").as_string().contains("リーダー")
        && !administrator.confirmed.at(0).at("reason").as_string().contains("Cernere"), "administrator not recognised");
    for (auto* c : {&unlinked, &unavailable, &administrator})
        require(!c->pool->sent.contains(discordId), "Discord ID reached the database");
}

void checkRecovery() {
    Conversation c;
    c.loseConfirmation = true;
    require(!c.run() && c.pool->written("INSERT INTO sprint_gate_events") == 1, "lost confirmation went unnoticed");
    c.pool->writes.clear();
    c.loseConfirmation = false;
    require(c.run() && c.lookups == 1 && c.pool->written("INSERT INTO sprint_gate_events") == 0
        && c.confirmed.size() == 2 && c.confirmed[0] == c.confirmed[1], "answer applied twice");
}

void checkStop() {
    // Stopping while Cernere is asked must not turn into a stored refusal.
    Conversation asked;
    asked.identity = [&](actio::Call& call, const std::string&) -> std::optional<std::string> {
        call.services.stop();
        throw std::runtime_error("cancelled");
    };
    require(!asked.run() && asked.confirmed.empty() && asked.pool->written("INSERT INTO sprint_gate_events") == 0, "stop refused an answer");
    Conversation stopped;
    stopped.services->stop();
    require(stopped.run() && stopped.confirmed.empty() && stopped.lookups == 0, "pass went on after a stop");
}

void checkMalformed() {
    const auto good = Conversation().event;
    const auto refuses = [&](const char* member, const Json& value) {
        Conversation c;
        c.event.set(member, value);
        return !c.run() && c.confirmed.empty() && c.pool->written("INSERT INTO sprint_gate_events") == 0;
    };
    const auto many = std::string(201, 'x');
    for (const auto& [member, value] : std::vector<std::pair<const char*, Json>>{
             {"eventId", ""}, {"eventId", many}, {"teamId", nullptr}, {"revision", 0}, {"revision", 1.5}, {"revision", "1"},
             {"sourceFingerprint", std::string(64, 'A')}, {"action", "observe"}, {"reason", " "}, {"taskIds", nullptr},
             {"taskIds", Json::array({""})}, {"actor", Json::object()}, {"occurredAt", "2026-02-30T00:00:00Z"},
             {"occurredAt", "2026-12-01T00:00:00+09:00"}, {"occurredAt", "2026-12-01"}, {"occurredAt", "2026-12-01T24:00:00Z"}})
        require(refuses(member, value), member);
    for (const auto* stamp : {"2026-12-01T00:00Z", "2024-02-29T23:59:59.123456Z"}) {
        Conversation c;
        c.event.set("occurredAt", stamp);
        require(c.run() && c.confirmed.size() == 1, "valid stamp refused");
    }
}

void checkOffAndAddress() {
    for (const auto& [key, value] : {std::pair{"CONCORDIA_URL", ""}, {"ACTIO_CHAT_MODE", "discord"}}) {
        Conversation c;
        c.settings[key] = value;
        require(c.run() && c.pool->sent.empty() && c.confirmed.empty(), "job ran while off");
    }
    for (const auto* address : {"ftp://cc.example", "http://a:b@cc.example", "http://cc.example?x", "http://cc.example#x", "cc"}) {
        Conversation c;
        c.settings["CONCORDIA_URL"] = address;
        c.pool->rows["sprint_gate_outbox"] = {Json::parse(R"({"teamId":"team","sprintId":"sprint","revision":1,"payloadJson":"{}",
            "status":"pending","threadUrl":null,"lastError":null})")};
        require(!c.run() && c.confirmed.empty() && c.pool->written("UPDATE sprint_gate_outbox") == 1
            && c.pool->writes.back().values.at(0) == "failed", "bad address used");
    }
}

Json outboxRow(const char* sprint, const std::string& summary) {
    const auto payload = Json::object({{"dialogueKey", std::string("actio:team:") + sprint}, {"revision", 1}, {"summary", summary}});
    return Json::object({{"teamId", "team"}, {"sprintId", sprint}, {"revision", 1}, {"payloadJson", payload.dump()},
                         {"threadUrl", nullptr}});
}

void checkPublishing() {
    Conversation c;
    c.event.set("dialogueKey", "actio:team:other");  // Refused, so the pass ends without a decision.
    // The middle row is larger than one database value may be.
    c.pool->rows["sprint_gate_outbox"] = {outboxRow("a", "A"), outboxRow("b", std::string(portus::db_max_value_bytes, 'b')), outboxRow("c", "C")};
    std::vector<std::string> published;
    const auto answer = c.services->fetch;
    c.services->fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        auto response = answer(url, request);
        if (request.method != "PUT") return response;
        const auto sent = Json::parse(request.body);
        published.push_back(sent.at("dialogueKey").as_string());
        response.body = Json::object({{"dialogue", Json::object({{"dialogueKey", sent.at("dialogueKey")}, {"revision", 1},
            {"deliveryStatus", "delivered"}, {"threadUrl", nullptr}, {"lastError", nullptr}})}}).dump();
        return response;
    };
    const auto begun = std::chrono::steady_clock::now();
    require(c.run() && published == std::vector<std::string>{"actio:team:a", "actio:team:c"}, "oversized row held up the others");
    std::vector<std::string> states;
    for (const auto& write : c.pool->writes)
        if (write.sql.starts_with("UPDATE sprint_gate_outbox")) states.push_back(write.values.at(0));
    require(states == std::vector<std::string>{"delivered", "failed", "delivered"}, "delivery state differs");
    // The fixture's job has five seconds. Its steps must not depend on what is left of them.
    require(c.pool->deadline > begun + std::chrono::seconds(30), "step shares the deadline of the job");
}

void checkAdmins() {
    using actio::sprint::parseCcAdmins;
    const std::string other = "12345678901234567";
    const auto parsed = parseCcAdmins(" boss : " + discordId + " , a_d-2:" + other + " ");
    require(parsed.size() == 2 && parsed.at(discordId) == "boss" && parsed.at(other) == "a_d-2", "administrators lost");
    for (const auto& setting : std::vector<std::string>{"", "boss:" + discordId, "boss:" + discordId + ",", "boss:" + discordId + ",x:1",
             "boss:" + discordId + ",two:" + discordId, "b s:" + discordId, ":" + discordId, "boss:" + discordId + ":x",
             std::string(33, 'a') + ":" + discordId, "boss:1234567890123456x"}) {
        const auto admins = parseCcAdmins(setting);
        require(actio::contracts::cc_admins.post(admins, setting), "administrator rule differs");
        require(admins.empty() == (setting != "boss:" + discordId), "malformed administrators accepted");
    }
}
}

int main() {
    try {
        checkActors();
        checkRecovery();
        checkStop();
        checkMalformed();
        checkOffAndAddress();
        checkPublishing();
        checkAdmins();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "dialogue: %s\n", error.what());
        return 1;
    }
}
