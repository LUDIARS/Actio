// Domain: web-frontend
// /admin/users: the people the reader may see, and for administrators the teams each of them belongs to.
// Roles are shown but not changed here: Cernere keeps them.
#include <algorithm>
#include "admin.hpp"
#include "portus/util.hpp"

namespace actio::screens {
namespace {
using portus::Json;

std::string_view roleName(std::string_view role) {
    return role == "admin" ? "管理者" : role == "group_leader" ? "グループリーダー" : role == "general" ? "一般" : role;
}

struct Filters {
    std::string q, group;

    std::string address() const { return withQuery(withQuery("/admin/users", "q", q), "group", group); }
    bool keep(const Json& user) const {
        const auto wanted = portus::to_lower(q);
        const auto holds = [&](std::string_view name) { return portus::to_lower(user.at(name).as_string()).contains(wanted); };
        const auto& groups = user.at("groups").items();
        return (holds("name") || holds("email"))
            && (group.empty() || std::ranges::any_of(groups, [&](const Json& one) { return one.at("id").as_string() == group; }));
    }
};

Html filterForm(const Filters& filters, const Json& users) {
    std::vector<std::pair<std::string, std::string>> groups;
    for (const auto& user : users.items()) for (const auto& group : user.at("groups").items()) {
        const auto& id = group.at("id").as_string();
        if (std::ranges::find(groups, id, &std::pair<std::string, std::string>::first) == groups.end())
            groups.emplace_back(id, group.at("name").as_string());
    }
    Html choices;
    for (const auto& [id, name] : groups) choices += html(R"(<option value="{}" {}>{}</option>)", id, selected(id == filters.group), name);
    const auto choice = groups.empty() ? Html() : html(R"(<select name="group" id="users-group" aria-label="グループ" data-auto><option value="">全グループ</option>{}</select>)", choices);
    return html(R"(<form class="admin-filter" role="search" aria-label="ユーザー検索" action="/admin/users" data-swap="users-error users-list">
<input type="search" name="q" id="users-q" aria-label="名前・メールで検索" placeholder="名前・メールで検索..." value="{}">{}<button>検索</button></form>)", filters.q, choice);
}

Html row(const Json& user, const Screen& screen, const Filters& filters) {
    const auto& id = user.at("id").as_string();
    Html groups;
    for (const auto& group : user.at("groups").items()) groups += html(R"(<span class="tag light filled">{}</span> )", group.at("name").as_string());
    if (groups.empty()) groups = html(R"(<span class="note">未所属</span>)");
    const auto me = id == screen.call.principal.id ? html(R"( <span class="users-me">(自分)</span>)") : Html();
    const auto edit = screen.call.principal.role != "admin" ? Html()
        : html(R"(<td><a class="button" role="button" href="{}" data-swap="users-error users-teams" data-keep-url>所属組織を編集</a></td>)",
            Link(withQuery(filters.address(), "teams", id)));
    return html(R"(<tr><td>{}{}</td><td class="note">{}</td><td>{}</td><td>{}</td>{}</tr>)", user.at("name").as_string(), me,
        user.at("email").as_string(), roleName(user.at("role").as_string()), groups, edit);
}

Html list(const Screen& screen, const Filters& filters, const Json& users) {
    Html rows;
    std::size_t count = 0;
    for (const auto& user : users.items()) if (filters.keep(user)) { rows += row(user, screen, filters); ++count; }
    const auto table = rows.empty() ? html(R"(<p class="note">該当するユーザーが見つかりません。</p>)")
        : html(R"(<div class="admin-scroll"><table class="table users-table"><thead><tr><th>名前</th><th>メール</th><th>ロール</th><th>グループ</th>{}</tr></thead><tbody>{}</tbody></table></div>)",
            screen.call.principal.role == "admin" ? html(R"(<th>操作</th>)") : Html(), rows);
    return html(R"(<div id="users-list"><p class="note">{}件</p>{}</div>)", count, table);
}

// One form per team, sent as soon as its box changes.
Html teamEditor(const Screen& screen, const std::string& id, const Json& users, const Filters& filters, std::string& error) {
    if (id.empty()) return html(R"(<div id="users-teams"></div>)");
    const auto at = portus::percent_encode_component(id);
    const auto teams = screen.get("/api/teams"), held = screen.get("/api/teams/memberships/" + at);
    if (error.empty()) error = teams.error.empty() ? held.error : teams.error;
    const auto& all = teams.body.at("teams").items();
    const auto& memberships = held.body.at("memberships").items();
    Html rows;
    if (teams.error.empty() && held.error.empty()) {
        for (const auto& team : all) {
            const auto& key = team.at("id").as_string();
            const auto& name = team.at("name").as_string();
            const bool member = std::ranges::any_of(memberships, [&](const Json& one) { return one.at("teamId").as_string() == key; });
            rows += html(R"(<form method="post" action="/admin/users/{}/teams" data-swap="users-error users-teams"><input type="hidden" name="return"><input type="hidden" name="team" value="{}"><label><input type="checkbox" id="team-{}" name="member" value="1" data-auto {}> {}</label></form>)",
                id, key, key, checked(member), name.empty() ? key : name);
        }
        if (all.empty()) rows = html(R"(<p>登録済みの組織はありません。</p>)");
    }
    const auto found = std::ranges::find_if(users.items(), [&](const Json& user) { return user.at("id").as_string() == id; });
    return html(R"(<div id="users-teams"><section class="card users-editor"><h2>{} の所属組織</h2>{}<a class="button" role="button" href="{}" data-swap="users-error users-teams">閉じる</a></section></div>)",
        found == users.items().end() ? id : found->at("name").as_string(), rows, Link(filters.address()));
}

portus::Reply render(const Screen& screen, const Filters& filters, const std::string& editing, std::string error, int status) {
    const bool admin = screen.call.principal.role == "admin";
    auto known = screen.get("/api/auth/users/list");
    const auto users = known.error.empty() ? known.body.at("users") : Json::array();
    if (error.empty() && !known.error.empty()) { error = known.error; status = known.status; }
    const auto editor = teamEditor(screen, admin ? editing : std::string(), users, filters, error);
    const auto body = html(R"(<div class="admin-page"><h1>ユーザー管理</h1><p class="note admin-lead">{}</p>{}{}{}{}</div>)",
        admin ? "全ユーザーを表示しています。ロールは Cernere で変更します。" : "同じグループに所属するユーザーを表示しています。",
        refusal("users-error", error), editor, filterForm(filters, users), list(screen, filters, users));
    return screen.show({"ユーザー管理", "/admin/users", filters.address(), "admin.css", body, status});
}

Filters readFilters(const Json& query) { return {std::string(portus::trim(query.at("q").as_string())), query.at("group").as_string()}; }

portus::Reply setTeam(Screen& screen) {
    const auto id = screen.call.param("id");
    const auto target = "/api/teams/" + portus::percent_encode_component(screen.field("team")) + "/members/" + portus::percent_encode_component(id);
    const auto answer = screen.field("member").empty() ? screen.send("DELETE", target, Json::object())
                                                       : screen.send("PUT", target, Json::object({{"role", "member"}}));
    const auto back = screen.returnTo("/admin/users");
    if (answer.error.empty()) return Screen::go(withQuery(back, "teams", id));
    const auto query = back.find('?');
    return render(screen, readFilters(query == std::string::npos ? Json::object() : portus::parse_query_string(back.substr(query + 1))),
                  id, answer.error, answer.status);
}
}

void addUserScreen(Screens& screens) {
    screens.get("/admin/users", [](Screen& screen) {
        return render(screen, readFilters(screen.call.request.query), screen.field("teams"), {}, 200);
    });
    screens.post("/admin/users/{id}/teams", forAdmins("ユーザー管理", "/admin/users", setTeam));
}
}
