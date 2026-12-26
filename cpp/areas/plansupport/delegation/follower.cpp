// Domain: planning-support
#include "follower.hpp"
#include <algorithm>
#include "actio/log.hpp"
#include "prompt.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;
constexpr std::size_t readAtOnce = 50;

// The same text for the same row, because Concordia compares a request that is sent again.
Json requestFor(const Delegated& batch) {
    return Json::object({{"requestKey", "terpsichore:" + batch.execution}, {"project", batch.project},
        {"title", batch.project + " のバックログ " + std::to_string(batch.tasks) + " 件の実装"},
        {"body", executionPrompt(batch.team, batch.project, batch.execution, batch.actor)}, {"reference", batch.execution}});
}

// A state this version does not know has not ended, unless Concordia says so.
std::string executionState(const Json& delegation) {
    const auto& state = delegation.at("state").as_string();
    if (delegation.at("final").as_bool()) return state == "done" ? "completed" : "failed";
    return state == "unknown" ? "unknown" : "running";
}
}

std::string DelegationFollower::send(Call& call, const Delegated& batch) {
    const auto desk = call.services.delegations;
    if (!desk) throw DelegationError(DelegationError::Kind::Unsettled, "Concordia への接続が設定されていません");
    call.releaseDb();
    const auto delegation = desk->submit(requestFor(batch));
    settle(call, batch, delegation);
    return delegation.at("id").as_string();
}

std::string DelegationFollower::submit(Call& call, const Delegated& batch) {
    try {
        const auto id = send(call, batch);
        watch(call.services, id);
        return id;
    } catch (const DelegationError& error) {
        // Only the answer to the first send proves that Concordia holds nothing.
        const bool refused = error.kind == DelegationError::Kind::Refused;
        observeExecution(Sql(call.db(), call.deadline), batch.execution, std::string(delegationMark), refused ? "failed" : "unknown");
        throw;
    }
}

void DelegationFollower::follow(Call& call, Watch renew) {
    const auto desk = call.services.delegations;
    if (!desk) return;
    const auto open = openDelegations(Sql(call.db(), call.deadline));
    call.releaseDb();
    std::vector<Delegated> taken;
    for (const auto& batch : open) {
        if (!batch.id.empty()) {
            taken.push_back(batch);
            continue;
        }
        try {
            const auto id = send(call, batch);
            if (renew == Watch::Renew) watch(call.services, id);
        } catch (const DelegationError& error) {
            logWarn("[delegation] " + batch.execution + " is still unconfirmed: " + error.what());
            const std::lock_guard lock(mutex_);
            progress_[batch.execution] = {"", error.what()};
        }
    }
    for (std::size_t first = 0; first < taken.size(); first += readAtOnce) {
        const auto last = std::min(first + readAtOnce, taken.size());
        std::vector<std::string> ids;
        for (auto i = first; i < last; ++i) ids.push_back(taken[i].id);
        const auto found = desk->read(ids);
        for (auto i = first; i < last; ++i) {
            const auto delegation = std::ranges::find_if(found, [&](const Json& one) { return one.at("id").as_string() == taken[i].id; });
            if (delegation == found.end()) {
                logWarn("[delegation] Concordia does not know " + taken[i].execution);
                continue;
            }
            settle(call, taken[i], *delegation);
            if (renew == Watch::Renew && !delegation->at("final").as_bool()) watch(call.services, taken[i].id);
        }
        call.releaseDb();
    }
}

void DelegationFollower::settle(Call& call, const Delegated& batch, const Json& delegation) {
    const auto id = delegation.at("id").as_string(), state = executionState(delegation);
    {
        const std::lock_guard lock(mutex_);
        progress_[batch.execution] = {delegation.at("state").as_string(), delegation.at("reason").as_string()};
    }
    if (id != batch.id || state != batch.state)
        observeExecution(Sql(call.db(), call.deadline), batch.execution, std::string(delegationMark) + id, state);
}

void DelegationFollower::watch(Services& services, const std::string& id) {
    {
        const std::lock_guard lock(mutex_);
        if (!watched_.insert(id).second) return;
    }
    // Weak, because the watch may outlast both.
    const auto moved = [self = weak_from_this(), owner = services.weak_from_this()] {
        const auto follower = self.lock();
        if (const auto alive = owner.lock(); follower && alive) follower->wake(*alive, Watch::Keep);
    };
    services.delegations->watch(id, moved, [self = weak_from_this(), id, moved] {
        if (const auto follower = self.lock()) {
            const std::lock_guard lock(follower->mutex_);
            follower->watched_.erase(id);
        }
        // Reads the end. A delegation that goes on is watched again by the next Watch::Renew, never at once: a watch that
        // cannot start would otherwise repeat without a pause.
        moved();
    });
}

void DelegationFollower::wake(Services& services, Watch renew) {
    if (waking_.exchange(true)) return;
    const bool accepted = services.defer("delegation", std::chrono::seconds(60), [self = shared_from_this(), renew](Call& call) {
        // Before the reads, so that a change during them brings another run.
        self->waking_ = false;
        self->follow(call, renew);
    });
    if (!accepted) waking_ = false;
}

std::optional<DelegationFollower::Progress> DelegationFollower::progress(const std::string& execution) const {
    const std::lock_guard lock(mutex_);
    const auto found = progress_.find(execution);
    return found == progress_.end() ? std::nullopt : std::optional(found->second);
}
}
