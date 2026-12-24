// Domain: sprint-human-gates
#pragma once
// JavaScript string slicing. A cut inside a surrogate pair leaves half of it, which Portus's JSON carries as
// WTF-8 and writes as the same \u escape Node stores.
#include <string>
#include <string_view>

namespace actio::sprint {
std::u16string jsText(std::string_view wtf8);
std::string storedText(std::u16string_view text);
}
