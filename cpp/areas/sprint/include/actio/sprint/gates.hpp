// Domain: sprint-human-gates
#pragma once
#include <string_view>
#include "actio/area.hpp"

namespace actio::sprint {
// The phase view of one sprint, as Node's SprintGateStore.view: snapshot, state, history and delivery.
// Reading can write: when the observed state moved on, it is saved before the view is built. Runs its own
// transaction, so never call it inside one. An unknown sprint is a 404 WriteError.
portus::Json gateView(Call& call, std::string_view team, std::string_view sprint);
}
