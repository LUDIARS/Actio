// Domain: service-runtime
// Moves the clock of the programs that load it (LD_PRELOAD) by ACTIO_CLOCK_SHIFT seconds. The records hold what follows
// from their day: overdue tasks, daily summaries, IDs made from a date. So PostgreSQL, actio_backend and actio_golden
// all replay them on that day. No part of Actio links this. Linux only.
#ifdef __linux__
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <sys/time.h>

namespace {
std::time_t shift() {
    static const char* const seconds = std::getenv("ACTIO_CLOCK_SHIFT");
    static const std::time_t moved = seconds ? std::strtoll(seconds, nullptr, 10) : 0;
    return moved;
}
}

extern "C" {
int clock_gettime(clockid_t clock, timespec* out) noexcept {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): dlsym は関数の場所を void* で返す (§C2.5)
    static const auto real = reinterpret_cast<int (*)(clockid_t, timespec*)>(::dlsym(RTLD_NEXT, "clock_gettime"));
    const int result = real(clock, out);
    // Waiting goes by the other clocks, which stay as they are.
    if (result == 0 && (clock == CLOCK_REALTIME || clock == CLOCK_REALTIME_COARSE)) out->tv_sec += shift();
    return result;
}

int gettimeofday(timeval* out, void*) noexcept {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    *out = {now.tv_sec, now.tv_nsec / 1000};
    return 0;
}

std::time_t time(std::time_t* out) noexcept {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    if (out) *out = now.tv_sec;
    return now.tv_sec;
}
}
#endif
