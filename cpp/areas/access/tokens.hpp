// Domain: identity-access
#pragma once
// Signature checks. The primitives are OpenSSL's; nothing here decides what a verified caller may do.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "portus/json.hpp"

using EVP_PKEY = struct evp_pkey_st;

namespace actio::access {
using PublicKey = std::shared_ptr<EVP_PKEY>;

// A JWT split into its parts, before any signature check. Never trust the claims of an unverified token.
struct JwtView {
    portus::Json header;
    portus::Json claims;
    std::string_view signedPart;  // borrows the token
    std::string_view signature;   // base64url
};
std::optional<JwtView> parseJwt(std::string_view token);

// Claims of an HS256, HS384 or HS512 token as jsonwebtoken's verify(token, secret) accepts it, or null.
// `now` is in seconds.
portus::Json verifyServiceToken(std::string_view token, std::string_view secret, std::int64_t now);
// An HS256 token over the given claims.
std::string signServiceToken(const portus::Json& claims, std::string_view secret);

struct AccessExpectation {
    std::string issuer;
    std::vector<std::string> audiences;  // empty: not checked
};
// Claims of a Cloudflare Access assertion (RS256 only, 60 seconds of clock skew), or null.
portus::Json verifyAccessAssertion(const JwtView& assertion, const PublicKey& key, const AccessExpectation& expected,
                                   std::int64_t now);
// An RSA JWK. Throws std::runtime_error when the key material is damaged.
PublicKey readRsaJwk(const portus::Json& jwk);

// Claims of a v4.public PASETO for one audience, or null. `key` is the raw 32-byte Ed25519 key, `nowMs` in milliseconds.
// iat and nbf may lie up to 10 seconds ahead of `nowMs`; exp has no such margin.
portus::Json verifyPaseto(std::string_view token, std::string_view key, std::string_view audience, std::int64_t nowMs);
// Milliseconds since the epoch of an ISO 8601 time with an offset; nullopt for anything else.
std::optional<std::int64_t> parseIsoTime(std::string_view text);
}
