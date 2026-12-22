#include "job.hpp"
#include <cstdio>
#include "control.hpp"

namespace actio::sprint {
void runAutonomousSprints(Call& call) {
    for (const auto& run : loopsToRun(call)) {
        if (call.services.stopping()) return;
        try {
            advanceLoop(call, run);
        } catch (const std::exception&) {
            if (call.services.stopping()) return;
            // As in Node, the reason stays out of the log: it can quote task text.
            std::fputs("[autonomous-sprint] 自律スプリントの進行処理に失敗しました\n", stderr);
            call.releaseDb();
        }
    }
}
}
