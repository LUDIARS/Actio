// Domain: identity-access
#include "tokens.hpp"
#include "portus/paseto.hpp"

namespace actio::access {
portus::Json verifyPaseto(std::string_view token, std::string_view key, std::string_view audience, std::int64_t nowMs) {
    portus::PasetoVerifyOptions options;
    options.now_ms = nowMs;
    options.audience = std::string(audience);
    auto verified = portus::paseto_v4_public_verify(token, key, options);
    return verified ? std::move(verified->payload) : portus::Json();
}
}
