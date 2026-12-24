// Domain: external-modules
#pragma once
#include <string>
#include <string_view>
#include "../input/shape.hpp"
#include "../store/sql.hpp"

namespace actio::plansupport {
const shape::Type& manifestShape();
const shape::Type& implementationActionShape();

// Task completion and human acceptance are separate facts. Missing or cancelled work never counts as done.
std::string implementationState(const portus::Json& subject, const portus::Json& tasks, bool confirmed);
std::string implementationFingerprint(const portus::Json& subject, const portus::Json& tasks);

// Where one Pf project's subjects are recorded.
struct ImplementationScope { std::string team, project; };
portus::Json listImplementation(const Sql& sql, const ImplementationScope& scope, const portus::Json& subjects);
// Links a task, creates a backlog task or records the confirmation, then returns the subject's new review.
portus::Json changeImplementation(const Sql& sql, const ImplementationScope& scope, const portus::Json& subject,
                                  const std::string& actor, const portus::Json& input, std::int64_t now);
}
