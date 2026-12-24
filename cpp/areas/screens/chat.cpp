// Domain: web-frontend
// /tasks/chat: how a team's chat is connected, what came in as a backlog request, the conversations and the deliveries.
#include <algorithm>
#include <array>
#include "portus/text.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using portus::Json;
constexpr int page_size = 50;

// What the reader looks at. All of it stands in the address, so that reloading keeps it.
struct Place {
    std::string team, channel, q;
    int offset = 0;

    static Place read(const Json& query) {
        Place place{query.at("teamId").as_string(), query.at("channel").as_string(), query.at("q").as_string(), 0};
        const auto& offset = query.at("offset").as_string();
        if (!offset.empty() && offset.size() < 8 && std::ranges::all_of(offset, [](char c) { return c >= '0' && c <= '9'; }))
            place.offset = std::stoi(offset);
        return place.team.empty() ? Place{} : place;
    }
    std::string address() const {
        auto at = withQuery("/tasks/chat", "teamId", team);
        if (channel.empty()) return at;
        return withQuery(withQuery(withQuery(at, "channel", channel), "q", q), "offset", offset ? std::to_string(offset) : "");
    }
    Place from(int start) const {
        Place moved = *this;
        moved.offset = std::max(0, start);
        return moved;
    }
};

std::string pathTo(const std::string& team, std::string_view rest) {
    return "/api/teams/" + portus::percent_encode_component(team) + "/chat" + std::string(rest);
}

// One form's outcome, shown beside that form: a refusal, or that it went through.
struct Outcome {
    std::string form, error;
    int status = 200;
};

struct View {
    const Screen& screen;
    Place place;
    Outcome outcome;
    // The form that the outcome belongs to may be gone, for example when someone else was faster.
    mutable bool shown = false;

    bool about(std::string_view form) const { return outcome.form == form; }
    bool refused(std::string_view form) const { return about(form) && !outcome.error.empty(); }
    Html said(std::string_view form, std::string_view done = {}) const {
        if (!about(form)) return {};
        shown = true;
        if (!outcome.error.empty()) return html(R"(<p role="alert">{}</p>)", outcome.error);
        return done.empty() ? Html() : html(R"(<p role="status">{}</p>)", done);
    }
    // What the reader typed before a refusal, otherwise what is stored.
    std::string value(std::string_view form, std::string_view name, const std::string& stored) const {
        return refused(form) ? screen.field(name) : stored;
    }
    Html back() const { return html(R"(<input type="hidden" name="return" value="{}">)", place.address()); }
};

Html option(std::string_view value, std::string_view label, std::string_view chosen) {
    return html(R"(<option value="{}" {}>{}</option>)", value, selected(value == chosen), label);
}

Html teamParts(const View& view, const Json& teams) {
    Html choices = option("", "選択してください", view.place.team);
    for (const auto& team : teams.items()) {
        const auto &id = team.at("id").as_string(), &name = team.at("name").as_string();
        choices += option(id, team.at("name").is_null() ? id : name, view.place.team);
    }
    return html(R"html(<form class="chat-choice" action="/tasks/chat" data-swap="chat-page"><label>チーム<select id="chat-team" name="teamId" data-auto>{}</select></label><noscript><button>表示</button></noscript></form>
<details id="chat-new-team" {}><summary>Ccを使わずチームを作成</summary><form method="post" action="/tasks/chat/team" data-swap="chat-page">{}
<label>チーム名<input required name="name" value="{}"></label><button>作成</button>{}</form></details>)html",
        choices, open(view.refused("team")), view.back(), view.value("team", "name", ""), view.said("team"));
}

Html commands(const View& view, const Json& state) {
    if (!state.at("canManage").as_bool() || state.at("mode") != Json("discord")) return {};
    return html(R"html(<details id="chat-commands-form" {}><summary>Discordコマンドを登録</summary><p>Botのシークレット参照名に <code>_PUBLIC_KEY</code> を付けた設定へDiscordの公開鍵を保存し、Developer Portalでこの公開HTTPSパスをInteractions Endpointに設定してください: <code>/api/chat/commands/discord/{}/interactions</code>。ローカル専用の配備では外部から到達できません。</p>
<form class="chat-choice" method="post" action="/tasks/chat/{}/commands" data-swap="chat-message chat-commands">{}<button>追加コマンドを登録</button></form>{}</details>)html",
        open(view.about("commands")), view.place.team, view.place.team, view.back(), view.said("commands", "コマンドを登録しました"));
}

Html connectionForm(const View& view, const Json& stored) {
    struct Field { std::string_view name, label, usual; bool required; };
    static constexpr std::array<Field, 7> fields{{{"workspaceId", "サーバー／ワークスペースID", "", true},
        {"backlogChannelId", "受付チャンネルID", "", true}, {"categoryId", "作成先カテゴリID", "", false},
        {"archiveCategoryId", "保管カテゴリID", "", false}, {"tokenRef", "Botシークレット参照名", "", false},
        {"dailyAt", "朝サマリの時刻", "09:00", true}, {"timezone", "タイムゾーン", "Asia/Tokyo", true}}};
    const auto value = [&](std::string_view name, std::string_view usual) {
        return view.value("connection", name, stored.is_null() ? std::string(usual) : stored.at(name).as_string());
    };
    Html inputs;
    for (const auto& field : fields)
        inputs += html(R"(<label>{}<input name="{}" value="{}" {}></label>)", field.label, field.name, value(field.name, field.usual),
            Flag("required")(field.required));
    const auto platform = value("platform", "discord");
    const bool enabled = view.refused("connection") ? !view.screen.field("enabled").empty() : stored.at("enabled").as_bool();
    // The revision that was read with these values goes back with them, so a change in between is noticed.
    const auto revision = view.value("connection", "revision", stored.is_null() ? "0" : stored.at("revision").dump());
    return html(R"html(<form method="post" action="/tasks/chat/{}/connection" data-draft data-swap="chat-message chat-connection">{}<input type="hidden" name="revision" value="{}">
<h2>チャット接続</h2><p>通常チャンネルを指定してください。初回接続は管理者が設定します。Botの秘密値は配備設定に保存し、ここには参照名を入力します。</p>
<label>接続先 <select name="platform">{}{}</select></label>
{}
<label><input type="checkbox" name="enabled" value="1" {}>受付・投稿を有効にする</label>
<p>「議論に乗る」はチャンネル／スレッドごとに設定します。通常の会話はバックログ登録されません。</p>
<button>保存</button>{}</form>)html", view.place.team, view.back(), revision, option("discord", "Discord", platform),
        option("slack", "Slack（Cc経由）", platform), inputs, checked(enabled), view.said("connection", "保存しました"));
}

Html projectForm(const View& view) {
    return html(R"html(<details id="chat-new-project" {}><summary>このチームにプロジェクトを登録</summary><form method="post" action="/tasks/chat/{}/project" data-draft data-swap="chat-message chat-project">{}
<label>コード<input required name="code" value="{}"></label><label>名前<input required name="name" value="{}"></label><button>登録</button>{}</form></details>)html",
        open(view.about("project")), view.place.team, view.back(), view.value("project", "code", ""), view.value("project", "name", ""),
        view.said("project", "プロジェクトを登録しました"));
}

Html connectionParts(const View& view, const Json& state) {
    Html health;
    for (const char* list : {"health", "discussionHealth"}) {
        for (const auto& entry : state.at(list).items()) {
            const auto& error = entry.at("error").as_string();
            if (!error.empty()) health += html(R"(<p role="status">{}（{}）</p>)", error, japanTime(entry.at("at").as_string()));
        }
    }
    const bool manages = state.at("canManage").as_bool();
    const auto& connections = state.at("connections").items();
    return html(R"(<p>接続経路: {} ／ Di: {}</p><div id="chat-commands">{}</div>{}<div id="chat-connection">{}</div><div id="chat-project">{}</div>)",
        state.at("mode") == Json("concordia") ? "Cc経由" : "Discord Bot直接",
        state.at("diConfigured").as_bool() ? "設定あり" : "未設定", commands(view, state), health,
        manages ? connectionForm(view, connections.empty() ? Json() : connections.front()) : Html(), manages ? projectForm(view) : Html());
}

Html intakeForm(const View& view, const Json& intake) {
    const auto& id = intake.at("id").as_string();
    const auto form = "intake " + id;
    const auto& review = intake.at("review");
    std::string acceptance;
    for (const auto& line : review.at("acceptance").items()) acceptance += (acceptance.empty() ? "" : "\n") + line.as_string();
    Html areas;
    const auto area = [&](std::string_view name, std::string_view label, const std::string& stored) {
        // A line break right after <textarea> is not part of its text.
        areas += html(R"(<label>{}<textarea required name="{}">
{}</textarea></label>)", label, name, view.value(form, name, stored));
    };
    area("title", "タイトル", review.at("title").as_string());
    area("purpose", "目的", review.at("purpose").as_string());
    area("change", "変更内容・範囲", review.at("change").as_string());
    area("acceptance", "完了条件（1行に1項目）", acceptance);
    area("reviewNote", "不足事項・懸念を確認した判断理由", "");
    return html(R"(<form method="post" action="/tasks/chat/{}/intakes/{}" data-draft data-swap="chat-message chat-intake-{} chat-delivery">{}<input type="hidden" name="revision" value="{}">{}<button {}>内容を確認してバックログ登録</button>{}</form>)",
        view.place.team, id, id, view.back(), view.value(form, "revision", intake.at("revision").dump()), areas,
        disabled(intake.at("sourceDeleted").as_bool()), view.said(form));
}

Html intakes(const View& view, const Json& state) {
    Html rows;
    for (const auto& intake : state.at("intakes").items()) {
        const auto& id = intake.at("id").as_string();
        const auto& review = intake.at("review");
        Html more, notes;
        if (const auto& error = intake.at("reviewError").as_string(); !error.empty()) more += html(R"(<p role="status">{}</p>)", error);
        for (const char* list : {"questions", "concerns"})
            for (const auto& line : review.at(list).items()) notes += html("<li>{}</li>", line.as_string());
        if (!review.is_null()) more += html("<ul>{}</ul>", notes);
        if (const auto& task = intake.at("taskId").as_string(); !task.empty()) more += html("<p>登録済み: {}</p>", task);
        else if (state.at("canManage").as_bool()) more += intakeForm(view, intake);
        rows += html(R"(<div id="chat-intake-{}"><details id="intake-{}" {}><summary>{} — {}</summary><pre>
{}</pre>{}</details></div>)", id, id, open(view.about("intake " + id)), review.is_null() ? id.substr(0, 8) : review.at("title").as_string(),
            intake.at("state").as_string(),
            intake.at("sourceDeleted").as_bool() ? "元投稿は削除されています" : intake.at("content").as_string(), more);
    }
    if (rows.empty()) rows = html("<p>受付はありません。</p>");
    return html(R"(<section id="chat-intakes"><h2>受付と内容確認</h2>{}</section>)", rows);
}

Html message(const Json& entry) {
    const bool gone = entry.at("deleted").as_bool();
    Html files;
    if (!gone) for (const auto& file : entry.at("attachments").items())
        files += html(R"(<p><a href="{}" target="_blank" rel="noreferrer">添付: {}</a></p>)", Link(file.at("url").as_string()), file.at("name").as_string());
    return html(R"(<article><small>{} · {}{}</small><pre>
{}</pre><a href="{}" target="_blank" rel="noreferrer">元投稿</a>{}</article>)", entry.at("bot").as_bool() ? "Bot" : "参加者",
        japanTime(entry.at("occurredAt").as_string()), entry.at("editedAt").as_string().empty() ? "" : "（編集済み）",
        gone ? "削除済み" : entry.at("content").as_string(), Link(entry.at("url").as_string()), files);
}

Html turn(const Place& to, std::string_view label, bool possible) {
    return possible ? html(R"(<a class="button" role="button" href="{}" data-swap="chat-message chat-log">{}</a>)", Link(to.address()), label)
                    : html(R"(<button type="button" disabled>{}</button>)", label);
}

Html conversation(const View& view, const Json& state, const Json& log) {
    const auto& place = view.place;
    Html choices = option("", "選択してください", place.channel), discussion, search, rows;
    bool listed = place.channel.empty();
    for (const auto& channel : state.at("channels").items()) {
        const auto& id = channel.at("id").as_string();
        listed = listed || id == place.channel;
        choices += option(id, (channel.at("parentId").as_string().empty() ? "チャンネル: " : "スレッド: ") + id, place.channel);
    }
    if (!listed) choices += option(place.channel, place.channel, place.channel);
    if (!place.channel.empty()) {
        if (state.at("canManage").as_bool()) {
            Json setting;
            for (const auto& one : state.at("discussionSettings").items()) if (one.at("channelId") == Json(place.channel)) setting = one;
            // The box belongs to the form below, because a form cannot stand inside another one.
            discussion = html(R"(<label><input type="checkbox" form="chat-discussion" name="enabled" value="1" data-auto {}>議論に乗る</label><noscript><button form="chat-discussion">変更</button></noscript>)",
                checked(setting.at("enabled").as_bool()));
            rows = html(R"(<form id="chat-discussion" hidden method="post" action="/tasks/chat/{}/discussion/{}" data-swap="chat-message chat-log">{}<input type="hidden" name="revision" value="{}"></form>)",
                place.team, place.channel, view.back(), setting.is_null() ? "0" : setting.at("revision").dump());
        }
        search = html(R"(<label>ログ検索<input id="chat-q" name="q" value="{}"></label><button>検索</button>)", place.q);
        rows += view.said("discussion");
        const auto& cursor = log.at("cursor");
        rows += html("<p>{} {}</p>", cursor.at("complete").as_bool() ? "取込済み" : "取込途中・未確認",
            cursor.is_null() ? std::string() : japanTime(cursor.at("at").as_string()));
        for (const auto& entry : log.at("messages").items()) rows += message(entry);
        rows += turn(place.from(place.offset - page_size), "前へ", place.offset > 0);
        rows += turn(place.from(place.offset + page_size), "次へ", place.offset + page_size < log.at("total").as_number());
    }
    return html(R"html(<section id="chat-log"><h2>会話ログ・議論参加</h2><p>「議論に乗る」は既定OFFです。ONにすると新しい人間の投稿をDiが読み、必要なときだけ発言します。</p>
<form class="chat-choice" action="/tasks/chat" data-swap="chat-message chat-log"><input type="hidden" name="teamId" value="{}">
<label>チャンネル／スレッド<select id="chat-channel" name="channel" data-auto>{}</select></label><noscript><button>表示</button></noscript>{}{}</form>
{}</section>)html", place.team, choices, discussion, search, rows);
}

Html deliveries(const View& view, const Json& state) {
    Html rows;
    for (const auto& surface : state.at("surfaces").items())
        rows += html("<p>{}: {} ／ ログ{}</p>", surface.at("sprintId").as_string(), surface.at("state").as_string(),
            surface.at("logCaughtUp").as_bool() ? "取込済み" : "取込待ち");
    for (const auto& operation : state.at("outbox").items()) {
        const auto &id = operation.at("id").as_string(), &now = operation.at("state").as_string();
        const auto form = "retry " + id;
        Html retry;
        if (state.at("canManage").as_bool() && (now == "unknown" || now == "failed"))
            retry = html(R"html(<details id="chat-retry-{}" {}><summary>外部状態を確認して再送を許可</summary><form method="post" action="/tasks/chat/{}/outbox/{}" data-draft data-swap="chat-message chat-delivery">{}<input type="hidden" name="expectedState" value="{}">
<p>結果不明の操作には二重投稿の可能性があります。Discord／Slackの投稿・チャンネルを確認してください。議論の発言案は再送できません。</p>
<label><input type="checkbox" name="checked" value="1" required {}>外部の状態を確認し、再送が必要と判断しました</label>
<label>確認内容・理由<textarea required name="reason">
{}</textarea></label><button>再送を許可</button>{}</form></details>)html", id, open(view.about(form)), view.place.team, id, view.back(), now,
                checked(view.refused(form) && !view.screen.field("checked").empty()), view.value(form, "reason", ""), view.said(form));
        rows += html("<div><p>{}: {} {}</p>{}</div>", operation.at("kind").as_string(), now, operation.at("error").as_string(), retry);
    }
    return html(R"(<section id="chat-delivery"><h2>スプリント保管と配送</h2>{}<p>Discordの保管は書込停止とカテゴリ移動です。管理者権限による操作は例外です。</p><a class="button" role="button" href="{}" data-swap="chat-page">最新状態を取得</a></section>)",
        rows, Link(view.place.address()));
}

portus::Reply render(const Screen& screen, Place place, Outcome outcome = {}) {
    View view{screen, std::move(place), std::move(outcome)};
    const auto wants = [&](std::string_view part) { return screen.wants("chat-page") || screen.wants(part); };
    std::string error;
    int status = view.outcome.status;
    const auto read = [&](const std::string& target) {
        auto answer = screen.get(target);
        if (!answer.error.empty() && error.empty()) {
            error = answer.error;
            if (status < 400) status = answer.status;
        }
        return answer.error.empty() ? std::move(answer.body) : Json();
    };
    Json teams, state, log;
    if (screen.wants("chat-page")) teams = read("/api/teams").at("teams");
    if (!view.place.team.empty()) state = read(pathTo(view.place.team, "/state"));
    if (!state.is_null() && !view.place.channel.empty() && wants("chat-log"))
        log = read(withQuery(pathTo(view.place.team, "/logs/" + portus::percent_encode_component(view.place.channel))
            + "?offset=" + std::to_string(view.place.offset), "q", view.place.q));
    const auto top = teamParts(view, teams);
    Html parts;
    if (!state.is_null()) {
        parts = connectionParts(view, state);
        parts += intakes(view, state);
        parts += conversation(view, state, log);
        parts += deliveries(view, state);
    }
    if (error.empty() && !view.shown) error = view.outcome.error;
    const auto alert = error.empty() ? Html() : html(R"(<p role="alert">{}</p>)", error);
    const auto body = html(R"html(<div id="chat-page" class="chat-planning"><h1>チャットとバックログ</h1>
<p><a href="{}">スプリント計画・レビュー・振り返りへ</a></p>
<p>受付チャンネルでは <code>++バックログ追加 内容</code>、<code>@Bot バックログ追加 内容</code>、登録済みの <code>/backlog add</code> が使えます。元投稿への返信で <code>++バックログ</code>、コマンドのメッセージリンク指定、投稿メニューの「バックログに追加」も使えます。同じ受付チャンネルの投稿を指定してください。受付結果は公開し、不足事項への補足は確認スレッドで受け付けます。通常の会話は登録しません。</p>
{}<div id="chat-message">{}</div>{}</div>)html", Link(withQuery("/tasks/planning", "teamId", view.place.team)), top, alert, parts);
    return screen.show({"チャットとバックログ", "/tasks", view.place.address(), "chat.css", body, status});
}

// ---- Changes ----

Json number(const std::string& text) {
    const auto value = portus::js_number(text);
    return text.empty() || !value ? Json() : Json(*value);
}

// Browsers send CRLF from a form without JavaScript; the API stores what a script would have sent.
std::string typed(const Screen& screen, std::string_view name) {
    auto text = screen.field(name);
    std::erase(text, '\r');
    return text;
}

Place placeOf(const Screen& screen) {
    const auto back = screen.returnTo("/tasks/chat");
    const auto query = back.find('?');
    auto place = Place::read(query == std::string::npos ? Json::object() : portus::parse_query_string(back.substr(query + 1)));
    if (screen.call.request.params.find("team") && place.team != screen.call.param("team")) {
        place = {};
        place.team = screen.call.param("team");
    }
    return place;
}

portus::Reply finish(const Screen& screen, const std::string& form, const Answer& answer) {
    const auto place = placeOf(screen);
    if (!answer.error.empty()) return render(screen, place, {form, answer.error, answer.status});
    return Screen::go(withQuery(place.address(), "notice", form == "connection" || form == "project" || form == "commands" ? form : ""));
}

portus::Reply index(Screen& screen) {
    const auto notice = screen.field("notice");
    const bool known = notice == "connection" || notice == "project" || notice == "commands";
    return render(screen, Place::read(screen.call.request.query), {known ? notice : std::string(), {}, 200});
}

portus::Reply createTeam(Screen& screen) {
    const auto answer = screen.send("POST", "/api/teams/chat/local-team", Json::object({{"name", screen.field("name")}}));
    if (!answer.error.empty()) return finish(screen, "team", answer);
    Place made;
    made.team = answer.body.at("id").as_string();
    return Screen::go(made.address());
}

portus::Reply saveConnection(Screen& screen) {
    auto connection = Json::object();
    for (const char* name : {"platform", "workspaceId", "backlogChannelId", "categoryId", "archiveCategoryId", "tokenRef", "dailyAt", "timezone"})
        if (auto value = screen.field(name); !value.empty()) connection.set(name, std::move(value));
    connection.set("enabled", !screen.field("enabled").empty());
    connection.set("joinDiscussion", false);
    return finish(screen, "connection", screen.send("PUT", pathTo(screen.call.param("team"), "/connection"),
        Json::object({{"revision", number(screen.field("revision"))}, {"connection", connection}})));
}

portus::Reply confirmIntake(Screen& screen) {
    auto acceptance = Json::array();
    for (const auto& line : portus::split(typed(screen, "acceptance"), '\n'))
        if (const auto text = portus::ecma_trim(line); !text.empty()) acceptance.push_back(text);
    const auto id = screen.call.param("id");
    return finish(screen, "intake " + id, screen.send("POST",
        pathTo(screen.call.param("team"), "/intakes/" + portus::percent_encode_component(id) + "/confirm"),
        Json::object({{"title", typed(screen, "title")}, {"purpose", typed(screen, "purpose")}, {"change", typed(screen, "change")},
            {"acceptance", acceptance}, {"reviewNote", typed(screen, "reviewNote")}, {"revision", number(screen.field("revision"))}})));
}

portus::Reply retryDelivery(Screen& screen) {
    const auto id = screen.call.param("id");
    return finish(screen, "retry " + id, screen.send("POST",
        pathTo(screen.call.param("team"), "/outbox/" + portus::percent_encode_component(id) + "/retry"),
        Json::object({{"expectedState", screen.field("expectedState")}, {"checkedExternalState", !screen.field("checked").empty()},
            {"reason", typed(screen, "reason")}})));
}
}

void addChatScreens(Screens& screens) {
    screens.get("/tasks/chat", index);
    screens.post("/tasks/chat/team", createTeam);
    screens.post("/tasks/chat/{team}/connection", saveConnection);
    screens.post("/tasks/chat/{team}/commands", [](Screen& screen) {
        return finish(screen, "commands", screen.send("POST", pathTo(screen.call.param("team"), "/commands"), Json::object()));
    });
    screens.post("/tasks/chat/{team}/project", [](Screen& screen) {
        return finish(screen, "project", screen.send("POST", "/api/teams/chat/local-project", Json::object({{"code", screen.field("code")},
            {"name", screen.field("name")}, {"teamIds", Json::array({screen.call.param("team")})}})));
    });
    screens.post("/tasks/chat/{team}/discussion/{channel}", [](Screen& screen) {
        return finish(screen, "discussion", screen.send("PUT",
            pathTo(screen.call.param("team"), "/discussion/" + portus::percent_encode_component(screen.call.param("channel"))),
            Json::object({{"enabled", !screen.field("enabled").empty()}, {"revision", number(screen.field("revision"))}})));
    });
    screens.post("/tasks/chat/{team}/intakes/{id}", confirmIntake);
    screens.post("/tasks/chat/{team}/outbox/{id}", retryDelivery);
}
}
