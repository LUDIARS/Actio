// Domain: identity-access
#include "tokens.hpp"
#include <charconv>
#include <chrono>
#include <cmath>
#include <openssl/evp.h>
#include "actio/bytes.hpp"
#include "portus/crypto.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr std::string_view header = "v4.public.";
constexpr std::size_t signatureBytes = 64;
// Cernere's clock may run a little ahead of ours: a token it has just issued is not from the future.
// The bound that FAPI 2.0 (5.3.2.1) asks for, and the same as Portus's. It never extends exp.
constexpr std::int64_t maxFutureSkewMs = 10'000;

// PASETO's pre-authentication encoding: a count, then every piece behind its length, all little-endian 64 bit.
void appendLength(std::string& out, std::uint64_t value) {
    for (int byte = 0; byte < 8; ++byte) out += static_cast<char>((value >> (8 * byte)) & (byte == 7 ? 0x7f : 0xff));
}

std::string preAuth(std::initializer_list<std::string_view> pieces) {
    std::string out;
    appendLength(out, pieces.size());
    for (const auto piece : pieces) {
        appendLength(out, piece.size());
        out += piece;
    }
    return out;
}

bool verifyEd25519(std::string_view key, std::string_view message, std::string_view signature) {
    const auto* raw = byteData(key);
    const PublicKey publicKey(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, raw, key.size()), EVP_PKEY_free);
    const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    return publicKey && context && EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, publicKey.get()) == 1
        && EVP_DigestVerify(context.get(), byteData(signature), signature.size(),
                            byteData(message), message.size()) == 1;
}

// The claim checks of the `paseto` package: a registered claim of the wrong type refuses the token.
// Only the skew granted to iat and nbf differs; the package grants none.
bool claimsHold(const Json& claims, std::string_view audience, std::int64_t now) {
    for (const char* name : {"iss", "sub"})
        if (const auto* value = claims.find(name); value && !value->is_string()) return false;
    if (claims.at("aud") != Json(audience)) return false;
    for (const char* name : {"iat", "nbf", "exp"}) {
        const auto* value = claims.find(name);
        if (!value) continue;
        const auto time = parseIsoTime(value->as_string());
        if (!time) return false;
        if (std::string_view(name) == "exp" ? *time <= now : *time > now + maxFutureSkewMs) return false;
    }
    return true;
}

// Read exactly `digits` digits and the separator that must follow them ('\0' for none).
bool take(std::string_view& text, std::size_t digits, char separator, int& out) {
    if (text.size() < digits) return false;
    const auto* end = text.data() + digits;
    const auto parsed = std::from_chars(text.data(), end, out);
    if (parsed.ec != std::errc{} || parsed.ptr != end || text.front() == '-') return false;
    text.remove_prefix(digits);
    if (separator == '\0') return true;
    if (!text.starts_with(separator)) return false;
    text.remove_prefix(1);
    return true;
}
}

std::optional<std::int64_t> parseIsoTime(std::string_view text) {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (!take(text, 4, '-', year) || !take(text, 2, '-', month) || !take(text, 2, 'T', day) || !take(text, 2, ':', hour)
        || !take(text, 2, ':', minute) || !take(text, 2, '\0', second)) return std::nullopt;
    const std::chrono::year_month_day date{std::chrono::year(year), std::chrono::month(static_cast<unsigned>(month)),
                                           std::chrono::day(static_cast<unsigned>(day))};
    if (!date.ok() || hour > 23 || minute > 59 || second > 59) return std::nullopt;
    std::int64_t millis = 0;
    if (text.starts_with('.')) {
        text.remove_prefix(1);
        std::int64_t scale = 100;
        std::size_t digits = 0;
        for (; digits < text.size() && text[digits] >= '0' && text[digits] <= '9'; ++digits, scale /= 10)
            millis += (text[digits] - '0') * scale;
        if (digits == 0) return std::nullopt;
        text.remove_prefix(digits);
    }
    std::int64_t offset = 0;
    if (text != "Z") {
        int hours = 0, minutes = 0;
        const bool behind = text.starts_with('-');
        if (!behind && !text.starts_with('+')) return std::nullopt;
        text.remove_prefix(1);
        if (!take(text, 2, ':', hours) || !take(text, 2, '\0', minutes) || !text.empty() || hours > 23 || minutes > 59)
            return std::nullopt;
        offset = (hours * 60 + minutes) * (behind ? -60'000LL : 60'000LL);
    }
    const auto days = std::chrono::sys_days(date).time_since_epoch().count();
    return ((days * 24LL + hour) * 60 + minute) * 60'000 + second * 1000LL + millis - offset;
}

Json verifyPaseto(std::string_view token, std::string_view key, std::string_view audience, std::int64_t nowMs) {
    if (key.size() != 32 || !token.starts_with(header)) return {};
    token.remove_prefix(header.size());
    const auto dot = token.find('.');
    std::string body, footer;
    if (!portus::base64_decode(token.substr(0, dot), body) || body.size() <= signatureBytes) return {};
    if (dot != std::string_view::npos && !portus::base64_decode(token.substr(dot + 1), footer)) return {};
    const auto message = std::string_view(body).substr(0, body.size() - signatureBytes);
    const auto signature = std::string_view(body).substr(message.size());
    // Version 4 authenticates an implicit assertion as well; Cernere uses none.
    if (!verifyEd25519(key, preAuth({header, message, footer, ""}), signature)) return {};
    try {
        const auto claims = Json::parse(message);
        return claims.is_object() && claimsHold(claims, audience, nowMs) ? claims : Json();
    } catch (const portus::JsonError&) {
        return {};
    }
}
}
