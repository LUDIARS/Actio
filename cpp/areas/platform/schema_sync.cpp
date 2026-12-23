// Tells Cernere which values the modules keep per user, so that it has a column for each (src/plugins/schema-sync.ts).
// Cernere only adds columns; what a definition leaves out is marked there and never dropped.
#include "schema_sync.hpp"
#include "actio/access/cernere.hpp"
#include "actio/log.hpp"
#include "routes.hpp"

namespace actio::platform {
namespace {
using portus::Json;

// The userData of the bundled example, the only module this backend has. Its manifest is in module_host.cpp.
Json projectSchema() {
    return Json::object({
        {"project", Json::object({{"key", "actio"}, {"name", "Actio"}})},
        {"user_data", Json::object({{"columns", Json::object({
            {"example:greeting_style", Json::object({{"type", "text"}, {"module", "example"},
                                                     {"description", "挨拶スタイル (formal/casual)"}})}})}})}});
}

// SPEC-SCHEMA-SYNC-SKIP. Logs why nothing is sent.
bool mayAskCernere(const Services& services) {
    if (services.localMode) {
        logInfo("[plugin] ローカルモードのため schema sync をスキップ");
        return false;
    }
    if (services.setting("CERNERE_URL").empty()) {
        logInfo("[plugin] CERNERE_URL 未設定 — schema sync をスキップ");
        return false;
    }
    if (services.setting("CERNERE_PROJECT_CLIENT_ID").empty() || services.setting("CERNERE_PROJECT_CLIENT_SECRET").empty()) {
        logWarn("[plugin] Cernere project 資格情報 (CERNERE_PROJECT_CLIENT_ID / CERNERE_PROJECT_CLIENT_SECRET) が未設定 — schema sync をスキップ");
        return false;
    }
    return true;
}
}

void syncProjectSchema(Services& services) {
    if (!mayAskCernere(services)) return;
    try {
        const auto answer = access::updateProjectSchema(services, projectSchema());
        std::string added;
        for (const auto& column : answer.at("columnsAdded").items()) added += (added.empty() ? "" : ", ") + column.as_string();
        logInfo("[plugin] Cernere schema synced: " + std::to_string(answer.at("columnsAdded").items().size())
                + " columns added (" + (added.empty() ? "none" : added) + ')');
    } catch (const access::CernereError& error) {
        logWarn(std::string("[plugin] Cernere schema sync failed: ") + error.what());
    }
}
}
