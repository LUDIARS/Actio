// Domain: web-frontend
#include "parts.hpp"
#include <algorithm>

namespace actio::screens {
std::string_view labelOf(std::span<const Choice> choices, std::string_view value) {
    const auto found = std::ranges::find(choices, value, &Choice::first);
    return found == choices.end() ? std::string_view() : found->second;
}

Html options(std::span<const Choice> choices, std::string_view chosen) {
    Html all;
    for (const auto& [value, label] : choices) all += html(R"(<option value="{}" {}>{}</option>)", value, selected(value == chosen), label);
    return all;
}

Html labelled(std::string_view name, const Html& control) { return html(R"(<label><span>{}</span>{}</label>)", name, control); }

Html message(std::string_view id, std::string_view text, bool failed) {
    if (text.empty()) return html(R"(<div id="{}"></div>)", id);
    return failed ? html(R"(<div id="{}"><div class="message error" role="alert">Error: {}</div></div>)", id, text)
                  : html(R"(<div id="{}"><div class="message" role="status">{}</div></div>)", id, text);
}
}
