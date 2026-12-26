// Domain: planning-support
#pragma once
// What Actio needs from Concordia to hand work over: ask once, look, and hear when something moved. The owner approves a
// delegation in Concordia before any AI starts. Contract: spec/interface/delegation.md.
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>
#include "portus/json.hpp"

namespace actio {
class DelegationError : public std::runtime_error {
public:
    enum class Kind {
        Refused,    // Concordia turned this request down. what() is for people
        Unsettled,  // Nobody knows whether it arrived, or it may be sent again as it is
    };
    DelegationError(Kind kind, const std::string& reason) : std::runtime_error(reason), kind(kind) {}
    const Kind kind;
};

// Thread-safety: thread-safe
class DelegationDesk {
public:
    virtual ~DelegationDesk() = default;

    // The same requestKey with the same content is one delegation, however often it is sent. Returns
    // {id, state, final, reason, …}. Throws DelegationError.
    virtual portus::Json submit(const portus::Json& request) = 0;
    // Up to 50 ids. The delegations found, in any order. Throws DelegationError.
    virtual std::vector<portus::Json> read(const std::vector<std::string>& ids) = 0;
    // `moved` whenever the delegation may have changed, then `ended` once: the watch is over, the delegation not
    // necessarily. Both come from other threads and must not wait. After the link has stopped neither is called.
    virtual void watch(const std::string& id, std::function<void()> moved, std::function<void()> ended) = 0;
};
}
