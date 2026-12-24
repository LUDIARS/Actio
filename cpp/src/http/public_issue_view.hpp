// Domain: external-modules
#pragma once
#include "portus/json.hpp"

namespace actio {
bool isPublicIssueProject(std::string_view code);
portus::Json selectPublicProjects(const portus::Json& payload, std::string_view project);
portus::Json publicBountyRows(const portus::Json& payload, std::string_view project);
}
