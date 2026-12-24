// Domain: autonomous-sprint
#pragma once
// The row that puts a team's sprint under autonomous control (autonomous_sprint_runs), and its event log.
#include <optional>
#include <string_view>
#include "../store/clock.hpp"
#include "../store/gate.hpp"

namespace actio::sprint {
inline constexpr std::string_view autonomousScope = "autonomous-sprint";

// Fields in Node's LoopRun order, so a stored copy reads the same from both backends.
std::optional<portus::Json> findLoop(Gate& gate, std::string_view team);
std::vector<portus::Json> runningLoops(Gate& gate);
// The API client bound to the loop, and nobody else, may control it.
bool ownsLoop(const std::optional<std::string>& client, std::string_view bound);
// 404 when the team has no loop, or `client` is given and does not own it.
portus::Json getLoop(Gate& gate, std::string_view team, const std::optional<std::string>& client = std::nullopt);
// 409 when people try to decide a sprint that runs autonomously.
void requireManualSprint(Gate& gate, std::string_view team, std::string_view sprint);
void requireRevision(const portus::Json& run, const portus::Json& expected);
void recordLoop(Gate& gate, const portus::Json& run, std::string_view action, const std::string& actor,
                const std::string& reason, const Moment& now);
// Apply `patch` against the revision in `run`, raise it by one and log it. Returns the new row.
portus::Json changeLoop(Gate& gate, portus::Json run, const portus::Json& patch, std::string_view action,
                        const std::string& actor, const std::string& reason, const Moment& now);
// `autonomous-sprint:<run id>`, the actor of steps nobody asked for.
std::string loopActor(const portus::Json& run);
}
