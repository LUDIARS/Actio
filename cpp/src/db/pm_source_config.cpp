// Domain: project-management
#include "pm_source_config.hpp"
#include <algorithm>
#include "pm_token_box.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:39c1f4f3 */
#include "../../contracts/pm_source_config.hpp" /* augur-inject:contract-predicate:f222b760 */

namespace actio {
namespace {
bool identifier(const portus::Json& value, std::size_t max, std::string_view punctuation) {
    const auto& text = value.as_string();
    return !text.empty() && text.size() <= max && std::ranges::all_of(text, [&](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
            || (c >= '0' && c <= '9') || punctuation.contains(c);
    });
}
}

portus::Json sealPmSourceConfig(std::string_view source, const portus::Json& input,
                               const portus::Json& previous, std::string_view key) { return ::augur::invoke_observed(::augur::ContractSpec{"C-76", "fd79d5f2", "src/db/pm_source_config.cpp:18"}, actio::contracts::pm_source_config, [&]() -> portus::Json { /* augur-inject:contract-wrap:fd79d5f2 */
    const bool github = source == "github";
    if (!github && source != "notion") throw WriteError("未対応のソースです: " + std::string(source));
    if (!input.is_object()) throw WriteError("Invalid request");
    auto config = portus::Json::object();
    if (github) {
        for (const auto field : {"owner", "repo"}) {
            if (!identifier(input.at(field), 100, "_.-"))
                throw WriteError("sourceConfig が不正です: " + std::string(field));
            config.set(field, input.at(field));
        }
    } else {
        if (!identifier(input.at("databaseId"), 64, "-"))
            throw WriteError("sourceConfig が不正です: databaseId");
        config.set("databaseId", input.at("databaseId"));
    }
    for (const auto& entry : input.members()) {
        if (entry.first != "token" && !config.find(entry.first)) throw WriteError("sourceConfig が不正です: ");
    }
    if (const auto* token = input.find("token")) {
        if (!token->is_string() || token->as_string().empty() || utf16Length(token->as_string()) > 500)
            throw WriteError("sourceConfig が不正です: token");
        config.set("token", sealPmToken(token->as_string(), key));
    } else {
        const auto& retained = previous.at("token").as_string();
        if (retained.empty()) throw WriteError("sourceConfig.token は必須です");
        config.set("token", retained.starts_with(pmTokenPrefix) ? retained : sealPmToken(retained, key));
    }
    return config;
}, source, input, previous, key); /* augur-inject:contract-end:fd79d5f2 */ }
}
