// Domain: service-runtime
#pragma once
#include <string>
#include <string_view>

namespace actio::replay {
// The Ed25519 signature of `message` in hexadecimal. `seed` is the private key as 64 hexadecimal digits. For made-up keys only.
std::string signEd25519(const std::string& seed, std::string_view message);
}
