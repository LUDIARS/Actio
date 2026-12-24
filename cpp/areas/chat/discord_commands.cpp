// Domain: chat-integration
#include "discord_commands.hpp"
#include "discord_intake.hpp"
#include "text.hpp"
#include "write_input.hpp"

#include <stdexcept>

namespace actio::chat {
namespace {
using portus::Json;
constexpr const char* message_command = "バックログに追加";

// options.find(name)?.value?.trim() ?? "". Node fails on a value that is not a string.
std::string option(const Json& options, std::string_view name) {
    for (const auto& entry : options.items()) {
        if (textAt(entry, "name") != name) continue;
        const auto& value = entry.at("value");
        if (!value.is_null() && !value.is_string()) throw std::runtime_error("invalid command option");
        return trimmed(value.as_string());
    }
    return {};
}
}

Json backlogCommands() {
    const auto text = Json::object({{"name", "text"}, {"description", "追加する内容"}, {"type", 3}, {"max_length", 3500}});
    const auto message = Json::object({{"name", "message"}, {"description", "同じ受付チャンネルのメッセージリンク"}, {"type", 3}});
    const auto add = Json::object({{"name", "add"}, {"description", "本文または元投稿を受付"}, {"type", 1},
                                   {"options", Json::array({text, message})}});
    return Json::array({
        Json::object({{"name", "backlog"}, {"description", "バックログを追加"}, {"type", 1}, {"options", Json::array({add})}}),
        Json::object({{"name", message_command}, {"type", 3}})});
}

Json backlogInteractionResponse(const Json& input) {
    const auto& data = input.at("data");
    const auto& name = textAt(data, "name");
    const auto& guild = textAt(input, "guild_id");
    const auto& channel = textAt(input, "channel_id");
    const auto& options = data.at("options").items();
    std::string text, error;
    if (name == message_command && data.at("type") == Json(3) && allDigits(textAt(data, "target_id"))) {
        text = "https://discord.com/channels/" + guild + '/' + channel + '/' + textAt(data, "target_id");
    } else if (name == "backlog" && data.at("type") == Json(1) && !options.empty() && options.front().at("name") == "add") {
        const auto content = option(options.front().at("options"), "text"), link = option(options.front().at("options"), "message");
        text = content.empty() ? link : content;
        if (content.empty() == link.empty()) error = "本文かメッセージリンクをどちらか1つ指定してください。";
        if (!link.empty()) {
            const auto target = discordTarget(link, guild);
            if (!target || target->channelId != channel) error = "同じ受付チャンネルのメッセージリンクを指定してください。";
        }
    } else {
        error = "対応していないコマンドです。";
    }
    if (utf16Length(text) > 3500) error = "本文は3500文字以内で指定してください。";
    const auto silent = Json::object({{"parse", Json::array()}});
    return Json::object({{"type", 4}, {"data", error.empty()
        ? Json::object({{"content", "バックログの追加を受け付けました。内容確認用のスレッドに不足事項を投稿します（タスク確定前）。"},
            {"allowed_mentions", silent}, {"embeds", Json::array({Json::object({{"description", text},
                {"footer", Json::object({{"text", command_receipt}})}})})}})
        : Json::object({{"content", error}, {"flags", 64}, {"allowed_mentions", silent}})}});
}
}
