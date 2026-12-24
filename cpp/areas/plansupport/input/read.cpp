// Domain: planning-support
#include "read.hpp"
#include "write_input.hpp"

namespace actio::plansupport {
namespace {
bool holdsNul(const portus::Json& value) {
    if (value.is_string()) return value.as_string().contains('\0');
    for (const auto& item : value.items()) if (holdsNul(item)) return true;
    for (const auto& [key, item] : value.members()) if (key.contains('\0') || holdsNul(item)) return true;
    return false;
}
}

portus::Json readInput(const shape::Type& type, portus::Json value) {
    try {
        auto input = shape::parse(type, std::move(value));
        // PostgreSQL text cannot hold U+0000; Node answers 500 when the statement fails.
        if (holdsNul(input)) throw WriteError("Invalid input");
        return input;
    } catch (const shape::Mismatch& mismatch) {
        throw WriteError(mismatch.what());
    }
}
}
