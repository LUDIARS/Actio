// Domain: task-modules
#include "issue_fields.hpp"
#include "actio/issue_fields.hpp"
#include <algorithm>
#include <chrono>
#include <regex>
#include <stdexcept>
#include "write_input.hpp"
#include "actio/numeric.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:07466053 */
#include "../../contracts/issue_field_validation.hpp" /* augur-inject:contract-predicate:58917e9a */

namespace actio {
namespace {
using portus::Json;

bool fieldType(std::string_view type) {
    return type == "text" || type == "number" || type == "boolean" || type == "date"
        || type == "select" || type == "multi_select" || type == "json";
}

bool dateValue(const Json& value) {
    if (!value.is_string()) return false;
    static const std::regex iso(
        R"(^([0-9]{4})-([0-9]{2})-([0-9]{2})([Tt ]([01][0-9]|2[0-3]):[0-5][0-9](:[0-5][0-9](\.[0-9]{1,9})?)?([Zz]|[+-]([01][0-9]|2[0-3]):?[0-5][0-9])?)?$)");
    const auto& text = value.as_string();
    std::smatch parts;
    if (text.size() > 40 || !std::regex_match(text, parts, iso)) return false;
    using namespace std::chrono;
    return year_month_day(year(requireNumber<int>(parts[1].str())), month(requireNumber<unsigned>(parts[2].str())),
                          day(requireNumber<unsigned>(parts[3].str()))).ok();
}

void requireFieldId(std::string_view id) {
    if (id.empty() || id.contains(':') || id.contains('\0'))
        throw std::invalid_argument("Invalid custom field identifier");
}
}

void IssueFields::replace(std::string_view module, const Json& definitions) {
    requireFieldId(module);
    if (!definitions.is_object()) throw std::invalid_argument("Custom field definitions must be an object");
    auto replacement = Json::array();
    for (const auto& [id, definition] : definitions.members()) {
        requireFieldId(id);
        const auto& target = definition.at("target").as_string();
        const auto* options = definition.find("options");
        const auto* required = definition.find("required");
        if (!validString(definition.at("label")) || !fieldType(definition.at("type").as_string())
            || (target != "both" && target != "event" && target != "task")
            || (required && !required->is_bool())
            || (options && (!options->is_array() || !std::ranges::all_of(options->items(), [](const Json& option) {
                return validString(option.at("value")) && validString(option.at("label"));
            })))) throw std::invalid_argument("Invalid custom field definition");
        auto field = definition;
        field.set("id", id);
        field.set("moduleId", module);
        field.set("key", std::string(module) + ':' + id);
        replacement.push_back(std::move(field));
    }
    const std::lock_guard lock(mutex_);
    auto updated = Json::array();
    for (const auto& field : fields_.items())
        if (field.at("moduleId").as_string() != module) updated.push_back(field);
    for (const auto& field : replacement.items()) updated.push_back(field);
    fields_ = std::move(updated);
}

Json IssueFields::list() const {
    const std::lock_guard lock(mutex_);
    return fields_;
}

Json IssueFields::find(std::string_view module, std::string_view id) const {
    const std::lock_guard lock(mutex_);
    for (const auto& field : fields_.items())
        if (field.at("moduleId").as_string() == module && field.at("id").as_string() == id) return field;
    return {};
}

std::string validateIssueField(const Json& definition, std::string_view target, const Json& value) { return ::augur::invoke_observed(::augur::ContractSpec{"C-82", "5dafd29a", "src/db/issue_fields.cpp:79"}, actio::contracts::issue_field_validation, [&]() -> std::string { /* augur-inject:contract-wrap:5dafd29a */
    const auto& key = definition.at("key").as_string();
    if (!definition.is_object()) return "unknown custom field";
    const auto& scope = definition.at("target").as_string();
    if (scope != "both" && scope != target)
        return "custom field " + key + " cannot be attached to " + std::string(target);
    if (value.is_null()) return definition.at("required").as_bool() ? "custom field " + key + " is required" : "";

    const auto& type = definition.at("type").as_string();
    const auto& options = definition.at("options");
    const auto allowed = [&](const Json& item) {
        return item.is_string() && (!options.is_array() || std::ranges::any_of(options.items(),
            [&](const Json& option) { return option.at("value") == item; }));
    };
    if (type == "json" || (type == "text" && value.is_string())
        || (type == "number" && value.is_number() && std::isfinite(value.as_number()))
        || (type == "boolean" && value.is_bool()) || (type == "date" && dateValue(value))
        || (type == "select" && allowed(value))
        || (type == "multi_select" && value.is_array() && std::ranges::all_of(value.items(), allowed))) return {};
    return "custom field " + key + ": invalid " + type + " value";
}, definition, target, value); /* augur-inject:contract-end:5dafd29a */ }
}
