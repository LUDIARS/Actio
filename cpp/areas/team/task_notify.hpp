// Domain: notification-delivery
#pragma once
// The task-notify job: find deadlines coming up, then deliver the outbox.
#include "actio/area.hpp"

namespace actio::team {
struct DeliveryResult {
    std::size_t sent = 0, failed = 0, retrying = 0;
};
// Queue one task.deadline_soon per deadline within the team's notify_before_minutes.
void scanDeadlines(Call& call, std::int64_t nowMs);
// Send up to 50 pending rows. A missing address fails a row at once, anything else after the fifth try.
// Ends early when the process is stopping; what was not delivered stays pending and keeps its attempts.
DeliveryResult deliverPending(Call& call);
void runTaskNotify(Call& call);
}
