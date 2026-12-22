#include "actio/sprint/gates.hpp"
#include "write_input.hpp"

namespace actio::sprint {
// The phase rules are not in this repository yet, so callers build and link but every read is refused.
portus::Json gateView(Call&, std::string_view, std::string_view) {
    throw WriteError("スプリントのフェーズは C++ 版でまだ利用できません", 503);
}
}
