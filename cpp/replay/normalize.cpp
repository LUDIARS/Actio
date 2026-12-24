// Domain: service-runtime
#include "normalize.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <numeric>
#include <optional>
#include "actio/numeric.hpp"
#include "portus/crypto.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::replay {
namespace {
using portus::Json;
constexpr std::int64_t minute = 60'000, day = 86'400'000;

bool digit(char c) { return c >= '0' && c <= '9'; }
bool hex(char c) { return digit(c) || (c >= 'a' && c <= 'f'); }
bool word(char c) { return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

// Whether text matches `shape` at `at`: 0 is a digit, x a hexadecimal digit, anything else itself.
bool shaped(std::string_view text, std::size_t at, std::string_view shape) {
    if (text.size() - at < shape.size()) return false;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const char c = text[at + i], wanted = shape[i];
        if (wanted == '0' ? !digit(c) : wanted == 'x' ? !hex(c) : c != wanted) return false;
    }
    return true;
}

bool bounded(std::string_view text, std::size_t at, std::size_t size) {
    return (at == 0 || !word(text[at - 1])) && (at + size == text.size() || !word(text[at + size]));
}

// The length of a date and time at `at` with its fraction and zone, or 0.
std::size_t timeLength(std::string_view text, std::size_t at) {
    if (!shaped(text, at, "0000-00-00T00:00:00") && !shaped(text, at, "0000-00-00 00:00:00")) return 0;
    auto end = at + 19;
    if (end + 1 < text.size() && text[end] == '.' && digit(text[end + 1])) for (++end; end < text.size() && digit(text[end]);) ++end;
    const auto rest = text.substr(end);
    for (const std::string_view zone : {"Z", "+00:00", "+00"}) if (rest.starts_with(zone)) return end + zone.size() - at;
    return end - at;
}

std::optional<std::int64_t> readTime(std::string text) {
    text[10] = 'T';
    if (text.ends_with("+00:00")) text.resize(text.size() - 6);
    else if (text.ends_with("+00")) text.resize(text.size() - 3);
    if (!text.ends_with('Z')) text += 'Z';
    return portus::parse_iso8601_ms(text);
}

// Runs of exactly `size` digits that belong to no longer word.
bool number(std::string_view text, std::size_t at, std::size_t size) {
    return shaped(text, at, std::string_view("0000000000000").substr(0, size)) && bounded(text, at, size);
}


std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) text.replace(at, from.size(), to);
    return text;
}
}

std::vector<std::pair<std::size_t, std::string_view>> uuids(std::string_view text) {
    constexpr std::string_view shape = "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx";
    std::vector<std::pair<std::size_t, std::string_view>> found;
    for (std::size_t at = 0; at + shape.size() <= text.size();) {
        if (shaped(text, at, shape) && bounded(text, at, shape.size())) {
            found.emplace_back(at, text.substr(at, shape.size()));
            at += shape.size();
        } else {
            ++at;
        }
    }
    return found;
}

bool Normalizer::recent(double value) const {
    const auto now = static_cast<double>(portus::now_ms() + minute), from = static_cast<double>(since_ - minute);
    return (value >= from && value <= now) || (value >= from / 1000 && value <= now / 1000);
}

std::string Normalizer::text(std::string value) {
    for (const auto& [from, to] : known_) value = replaceAll(std::move(value), from, to);
    std::string out;
    std::size_t copied = 0;
    for (const auto& [at, id] : uuids(value)) {
        const auto [entry, added] = seen_.try_emplace(std::string(id));
        if (added) entry->second = "<uuid " + std::to_string(seen_.size()) + '>';
        out.append(value, copied, at - copied) += entry->second;
        copied = at + id.size();
    }
    value = out.append(value, copied);
    out.clear();
    for (std::size_t at = 0; at < value.size();) {
        if (const auto size = timeLength(value, at)) {
            const auto time = readTime(value.substr(at, size));
            const bool now = time && *time >= since_ - minute && *time <= portus::now_ms() + minute;
            out += now ? "<now>" : value.substr(at, size);
            at += size;
        } else if (number(value, at, 13) && recent(requireNumber<double>(std::string_view(value).substr(at, 13)))) {
            out += "<now>";
            at += 13;
        } else {
            out += value[at++];
        }
    }
    return out;
}

Json Normalizer::operator()(const Json& value) {
    if (value.is_string()) return text(value.as_string());
    if (value.is_number() && recent(value.as_number())) return "<now>";
    if (value.is_array()) {
        auto out = Json::array();
        for (const auto& item : value.items()) out.push_back((*this)(item));
        return out;
    }
    if (value.is_object()) {
        auto out = Json::object();
        for (const auto& [key, item] : value.members()) {
            auto name = text(key);
            out.set(std::move(name), (*this)(item));
        }
        return out;
    }
    return value;
}

void mask(Json& value, std::string_view path) {
    const auto dot = path.find('.');
    const auto head = path.substr(0, dot), rest = dot == std::string_view::npos ? std::string_view() : path.substr(dot + 1);
    const auto visit = [&](const Json& item) {
        auto changed = item;
        if (!rest.empty()) mask(changed, rest);
        else if (!item.is_null()) changed = item.is_string() ? "<string>" : item.is_number() ? "<number>" : item.is_bool() ? "<boolean>" : "<object>";
        return changed;
    };
    auto out = value.is_array() ? Json::array() : Json::object();
    if (value.is_array()) {
        std::size_t index = 0;
        for (const auto& item : value.items()) out.push_back(head == "*" || head == std::to_string(index++) ? visit(item) : item);
    } else if (value.is_object()) {
        for (const auto& [key, item] : value.members()) out.set(key, head == "*" || head == key ? visit(item) : item);
    } else {
        return;
    }
    value = std::move(out);
}

std::string placeTimes(std::string text, std::int64_t now) {
    std::string out;
    std::size_t copied = 0;
    for (std::size_t at = 0; (at = text.find("<<now", at)) != std::string::npos;) {
        const auto end = text.find(">>", at), space = text.find(' ', at);
        std::int64_t offset = 0;
        const char* first = text.data() + at + 5;
        // from_chars reads a minus but no plus.
        if (*first == '+') ++first;
        std::from_chars(first, text.data() + space, offset);
        const auto form = std::string_view(text).substr(space + 1, end - space - 1);
        const auto time = now + offset;
        out.append(text, copied, at - copied);
        if (form == "iso") out += portus::iso_time(time);
        else if (form == "day") out += portus::iso_time(now / day * day + offset).substr(0, 10);
        else out += std::to_string(form == "ms" ? time : time / 1000);
        at = copied = end + 2;
    }
    return out.append(text, copied);
}

std::string loose(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        if (shaped(text, at, "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx")) {
            out += "<uuid>";
            at += 36;
        } else if (const auto size = timeLength(text, at)) {
            out += "<time>";
            at += size;
        } else if (number(text, at, 13) || number(text, at, 10)) {
            for (out += "<time>"; at < text.size() && (digit(text[at]) || (text[at] == '.' && at + 1 < text.size() && digit(text[at + 1])));) ++at;
        } else {
            out += text[at++];
        }
    }
    return out;
}

namespace {
Json inOrder(const Json& value) {
    if (value.is_array()) {
        auto items = value.items();
        for (auto& item : items) item = inOrder(item);
        return items;
    }
    if (!value.is_object()) return value;
    auto members = value.members();
    std::ranges::sort(members, {}, &Json::Member::first);
    for (auto& [key, item] : members) item = inOrder(item);
    return Json::from_members(std::move(members));
}
}

std::string canonical(const Json& value) { return inOrder(value).dump(); }

Json digest(const Json& value) {
    const auto text = canonical(value);
    std::string hexadecimal;
    for (const unsigned char byte : portus::sha256(text)) hexadecimal += std::format("{:02x}", byte);
    return Json::object({{"digest", hexadecimal}, {"bytes", text.size()}});
}

std::vector<std::size_t> inOrderOf(std::span<const std::string> expected, std::span<const std::string> actual) {
    std::vector<std::size_t> left(actual.size()), out;
    std::iota(left.begin(), left.end(), std::size_t{0});
    std::vector<std::optional<std::size_t>> places;
    for (const auto& one : expected) {
        const auto same = std::ranges::find_if(left, [&](std::size_t at) { return actual[at] == one; });
        places.push_back(same == left.end() ? std::nullopt : std::optional(*same));
        if (same != left.end()) left.erase(same);
    }
    // The place of one that did not come goes to one that came unexpectedly, so that the difference shows both.
    auto next = left.begin();
    for (const auto& place : places) if (place) out.push_back(*place); else if (next != left.end()) out.push_back(*next++);
    out.insert(out.end(), next, left.end());
    return out;
}

std::vector<std::string> differences(const Json& expected, const Json& actual, const std::string& path) {
    if (expected == actual) return {};
    std::vector<std::string> all;
    const auto below = [&](const std::string& key, const Json* left, const Json* right) {
        static const Json missing = "(なし)";
        const auto found = differences(left ? *left : missing, right ? *right : missing, path + '/' + key);
        all.insert(all.end(), found.begin(), found.end());
    };
    if (expected.is_object() && actual.is_object()) {
        for (const auto& [key, item] : expected.members()) below(key, &item, actual.find(key));
        for (const auto& [key, item] : actual.members()) if (!expected.find(key)) below(key, nullptr, &item);
        return all;
    }
    if (expected.is_array() && actual.is_array()) {
        const auto &left = expected.items(), &right = actual.items();
        for (std::size_t i = 0; i < std::max(left.size(), right.size()); ++i)
            below(std::to_string(i), i < left.size() ? &left[i] : nullptr, i < right.size() ? &right[i] : nullptr);
        return all;
    }
    const auto shown = [](const Json& value) { return value.dump().substr(0, 300); };
    return {(path.empty() ? "/" : path) + "\n      記録: " + shown(expected) + "\n      今回: " + shown(actual)};
}
}
