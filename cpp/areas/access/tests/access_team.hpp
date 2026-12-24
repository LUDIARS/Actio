// Domain: identity-access
#pragma once
// A deployment behind Cloudflare Access, and the team that signs its assertions.
#include <map>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include "fixture.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "tokens.hpp"

inline constexpr const char* publicHost = "actio.example.test";
inline const std::map<std::string, std::string> tunnel{
    {"ACTIO_CLOUDFLARE_ENABLED", "1"}, {"ACTIO_CF_ACCESS_TEAM_DOMAIN", "Team.cloudflareaccess.com"},
    {"ACTIO_CF_PUBLIC_ORIGIN", "https://actio.example.test"}};

// A Cloudflare Access team with one key made for this run.
struct Team {
    actio::access::PublicKey key{EVP_RSA_gen(2048), EVP_PKEY_free};

    portus::FetchResponse answer(const std::string& url) const {
        require(url == "https://team.cloudflareaccess.com/cdn-cgi/access/certs", "asked somebody else for the keys");
        portus::FetchResponse response;
        response.status = 200;
        response.body = certs();
        return response;
    }
    std::string certs() const {
        BIGNUM* modulus = nullptr;
        require(EVP_PKEY_get_bn_param(key.get(), OSSL_PKEY_PARAM_RSA_N, &modulus) == 1, "no test key");
        std::string raw(static_cast<std::size_t>(BN_num_bytes(modulus)), '\0');
        BN_bn2bin(modulus, reinterpret_cast<unsigned char*>(raw.data()));
        BN_free(modulus);
        return portus::Json::object({{"keys", portus::Json::array({portus::Json::object({{"kid", "k"}, {"kty", "RSA"},
            {"n", portus::base64url_encode(raw)}, {"e", "AQAB"}})})}}).dump();
    }
    std::string assertion(const char* issuer = "https://team.cloudflareaccess.com") const {
        const auto now = portus::now_ms() / 1000;
        const auto text = portus::base64url_encode(R"({"alg":"RS256","kid":"k"})") + '.' + portus::base64url_encode(
            portus::Json::object({{"iss", issuer}, {"exp", now + 600}, {"email", "owner@example.test"}}).dump());
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        std::string signature(256, '\0');
        std::size_t size = signature.size();
        require(EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) == 1
            && EVP_DigestSign(context.get(), reinterpret_cast<unsigned char*>(signature.data()), &size,
                              reinterpret_cast<const unsigned char*>(text.data()), text.size()) == 1, "signing failed");
        return text + '.' + portus::base64url_encode(signature);
    }
};
