// Domain: external-modules
#include "shape.hpp"
#include <algorithm>
#include <cmath>
#include "js_text.hpp"
#include "write_input.hpp"

namespace actio::plansupport::shape {
namespace {
using portus::Json;

bool aborted(const Draft& draft) { return std::ranges::any_of(draft.issues, [](const Issue& issue) { return !issue.soft; }); }

std::string received(const std::optional<Json>& value) {
    if (!value) return "undefined";
    if (value->is_null()) return "null";
    if (value->is_array()) return "array";
    if (value->is_object()) return "object";
    if (value->is_string()) return "string";
    if (value->is_bool()) return "boolean";
    const auto number = value->as_number();
    return std::isnan(number) ? "NaN" : std::isinf(number) ? number > 0 ? "Infinity" : "-Infinity" : "number";
}

void wrongType(Draft& draft, std::string_view expected, bool soft = false) {
    draft.issues.push_back({"Invalid input: expected " + std::string(expected) + ", received " + received(draft.value), soft});
}

std::string quoted(const std::vector<std::string>& values, std::string_view separator) {
    std::string joined;
    for (const auto& value : values) {
        if (!joined.empty()) joined += separator;
        joined += '"' + value + '"';
    }
    return joined;
}

struct Length { std::size_t size; const char* origin; const char* unit; };
std::optional<Length> lengthOf(const Draft& draft) {
    if (draft.value && draft.value->is_string()) return Length{utf16Length(draft.value->as_string()), "string", "characters"};
    if (draft.value && draft.value->is_array()) return Length{draft.value->items().size(), "array", "items"};
    return std::nullopt;
}

std::string digits(double value) { return Json(value).dump(); }
void tooSmall(Draft& draft, const std::string& bound) {
    draft.issues.push_back({"Too small: expected number to be " + bound, true});
}

constexpr double safeInteger = 9007199254740991.0;
}

Type Type::with(Step check, bool always) const {
    auto copy = *this;
    copy.checks_.push_back({std::move(check), always});
    return copy;
}

void Type::run(Draft& draft) const {
    parse_(draft);
    bool stopped = aborted(draft);
    for (const auto& check : checks_) {
        if (stopped && !check.always) continue;
        check.run(draft);
        stopped = stopped || aborted(draft);
    }
}

Type Type::min(std::size_t length) const {
    return with([length](Draft& draft) {
        const auto actual = lengthOf(draft);
        if (actual && actual->size < length)
            draft.issues.push_back({std::string("Too small: expected ") + actual->origin + " to have >=" + std::to_string(length)
                + ' ' + actual->unit, true});
    }, true);
}

Type Type::max(std::size_t length) const {
    return with([length](Draft& draft) {
        const auto actual = lengthOf(draft);
        if (actual && actual->size > length)
            draft.issues.push_back({std::string("Too big: expected ") + actual->origin + " to have <=" + std::to_string(length)
                + ' ' + actual->unit, true});
    }, true);
}

Type Type::trim() const {
    return with([](Draft& draft) { draft.value = jsTrim(draft.value->as_string()); });
}

Type Type::matches(std::function<bool(std::string_view)> accepts, std::string message) const {
    return with([accepts = std::move(accepts), message = std::move(message)](Draft& draft) {
        if (!accepts(draft.value->as_string())) draft.issues.push_back({message, true});
    });
}

Type Type::integer() const {
    return with([](Draft& draft) {
        const auto value = draft.value->as_number();
        if (!std::isfinite(value) || std::trunc(value) != value) wrongType(draft, "int");
        else if (value > safeInteger) draft.issues.push_back({"Too big: expected int to be <=9007199254740991", true});
        else if (value < -safeInteger) draft.issues.push_back({"Too small: expected int to be >=-9007199254740991", true});
    });
}

Type Type::atLeast(double minimum) const {
    return with([minimum](Draft& draft) {
        if (draft.value->as_number() < minimum) tooSmall(draft, ">=" + digits(minimum));
    });
}

Type Type::atMost(double maximum) const {
    return with([maximum](Draft& draft) {
        if (draft.value->as_number() > maximum)
            draft.issues.push_back({"Too big: expected number to be <=" + digits(maximum), true});
    });
}

Type Type::positive() const {
    return with([](Draft& draft) { if (!(draft.value->as_number() > 0)) tooSmall(draft, ">0"); });
}

Type Type::refine(std::function<bool(const Json&)> accepts, std::string message) const {
    return with([accepts = std::move(accepts), message = std::move(message)](Draft& draft) {
        if (!accepts(*draft.value)) draft.issues.push_back({message, true});
    });
}

Type Type::nullable() const {
    return Type([inner = *this](Draft& draft) { if (!draft.value || !draft.value->is_null()) inner.run(draft); });
}

Type Type::optional() const {
    Type copy([inner = *this](Draft& draft) { if (draft.value) inner.run(draft); });
    copy.optional_ = true;
    return copy;
}

Type Type::withDefault(Json value) const {
    return Type([inner = *this, value = std::move(value)](Draft& draft) {
        if (draft.value) inner.run(draft);
        else draft.value = value;
    });
}

Type text() {
    return Type([](Draft& draft) { if (!draft.value || !draft.value->is_string()) wrongType(draft, "string"); });
}

Type number() {
    return Type([](Draft& draft) {
        if (!draft.value || !draft.value->is_number() || !std::isfinite(draft.value->as_number())) wrongType(draft, "number");
    });
}

Type boolean() {
    return Type([](Draft& draft) { if (!draft.value || !draft.value->is_bool()) wrongType(draft, "boolean"); });
}

Type any() { return Type([](Draft&) {}); }

Type oneOf(std::vector<std::string> values) {
    return Type([values = std::move(values)](Draft& draft) {
        if (!draft.value || !draft.value->is_string() || !std::ranges::contains(values, draft.value->as_string()))
            draft.issues.push_back({"Invalid option: expected one of " + quoted(values, "|")});
    });
}

Type constant(Json value) {
    return Type([value = std::move(value)](Draft& draft) {
        if (draft.value != value) draft.issues.push_back({"Invalid input: expected " + value.dump()});
    });
}

Type array(Type element) {
    return Type([element = std::move(element)](Draft& draft) {
        if (!draft.value || !draft.value->is_array()) { wrongType(draft, "array"); return; }
        auto parsed = Json::array();
        for (const auto& item : draft.value->items()) {
            Draft entry{item, {}};
            element.run(entry);
            draft.issues.insert(draft.issues.end(), entry.issues.begin(), entry.issues.end());
            parsed.push_back(entry.value.value_or(Json()));
        }
        draft.value = std::move(parsed);
    });
}

Type object(Fields fields, Extra extra) {
    return Type([fields = std::move(fields), extra](Draft& draft) {
        if (!draft.value || !draft.value->is_object()) { wrongType(draft, "object"); return; }
        Json::Object parsed;
        for (const auto& [key, type] : fields) {
            const auto* present = draft.value->find(key);
            if (!present && type.optionalKey()) continue;
            Draft field{present ? std::optional(*present) : std::nullopt, {}};
            type.run(field);
            draft.issues.insert(draft.issues.end(), field.issues.begin(), field.issues.end());
            if (field.value) parsed.emplace_back(key, std::move(*field.value));
        }
        if (extra != Extra::Strip) {
            std::vector<std::string> unknown;
            for (const auto& [key, value] : draft.value->members()) {
                if (std::ranges::contains(fields, key, &Fields::value_type::first)) continue;
                if (extra == Extra::Keep) parsed.emplace_back(key, value);
                else unknown.push_back(key);
            }
            if (!unknown.empty())
                draft.issues.push_back({std::string("Unrecognized key") + (unknown.size() > 1 ? "s" : "") + ": " + quoted(unknown, ", ")});
        }
        draft.value = Json::from_members(std::move(parsed));
    });
}

Type record(Type value) {
    return Type([value = std::move(value)](Draft& draft) {
        if (!draft.value || !draft.value->is_object()) { wrongType(draft, "record"); return; }
        Json::Object parsed;
        for (const auto& [key, item] : draft.value->members()) {
            Draft entry{item, {}};
            value.run(entry);
            draft.issues.insert(draft.issues.end(), entry.issues.begin(), entry.issues.end());
            parsed.emplace_back(key, entry.value.value_or(Json()));
        }
        draft.value = Json::from_members(std::move(parsed));
    });
}

Type either(std::vector<Type> options) {
    return Type([options = std::move(options)](Draft& draft) {
        for (const auto& option : options) {
            Draft attempt{draft.value, {}};
            option.run(attempt);
            if (attempt.issues.empty()) { draft.value = std::move(attempt.value); return; }
        }
        draft.issues.push_back({"Invalid input"});
    });
}

Type tagged(std::string key, std::vector<std::pair<std::string, Type>> options) {
    return Type([key = std::move(key), options = std::move(options)](Draft& draft) {
        if (!draft.value || !draft.value->is_object()) { wrongType(draft, "object"); return; }
        const auto& tag = draft.value->at(key);
        for (const auto& [name, type] : options)
            if (tag.is_string() && tag.as_string() == name) { type.run(draft); return; }
        draft.issues.push_back({"Invalid input"});
    });
}

Type numbers(std::size_t length) {
    return Type([length](Draft& draft) {
        const bool valid = draft.value && draft.value->is_array() && draft.value->items().size() == length
            && std::ranges::all_of(draft.value->items(), [](const Json& item) {
                return item.is_number() && std::isfinite(item.as_number());
            });
        if (!valid) draft.issues.push_back({"Invalid input: expected tuple"});
    });
}

Type instant() {
    return text().matches([](std::string_view value) { return isoInstant(value).has_value(); }, "Invalid ISO datetime");
}

Json parse(const Type& type, std::optional<Json> value) {
    Draft draft{std::move(value), {}};
    type.run(draft);
    if (draft.issues.empty()) return draft.value.value_or(Json());
    std::string message;
    for (const auto& issue : draft.issues) {
        if (!message.empty()) message += "; ";
        message += issue.message;
    }
    throw Mismatch(message);
}

std::optional<Json> tryParse(const Type& type, const Json& value) {
    Draft draft{value, {}};
    type.run(draft);
    return draft.issues.empty() ? std::move(draft.value) : std::nullopt;
}
}
