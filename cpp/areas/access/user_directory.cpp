// Domain: identity-access
#include "user_directory.hpp"
#include <algorithm>
#include "actio/log.hpp"
#include "portus/util.hpp"

namespace actio::access {
namespace {
using portus::Json;
using User = UserDirectory::User;

User placeholder(const std::string& id) {
    return {id, "user-" + id.substr(0, 8), id + "@unknown.local", "general"};
}

CernereGateway& gatewayOf(Services& services) {
    const auto* users = dynamic_cast<CernereUsers*>(services.users.get());
    if (!users) throw CernereError("Cernere is not available");
    return *users->gateway;
}

Json ask(Services& services, std::string_view module, std::string_view action, Json payload) {
    std::vector<Json> payloads;
    payloads.push_back(std::move(payload));
    auto answers = gatewayOf(services).request(module, action, std::move(payloads));
    if (answers.size() != 1) throw CernereError("Cernere did not answer");
    if (answers.front().error) throw CernereError(*answers.front().error);
    return std::move(answers.front().payload);
}
}

User CernereUsers::find(std::string_view id) {
    const std::string key(id);
    return findAll({key}).at(key);
}

std::map<std::string, User> CernereUsers::findAll(std::vector<std::string> ids) {
    std::map<std::string, User> found;
    std::vector<std::string> missing;
    std::vector<Json> payloads;
    for (auto& id : ids) {
        const auto [entry, added] = found.try_emplace(id);
        if (!added) continue;
        if (auto cached = state_->sessions.find(id); cached && !cached->name.empty() && !cached->email.empty()) {
            entry->second = std::move(*cached);
        } else {
            payloads.push_back(Json::object({{"userId", id}}));
            missing.push_back(std::move(id));
        }
    }
    if (missing.empty()) return found;
    const auto answers = gateway->request("profile", "get", std::move(payloads));
    std::size_t failed = 0;
    for (std::size_t i = 0; i < missing.size(); ++i) {
        auto& user = found.at(missing[i]);
        if (i >= answers.size() || answers[i].error || !answers[i].payload.is_object()) {
            user = placeholder(missing[i]);
            ++failed;
            continue;
        }
        const auto& profile = answers[i].payload;
        const auto& role = profile.at("role").as_string();
        user = {missing[i], profile.at("displayName").as_string(), profile.at("email").as_string(),
                role.empty() ? "general" : role};
        state_->sessions.save(user);
    }
    if (failed) logWarn("[user-info] Cernere did not identify " + std::to_string(failed) + " users, using placeholders");
    return found;
}

std::shared_ptr<UserDirectory> makeCernereUsers(std::shared_ptr<CernereGateway> gateway) {
    return std::make_shared<CernereUsers>(std::move(gateway), std::make_shared<AccessState>(std::weak_ptr<Services>()));
}

std::optional<std::string> resolveDiscordUser(Services& services, std::string_view discordUserId) {
    const auto value = ask(services, "managed_project", "resolve_user_by_claim",
                           Json::object({{"claim", "discord_id"}, {"value", discordUserId}}));
    if (value.is_null()) return std::nullopt;
    const auto& user = value.at("userId").as_string();
    if (portus::trim(user).empty()) throw CernereError("Cernere identity response is invalid");
    return user;
}

Json fetchProfile(Services& services, std::string_view user) {
    return ask(services, "profile", "get", Json::object({{"userId", user}}));
}

Json updateProfile(Services& services, std::string_view user, const Json& changes) {
    auto payload = changes.is_object() ? changes : Json::object();
    payload.set("userId", user);
    return ask(services, "profile", "update", std::move(payload));
}

Json updateProjectSchema(Services& services, Json definition) {
    return ask(services, "managed_project", "update_schema", std::move(definition));
}

std::map<std::string, User> findUsers(Services& services, std::vector<std::string> ids) {
    if (auto* users = dynamic_cast<CernereUsers*>(services.users.get())) return users->findAll(std::move(ids));
    std::map<std::string, User> found;
    for (const auto& id : ids)
        if (!found.contains(id)) found.emplace(id, services.users->find(id));
    return found;
}
}
