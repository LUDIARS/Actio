// Domain: identity-access
#pragma once
// Actio's project connection to Cernere, the only source of names, addresses and roles.
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"

namespace actio::access {
// Cernere refused, did not answer in time, or is not configured. The message is Node's and is safe to show.
class CernereError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// The transport. Tests replace it; see makeCernereUsers.
class CernereGateway {
public:
    struct Answer {
        portus::Json payload;
        std::optional<std::string> error;
    };
    virtual ~CernereGateway() = default;
    // Run one command once per payload, all in flight together. Blocks, so never call it on the event loop or
    // inside a transaction. Failures are reported per answer and never thrown.
    virtual std::vector<Answer> request(std::string_view module, std::string_view action,
                                        std::vector<portus::Json> payloads) = 0;
};

// The user directory over a gateway. A test can install one with a fake gateway as Services::users, and the
// functions below then use that gateway.
std::shared_ptr<UserDirectory> makeCernereUsers(std::shared_ptr<CernereGateway> gateway);

// The Actio user behind a Discord account, or nullopt when Cernere knows none. Never answered from a cache or a
// placeholder. Throws CernereError when Cernere cannot say, which must not be read as "nobody".
std::optional<std::string> resolveDiscordUser(Services& services, std::string_view discordUserId);

// Cernere's profile object. Both throw CernereError.
portus::Json fetchProfile(Services& services, std::string_view user);
portus::Json updateProfile(Services& services, std::string_view user, const portus::Json& changes);
// Declares the values Actio keeps per user. Returns Cernere's {message, key, columnsAdded}, or throws CernereError.
portus::Json updateProjectSchema(Services& services, portus::Json definition);

// UserDirectory::find for several users at once. Every requested ID is present in the result.
std::map<std::string, UserDirectory::User> findUsers(Services& services, std::vector<std::string> ids);
}
