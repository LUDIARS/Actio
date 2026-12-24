// Domain: external-modules
#include "js_order.hpp"
#include <memory>
#include "planning_icu.hpp"
#include "planning_unicode.hpp"
#ifndef _WIN32
#include <unicode/ucol.h>
#endif

namespace actio::plansupport {
int localeCompare(std::string_view a, std::string_view b) {
    // Collators are not safe to share between threads.
    thread_local const auto collator = [] {
        UErrorCode status = U_ZERO_ERROR;
        std::unique_ptr<UCollator, decltype(&ucol_close)> opened(ucol_open("", &status), &ucol_close);
        checkIcu(status);
        return opened;
    }();
    const auto left = planningUtf16(a), right = planningUtf16(b);
    const auto order = ucol_strcoll(collator.get(), left.c_str(), icuLength(left.size()), right.c_str(), icuLength(right.size()));
    return order == UCOL_LESS ? -1 : order == UCOL_GREATER ? 1 : 0;
}
}
