// Domain: sprint-human-gates
#include "actio/sprint/gates.hpp"
#include "write_input.hpp"

#if !ACTIO_HAS_TERPSICHORE
namespace actio::sprint {
// Without the judgment engine callers still build and link, but every read is refused. See terpsichore/gates.cpp.
portus::Json gateView(Call&, std::string_view, std::string_view) {
    throw WriteError("スプリントのフェーズはこのビルドでは利用できません", 503);
}
}
#endif
