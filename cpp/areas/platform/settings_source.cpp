// Domain: administration
#include "settings_source.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <openssl/evp.h>
#include "actio/log.hpp"
#include "actio/bytes.hpp"
#include "actio/numeric.hpp"
#include "portus/crypto.hpp"
#include "portus/env.hpp"
#include "portus/util.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:0acbd837 */
#include "contracts/parse_secret_keys_contract.hpp" /* augur-inject:contract-predicate:15e4dbd5 */

namespace actio::platform {
namespace {
using portus::Json;
namespace fs = std::filesystem;

constexpr std::size_t max_secret_keys = 64;
constexpr std::uintmax_t max_file_bytes = 1024 * 1024;

const std::set<std::string, std::less<>>& localSettings() {
    static const std::set<std::string, std::less<>> keys{
        "DB_DIALECT", "DATABASE_PATH", "BACKEND_PORT", "PORT", "FRONTEND_PORT", "FRONTEND_URL",
        "ACTIO_LOCAL_MODE", "ACTIO_CLOUDFLARE_ENABLED", "ACTIO_PUBLIC_URL", "CERNERE_URL",
        "PRAEFORMA_URL", "CONCORDIA_URL", "GENIUS_URL", "GOOGLE_REDIRECT_URI",
        "VITE_ALLOWED_HOSTS", "ACTIO_VITE_POLLING", "CORS_ORIGIN", "SECRETS_PROVIDER", "NODE_ENV",
        "DISCUTERE_URL", "ACTIO_CHAT_MODE", "ACTIO_INTAKE_LLM_URL", "ACTIO_INTAKE_LLM_MODEL"};
    return keys;
}

bool allowedInConfig(std::string_view key) {
    static const std::set<std::string, std::less<>> others{
        "DATABASE_URL", "REDIS_URL", "REDIS_PASSWORD", "DISCUTERE_EXTERNAL_DISCUSSION_SECRET",
        "ACTIO_CHAT_SHARED_SECRET", "ACTIO_INTAKE_LLM_KEY",
        "ACTIO_SECRET_PROJECT_ID", "ACTIO_SECRET_ENVIRONMENT", "ACTIO_SECRET_KEYS"};
    constexpr std::string_view discord = "ACTIO_DISCORD_";
    return isLocalSetting(key) || others.contains(key)
        || (key.starts_with(discord) && key.size() > discord.size()
            && key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string_view::npos);
}

// [A-Z][A-Z0-9_]{0,63}
bool isEnvironmentName(std::string_view key) {
    return !key.empty() && key.size() <= 64 && key.front() >= 'A' && key.front() <= 'Z'
        && key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string_view::npos;
}

// Empty when neither a chosen path nor a home folder is known.
fs::path localConfigPath(const Setting& get) {
    if (const auto chosen = get("ACTIO_CONFIG_PATH"); !chosen.empty()) return chosen;
    const auto base = get("LOCALAPPDATA"), home = get("HOME");
    if (base.empty() && home.empty()) return {};
    return (base.empty() ? fs::path(home) / ".config" : fs::path(base)) / "Actio" / "config.enc";
}

std::optional<std::string> readFile(const fs::path& path) {
    std::error_code failed;
    const auto size = fs::file_size(path, failed);
    if (failed || size > max_file_bytes) return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(file), {});
}

std::string decodeField(const Json& envelope, std::string_view name) {
    std::string bytes;
    if (!envelope.at(name).is_string() || !portus::base64_decode(envelope.at(name).as_string(), bytes))
        throw std::invalid_argument("envelope");
    return bytes;
}

struct DerivedKey {
    std::array<unsigned char, 32> bytes{};
    ~DerivedKey() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};

// Node's scryptSync defaults, then AES-256-GCM without associated data.
void derive(DerivedKey& derived, std::string_view key, std::string_view salt) {
    if (EVP_PBE_scrypt(key.data(), key.size(), byteData(salt), salt.size(), 16384, 8, 1, 64 * 1024 * 1024,
                       derived.bytes.data(), derived.bytes.size()) != 1) throw std::runtime_error("scrypt");
}

struct Sealed { std::string tag, ciphertext; };

Sealed encrypt(std::string_view key, std::string_view salt, std::string_view iv, std::string_view plain) {
    DerivedKey derived;
    derive(derived, key, salt);
    const std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    Sealed sealed{std::string(16, '\0'), std::string(plain.size() + 16, '\0')};
    auto* output = writableBytes(sealed.ciphertext);
    int written = 0;
    int tail = 0;
    const auto size = checkedNarrow<int>(plain.size());
    if (!cipher || !size || EVP_EncryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, derived.bytes.data(), byteData(iv)) != 1
        || EVP_EncryptUpdate(cipher.get(), output, &written, byteData(plain), *size) != 1
        || EVP_EncryptFinal_ex(cipher.get(), output + written, &tail) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_GET_TAG, 16, sealed.tag.data()) != 1) throw std::runtime_error("cipher");
    sealed.ciphertext.resize(static_cast<std::size_t>(written + tail));
    return sealed;
}

std::string decrypt(std::string_view key, std::string_view salt, std::string_view iv, std::string tag,
                    std::string_view ciphertext) {
    DerivedKey derived;
    derive(derived, key, salt);
    const std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    std::string plain(ciphertext.size() + 16, '\0');
    auto* output = writableBytes(plain);
    int written = 0;
    int tail = 0;
    const auto size = checkedNarrow<int>(ciphertext.size()), tagSize = checkedNarrow<int>(tag.size());
    if (!cipher || !size || !tagSize || EVP_DecryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, derived.bytes.data(), byteData(iv)) != 1
        || EVP_DecryptUpdate(cipher.get(), output, &written, byteData(ciphertext), *size) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_SET_TAG, *tagSize, tag.data()) != 1
        || EVP_DecryptFinal_ex(cipher.get(), output + written, &tail) != 1) throw std::runtime_error("cipher");
    plain.resize(static_cast<std::size_t>(written + tail));
    return plain;
}
}

bool isLocalSetting(std::string_view key) { return localSettings().contains(key); }

std::vector<std::string> parseSecretKeys(std::string_view list) { return ::augur::invoke_observed(::augur::ContractSpec{"C-123", "ac6177ba", "areas/platform/settings_source.cpp:129"}, actio::contracts::parse_secret_keys_contract, [&]() -> std::vector<std::string> { /* augur-inject:contract-wrap:ac6177ba */
    std::vector<std::string> keys;
    std::string current;
    const auto finish = [&] {
        if (!current.empty() && std::ranges::find(keys, current) == keys.end()) keys.push_back(current);
        current.clear();
    };
    for (const char c : list) {
        if (c == ',' || c == ' ' || (c >= '\t' && c <= '\r')) finish();
        else current += c;
    }
    finish();
    if (keys.empty()) throw std::invalid_argument("Invalid secret source: at least one secret key is required");
    if (keys.size() > max_secret_keys) throw std::invalid_argument("Invalid secret source: too many secret keys");
    for (const auto& key : keys) {
        if (!isEnvironmentName(key))
            throw std::invalid_argument("Invalid secret source: secret keys must be UPPER_SNAKE_CASE names");
        if (isLocalSetting(key))
            throw std::invalid_argument("Invalid secret source: " + key + " is a local setting and cannot come from Vault");
    }
    return keys;
}, list); /* augur-inject:contract-end:ac6177ba */ }

std::map<std::string, std::string> openLocalConfig(std::string_view document, std::string_view key) {
    try {
        if (key.size() < 32) throw std::invalid_argument("key");
        const auto envelope = Json::parse(document);
        if (envelope.members().size() != 5 || envelope.at("version") != Json(1)) throw std::invalid_argument("envelope");
        const auto salt = decodeField(envelope, "salt"), iv = decodeField(envelope, "iv");
        const auto tag = decodeField(envelope, "tag"), ciphertext = decodeField(envelope, "data");
        if (salt.size() != 16 || iv.size() != 12 || tag.size() != 16) throw std::invalid_argument("envelope");
        const auto settings = Json::parse(decrypt(key, salt, iv, tag, ciphertext));
        if (!settings.is_object()) throw std::invalid_argument("settings");
        std::map<std::string, std::string> values;
        for (const auto& [name, value] : settings.members()) {
            if (!allowedInConfig(name) || !value.is_string()) throw std::invalid_argument("settings");
            values.emplace(name, value.as_string());
        }
        return values;
    } catch (const std::exception&) {
        throw std::runtime_error("Cannot read Actio encrypted config; check its format and ACTIO_CONFIG_KEY");
    }
}

std::string sealLocalConfig(std::string_view settings, std::string_view key) {
    if (key.size() < 32) throw std::invalid_argument("ACTIO_CONFIG_KEY must contain at least 32 bytes");
    if (settings.starts_with("\xEF\xBB\xBF")) settings.remove_prefix(3);
    const auto values = Json::parse(settings);
    if (!values.is_object()) throw std::invalid_argument("settings must be an object");
    for (const auto& [name, value] : values.members())
        if (!allowedInConfig(name) || !value.is_string()) throw std::invalid_argument("unsupported local setting");
    const auto salt = portus::random_bytes(16), iv = portus::random_bytes(12);
    const auto sealed = encrypt(key, salt, iv, values.dump());
    auto document = Json::object({{"version", 1}, {"salt", portus::base64_encode(salt)}, {"iv", portus::base64_encode(iv)},
        {"tag", portus::base64_encode(sealed.tag)}, {"data", portus::base64_encode(sealed.ciphertext)}}).dump();
    // A document the server could not open must never replace one it can.
    openLocalConfig(document, key);
    return document;
}

void saveLocalConfig(std::string_view settings, const Setting& environment) {
    const auto document = sealLocalConfig(settings, environment("ACTIO_CONFIG_KEY"));
    const auto path = localConfigPath(environment);
    if (path.empty() || document.size() > max_file_bytes) throw std::invalid_argument("no destination for the config");
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    // Written beside the old file and moved over it, so a reader sees one or the other.
    auto temporary = path;
    temporary += "." + portus::hex(portus::random_bytes(8)) + ".tmp";
    const std::unique_ptr<const fs::path, decltype([](const fs::path* left) { std::error_code ignored; fs::remove(*left, ignored); })> cleanup(&temporary);
    {
        std::ofstream file(temporary, std::ios::binary);
        // Only the owner may read it. On Windows the folder's own access list decides.
        fs::permissions(temporary, fs::perms::owner_read | fs::perms::owner_write);
        file << document;
        file.close();
        if (!file) throw std::runtime_error("cannot write the config");
    }
    fs::rename(temporary, path);
}

std::string maskSecret(std::string_view value) {
    if (utf16Length(value) <= 4) return "****";
    std::size_t end = 0;
    for (std::size_t units = 0; end < value.size();) {
        const auto lead = static_cast<unsigned char>(value[end]);
        const std::size_t bytes = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        units += bytes == 4 ? 2 : 1;
        // A character outside the BMP is never cut in half.
        if (units > 4) break;
        end += bytes;
    }
    return std::string(value.substr(0, end)) + "****";
}

std::optional<std::string> SettingsSource::injected(const std::string& key) const {
    if (key.empty() || key.contains('\0') || key.contains('=')) return std::nullopt;
    if (auto value = injected_(key); !value.empty()) return value;
    // An explicitly empty variable still outranks a stored value, for example to switch Redis off.
    static const std::string unset("\x01unset", 6);
    if (portus::get_env(key.c_str(), unset) != unset) return "";
    return std::nullopt;
}

std::optional<std::string> SettingsSource::find(const std::string& key) const {
    if (const auto found = forced_.find(key); found != forced_.end()) return found->second;
    if (auto value = injected(key)) return value;
    if (const auto found = stored_.find(key); found != stored_.end()) return found->second;
    if (isLocalSetting(key)) return std::nullopt;
    const std::lock_guard lock(mutex_);
    for (const auto& [name, value] : secrets_) {
        if (name == key) return value;
    }
    return std::nullopt;
}

std::vector<SettingsSource::Key> SettingsSource::cachedKeys() const {
    const std::lock_guard lock(mutex_);
    std::vector<Key> keys;
    for (const auto& [name, value] : secrets_) keys.push_back({name, !value.empty()});
    return keys;
}

void SettingsSource::load() {
    // The runtime config can carry ACTIO_CONFIG_KEY, so it opens before the encrypted file.
    applyServiceConfig();
    applyEndpoints();
    applyLocalConfig();
    const auto provider = get("SECRETS_PROVIDER");
    if (!provider.empty() && provider != "env" && provider != "ssm") throw std::invalid_argument("Invalid SECRETS_PROVIDER");
    if (provider == "ssm" || (provider.empty() && !get("SSM_PATH_PREFIX").empty()))
        throw std::invalid_argument("The SSM secret provider is not available in this backend; set SECRETS_PROVIDER=env");
    if (const auto list = get("ACTIO_SECRET_KEYS"); !portus::trim(list).empty()) {
        secretKeys_ = parseSecretKeys(list);
        refresh();
    }
}

// Excubitor hands its per-service runtime config over as one JSON object.
void SettingsSource::applyServiceConfig() {
    const auto raw = get("EXCUBITOR_SERVICE_CONFIG_JSON");
    if (portus::trim(raw).empty()) return;
    Json config;
    try {
        config = Json::parse(raw);
    } catch (const portus::JsonError&) {
        throw std::invalid_argument("EXCUBITOR_SERVICE_CONFIG_JSON is not valid JSON");
    }
    if (!config.is_object()) throw std::invalid_argument("EXCUBITOR_SERVICE_CONFIG_JSON must be a JSON object");
    for (const auto& [key, value] : config.members()) {
        if (isEnvironmentName(key) && value.is_string() && !injected(key)) stored_.emplace(key, value.as_string());
    }
}

// The addresses Excubitor derives from its catalog win over the older names.
void SettingsSource::applyEndpoints() {
    static constexpr std::array<std::pair<const char*, const char*>, 3> names{{
        {"ACTIO_PORT", "BACKEND_PORT"}, {"ACTIO_URL", "ACTIO_PUBLIC_URL"}, {"ACTIO_FRONTEND_URL", "FRONTEND_URL"}}};
    for (const auto& [from, to] : names) {
        const auto value = get(from);
        if (const auto trimmed = portus::trim(value); !trimmed.empty()) forced_[to] = std::string(trimmed);
    }
}

void SettingsSource::applyLocalConfig() {
    const auto path = localConfigPath([this](const std::string& key) { return get(key); });
    if (path.empty()) return;
    std::error_code ignored;
    if (!fs::exists(path, ignored)) {
        if (!get("ACTIO_CONFIG_PATH").empty()) throw std::invalid_argument("ACTIO_CONFIG_PATH does not exist");
        return;
    }
    for (auto& [key, value] : openLocalConfig(readFile(path).value_or(""), get("ACTIO_CONFIG_KEY"))) {
        if (!find(key)) stored_.emplace(key, std::move(value));
    }
}

std::map<std::string, std::string> SettingsSource::resolveSecrets() const {
    auto url = get("EXCUBITOR_URL");
    url = std::string(portus::trim(url));
    if (url.ends_with('/')) url.pop_back();
    if (url.empty()) throw std::runtime_error("EXCUBITOR_URL is not injected; start Actio through Excubitor");

    auto token = std::string(portus::trim(get("EXCUBITOR_AGENT_TOKEN")));
    if (token.empty()) {
        const auto chosen = get("EXCUBITOR_AGENT_TOKEN_PATH"), base = get("APPDATA");
        auto path = fs::path(std::string(portus::trim(chosen)));
        if (path.empty())
            path = (base.empty() ? fs::path(get("HOME")) / ".config" : fs::path(base)) / "Excubitor" / "secret-agent.token";
        const auto content = readFile(path).value_or("");
        token = std::string(portus::trim(content));
    }
    if (token.empty()) throw std::runtime_error("Excubitor secret-agent token was not found");

    auto wanted = Json::array();
    for (const auto& key : secretKeys_) wanted.push_back(key);
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"accept", "*/*"}, {"content-type", "application/json"}, {"authorization", "Bearer " + token}};
    request.body = Json::object({{"service", "actio"}, {"keys", std::move(wanted)}}).dump();
    request.timeout_ms = 10000;
    portus::FetchResponse response;
    try {
        response = fetch_(url + "/api/v1/secrets/resolve", request);
    } catch (const portus::FetchError&) {
        throw std::runtime_error("Excubitor did not respond");
    }
    // The body may describe an upstream failure in detail, so only the status is reported.
    if (!response.ok()) throw std::runtime_error("Excubitor secret-agent answered " + std::to_string(response.status));
    Json answer;
    try {
        answer = Json::parse(response.body);
    } catch (const portus::JsonError&) {
        // Falls through to the shape check.
    }
    if (!answer.at("secrets").is_object())
        throw std::runtime_error("Excubitor secret-agent response has no secrets object");
    if (answer.at("source") != Json("vault"))
        throw std::runtime_error("Excubitor secret-agent response is not from Vault");
    std::map<std::string, std::string> secrets;
    for (const auto& [key, value] : answer.at("secrets").members()) {
        if (!value.is_string() || std::ranges::find(secretKeys_, key) == secretKeys_.end())
            throw std::runtime_error("Excubitor secret-agent returned an invalid secret entry");
        secrets.emplace(key, value.as_string());
    }
    return secrets;
}

void SettingsSource::refresh() {
    if (secretKeys_.empty()) return;
    const auto resolved = resolveSecrets();
    std::vector<std::pair<std::string, std::string>> next;
    std::string absent;
    for (const auto& key : secretKeys_) {
        if (const auto found = resolved.find(key); found != resolved.end()) next.emplace_back(key, found->second);
        else absent += (absent.empty() ? "" : ", ") + key;
    }
    if (!absent.empty()) logWarn("[secrets] secret source has no value for: " + absent);
    logInfo("[secrets] " + std::to_string(next.size()) + " secrets from the Excubitor secret-agent");
    const std::lock_guard lock(mutex_);
    secrets_ = std::move(next);
}

std::shared_ptr<SettingsSource> installSettings(Services& services) {
    if (services.settings) return services.settings;
    auto source = std::make_shared<SettingsSource>(services.setting, services.fetch);
    source->load();
    services.setting = [source](const std::string& key) { return source->get(key); };
    services.settings = source;
    return source;
}
}
