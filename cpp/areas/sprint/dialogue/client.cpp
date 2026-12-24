// Domain: sprint-human-gates
#include "client.hpp"
#include <algorithm>
#include <chrono>
#include <stdexcept>
#include "../store/contracts.hpp"
#include "planning_unicode.hpp"
#include "actio/numeric.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "write_input.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
[[noreturn]] void malformed() { throw std::runtime_error("Cc の応答形式が不正です"); }
void check(bool valid) { if (!valid) malformed(); }

bool digits(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}
bool identifier(const Json& value) {
    return validString(value) && !value.as_string().empty() && utf16Length(value.as_string()) <= 200;
}
bool textOrNull(const Json* value) { return value && (value->is_null() || validString(*value)); }
bool fingerprint(const Json& value) {
    const auto& text = value.as_string();
    return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}
bool safeInteger(const Json& value, double min) {
    const auto n = value.as_number(-1e300);
    return n >= min && n <= 9007199254740991.0 && std::trunc(n) == n;
}

// z.string().datetime(): a UTC stamp of a real day, seconds and their fraction optional.
bool dateTime(const std::string& text) {
    if (text.size() < 17 || text.back() != 'Z' || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':') return false;
    const auto number = [&](std::size_t at, std::size_t size) {
        const auto part = std::string_view(text).substr(at, size);
        return digits(part) ? requireNumber<int>(part) : 10000;
    };
    const std::chrono::year_month_day date{std::chrono::year(number(0, 4)), std::chrono::month(static_cast<unsigned>(number(5, 2) % 100)),
                                           std::chrono::day(static_cast<unsigned>(number(8, 2) % 100))};
    if (number(0, 4) > 9999 || number(5, 2) > 12 || number(8, 2) > 31 || !date.ok() || number(11, 2) > 23 || number(14, 2) > 59) return false;
    const auto rest = std::string_view(text).substr(16, text.size() - 17);
    if (rest.empty()) return true;
    if (rest.size() < 3 || rest[0] != ':' || number(17, 2) > 59) return false;
    return rest.size() == 3 || (rest[3] == '.' && digits(rest.substr(4)));
}

Json parseEvent(const Json& value) {
    const auto& reason = value.at("reason");
    check(validString(reason));
    const auto trimmed = trimPlanningInput(reason.as_string());
    const auto& taskIds = value.at("taskIds");
    const auto& actor = value.at("actor");
    check(identifier(value.at("eventId")) && validString(value.at("dialogueKey")) && !value.at("dialogueKey").as_string().empty()
        && identifier(value.at("teamId")) && identifier(value.at("sprintId")) && safeInteger(value.at("revision"), 1)
        && fingerprint(value.at("sourceFingerprint")) && isPhaseAction(value.at("action"))
        && !trimmed.empty() && utf16Length(trimmed) <= 4000
        && taskIds.is_array() && taskIds.items().size() <= 5000 && std::ranges::all_of(taskIds.items(), identifier)
        && digits(actor.at("discordUserId").as_string()) && digits(actor.at("discordGuildId").as_string())
        && dateTime(value.at("occurredAt").as_string()));
    auto event = value;
    event.set("reason", trimmed);
    return event;
}
}

DialogueClient::DialogueClient(Call& call, const std::string& base) : call_(call), base_(base) {
    portus::Url url;
    if (base.empty()) throw std::runtime_error("CONCORDIA_URL が未設定です。スプリント通知を配送できません");
    if (!portus::parse_url(base, url) || (url.scheme != "http" && url.scheme != "https") || !url.userinfo.empty()
        || base.find_first_of("?#") != std::string::npos)
        throw std::runtime_error("CONCORDIA_URL が不正です");
    if (base_.ends_with('/')) base_.pop_back();
}

Json DialogueClient::send(const char* method, const std::string& path, const std::optional<Json>& body) {
    call_.releaseDb();
    portus::FetchRequest request;
    request.method = method;
    request.headers = {{"Content-Type", "application/json; charset=utf-8"}, {"Accept", "*/*"}};
    if (body) request.body = body->dump();
    request.timeout_ms = 10000;
    portus::FetchResponse response;
    try {
        response = call_.services.fetch(base_ + path, request);
    } catch (const portus::FetchError&) {
        throw std::runtime_error("fetch failed");
    }
    if (!response.ok()) throw std::runtime_error("Cc sprint dialogue HTTP " + std::to_string(response.status));
    if (utf16Length(response.body) > 2000000) throw std::runtime_error("Cc response exceeds limit");
    try {
        return Json::parse(response.body);
    } catch (const portus::JsonError&) {
        malformed();
    }
}

Delivery DialogueClient::publish(const Json& projection) {
    const auto& key = projection.at("dialogueKey");
    const auto answer = send("PUT", "/v1/sprint-dialogues/" + portus::percent_encode_component(key.as_string()), projection);
    const auto& dialogue = answer.at("dialogue");
    const auto& status = dialogue.at("deliveryStatus").as_string();
    check(dialogue.at("dialogueKey").is_string() && safeInteger(dialogue.at("revision"), -9007199254740991.0)
        && (status == "pending" || status == "delivered" || status == "failed" || status == "unknown")
        && textOrNull(dialogue.find("threadUrl")) && textOrNull(dialogue.find("lastError")));
    if (dialogue.at("dialogueKey") != key || dialogue.at("revision") != projection.at("revision"))
        throw std::runtime_error("Cc projection revision does not match");
    const auto text = [&](const char* name) {
        const auto& value = dialogue.at(name);
        return value.is_null() ? std::nullopt : std::optional(value.as_string());
    };
    return {status, text("threadUrl"), text("lastError")};
}

std::vector<Json> DialogueClient::events() {
    const auto answer = send("GET", "/v1/sprint-dialogues/events?limit=100", std::nullopt);
    const auto& rows = answer.at("events");
    check(rows.is_array() && rows.items().size() <= 100);
    std::vector<Json> events;
    for (const auto& row : rows.items()) events.push_back(parseEvent(row));
    return events;
}

void DialogueClient::acknowledge(const std::string& eventId, const std::string& outcome, const std::string& reason) {
    send("POST", "/v1/sprint-dialogues/events/" + portus::percent_encode_component(eventId) + "/ack",
         Json::object({{"outcome", outcome}, {"reason", reason}}));
}
}
