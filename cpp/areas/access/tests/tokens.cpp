// Domain: identity-access
// Signature and claim checks against tokens that Node's packages made.
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <openssl/evp.h>
#include "actio/bytes.hpp"
#include "cf_access.hpp"
#include "paseto_keys.hpp"
#include "portus/crypto.hpp"
#include "session_cache.hpp"
#include "tokens.hpp"
#include "vectors.hpp"

namespace {
using portus::Json;
namespace access = actio::access;
constexpr std::int64_t issued = 1'767'225'600;  // 2026-01-01T00:00:00Z
constexpr const char* audience = "https://actio.example.test";

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// The token with one character of the given part replaced.
std::string tampered(std::string token, int part) {
    std::size_t at = 0;
    while (part-- > 0) at = token.find('.', at) + 1;
    token[at + 10] = token[at + 10] == 'A' ? 'B' : 'A';
    return token;
}

void checkServiceTokens() {
    const auto key = vectors::hmacKey();
    const auto claims = access::verifyServiceToken(vectors::hs256, key, issued);
    require(claims.at("sub") == "user-1" && claims.at("role") == "general", "Node's HS256 token refused");
    require(access::verifyServiceToken(vectors::hs512WithUserId, key, issued).at("userId") == "user-2", "HS512 refused");
    require(access::verifyServiceToken(vectors::hs256, key + "x", issued).is_null()
        && access::verifyServiceToken(vectors::hs256, "", issued).is_null()
        && access::verifyServiceToken(tampered(vectors::hs256, 1), key, issued).is_null()
        && access::verifyServiceToken(tampered(vectors::hs256, 2), key, issued).is_null(), "forged token accepted");
    require(access::verifyServiceToken(vectors::hs256, key, 4'070'908'799).is_object()
        && access::verifyServiceToken(vectors::hs256, key, 4'070'908'800).is_null(), "expiry boundary differs");
    const auto sign = [&](Json value) { return access::signServiceToken(value, key); };
    require(access::verifyServiceToken(sign(Json::object({{"sub", "a"}, {"exp", "soon"}})), key, issued).is_null()
        && access::verifyServiceToken(sign(Json::object({{"sub", "a"}, {"nbf", issued + 1}})), key, issued).is_null()
        && access::verifyServiceToken(sign(Json::object({{"sub", "a"}, {"nbf", issued}})), key, issued).is_object(),
        "time claims differ");
    // jsonwebtoken signs the same bytes for the same claims.
    require(sign(Json::object({{"sub", "user-1"}, {"role", "general"}, {"iat", issued}, {"exp", 4'070'908'800}}))
        == vectors::hs256, "issued token differs from Node's");
    const auto none = portus::base64url_encode(R"({"alg":"none"})") + '.' + portus::base64url_encode(R"({"sub":"a"})");
    require(access::verifyServiceToken(none + '.', key, issued).is_null()
        && access::verifyServiceToken(none + ".AAAA", key, issued).is_null()
        && access::verifyServiceToken(vectors::accessAssertion, key, issued).is_null(), "foreign algorithm accepted");
    for (const char* malformed : {"", ".", "..", "a.b", "a.b.c.d", "a.b.c"})
        require(access::verifyServiceToken(malformed, key, issued).is_null(), "malformed token accepted");
}

void checkPaseto() {
    std::string key;
    require(portus::base64_decode(vectors::pasetoKey, key), "key vector broken");
    const auto verify = [&](std::string_view token, std::int64_t seconds = issued + 60) {
        return access::verifyPaseto(token, key, audience, seconds * 1000);
    };
    require(verify(vectors::paseto).at("displayName") == "Person" && verify(vectors::pasetoWithFooter).at("sub") == "user-1",
        "Node's PASETO refused");
    require(verify(vectors::pasetoOtherAudience).is_null() && verify(vectors::paseto, issued - 11).is_null(),
        "audience or issue time not checked");
    require(verify(vectors::pasetoExpired, issued + 86'399).is_object() && verify(vectors::pasetoExpired, issued + 86'400).is_null(),
        "PASETO expiry differs");
    require(verify(tampered(vectors::paseto, 2)).is_null() && verify("v4.public.").is_null() && verify("v4.public.AAAA").is_null()
        && verify(std::string(vectors::paseto) + ".a2lkLTE").is_null()
        && access::verifyPaseto(vectors::paseto, std::string(32, 'k'), audience, issued * 1000).is_null()
        && access::verifyPaseto(vectors::paseto, "short", audience, issued * 1000).is_null(), "forged PASETO accepted");

    access::PasetoKeys keys;
    int fetched = 0;
    int status = 500;
    const actio::Fetch fetch = [&](const std::string& url, const portus::FetchRequest&) {
        ++fetched;
        require(url == "http://cernere.test/.well-known/cernere-public-key", "key address differs");
        portus::FetchResponse response;
        response.status = status;
        response.body = Json::object({{"keys", Json::array({
            Json::object({{"kid", "short"}, {"public_key", "AAAA"}}), Json::object({{"public_key", vectors::pasetoKey}}),
            Json::object({{"kid", "zero"}, {"public_key", portus::base64_encode(std::string(32, '\1'))}}),
            Json::object({{"kid", "k"}, {"public_key", vectors::pasetoKey}})})}}).dump();
        return response;
    };
    const auto now = (issued + 60) * 1000;
    keys.ensure(fetch, "http://cernere.test/", now);
    keys.ensure(fetch, "http://cernere.test/", now + 29'999);
    require(fetched == 1 && keys.verify(vectors::paseto, audience, now).is_null(), "failed download retried at once");
    status = 200;
    keys.ensure(fetch, "http://cernere.test/", now + 30'000);
    keys.ensure(fetch, "http://cernere.test/", now + 90'000);
    require(fetched == 2 && keys.verify(vectors::paseto, audience, now).at("role") == "admin", "keys not kept");
    require(keys.verify(vectors::pasetoOtherKind, audience, now).is_null(), "a token of another kind signed in");
}

// The length prefix of PASETO's pre-authentication encoding; every length here fits the low four bytes.
std::string length(std::uint32_t value) {
    std::string out(8, '\0');
    for (int byte = 0; byte < 4; ++byte) out[byte] = static_cast<char>((value >> (8 * byte)) & 0xff);
    return out;
}

// A clock ahead of ours may date iat and nbf in the near future, never the expiry.
void checkPasetoClock() {
    const std::string seed(32, '\7');  // a fixed test key, not a credential
    const access::PublicKey pair(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, actio::byteData(seed), seed.size()),
                                 EVP_PKEY_free);
    std::string key(32, '\0');
    std::size_t keySize = key.size();
    require(pair && EVP_PKEY_get_raw_public_key(pair.get(), actio::writableBytes(key), &keySize) == 1, "test key broken");
    const auto accepted = [&](Json claims) {
        claims.set("aud", audience);
        const std::string header = "v4.public.";
        const auto message = claims.dump();
        const auto signedPart = length(4) + length(header.size()) + header + length(message.size()) + message + length(0) + length(0);
        std::string signature(64, '\0');
        std::size_t size = signature.size();
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        require(context && EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, pair.get()) == 1
            && EVP_DigestSign(context.get(), actio::writableBytes(signature), &size, actio::byteData(signedPart), signedPart.size()) == 1,
            "test token not signed");
        return !access::verifyPaseto(header + portus::base64url_encode(message + signature), key, audience, issued * 1000).is_null();
    };
    for (const char* name : {"iat", "nbf"}) {
        require(accepted(Json::object({{name, "2026-01-01T00:00:00.001Z"}}))
            && accepted(Json::object({{name, "2026-01-01T00:00:10.000Z"}})), "a slightly fast issuer refused");
        require(!accepted(Json::object({{name, "2026-01-01T00:00:10.001Z"}})), "a token from the future accepted");
    }
    require(accepted(Json::object({{"iat", "2026-01-01T00:00:05Z"}, {"exp", "2026-01-01T00:00:00.001Z"}}))
        && !accepted(Json::object({{"iat", "2026-01-01T00:00:05Z"}, {"exp", "2026-01-01T00:00:00Z"}}))
        && !accepted(Json::object({{"exp", "2025-12-31T23:59:59.999Z"}})), "the skew reached the expiry");
}

void checkIsoTime() {
    require(access::parseIsoTime("2026-01-01T00:00:00Z") == issued * 1000
        && access::parseIsoTime("2026-01-01T09:00:00.250+09:00") == issued * 1000 + 250
        && access::parseIsoTime("2025-12-31T19:00:00-05:00") == issued * 1000, "ISO time differs");
    for (const char* bad : {"", "2026-01-01", "2026-02-30T00:00:00Z", "2026-01-01T24:00:00Z", "2026-01-01T00:00:00",
                            "2026-01-01T00:00:00.Z", "2026-01-01T00:00:00Zx", "-026-01-01T00:00:00Z"})
        require(!access::parseIsoTime(bad), "invalid time accepted");
}

void checkAccessVerifier() {
    access::CfAccess config{"team.cloudflareaccess.com", {"aud0", "aud1"}, "https://actio.example.test", "actio.example.test"};
    std::int64_t now = (issued + 60) * 1000;
    int fetched = 0;
    bool reachable = true;
    std::string kid = "key-1";
    const actio::Fetch fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        ++fetched;
        require(url == "https://team.cloudflareaccess.com/cdn-cgi/access/certs" && request.timeout_ms == 10'000,
            "certificate request differs");
        if (!reachable) throw portus::FetchError("unreachable");
        portus::FetchResponse response;
        response.status = 200;
        response.body = Json::object({{"keys", Json::array({Json::object({{"kid", "ec"}, {"kty", "EC"}}),
            Json::object({{"kid", kid}, {"kty", "RSA"}, {"n", vectors::accessJwkModulus}, {"e", "AQAB"}})})}}).dump();
        return response;
    };
    const auto clock = [&] { return now; };
    access::AccessVerifier verifier(config, fetch, clock);
    require(!verifier.keyKnown(vectors::accessAssertion), "key known before it was fetched");
    const auto visitor = verifier.verify(vectors::accessAssertion);
    require(visitor && visitor->email == "owner@example.test" && fetched == 1, "Node's assertion refused");
    require(verifier.keyKnown(vectors::accessAssertion) && verifier.verify(vectors::accessAssertion) && fetched == 1,
        "keys fetched again");
    require(!verifier.verify(tampered(vectors::accessAssertion, 1)) && !verifier.verify(tampered(vectors::accessAssertion, 2))
        && !verifier.verify(vectors::hs256) && !verifier.verify("x") && fetched == 1, "forged assertion accepted");
    // The assertion lives until 01:00:00 and the skew is a minute.
    now = (issued + 3'659) * 1000;
    require(verifier.verify(vectors::accessAssertion).has_value(), "skew not granted");
    now = (issued + 3'660) * 1000;
    require(!verifier.verify(vectors::accessAssertion), "expired assertion accepted");
    now = (issued - 61) * 1000;
    require(!verifier.verify(vectors::accessAssertion), "assertion accepted before its time");

    now = issued * 1000;
    auto other = config;
    other.audiences = {"aud2"};
    require(!access::AccessVerifier(other, fetch, clock).verify(vectors::accessAssertion), "audience not checked");
    other.audiences.clear();
    require(access::AccessVerifier(other, fetch, clock).verify(vectors::accessAssertion).has_value(), "empty audience list refused");

    // An unknown key is looked up at most every 30 seconds, and nothing passes while the keys are out of reach.
    fetched = 0;
    reachable = false;
    access::AccessVerifier cold(config, fetch, clock);
    require(!cold.verify(vectors::accessAssertion) && !cold.verify(vectors::accessAssertion) && fetched == 1, "refetched at once");
    reachable = true;
    now += 29'999;
    require(!cold.verify(vectors::accessAssertion) && fetched == 1, "refetched too early");
    now += 1;
    require(cold.verify(vectors::accessAssertion).has_value() && fetched == 2, "never recovered");
}

void checkSessionCache() {
    access::SessionCache cache;
    const access::SessionCache::Clock::time_point start{};
    cache.save({"u", "Name", "mail@example.test", "general"}, start);
    require(cache.reconcile({"u", "", "", "general"}, start).name == "Name", "matching role lost the cached name");
    require(cache.reconcile({"u", "", "", "admin"}, start).role == "admin" && cache.find("u", start)->role == "admin"
        && cache.find("u", start)->name.empty(), "token role did not win");
    require(!cache.find("u", start + std::chrono::hours(1)), "entry outlived an hour");
    cache.forget("u");
    require(!cache.find("u", start), "entry not forgotten");
}
}

int main() try {
    checkServiceTokens();
    checkPaseto();
    checkPasetoClock();
    checkIsoTime();
    checkAccessVerifier();
    checkSessionCache();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
