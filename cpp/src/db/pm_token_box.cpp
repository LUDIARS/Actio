// Domain: project-management
#include "pm_token_box.hpp"
#include <array>
#include <limits>
#include <memory>
#include <openssl/evp.h>
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
struct DerivedKey {
    std::array<unsigned char, 32> bytes{};
    ~DerivedKey() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};
}

std::string sealPmToken(std::string_view plaintext, std::string_view key) {
    if (key.size() < 32)
        throw WriteError("ACTIO_CONFIG_KEY が未設定のため、接続トークンを保存できません (Excubitor から注入してください)", 503);
    if (plaintext.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) - 16)
        throw WriteError("sourceConfig.token is too long");
    const auto salt = portus::random_bytes(16);
    const auto iv = portus::random_bytes(12);
    DerivedKey derived;
    // Node's scryptSync defaults, followed by AES-256-GCM with no AAD.
    if (EVP_PBE_scrypt(key.data(), key.size(), reinterpret_cast<const unsigned char*>(salt.data()),
                       salt.size(), 16384, 8, 1, 32 * 1024 * 1024,
                       derived.bytes.data(), derived.bytes.size()) != 1)
        throw std::runtime_error("PM token key derivation failed");
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    std::string ciphertext(plaintext.size() + 16, '\0');
    std::string tag(16, '\0');
    auto* output = reinterpret_cast<unsigned char*>(ciphertext.data());
    int written = 0;
    int tail = 0;
    if (!cipher || EVP_EncryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, derived.bytes.data(),
                                     reinterpret_cast<const unsigned char*>(iv.data())) != 1
        || EVP_EncryptUpdate(cipher.get(), output, &written,
                            reinterpret_cast<const unsigned char*>(plaintext.data()),
                            static_cast<int>(plaintext.size())) != 1
        || EVP_EncryptFinal_ex(cipher.get(), output + written, &tail) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_GET_TAG, static_cast<int>(tag.size()), tag.data()) != 1)
        throw std::runtime_error("PM token encryption failed");
    ciphertext.resize(static_cast<std::size_t>(written + tail));
    return std::string(pmTokenPrefix) + portus::base64_encode(salt) + ':' + portus::base64_encode(iv)
        + ':' + portus::base64_encode(tag) + ':' + portus::base64_encode(ciphertext);
}

std::string openPmToken(std::string_view stored, std::string_view key) {
    if (!stored.starts_with(pmTokenPrefix)) return std::string(stored);
    if (key.size() < 32)
        throw PmTokenError("ACTIO_CONFIG_KEY が未設定のため、接続トークンを保存できません (Excubitor から注入してください)");
    const auto parts = portus::split(stored.substr(pmTokenPrefix.size()), ':');
    std::array<std::string, 4> bytes;
    if (parts.size() != bytes.size()) throw PmTokenError("接続トークンの暗号文の形式が不正です");
    for (std::size_t i = 0; i < parts.size(); ++i)
        if (!portus::base64_decode(parts.at(i), bytes.at(i))) throw PmTokenError("接続トークンの暗号文の形式が不正です");
    auto& [salt, iv, tag, ciphertext] = bytes;
    if (iv.size() != 12 || tag.size() != 16 || ciphertext.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw PmTokenError("接続トークンの暗号文の形式が不正です");
    DerivedKey derived;
    if (EVP_PBE_scrypt(key.data(), key.size(), reinterpret_cast<const unsigned char*>(salt.data()),
                       salt.size(), 16384, 8, 1, 32 * 1024 * 1024,
                       derived.bytes.data(), derived.bytes.size()) != 1)
        throw PmTokenError("PM token key derivation failed");
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    std::string plaintext(ciphertext.size() + 16, '\0');
    auto* output = reinterpret_cast<unsigned char*>(plaintext.data());
    int written = 0;
    int tail = 0;
    if (!cipher || EVP_DecryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, derived.bytes.data(),
                                     reinterpret_cast<const unsigned char*>(iv.data())) != 1
        || EVP_DecryptUpdate(cipher.get(), output, &written,
                            reinterpret_cast<const unsigned char*>(ciphertext.data()),
                            static_cast<int>(ciphertext.size())) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_SET_TAG, static_cast<int>(tag.size()), tag.data()) != 1
        || EVP_DecryptFinal_ex(cipher.get(), output + written, &tail) != 1)
        // Node's message for a wrong key or a changed ciphertext.
        throw PmTokenError("Unsupported state or unable to authenticate data");
    plaintext.resize(static_cast<std::size_t>(written + tail));
    return plaintext;
}
}
