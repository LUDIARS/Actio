// Domain: chat-integration
// Discord's request signature. The vectors come from Node: crypto.sign(null, "1790510400" + body, key).
#include "signature.hpp"
#include "fixture.hpp"

namespace {
using namespace actio::chat;
using test::require;
constexpr const char* key = "31debe55d37c722768b137131caa6087080b2e0b60b94bd785d14575cfa498bc";
constexpr const char* signature = "0908e8f5ef14d0ed04fa51399cb2f2c7538c84607f8bb395374ab176a89244b58e56e9fbef1248d7d6566ffa2d08ab1a3671be1944ff1834e9853aae2fba1d0b";
}

int main() {
    return test::runTests([] {
        const std::string body = "{\"type\":1,\"name\":\"追加\"}", at = "1790510400";
        const std::int64_t now = 1790510400000;
        require(validDiscordSignature(body, at, signature, key, now), "valid signature refused");
        require(validDiscordSignature(body, at, signature, key, now + 300000) && validDiscordSignature(body, at, signature, key, now - 300000),
            "five minutes are allowed");
        require(!validDiscordSignature(body, at, signature, key, now + 300001) && !validDiscordSignature(body, at, signature, key, now - 300001),
            "stale time accepted");
        require(!validDiscordSignature(body + " ", at, signature, key, now) && !validDiscordSignature(body, "1790510401", signature, key, now),
            "changed message accepted");
        std::string other = key;
        other.back() = other.back() == '0' ? '1' : '0';
        require(!validDiscordSignature(body, at, signature, other, now), "another key accepted");
        const std::string shaped = signature;
        for (const auto& bad : {std::string(), shaped.substr(2), shaped + "00", "zz" + shaped.substr(2)})
            require(!validDiscordSignature(body, at, bad, key, now), "malformed signature accepted");
        for (const char* bad : {"", "00", "302a300506032b6570032100"})
            require(!validDiscordSignature(body, at, signature, bad, now), "malformed key accepted");
        for (const char* bad : {"", " 1790510400", "1790510400.0", "-1790510400", "99999999999999999999999999"})
            require(!validDiscordSignature(body, bad, signature, key, now), "malformed time accepted");
        require(sameSecret("Bearer a", "Bearer a") && !sameSecret("Bearer a", "Bearer b") && !sameSecret("Bearer", "Bearer a"),
            "secret comparison differs");
    });
}
