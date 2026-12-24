// Domain: web-frontend
// /api-keys: the keys other applications use to call Actio. A new secret is shown once, in the answer to the form that
// made it: never in an address, a cookie or a log, and no-store keeps it out of the browser's cache.
#include <array>
#include "actio/numeric.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;

struct Scope { std::string_view id, label; bool usual; };
constexpr std::array<Scope, 5> scopes{{{"calendar", "カレンダー", true}, {"reminders", "リマインダー", true}, {"schedules", "予定設定", true},
    {"autonomous-sprint", "自律スプリントの dots 管制", false}, {"scrum-master", "スクラムマスターのフェーズ操作", false}}};

std::string labelOf(std::string_view id) {
    for (const auto& scope : scopes) if (scope.id == id) return std::string(scope.label);
    return std::string(id);
}

std::string fieldOf(const Scope& scope) { return "scope-" + std::string(scope.id); }

struct View {
    std::string error;
    // The form's values while it is open.
    std::optional<Json> form;
    bool docs = false;
    // The API's answer that carries a new secret.
    Json issued;
    int status = 200;
};

// "2026/12/3" in Japan time.
std::string day(const Json& iso) {
    const auto text = japanInput(iso.as_string());
    if (text.empty()) return "—";
    return text.substr(0, 4) + '/' + std::to_string(requireNumber<int>(std::string_view(text).substr(5, 2))) + '/' + std::to_string(requireNumber<int>(std::string_view(text).substr(8, 2)));
}

Html issuedBox(const Json& client) {
    if (client.is_null()) return html(R"(<div id="keys-issued"></div>)");
    const auto& id = client.at("clientId").as_string();
    const auto& secret = client.at("clientSecret").as_string();
    return html(R"(<div id="keys-issued"><div class="keys-issued" role="status" data-once><strong>APIキーが発行されました: {}</strong>
<p>シークレットは今回のみ表示されます。安全に保管してください。</p>
<div>Client ID:</div><code>{}</code><div>Client Secret:</div><code>{}</code>
<button type="button" data-copy value="X-API-Client-ID: {}
X-API-Client-Secret: {}">コピー</button><a class="button" role="button" href="/api-keys" data-swap="keys-issued" data-keep-url>閉じる</a></div></div>)",
        client.at("name").as_string(), id, secret, id, secret);
}

Html formBox(const std::optional<Json>& form) {
    if (!form) return html(R"(<div id="keys-form"></div>)");
    Html boxes;
    for (const auto& scope : scopes)
        boxes += html(R"(<label><input type="checkbox" name="{}" value="1" {}>{}</label>)", fieldOf(scope), checked(form->at(scope.id).as_bool()), scope.label);
    return html(R"(<div id="keys-form"><form class="keys-form" method="post" action="/api-keys" data-draft data-swap="keys-message keys-issued keys-new keys-form keys-list">
<h3>新しいAPIクライアント</h3>
<label for="keys-name">名前</label><input type="text" id="keys-name" name="name" value="{}" placeholder="例: My App" required>
<div class="keys-scopes" role="group" aria-label="スコープ"><span>スコープ</span><div>{}</div></div>
<div class="keys-buttons"><button class="keys-create">作成</button><a class="button" role="button" href="/api-keys" data-swap="keys-new keys-form" data-keep-url>キャンセル</a></div></form></div>)",
        form->at("name").as_string(), boxes);
}

Html docsBox(const Screen& screen, bool shown) {
    if (!shown || !screen.wants("keys-docs")) return html(R"(<div id="keys-docs"></div>)");
    const auto answer = screen.get("/api/external/docs");
    if (!answer.error.empty()) return html(R"(<div id="keys-docs"><p class="note" role="alert">{}</p></div>)", answer.error);
    Html modules;
    for (const auto& [name, module] : answer.body.at("modules").members()) {
        Html rows;
        for (const auto& endpoint : module.at("endpoints").items()) {
            const auto& method = endpoint.at("method").as_string();
            rows += html(R"(<tr><td><code class="verb verb-{}">{}</code></td><td><code>{}</code></td><td>{}</td></tr>)", portus::to_lower(method), method,
                endpoint.at("path").as_string(), endpoint.at("description").as_string());
        }
        modules += html(R"(<div><h5>{} — {}</h5><p>{}</p><table><thead><tr><th>Method</th><th>Path</th><th>Description</th></tr></thead><tbody>{}</tbody></table></div>)",
            labelOf(name), module.at("basePath").as_string(), module.at("description").as_string(), rows);
    }
    return html(R"(<div id="keys-docs"><div class="keys-docs"><h3>{}</h3><p class="keys-docs-lead">{}</p>
<h4>認証</h4><p>すべての外部APIリクエストには以下のHTTPヘッダーが必要です:</p>
<code class="keys-headers">X-API-Client-ID: scl_...<br>X-API-Client-Secret: (your-secret)</code>
<h4>エンドポイント一覧</h4><div class="keys-modules">{}</div></div></div>)", answer.body.at("title").as_string(), answer.body.at("description").as_string(), modules);
}

Html row(const Json& client) {
    const auto& id = client.at("id").as_string();
    const bool active = client.at("isActive").as_bool();
    std::string allowed;
    for (const auto& scope : client.at("scopes").items()) allowed += (allowed.empty() ? "" : ", ") + labelOf(scope.as_string());
    const auto& used = client.at("lastUsedAt");
    return html(R"(<div class="key{}"><div class="key-head"><div class="key-name">{}{}</div><div class="key-actions">
<form method="post" action="/api-keys/{}/active" data-swap="keys-message keys-list"><button name="active" value="{}">{}</button></form>
<form method="post" action="/api-keys/{}/regenerate" data-confirm="キーを再発行しますか？既存のキーは無効になります。" data-swap="keys-message keys-issued keys-list"><button>再発行</button></form>
<form method="post" action="/api-keys/{}/delete" data-confirm="このAPIクライアントを削除しますか？" data-swap="keys-message keys-list"><button class="key-delete">削除</button></form>
</div></div><div>Client ID: <code>{}</code></div><div>スコープ: {}</div><small>作成日: {}{}</small></div>)",
        active ? "" : " key-off", client.at("name").as_string(), active ? Html() : html(R"(<span>(無効)</span>)"), id, active ? "0" : "1",
        active ? "無効化" : "有効化", id, id, client.at("clientId").as_string(), allowed, day(client.at("createdAt")),
        used.is_null() ? std::string() : " | 最終使用: " + day(used));
}

portus::Reply render(const Screen& screen, View view) {
    Html rows;
    if (screen.wants("keys-list")) {
        const auto answer = screen.get("/api/external/clients");
        for (const auto& client : answer.body.at("clients").items()) rows += row(client);
        if (!answer.error.empty() && view.error.empty()) { view.error = answer.error; view.status = answer.status; }
        if (rows.empty() && answer.error.empty())
            rows = html(R"(<div class="keys-none">APIクライアントがありません。「+ 新しいAPIキー」から作成してください。</div>)");
    }
    const std::string form = view.form ? "1" : "", docs = view.docs ? "1" : "";
    const auto body = html(R"(<div class="keys-page"><div class="keys-head"><h1>API連携</h1><div>
<a id="keys-docs-toggle" class="button keys-docs-toggle" role="button" href="{}" data-swap="keys-docs-toggle keys-docs" data-keep-url>{}</a>
<a id="keys-new" class="button primary" role="button" href="{}" data-swap="keys-new keys-form" data-keep-url>+ 新しいAPIキー</a></div></div>
<p class="keys-lead">外部アプリケーションからActioのカレンダー・リマインダー・予定設定を操作するためのAPIキーを管理します。</p>
<div id="keys-message">{}</div>{}{}{}<div id="keys-list">{}</div></div>)",
        Link(withQuery(withQuery("/api-keys", "docs", view.docs ? "" : "1"), "new", form)), view.docs ? "ドキュメントを閉じる" : "APIドキュメント",
        Link(withQuery(withQuery("/api-keys", "docs", docs), "new", view.form ? "" : "1")),
        view.error.empty() ? Html() : html(R"(<div class="message error sticky-message" role="alert">{} <a href="/api-keys" data-swap="keys-message" data-keep-url aria-label="閉じる">x</a></div>)", view.error),
        issuedBox(view.issued), formBox(view.form), docsBox(screen, view.docs), rows);
    return screen.show({"API連携", "/api-keys", "/api-keys", "api_keys.css", body, view.status});
}

portus::Reply index(Screen& screen) {
    View view;
    view.docs = !screen.field("docs").empty();
    if (!screen.field("new").empty()) {
        view.form = Json::object({{"name", ""}});
        for (const auto& scope : scopes) view.form->set(std::string(scope.id), scope.usual);
    }
    return render(screen, std::move(view));
}

portus::Reply create(Screen& screen) {
    const auto typed = screen.field("name");
    const auto name = portus::ecma_trim(typed);
    auto form = Json::object({{"name", typed}}), chosen = Json::array();
    for (const auto& scope : scopes) {
        const bool on = !screen.field(fieldOf(scope)).empty();
        form.set(std::string(scope.id), on);
        if (on) chosen.push_back(scope.id);
    }
    // The API accepts a key without any scope, which could never do anything.
    const auto answer = name.empty() ? Answer{{}, "名前を入力してください", 400}
        : chosen.items().empty() ? Answer{{}, "スコープを1つ以上選んでください", 400}
        : screen.send("POST", "/api/external/clients", Json::object({{"name", name}, {"scopes", chosen}}));
    if (!answer.error.empty()) return render(screen, {.error = answer.error, .form = std::move(form), .docs = false, .issued = {}, .status = answer.status});
    return render(screen, {.error = {}, .form = {}, .docs = false, .issued = answer.body.at("client")});
}

std::string client(const Screen& screen) { return "/api/external/clients/" + portus::percent_encode_component(screen.call.param("id")); }

portus::Reply changed(Screen& screen, const Answer& answer) {
    if (answer.error.empty()) return Screen::go("/api-keys");
    return render(screen, {.error = answer.error, .form = {}, .docs = false, .issued = {}, .status = answer.status});
}
}

void addApiKeyScreen(Screens& screens) {
    screens.get("/api-keys", index);
    screens.post("/api-keys", create);
    screens.post("/api-keys/{id}/regenerate", [](Screen& screen) {
        const auto answer = screen.send("POST", client(screen) + "/regenerate", Json::object());
        if (!answer.error.empty()) return changed(screen, answer);
        return render(screen, {.error = {}, .form = {}, .docs = false, .issued = answer.body.at("client")});
    });
    screens.post("/api-keys/{id}/active", [](Screen& screen) {
        return changed(screen, screen.send("PUT", client(screen), Json::object({{"isActive", screen.field("active") == "1"}})));
    });
    screens.post("/api-keys/{id}/delete", [](Screen& screen) { return changed(screen, screen.send("DELETE", client(screen), Json::object())); });
}
}
