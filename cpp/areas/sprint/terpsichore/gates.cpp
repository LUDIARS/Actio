// Domain: sprint-human-gates
#include "actio/sprint/gates.hpp"
#include "store/phases.hpp"

namespace actio::sprint {
portus::Json gateView(Call& call, std::string_view team, std::string_view sprint) {
    return viewPhase(call, std::string(team), std::string(sprint));
}
}
