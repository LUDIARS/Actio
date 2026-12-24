// Domain: project-management
#pragma once
#include <cstdio>
#include <stdexcept>
#include "portus/json.hpp"

inline void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
inline void same(const portus::Json& actual, const portus::Json& expected, const char* message) {
    if (actual == expected) return;
    std::fprintf(stderr, "expected %s\nactual   %s\n", expected.dump().c_str(), actual.dump().c_str());
    throw std::runtime_error(message);
}
template<class Work> std::string failure(Work&& work) {
    try { work(); } catch (const std::exception& error) { return error.what(); }
    return {};
}
template<class... Checks> int runChecks(Checks... checks) {
    try {
        (checks(), ...);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
