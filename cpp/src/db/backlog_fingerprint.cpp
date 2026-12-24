// Domain: sprint-human-gates
#include "backlog_fingerprint.hpp"
#include <charconv>
#include <cmath>
#include <stdexcept>
#include "actio/numeric.hpp"
#include "portus/crypto.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:eb88dc90 */
#include "../../contracts/backlog_fingerprint_contract.hpp" /* augur-inject:contract-predicate:3c61885e */

namespace actio {
namespace {
using portus::Json;

// JSON.stringify uses shortest round-trip digits, with fixed notation at [1e-6, 1e21).
void appendNumber(std::string& json, double number) {
    if (!std::isfinite(number)) { json += "null"; return; }
    if (number == 0) { json += '0'; return; }
    if (number < 0) { json += '-'; number = -number; }
    char buffer[32];
    const auto converted = std::to_chars(buffer, buffer + sizeof buffer, number, std::chars_format::scientific);
    if (converted.ec != std::errc{}) throw std::logic_error("Cannot serialize a backlog number");
    const std::string_view scientific(buffer, converted.ptr);
    const auto e = scientific.find('e');
    // to_chars always signs the exponent, and from_chars reads no plus sign.
    const auto exponent = requireNumber<int>(scientific.substr(scientific[e + 1] == '+' ? e + 2 : e + 1));
    if (exponent < -6 || exponent >= 21) {
        json += scientific.substr(0, e + 1);
        if (exponent >= 0) json += '+';
        json += std::to_string(exponent);
        return;
    }
    std::string digits(scientific.substr(0, e));
    std::erase(digits, '.');
    const auto point = exponent + 1;
    if (point <= 0) {
        json += "0.";
        json.append(static_cast<std::size_t>(-point), '0');
        json += digits;
    } else if (static_cast<std::size_t>(point) >= digits.size()) {
        json += digits;
        json.append(static_cast<std::size_t>(point) - digits.size(), '0');
    } else {
        digits.insert(static_cast<std::size_t>(point), 1, '.');
        json += digits;
    }
}

void appendString(std::string& json, std::string_view value) {
    // Portus quotes DEL and uses long escapes for backspace and form feed.
    constexpr std::string_view special = "\b\f\x7f";
    json += '"';
    while (true) {
        const auto end = value.find_first_of(special);
        const auto quoted = portus::json_quote(value.substr(0, end));
        json.append(quoted, 1, quoted.size() - 2);
        if (end == std::string_view::npos) break;
        switch (value[end]) {
        case '\b': json += "\\b"; break;
        case '\f': json += "\\f"; break;
        default: json += value[end]; break;
        }
        value.remove_prefix(end + 1);
    }
    json += '"';
}

void appendJson(std::string& json, const Json& value) {
    if (value.is_object()) {
        json += '{';
        bool first = true;
        for (const auto& [key, field] : value.members()) {
            if (!first) json += ',';
            first = false;
            appendString(json, key);
            json += ':';
            appendJson(json, field);
        }
        json += '}';
    } else if (value.is_array()) {
        json += '[';
        bool first = true;
        for (const auto& item : value.items()) {
            if (!first) json += ',';
            first = false;
            appendJson(json, item);
        }
        json += ']';
    } else if (value.is_number()) {
        appendNumber(json, value.as_number());
    } else if (value.is_string()) {
        appendString(json, value.as_string());
    } else {
        json += value.dump();
    }
}
}

std::string backlogFingerprint(const portus::Json& row) { return ::augur::invoke_observed(::augur::ContractSpec{"C-78", "d85919d5", "src/db/backlog_fingerprint.cpp:97", 0.01}, actio::contracts::backlog_fingerprint, [&]() -> std::string { /* augur-inject:contract-wrap:d85919d5 */
    std::string json;
    appendJson(json, row);
    return portus::hex(portus::sha256(json));
}, row); /* augur-inject:contract-end:d85919d5 */ }
}
