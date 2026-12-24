// Domain: group-collaboration
#pragma once
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../groups.hpp"

namespace actio::contracts {
// A role change stores the submitted role, which is never the owner's.
inline const auto change_member_role = augur::post_only(
    [](const std::string& stored, const actio::collab::Session&, std::string_view, std::string_view,
       const portus::Json& role) {
        return (stored == "leader" || stored == "member") && role.as_string() == stored;
    });
}
