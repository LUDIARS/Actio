#pragma once
// Where a setting comes from (src/config/secrets.ts): injected environment, then the encrypted local config,
// then secrets the Excubitor secret-agent resolved from Vault. Values stay in memory and out of every message.
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "actio/area.hpp"

namespace actio::platform {
// Deployment settings that must never come from a remote store.
bool isLocalSetting(std::string_view key);
// The keys named by ACTIO_SECRET_KEYS. Throws std::invalid_argument naming the problem, never a value.
std::vector<std::string> parseSecretKeys(std::string_view list);
// Decrypts the document `npm run config:seal` writes. Any damage is one std::runtime_error without detail.
std::map<std::string, std::string> openLocalConfig(std::string_view document, std::string_view key);
// First four UTF-16 units and "****", or only "****" for a value that short.
std::string maskSecret(std::string_view value);

class SettingsSource {
public:
    struct Key { std::string name; bool hasValue; };

    SettingsSource(Setting injected, Fetch fetch) : injected_(std::move(injected)), fetch_(std::move(fetch)) {}

    // Reads every layer once, before the first request. A damaged layer stops the startup, as in Node.
    void load();
    // Asks the secret-agent again. The old secrets stay when the answer is unusable.
    void refresh();
    std::optional<std::string> find(const std::string& key) const;
    std::string get(const std::string& key) const { return find(key).value_or(""); }
    bool external() const { return !secretKeys_.empty(); }
    std::vector<Key> cachedKeys() const;
    // True when `key` was supplied by a stored layer instead of the process environment.
    bool stored(const std::string& key) const { return stored_.contains(key); }

private:
    std::optional<std::string> injected(const std::string& key) const;
    void applyServiceConfig();
    void applyEndpoints();
    void applyLocalConfig();
    std::map<std::string, std::string> resolveSecrets() const;

    Setting injected_;
    Fetch fetch_;
    // Written only by load().
    std::map<std::string, std::string, std::less<>> forced_, stored_;
    std::vector<std::string> secretKeys_;
    mutable std::mutex mutex_;
    std::vector<std::pair<std::string, std::string>> secrets_;
};

// The callable loadSettings returns, so the area can find the source behind Services::setting again.
struct LayeredSetting {
    std::shared_ptr<SettingsSource> source;
    std::string operator()(const std::string& key) const { return source->get(key); }
};

// The source behind Services::setting. Opens the layers here when main.cpp has not done so.
std::shared_ptr<SettingsSource> installSettings(Services& services);
}
