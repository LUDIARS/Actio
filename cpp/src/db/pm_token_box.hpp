#pragma once
#include <string>
#include <string_view>

namespace actio {
inline constexpr std::string_view pmTokenPrefix = "enc:v1:";
std::string sealPmToken(std::string_view plaintext, std::string_view key);
}
