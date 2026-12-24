// Domain: project-management
#pragma once
#include <stdexcept>
#include <string>
#include <string_view>

namespace actio {
inline constexpr std::string_view pmTokenPrefix = "enc:v1:";
std::string sealPmToken(std::string_view plaintext, std::string_view key);
// The token could not be opened. The message never holds the token or the key.
class PmTokenError : public std::runtime_error { using std::runtime_error::runtime_error; };
// Decrypt a stored token. Rows written before encryption existed hold plain text, which is returned as it is.
std::string openPmToken(std::string_view stored, std::string_view key);
}
