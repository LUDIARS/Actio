// Domain: task-modules
// Deadlines read as Node reads them: the expected times below are what Date.parse answers for the same text and zone.
#include <cstdlib>
#include "js_date.hpp"
#include "support.hpp"
#include "task_write_input.hpp"
#include "write_input.hpp"

namespace {
using namespace team_test;

void checkDateTexts() {
    struct Case { const char* zone; const char* text; const char* expected; };
    constexpr Case cases[] = {
        // A date alone is UTC; a time without an offset is local.
        {"Asia/Tokyo", "2026-12-31", "2026-12-31T00:00:00.000Z"},
        {"Asia/Tokyo", "2026-12", "2026-12-01T00:00:00.000Z"},
        {"Asia/Tokyo", "2026-12-31T18:00", "2026-12-31T09:00:00.000Z"},
        {"UTC", "2026-12-31T18:00", "2026-12-31T18:00:00.000Z"},
        {"Asia/Tokyo", "2026-12-31 9:00", "2026-12-31T00:00:00.000Z"},
        {"Asia/Tokyo", "2026-1-5", "2026-01-04T15:00:00.000Z"},
        {"Asia/Tokyo", "2026/12/31", "2026-12-30T15:00:00.000Z"},
        // An offset wins over the zone.
        {"Asia/Tokyo", "2026-12-31T18:00Z", "2026-12-31T18:00:00.000Z"},
        {"UTC", "2026-12-31T18:00:05.1239+09:00", "2026-12-31T09:00:05.123Z"},
        {"UTC", "2026-12-31 18:00 -0530", "2026-12-31T23:30:00.000Z"},
        // Days past the end of the month carry over, and 24:00 is the next day.
        {"UTC", "2026-02-30", "2026-03-02T00:00:00.000Z"},
        {"UTC", "2026-12-31T24:00Z", "2027-01-01T00:00:00.000Z"},
        // Clock changes: a skipped time, then a repeated one.
        {"America/New_York", "2026-03-08T02:30", "2026-03-08T07:30:00.000Z"},
        {"America/New_York", "2026-11-01T01:30", "2026-11-01T05:30:00.000Z"},
        {"UTC", "1969-12-31T23:59:59.500Z", "1969-12-31T23:59:59.500Z"},
        {"UTC", "", nullptr}, {"UTC", "2026-13-01", nullptr}, {"UTC", "2026-12-32", nullptr}, {"UTC", "2026-12-31T", nullptr},
        {"UTC", "2026-12-31T9:00", nullptr}, {"UTC", "2026-12-31T24:01Z", nullptr}, {"UTC", "2026-12-31T18:60Z", nullptr},
        {"UTC", "2026-12-31T18:00+24:00", nullptr}, {"UTC", "2026-12-31T18:00Zx", nullptr}, {"UTC", "tomorrow", nullptr},
        {"UTC", "2026-12-31T18:00:00.Z", nullptr}, {"UTC", "infinity", nullptr},
    };
    for (const auto& [zone, text, expected] : cases) {
        const auto at = actio::parseJsDate(text, std::chrono::locate_zone(zone));
        if (at ? expected && actio::jsIsoString(*at) == expected : !expected) continue;
        std::fprintf(stderr, "%s in %s: %s\n", text, zone, at ? actio::jsIsoString(*at).c_str() : "rejected");
        throw std::runtime_error("date text differs from Node");
    }
    require(actio::jsDate(Json(1.9)) == 1 && actio::jsDate(Json(-1500)) == -1500 && !actio::jsDate(Json(8.65e15))
        && !actio::jsDate(Json(true)) && !actio::jsDate(Json()), "date value differs from Node");
}

void checkTaskDeadlines() {
    const auto accepts = [](const Json& value, const Json& expected) { return actio::taskDeadline(value) == expected; };
    require(accepts(Json(), Json()) && accepts(Json(1798675200), Json("2026-12-31T00:00:00.000Z"))
        && accepts(Json(0), Json("1970-01-01T00:00:00.000Z")) && accepts(Json(-62135596800), Json("0001-01-01T00:00:00.000Z"))
        && accepts(Json(253402300799), Json("9999-12-31T23:59:59.000Z"))
        // Kept to the second, rounding towards the past.
        && accepts(Json("2026-12-31T18:00:05.999Z"), Json("2026-12-31T18:00:05.000Z"))
        && accepts(Json("1969-12-31T23:59:59.500Z"), Json("1969-12-31T23:59:59.000Z"))
        // The process zone is Asia/Tokyo, set in main.
        && accepts(Json("2026-12-31"), Json("2026-12-31T00:00:00.000Z"))
        && accepts(Json("2026-12-31T18:00"), Json("2026-12-31T09:00:00.000Z")), "deadline differs from Node");
    for (const auto& value : {Json(1798675200000), Json(1798675200.5), Json(-62135596801), Json(true), Json::array(), Json(""),
             Json("1798675200"), Json(" 2026 "), Json("0000-12-31"), Json("tomorrow"), Json(std::string("2026-12-31\0", 11))}) {
        bool refused = false;
        try {
            actio::taskDeadline(value);
        } catch (const actio::WriteError& error) {
            refused = error.status == 400 && std::string(error.what()) == "Invalid deadline";
        }
        require(refused, "an invalid deadline was accepted");
    }
}

void checkFields() {
    const auto created = [](Json input) {
        input.set("title", "題");
        return actio::taskChanges(input, Json()).at("deadline");
    };
    const auto current = Json::object({{"executorType", "human"}});
    require(created(Json::object({{"deadline", Json()}, {"due_at", 0}})) == Json("1970-01-01T00:00:00.000Z")
        && created(Json::object({{"deadline", Json()}})).is_null(), "alias on create differs");
    const auto cleared = actio::taskChanges(Json::object({{"deadline", Json()}, {"due_at", 0}}), current);
    require(cleared.find("deadline") && cleared.at("deadline").is_null()
        && !actio::taskChanges(Json::object(), current).find("deadline"), "null on update differs");
}
}

int main() {
#ifdef _WIN32
    _putenv_s("TZ", "Asia/Tokyo");
#else
    setenv("TZ", "Asia/Tokyo", 1);
#endif
    return run({checkDateTexts, checkTaskDeadlines, checkFields});
}
