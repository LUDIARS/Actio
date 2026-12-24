// Domain: realtime-channel
#pragma once
#include "actio/access/identity.hpp"
#include "portus/http_websocket.hpp"

namespace actio {
std::optional<portus::Json> authorizeWebSocket(bool localMode, const portus::RequestHead& request,
                                               std::string_view peer);

// The same decision for every way in that the identity knows; nullopt answers 403. Otherwise one of
//   {id, name, email, role, access, localMode?}  the profile of a session to open
//   {refuse, message}                            Node upgrades first, then sends this error and closes with 1008
//   {assertion}                                  to be confirmed off the event loop before a session opens
std::optional<portus::Json> admitWebSocket(access::AccessIdentity& identity, const portus::RequestHead& request,
                                           std::string_view peer);
// The profile of an admitted caller.
portus::Json sessionProfile(const Principal& principal);
// The caller behind such a profile.
Principal sessionPrincipal(const portus::Json& profile);
}
