// Domain: planning-support
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "portus/json.hpp"

namespace actio::plansupport {
// Pf's /api/projects/:pid/revision-tasks answers (pf-live-review/1), validated and tied to the requested project.
// They throw when an answer is out of contract or belongs elsewhere.
portus::Json parseRevisionTaskList(const portus::Json& raw, const std::string& project);
portus::Json parseRevisionTaskDetail(const portus::Json& raw, const std::string& project, const std::string& task);
void checkRevisionTaskUpdate(const portus::Json& raw, const std::string& project, const std::string& task);
const std::vector<std::string>& revisionTaskStatuses();

// `N. [kind: target] note`, one line per annotation, unknown kinds included.
std::string revisionAnnotationLine(const portus::Json& annotation, std::size_t index);
std::string revisionSceneName(const portus::Json& detail);
// The Actio path that relays one shot. Pf's own image address is never handed out.
struct RevisionTarget { std::string team, project, task; };
std::string revisionImagePath(const RevisionTarget& target, const std::string& shot);
// Shots of the detail whose image still exists.
std::vector<std::string> revisionShots(const portus::Json& detail);
std::string revisionTaskRequirements(const portus::Json& detail, const std::string& note, const RevisionTarget& target);

// The refusal for a task closed in Pf, or nullopt when it may be registered.
std::optional<std::string> admitRevisionRegistration(const portus::Json& task);
// The write-back for a registered task, or nullopt when Pf already has it or the task is closed.
std::optional<portus::Json> planRevisionWriteback(const portus::Json& task, const std::string& actioTask);
}
