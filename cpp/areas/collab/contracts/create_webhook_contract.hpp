// Domain: notification-delivery
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../session.hpp"

namespace actio::contracts {
// A new endpoint answers its 32-byte secret in hex, once.
inline const auto create_webhook = augur::post_only(
    [](const portus::Json& webhook, const actio::collab::Session&, std::string_view, const portus::Json&) {
        return !webhook.at("id").as_string().empty() && webhook.at("secret").as_string().size() == 64;
    });
}
