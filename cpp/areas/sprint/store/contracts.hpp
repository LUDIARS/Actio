#pragma once
// The request bodies of the phase routes (modules/task/sprint-gates/contracts.ts). Members come back in the schema's
// order because the decision's stored request hash covers them.
#include "portus/json.hpp"

namespace actio::sprint {
inline constexpr const char* phaseActions[] = {"approve", "reject", "hold", "resume", "resubmit"};
bool isPhaseAction(const portus::Json& value);

portus::Json parseContext(const portus::Json& body);
// `eventPrefix` names where the answer came from (`ui:`, `sm:`), so answers of different origins never share an ID.
portus::Json parseDecision(const portus::Json& body, std::string_view eventPrefix);
}
