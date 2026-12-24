// Domain: identity-access
#include "actio/access/group_activity.hpp"

namespace actio::access {
void logGroupEntry(ActivityLog& log, std::string_view user, std::string_view userName, const portus::Json& answer) {
    const bool event = answer.at("event").is_object();
    if (!event && !answer.at("schedule").is_object()) return;
    const auto& title = answer.at(event ? "event" : "schedule").at("title").as_string();
    log.write(user, userName, "グループ予定追加",
              (event ? "グループ個別予定「" : "グループ予定「") + title + "」が追加されました");
}
}
