// Domain: administration
// /api/secrets: which secrets the process holds, never their values. All of it is for administrators.
#include "routes.hpp"
#include "settings_source.hpp"
#include "write_input.hpp"

namespace actio::platform {
using portus::Json;

void addSecretRoutes(Area& area, std::shared_ptr<SettingsSource> source) {
    const auto admin = Guard::hasRole("admin");
    area.route("GET", "/api/secrets/status", admin, [source](HttpCall&) {
        return privateJson(Json::object({{"infisicalEnabled", false}, {"externalProviderEnabled", source->external()},
                                         {"ssmEnabled", false}, {"providerType", "env"},
                                         {"cachedSecretCount", source->cachedKeys().size()}}));
    });
    area.route("GET", "/api/secrets/keys", admin, [source](HttpCall&) {
        auto keys = Json::array();
        const auto cached = source->cachedKeys();
        for (const auto& key : cached)
            keys.push_back(Json::object({{"key", key.name}, {"scope", "shared"}, {"hasValue", key.hasValue}}));
        return privateJson(Json::object({{"keys", std::move(keys)}}));
    });
    area.route("GET", "/api/secrets/value/{key}", admin, [source](HttpCall& call) {
        if (!source->external())
            throw HttpReject(400, "外部シークレットプロバイダーが設定されていません。環境変数を直接確認してください。");
        const auto key = call.param("key");
        const auto value = source->find(key);
        if (!value) throw HttpReject(404, "シークレット \"" + key + "\" が見つかりません");
        return privateJson(Json::object({{"key", key}, {"masked", maskSecret(*value)}, {"length", utf16Length(*value)}}));
    });
    area.route("POST", "/api/secrets/refresh", admin, [source](HttpCall&) {
        if (!source->external()) throw HttpReject(400, "外部シークレットプロバイダーが設定されていません");
        source->refresh();
        return privateJson(Json::object({{"message", "シークレットをリフレッシュしました"},
                                         {"cachedSecretCount", source->cachedKeys().size()}}));
    }, {.timeout = std::chrono::seconds(10)});
    for (const char* method : {"PUT", "DELETE"})
        area.route(method, "/api/secrets/{key}", admin, [](HttpCall&) -> portus::Reply {
            throw HttpReject(410, "secret_writes_removed");
        });
}
}
