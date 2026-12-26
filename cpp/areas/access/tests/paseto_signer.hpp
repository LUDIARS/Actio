// Domain: identity-access
#pragma once
// Signs v4.public tokens with a key made in the test, for claims that no recorded token has.
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <openssl/evp.h>
#include "actio/bytes.hpp"
#include "portus/crypto.hpp"
#include "portus/json.hpp"

namespace paseto_test {
class Signer {
public:
    Signer() {
        std::size_t size = publicKey_.size();
        if (!pair_ || EVP_PKEY_get_raw_public_key(pair_.get(), actio::writableBytes(publicKey_), &size) != 1)
            throw std::runtime_error("no key for the test");
    }
    // The raw 32 bytes.
    const std::string& publicKey() const { return publicKey_; }

    std::string sign(const portus::Json& claims) const {
        const std::string header = "v4.public.";
        const auto message = claims.dump();
        const auto covered = length(4) + length(header.size()) + header + length(message.size()) + message + length(0) + length(0);
        std::string signature(64, '\0');
        std::size_t size = signature.size();
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (!context || EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, pair_.get()) != 1
            || EVP_DigestSign(context.get(), actio::writableBytes(signature), &size, actio::byteData(covered), covered.size()) != 1)
            throw std::runtime_error("the test token was not signed");
        return header + portus::base64url_encode(message + signature);
    }

private:
    // The length prefix of the pre-authentication encoding.
    static std::string length(std::uint64_t value) {
        std::string out;
        for (int byte = 0; byte < 8; ++byte) out += static_cast<char>((value >> (8 * byte)) & 0xff);
        return out;
    }

    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pair_{EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), EVP_PKEY_free};
    std::string publicKey_ = std::string(32, '\0');
};
}
