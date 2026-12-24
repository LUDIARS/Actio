// Domain: sprint-human-gates
#pragma once
#ifdef _WIN32
#include <sdkddkver.h>
#include <icu.h>
#else
#include <unicode/unorm2.h>
#include <unicode/uregex.h>
#include <unicode/ustring.h>
#endif
#include <limits>
#include <stdexcept>

namespace actio {
inline int32_t icuLength(std::size_t length) {
    if (length > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()))
        throw std::length_error("Planning Unicode input is too large");
    return static_cast<int32_t>(length);
}

inline void checkIcu(UErrorCode status) {
    if (U_FAILURE(status)) throw std::runtime_error("Planning Unicode operation failed");
}
}
