// Domain: chat-integration
#include <algorithm>
#include "discord_commands.hpp"
#include "portus/util.hpp"
#include "providers.hpp"
#include "routes.hpp"
#include "signature.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;
using portus::Reply;

Reply refused(int status, const char* error) { return privateJson(Json::object({{"error", error}}), status); }

Reply unavailable() { return refused(503, "command_unavailable"); }

HttpHandler guarded(Reply (*handler)(HttpCall&)) {
    return [handler](HttpCall& call) {
        try {
            return handler(call);
        } catch (const std::exception&) {
            return unavailable();
        }
    };
}

// Concordia asks before it acknowledges a public interaction. Read only.
Reply admit(HttpCall& call) {
    const auto key = call.services.setting("ACTIO_CHAT_SHARED_SECRET");
    if (chatMode(call.services) != "concordia" || key.empty()
        || !sameSecret(call.request.headers.get("authorization"), "Bearer " + key)) return refused(401, "unauthorized");
    const auto input = parseJson(call.request.body);
    const auto& guild = input.at("guildId");
    const auto& channel = input.at("channelId");
    if (!guild.is_string() || !channel.is_string() || input.members().size() != 2) return refused(400, "invalid_request");
    const auto connections = Records(call).connections();
    const auto matches = std::ranges::count_if(connections, [&](const Json& connection) {
        return connection.at("enabled").as_bool() && connection.at("platform") == "discord"
            && connection.at("workspaceId") == guild && connection.at("backlogChannelId") == channel;
    });
    return privateJson(Json::object({{"allowed", matches == 1}}));
}

// The Interactions Endpoint of a standalone Discord application.
Reply interact(HttpCall& call) {
    if (chatMode(call.services) != "discord") return refused(404, "disabled");
    const auto connection = Records(call).get(call.param("team"), "connection", "discord");
    const auto& reference = textAt(connection, "tokenRef");
    const auto key = reference.empty() ? std::string() : call.services.setting(reference + "_PUBLIC_KEY");
    const auto& headers = call.request.headers;
    if (key.empty() || !validDiscordSignature(call.request.body, headers.get("x-signature-timestamp"),
                                              headers.get("x-signature-ed25519"), key, portus::now_ms()))
        return refused(401, "unauthorized");
    const auto input = parseJson(call.request.body);
    if (input.is_null()) throw std::runtime_error("empty interaction");
    if (input.at("type") == Json(1)) return privateJson(Json::object({{"type", 1}}));
    if (input.at("type") != Json(2) || !connection.at("enabled").as_bool()
        || input.at("guild_id") != connection.at("workspaceId") || input.at("channel_id") != connection.at("backlogChannelId"))
        return privateJson(Json::object({{"type", 4}, {"data", Json::object({
            {"content", "有効なバックログ受付チャンネルで実行してください。"}, {"flags", 64}})}}));
    return privateJson(backlogInteractionResponse(input));
}
}

void addCommandRoutes(Area& area) {
    const auto first = area.routes.size();
    // Concordia gives up after 5 seconds and Discord after 3, so a late answer reaches nobody.
    const RouteOptions options{std::chrono::seconds(2)};
    area.route("POST", "/api/chat/commands/access", Guard::open(), guarded(admit), options);
    area.route("POST", "/api/chat/commands/discord/{team}/interactions", Guard::open(), guarded(interact), options);
    for (auto i = first; i < area.routes.size(); ++i)
        area.routes[i].with_body_limit(64'000, [](const portus::RequestHead&) { return unavailable(); });
}
}
