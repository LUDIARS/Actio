// Domain: project-management
#pragma once
#include <functional>
#include <memory>
#include <span>
#include "actio/area.hpp"

namespace actio::pm {
// Leases with a fresh deadline for every step, for work that outlives one request: a sync alternates between
// PostgreSQL and slow external services. Call release() before outbound HTTP.
class Database {
public:
    explicit Database(Services& services) : services(services) {}

    portus::DbConnection& connection();
    static portus::DbDeadline deadline() { return std::chrono::steady_clock::now() + std::chrono::seconds(8); }
    std::vector<portus::DbRow> query(std::string_view sql, std::vector<portus::DbText> params,
                                     std::size_t rows) {
        return connection().query({sql, std::move(params), rows}, deadline());
    }
    void transaction(const std::function<void()>& work);
    void release() { lease_.reset(); }

    Services& services;

private:
    std::unique_ptr<portus::DbConnection> lease_;
};
}
