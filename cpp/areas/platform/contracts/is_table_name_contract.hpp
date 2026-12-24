// Domain: administration
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// An accepted name cannot leave the double quotes it is placed in.
inline const auto is_table_name_contract = augur::post_only([](bool accepted, std::string_view name) {
    return !accepted || (!name.empty() && name.find_first_of("\"\\; \t\r\n") == std::string_view::npos
        && !name.contains('\0'));
});
}
