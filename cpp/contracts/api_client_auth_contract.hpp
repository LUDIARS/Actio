// Domain: identity-access
#pragma once
#include <string>
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"

namespace actio { struct ApiCredentials; }

namespace actio::contracts {
// An admitted client always resolves to a user and was checked for one scope.
inline const auto api_client_auth = augur::post_only(
    [](const std::string& user, const portus::DbConnection&, portus::DbDeadline, const ApiCredentials&,
       std::string_view scope) {
        return !user.empty() && !user.contains('\0') && !scope.empty();
    });
}
