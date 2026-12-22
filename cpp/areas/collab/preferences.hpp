#pragma once
// Notification settings and history, shared by /api/m5, /api/webhooks and /api/external/reminders.
#include <string_view>
#include "portus/json.hpp"
#include "session.hpp"

namespace actio::collab {
// The user's settings, one per channel, with the reminder columns grouped. The external API also shows the ID.
portus::Json listPreferences(Session db, std::string_view user, bool withId);

struct SavedPreference {
    portus::Json row;
    bool created;
};
// Create the channel's settings with Node's defaults, or change the submitted fields. Null keeps a stored value.
SavedPreference savePreference(Session db, std::string_view user, const portus::Json& input);

// The user's notifications, oldest first.
portus::Json listNotifications(Session db, std::string_view user);
// The endpoints the user registered, without their secrets.
portus::Json listWebhooks(Session db, std::string_view user);
}
