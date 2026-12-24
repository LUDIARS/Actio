// Domain: sprint-human-gates
#include "sprint_impact.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <optional>

namespace actio {
namespace {
using portus::Json;
using namespace std::chrono;

int parseDatePart(std::string_view text) {
    int value = -1;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() ? value : -1;
}

std::optional<sys_days> dayFromIso(std::string_view text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') return {};
    const auto y = parseDatePart(text.substr(0, 4));
    const auto m = parseDatePart(text.substr(5, 2));
    const auto d = parseDatePart(text.substr(8, 2));
    if (y < 0 || m < 1 || d < 1) return {};
    const auto date = year{y} / static_cast<unsigned>(m) / static_cast<unsigned>(d);
    if (date.ok()) return sys_days(date);
    return {};
}

std::string zeroPad(int value, std::size_t width) {
    auto text = std::to_string(value);
    if (text.size() < width) text.insert(0, width - text.size(), '0');
    return text;
}

std::string nodeIsoDay(sys_days day) {
    // Work within chrono::year's range, even for dates with JS's extended year form.
    constexpr days cycle{146097};
    const auto cycles = day.time_since_epoch().count() / cycle.count();
    const year_month_day date{day - cycles * cycle};
    const auto y = static_cast<int>(date.year()) + static_cast<int>(cycles) * 400;
    const auto yearText = y >= 0 && y <= 9999 ? zeroPad(y, 4)
        : (y < 0 ? "-" : "+") + zeroPad(std::abs(y), 6);
    return (yearText + '-' + zeroPad(static_cast<int>(static_cast<unsigned>(date.month())), 2)
        + '-' + zeroPad(static_cast<int>(static_cast<unsigned>(date.day())), 2)).substr(0, 10);
}

std::string projectedEnd(const Json& sprint, double estimate, int unknown) {
    const auto capacity = sprint.at("capacityMinutes").as_number();
    if (capacity == 0 || unknown != 0) return {};
    const auto start = dayFromIso(sprint.at("startsOn").as_string());
    if (!start) return {};
    const auto length = std::ceil(estimate / capacity * sprint.at("cadenceDays").as_number());
    const auto end = static_cast<double>(start->time_since_epoch().count()) + std::max(1.0, length) - 1;
    if (!std::isfinite(end) || end < -100'000'000 || end > 100'000'000) return {};
    return nodeIsoDay(sys_days{days{static_cast<days::rep>(end)}});
}

bool overdue(const Json& deadline, std::string_view end) {
    const auto epoch = deadline.as_number();
    if (!deadline.is_number() || epoch < -62'135'596'800.0 || epoch > 253'402'300'799.0
        || std::trunc(epoch) != epoch) return false;
    return nodeIsoDay(floor<days>(sys_seconds{seconds{static_cast<seconds::rep>(epoch)}})) < end;
}
}

Json planningSprintImpact(const Json& sprint, const Json& tasks) {
    double estimated = 0;
    int unknown = 0;
    std::vector<const Json*> pending;
    for (const auto& task : tasks.items()) {
        if (task.at("sprintId") != sprint.at("id") || task.at("status") == "done" || task.at("status") == "cancelled")
            continue;
        pending.push_back(&task);
        estimated += task.at("estimatedMinutes").as_number();
        if (task.at("estimatedMinutes").is_null()) ++unknown;
    }
    const auto projected = projectedEnd(sprint, estimated, unknown);
    const auto& endsOn = sprint.at("endsOn").as_string();
    const auto state = projected.empty() ? "unknown" : projected > sprint.at("bufferEndsOn").as_string()
        ? "reschedule" : projected > endsOn ? "buffer" : "within";
    auto late = Json::array();
    for (const auto* task : pending) {
        if (overdue(task->at("deadline"), projected.empty() ? endsOn : projected)) late.push_back(task->at("id"));
    }
    return Json::object({{"estimatedMinutes", estimated}, {"unknownEstimates", unknown},
        {"projectedEndsOn", projected.empty() ? Json() : Json(projected)}, {"state", state},
        {"overdueTaskIds", std::move(late)}});
}
}
