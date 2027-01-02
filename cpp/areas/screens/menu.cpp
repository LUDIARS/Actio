#include "menu.hpp"
#include <algorithm>
#include <array>
#include "portus/http_cookie.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
constexpr const char* hidden_cookie = "actio_hidden";

std::vector<std::string> words(const HttpCall& call, const char* cookie) {
    return portus::split(portus::get_cookie(call.request.headers, cookie).value_or(""), ' ');
}
}

namespace menu {
const std::vector<Category>& categories() {
    static const std::vector<Category> all{
        {"event", "予定", {{"group", "グループ", {{"/groups", "グループ管理", true}}}}},
        {"task", "タスク", {
            {"tasks", "タスク", {{"/tasks", "タスク", true}, {"/ui/tasks", "タスク (宣言的UI)", true}, {"/tasks/planning", "バックログ・スプリント", true}}},
            {"m2-pm", "M2 PM", {{"/pm", "ダッシュボード", true}}},
            {"m5-notification", "M5 通知", {{"/notifications", "通知管理", true}}}}},
        {"other", "その他機能", {{"admin", "管理", {
            {"/admin/users", "ユーザー管理"}, {"/admin/modules", "モジュール管理"}, {"/admin/settings", "設定", false, true},
            {"/admin/activity-logs", "操作ログ", false, true}, {"/admin/db", "DB Viewer", false, true},
            {"/admin/secrets", "シークレット", false, true}}}}}};
    return all;
}

std::vector<std::string> hidden(const HttpCall& call) {
    auto paths = words(call, hidden_cookie);
    std::erase(paths, "");
    return paths;
}

void keep(portus::Reply& reply, const std::vector<std::string>& hidden) {
    std::string value;
    for (const auto& path : hidden) value += (value.empty() ? "" : " ") + path;
    reply.headers.emplace_back("Set-Cookie", portus::set_cookie_header(hidden_cookie, value,
        {.max_age = 31'536'000, .same_site = portus::CookieSameSite::lax}));
}
}

namespace {
using menu::Item, menu::Group, menu::Category, menu::categories;

bool contains(const std::vector<std::string>& list, std::string_view value) { return std::ranges::find(list, value) != list.end(); }

Html row(const Item& item, const std::string& current, const std::vector<std::string>& hiddenItems) {
    const bool off = contains(hiddenItems, item.path);
    const bool active = !off && (current == item.path);
    const auto link = html(R"(<a class="sidebar-link{}" href="{}">{}</a>)",
        off ? " is-hidden" : active ? " active" : "", Link(std::string(item.path)), item.label);
    if (!item.removable) return html(R"(<div class="menu-row{}">{}</div>)", off ? " menu-hidden" : "", link);
    return html(R"(<div class="menu-row{}">{}<form method="post" action="/ui/menu" data-swap="sidebar-nav"><input type="hidden" name="return"><button class="menu-switch" name="item" value="{}" title="{}">{}</button></form></div>)",
        off ? " menu-hidden hides" : "", link, item.path, off ? "表示する" : "非表示にする", off ? "+" : "−");
}

Html section(const Category& category, const HttpCall& call, const std::string& current,
             const std::vector<std::string>& hiddenItems, const std::vector<std::string>& closed) {
    const auto& role = call.principal.role;
    const bool manages = role == "admin" || role == "group_leader";
    Html groups;
    bool anyVisible = false;
    for (const auto& group : category.groups) {
        Html rows;
        bool visible = false;
        for (const auto& item : group.items) {
            if (item.adminOnly && role != "admin") continue;
            rows += row(item, current, hiddenItems);
            visible = visible || !contains(hiddenItems, item.path);
        }
        const auto id = "menu-" + std::string(group.id);
        groups += html(R"(<details class="menu-group{}" id="{}" data-remember {}><summary>{}</summary><div>{}</div></details>)",
            visible ? "" : " menu-hidden", id, open(!contains(closed, id)), group.label, rows);
        anyVisible = anyVisible || visible;
    }
    if (manages) groups += html(R"(<a class="menu-add" href="/admin/modules?category={}">+ モジュール追加</a>)", category.id);
    const auto id = "menu-" + std::string(category.id);
    return html(R"(<details class="menu-category{}" id="{}" data-remember {}><summary>{}</summary>{}</details>)",
        anyVisible || manages ? "" : " menu-hidden", id, open(!contains(closed, id)), category.label, groups);
}

Html person(const Principal& reader) {
    const std::string_view role = reader.role == "admin" ? "管理者" : reader.role == "group_leader" ? "グループリーダー"
        : reader.role == "general" ? "一般" : std::string_view(reader.role);
    return html(R"(<div class="menu-user"><div class="menu-user-name">{}</div><div class="menu-user-role">{}</div><div class="menu-user-mail">{}</div>{}</div>)",
        reader.name, role, reader.email, reader.localOwner() ? html(R"(<div class="menu-user-local">ローカルモード</div>)")
            : html(R"(<form method="post" action="/logout"><button>ログアウト</button></form>)"));
}
}

std::string chosenTheme(const HttpCall& call) {
    const auto theme = portus::get_cookie(call.request.headers, "actio_theme").value_or("");
    return theme == "light" || theme == "dark" ? theme : std::string();
}

Html menuCards(const Principal& reader, std::string_view category) {
    Html cards;
    for (const auto& group : std::ranges::find(categories(), category, &Category::id)->groups)
        for (const auto& item : group.items)
            if (!item.adminOnly || reader.role == "admin")
                cards += html(R"(<a class="card menu-card" href="{}"><div>{}</div><small>{}</small></a>)", Link(std::string(item.path)), item.label, group.label);
    return cards;
}

Html themeSwitch(const HttpCall& call) {
    const auto theme = chosenTheme(call);
    Html themes;
    for (const auto& [value, label] : std::array<std::pair<std::string_view, std::string_view>, 3>{
             {{"system", "端末設定"}, {"light", "ライト"}, {"dark", "ダーク"}}})
        themes += html(R"(<button type="button" data-theme="{}" aria-pressed="{}">{}</button>)", value,
            (theme.empty() ? "system" : theme) == value ? "true" : "false", label);
    return html(R"(<div class="theme-switch" role="group" aria-label="表示モード">{}</div>)", themes);
}

Html menuAround(const HttpCall& call, const std::string& current) {
    const auto hiddenItems = menu::hidden(call), closed = words(call, "actio_closed");
    Html sections;
    for (const auto& category : categories()) sections += section(category, call, current, hiddenItems, closed);
    return html(R"(<div class="mobile-header">
<button type="button" class="hamburger-btn" data-toggle="app-sidebar sidebar--open" aria-label="メニュー" aria-expanded="false" aria-controls="app-sidebar"><span class="hamburger-icon"><span></span><span></span><span></span></span></button>
<span class="mobile-header-title">Actio</span>
</div>
<aside id="app-sidebar" class="sidebar">
<div class="sidebar-header">
<div class="sidebar-brand-row"><h2 class="sidebar-brand">Actio</h2><button type="button" class="menu-edit" data-toggle="app-sidebar sidebar--edit" title="モジュールの表示/非表示を切り替え"></button></div>
{}
</div>
<nav id="sidebar-nav" class="sidebar-nav" aria-label="メインメニュー">
{}{}<div class="menu-line"></div>{}<div class="menu-line last"></div>{}
</nav>
{}
</aside>
<button type="button" class="sidebar-overlay" data-toggle="app-sidebar sidebar--open" aria-label="メニューを閉じる"></button>)",
        themeSwitch(call), row({"/", "Dashboard"}, current, {}), row({"/profile", "プロフィール"}, current, {}), sections,
        row({"/help", "ヘルプ"}, current, {}), person(call.principal));
}

// Shows or hides one menu entry. The choice lives in a cookie, as it lived in the browser before.
void addMenuScreen(Screens& screens) {
    screens.post("/ui/menu", [](Screen& screen) {
        const auto item = screen.field("item");
        auto hiddenItems = menu::hidden(screen.call);
        const bool known = std::ranges::any_of(categories(), [&](const Category& category) {
            return std::ranges::any_of(category.groups, [&](const Group& group) {
                return std::ranges::any_of(group.items, [&](const Item& one) { return one.removable && one.path == item; });
            });
        });
        if (known && !std::erase(hiddenItems, item)) hiddenItems.push_back(item);
        auto reply = Screen::go(screen.field("return"));
        menu::keep(reply, hiddenItems);
        return reply;
    });
}
}
