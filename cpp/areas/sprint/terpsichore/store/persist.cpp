// Domain: sprint-human-gates
#include "persist.hpp"
#include "engine.hpp"
#include "portus/id.hpp"
#include "summary.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
Json projection(const std::string& team, const Json& state, const Json& snapshot, const std::string& reason, bool closed) {
    const auto& sprint = snapshot.at("sprint");
    const auto& id = sprint.at("id").as_string();
    auto taskIds = Json::array();
    for (const auto& task : snapshot.at("tasks").items()) taskIds.push_back(task.at("id"));
    return Json::object({{"version", 1}, {"dialogueKey", dialogueKey(team, id)}, {"teamId", team}, {"sprintId", id},
        {"sprintName", sprint.at("name")}, {"phase", state.at("phase")}, {"revision", state.at("revision")},
        {"sourceFingerprint", state.at("sourceFingerprint")}, {"held", state.at("held")},
        {"closed", closed || sprint.at("status") == Json("closed")}, {"reason", reason},
        {"summary", dialogueSummary(snapshot)}, {"taskIds", std::move(taskIds)},
        {"actioPath", "/tasks/planning?teamId=" + portus::percent_encode_component(team) + "&sprintId="
            + portus::percent_encode_component(id)}});
}

// One bound value holds 1 MiB. A large sprint's history copy is longer, so bind it in parts and join them in SQL.
std::string bindText(Args& args, std::string_view text) {
    constexpr std::size_t part = 1000 * 1000;
    std::string expression;
    do {
        auto size = std::min(text.size(), part);
        while (size < text.size() && (static_cast<unsigned char>(text[size]) & 0xc0) == 0x80) --size;
        args.emplace_back(std::string(text.substr(0, size)));
        text.remove_prefix(size);
        expression += (expression.empty() ? "$" : " || $") + std::to_string(args.size()) + "::text";
    } while (!text.empty());
    return expression;
}
}

std::string dialogueKey(std::string_view team, std::string_view sprint) {
    return "actio:" + std::string(team) + ":" + std::string(sprint);
}

void persist(Gate& gate, const Json& row, Json state, const Json& snapshot, const Change& change, const Moment& now) {
    const auto& team = row.at("teamId").as_string();
    const auto& sprint = row.at("sprintId").as_string();
    state.set("sourceFingerprint", readPhaseDocument([&] { return phase::fingerprint(snapshot); }));
    const auto stateText = state.dump();
    const auto revision = state.at("revision").dump();
    if (!gate.changed("UPDATE sprint_gates SET revision = $1, state_json = $2, retrospective = $3, next_sprint_id = $4 "
                      "WHERE team_id = $5 AND sprint_id = $6 AND revision = $7 RETURNING revision",
            {revision, stateText, snapshot.at("retrospective").as_string(),
             nullable(snapshot.at("nextPlan").at("sprint").at("id")), team, sprint, row.at("revision").dump()}))
        throw PlanError("別の判断が先に反映されました。最新の状態を確認してください");

    Args history{change.eventId ? *change.eventId : portus::uuidv4(), team, sprint, change.action, change.actor,
                 change.reason, state.at("phase").as_string(), revision, now.iso, stateText};
    const auto copy = bindText(history, snapshot.dump());
    gate.run("INSERT INTO sprint_gate_history(event_id, team_id, sprint_id, action, actor_id, reason, phase, revision, "
             "created_at, state_json, snapshot_json) VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, " + copy + ")", history);
    if (change.dialogue == Dialogue::Silent) return;

    const auto payload = projection(team, state, snapshot, change.reason, change.dialogue == Dialogue::Close).dump();
    if (change.dialogue == Dialogue::Close) {
        // An autonomous sprint gets no conversation of its own; only an existing one is told that it ended.
        gate.run("UPDATE sprint_gate_outbox SET revision = $1, payload_json = $2, status = 'pending', last_error = NULL "
                 "WHERE team_id = $3 AND sprint_id = $4", {revision, payload, team, sprint});
        return;
    }
    gate.run("INSERT INTO sprint_gate_outbox(team_id, sprint_id, revision, payload_json, status, thread_url, last_error) "
             "VALUES ($1, $2, $3, $4, 'pending', NULL, NULL) ON CONFLICT(team_id, sprint_id) DO UPDATE SET "
             "revision = excluded.revision, payload_json = excluded.payload_json, status = 'pending', last_error = NULL",
             {team, sprint, revision, payload});
}
}
