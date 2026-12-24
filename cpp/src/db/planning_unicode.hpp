// Domain: sprint-human-gates
#pragma once
#include <string>
#include <string_view>

namespace actio {
std::u16string planningUtf16(std::string_view utf8);
std::string planningUtf8(std::u16string_view utf16);
std::u16string normalizePlanningTitle(std::u16string_view title);
std::string quotePlanningReason(std::u16string_view reason);
std::string trimPlanningInput(std::string_view value);
}
