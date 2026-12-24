// Domain: web-frontend
// /notifications: the reader's notices, their webhook endpoints and the message templates.
#include <algorithm>
#include <array>
#include <format>
#include <vector>
#include "help.hpp"
#include "parts.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;

struct EventGroup { std::string label; std::vector<Choice> events; };
const std::array<EventGroup, 3> event_groups{{
    {"スケジュール", {{"schedule.confirmed", "時間割確定"}, {"schedule.changed", "授業予定変更"}}},
    {"予約", {{"reservation.created", "予約作成"}, {"reservation.updated", "予約変更"}, {"reservation.cancelled", "予約キャンセル"},
              {"reservation.reminder", "予約リマインド"}}},
    {"カレンダー", {{"sync.conflict", "予定競合"}}}}};
constexpr std::array<Choice, 5> platforms{{{"all", "全プラットフォーム"}, {"generic", "汎用Webhook"}, {"slack", "Slack"}, {"discord", "Discord"}, {"line", "LINE"}}};
constexpr std::array<Choice, 3> tabs{{{"history", "通知履歴"}, {"webhooks", "エンドポイント"}, {"templates", "テンプレート"}}};

// What a finished change leaves in the address, so that no link can put its own words on the page.
constexpr std::array<Choice, 5> notices{{{"notice-deleted", "通知を削除しました"}, {"webhook-deleted", "エンドポイントを削除しました"},
    {"template-created", "テンプレートを作成しました"}, {"template-updated", "テンプレートを更新しました"},
    {"template-deleted", "テンプレートを削除しました"}}};

std::string eventLabel(const std::string& name) {
    for (const auto& group : event_groups) if (const auto label = labelOf(group.events, name); !label.empty()) return std::string(label);
    return name;
}

// "2026/1/5 9:03:07" in Japan time.
std::string momentOf(std::string_view iso) {
    const auto at = portus::parse_iso8601_ms(iso);
    if (!at) return "—";
    const std::chrono::sys_time<std::chrono::milliseconds> local{std::chrono::milliseconds(*at) + std::chrono::hours(9)};
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{local - day};
    return std::format("{}/{}/{} {}:{:02}:{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                       time.hours().count(), time.minutes().count(), time.seconds().count());
}

struct View {
    std::string_view tab = "history";
    std::string_view notice;
    std::string error, secret;
    // The open form with what it holds. A template that exists already has an id.
    std::optional<Json> input;
    std::string id;
    int status = 200;
};

std::string addressOf(std::string_view tab) { return withQuery("/notifications", "tab", tab == "history" ? std::string_view() : tab); }

Html tabRow(std::string_view chosen) {
    Html links;
    for (const auto& [value, label] : tabs)
        links += value == chosen ? html(R"(<a aria-current="page" href="{}">{}</a>)", Link(addressOf(value)), label)
            : html(R"(<a href="{}" data-swap="notifications-message notifications-tabs notifications-tab">{}</a>)", Link(addressOf(value)), label);
    return html(R"(<nav id="notifications-tabs" class="notifications-tabs" aria-label="通知の種類">{}</nav>)", links);
}

Html secretBox(const std::string& secret) {
    if (secret.empty()) return html(R"(<div id="webhook-secret"></div>)");
    return html(R"html(<div id="webhook-secret"><div class="card webhook-secret" data-once><p><strong>Webhook Secret</strong> (保存してください — 再表示されません):</p>
<code>{}</code>
<button type="button" class="small" data-copy value="{}">Copy</button>
<a class="button small" role="button" href="/notifications?tab=webhooks" data-swap="webhook-secret" data-keep-url>閉じる</a></div></div>)html", secret, secret);
}

Html history(const Json& notices) {
    Html rows;
    for (const auto& notice : notices.items()) {
        const auto& id = notice.at("id").as_string();
        const bool read = notice.at("isRead").as_bool();
        rows += html(R"(<div class="card notice{}"><div class="notice-line"><strong>{}</strong><span class="badge purple">{}</span><time>{}</time></div><p>{}</p>
<div class="notice-actions">{}<form method="post" action="/notifications/{}/delete" data-swap="notifications-message notifications-tab"><button class="danger small">削除</button></form></div></div>)",
            read ? "" : " unread", notice.at("title").as_string(), eventLabel(notice.at("event").as_string()), momentOf(notice.at("createdAt").as_string()),
            notice.at("body").as_string(), read ? Html() : html(R"(<form method="post" action="/notifications/{}/read" data-swap="notifications-message notifications-tab"><button class="small">既読にする</button></form>)", id), id);
    }
    if (rows.empty()) return html(R"(<div class="empty-state"><p>通知履歴がありません</p></div>)");
    return html(R"(<div class="flex-col">{}</div>)", rows);
}

Html webhookForm(const std::optional<Json>& input) {
    Html panel;
    if (input) {
        Html groups;
        for (const auto& group : event_groups) {
            Html boxes;
            for (const auto& [name, label] : group.events) {
                const bool on = std::ranges::find(input->at("events").items(), Json(name)) != input->at("events").items().end();
                boxes += html(R"(<label><input type="checkbox" name="event:{}" value="1" {}>{}</label>)", name, checked(on), label);
            }
            groups += html(R"(<div class="event-group"><strong>{}</strong><div>{}</div></div>)", group.label, boxes);
        }
        panel = html(R"(<form class="card" method="post" action="/notifications/webhooks" data-draft data-swap="notifications-message webhook-secret webhook-form webhook-list">
<label class="form-group"><span>Webhook URL</span><input type="text" name="url" placeholder="https://example.com/webhook" value="{}" required></label>
<fieldset class="form-group"><legend>購読イベント</legend>{}</fieldset>
<button class="primary">登録</button></form>)", input->at("url").as_string(), groups);
    }
    return html(R"(<div id="webhook-form"><div class="toolbar"><a class="button primary" role="button" href="{}" data-swap="webhook-form" data-keep-url>{}</a></div>{}</div>)",
        Link(input ? "/notifications?tab=webhooks" : "/notifications?tab=webhooks&open=new"), input ? "閉じる" : "エンドポイント登録", panel);
}

Html webhookList(const Json& webhooks) {
    Html rows;
    for (const auto& webhook : webhooks.items()) {
        const auto& id = webhook.at("id").as_string();
        const auto& last = webhook.at("lastDeliveredAt").as_string();
        const bool active = webhook.at("isActive").as_bool();
        Html events;
        for (const auto& event : webhook.at("events").items()) events += html(R"(<span class="event-name">{}</span>)", eventLabel(event.as_string()));
        rows += html(R"(<tr><td class="webhook-url">{}</td><td><div class="event-names">{}</div></td><td><span class="badge {}">{}</span></td><td>{}</td><td class="moment">{}</td>
<td><div class="row-actions"><form method="post" action="/notifications/webhooks/{}/rotate" data-swap="notifications-message webhook-secret"><button class="small">Rotate</button></form>
<form method="post" action="/notifications/webhooks/{}/delete" data-swap="notifications-message webhook-list"><button class="danger small">Delete</button></form></div></td></tr>)",
            webhook.at("url").as_string(), events, active ? "green" : "red", active ? "Active" : "Disabled",
            static_cast<int>(webhook.at("failCount").as_number()), last.empty() ? "—" : momentOf(last), id, id);
    }
    if (rows.empty()) return html(R"(<div id="webhook-list"><div class="empty-state"><p>登録済みエンドポイントがありません</p></div></div>)");
    return html(R"(<div id="webhook-list" class="wide"><table class="table"><thead><tr><th>URL</th><th>Events</th><th>Status</th><th>Failures</th><th>Last Delivery</th><th></th></tr></thead><tbody>{}</tbody></table></div>)", rows);
}

Html templateForm(const std::optional<Json>& input, const std::string& id) {
    if (!input) return html(R"(<div id="template-form"><div class="toolbar"><a class="button primary" role="button" href="/notifications?tab=templates&amp;open=new" data-swap="template-form" data-keep-url>テンプレート作成</a></div></div>)");
    const auto text = [&](std::string_view name) -> const std::string& { return input->at(name).as_string(); };
    const auto& chosen = text("event");
    Html events = html(R"(<option value="">選択してください</option><option value="*" {}>* (全イベント)</option>)", selected(chosen == "*"));
    bool listed = chosen.empty() || chosen == "*";
    for (const auto& group : event_groups) {
        Html names;
        for (const auto& [name, label] : group.events) {
            listed = listed || chosen == name;
            names += html(R"(<option value="{}" {}>{}</option>)", name, selected(chosen == name), label);
        }
        events += html(R"(<optgroup label="{}">{}</optgroup>)", group.label, names);
    }
    // An event that only the API knows must survive an edit of the words.
    if (!listed) events += html(R"(<option value="{}" selected>{}</option>)", chosen, chosen);
    const auto& platform = text("platform");
    auto targets = options(platforms, platform);
    if (!platform.empty() && labelOf(platforms, platform).empty()) targets += html(R"(<option value="{}" selected>{}</option>)", platform, platform);
    const Html cancel = id.empty() ? Html() : html(R"(<a class="button" role="button" href="/notifications?tab=templates" data-swap="template-form" data-keep-url>キャンセル</a>)");
    return html(R"html(<div id="template-form"><div class="toolbar"><a class="button primary" role="button" href="/notifications?tab=templates" data-swap="template-form" data-keep-url>閉じる</a></div>
<form class="card template-form" method="post" action="{}" data-draft data-swap="notifications-message template-form template-list"><h3>{}</h3>
<div class="halves"><label class="form-group"><span>対象イベント</span><select name="event" required>{}</select></label>
<label class="form-group"><span>対象プラットフォーム</span><select name="platform">{}</select></label></div>
<label class="form-group"><span>タイトル <small>({}, {}, {} 等の変数使用可)</small></span><input type="text" name="title" placeholder="予約「{}」が作成されました" value="{}" required></label>
<label class="form-group"><span>本文 <small>({} で変数展開)</small></span><textarea name="body" rows="4" placeholder="{}" required>
{}</textarea></label>
<div class="template-code"><label><input type="checkbox" name="useCodeBlock" value="1" {}>コードブロックを使用</label>
<input type="text" name="codeBlockLang" aria-label="コードブロックの言語" placeholder="言語 (例: json, text)" value="{}"></div>
<button class="primary">{}</button> {}</form></div>)html", Link(id.empty() ? "/notifications/templates" : "/notifications/templates/" + portus::percent_encode_component(id)),
        id.empty() ? "テンプレート作成" : "テンプレート編集", events, targets, "{title}", "{day}", "{period}", "{title}", text("title"), "{variable}",
        "{day} {period}限 - {room}", text("body"), checked(input->at("useCodeBlock").as_bool()), text("codeBlockLang"), id.empty() ? "作成" : "更新", cancel);
}

Html templateList(const Json& templates) {
    Html rows;
    for (const auto& entry : templates.items()) {
        const auto& id = entry.at("id").as_string();
        const auto& language = entry.at("codeBlockLang").as_string();
        rows += html(R"(<tr><td><span class="badge purple">{}</span></td><td><span class="badge blue">{}</span></td><td>{}</td><td>{}</td>
<td><div class="row-actions"><a class="button small" role="button" href="/notifications?tab=templates&amp;edit={}" data-swap="notifications-message template-form" data-keep-url>編集</a>{}</div></td></tr>)",
            eventLabel(entry.at("event").as_string()), entry.at("platform").as_string(), entry.at("title").as_string(),
            entry.at("useCodeBlock").as_bool() ? html(R"(<span class="badge green">{}</span>)", language.empty() ? "plain" : language) : html(R"(<span class="moment">—</span>)"), id,
            entry.at("isDefault").as_bool() ? Html() : html(R"(<form method="post" action="/notifications/templates/{}/delete" data-swap="notifications-message template-list"><button class="danger small">削除</button></form>)", id));
    }
    if (rows.empty()) return html(R"(<div id="template-list"><div class="empty-state"><p>カスタムテンプレートがありません。デフォルトのテンプレートが使用されます。</p></div></div>)");
    return html(R"(<div id="template-list" class="wide"><table class="table"><thead><tr><th>イベント</th><th>プラットフォーム</th><th>タイトル</th><th>コードブロック</th><th></th></tr></thead><tbody>{}</tbody></table></div>)", rows);
}

portus::Reply render(const Screen& screen, View view) {
    const auto read = [&](std::string_view part, const std::string& address, std::string_view key) {
        if (!screen.wants("notifications-tab") && !screen.wants(part)) return Json();
        auto answer = screen.get(address);
        if (!answer.error.empty() && view.error.empty()) { view.error = answer.error; view.status = answer.status; }
        return answer.body.at(key);
    };
    Html tab;
    if (view.tab == "webhooks") {
        const auto list = webhookList(read("webhook-list", "/api/m5/webhooks", "webhooks"));
        tab = html(R"({}<p class="note">Actio からのテスト送信は提供していません。</p>{})", webhookForm(view.input), list);
    } else if (view.tab == "templates") {
        const auto list = templateList(read("template-list", "/api/m5/templates", "templates"));
        tab = html("{}{}", templateForm(view.input, view.id), list);
    } else {
        tab = history(read("notifications-tab", "/api/m5/notifications/history", "notifications"));
    }
    return screen.show({"通知", "/notifications", addressOf(view.tab), "notifications.css", html(R"(<div>
<div class="page-header"><div class="page-title"><h1>通知 &amp; Webhook管理</h1>{}</div><p>通知履歴、エンドポイント管理、テンプレート設定</p></div>
{}{}{}<div id="notifications-tab">{}</div></div>)", helpButton(screen.call.principal, "/notifications"), message("notifications-message", view.error.empty() ? view.notice : view.error, !view.error.empty()), secretBox(view.secret), tabRow(view.tab), tab), view.status});
}

portus::Reply index(Screen& screen) {
    View view;
    for (const auto& [value, label] : tabs) if (screen.field("tab") == value) view.tab = value;
    view.notice = labelOf(notices, screen.field("notice"));
    if (const auto id = screen.field("edit"); view.tab == "templates" && !id.empty()) {
        auto answer = screen.get("/api/m5/templates/" + portus::percent_encode_component(id));
        if (answer.error.empty()) { view.input = answer.body.at("template"); view.id = id; }
        else { view.error = answer.error; view.status = answer.status; }
    } else if (view.tab != "history" && screen.field("open") == "new") {
        view.input = Json::object({{"platform", "all"}});
    }
    return render(screen, std::move(view));
}

portus::Reply finish(const Screen& screen, const Answer& answer, std::string_view tab, std::string_view notice) {
    if (answer.error.empty()) return Screen::go(withQuery(addressOf(tab), "notice", notice));
    return render(screen, {.tab = tab, .error = answer.error, .status = answer.status});
}

std::string itemPath(const Screen& screen, std::string_view kind) {
    return "/api/m5/" + std::string(kind) + '/' + portus::percent_encode_component(screen.call.param("id"));
}

// The secret is shown once, in the answer itself: it never enters an address, a cookie or the history.
portus::Reply addWebhook(Screen& screen) {
    auto events = Json::array();
    for (const auto& group : event_groups)
        for (const auto& [name, label] : group.events)
            if (!screen.field("event:" + std::string(name)).empty()) events.push_back(name);
    auto input = Json::object({{"url", screen.field("url")}, {"events", std::move(events)}});
    const auto answer = input.at("url").as_string().empty() ? Answer{{}, "Webhook URL を入力してください", 400}
                                                             : screen.send("POST", "/api/m5/webhooks", input);
    if (!answer.error.empty()) return render(screen, {.tab = "webhooks", .error = answer.error, .input = std::move(input), .status = answer.status});
    return render(screen, {.tab = "webhooks", .notice = "エンドポイントを登録しました。Secretを保存してください！", .secret = answer.body.at("secret").as_string()});
}

portus::Reply rotate(Screen& screen) {
    const auto answer = screen.send("POST", itemPath(screen, "webhooks") + "/rotate-secret", Json::object());
    if (!answer.error.empty()) return finish(screen, answer, "webhooks", "");
    return render(screen, {.tab = "webhooks", .notice = "Secretをローテーションしました", .secret = answer.body.at("secret").as_string()});
}

portus::Reply saveTemplate(Screen& screen) {
    const auto id = screen.call.request.params.find("id") ? screen.call.param("id") : std::string();
    const auto language = screen.field("codeBlockLang");
    auto input = Json::object({{"event", screen.field("event")}, {"platform", screen.field("platform")}, {"title", screen.field("title")},
        {"body", screen.field("body")}, {"useCodeBlock", !screen.field("useCodeBlock").empty()}, {"codeBlockLang", language.empty() ? Json() : Json(language)}});
    const bool complete = !input.at("event").as_string().empty() && !input.at("title").as_string().empty() && !input.at("body").as_string().empty();
    const auto answer = !complete ? Answer{{}, "対象イベント、タイトル、本文を入力してください", 400}
        : id.empty() ? screen.send("POST", "/api/m5/templates", input) : screen.send("PUT", itemPath(screen, "templates"), input);
    if (answer.error.empty()) return finish(screen, answer, "templates", id.empty() ? "template-created" : "template-updated");
    return render(screen, {.tab = "templates", .error = answer.error, .input = std::move(input), .id = id, .status = answer.status});
}
}

void addNotificationScreens(Screens& screens) {
    screens.get("/notifications", index);
    screens.post("/notifications/{id}/read", [](Screen& screen) {
        return finish(screen, screen.send("POST", itemPath(screen, "notifications") + "/read", Json::object()), "history", "");
    });
    screens.post("/notifications/{id}/delete", [](Screen& screen) {
        return finish(screen, screen.send("DELETE", itemPath(screen, "notifications"), Json::object()), "history", "notice-deleted");
    });
    screens.post("/notifications/webhooks", addWebhook);
    screens.post("/notifications/webhooks/{id}/rotate", rotate);
    screens.post("/notifications/webhooks/{id}/delete", [](Screen& screen) {
        return finish(screen, screen.send("DELETE", itemPath(screen, "webhooks"), Json::object()), "webhooks", "webhook-deleted");
    });
    screens.post("/notifications/templates", saveTemplate);
    screens.post("/notifications/templates/{id}", saveTemplate);
    screens.post("/notifications/templates/{id}/delete", [](Screen& screen) {
        return finish(screen, screen.send("DELETE", itemPath(screen, "templates"), Json::object()), "templates", "template-deleted");
    });
}
}
