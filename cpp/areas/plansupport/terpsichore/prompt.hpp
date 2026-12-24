// Domain: external-modules
#pragma once
#include <string>

namespace actio::plansupport {
// The launch prompt names the batch; the accepted definitions stay behind Actio's team authorization.
std::string executionPrompt(const std::string& team, const std::string& project, const std::string& execution, const std::string& actor);
}
