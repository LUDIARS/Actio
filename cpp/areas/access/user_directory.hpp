// Domain: identity-access
#pragma once
#include "actio/access/cernere.hpp"
#include "state.hpp"

namespace actio::access {
// Node's getUserInfo: the session cache, then Cernere, then a placeholder made from the ID.
class CernereUsers final : public UserDirectory {
public:
    CernereUsers(std::shared_ptr<CernereGateway> gateway, std::shared_ptr<AccessState> state)
        : gateway(std::move(gateway)), state_(std::move(state)) {}

    User find(std::string_view id) override;
    std::map<std::string, User> findAll(std::vector<std::string> ids);

    const std::shared_ptr<CernereGateway> gateway;

private:
    // Holds the cache. Shared with the identity, so a signed-in user's own token fills it.
    const std::shared_ptr<AccessState> state_;
};
}
