// Domain: service-runtime
#include "sign.hpp"
#include <array>
#include <format>
#include <memory>
#include <stdexcept>
#include <openssl/evp.h>
#include "actio/bytes.hpp"
#include "portus/crypto.hpp"

namespace actio::replay {
std::string signEd25519(const std::string& seed, std::string_view message) {
    std::string raw;
    if (!portus::hex_decode(seed, raw)) throw std::invalid_argument("an Ed25519 seed is hexadecimal");
    const std::unique_ptr<EVP_PKEY, decltype([](EVP_PKEY* key) { EVP_PKEY_free(key); })> key(
        EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, byteData(raw), raw.size()));
    const std::unique_ptr<EVP_MD_CTX, decltype([](EVP_MD_CTX* context) { EVP_MD_CTX_free(context); })> context(EVP_MD_CTX_new());
    std::array<unsigned char, 64> signature{};
    auto size = signature.size();
    if (!key || !context || EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, key.get()) != 1
        || EVP_DigestSign(context.get(), signature.data(), &size, byteData(message), message.size()) != 1) throw std::runtime_error("cannot sign");
    std::string text;
    for (const auto byte : signature) text += std::format("{:02x}", byte);
    return text;
}
}
