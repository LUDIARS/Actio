// Domain: external-modules
#include "discord_intake.hpp"
#include "text.hpp"
#include "triggers.hpp"

namespace actio::chat {
namespace {
using portus::Json;

bool drop(std::string_view& text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}

std::string_view takeDigits(std::string_view& text) {
    const auto digits = text.substr(0, text.find_first_not_of("0123456789"));
    text.remove_prefix(digits.size());
    return digits;
}

// "<@bot> バックログ追加: ..." addressed to this bot; any other mention falls back to the ordinary commands.
std::optional<std::string> requestedByPerson(std::string_view content, std::string_view botId) {
    auto text = withoutLeadingSpace(content);
    if (drop(text, "<@")) {
        drop(text, "!");
        const auto id = takeDigits(text);
        if (!id.empty() && id == botId && drop(text, ">")) {
            text = withoutLeadingSpace(text);
            if (auto rest = commandRest(text, "バックログ追加")) return rest;
            if (auto rest = commandRest(text, "バックログ")) return rest;
        }
    }
    return backlogCommand(content);
}

// The description of a receipt this application itself posted for a slash or message command.
std::optional<std::string> receiptText(const Json& message, std::string_view botId) {
    const auto& metadata = message.at("interaction_metadata").at("type");
    const auto& type = metadata.is_null() ? message.at("interaction").at("type") : metadata;
    if (textAt(message.at("author"), "id") != botId || textAt(message, "application_id") != botId || type != Json(2))
        return std::nullopt;
    for (const auto& embed : message.at("embeds").items()) {
        if (textAt(embed.at("footer"), "text") != command_receipt) continue;
        return embed.at("description").is_string() ? std::optional(textAt(embed, "description")) : std::nullopt;
    }
    return std::nullopt;
}

Json intakeRequest(const std::string& command, const Json& message, std::string_view guild, std::string_view channel) {
    auto request = Json::object({{"text", command}});
    const auto& reference = message.at("message_reference");
    if (command.starts_with("http://") || command.starts_with("https://")) {
        const auto target = discordTarget(command, guild);
        if (target) return Json::object({{"text", ""}, {"target", Json::object({{"channelId", target->channelId},
                                                                                 {"messageId", target->messageId}})}});
        request.set("error", "同じDiscordサーバーのメッセージリンクを1件指定してください。");
    } else if (truthy(reference.at("message_id"))) {
        const auto& home = reference.at("guild_id");
        if (truthy(home) && home != Json(guild)) {
            request.set("error", "別サーバーの投稿は指定できません。");
        } else {
            const auto& from = reference.at("channel_id");
            request.set("target", Json::object({{"channelId", from.is_null() ? Json(channel) : from},
                                                {"messageId", reference.at("message_id")}}));
        }
    }
    return request;
}
}

std::optional<DiscordTarget> discordTarget(std::string_view text, std::string_view guild) {
    const auto link = trimmed(text);
    std::string_view rest = link;
    if (!drop(rest, "https://")) return std::nullopt;
    if (!drop(rest, "canary.")) drop(rest, "ptb.");
    if (!drop(rest, "discordapp.com/channels/") && !drop(rest, "discord.com/channels/")) return std::nullopt;
    const auto server = takeDigits(rest);
    if (server.empty() || !drop(rest, "/")) return std::nullopt;
    const auto channel = takeDigits(rest);
    if (channel.empty() || !drop(rest, "/")) return std::nullopt;
    const auto message = takeDigits(rest);
    if (message.empty() || (!rest.empty() && rest != "/") || server != guild) return std::nullopt;
    return DiscordTarget{std::string(channel), std::string(message)};
}

Json discordIncoming(const Json& message, std::string_view guild, std::string_view channel, const Json& parent,
                     std::string_view botId) {
    const auto& content = textAt(message, "content");
    const bool bot = truthy(message.at("author").at("bot")) || truthy(message.at("webhook_id"));
    const auto command = bot ? receiptText(message, botId) : requestedByPerson(content, botId);
    auto attachments = Json::array();
    for (const auto& file : message.at("attachments").items())
        attachments.push_back(Json::object({{"name", file.at("filename")}, {"url", file.at("url")}}));
    const auto& id = textAt(message, "id");
    auto incoming = Json::object({{"id", id}, {"channelId", channel}, {"parentId", parent}, {"content", content},
        {"bot", bot}, {"deleted", false}, {"occurredAt", message.at("timestamp")},
        {"editedAt", message.at("edited_timestamp")},
        {"url", "https://discord.com/channels/" + std::string(guild) + '/' + std::string(channel) + '/' + id},
        {"attachments", attachments}});
    if (command) incoming.set("intakeRequest", intakeRequest(*command, message, guild, channel));
    return incoming;
}
}
