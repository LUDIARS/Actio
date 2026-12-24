// Domain: chat-integration
#include "triggers.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:8f95f428 */
#include "contracts/command_contract.hpp" /* augur-inject:contract-predicate:4d91d98b */

namespace actio::chat {
namespace {
constexpr std::string_view wide_colon = "：";

bool dropColon(std::string_view& text) {
    for (const std::string_view colon : {std::string_view(":"), wide_colon}) {
        if (text.starts_with(colon)) {
            text.remove_prefix(colon.size());
            return true;
        }
    }
    return false;
}

// `first` and `second` separated by at least one space.
std::optional<std::string_view> twoWords(std::string_view text, std::string_view first, std::string_view second) {
    if (!text.starts_with(first)) return std::nullopt;
    text.remove_prefix(first.size());
    const auto rest = withoutLeadingSpace(text);
    if (rest.size() == text.size() || !rest.starts_with(second)) return std::nullopt;
    return rest;
}

bool wordCharacter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
}

std::optional<std::string> commandRest(std::string_view text, std::string_view word) {
    if (!text.starts_with(word)) return std::nullopt;
    text.remove_prefix(word.size());
    if (!text.empty() && !dropColon(text) && withoutLeadingSpace(text).size() == text.size()) return std::nullopt;
    return trimmed(text);
}

std::optional<std::string> backlogCommand(std::string_view content) { return ::augur::invoke_observed(::augur::ContractSpec{"C-263", "78f7f294", "areas/chat/triggers.cpp:40"}, actio::chat::contracts::backlog_command, [&]() -> std::optional<std::string> { /* augur-inject:contract-wrap:78f7f294 */
    const auto text = withoutLeadingSpace(content);
    if (auto rest = commandRest(text, "++バックログ追加")) return rest;
    if (auto rest = commandRest(text, "++バックログ")) return rest;
    if (const auto add = twoWords(text, "/backlog", "add")) return commandRest(*add, "add");
    if (const auto backlog = twoWords(text, "/actio", "backlog")) return commandRest(*backlog, "backlog");
    return std::nullopt;
}, content); /* augur-inject:contract-end:78f7f294 */ }

bool isBotCommand(std::string_view content) {
    const auto text = withoutLeadingSpace(content);
    if (text.starts_with("++")) return true;
    for (const std::string_view word : {"/actio", "/backlog"}) {
        if (text.starts_with(word) && (text.size() == word.size() || !wordCharacter(text[word.size()]))) return true;
    }
    return false;
}
}
