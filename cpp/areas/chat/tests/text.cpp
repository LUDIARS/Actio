// Domain: external-modules
// The JavaScript rules the stored bodies and the parsed commands depend on.
#include "text.hpp"
#include "discord_intake.hpp"
#include "discord_transport.hpp"
#include "fixture.hpp"
#include "triggers.hpp"

namespace {
using namespace actio::chat;
using test::require;

void checkCommands() {
    const std::vector<std::pair<const char*, const char*>> accepted{
        {"++バックログ追加 ログを検索したい", "ログを検索したい"}, {"  ++バックログ：案", "案"}, {"++バックログ", ""}, {"++バックログ追加", ""},
        {"/backlog  add 案", "案"}, {"/backlog\u3000add:案", "案"}, {"/actio backlog\n案", "案"}};
    for (const auto& [content, text] : accepted) require(backlogCommand(content) == text, std::string("command refused: ") + content);
    for (const char* content : {"普通の議論です", "> ++バックログ追加 引用", "++バックログ化", "++バックログ追加する", "/backlogadd 案",
                                "/backlog address", "/actio backlogs", ""})
        require(!backlogCommand(content), std::string("ordinary text became a command: ") + content);
    require(isBotCommand(" ++x") && isBotCommand("/actio help") && isBotCommand("/backlog") && isBotCommand("/actio。")
        && !isBotCommand("/actions") && !isBotCommand("a /actio"), "bot commands differ");
}

void checkText() {
    require(trimmed("\u3000\ufeff a　b \n") == "a　b" && trimmed(" ").empty(), "trim differs");
    require(firstUnits("長😀い", 2) == "長\xED\xA0\xBD" && firstUnits("長😀い", 3) == "長😀", "slice differs");
    require(portus::Json(firstUnits("😀", 1)).dump() == R"("\ud83d")", "half a pair is not written as Node writes it");
    require(localeCompare("a.", "a+") < 0 && localeCompare("a", "B") < 0 && localeCompare("10", "9") < 0, "collation differs");

    const auto parts = splitChatText("あ" + std::string(10, 'x') + "\n" + std::string(12, 'y'), 15);
    require(parts == std::vector<std::string>{"あxxxxxxxxxx", "\nyyyyyyyyyyyy"}, "text not split at a line end");
    require(splitChatText("aaa😀b", 4) == std::vector<std::string>{"aaa", "😀b"}, "pair was split");
    require(splitChatText("", 4) == std::vector<std::string>{""} && splitChatText("abcd", 4).size() == 1, "short text split");
}

void checkTime() {
    require(parseTime("2026-12-01T09:00:00.123456+09:00") == parseTime("2026-12-01T00:00:00.123Z"), "offset or fraction differs");
    require(parseTime("1970-01-02T00:00Z") == 86400000 && parseTime("2028-02-29T00:00:00Z"), "date differs");
    for (const char* text : {"", "2026-02-29T00:00:00Z", "2026-12-01", "2026-12-01T00:00:00", "2026-13-01T00:00:00Z", "2026-12-01T00:60:00Z"})
        require(!parseTime(text), std::string("time accepted: ") + text);
    require(toNumber(" 5 ") == 5 && toNumber("") == 0 && toNumber("1e2") == 100 && toNumber("0x1F") == 31 && toNumber("-.5") == -0.5
        && !toNumber("1a") && !toNumber("1 2") && !toNumber("-") && !toNumber("0x"), "number coercion differs");
    const auto midnight = static_cast<std::int64_t>(parseTime("2026-09-26T23:59:00Z").value());
    require(localClock(midnight, "Asia/Tokyo").time == "08:59" && localClock(midnight + 60000, "Asia/Tokyo").date == "2026-09-27"
        && localClock(midnight, "america/new_york").time == "19:59" && localClock(midnight, "-03:30").time == "20:29", "local clock differs");
    require(validTimezone("UTC") && validTimezone("+0900") && !validTimezone("") && !validTimezone("Asia/Nowhere") && !validTimezone("Etc/Unknown")
        && !validTimezone("+24:00"), "time zones differ");
}

void checkDiscordMessages() {
    const auto raw = portus::Json::parse(R"({"id":"10001","channel_id":"20001","content":"","timestamp":"2026-09-27T12:00:00Z",
        "edited_timestamp":null,"author":{"id":"40001"},"attachments":[]})");
    const auto request = [&](std::initializer_list<portus::Json::Member> changes) {
        return discordIncoming(with(raw, changes), "30001", "20001", {}, "50001").at("intakeRequest");
    };
    require(request({{"content", "<@50001> バックログ追加 改善"}}).at("text") == "改善" && request({{"content", "<@99999> バックログ追加 改善"}}).is_null()
        && request({{"content", "<@50001> こんにちは"}}).is_null(), "mention handling differs");
    const auto reply = portus::Json::object({{"message_id", "10000"}});
    require(request({{"content", "++バックログ"}, {"message_reference", reply}}).at("target").at("channelId") == "20001", "reply target lost");
    const auto bot = portus::Json::object({{"id", "50001"}, {"bot", true}});
    const auto embeds = portus::Json::parse(R"([{"description":"改善","footer":{"text":"actio-backlog-command:v1"}}])");
    const auto command = portus::Json::object({{"type", 2}});
    require(request({{"author", bot}, {"application_id", "50001"}, {"interaction_metadata", command}, {"embeds", embeds}}).at("text") == "改善",
        "own receipt refused");
    require(request({{"author", bot}, {"application_id", "50001"}, {"embeds", embeds}}).is_null()
        && request({{"author", with(bot, {{"id", "9"}})}, {"application_id", "50001"}, {"interaction_metadata", command}, {"embeds", embeds}}).is_null(),
        "foreign receipt accepted");
    require(!discordIncoming(raw, "30001", "20001", {}, "50001").dump().contains("40001"), "author ID stored");
    for (const char* link : {"http://discord.com/channels/30001/2/3", "https://discord.com.example/channels/30001/2/3",
                             "https://discord.com/channels/30001/2/3/4", "https://discord.com/channels/9/2/3", "https://x.discord.com/channels/30001/2/3"})
        require(!discordTarget(link, "30001"), std::string("link accepted: ") + link);
    require(discordTarget(" https://canary.discordapp.com/channels/30001/2/3/ ", "30001")->messageId == "3", "link refused");
}
}

int main() {
    return test::runTests([] {
        checkCommands();
        checkText();
        checkTime();
        checkDiscordMessages();
    });
}
