// Domain: web-frontend
#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include "pm.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens::pm {
std::string wordFor(std::span<const Word> words, const Json& value) {
    const auto found = std::ranges::find(words, std::string_view(value.as_string()), &Word::first);
    return found == words.end() ? value.as_string() : std::string(found->second);
}

std::string priorityWord(const Json& task) {
    static constexpr std::array<Word, 4> priorities{{{"low", "低"}, {"medium", "中"}, {"high", "高"}, {"critical", "緊急"}}};
    return wordFor(priorities, task.at("priority"));
}

std::string shown(const Json& value) {
    std::string text;
    if (value.is_array()) {
        for (const auto& item : value.items()) text += (&item == &value.items().front() ? "" : ", ") + (item.is_string() ? item.as_string() : item.dump());
    } else if (!value.is_null()) {
        text = value.is_string() ? value.as_string() : value.dump();
    }
    return text.empty() ? "-" : text;
}

std::string hours(const Json& value) { return value.as_number() == 0 ? "-" : value.dump() + "h"; }

std::string syncedAt(const Json& iso) {
    if (iso.as_string().empty()) return "未同期";
    const auto at = portus::parse_iso8601_ms(iso.as_string());
    if (!at) return "—";
    const std::chrono::sys_seconds japan{std::chrono::seconds((*at + 9 * 60 * 60 * 1000) / 1000)};
    const auto day = std::chrono::floor<std::chrono::days>(japan);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{japan - day};
    return std::format("{}/{}/{} {}:{:02}:{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                       time.hours().count(), time.minutes().count(), time.seconds().count());
}

std::string oneDecimal(double value) {
    // Only a quarter lies exactly between two tenths. JavaScript rounds it up, std::format to the even digit.
    const double quarters = value * 4;
    const bool tie = std::trunc(quarters) == quarters && std::fmod(quarters, 2) != 0;
    return std::format("{:.1f}", tie ? value + 0.01 : value);
}

int percent(const Json& rate) { return static_cast<int>(std::floor(rate.as_number() * 100 + 0.5)); }

std::string projectAddress(std::string_view id) { return "/pm/" + portus::percent_encode_component(id); }
std::string projectApi(std::string_view id) { return "/api/pm/projects/" + portus::percent_encode_component(id); }

portus::Reply failed(const Screen& screen, const std::string& address, const Answer& answer) {
    return screen.show({"プロジェクト管理", "/pm", address, "pm.css",
        html(R"(<div class="pm-page"><div id="pm-message"><p class="pm-error" role="alert">エラー: {}</p></div></div>)", answer.error), answer.status});
}
}

namespace actio::screens {
void addPmScreens(Screens& screens) {
    pm::addDashboard(screens);
    pm::addProject(screens);
    pm::addTask(screens);
    pm::addAnalytics(screens);
}
}
