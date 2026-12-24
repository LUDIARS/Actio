// Domain: planning-support
#pragma once
#include <string_view>

namespace actio::plansupport {
// a.localeCompare(b) in the root collation: negative, zero or positive.
int localeCompare(std::string_view a, std::string_view b);
}
