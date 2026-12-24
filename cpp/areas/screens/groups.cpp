// Domain: web-frontend
// /groups: the reader's groups, and one group's timetable, dated events and members.
#include <algorithm>
#include <array>
#include <format>
#include "help.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;

struct Kind { std::string_view value, label, badge, css; };
constexpr std::array<Kind, 4> event_kinds{{{"event", "行事", "行事", "blue"}, {"holiday", "休日", "休日", "red"},
    {"examination_period", "審査会期間", "審査会", "orange"}, {"custom", "その他", "他", "blue"}}};
constexpr std::array<Kind, 2> schedule_kinds{{{"recurring", "毎週繰り返し", "毎週", "blue"}, {"oneshot", "特定日のみ", "単発", "orange"}}};
constexpr std::array<Kind, 3> member_roles{{{"owner", "オーナー", "オーナー", "blue"}, {"leader", "リーダー", "リーダー", "orange"},
    {"member", "一般", "一般", "green"}}};
constexpr std::array<std::string_view, 7> days{"月", "火", "水", "木", "金", "土", "日"};
constexpr int periods = 11;

// What a change of a group calls the parts it touches. The server announces these names over the WebSocket.
constexpr std::string_view group_news = "groups.changed group.member_joined group.member_left group.member_invited "
    "group.event_created group.event_updated group.event_deleted group.schedule_created";

template<std::size_t Size>
const Kind* kindOf(const std::array<Kind, Size>& kinds, std::string_view value) {
    const auto found = std::ranges::find(kinds, value, &Kind::value);
    return found == kinds.end() ? nullptr : &*found;
}

template<std::size_t Size>
Html options(const std::array<Kind, Size>& kinds, std::string_view chosen) {
    Html all;
    for (const auto& kind : kinds) all += html(R"(<option value="{}" {}>{}</option>)", kind.value, selected(kind.value == chosen), kind.label);
    return all;
}

// Lessons last an hour and start at 9:30.
std::string periodLabel(int period) { return std::format("{}限 ({}:30–{}:30)", period + 1, period + 9, period + 10); }

std::string addressOf(std::string_view group) { return withQuery("/groups", "group", group); }

struct View {
    std::string group;
    // The open panels. A form keeps what was typed when the change was refused.
    std::optional<Json> schedule, event;
    bool invites = false;
    std::string search, join, error;
    int status = 200;
};

struct Reader {
    std::string id;
    // The API decides again for every change; this only leaves out buttons that it would refuse.
    bool manages = false;
};

Html opener(std::string_view group, std::string_view panel, bool isOpen, std::string_view label, std::string_view swap) {
    const auto to = isOpen ? addressOf(group) : withQuery(addressOf(group), "open", panel);
    return html(R"(<a class="button small primary" role="button" href="{}" data-swap="{}" data-keep-url>{}</a>)", Link(to), swap, label);
}

Html choice(const Json& groups, std::string_view chosen) {
    Html all;
    for (const auto& group : groups.items()) {
        const auto& id = group.at("id").as_string();
        const auto& role = group.at("role").as_string();
        const auto* known = kindOf(member_roles, role);
        all += html(R"(<option value="{}" {}>{} ({}人 / {})</option>)", id, selected(id == chosen), group.at("name").as_string(),
            static_cast<int>(group.at("memberCount").as_number()), known ? known->label : std::string_view(role));
    }
    return html(R"(<form id="groups-choice" data-live="{}" action="/groups" data-swap="groups-message groups-choice group-detail">
<select id="groups-select" name="group" aria-label="グループ" data-auto><option value="">グループを選択...</option>{}</select><noscript><button>表示</button></noscript></form>)",
        group_news, all);
}

Html scheduleForm(std::string_view group, const std::optional<Json>& input) {
    Html panel;
    if (input) {
        const auto text = [&](std::string_view name) -> const std::string& { return input->at(name).as_string(); };
        const auto number = [&](std::string_view name) { return static_cast<int>(input->at(name).as_number()); };
        Html dayOptions, periodOptions;
        for (int day = 0; day < 7; ++day) dayOptions += html(R"(<option value="{}" {}>{}</option>)", day, selected(day == number("day")), days[day]);
        for (int period = 0; period < periods; ++period)
            periodOptions += html(R"(<option value="{}" {}>{}</option>)", period, selected(period == number("period")), periodLabel(period));
        panel = html(R"(<form class="group-panel" method="post" action="/groups/{}/schedules" data-draft data-swap="groups-message group-schedule-form group-schedules">
<label class="form-group"><span>タイトル</span><input type="text" name="title" placeholder="例: 定例ミーティング" value="{}" required></label>
<div class="group-fields">
<label class="form-group"><span>種別</span><select name="scheduleType">{}</select></label>
<label class="form-group"><span>曜日</span><select name="day">{}</select></label>
<label class="form-group"><span>時限</span><select name="period">{}</select></label></div>
<label class="form-group only-oneshot"><span>日付</span><input type="date" name="date" value="{}"></label>
<button class="primary">追加</button></form>)", group, text("title"), options(schedule_kinds, text("scheduleType")), dayOptions, periodOptions, text("date"));
    }
    return html(R"(<div id="group-schedule-form"><div class="group-line"><h3>グループの予定</h3>{}</div>{}</div>)",
        opener(group, "schedule", input.has_value(), input ? "キャンセル" : "予定を追加", "group-schedule-form"), panel);
}

Html scheduleList(const Json& schedules) {
    Html rows;
    for (const auto& schedule : schedules.items()) {
        const auto* kind = kindOf(schedule_kinds, schedule.at("scheduleType").as_string());
        const auto day = static_cast<std::size_t>(schedule.at("day").as_number());
        const auto& date = schedule.at("date").as_string();
        rows += html(R"(<div class="group-row"><span class="group-name">{}</span><span class="badge {}">{}</span><span class="group-when">{} {}</span>{}</div>)",
            schedule.at("title").as_string(), kind ? kind->css : "orange", kind ? kind->badge : "単発",
            day < days.size() ? days[day] : std::string_view(), periodLabel(static_cast<int>(schedule.at("period").as_number())),
            date.empty() ? Html() : html(R"(<span class="group-date">{}</span>)", date));
    }
    if (rows.empty()) rows = html(R"(<div class="empty-state"><p>グループの予定はまだありません</p></div>)");
    return html(R"(<div id="group-schedules" class="group-rows" data-live="{}">{}</div>)", group_news, rows);
}

Html eventForm(std::string_view group, const std::optional<Json>& input) {
    Html panel;
    if (input) {
        const auto text = [&](std::string_view name) -> const std::string& { return input->at(name).as_string(); };
        panel = html(R"html(<form class="group-panel" method="post" action="/groups/{}/events" data-draft data-swap="groups-message group-event-form group-events">
<label class="form-group"><span>タイトル</span><input type="text" name="title" placeholder="例: 前期審査会, 創立記念日" value="{}" required></label>
<div class="group-fields">
<label class="form-group"><span>種別</span><select name="eventType">{}</select></label>
<label class="form-group"><span>開始日</span><input type="date" name="date" value="{}" required></label>
<label class="form-group"><span>終了日 (期間の場合)</span><input type="date" name="endDate" value="{}"></label></div>
<label class="form-group"><span>説明 (任意)</span><input type="text" name="description" placeholder="補足情報" value="{}"></label>
<button class="primary">追加</button></form>)html", group, text("title"), options(event_kinds, text("eventType")), text("date"), text("endDate"), text("description"));
    }
    return html(R"(<div id="group-event-form"><div class="group-line"><h3>個別予定 (学校行事・休日等)</h3>{}</div>{}</div>)",
        opener(group, "event", input.has_value(), input ? "キャンセル" : "予定を追加", "group-event-form"), panel);
}

Html eventList(std::string_view group, const Json& events) {
    Html rows;
    for (const auto& event : events.items()) {
        const auto* kind = kindOf(event_kinds, event.at("eventType").as_string());
        const auto& date = event.at("date").as_string();
        const auto& end = event.at("endDate").as_string();
        rows += html(R"(<div class="group-row"><span class="group-name">{}</span><span class="badge {}">{}</span><span class="group-when">{}</span>
<form method="post" action="/groups/{}/events/{}/delete" data-confirm="この予定を削除しますか？" data-swap="groups-message group-events"><button class="danger">削除</button></form></div>)",
            event.at("title").as_string(), kind ? kind->css : "blue", kind ? kind->badge : "他",
            end.empty() || end == date ? date : date + " ~ " + end, group, event.at("id").as_string());
    }
    if (rows.empty()) rows = html(R"(<div class="empty-state"><p>個別予定はまだありません</p></div>)");
    return html(R"(<div id="group-events" class="group-rows" data-live="{}">{}</div>)", group_news, rows);
}

Html memberList(std::string_view group, const Json& members, const Reader& reader) {
    Html rows;
    for (const auto& member : members.items()) {
        const auto& id = member.at("userId").as_string();
        const auto& role = member.at("role").as_string();
        const auto* known = kindOf(member_roles, role);
        Html change;
        if (reader.manages && role != "owner" && id != reader.id)
            change = html(R"(<form method="post" action="/groups/{}/members/{}/role" data-swap="groups-message group-members"><select id="role-{}" name="role" aria-label="{}のロール" data-auto>
<option value="leader" {}>リーダー</option><option value="member" {}>一般</option></select><noscript><button>変更</button></noscript></form>)",
                group, id, id, member.at("name").as_string(), selected(role == "leader"), selected(role == "member"));
        rows += html(R"(<div class="group-row member"><span class="group-name">{}<small>{}</small></span><span class="badge {}">{}</span>{}</div>)",
            member.at("name").as_string(), member.at("email").as_string(), known ? known->css : "green", known ? known->label : std::string_view(role), change);
    }
    return html(R"(<div id="group-members" class="group-rows" data-live="{}">{}</div>)", group_news, rows);
}

// The API may send no more than an ID, because names and addresses belong to Cernere.
Html invitees(const Json& users, const Json& members, const std::string& search) {
    const auto wanted = portus::to_lower(portus::trim(search));
    Html rows;
    for (const auto& user : users.items()) {
        const auto& id = user.at("id").as_string();
        const auto& name = user.at("name").as_string();
        const auto& email = user.at("email").as_string();
        if (std::ranges::any_of(members.items(), [&](const Json& member) { return member.at("userId") == user.at("id"); })) continue;
        if (!wanted.empty() && std::ranges::none_of(std::array{&name, &email, &id}, [&](const auto* text) { return portus::to_lower(*text).contains(wanted); })) continue;
        rows += html(R"(<div class="group-row"><span class="group-name">{}{}</span><button class="primary" name="user" value="{}">招待</button></div>)",
            name.empty() ? email.empty() ? id : email : name, name.empty() || email.empty() ? Html() : html(R"(<small>{}</small>)", email), id);
    }
    if (rows.empty()) rows = html(R"(<p class="note">招待可能なユーザが見つかりません</p>)");
    return html(R"(<div id="group-invitees" class="group-rows">{}</div>)", rows);
}

Html membersCard(const View& view, const Json& group, const Json& users, const Reader& reader) {
    const auto& members = group.at("members");
    Html button, panel;
    if (reader.manages) button = opener(view.group, "invite", view.invites, view.invites ? "閉じる" : "メンバーを招待", "group-invite-button group-invite");
    // Enter in the search box presses the first button, which names nobody and so only searches.
    if (reader.manages && view.invites)
        panel = html(R"(<form class="group-panel" method="post" action="/groups/{}/invite" data-swap="groups-message group-invitees group-count group-members">
<div class="group-search"><input type="search" id="group-search" name="q" aria-label="招待する人を検索" placeholder="名前・メール・ID で検索..." value="{}" autocomplete="off" data-typing><button name="user" value="">検索</button></div>{}</form>)",
            view.group, view.search, invitees(users, members, view.search));
    return html(R"(<div class="card"><div class="group-line"><h3 id="group-count" data-live="{}">メンバー ({}人)</h3><div id="group-invite-button">{}</div></div><div id="group-invite">{}</div>{}</div>)",
        group_news, members.items().size(), button, panel, memberList(view.group, members, reader));
}

Html detail(const View& view, const Json& group, const Json& users, const Reader& reader) {
    const auto& description = group.at("description").as_string();
    return html(R"(<div id="group-detail" class="group-cards">
<div class="card group-about"><div><h2>{}</h2>{}<div class="group-id">ID: {}</div></div>
<form method="post" action="/groups/{}/leave" data-confirm="このグループから脱退しますか？" data-swap="groups-message groups-choice group-detail"><button class="danger">脱退</button></form></div>
<div class="card">{}{}</div>
<div class="card">{}{}</div>
{}</div>)", group.at("name").as_string(), description.empty() ? Html() : html(R"(<p>{}</p>)", description), view.group, view.group,
        scheduleForm(view.group, view.schedule), scheduleList(group.at("schedules")),
        eventForm(view.group, view.event), eventList(view.group, group.at("events")), membersCard(view, group, users, reader));
}

portus::Reply render(const Screen& screen, View view) {
    const auto refuse = [&](const Answer& answer) {
        if (view.error.empty() && !answer.error.empty()) { view.error = answer.error; view.status = answer.status; }
    };
    Json groups = Json::array(), group, users;
    const bool showsNone = screen.wants("group-detail") || screen.wants("groups-none");
    if (screen.wants("groups-choice") || showsNone) {
        auto answer = screen.get("/api/groups/my");
        refuse(answer);
        groups = answer.body.at("groups");
    }
    if (!view.group.empty()) {
        auto answer = screen.get("/api/groups/" + portus::percent_encode_component(view.group));
        refuse(answer);
        group = answer.body.at("group");
    }
    Html body;
    if (group.is_object()) {
        const auto& reader = screen.call.principal;
        const auto& members = group.at("members").items();
        const auto me = std::ranges::find_if(members, [&](const Json& member) { return member.at("userId") == Json(reader.id); });
        const auto& role = me == members.end() ? Json() : me->at("role");
        const bool manages = reader.role == "admin" || role == Json("owner") || role == Json("leader");
        if (manages && view.invites) {
            auto answer = screen.get("/api/groups/users/search");
            refuse(answer);
            users = answer.body.at("users");
        }
        body = detail(view, group, users, {reader.id, manages});
    } else {
        body = html(R"(<div id="group-detail"><div id="groups-none" class="empty-state"><p>{}</p></div></div>)", groups.items().empty()
            ? "グループに未参加です。グループIDで参加するか、管理者にグループ作成を依頼してください。" : "上のプルダウンからグループを選択してください");
    }
    const auto message = view.error.empty() ? Html() : html(R"(<div class="message error sticky-message" role="alert">{}</div>)", view.error);
    return screen.show({"グループ", "/groups", addressOf(group.is_object() ? view.group : ""), "groups.css", html(R"(<div class="groups-page">
<div class="page-header"><div class="page-title"><h1>グループ</h1>{}</div><p>グループごとの予定を管理できます</p></div>
<div id="groups-message">{}</div>
<div class="card groups-picker">{}
<form id="groups-join" method="post" action="/groups/join" data-swap="groups-message groups-choice groups-join groups-none"><input type="hidden" name="return">
<input type="text" name="id" aria-label="参加するグループの ID" placeholder="IDで参加" value="{}"><button>参加</button></form></div>
{}</div>)", helpButton(screen.call.principal, "/groups"), message, choice(groups, view.group), view.join, body), view.status});
}

Json newSchedule() {
    return Json::object({{"title", ""}, {"day", 0}, {"period", 0}, {"duration", 1}, {"scheduleType", "recurring"}, {"date", ""}});
}

portus::Reply index(Screen& screen) {
    View view{.group = screen.field("group")};
    const auto panel = screen.field("open");
    if (panel == "schedule") view.schedule = newSchedule();
    if (panel == "event") view.event = Json::object({{"eventType", "event"}});
    view.invites = panel == "invite";
    view.search = screen.field("q");
    return render(screen, std::move(view));
}

std::string groupPath(const Screen& screen) { return "/api/groups/" + portus::percent_encode_component(screen.call.param("id")); }

// Shows the group again, or everything as it was with the refusal above it.
portus::Reply finish(const Screen& screen, const Answer& answer, View view) {
    if (answer.error.empty()) return Screen::go(addressOf(view.group));
    view.error = answer.error;
    view.status = answer.status;
    return render(screen, std::move(view));
}

portus::Reply join(Screen& screen) {
    const auto typed = screen.field("id"), back = screen.returnTo("/groups");
    const std::string id(portus::ecma_trim(typed));
    if (id.empty()) return Screen::go(back);
    const auto answer = screen.send("POST", "/api/groups/" + portus::percent_encode_component(id) + "/join", Json::object());
    if (answer.error.empty()) return Screen::go(back);
    const auto query = back.find('?');
    const auto shown = query == std::string::npos ? Json::object() : portus::parse_query_string(back.substr(query + 1));
    return finish(screen, answer, {.group = shown.at("group").as_string(), .join = typed});
}

int chosenNumber(const Screen& screen, std::string_view name) {
    // The API checks the range. A value that is no number becomes one that it refuses.
    const auto number = portus::js_number(screen.field(name)).value_or(-1);
    return number >= 0 && number < 100 ? static_cast<int>(number) : -1;
}

portus::Reply addSchedule(Screen& screen) {
    auto input = newSchedule();
    const bool once = screen.field("scheduleType") == "oneshot";
    input.set("title", screen.field("title"));
    input.set("day", chosenNumber(screen, "day"));
    input.set("period", chosenNumber(screen, "period"));
    input.set("scheduleType", once ? "oneshot" : "recurring");
    input.set("date", once ? screen.field("date") : std::string());
    const auto answer = once && input.at("date").as_string().empty() ? Answer{{}, "日付を入力してください", 400}
                                                                      : screen.send("POST", groupPath(screen) + "/schedules", input);
    return finish(screen, answer, {.group = screen.call.param("id"), .schedule = std::move(input)});
}

portus::Reply addEvent(Screen& screen) {
    auto input = Json::object();
    for (const char* name : {"title", "date", "endDate", "eventType", "description"})
        if (auto typed = screen.field(name); !typed.empty()) input.set(name, std::move(typed));
    const auto answer = screen.send("POST", groupPath(screen) + "/events", input);
    return finish(screen, answer, {.group = screen.call.param("id"), .event = std::move(input)});
}

portus::Reply invite(Screen& screen) {
    View view{.group = screen.call.param("id"), .invites = true, .search = screen.field("q")};
    const auto target = screen.field("user");
    if (target.empty()) return render(screen, std::move(view));
    const auto answer = screen.send("POST", groupPath(screen) + "/invite", Json::object({{"userId", target}}));
    // The panel stays open, because several people are often invited in a row.
    if (answer.error.empty()) return Screen::go(withQuery(withQuery(addressOf(view.group), "open", "invite"), "q", view.search));
    return finish(screen, answer, std::move(view));
}
}

void addGroupScreens(Screens& screens) {
    screens.get("/groups", index);
    screens.post("/groups/join", join);
    screens.post("/groups/{id}/schedules", addSchedule);
    screens.post("/groups/{id}/events", addEvent);
    screens.post("/groups/{id}/invite", invite);
    screens.post("/groups/{id}/events/{eventId}/delete", [](Screen& screen) {
        return finish(screen, screen.send("DELETE", groupPath(screen) + "/events/" + portus::percent_encode_component(screen.call.param("eventId")), Json::object()),
                      {.group = screen.call.param("id")});
    });
    screens.post("/groups/{id}/members/{memberId}/role", [](Screen& screen) {
        return finish(screen, screen.send("PUT", groupPath(screen) + "/members/" + portus::percent_encode_component(screen.call.param("memberId")) + "/role",
                      Json::object({{"role", screen.field("role")}})), {.group = screen.call.param("id")});
    });
    screens.post("/groups/{id}/leave", [](Screen& screen) {
        const auto answer = screen.send("POST", groupPath(screen) + "/leave", Json::object());
        return answer.error.empty() ? Screen::go("/groups") : finish(screen, answer, {.group = screen.call.param("id")});
    });
}
}
