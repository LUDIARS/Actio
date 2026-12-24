// Domain: identity-access
#include "tokens.hpp"
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/param_build.h>
#include "actio/bytes.hpp"
#include "actio/numeric.hpp"
#include "portus/crypto.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr std::int64_t accessSkewSeconds = 60;

template<auto Free>
struct Release { template<class T> void operator()(T* value) const { Free(value); } };
using Bignum = std::unique_ptr<BIGNUM, Release<BN_free>>;
using ParamBuilder = std::unique_ptr<OSSL_PARAM_BLD, Release<OSSL_PARAM_BLD_free>>;
using Params = std::unique_ptr<OSSL_PARAM, Release<OSSL_PARAM_free>>;
using KeyContext = std::unique_ptr<EVP_PKEY_CTX, Release<EVP_PKEY_CTX_free>>;
using DigestContext = std::unique_ptr<EVP_MD_CTX, Release<EVP_MD_CTX_free>>;

Json decodePart(std::string_view part) {
    std::string text;
    if (part.empty() || !portus::base64_decode(part, text)) return {};
    try {
        return Json::parse(text);
    } catch (const portus::JsonError&) {
        return {};
    }
}

const EVP_MD* hmacDigest(std::string_view algorithm) {
    if (algorithm == "HS256") return EVP_sha256();
    if (algorithm == "HS384") return EVP_sha384();
    if (algorithm == "HS512") return EVP_sha512();
    return nullptr;
}

std::string hmac(const EVP_MD* digest, std::string_view secret, std::string_view data) {
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int size = 0;
    const auto keySize = checkedNarrow<int>(secret.size());
    if (!keySize || !HMAC(digest, secret.data(), *keySize, byteData(data), data.size(), out, &size))
        throw std::runtime_error("HMAC failed");
    return {out, out + size};
}

// jsonwebtoken's nbf and exp checks: absent claims pass, claims that are not numbers fail.
bool withinLifetime(const Json& claims, std::int64_t now, std::int64_t skew) {
    const auto seconds = static_cast<double>(now);
    if (const auto* start = claims.find("nbf"); start && (!start->is_number() || start->as_number() > seconds + skew))
        return false;
    const auto* end = claims.find("exp");
    return !end || (end->is_number() && seconds < end->as_number() + skew);
}

bool audienceMatches(const Json& audience, const std::vector<std::string>& expected) {
    const auto listed = [&](const Json& value) {
        return value.is_string() && std::ranges::find(expected, value.as_string()) != expected.end();
    };
    return expected.empty() || listed(audience) || std::ranges::any_of(audience.items(), listed);
}

Bignum readNumber(const Json& value) {
    std::string raw;
    if (value.as_string().empty() || !portus::base64_decode(value.as_string(), raw)) return {};
    const auto size = checkedNarrow<int>(raw.size());
    return Bignum(size ? BN_bin2bn(byteData(raw), *size, nullptr) : nullptr);
}
}

std::optional<JwtView> parseJwt(std::string_view token) {
    const auto first = token.find('.');
    const auto second = first == std::string_view::npos ? first : token.find('.', first + 1);
    if (second == std::string_view::npos || token.find('.', second + 1) != std::string_view::npos) return std::nullopt;
    JwtView jwt{decodePart(token.substr(0, first)), decodePart(token.substr(first + 1, second - first - 1)),
            token.substr(0, second), token.substr(second + 1)};
    if (!jwt.header.is_object() || !jwt.claims.is_object() || jwt.signature.empty()) return std::nullopt;
    return jwt;
}

Json verifyServiceToken(std::string_view token, std::string_view secret, std::int64_t now) {
    const auto jwt = secret.empty() ? std::nullopt : parseJwt(token);
    const auto* digest = jwt ? hmacDigest(jwt->header.at("alg").as_string()) : nullptr;
    if (!digest) return {};
    const auto expected = portus::base64url_encode(hmac(digest, secret, jwt->signedPart));
    if (expected.size() != jwt->signature.size()
        || CRYPTO_memcmp(expected.data(), jwt->signature.data(), expected.size()) != 0) return {};
    return withinLifetime(jwt->claims, now, 0) ? jwt->claims : Json();
}

std::string signServiceToken(const Json& claims, std::string_view secret) {
    const auto header = Json::object({{"alg", "HS256"}, {"typ", "JWT"}});
    const auto signedPart = portus::base64url_encode(header.dump()) + '.' + portus::base64url_encode(claims.dump());
    return signedPart + '.' + portus::base64url_encode(hmac(EVP_sha256(), secret, signedPart));
}

Json verifyAccessAssertion(const JwtView& assertion, const PublicKey& key, const AccessExpectation& expected,
                           std::int64_t now) {
    std::string signature;
    if (!key || assertion.header.at("alg") != Json("RS256") || !portus::base64_decode(assertion.signature, signature))
        return {};
    const DigestContext context(EVP_MD_CTX_new());
    if (!context || EVP_DigestVerifyInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1
        || EVP_DigestVerify(context.get(), byteData(signature), signature.size(), byteData(assertion.signedPart),
                            assertion.signedPart.size()) != 1) return {};
    const auto& claims = assertion.claims;
    if (!withinLifetime(claims, now, accessSkewSeconds) || !audienceMatches(claims.at("aud"), expected.audiences)
        || claims.at("iss") != Json(expected.issuer)) return {};
    return claims;
}

PublicKey readRsaJwk(const Json& jwk) {
    const auto modulus = readNumber(jwk.at("n"));
    const auto exponent = readNumber(jwk.at("e"));
    const ParamBuilder builder(OSSL_PARAM_BLD_new());
    const KeyContext context(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr));
    EVP_PKEY* key = nullptr;
    if (modulus && exponent && builder && context
        && OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_N, modulus.get()) == 1
        && OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_E, exponent.get()) == 1
        && EVP_PKEY_fromdata_init(context.get()) == 1) {
        const Params params(OSSL_PARAM_BLD_to_param(builder.get()));
        if (params) EVP_PKEY_fromdata(context.get(), &key, EVP_PKEY_PUBLIC_KEY, params.get());
    }
    if (!key) throw std::runtime_error("damaged RSA key");
    return {key, EVP_PKEY_free};
}
}
