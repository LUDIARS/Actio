// Domain: chat-integration
#include "input.hpp"
#include <algorithm>
#include <cmath>
#include "errors.hpp"
#include "text.hpp"
#include "write_input.hpp"

namespace actio::chat {
namespace {
using portus::Json;

void require(bool valid) {
    if (!valid) throw InvalidInput();
}

std::string identifier(const Json& value) { return requiredText(value, 1, 200); }

Json textList(const Json& value, std::size_t min, std::size_t max) {
    require(value.is_array() && value.items().size() >= min && value.items().size() <= max);
    auto result = Json::array();
    for (const auto& entry : value.items()) result.push_back(requiredText(entry, 1, 1000));
    return result;
}

bool snowflake(std::string_view value) { return allDigits(value) && value.size() >= 5 && value.size() <= 25; }

bool dailyTime(std::string_view value) {
    return value.size() == 5 && value[2] == ':' && allDigits(value.substr(0, 2)) && allDigits(value.substr(3))
        && value.substr(0, 2) < "24" && value[3] < '6';
}

bool tokenReference(std::string_view value) {
    constexpr std::string_view prefix = "ACTIO_DISCORD_";
    return value.starts_with(prefix) && value.size() > prefix.size()
        && std::ranges::all_of(value.substr(prefix.size()), [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
           });
}

// zod's z.string().datetime(): a real UTC date-time ending in Z. The seconds are optional.
bool utcTime(std::string_view value) {
    return value.size() >= 17 && value.ends_with('Z') && !value.substr(11).starts_with("24") && parseTime(value).has_value();
}

Json parseConnection(const Json& input) {
    onlyKeys(input, {"platform", "workspaceId", "backlogChannelId", "categoryId", "archiveCategoryId", "tokenRef",
                     "dailyAt", "timezone", "enabled", "joinDiscussion"});
    const auto& platform = textAt(input, "platform");
    require(platform == "discord" || platform == "slack");
    auto value = Json::object({{"platform", platform}});
    for (const char* key : {"workspaceId", "backlogChannelId", "categoryId", "archiveCategoryId"}) {
        const auto* submitted = input.find(key);
        const bool optional = std::string_view(key).ends_with("ategoryId");
        if (!submitted && optional) continue;
        const auto id = identifier(submitted ? *submitted : Json());
        require(platform != "discord" || snowflake(id));
        value.set(key, id);
    }
    if (const auto* reference = input.find("tokenRef")) {
        require(tokenReference(reference->as_string()));
        value.set("tokenRef", *reference);
    }
    const auto* daily = input.find("dailyAt");
    require(!daily || dailyTime(daily->as_string()));
    value.set("dailyAt", daily ? *daily : Json("09:00"));
    const auto* timezone = input.find("timezone");
    require(!timezone || validTimezone(timezone->as_string()));
    value.set("timezone", timezone ? *timezone : Json("Asia/Tokyo"));
    for (const char* key : {"enabled", "joinDiscussion"}) {
        const auto* flag = input.find(key);
        value.set(key, flag && requiredFlag(*flag));
    }
    return value;
}
}

Json parseBody(std::string_view body) {
    try {
        return parseJson(body);
    } catch (const portus::JsonError&) {
        throw InvalidInput();
    }
}

void onlyKeys(const Json& value, std::initializer_list<std::string_view> keys) {
    require(value.is_object());
    for (const auto& [key, entry] : value.members()) require(std::ranges::find(keys, key) != keys.end());
}

std::string requiredText(const Json& value, std::size_t min, std::size_t max) {
    require(value.is_string());
    auto text = trimmed(value.as_string());
    const auto length = utf16Length(text);
    require(length >= min && length <= max);
    return text;
}

double requiredInteger(const Json& value, double min) {
    constexpr double maximum = 9007199254740991;
    const auto number = value.as_number();
    require(value.is_number() && std::trunc(number) == number && number >= min && number <= maximum);
    return number;
}

bool requiredFlag(const Json& value) {
    require(value.is_bool());
    return value.as_bool();
}

ConnectionChange parseConnectionChange(std::string_view body, double minimumRevision) {
    const auto input = parseBody(body);
    onlyKeys(input, {"revision", "connection"});
    return {requiredInteger(input.at("revision"), minimumRevision), parseConnection(input.at("connection"))};
}

Json parseConfirmation(std::string_view body) {
    const auto input = parseBody(body);
    onlyKeys(input, {"revision", "title", "purpose", "change", "acceptance", "reviewNote", "projectId", "assigneeId",
                     "deadline"});
    auto value = Json::object({
        {"revision", requiredInteger(input.at("revision"), 1)},
        {"title", requiredText(input.at("title"), 1, 200)},
        {"purpose", requiredText(input.at("purpose"), 1, 4000)},
        {"change", requiredText(input.at("change"), 1, 12000)},
        {"acceptance", textList(input.at("acceptance"), 1, 30)},
        {"reviewNote", requiredText(input.at("reviewNote"), 1, 4000)}});
    for (const char* key : {"projectId", "assigneeId"}) {
        const auto& submitted = input.at(key);
        value.set(key, submitted.is_null() ? Json() : Json(identifier(submitted)));
    }
    const auto& deadline = input.at("deadline");
    require(deadline.is_null() || utcTime(deadline.as_string()));
    value.set("deadline", deadline);
    return value;
}

Json parseReview(const Json& input) {
    onlyKeys(input, {"title", "purpose", "change", "acceptance", "questions", "concerns"});
    return Json::object({
        {"title", requiredText(input.at("title"), 1, 200)},
        {"purpose", requiredText(input.at("purpose"), 0, 4000)},
        {"change", requiredText(input.at("change"), 0, 12000)},
        {"acceptance", textList(input.at("acceptance"), 0, 30)},
        {"questions", textList(input.at("questions"), 0, 20)},
        {"concerns", textList(input.at("concerns"), 0, 20)}});
}
}
