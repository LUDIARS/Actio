// Domain: web-frontend
// /admin/modules: which menu entries this browser shows. Leaders and administrators may switch them.
#include <algorithm>
#include "admin.hpp"
#include "menu.hpp"

namespace actio::screens {
namespace {
bool manages(const Screen& screen) {
    return screen.call.principal.role == "admin" || screen.call.principal.role == "group_leader";
}

const menu::Category& chosen(const std::string& id) {
    const auto& all = menu::categories();
    const auto found = std::ranges::find(all, id, &menu::Category::id);
    return found == all.end() ? all.front() : *found;
}

Html group(const menu::Group& group, const menu::Category& category, const std::vector<std::string>& hidden, bool manage) {
    const auto off = [&](const menu::Item& item) { return std::ranges::find(hidden, item.path) != hidden.end(); };
    const auto button = [&](std::string_view name, std::string_view value, std::string_view css, std::string_view label) {
        return html(R"(<form method="post" action="/admin/modules" data-swap="modules-list sidebar-nav"><input type="hidden" name="return"><input type="hidden" name="category" value="{}"><button class="{}" name="{}" value="{}">{}</button></form>)",
            category.id, css, name, value, label);
    };
    const bool allOff = std::ranges::all_of(group.items, off);
    Html rows;
    for (const auto& item : group.items) {
        const bool hides = off(item);
        rows += html(R"(<div class="modules-item{}"><span class="modules-name">{}</span><code>{}</code><span class="badge {}">{}</span>{}</div>)",
            hides ? " off" : "", item.label, item.path, hides ? "red" : "green", hides ? "無効" : "有効",
            manage ? button("item", item.path, hides ? "tone-green" : "tone-red", hides ? "有効化" : "無効化") : Html());
    }
    return html(R"(<div class="card"><div class="modules-head"><h3>{}</h3>{}</div>{}</div>)", group.label,
        manage ? button("group", group.id, allOff ? "primary" : "", allOff ? "有効化" : "一括無効化") : Html(), rows);
}

portus::Reply index(Screen& screen) {
    const auto& category = chosen(screen.field("category"));
    const auto hidden = menu::hidden(screen.call);
    const bool manage = manages(screen);
    Html tabs, groups;
    for (const auto& one : menu::categories())
        tabs += html(R"(<a class="{}" href="/admin/modules?category={}" data-swap="modules-tabs modules-list">{} ({})</a>)",
            &one == &category ? "chosen" : "", one.id, one.label, one.groups.size());
    for (const auto& one : category.groups) groups += group(one, category, hidden, manage);
    if (manage) groups += html(R"(<div class="card modules-new"><h3>+ {} にモジュールを追加</h3><p class="note">新しいモジュールは <code>cpp/areas/</code> に作ります。画面を <code>cpp/areas/screens/menu.cpp</code> の一覧に加えると、ここに並びます。</p></div>)", category.label);
    const auto body = html(R"(<div class="page-header"><h1>モジュール管理</h1><p>ダッシュボード・メニューに表示するモジュールを管理します。{}</p></div>
<nav id="modules-tabs" class="modules-tabs" aria-label="分類">{}</nav><div id="modules-list" class="flex-col">{}</div>)",
        manage ? "管理者 / グループリーダーはモジュールの有効化ができます。" : "閲覧のみ可能です (管理者権限が必要)。", tabs, groups);
    return screen.show({"モジュール管理", "/admin/modules", "/admin/modules?category=" + std::string(category.id), "admin.css", body});
}

portus::Reply change(Screen& screen) {
    if (!manages(screen)) throw HttpReject(403, "Forbidden");
    const auto item = screen.field("item"), whole = screen.field("group");
    const auto& category = chosen(screen.field("category"));
    auto hidden = menu::hidden(screen.call);
    for (const auto& group : category.groups) {
        const auto off = [&](const menu::Item& one) { return std::ranges::find(hidden, one.path) != hidden.end(); };
        if (group.id == whole) {
            const bool show = std::ranges::all_of(group.items, off);
            for (const auto& one : group.items) {
                std::erase(hidden, one.path);
                if (!show) hidden.emplace_back(one.path);
            }
        }
        for (const auto& one : group.items) if (one.path == item && !std::erase(hidden, item)) hidden.push_back(item);
    }
    auto reply = Screen::go("/admin/modules?category=" + std::string(category.id));
    menu::keep(reply, hidden);
    return reply;
}
}

void addModuleScreen(Screens& screens) {
    screens.get("/admin/modules", index);
    screens.post("/admin/modules", change);
}
}
