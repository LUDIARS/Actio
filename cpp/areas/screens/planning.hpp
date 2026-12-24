// Domain: web-frontend
#pragma once
// /tasks/planning: one page made of parts that load and refresh on their own. This header is what the parts share.
//
// A part is an element with an id. No part stands inside another, except where a form names only the inner one.
// planning.cpp puts them in order; each other file fills its own and registers the forms it owns. A part is built only
// when the browser asked for it, so a change reads no more than it shows.
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "parts.hpp"
#include "screen.hpp"

namespace actio::screens {
class Planning {
public:
    // Reads the address, or for a form the address it was sent from and its own teamId and sprintId.
    explicit Planning(Screen& screen);

    Screen& screen;
    std::string team, sprint;
    bool all = false;

    std::string address() const;
    // "/api/teams/<team>/planning" + rest, and "/api/teams/<team>" + rest.
    std::string api(std::string_view rest = "") const;
    std::string teamApi(std::string_view rest) const;

    // Read once, on first use. A failure is kept in `error`, and the value reads as empty.
    const portus::Json& teams();
    const portus::Json& data();
    const portus::Json& current();
    const portus::Json& members();
    const portus::Json& projects();
    // The tasks the table shows.
    std::vector<const portus::Json*> visibleTasks();
    // The selected sprint, or null when the team has no such sprint.
    const portus::Json& sprintRow();
    bool canEdit();
    std::string error;
    int status = 200;

    // Whether to build any of these parts. A refused form answers a script with its own part only, so what the reader
    // typed elsewhere stays.
    bool wants(std::initializer_list<std::string_view> parts) const;
    void only(std::vector<std::string> parts);

    // Every value sent under a name, such as ticked checkboxes.
    std::vector<std::string> sent(std::string_view name) const;
    bool has(std::string_view name) const { return fields_.find(name) != nullptr; }

    // A form that was refused shows its reason in slot(form) and keeps what was typed.
    void refuse(std::string form, std::string reason, int status);
    bool refused(std::string_view form) const { return !refused_.empty() && refused_ == form; }
    std::string typed(std::string_view form, std::string_view name, std::string_view usual = "") const;
    Html slot(std::string_view form) const;

    // The answer of the phase form, which already read everything its part shows.
    std::optional<Html> phasePanel;

private:
    const portus::Json& read(std::optional<portus::Json>& kept, const std::string& target);
    portus::Json fields_;
    std::optional<portus::Json> teams_, data_, current_, members_, projects_;
    std::optional<std::vector<std::string>> only_;
    std::string refused_, reason_;
};

// The whole page, or the parts the browser asked for.
portus::Reply showPlanning(Planning& plan);
// After a change: back to the page, or the refused form inside `part`.
portus::Reply finishPlanning(Planning& plan, std::string form, std::string part, const Answer& answer, const std::string& next = "");

// The way back and the team, for every form of this page. The way back also says which sprint and view are open, and
// the browser fills it in anew, because most forms stay on the page when those change.
Html planningFields(const Planning& plan);
// The same for a form about the selected sprint.
Html sprintFields(const Planning& plan);
Html optionRow(std::string_view value, std::string_view label, std::string_view chosen);
// People, then AI members in a group of their own that a change of the members can replace.
Html assigneeOptions(Planning& plan, std::string_view groupId, std::string_view chosen);
// A number field: empty stays null, words stay words for the API to refuse.
portus::Json numberOf(const std::string& typed);
// "2026-12-31T18:00" in Japan time as the UTC instant the API takes.
std::string instantOf(const std::string& typed);
std::string textOr(const portus::Json& value, std::string_view usual);

// ---- The parts ----
Html sprintParts(Planning& plan);            // planning_sprint.cpp
Html newSprintPart(Planning& plan);
Html phasePart(Planning& plan);              // planning_phase.cpp
Html aiMembersPart(Planning& plan);          // planning_members.cpp
Html praeformaPart(Planning& plan);          // planning_praeforma.cpp
Html guidancePart(Planning& plan);           // planning_guidance.cpp

void addSprintForms(Screens& screens);
void addPhaseForms(Screens& screens);
void addMemberForms(Screens& screens);
void addPraeformaForms(Screens& screens);
}
