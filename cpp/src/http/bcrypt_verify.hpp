#pragma once
#include <string_view>

namespace actio {
// Answer whether the secret matches a bcryptjs $2a$, $2b$ or $2y$ hash, comparing in constant time.
// Malformed hashes and work factors outside 4-16 never match.
bool verifyBcrypt(std::string_view secret, std::string_view hash);
}
