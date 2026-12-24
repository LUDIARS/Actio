// Domain: identity-access
#pragma once
#include <string>
#include <string_view>

namespace actio {
// Answer whether the secret matches a bcryptjs $2a$, $2b$ or $2y$ hash, comparing in constant time.
// Malformed hashes and work factors outside 4-16 never match.
bool verifyBcrypt(std::string_view secret, std::string_view hash);
// Hash a secret with a fresh salt as bcryptjs 3 does: $2b$ with work factor 10. About 60 ms of CPU.
std::string hashBcrypt(std::string_view secret);
}
