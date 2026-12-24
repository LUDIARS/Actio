// Domain: sprint-human-gates
#pragma once
#include <map>
#include <string>
#include <string_view>

namespace actio::sprint {
// ACTIO_SPRINT_CC_ADMINS, "alias:discordId" separated by commas, as Discord ID to alias. One malformed or repeated
// entry empties the whole list, so a typo never widens who may decide.
std::map<std::string, std::string> parseCcAdmins(std::string_view setting);
}
