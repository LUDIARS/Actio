// Domain: identity-access
// The Blowfish cipher comes from OpenSSL. This file only arranges bcrypt's expensive key schedule
// (EksBlowfish) around it, because OpenSSL does not ship bcrypt.
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/blowfish.h>
#include <openssl/crypto.h>
#include "bcrypt_verify.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "blowfish_pi.hpp"
#include "portus/crypto.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:de918d36 */
#include "../../contracts/bcrypt_verify_contract.hpp" /* augur-inject:contract-predicate:227d2f5a */

namespace actio {
namespace {
constexpr std::string_view alphabet = "./ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
constexpr std::size_t hash_size = 60;
constexpr std::size_t salt_size = 16;
constexpr std::size_t key_limit = 72;
// Node only writes work factor 10; the ceiling bounds the CPU a stored row can demand.
constexpr int max_cost = 16;

using Bytes = std::span<const unsigned char>;

// Copy text into bytes without reinterpreting its storage.
std::vector<unsigned char> bytesOf(std::string_view text) {
    std::vector<unsigned char> bytes;
    bytes.reserve(text.size() + 1);
    for (const char symbol : text) bytes.push_back(static_cast<unsigned char>(symbol));
    return bytes;
}

// Read four bytes as one big-endian word, cycling over the data as bcrypt does.
BF_LONG streamWord(Bytes data, std::size_t& position) {
    BF_LONG word = 0;
    for (int i = 0; i < 4; ++i) {
        word = (word << 8) | data[position];
        position = (position + 1) % data.size();
    }
    return word;
}

class EksState {
public:
    EksState() {
        std::ranges::copy(blowfish_pi::subkeys, key_.P);
        std::ranges::copy(blowfish_pi::boxes, key_.S);
    }
    ~EksState() { OPENSSL_cleanse(&key_, sizeof(key_)); }
    EksState(const EksState&) = delete;
    EksState& operator=(const EksState&) = delete;

    // ExpandKey(state, salt, key). An empty salt is the expand0 variant of the cost loop.
    void expand(Bytes key, Bytes salt) {
        std::size_t keyPosition = 0;
        for (auto& subkey : key_.P) subkey ^= streamWord(key, keyPosition);
        std::size_t saltPosition = 0;
        std::array<BF_LONG, 2> block{0, 0};
        const auto refill = [&](BF_LONG* target) {
            if (!salt.empty()) {
                block[0] ^= streamWord(salt, saltPosition);
                block[1] ^= streamWord(salt, saltPosition);
            }
            BF_encrypt(block.data(), &key_);
            target[0] = block[0];
            target[1] = block[1];
        };
        for (std::size_t i = 0; i < std::size(key_.P); i += 2) refill(&key_.P[i]);
        for (std::size_t i = 0; i < std::size(key_.S); i += 2) refill(&key_.S[i]);
    }

    // Encrypt "OrpheanBeholderScryDoubt" 64 times and return its first 23 bytes.
    std::array<unsigned char, 23> digest() const {
        const auto text = bytesOf("OrpheanBeholderScryDoubt");
        std::array<BF_LONG, 6> words{};
        std::size_t position = 0;
        for (auto& word : words) word = streamWord(text, position);
        for (int round = 0; round < 64; ++round) {
            for (std::size_t i = 0; i < words.size(); i += 2) BF_encrypt(&words[i], &key_);
        }
        std::array<unsigned char, 24> bytes{};
        for (std::size_t i = 0; i < words.size(); ++i) {
            for (std::size_t b = 0; b < 4; ++b)
                bytes[i * 4 + b] = static_cast<unsigned char>((words[i] >> (24 - 8 * b)) & 0xffu);
        }
        std::array<unsigned char, 23> out{};
        std::copy_n(bytes.begin(), out.size(), out.begin());
        OPENSSL_cleanse(bytes.data(), bytes.size());
        return out;
    }

private:
    BF_KEY key_{};
};

std::optional<unsigned char> decodeChar(char symbol) {
    const auto found = alphabet.find(symbol);
    if (found == std::string_view::npos) return std::nullopt;
    return static_cast<unsigned char>(found);
}

// bcrypt's base64 variant without padding; the unused low bits of the last character are dropped.
std::optional<std::array<unsigned char, salt_size>> decodeSalt(std::string_view text) {
    std::array<unsigned char, salt_size> out{};
    std::size_t in = 0;
    std::size_t written = 0;
    const auto next = [&]() {
        const auto decoded = decodeChar(text.at(in));
        ++in;
        return decoded;
    };
    while (written < out.size()) {
        const auto c1 = next();
        const auto c2 = next();
        if (!c1 || !c2) return std::nullopt;
        out[written++] = static_cast<unsigned char>((*c1 << 2) | ((*c2 & 0x30) >> 4));
        if (written >= out.size()) break;
        const auto c3 = next();
        if (!c3) return std::nullopt;
        out[written++] = static_cast<unsigned char>(((*c2 & 0x0f) << 4) | ((*c3 & 0x3c) >> 2));
        if (written >= out.size()) break;
        const auto c4 = next();
        if (!c4) return std::nullopt;
        out[written++] = static_cast<unsigned char>(((*c3 & 0x03) << 6) | *c4);
    }
    return out;
}

void encode(Bytes data, std::string& out) {
    std::size_t i = 0;
    while (i < data.size()) {
        unsigned c1 = data[i++];
        out.push_back(alphabet[c1 >> 2]);
        c1 = (c1 & 0x03) << 4;
        if (i >= data.size()) {
            out.push_back(alphabet[c1]);
            break;
        }
        unsigned c2 = data[i++];
        out.push_back(alphabet[c1 | (c2 >> 4)]);
        c1 = (c2 & 0x0f) << 2;
        if (i >= data.size()) {
            out.push_back(alphabet[c1]);
            break;
        }
        c2 = data[i++];
        out.push_back(alphabet[c1 | (c2 >> 6)]);
        out.push_back(alphabet[c2 & 0x3f]);
    }
}

// Parse "$2?$NN$" and answer the work factor.
std::optional<int> parseCost(std::string_view hash) {
    if (hash.size() != hash_size || !hash.starts_with("$2") || hash[3] != '$' || hash[6] != '$') return std::nullopt;
    if (hash[2] != 'a' && hash[2] != 'b' && hash[2] != 'y') return std::nullopt;
    if (hash[4] < '0' || hash[4] > '9' || hash[5] < '0' || hash[5] > '9') return std::nullopt;
    const int cost = (hash[4] - '0') * 10 + (hash[5] - '0');
    if (cost < 4 || cost > max_cost) return std::nullopt;
    return cost;
}

// The whole hash text for a "$2?$NN$" head, its work factor and salt.
std::string hashWith(std::string_view head, int cost, const std::array<unsigned char, salt_size>& salt,
                     std::string_view secret) {
    // bcryptjs hashes the UTF-8 bytes plus a terminating NUL, keeping at most 72 bytes.
    auto key = bytesOf(secret.substr(0, key_limit));
    if (key.size() < key_limit) key.push_back(0);
    const Bytes keyBytes(key.data(), key.size());
    const Bytes saltBytes(salt.data(), salt.size());

    std::string text(head);
    {
        EksState state;
        state.expand(keyBytes, saltBytes);
        const std::uint64_t rounds = std::uint64_t{1} << cost;
        for (std::uint64_t round = 0; round < rounds; ++round) {
            state.expand(keyBytes, {});
            state.expand(saltBytes, {});
        }
        auto digest = state.digest();
        encode(saltBytes, text);
        encode(Bytes(digest.data(), digest.size()), text);
        OPENSSL_cleanse(digest.data(), digest.size());
    }
    OPENSSL_cleanse(key.data(), key.size());
    return text;
}
}

std::string hashBcrypt(std::string_view secret) {
    std::array<unsigned char, salt_size> salt{};
    std::ranges::transform(portus::random_bytes(salt.size()), salt.begin(),
                           [](char byte) { return static_cast<unsigned char>(byte); });
    return hashWith("$2b$10$", 10, salt, secret);
}

bool verifyBcrypt(std::string_view secret, std::string_view hash) { return ::augur::invoke_observed(::augur::ContractSpec{"C-54", "9659891e", "src/http/bcrypt_verify.cpp:201"}, actio::contracts::bcrypt_verify, [&]() -> bool { /* augur-inject:contract-wrap:9659891e */
    const auto cost = parseCost(hash);
    if (!cost) return false;
    auto salt = decodeSalt(hash.substr(7, 22));
    if (!salt) return false;
    auto expected = hashWith(hash.substr(0, 7), *cost, *salt, secret);
    // bcryptjs compares the rebuilt string, so a salt with stray low bits never matches.
    const bool matched = expected.size() == hash.size() && CRYPTO_memcmp(expected.data(), hash.data(), hash.size()) == 0;
    OPENSSL_cleanse(expected.data(), expected.size());
    return matched;
}, secret, hash); /* augur-inject:contract-end:9659891e */ }
}
