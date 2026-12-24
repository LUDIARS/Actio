// Domain: web-frontend
// /: today's and this month's group schedules, the open tasks by priority, and the way to every module.
#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include "help.hpp"
#include "menu.hpp"
#include "actio/numeric.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;
using std::chrono::year_month_day;

constexpr std::array<std::string_view, 7> day_names{"月", "火", "水", "木", "金", "土", "日"};

// 0 is Monday, as in group_schedules.day.
int weekday(const year_month_day& date) { return static_cast<int>(std::chrono::weekday(date).iso_encoding()) - 1; }

year_month_day today() {
    const auto text = japanInput(portus::now_ms());
    const auto number = [&](std::size_t at, std::size_t size) { return requireNumber<unsigned>(std::string_view(text).substr(at, size)); };
    return {std::chrono::year(static_cast<int>(number(0, 4))), std::chrono::month(number(5, 2)), std::chrono::day(number(8, 2))};
}

// "2026-12", or this month for anything else.
std::chrono::year_month chosenMonth(const std::string& text, const year_month_day& now) {
    const auto digit = [&](std::size_t at) { return text[at] >= '0' && text[at] <= '9'; };
    if (text.size() == 7 && text[4] == '-' && digit(0) && digit(1) && digit(2) && digit(3) && digit(5) && digit(6)) {
        const std::chrono::year_month month{std::chrono::year(requireNumber<int>(std::string_view(text).substr(0, 4))),
                                           std::chrono::month(requireNumber<unsigned>(std::string_view(text).substr(5)))};
        if (month.ok() && static_cast<int>(month.year()) >= 1000) return month;
    }
    return now.year() / now.month();
}

std::string monthAddress(const std::chrono::year_month& month, const year_month_day& now) {
    return month == now.year() / now.month() ? "/" : std::format("/?month={:04}-{:02}", static_cast<int>(month.year()), static_cast<unsigned>(month.month()));
}

struct Schedule { std::string title, group; int day = 0, period = 0; };

std::vector<Schedule> groupSchedules(const Screen& screen) {
    std::vector<Schedule> all;
    const auto mine = screen.get("/api/groups/my");
    for (const auto& group : mine.body.at("groups").items()) {
        const auto detail = screen.get("/api/groups/" + portus::percent_encode_component(group.at("id").as_string()));
        for (const auto& one : detail.body.at("group").at("schedules").items())
            all.push_back({one.at("title").as_string(), group.at("name").as_string(), static_cast<int>(one.at("day").as_number()),
                           static_cast<int>(one.at("period").as_number())});
    }
    std::ranges::stable_sort(all, {}, &Schedule::period);
    return all;
}

Html section(std::string_view id, std::string_view title, std::string_view text, const Principal& reader) {
    const bool manages = reader.role == "admin" || reader.role == "group_leader";
    return html(R"(<div class="home-section"><h2>{}</h2><span>{}</span>{}</div>)", title, text,
        manages ? html(R"(<a href="/admin/modules?category={}">モジュール管理 →</a>)", id) : Html());
}

Html todayCard(const std::vector<Schedule>& schedules, const year_month_day& now) {
    Html rows;
    for (const auto& one : schedules) {
        if (one.day != weekday(now)) continue;
        // The first period starts at 9:30 and each takes an hour.
        rows += html(R"(<div class="home-event"><span class="home-event-time">{}</span><span class="home-event-title">{}</span><span class="home-event-group">({})</span><span class="badge blue">グループ</span></div>)",
            std::format("{}:30–{}:30", 9 + one.period, 10 + one.period), one.title, one.group);
    }
    return html(R"(<div class="card home-today"><h3>今日の予定 ({}曜日)</h3>{}</div>)", day_names[weekday(now)],
        rows.empty() ? html(R"(<div class="empty-state"><p>今日の予定はありません</p></div>)") : html(R"(<div class="home-events">{}</div>)", rows));
}

Html calendar(const std::vector<Schedule>& schedules, const std::chrono::year_month& month, const year_month_day& now) {
    std::array<int, 7> counts{};
    for (const auto& one : schedules) if (one.day >= 0 && one.day < 7) ++counts[one.day];
    Html cells;
    for (const auto name : day_names) cells += html(R"(<div class="home-day-name">{}</div>)", name);
    const int before = weekday(month / 1), days = static_cast<int>(static_cast<unsigned>((month / std::chrono::last).day()));
    for (int cell = 0; cell < before + days || cell % 7; ++cell) {
        const int day = cell - before + 1;
        if (day < 1 || day > days) { cells += html(R"(<div class="home-day"></div>)"); continue; }
        const int count = counts[cell % 7];
        cells += html(R"(<div class="home-day{}"><div class="home-day-number">{}</div>{}</div>)",
            month / day == now ? " today" : "", day, count ? html(R"(<div class="home-day-count">G:{}</div>)", count) : Html());
    }
    const auto turn = [&](int step) { return Link(monthAddress(month + std::chrono::months(step), now)); };
    return html(R"(<div id="home-calendar" class="card"><div class="home-calendar-head"><h3>予定カレンダー</h3><div>
<a class="button" role="button" id="home-month-before" aria-label="前の月" href="{}" data-swap="home-calendar">←</a>
<span>{}年{}月</span>
<a class="button" role="button" id="home-month-after" aria-label="次の月" href="{}" data-swap="home-calendar">→</a></div></div>
<div class="home-month">{}</div>
<div class="home-legend"><span></span>グループ予定</div></div>)", turn(-1), static_cast<int>(month.year()), static_cast<unsigned>(month.month()), turn(1), cells);
}

std::string_view priorityLabel(std::string_view priority) {
    return priority == "low" ? "低" : priority == "medium" ? "中" : priority == "high" ? "高" : priority == "critical" ? "最優先" : "";
}

Html openTasks(const Screen& screen) {
    const auto answer = screen.get(withQuery("/api/tasks?scope=all&kind=task&status=open,in_progress,blocked,todo,doing&sort=priority&limit=10",
        "cursor", screen.field("cursor")));
    Html rows, body;
    for (const auto& task : answer.body.at("tasks").items())
        rows += html(R"(<li id="task-{}"><strong>{}</strong> {}</li>)", task.at("id").as_string(), priorityLabel(task.at("priority").as_string()),
            task.at("title").as_string());
    if (!answer.error.empty())
        body = html(R"(<p role="alert">{} <a class="button" role="button" href="/" data-swap="home-tasks" data-keep-url>再読み込み</a></p>)", answer.error);
    else if (rows.empty()) body = html(R"(<p>未完了のタスクはありません。</p>)");
    else body = html(R"(<ol id="home-task-list">{}</ol>)", rows);
    const auto& cursor = answer.body.at("nextCursor").as_string();
    return html(R"(<section id="home-tasks" class="card" data-live="tasks.changed"><h3>未完了のタスク（優先度順）</h3>{}<div id="home-tasks-more">{}</div><a href="/tasks">タスク管理</a></section>)",
        body, cursor.empty() ? Html() : html(R"(<a class="button" role="button" href="/?cursor={}" data-append="home-task-list" data-swap="home-tasks-more" data-keep-url>続きを表示</a>)", cursor));
}

portus::Reply showDashboard(Screen& screen) {
    const auto& reader = screen.call.principal;
    const auto now = today();
    const auto month = chosenMonth(screen.field("month"), now);
    std::vector<Schedule> schedules;
    if (screen.wants("home-calendar")) schedules = groupSchedules(screen);
    Html tasks, projects;
    if (screen.wants("home-tasks") || screen.wants("home-tasks-more")) tasks = openTasks(screen);
    if (screen.wants("home-projects"))
        projects = html(R"(<div id="home-projects" class="card home-count"><div>PM プロジェクト</div><strong>{}</strong></div>)",
            screen.get("/api/pm/projects").body.at("projects").items().size());
    const auto body = html(R"(<div class="page-header home-title"><h1>ダッシュボード</h1>{}</div>
{}{}{}<div class="menu-cards">{}</div>
{}{}<div class="home-counts">{}</div><div class="menu-cards">{}</div>
{}<div class="menu-cards">{}</div>)",
        helpButton(reader, "/"),
        section("event", "予定", "時間拘束のある予定", reader), todayCard(schedules, now), calendar(schedules, month, now), menuCards(reader, "event"),
        section("task", "タスク", "解決すべきタスク", reader), tasks, projects, menuCards(reader, "task"),
        section("other", "その他機能", "連携・管理機能", reader), menuCards(reader, "other"));
    return screen.show({"ダッシュボード", "/", monthAddress(month, now), "home.css", body});
}

// Only a browser opening the page, or ui.js reading a part of it. Everything else keeps the service information.
bool wantsPage(const portus::RequestContext& request) {
    return request.method == "GET" && request.path == "/"
        && (portus::to_lower(request.headers.get("accept")).contains("text/html") || request.headers.find("x-actio-parts"));
}
}

void addDashboardScreen(Area& area, Screens& screens) {
    screens.get("/", showDashboard);
    // The platform area owns the row GET /, so the screen answers in front of its handler instead of taking its place.
    auto page = std::move(area.routes.back().handler);
    area.routes.pop_back();
    area.configure([page = std::move(page)](portus::HttpServerOptions& options) {
        for (auto& route : options.routes) {
            if (route.method != "GET" || route.path != "/") continue;
            route.handler = [page, information = std::move(route.handler)](portus::RequestContext& request) {
                return wantsPage(request) ? page(request) : information(request);
            };
        }
    });
}
}
