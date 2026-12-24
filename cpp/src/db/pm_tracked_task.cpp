// Domain: project-management
#include "pm_tracked_task.hpp"
#include <algorithm>
#include <array>
#include <regex>
#include "portus/crypto.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;
constexpr std::array statuses{"open", "in_progress", "review", "closed"};
constexpr std::array priorities{"low", "medium", "high", "critical"};

bool allowed(const Json& value, const auto& values) {
    return std::ranges::find(values, value.as_string()) != values.end();
}

Json nullableText(const Json& value) {
    return value.is_string() ? value : Json{};
}

Json textArray(const Json& value) {
    auto result = Json::array();
    for (const auto& text : value.items())
        if (text.is_string()) result.push_back(text);
    return result;
}

bool equalField(std::string_view field, const Json& a, const Json& b) {
    if (field != "assignees" && field != "labels") return a == b;
    const auto views = [](const Json& array) {
        std::vector<std::string_view> values;
        for (const auto& item : array.items()) values.emplace_back(item.as_string());
        std::ranges::sort(values);
        return values;
    };
    return views(a) == views(b);
}

bool boundedText(const Json& value, std::size_t max) {
    return validString(value) && utf16Length(value.as_string()) <= max;
}

bool validPatchField(std::string_view field, const Json& value) {
    if (field == "title") return boundedText(value, 1000) && !value.as_string().empty();
    if (field == "status") return allowed(value, statuses);
    if (field == "priority") return allowed(value, priorities);
    if (field == "assignees" || field == "labels") {
        return value.is_array() && value.items().size() <= (field == "assignees" ? 100U : 200U)
            && std::ranges::all_of(value.items(), [](const Json& item) { return boundedText(item, 200); });
    }
    if (field == "dueDate") {
        static const std::regex date("[0-9]{4}-[0-9]{2}-[0-9]{2}");
        return value.is_null() || (value.as_string().size() == 10 && std::regex_match(value.as_string(), date));
    }
    if (field == "description") return value.is_null() || boundedText(value, 200'000);
    if (field == "milestoneExternalId") return value.is_null() || boundedText(value, 200);
    if (field == "milestoneName") return value.is_null() || boundedText(value, 1000);
    return false;
}
}

Json pmTrackedTask(const Json& source) {
    return Json::object({
        {"title", source.at("title").as_string()}, {"description", nullableText(source.at("description"))},
        {"status", allowed(source.at("status"), statuses) ? source.at("status") : Json("open")},
        {"priority", allowed(source.at("priority"), priorities) ? source.at("priority") : Json("medium")},
        {"assignees", textArray(source.at("assignees"))}, {"labels", textArray(source.at("labels"))},
        {"dueDate", nullableText(source.at("dueDate"))},
        {"milestoneExternalId", nullableText(source.at("milestoneExternalId"))},
        {"milestoneName", nullableText(source.at("milestoneName"))}
    });
}

bool pmTrackedTaskDiffers(const Json& left, const Json& right) {
    return std::ranges::any_of(left.members(), [&](const auto& field) {
        return !equalField(field.first, field.second, right.at(field.first));
    });
}

Json mergePmTrackedTask(const Json& base, const Json& local, const Json& external, const Json& patch) {
    if (!patch.is_object()) throw WriteError("resolvedData が不正です");
    auto merged = base;
    for (const auto& [field, localValue] : local.members()) {
        const auto& baseValue = base.at(field);
        const auto& externalValue = external.at(field);
        if (!equalField(field, baseValue, externalValue)) merged.set(field, externalValue);
        else if (!equalField(field, baseValue, localValue)) merged.set(field, localValue);
    }
    for (const auto& [field, value] : patch.members()) {
        if (!validPatchField(field, value)) throw WriteError("resolvedData が不正です");
        merged.set(field, value);
    }
    return merged;
}

std::string pmDescriptionHash(const Json& description) {
    const auto& text = description.as_string();
    return text.empty() ? std::string{} : portus::hex(portus::sha256(text)).substr(0, 16);
}

std::vector<std::string> pmChangedFields(const Json& base, const Json& version) {
    std::vector<std::string> changed;
    for (const auto& [field, value] : base.members())
        if (!equalField(field, value, version.at(field))) changed.push_back(field);
    return changed;
}

bool pmTrackedFieldAccepts(std::string_view field, const Json& value) { return validPatchField(field, value); }
}
