// Domain: sprint-human-gates
#pragma once
#include <cstdint>
#include <string>
#include "portus/util.hpp"

namespace actio::sprint {
// One operation uses one moment for every row it writes, as Node passes one Date through a transaction.
struct Moment {
    std::int64_t ms = portus::now_ms();
    std::string iso = portus::iso_time(ms);
};
}
