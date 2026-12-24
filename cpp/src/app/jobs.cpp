// Domain: service-runtime
#include "actio/app.hpp"
#include <atomic>
#include <stdexcept>
#include "actio/local_owner.hpp"
#include "actio/log.hpp"
#include "portus/util.hpp"

namespace actio {
struct JobRunner::Entry {
    explicit Entry(Job value) : job(std::move(value)) {}
    Job job;
    std::uint64_t timer = 0;
    std::atomic<bool> busy{false};
    // Last member: destruction joins the thread before the job goes away.
    portus::ThreadPool worker{1, 1};
};

bool backgroundJobsEnabled(const Setting& setting) {
    const auto injected = setting("ACTIO_BACKGROUND_JOBS");
    const auto value = portus::trim(injected);
    if (value.empty() || value == "0") return false;
    if (value != "1") throw std::invalid_argument("ACTIO_BACKGROUND_JOBS must be 0 or 1");
    return true;
}

JobRunner::JobRunner(portus::EventLoop& loop, std::shared_ptr<Services> services, std::vector<Job> jobs)
    : loop_(loop), services_(std::move(services)) {
    for (auto& job : jobs) {
        const auto entry = entries_.emplace_back(std::make_shared<Entry>(std::move(job)));
        entry->timer = loop_.set_timer(static_cast<int>(entry->job.interval.count()), [this, entry] { submit(entry); }, true);
        if (entry->job.runAtStart) submit(entry);
    }
}

JobRunner::~JobRunner() {
    for (const auto& entry : entries_) loop_.cancel_timer(entry->timer);
}

void JobRunner::submit(const std::shared_ptr<Entry>& entry) {
    if (services_->stopping() || entry->busy.exchange(true)) return;
    const bool accepted = entry->worker.submit([services = services_, entry = entry.get()] {
        try {
            // Jobs act for the system, so they carry no principal and take their own locks.
            Call call(*services, Principal{}, std::chrono::steady_clock::now() + entry->job.timeout);
            entry->job.run(call);
        } catch (const std::exception& error) {
            logWarn("[job] " + entry->job.name + " failed: " + error.what());
        }
        entry->busy = false;
    });
    if (!accepted) entry->busy = false;
}
}
