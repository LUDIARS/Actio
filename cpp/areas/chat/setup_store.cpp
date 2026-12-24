// Domain: external-modules
#include "setup_store.hpp"
#include <algorithm>
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "team_settings.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;

bool sameChannel(const Json& a, const Json& b) {
    return a.at("workspaceId") == b.at("workspaceId") && a.at("backlogChannelId") == b.at("backlogChannelId");
}
}

std::string SetupStore::createTeam(std::string_view name, std::string_view actor, std::int64_t now) {
    const auto id = "at-team-" + portus::uuidv4(), at = portus::iso_time(now);
    const auto origin = Json::object({{"origin", "actio"}}).dump();
    const auto settings = mergeTeamSettings(Json::object(), Json::object()).dump();
    records_.transaction(id, [&](Tx& tx) {
        tx.run("INSERT INTO team_refs(id,slug,name,cc_settings,settings,synced_at) VALUES($1,$2,$3,$4,$5,$6)",
               {id, id, name, origin, settings, at});
        tx.run("INSERT INTO team_members(team_id,user_id,role) VALUES($1,$2,'leader')", {id, actor});
        tx.put(id, "local-team", id, Json::object({{"id", id}, {"actor", actor}, {"createdAt", at}}), now);
    });
    return id;
}

std::string SetupStore::createProject(std::string_view code, std::string_view name, const std::vector<std::string>& teams,
                                      std::string_view actor, std::int64_t now) {
    const auto id = "local:" + std::string(code), at = portus::iso_time(now);
    records_.transaction("chat-projects", [&](Tx& tx) {
        if (!tx.query("SELECT 1 FROM project_refs WHERE code=$1", {id}).empty())
            throw ChatError("同じコードのプロジェクトが存在します");
        auto all = Json::array(), distinct = Json::array();
        for (const auto& team : teams) {
            const auto rows = tx.query("SELECT role FROM team_members WHERE team_id=$1 AND user_id=$2", {team, actor});
            if (rows.empty() || rows.front().at(0) != "leader")
                throw ChatError("所属先すべてのチームのリーダー権限が必要です", 403);
            all.push_back(team);
            if (std::ranges::find(distinct.items(), Json(team)) == distinct.items().end()) distinct.push_back(team);
        }
        const auto owners = distinct.dump();
        tx.run("INSERT INTO project_refs(code,name,team_ids,synced_at,removed_at) VALUES($1,$2,$3,$4,NULL)",
               {id, name, owners, at});
        tx.put(teams.front(), "local-project", id, Json::object({{"code", id}, {"actor", actor}, {"teamIds", all}}), now);
    });
    return id;
}

Json SetupStore::saveConnection(const Json& value, double revision, std::int64_t now, std::string_view destinationActor) {
    const auto& team = textAt(value, "teamId");
    const auto& platform = textAt(value, "platform");
    const bool enabled = value.at("enabled").as_bool();
    return records_.transaction("chat-connections", [&](Tx& tx) {
        const auto current = tx.get(team, "connection", platform);
        requireRevision(current.at("revision").as_number(), revision);
        // One monitored channel cannot import the same people's messages into unrelated teams.
        std::vector<Json> existing;
        for (const auto& row : tx.queryAll("SELECT body FROM task_chat_records WHERE kind='connection'", {}))
            existing.push_back(parseJson(row.at(0).value()));
        if (std::ranges::any_of(existing, [&](const Json& other) {
                return other.at("teamId") == value.at("teamId") && other.at("platform") != value.at("platform");
            })) throw ChatError("チームの接続先はDiscordまたはSlackの一方です。履歴を維持する移行が必要です");
        if (std::ranges::any_of(existing, [&](const Json& other) {
                return other.at("teamId") != value.at("teamId") && other.at("platform") == value.at("platform")
                    && sameChannel(other, value);
            })) throw ChatError("このチャンネルは別チームへ接続済みです");
        if (!current.is_null() && !sameChannel(current, value)) {
            if (destinationActor.empty())
                throw ChatError("履歴を保護するため通常の設定保存では接続先を変更できません。停止して投稿先変更を使用してください");
            if (current.at("enabled").as_bool() || enabled) throw ChatError("投稿先変更の前後は接続を停止してください");
            if (!tx.query("SELECT id FROM task_chat_records WHERE team_id=$1 AND (kind IN ('intake','surface') "
                          "OR (kind='outbox' AND state<>'sent')) LIMIT 1", {team}).empty())
                throw ChatError("受付・スプリント・未完了配送があるため投稿先を変更できません");
            tx.put(team, "connection-history", textAt(current, "platform") + ':' + current.at("revision").dump(),
                   Json::object({{"connection", current}, {"actor", destinationActor}, {"changedAt", portus::iso_time(now)}}), now);
        }
        auto saved = with(value, {{"revision", revision + 1}});
        if (enabled && !current.at("enabled").as_bool()) saved.set("enabledAt", portus::iso_time(now));
        else if (const auto* since = current.find("enabledAt")) saved.set("enabledAt", *since);
        tx.put(team, "connection", platform, saved, now, enabled ? "enabled" : "disabled", revision + 1);
        return saved;
    });
}

Json SetupStore::changeDestination(const Json& value, double revision, std::string_view actor, std::int64_t now) {
    const auto owner = "destination-" + portus::uuidv4();
    if (!records_.lease(owner, now, 300'000))
        throw ChatError("配送処理中です。停止したまま少し待って再試行してください");
    try {
        auto saved = saveConnection(value, revision, now, actor);
        records_.releaseLease(owner);
        return saved;
    } catch (...) {
        records_.abandonLease(owner);
        throw;
    }
}
}
