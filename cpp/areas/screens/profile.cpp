// Domain: web-frontend
// /profile: the reader's own name and introduction, and the roles they hold in each group.
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;

struct View {
    std::string notice, error;
    // What the reader typed before a refusal, or null to show what is stored.
    Json profile;
    // The group whose roles are being edited, and what was typed there before a refusal.
    std::string group;
    std::optional<std::string> roles;
    int status = 200;
};

Html message(const View& view) {
    if (!view.error.empty()) return html(R"(<div id="profile-message"><div class="message error sticky-message" role="alert">{}</div></div>)", view.error);
    const std::string_view text = view.notice == "saved" ? "プロフィールを保存しました" : view.notice == "roles" ? "プロジェクトロールを保存しました" : "";
    return html(R"(<div id="profile-message">{}</div>)", text.empty() ? Html() : html(R"(<div class="message" role="status">{}</div>)", text));
}

Html profileForm(const Screen& screen, const View& view) {
    auto profile = view.profile;
    if (profile.is_null()) {
        auto answer = screen.get("/api/profile/me");
        // An empty form would erase the stored text when saved.
        if (!answer.error.empty())
            return html(R"(<section id="profile-form" class="profile-box"><h2>プロフィール</h2><p class="note" role="alert">プロフィールを読み込めませんでした: {}</p></section>)", answer.error);
        profile = answer.body.at("profile");
    }
    const auto& name = screen.call.principal.name;
    // A line break right after <textarea> is not part of its text.
    return html(R"(<section id="profile-form" class="profile-box"><h2>プロフィール</h2>
<form method="post" action="/profile" data-draft data-swap="profile-message profile-form">
<label for="profile-name">表示名</label><input type="text" id="profile-name" name="displayName" value="{}" placeholder="{}">
<label for="profile-bio">自己紹介</label><textarea id="profile-bio" name="bio" rows="5" placeholder="自己紹介を書いてください...">
{}</textarea>
<button class="profile-save">プロフィールを保存</button></form></section>)", profile.at("displayName").as_string(),
        name.empty() ? std::string("表示名を入力") : name, profile.at("bio").as_string());
}

Html groupBox(const Json& group, const Json& roles, const View& view) {
    const auto& id = group.at("id").as_string();
    std::string joined;
    Html tags;
    for (const auto& role : roles.items()) {
        if (role.at("groupId") != group.at("id")) continue;
        joined += (joined.empty() ? "" : ", ") + role.at("roleName").as_string();
        tags += html(R"(<span>{}</span>)", role.at("roleName").as_string());
    }
    if (id == view.group)
        return html(R"html(<div class="profile-group"><div class="profile-group-head"><span>{}</span></div>
<form method="post" action="/profile/roles/{}" data-draft data-swap="profile-message profile-groups">
<input type="text" name="roles" aria-label="{}のロール" value="{}" placeholder="ロールをカンマ区切りで入力 (例: デザイナー, PM)">
<div class="profile-buttons"><button class="profile-save">保存</button><a class="button" role="button" href="/profile" data-swap="profile-groups" data-keep-url>キャンセル</a></div></form></div>)html",
            group.at("name").as_string(), id, group.at("name").as_string(), view.roles.value_or(joined));
    return html(R"(<div class="profile-group"><div class="profile-group-head"><span>{}</span><a class="button" role="button" href="/profile?edit={}" data-swap="profile-groups" data-keep-url>編集</a></div>{}</div>)",
        group.at("name").as_string(), id, tags.empty() ? html(R"(<span class="profile-none">ロール未設定</span>)") : html(R"(<div class="profile-roles">{}</div>)", tags));
}

Html groupList(const Screen& screen, const View& view) {
    const auto groups = screen.get("/api/groups/my"), roles = screen.get("/api/profile/me/roles");
    const auto& error = groups.error.empty() ? roles.error : groups.error;
    Html boxes;
    if (!error.empty()) boxes = html(R"(<p class="note" role="alert">グループを読み込めませんでした: {}</p>)", error);
    else for (const auto& group : groups.body.at("groups").items()) boxes += groupBox(group, roles.body.at("roles"), view);
    if (boxes.empty()) boxes = html(R"(<p class="note">グループに所属していません。</p>)");
    return html(R"(<section id="profile-groups" class="profile-box"><h2>プロジェクト別ロール</h2><p class="profile-lead">所属グループ（プロジェクト）ごとに、仕事上の役割を設定できます。</p><div class="profile-group-list">{}</div></section>)", boxes);
}

portus::Reply render(const Screen& screen, const View& view) {
    const auto& reader = screen.call.principal;
    const auto body = html(R"(<div class="profile-page"><h1>マイプロフィール</h1>
{}<section class="profile-box"><h2>基本情報</h2><div class="profile-facts"><div><span>名前: </span>{}</div><div><span>メール: </span>{}</div></div></section>
{}{}</div>)", message(view), reader.name, reader.email, screen.wants("profile-form") ? profileForm(screen, view) : Html(),
        screen.wants("profile-groups") ? groupList(screen, view) : Html());
    return screen.show({"マイプロフィール", "/profile", "/profile", "profile.css", body, view.status});
}

portus::Reply saveProfile(Screen& screen) {
    const auto name = screen.field("displayName");
    const auto trimmed = portus::ecma_trim(name);
    const auto answer = screen.send("PUT", "/api/profile/me", Json::object({{"bio", screen.field("bio")},
        {"displayName", trimmed.empty() ? Json() : Json(trimmed)}}));
    if (answer.error.empty()) return Screen::go("/profile?notice=saved");
    return render(screen, {.notice = {}, .error = answer.error, .profile = Json::object({{"displayName", name}, {"bio", screen.field("bio")}}),
                           .group = {}, .roles = {}, .status = answer.status});
}

portus::Reply saveRoles(Screen& screen) {
    const auto group = screen.call.param("group"), typed = screen.field("roles");
    auto names = Json::array();
    for (const auto& part : portus::split(typed, ',')) {
        const auto name = portus::ecma_trim(part);
        if (!name.empty()) names.push_back(name);
    }
    const auto answer = screen.send("PUT", "/api/profile/me/roles/" + portus::percent_encode_component(group), Json::object({{"roles", names}}));
    if (answer.error.empty()) return Screen::go("/profile?notice=roles");
    return render(screen, {.notice = {}, .error = answer.error, .profile = {}, .group = group, .roles = typed, .status = answer.status});
}
}

void addProfileScreen(Screens& screens) {
    screens.get("/profile", [](Screen& screen) {
        return render(screen, {.notice = screen.field("notice"), .error = {}, .profile = {}, .group = screen.field("edit"), .roles = {}});
    });
    screens.post("/profile", saveProfile);
    screens.post("/profile/roles/{group}", saveRoles);
}
}
