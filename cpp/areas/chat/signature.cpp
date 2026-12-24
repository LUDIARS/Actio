// Domain: external-modules
#include "signature.hpp"
#include <cmath>
#include <memory>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:b30f6948 */
#include "contracts/signature_contract.hpp" /* augur-inject:contract-predicate:dc9b1682 */

namespace actio::chat {
namespace {
std::string fromHex(std::string_view text) {
    const auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    std::string bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) bytes += static_cast<char>(digit(text[i]) << 4 | digit(text[i + 1]));
    return bytes;
}

const unsigned char* bytes(const std::string& text) { return reinterpret_cast<const unsigned char*>(text.data()); }
}

bool validDiscordSignature(std::string_view body, std::string_view timestamp, std::string_view signature,
                           std::string_view key, std::int64_t now) { return ::augur::invoke_observed(::augur::ContractSpec{"C-260", "9995218d", "areas/chat/signature.cpp:21"}, actio::chat::contracts::discord_signature, [&]() -> bool { /* augur-inject:contract-wrap:9995218d */
    if (!allDigits(timestamp) || !allHex(signature, 128) || !allHex(key, 64)) return false;
    const auto seconds = toNumber(timestamp);
    if (!seconds || std::abs(static_cast<double>(now) - *seconds * 1000) > 300'000) return false;
    const auto rawKey = fromHex(key), rawSignature = fromHex(signature);
    const auto message = std::string(timestamp) + std::string(body);
    const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> publicKey(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, bytes(rawKey), rawKey.size()), EVP_PKEY_free);
    const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    return publicKey && context
        && EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, publicKey.get()) == 1
        && EVP_DigestVerify(context.get(), bytes(rawSignature), rawSignature.size(), bytes(message), message.size()) == 1;
}, body, timestamp, signature, key, now); /* augur-inject:contract-end:9995218d */ }

bool sameSecret(std::string_view actual, std::string_view expected) {
    return actual.size() == expected.size() && CRYPTO_memcmp(actual.data(), expected.data(), actual.size()) == 0;
}
}
