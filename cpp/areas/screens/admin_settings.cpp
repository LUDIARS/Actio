// Domain: web-frontend
// /admin/settings: application settings, a new group, the reader's own notification choice, and the export.
#include <array>
#include "admin.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
namespace {
using portus::Json;
constexpr const char* path = "/admin/settings";
constexpr const char* completion_key = "notify.task.self_completion";

struct Setting { std::string_view key, label, unit, description, min, max; };
constexpr std::array<Setting, 3> settings{{
    {"app.name", "アプリ名", "", "サイドバーやタイトルに表示される名前", "", ""},
    {"session.refreshTokenDays", "ログインセッション有効期間", "日", "リフレッシュトークンの有効期間。長くするとログイン状態を長期間維持可能", "1", "365"},
    {"session.accessTokenMinutes", "アクセストークン有効期間", "分", "アクセストークンの有効期間。自動更新されるため短めで問題なし", "5", "1440"}}};

constexpr std::array<std::pair<std::string_view, std::string_view>, 3> notices{{
    {"saved", "設定を保存しました"}, {"group", "グループを作成しました"}, {"notify", "保存しました"}}};

struct View {
    std::string error;
    int status = 200;
    // What was typed before a refusal.
    std::optional<Json> typed;
    std::optional<std::pair<std::string, std::string>> group;
};

Html message(const Screen& screen, const View& view) {
    if (!view.error.empty()) return refusal("settings-message", view.error);
    for (const auto& [name, text] : notices)
        if (screen.field("notice") == name) return html(R"(<div id="settings-message"><div class="message" role="status">{}</div></div>)", text);
    return refusal("settings-message", {});
}

Html general(const Json& values) {
    Html fields;
    for (const auto& one : settings) {
        const auto& value = values.at(one.key).as_string();
        const auto unit = one.unit.empty() ? Html() : html(R"( <span class="note">({})</span>)", one.unit);
        const auto input = one.unit.empty() ? html(R"(<input type="text" name="{}" value="{}">)", one.key, value)
            : html(R"(<input type="number" name="{}" value="{}" min="{}" max="{}">)", one.key, value, one.min, one.max);
        fields += html(R"(<label class="settings-field"><span class="settings-label">{}{}</span><span class="note">{}</span>{}</label>)", one.label, unit, one.description, input);
    }
    return html(R"(<div id="settings-general"><form class="card" method="post" action="/admin/settings" data-draft data-swap="settings-message settings-general"><h2>一般設定</h2><input type="hidden" name="return">{}<button class="primary">設定を保存</button></form></div>)", fields);
}

Html newGroup(const std::optional<std::pair<std::string, std::string>>& typed) {
    const auto inside = !typed ? html(R"(<a class="button primary" role="button" href="/admin/settings?group=new" data-swap="settings-group" data-keep-url>グループを作成</a>)")
        : html(R"(<form method="post" action="/admin/settings/groups" data-draft data-swap="settings-message settings-group"><input type="hidden" name="return">
<label class="settings-field"><span class="settings-label">グループ名</span><input type="text" name="name" placeholder="例: プロジェクトA" value="{}" required></label>
<label class="settings-field"><span class="settings-label">説明</span><input type="text" name="description" placeholder="任意" value="{}"></label>
<div class="toolbar"><button class="primary">作成</button><a class="button" role="button" href="/admin/settings" data-swap="settings-message settings-group" data-keep-url>キャンセル</a></div></form>)",
            typed->first, typed->second);
    return html(R"(<section id="settings-group" class="card"><h2>グループ管理</h2><p class="note">新しいグループを作成します。作成者はオーナーとして自動登録されます。</p>{}</section>)", inside);
}

Html notifications(bool on) {
    return html(R"(<section id="settings-notify" class="card"><h2>通知種別</h2>
<p class="note">どの状態変化で push 通知を受け取るかを切り替えます。端末ごとの ON/OFF は<strong>「通知 (WebPush)」</strong>セクションで管理します。</p>
<form method="post" action="/admin/settings/notify" data-swap="settings-message settings-notify"><input type="hidden" name="return">
<label class="settings-check"><input type="checkbox" id="settings-completion" name="on" value="1" data-auto {}><span>自分で完了したタスクの完了通知を受け取る<br><span class="note">OFF にすると、自分以外がアサイン済みタスクを完了させたとき (owner として) のみ通知が届きます。</span></span></label></form></section>)",
        checked(on));
}

portus::Reply render(Screen& screen, View view) {
    const auto read = [&](std::string_view part, const char* target) {
        if (!screen.wants(part)) return Json();
        auto answer = screen.get(target);
        if (view.error.empty() && !answer.error.empty()) { view.error = answer.error; view.status = answer.status; }
        return std::move(answer.body);
    };
    const auto values = view.typed ? *view.typed : read("settings-general", "/api/settings").at("settings");
    // Unset means on, as the server reads it.
    const auto choices = read("settings-notify", "/api/user-prefs").at("preferences");
    if (!view.group && screen.field("group") == "new") view.group.emplace();
    const auto body = html(R"(<div class="admin-page settings-page"><h1>設定</h1><p class="note admin-lead">アプリケーションの動作設定を管理します</p>{}{}{}{}
<section class="card"><h2>データ管理</h2><p class="note">データベースの全テーブルをJSON形式でエクスポートします。バックアップや移行に利用できます。</p><a class="button" role="button" href="/api/settings/export" download>DBデータを一括エクスポート</a></section></div>)",
        message(screen, view), general(values), newGroup(view.group), notifications(choices.at(completion_key).as_string() != "false"));
    return screen.show({"設定", path, path, "admin.css", body, view.status});
}

portus::Reply save(Screen& screen) {
    auto values = Json::object();
    for (const auto& one : settings) values.set(std::string(one.key), screen.field(one.key));
    const auto answer = screen.send("PUT", "/api/settings", Json::object({{"settings", values}}));
    if (answer.error.empty()) return Screen::go(withQuery(path, "notice", "saved"));
    return render(screen, {answer.error, answer.status, std::move(values), {}});
}

portus::Reply createGroup(Screen& screen) {
    const auto typed = screen.field("name"), about = screen.field("description");
    const auto name = portus::ecma_trim(typed), description = portus::ecma_trim(about);
    auto input = Json::object({{"name", name}});
    if (!description.empty()) input.set("description", description);
    const auto answer = name.empty() ? Answer{{}, "グループ名は必須です", 400} : screen.send("POST", "/api/groups", input);
    if (answer.error.empty()) return Screen::go(withQuery(path, "notice", "group"));
    return render(screen, {answer.error, answer.status, {}, std::pair(typed, about)});
}

portus::Reply chooseNotification(Screen& screen) {
    const auto input = Json::object({{"preferences", Json::object({{completion_key, screen.field("on").empty() ? "false" : "true"}})}});
    const auto answer = screen.send("PUT", "/api/user-prefs", input);
    if (answer.error.empty()) return Screen::go(withQuery(path, "notice", "notify"));
    return render(screen, {answer.error, answer.status, {}, {}});
}
}

void addSettingsScreen(Screens& screens) {
    screens.get(path, forAdmins("設定", path, [](Screen& screen) { return render(screen, {}); }));
    screens.post(path, forAdmins("設定", path, save));
    screens.post("/admin/settings/groups", forAdmins("設定", path, createGroup));
    screens.post("/admin/settings/notify", forAdmins("設定", path, chooseNotification));
}
}
