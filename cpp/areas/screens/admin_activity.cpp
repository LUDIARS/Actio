// Domain: web-frontend
// /admin/activity-logs: the newest entries of the activity log.
#include "admin.hpp"

namespace actio::screens {
namespace {
portus::Reply index(Screen& screen) {
    const auto answer = screen.get("/api/admin/activity-logs?limit=50");
    Html rows;
    for (const auto& entry : answer.body.at("logs").items()) {
        const auto text = [&](std::string_view name) -> const std::string& { return entry.at(name).as_string(); };
        rows += html(R"(<div class="logs-entry"><div class="logs-head"><span class="logs-action">{}</span><span>{}</span></div><div>{}</div><div class="logs-by">実行者: {}</div></div>)",
            text("action"), japanStamp(text("timestamp")), text("detail"), text("userName"));
    }
    if (rows.empty() && answer.error.empty()) rows = html(R"(<div class="empty-state">操作ログはまだありません</div>)");
    const auto body = html(R"(<div class="admin-page"><div class="logs-title"><div><h1>操作ログ</h1><p class="note">DB更新操作の履歴（最新50件）</p></div><a class="button" role="button" href="/admin/activity-logs" data-swap="logs-error logs-list">更新</a></div>{}<div id="logs-list" class="logs-list">{}</div></div>)",
        refusal("logs-error", answer.error), rows);
    return screen.show({"操作ログ", "/admin/activity-logs", "/admin/activity-logs", "admin.css", body, answer.status});
}
}

void addActivityScreen(Screens& screens) {
    screens.get("/admin/activity-logs", forAdmins("操作ログ", "/admin/activity-logs", index));
}
}
