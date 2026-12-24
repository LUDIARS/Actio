// Domain: task-modules
#pragma once
#include <mutex>
#include "portus/json.hpp"

namespace actio {
// Thread-safety: thread-safe
class IssueFields {
public:
    // Replace one module's declarations atomically. An empty object unregisters it.
    void replace(std::string_view module, const portus::Json& definitions);
    portus::Json list() const;
    portus::Json find(std::string_view module, std::string_view field) const;

private:
    mutable std::mutex mutex_;
    portus::Json fields_ = portus::Json::array();
};
}
