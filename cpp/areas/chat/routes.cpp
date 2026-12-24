// Domain: chat-integration
// The signed-in chat routes below /api/teams. Checks run in Node's order: membership, a person, leadership, body.
#include "routes.hpp"
#include <algorithm>
#include <array>
#include "access.hpp"
#include "discord_commands.hpp"
#include "discord_transport.hpp"
#include "discussion.hpp"
#include "input.hpp"
#include "intake_store.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "providers.hpp"
#include "setup_store.hpp"
#include "text.hpp"
#include "write_input.hpp"

namespace actio::chat {
namespace {
using portus::Json;
using portus::Reply;
constexpr std::size_t body_limit = 160'000;
constexpr const char* need_person = "人間のログインが必要です";

Reply unavailable() { return privateJson(Json::object({{"error", "チャット処理を完了できませんでした"}}), 503); }

// Every failure without its own answer is 503 with one sentence, so nothing internal is shown.
HttpHandler guarded(HttpHandler handler) {
    return [handler = std::move(handler)](HttpCall& call) {
        try {
            return handler(call);
        } catch (const ChatError& error) {
            return privateJson(Json::object({{"error", error.what()}}), error.status);
        } catch (const InvalidInput&) {
            return privateJson(Json::object({{"error", "入力内容を確認してください"}}), 400);
        } catch (const std::exception&) {
            return unavailable();
        }
    };
}

void requireLeader(const HttpCall& call) {
    if (!chatHuman(call.principal)) throw ChatError("人間のログインで操作してください", 403);
    if (call.teamRole != "leader" && call.teamRole != "admin") throw ChatError("Forbidden", 403);
}

Json list(std::vector<Json> rows) { return Json(std::move(rows)); }

bool visibilityBlocked(const std::vector<Json>& health) {
    return std::ranges::any_of(health, [](const Json& entry) { return truthy(entry.at("visibilityBlocked")); });
}

Reply createTeam(HttpCall& call) {
    if (!chatHuman(call.principal)) throw ChatError(need_person, 403);
    const auto body = parseBody(call.request.body);
    onlyKeys(body, {"name"});
    const auto name = requiredText(body.at("name"), 1, 200);
    Records records(call);
    return privateJson(Json::object({{"id", SetupStore(records).createTeam(name, call.principal.id, portus::now_ms())}}), 201);
}

bool projectCode(std::string_view code) {
    return !code.empty() && code.size() <= 60 && std::ranges::all_of(code, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

Reply createProject(HttpCall& call) {
    if (!chatHuman(call.principal)) throw ChatError(need_person, 403);
    const auto body = parseBody(call.request.body);
    onlyKeys(body, {"code", "name", "teamIds"});
    const auto& code = textAt(body, "code");
    const auto name = requiredText(body.at("name"), 1, 200);
    std::vector<std::string> teams;
    for (const auto& team : body.at("teamIds").items()) teams.push_back(team.as_string());
    if (!projectCode(code) || teams.empty() || teams.size() > 100 || std::ranges::find(teams, "") != teams.end())
        throw InvalidInput();
    Records records(call);
    return privateJson(Json::object({{"code", SetupStore(records).createProject(code, name, teams, call.principal.id,
                                                                                portus::now_ms())}}), 201);
}

// One consistent snapshot; Node reads each part in a transaction of its own.
Reply showState(HttpCall& call) {
    const auto team = call.param("teamId");
    const auto mode = chatMode(call.services);
    return Records(call).transaction(team, [&](Tx& tx) {
        const auto health = tx.newest(team, "health");
        const bool blocked = visibilityBlocked(health);
        std::vector<Json> intakes, channels;
        if (!blocked) {
            for (const auto& intake : tx.newest(team, "intake", 200)) {
                // The log is the source view, so a deleted source leaves no stale copy here.
                const bool deleted = truthy(tx.get(team, "message", textAt(intake, "messageId")).at("deleted"));
                intakes.push_back(deleted
                    ? with(intake, {{"content", ""}, {"review", nullptr}, {"sourceDeleted", true}}) : intake);
            }
            channels = tx.newest(team, "channel", 200);
        }
        auto outbox = Json::array();
        for (const auto& operation : tx.newest(team, "outbox", 200)) {
            if (operation.at("state") != "sent") outbox.push_back(Json::object({{"id", operation.at("id")},
                {"state", operation.at("state")}, {"kind", operation.at("payload").at("kind")},
                {"error", operation.at("lastError")}}));
        }
        return privateJson(Json::object({{"mode", mode}, {"connections", list(tx.newest(team, "connection"))},
            {"intakes", list(std::move(intakes))}, {"surfaces", list(tx.newest(team, "surface", 200))},
            {"channels", list(std::move(channels))},
            {"discussionSettings", list(tx.newest(team, "discussion-setting", 200))}, {"health", list(health)},
            {"discussionHealth", list(tx.newest(team, "discussion-health", 200))}, {"outbox", outbox},
            {"canManage", chatHuman(call.principal) && (call.teamRole == "leader" || call.teamRole == "admin")},
            {"diConfigured", discussionConfigured(call.services)}}));
    });
}

Reply showLog(HttpCall& call) {
    const auto team = call.param("teamId"), channel = call.param("channel");
    return Records(call).transaction(team, [&](Tx& tx) {
        if (visibilityBlocked(tx.newest(team, "health")))
            throw ChatError("接続先の閲覧権限を再確認するまでログを表示できません", 403);
        if (tx.get(team, "channel", channel).is_null()) throw ChatError("ログがありません", 404);
        const auto search = call.request.query_first("q").value_or("");
        const auto offset = toNumber(call.request.query_first("offset").value_or("0"));
        if (!offset || utf16Length(search) > 200) throw InvalidInput();
        const auto start = requiredInteger(*offset, 0);
        auto messages = conversation(tx, team, channel);
        std::erase_if(messages, [&](const Json& message) { return !textAt(message, "content").contains(search); });
        auto page = Json::array();
        for (auto i = static_cast<std::size_t>(start); i < messages.size() && page.items().size() < 50; ++i)
            page.push_back(messages[i]);
        return privateJson(Json::object({{"messages", page}, {"total", messages.size()},
                                         {"cursor", tx.get(team, "cursor", channel)}}));
    });
}

Reply registerCommands(HttpCall& call) {
    requireLeader(call);
    if (!chatAdministrator(call) || chatMode(call.services) != "discord")
        throw ChatError("独立Discord Botの管理者が登録してください", 403);
    const auto team = call.param("teamId");
    const auto connection = Records(call).get(team, "connection", "discord");
    const auto& reference = textAt(connection, "tokenRef");
    if (reference.empty() || call.services.setting(reference + "_PUBLIC_KEY").empty())
        throw ChatError("BotのPUBLIC_KEYとInteractions Endpointを設定してください", 400);
    call.releaseDb();
    const auto rest = DiscordRest::direct({call.services.fetch, call.request.disconnected},
                                          requiredSetting(call.services, reference));
    const auto application = rest.call("/oauth2/applications/@me");
    const auto expected = "/api/chat/commands/discord/" + textAt(connection, "teamId") + "/interactions";
    const auto& endpoint = textAt(application, "interactions_endpoint_url");
    portus::Url url;
    if (!endpoint.starts_with("https://")
        || (portus::parse_url(endpoint, url) && url.target.substr(0, url.target.find('?')) != expected))
        throw ChatError("Developer PortalのInteractions Endpointをこのチーム用に設定してください", 400);
    if (url.host.empty()) throw std::runtime_error("invalid interactions endpoint");
    const auto commands = backlogCommands();
    for (const auto& command : commands.items())
        rest.call("/applications/" + textAt(application, "id") + "/guilds/" + textAt(connection, "workspaceId") + "/commands",
                  "POST", command);
    return privateJson(Json::object({{"registered", true}, {"interactionPath", expected}}));
}

// Ask the provider before anything is saved, without holding a database lease.
void validateDestination(HttpCall& call, const Json& value, double revision) {
    call.releaseDb();
    const auto connection = with(value, {{"revision", revision}});
    chatProviders(call.services, connection, call.request.disconnected).transport->validate(connection);
}

Reply saveConnection(HttpCall& call) {
    requireLeader(call);
    const auto change = parseConnectionChange(call.request.body, 0);
    const auto value = with(change.connection, {{"teamId", call.param("teamId")}});
    Records records(call);
    // A leader must not pick another team's Bot credentials or destination.
    const auto prior = records.get(textAt(value, "teamId"), "connection", textAt(value, "platform"));
    if (!chatAdministrator(call) && (prior.is_null()
        || std::ranges::any_of(std::array{"tokenRef", "workspaceId", "backlogChannelId"},
                               [&](const char* key) { return prior.at(key) != value.at(key); })))
        throw ChatError("初回接続とBot・接続先の設定は管理者が行ってください", 403);
    if (value.at("enabled").as_bool()) validateDestination(call, value, change.revision);
    return privateJson(SetupStore(records).saveConnection(value, change.revision, portus::now_ms()));
}

Reply changeDestination(HttpCall& call) {
    requireLeader(call);
    if (!chatAdministrator(call)) throw ChatError("投稿先の変更は管理者が行ってください", 403);
    const auto change = parseConnectionChange(call.request.body, 1);
    if (change.connection.at("enabled").as_bool()) throw ChatError("停止状態で投稿先を変更してください", 400);
    const auto value = with(change.connection, {{"teamId", call.param("teamId")}});
    Records records(call);
    const auto prior = records.get(textAt(value, "teamId"), "connection", textAt(value, "platform"));
    if (prior.is_null() || prior.at("enabled").as_bool()) throw ChatError("既存の接続を先に停止してください");
    validateDestination(call, value, change.revision);
    return privateJson(SetupStore(records).changeDestination(value, change.revision, call.principal.id, portus::now_ms()));
}

Reply saveDiscussion(HttpCall& call) {
    requireLeader(call);
    const auto body = parseBody(call.request.body);
    onlyKeys(body, {"revision", "enabled"});
    const auto revision = requiredInteger(body.at("revision"), 0);
    const bool enabled = requiredFlag(body.at("enabled"));
    const auto team = call.param("teamId"), channel = call.param("channel");
    Records records(call);
    if (records.get(team, "channel", channel).is_null()) throw ChatError("管理対象のチャンネルを選択してください", 404);
    if (enabled && !discussionConfigured(call.services))
        throw ChatError("Diが未設定です。議論参加を有効にできません", 503);
    return privateJson(records.transaction(team, [&](Tx& tx) {
        const auto old = tx.get(team, "discussion-setting", channel);
        requireRevision(old.at("revision").as_number(), revision);
        const auto now = portus::now_ms();
        const auto& since = old.at("enabledAt");
        const bool starts = enabled && !old.at("enabled").as_bool();
        auto value = Json::object({{"channelId", channel}, {"enabled", enabled}, {"revision", revision + 1},
                                   {"enabledAt", starts || since.is_null() ? Json(portus::iso_time(now)) : since}});
        tx.put(team, "discussion-setting", channel, value, now);
        return value;
    }));
}

Reply confirmIntake(HttpCall& call) {
    requireLeader(call);
    const auto input = parseConfirmation(call.request.body);
    Records records(call);
    const auto task = IntakeStore(records).confirm(call.param("teamId"), call.param("id"), call.principal.id, input,
                                                   portus::now_ms(), !chatAdministrator(call));
    return privateJson(Json::object({{"taskId", task}}));
}

Reply retryDelivery(HttpCall& call) {
    requireLeader(call);
    const auto body = parseBody(call.request.body);
    onlyKeys(body, {"expectedState", "checkedExternalState", "reason"});
    const auto& expected = body.at("expectedState");
    if ((expected != "unknown" && expected != "failed") || body.at("checkedExternalState") != Json(true)) throw InvalidInput();
    const auto reason = requiredText(body.at("reason"), 1, 2000);
    const auto team = call.param("teamId"), id = call.param("id");
    const auto now = portus::now_ms();
    Records(call).transaction(team, [&](Tx& tx) {
        const auto operation = tx.get(team, "outbox", id);
        if (operation.is_null() || operation.at("state") != expected)
            throw ChatError("配送状態が変わりました。再読み込みしてください");
        if (!tx.get(team, "discussion-delivery", id).is_null())
            throw ChatError("議論の発言案は再送しません。新しい会話で再判断します");
        tx.put(team, "outbox-retry", id + ':' + portus::iso_time(now), Json::object({{"userId", call.principal.id},
            {"reason", reason}, {"previousState", operation.at("state")}}), now);
        tx.put(team, "outbox", id, with(operation, {{"state", "queued"}, {"lastError", nullptr}}), now, "queued");
    });
    return privateJson(Json::object({{"queued", true}}));
}
}

void addTeamRoutes(Area& area) {
    const auto first = area.routes.size();
    const RouteOptions options{std::chrono::seconds(8)};
    // Four Discord requests of up to 20 seconds each, or 35 through Concordia, before the last write.
    const RouteOptions remote{std::chrono::minutes(4)};
    const std::string base = "/api/teams/{teamId}/chat";
    area.route("POST", "/api/teams/chat/local-team", Guard::open(), guarded(createTeam), options);
    area.route("POST", "/api/teams/chat/local-project", Guard::open(), guarded(createProject), options);
    area.route("GET", base + "/state", Guard::teamMember(), guarded(showState), options);
    area.route("GET", base + "/logs/{channel}", Guard::teamMember(), guarded(showLog), options);
    area.route("POST", base + "/commands", Guard::teamMember(), guarded(registerCommands), remote);
    area.route("PUT", base + "/connection", Guard::teamMember(), guarded(saveConnection), remote);
    area.route("PUT", base + "/destination", Guard::teamMember(), guarded(changeDestination), remote);
    area.route("PUT", base + "/discussion/{channel}", Guard::teamMember(), guarded(saveDiscussion), options);
    area.route("POST", base + "/intakes/{id}/confirm", Guard::teamMember(), guarded(confirmIntake), options);
    area.route("POST", base + "/outbox/{id}/retry", Guard::teamMember(), guarded(retryDelivery), options);
    // Node's body limit throws into the router's own error handler, so an oversized body is a 503 as well.
    for (auto i = first; i < area.routes.size(); ++i)
        area.routes[i].with_body_limit(body_limit, [](const portus::RequestHead&) { return unavailable(); });
}
}
