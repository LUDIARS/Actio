// Domain: team-management
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include "actio/area.hpp"

namespace actio::team {
// JavaScript's text.slice(0, units). A pair cut in half keeps its first half, as Node sends it.
std::string clipUtf16(std::string_view utf8, std::size_t units);
// Milliseconds since the epoch of a YYYY-MM-DDTHH:MM:SS.mmmZ value, the only form Actio's rows are read in.
std::optional<std::int64_t> epochMillis(std::string_view iso);
// A configured service address without its trailing slashes. Empty when unset.
std::string serviceBase(const Services& services, const std::string& key);
// ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$, the project codes Concordia's ledger accepts.
bool ledgerProjectCode(std::string_view code);
}
