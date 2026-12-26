// Domain: planning-support
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include "actio/area.hpp"
#include "rows.hpp"

namespace actio::plansupport {
// Hands batches over to Concordia and keeps their rows true until they end, whatever restarts in between. The state always
// comes from reading the delegation; watching it only says when to read.
// Thread-safety: thread-safe
class DelegationFollower : public std::enable_shared_from_this<DelegationFollower> {
public:
    struct Progress { std::string state, reason; };
    enum class Watch { Renew, Keep };

    // The first send of a batch that was just reserved. Returns its delegation id. Throws DelegationError: a refused batch
    // has ended as failed, and any other goes on in follow().
    std::string submit(Call& call, const Delegated& batch);
    // Sends again what nobody confirmed, reads the rest and stores what changed. Watch::Renew also watches every open
    // batch that has no watch.
    void follow(Call& call, Watch watch);
    // follow() after the answer has gone out. Never waits.
    void wake(Services& services, Watch watch);
    // What Concordia last said about a batch. Nothing before the first answer since the start of this process.
    std::optional<Progress> progress(const std::string& execution) const;

private:
    std::string send(Call& call, const Delegated& batch);
    void settle(Call& call, const Delegated& batch, const portus::Json& delegation);
    void watch(Services& services, const std::string& id);

    mutable std::mutex mutex_;
    std::map<std::string, Progress> progress_;
    std::set<std::string> watched_;
    std::atomic<bool> waking_{false};
};
}
