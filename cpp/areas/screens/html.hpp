// Domain: web-frontend
#pragma once
// HTML written as HTML, with every value escaped for the place it lands in.
//
//   html(R"(<a href="/tasks/{}" class="{}">{}</a>)", task.id, css, task.title)
//
// The compiler reads the template: an unclosed tag, an unquoted attribute, an event handler, a value inside <script>
// or <style>, or a wrong number of values does not compile. Only `Html` enters unescaped, and only html() makes one,
// so text from a user or a database can never become markup.
// Proposed for Portus as portus/html.hpp (spec/feature/node-removal.md); nothing here knows about Actio.
#include <array>
#include <cstddef>
#include <concepts>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include "portus/util.hpp"

namespace actio::screens {
class Html;
template<class... Values> struct HtmlTemplate;
template<class... Values> Html html(HtmlTemplate<std::type_identity_t<Values>...> source, const Values&... values);

// Finished markup.
class Html {
public:
    Html() = default;
    const std::string& str() const { return text_; }
    bool empty() const { return text_.empty(); }
    Html& operator+=(const Html& more) { text_ += more.text_; return *this; }

private:
    template<class... Values> friend Html html(HtmlTemplate<std::type_identity_t<Values>...> source, const Values&... values);
    std::string text_;
};

// An attribute without a value, such as `selected`, present only when `on`: <option {}>.
struct Flag {
    consteval Flag(const char* attribute) : name(attribute) {
        for (const char c : name) if (!((c >= 'a' && c <= 'z') || c == '-')) throw "a flag is a lower-case attribute name";
        if (name.empty() || name.starts_with("on")) throw "this attribute may not be a flag";
    }
    constexpr Flag operator()(bool enabled) const { Flag copy = *this; copy.on = enabled; return copy; }
    std::string_view name;
    bool on = true;
};
inline constexpr Flag selected{"selected"}, checked{"checked"}, disabled{"disabled"}, hidden{"hidden"}, open{"open"};

// A whole address for href, src, action and formaction: a path on this site or an http(s) URL. Anything else, such as
// javascript:, becomes "#".
class Link {
public:
    explicit Link(std::string address) : address_(std::move(address)) {
        const auto lower = portus::to_lower(address_);
        const bool local = address_.starts_with('/') && !address_.starts_with("//") && !address_.starts_with("/\\");
        const bool web = lower.starts_with("https://") || lower.starts_with("http://");
        for (const unsigned char c : address_) if (c <= 0x20 || c == 0x7f) { address_ = "#"; return; }
        if (!local && !web) address_ = "#";
    }
    const std::string& str() const { return address_; }

private:
    std::string address_;
};

namespace markup {
// Where a {} stands. `link` is a whole address; `part` is a piece of one, so it is percent-encoded.
enum class Slot { text, attribute, link, part, flag };

template<class T> inline constexpr bool is_text = std::convertible_to<const T&, std::string_view>
    || (std::is_arithmetic_v<T> && !std::same_as<T, bool> && !std::same_as<T, char>);

template<class T> consteval bool fits(Slot slot) {
    if constexpr (std::same_as<T, Html>) return slot == Slot::text;
    else if constexpr (std::same_as<T, Flag>) return slot == Slot::flag;
    else if constexpr (std::same_as<T, Link>) return slot == Slot::link;
    else return is_text<T> && (slot == Slot::text || slot == Slot::attribute || slot == Slot::part);
}

constexpr bool isNameChar(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }
constexpr bool isSpace(char c) { return c == ' ' || c == '\n' || c == '\t'; }
constexpr bool oneOf(std::string_view name, std::initializer_list<std::string_view> names) {
    for (const auto entry : names) if (entry == name) return true;
    return false;
}

struct Place { std::size_t at = 0; Slot slot = Slot::text; };

// Reads a template once. Returns what is wrong with it, or nullptr. Kept separate from HtmlTemplate for the tests.
template<std::size_t Count>
constexpr const char* read(std::string_view source, std::array<Place, Count>& places) {
    std::array<std::string_view, 32> stack{};
    std::size_t depth = 0, found = 0, i = 0;
    const char* const many = "more {} than values";
    const auto place = [&](Slot slot) {
        if (found == Count) return false;
        places[found++] = {i, slot};
        i += 2;
        return true;
    };
    const auto name = [&] {
        const auto start = i;
        while (i < source.size() && isNameChar(source[i])) ++i;
        return source.substr(start, i - start);
    };
    const auto spaces = [&] { while (i < source.size() && isSpace(source[i])) ++i; };
    while (i < source.size()) {
        if (source.substr(i).starts_with("{}")) {
            if (depth && oneOf(stack[depth - 1], {"script", "style"})) return "a value inside <script> or <style>";
            if (!place(Slot::text)) return many;
            continue;
        }
        if (source[i] == '{' || source[i] == '}') return "a stray brace";
        if (source[i] == '>') return "a stray >";
        if (source[i] != '<') { ++i; continue; }
        if (source.substr(i).starts_with("<!doctype html>")) { i += 15; continue; }
        ++i;
        if (i < source.size() && source[i] == '/') {
            ++i;
            const auto closing = name();
            if (i == source.size() || source[i] != '>') return "a broken closing tag";
            if (!depth || stack[depth - 1] != closing) return "a closing tag that does not match";
            ++i;
            --depth;
            continue;
        }
        const auto tag = name();
        if (tag.empty()) return "a tag needs a lower-case name";
        for (;;) {
            const auto before = i;
            spaces();
            if (i == source.size()) return "a tag that never ends";
            if (source[i] == '>') { ++i; break; }
            if (i == before) return "attributes need a space between them";
            if (source.substr(i).starts_with("{}")) {
                if (!place(Slot::flag)) return many;
                continue;
            }
            const auto attribute = name();
            if (attribute.empty()) return "a broken attribute name";
            if (attribute.starts_with("on")) return "event handler attributes are not allowed";
            if (i == source.size() || source[i] != '=') continue;
            if (++i == source.size() || source[i] != '"') return "attribute values need double quotes";
            const auto start = ++i;
            const bool address = oneOf(attribute, {"href", "src", "action", "formaction", "poster", "cite", "data-src"});
            while (i < source.size() && source[i] != '"') {
                if (source.substr(i).starts_with("{}")) {
                    if (oneOf(attribute, {"style", "srcdoc", "srcset"})) return "a value in this attribute is not allowed";
                    // A value may only continue an address that already names this site.
                    const bool whole = address && i == start;
                    if (address && !whole && (source[start] != '/' || source[start + 1] == '/')) return "an address with values must start with /";
                    if (!place(!address ? Slot::attribute : whole ? Slot::link : Slot::part)) return many;
                    if (whole && (i == source.size() || source[i] != '"')) return "a whole address takes no more text";
                    continue;
                }
                if (source[i] == '{' || source[i] == '}' || source[i] == '<') return "a stray character in an attribute";
                ++i;
            }
            if (i == source.size()) return "an attribute value that never ends";
            ++i;
        }
        if (oneOf(tag, {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"})) continue;
        if (depth == stack.size()) return "nested too deeply";
        stack[depth++] = tag;
    }
    if (depth) return "a tag that is not closed";
    return found == Count ? nullptr : "fewer {} than values";
}

inline void escape(std::string& out, std::string_view text) {
    for (const char c : text) switch (c) {
    case '&': out += "&amp;"; break;
    case '<': out += "&lt;"; break;
    case '>': out += "&gt;"; break;
    case '"': out += "&quot;"; break;
    case '\'': out += "&#39;"; break;
    default: out += c;
    }
}

template<class T> void put(std::string& out, Slot slot, const T& value) {
    if constexpr (std::same_as<T, Html>) out += value.str();
    else if constexpr (std::same_as<T, Link>) escape(out, value.str());
    else if constexpr (std::same_as<T, Flag>) { if (value.on) out += value.name; }
    else if constexpr (std::is_arithmetic_v<T>) out += std::to_string(value);
    else if (slot == Slot::part) escape(out, portus::percent_encode_component(value));
    else escape(out, value);
}
}

template<class... Values> struct HtmlTemplate {
    template<std::size_t Size> consteval HtmlTemplate(const char (&text)[Size]) : source(text, Size - 1) {
        if (const char* wrong = markup::read(source, places)) throw wrong;
        std::size_t at = 0;
        if (!(markup::fits<Values>(places[at++].slot) && ...)) throw "a value of this type may not stand here";
    }
    std::string_view source;
    std::array<markup::Place, sizeof...(Values)> places{};
};

template<class... Values> Html html(HtmlTemplate<std::type_identity_t<Values>...> source, const Values&... values) {
    Html made;
    std::size_t from = 0, index = 0;
    const auto next = [&](const auto& value) {
        const auto [at, slot] = source.places[index++];
        made.text_ += source.source.substr(from, at - from);
        markup::put(made.text_, slot, value);
        from = at + 2;
    };
    (next(values), ...);
    made.text_ += source.source.substr(from);
    return made;
}
}
