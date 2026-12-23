#include "sync.hpp"
#include <algorithm>
#include <cstdio>
#include "concordia_get.hpp"
#include "portus/util.hpp"
#include "project_plan.hpp"
#include "rows.hpp"
#include "team_settings.hpp"
#include "text.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:7e91e8a9 */
#include "contracts/team_sync_scopes_contract.hpp" /* augur-inject:contract-predicate:bb21a640 */

namespace actio::team {
namespace {
using portus::Json;

void warn(const std::string& message) { std::fprintf(stderr, "%s\n", message.c_str()); }

Json repositoryIds(const Json& submitted) {
    auto ids = Json::array();
    for (const auto& id : submitted.items()) {
        const auto& text = id.as_string();
        if (!text.empty() && utf16Length(text) <= 128 && text.find_first_of(std::string_view("\\/\0\r\n", 5)) == std::string::npos)
            ids.push_back(id);
    }
    return ids;
}

std::optional<CcTeam> parseTeam(const Json& team) {
    const auto& id = team.at("id").as_string();
    const auto& slug = team.at("slug").as_string();
    const auto& name = team.at("name").as_string();
    const auto* settings = team.find("settings");
    if (id.empty() || slug.empty() || name.empty() || (settings && !settings->is_object())) return std::nullopt;
    auto kept = Json::object();
    if (settings) {
        for (const auto& [key, value] : settings->members()) {
            if (key != "repos" && key != "repo_ids" && key != "subsidiary_id") kept.set(key, value);
        }
    }
    const auto& listed = team.at("repo_ids").is_null() && settings ? settings->at("repo_ids") : team.at("repo_ids");
    kept.set("repo_ids", repositoryIds(listed));
    return CcTeam{id, slug, name, std::move(kept)};
}

// application/x-www-form-urlencoded, as URLSearchParams writes a value.
std::string formEncode(std::string_view value) {
    std::string encoded;
    for (const auto c : portus::percent_encode_component(value)) {
        switch (c) {
        case '!': encoded += "%21"; break;
        case '\'': encoded += "%27"; break;
        case '(': encoded += "%28"; break;
        case ')': encoded += "%29"; break;
        case '~': encoded += "%7E"; break;
        default: encoded += c;
        }
    }
    for (auto at = encoded.find("%20"); at != std::string::npos; at = encoded.find("%20", at)) encoded.replace(at, 3, "+");
    return encoded;
}

// The payload, or the reason there is none.
struct Answer {
    Json payload;
    std::string failure;
};
Answer read(Call& call, const std::string& url, const std::string& label) {
    call.releaseDb();
    const auto response = concordiaGet(call.services, url);
    if (!response) {
        warn(label + " Cc へ到達できません。既存キャッシュで続行します");
        return {{}, "unreachable"};
    }
    if (!response->ok()) {
        warn(label + " Cc が HTTP " + std::to_string(response->status) + " を返しました。既存キャッシュで続行します");
        return {{}, "unreachable"};
    }
    return {responseJson(*response), {}};
}

void storeTeams(Call& call, const std::vector<CcTeam>& teams, const Scope& scope) {
    const auto syncedAt = portus::iso_time(portus::now_ms());
    // Actio's own settings are written once, when the team first appears.
    const auto initial = mergeTeamSettings(Json::object(), Json::object()).dump();
    for (const auto& team : teams) {
        auto settings = team.ccSettings;
        // Which subsidiary was asked decides the scope, never what Concordia wrote into the settings.
        if (scope) settings.set("subsidiary_id", *scope);
        const auto document = settings.dump();
        call.db().query({R"sql(
            INSERT INTO team_refs (id, slug, name, cc_settings, settings, synced_at)
            VALUES ($1, $2, $3, $4::jsonb, $5::jsonb, $6::timestamp)
            ON CONFLICT (id) DO UPDATE SET slug = EXCLUDED.slug, name = EXCLUDED.name,
                cc_settings = EXCLUDED.cc_settings, synced_at = EXCLUDED.synced_at
            )sql", {team.id, team.slug, team.name, document, initial, syncedAt}, 0}, call.deadline);
    }
}

ScopeResult syncTeamScope(Call& call, const std::string& base, const Scope& scope) {
    const auto answer = read(call, base + "/v1/teams" + (scope ? "?subsidiary_id=" + formEncode(*scope) : ""), "[team-sync]");
    if (!answer.failure.empty()) return {scope, 0, answer.failure};
    const auto teams = parseCcTeams(answer.payload);
    if (!teams) {
        warn("[team-sync] Cc /v1/teams の応答形が想定外のため同期を skip します");
        return {scope, 0, "malformed"};
    }
    try {
        storeTeams(call, *teams, scope);
    } catch (const std::exception&) {
        call.releaseDb();
        warn("[team-sync] チームキャッシュの保存に失敗しました。次回 tick で再試行します");
        return {scope, 0, "persistence"};
    }
    return {scope, teams->size(), {}};
}

ProjectTeams storedProjectTeams(Call& call) {
    ProjectTeams stored;
    // Includes removed projects: one that returns with the same team has not changed.
    forEachRow(call.db(), call.deadline, "SELECT code, team_ids::text FROM project_refs WHERE code > $1 ORDER BY code LIMIT 1024",
               {}, [&](const portus::DbRow& row) {
        auto& ids = stored[row.at(0).value()];
        const auto teams = Json::parse(row.at(1).value_or("[]"));
        for (const auto& id : teams.items()) ids.push_back(id.as_string());
    });
    return stored;
}

std::uint64_t changeTasks(Call& call, std::string_view sql, const std::string& code, const std::string& value,
                          const std::string& at) {
    return call.db().command({sql, {code, value, at}, 0}, call.deadline).affected_rows;
}

// project_refs changes last, so a run that stops halfway finds the same differences again.
void applyProjects(Call& call, const std::vector<CcProject>& projects, ProjectSync& result) {
    const auto at = portus::iso_time(portus::now_ms());
    const auto previous = storedProjectTeams(call);
    for (const auto& rename : planProjectRenames(projects))
        result.renamedTasks += changeTasks(call,
            "UPDATE tasks SET project_id = $2, updated_at = $3::timestamp WHERE project_id = $1", rename.from, rename.to, at);
    // A sprint belongs to a team, so its tasks keep theirs.
    for (const auto& binding : planTeamBindings(projects, previous))
        result.boundTasks += changeTasks(call, "UPDATE tasks SET team_id = $2, updated_at = $3::timestamp "
            "WHERE project_id = $1 AND team_id IS NULL AND sprint_id IS NULL", binding.code, binding.teamId, at);
    auto codes = Json::array();
    for (const auto& project : projects) {
        codes.push_back(project.code);
        auto teamIds = Json::array();
        for (const auto& id : project.teamIds) teamIds.push_back(id);
        const auto encoded = teamIds.dump();
        call.db().query({R"sql(
            INSERT INTO project_refs (code, name, team_ids, synced_at, removed_at)
            VALUES ($1, $2, $3::jsonb, $4::timestamp, NULL)
            ON CONFLICT (code) DO UPDATE SET name = EXCLUDED.name, team_ids = EXCLUDED.team_ids,
                synced_at = EXCLUDED.synced_at, removed_at = NULL
            )sql", {project.code, project.name, encoded, at}, 0}, call.deadline);
    }
    const auto kept = codes.dump();
    call.db().query({R"sql(
        UPDATE project_refs SET removed_at = $1::timestamp WHERE removed_at IS NULL AND code NOT LIKE 'local:%'
            AND code NOT IN (SELECT json_array_elements_text($2::json))
        )sql", {at, kept}, 0}, call.deadline);
}
}

std::optional<std::vector<CcTeam>> parseCcTeams(const Json& payload) {
    const auto* listed = payload.find("teams");
    if (!listed || !listed->is_array()) return std::nullopt;
    std::vector<CcTeam> teams;
    for (const auto& entry : listed->items()) {
        auto team = parseTeam(entry);
        if (!team) return std::nullopt;
        teams.push_back(std::move(*team));
    }
    return teams;
}

std::vector<Scope> configuredScopes(const Services& services) {
    std::vector<Scope> scopes{std::nullopt};
    for (const auto& part : portus::split(services.setting("ACTIO_CC_SUBSIDIARY_IDS"), ',')) {
        const Scope id{std::string(portus::trim(part))};
        if (!id->empty() && std::ranges::find(scopes, id) == scopes.end()) scopes.push_back(id);
    }
    return scopes;
}

std::vector<ScopeResult> syncTeamScopes(Call& call, const std::string& base, const std::vector<Scope>& scopes) { return ::augur::invoke_observed(::augur::ContractSpec{"C-193", "33b533f1", "areas/team/sync.cpp:187"}, actio::contracts::team_sync_scopes, [&]() -> std::vector<ScopeResult> { /* augur-inject:contract-wrap:33b533f1 */
    std::vector<ScopeResult> results;
    for (const auto& scope : scopes) {
        results.push_back(syncTeamScope(call, base, scope));
        if (const auto& failure = results.back().failure; !failure.empty())
            warn("[team-sync] " + scope.value_or("本社") + " の同期に失敗しました (" + failure + ")");
    }
    return results;
}, call, base, scopes); /* augur-inject:contract-end:33b533f1 */ }

ProjectSync syncProjects(Call& call, const std::string& base) {
    ProjectSync result;
    const auto answer = read(call, base + "/v1/project-codes/admin", "[project-sync]");
    if (!answer.failure.empty()) {
        result.failure = answer.failure;
        return result;
    }
    const auto projects = parseCcProjects(answer.payload);
    if (!projects) {
        warn("[project-sync] Cc /v1/project-codes/admin の応答形が想定外のため同期を skip します");
        result.failure = "malformed";
        return result;
    }
    try {
        applyProjects(call, *projects, result);
        result.synced = projects->size();
    } catch (const std::exception&) {
        call.releaseDb();
        warn("[project-sync] プロジェクトキャッシュの保存に失敗しました。次回 tick で再試行します");
        result.failure = "persistence";
    }
    return result;
}

void runTeamSync(Call& call) {
    const auto base = serviceBase(call.services, "CONCORDIA_URL");
    if (base.empty()) {
        warn("[team-sync] CONCORDIA_URL が未設定のためチームとプロジェクトの同期を skip します");
        return;
    }
    syncTeamScopes(call, base, configuredScopes(call.services));
    syncProjects(call, base);
}
}
