// Domain: notification-delivery
#include "preferences.hpp"
#include "portus/id.hpp"
#include "support.hpp"
#include "write_input.hpp"

namespace actio::collab {
namespace {
using portus::Json;

// The full Drizzle row of notification_preferences.
constexpr std::string_view preference_document = R"sql(json_build_object(
    'id', id, 'userId', user_id, 'channel', channel, 'enabledEvents', enabled_events,
    'reminderDayBefore', reminder_day_before, 'reminderDayBeforeTime', reminder_day_before_time,
    'reminderMorningOf', reminder_morning_of, 'reminderMorningOfTime', reminder_morning_of_time,
    'reminderBefore', reminder_before, 'reminderBeforeMinutes', reminder_before_minutes,
    'quietHoursStart', quiet_hours_start, 'quietHoursEnd', quiet_hours_end))sql";
}

Json listPreferences(Session db, std::string_view user, bool withId) {
    const auto sql = std::string("SELECT json_build_object(") + (withId ? "'id', id, " : "") + R"sql(
        'channel', channel, 'enabledEvents', enabled_events,
        'reminder', json_build_object('dayBefore', reminder_day_before, 'dayBeforeTime', reminder_day_before_time,
            'morningOf', reminder_morning_of, 'morningOfTime', reminder_morning_of_time,
            'before', reminder_before, 'beforeMinutes', reminder_before_minutes),
        'quietHoursStart', quiet_hours_start, 'quietHoursEnd', quiet_hours_end)
        FROM notification_preferences WHERE user_id = $1 ORDER BY channel, id)sql";
    auto preferences = Json::array();
    for (const auto& row : db.all(sql, {user}))
        preferences.push_back(Json::parse(row.at(0).value()));
    return preferences;
}

SavedPreference savePreference(Session db, std::string_view user, const Json& input) {
    const auto channel = columnText(input, "channel");
    const auto& events = input.at("enabledEvents");
    const auto& reminder = input.at("reminder");
    // In the order of $3 to $10 below.
    const std::vector<std::optional<std::string>> fields{
        boolField(reminder, "dayBefore"), textField(reminder, "dayBeforeTime"),
        boolField(reminder, "morningOf"), textField(reminder, "morningOfTime"),
        boolField(reminder, "before"), integerField(reminder, "beforeMinutes"),
        textField(input, "quietHoursStart"), textField(input, "quietHoursEnd")};

    const auto stored = db.query("SELECT id FROM notification_preferences WHERE user_id = $1 AND channel = $2 "
                                 "ORDER BY id LIMIT 1 FOR UPDATE", {user, channel});
    const bool creating = stored.empty();
    const auto id = creating ? portus::uuidv4() : stored.front().at(0).value();
    // A new row stores `enabledEvents || []`, an existing one `enabledEvents ?? stored`.
    std::optional<std::string> encodedEvents;
    if (creating) encodedEvents = truthy(events) ? events.dump() : "[]";
    else if (!events.is_null()) encodedEvents = events.dump();

    std::vector<std::optional<std::string>> values{id, encodedEvents};
    values.insert(values.end(), fields.begin(), fields.end());
    if (creating) {
        values.emplace_back(std::string(user));
        values.emplace_back(channel);
    }
    const std::string sql = creating ? R"sql(
        INSERT INTO notification_preferences(id, enabled_events, reminder_day_before, reminder_day_before_time,
            reminder_morning_of, reminder_morning_of_time, reminder_before, reminder_before_minutes,
            quiet_hours_start, quiet_hours_end, user_id, channel)
        VALUES ($1, $2::jsonb, COALESCE($3::boolean, true), COALESCE($4, '18:00'), COALESCE($5::boolean, true),
            COALESCE($6, '08:00'), COALESCE($7::boolean, true), COALESCE($8::integer, 15), COALESCE($9, '22:00'),
            COALESCE($10, '07:00'), $11, $12)
        RETURNING )sql" : R"sql(
        UPDATE notification_preferences SET
            enabled_events = COALESCE($2::jsonb, enabled_events),
            reminder_day_before = COALESCE($3::boolean, reminder_day_before),
            reminder_day_before_time = COALESCE($4, reminder_day_before_time),
            reminder_morning_of = COALESCE($5::boolean, reminder_morning_of),
            reminder_morning_of_time = COALESCE($6, reminder_morning_of_time),
            reminder_before = COALESCE($7::boolean, reminder_before),
            reminder_before_minutes = COALESCE($8::integer, reminder_before_minutes),
            quiet_hours_start = COALESCE($9, quiet_hours_start),
            quiet_hours_end = COALESCE($10, quiet_hours_end)
        WHERE id = $1
        RETURNING )sql";
    return {oneDocument(db.query(sql + std::string(preference_document), bindAll(values))), creating};
}

Json listNotifications(Session db, std::string_view user) {
    return readList(db, {
        "json_build_object('id', id, 'userId', user_id, 'event', event, 'channel', channel, 'title', title, "
        "'body', body, 'isRead', is_read, 'createdAt', " + isoColumn("created_at") + ")",
        "notifications WHERE user_id = $1", "created_at", "id", {std::string(user)}});
}

namespace {
// Lock the notification for the caller and return its title.
std::string lockNotification(Session db, std::string_view user, std::string_view role, std::string_view id) {
    auto rows = db.query("SELECT user_id, title FROM notifications WHERE id = $1 FOR UPDATE", {id});
    if (rows.empty()) throw WriteError("Notification not found", 404);
    if (rows.front().at(0) != user && role != "admin") throw WriteError("Forbidden", 403);
    return std::move(rows.front().at(1).value());
}
}

void markNotificationRead(Session db, std::string_view user, std::string_view role, std::string_view id) {
    lockNotification(db, user, role, id);
    db.query("UPDATE notifications SET is_read = true WHERE id = $1", {id}, 0);
}

std::string deleteNotification(Session db, std::string_view user, std::string_view role, std::string_view id) {
    auto title = lockNotification(db, user, role, id);
    db.query("DELETE FROM notifications WHERE id = $1", {id}, 0);
    return title;
}

const std::string webhook_document = "json_build_object('id', id, 'url', url, 'events', events, 'isActive', is_active, "
    "'failCount', fail_count, 'lastDeliveredAt', " + isoColumn("last_delivered_at") + ", 'createdAt', "
    + isoColumn("created_at") + ")";

Json listWebhooks(Session db, std::string_view user) {
    return readList(db, {webhook_document, "webhook_endpoints WHERE created_by = $1", "created_at", "id",
                         {std::string(user)}});
}
}
