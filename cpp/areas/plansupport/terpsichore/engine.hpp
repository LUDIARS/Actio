// Domain: planning-support
#pragma once
// The assessment and its clients live in the submodule lib/terpsichore. Without its C++ sources the build leaves out
// this directory and its routes.
#include "../input/shape.hpp"
#include "terpsichore/concordia.hpp"
#include "terpsichore/guidance.hpp"

namespace actio::plansupport {
namespace engine = terpsichore::guidance;

// The support plan as a field of a request body.
inline shape::Type guidanceInput() {
    return shape::Type([](shape::Draft& draft) {
        auto parsed = engine::checkInput(std::move(draft.value));
        draft.value = std::move(parsed.value);
        for (auto& issue : parsed.issues) draft.issues.push_back({std::move(issue)});
    });
}
}
