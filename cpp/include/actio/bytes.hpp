// Domain: service-runtime
#pragma once
// Text as the unsigned bytes that OpenSSL's C API takes.
#include <string>
#include <string_view>

namespace actio {
inline const unsigned char* byteData(std::string_view text) {
    return reinterpret_cast<const unsigned char*>(text.data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): OpenSSL の C API は unsigned char で受ける (§C2.5)
}
inline unsigned char* writableBytes(std::string& text) {
    return reinterpret_cast<unsigned char*>(text.data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): OpenSSL の C API は unsigned char へ書く (§C2.5)
}
}
