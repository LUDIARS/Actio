// Domain: autonomous-sprint
#include "job.hpp"
#include "actio/log.hpp"
#include "control.hpp"

namespace actio::sprint {
void runAutonomousSprints(Call& call) {
    const auto runs = loopsToRun(call);
    call.releaseDb();
    for (const auto& run : runs) {
        if (call.services.stopping()) return;
        try {
            auto step = jobStep(call.services);
            advanceLoop(step, run);
        } catch (const std::exception&) {
            if (call.services.stopping()) return;
            // As in Node, the reason stays out of the log: it can quote task text.
            logWarn("[autonomous-sprint] 自律スプリントの進行処理に失敗しました");
        }
    }
}
}
