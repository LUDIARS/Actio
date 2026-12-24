// Domain: identity-access
#pragma once
// What both ways through Cernere do once it has named a person.
#include <string>
#include "routes.hpp"

namespace actio::access {
// Whether PostgreSQL can store this ID and it names somebody.
bool isUserId(const std::string& id);
// Records the person and returns the Set-Cookie value that signs this browser in. Call without a request to another
// service in flight, because it takes the database.
std::string signIn(HttpCall& call, AccessState& state, const portus::Json& user);
}
