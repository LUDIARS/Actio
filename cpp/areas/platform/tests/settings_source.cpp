// Domain: administration
// Which layer answers a setting, what stops the startup, and that no secret value reaches an error text.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "contracts/parse_secret_keys_contract.hpp"
#include "harness.hpp"
#include "settings_source.hpp"

namespace {
using namespace platform_test;
using actio::platform::SettingsSource;

const std::string config_key = "fixture-only-key-0123456789-0123456789";
// Written by the Node version's writeLocalConfig with the key above.
const std::string sealed = R"({"version":1,"salt":"l2h40fm6nnTnF3LMGvO3Bg==","iv":"dsKf0/l6xAy+kWSn","tag":"dyZ/UcHWXPTY1jqXaJRrrg==",)"
    R"("data":"BrfsjfrReLTJnIlUr2STFcONN/s92xCnAE4iwdXT6E8ArvnC6t8DG+eKQESZAqf2s16Pi7PsVZ8H3wY1wHQqNnPHP9TkbABYjDT/Vn837gr7mFe8dWE5kr2Su3odg++9ectNSlwu9Sv8GMCR8YPSK7sGX2yi+GJ6/Rr+nkPKrWbxIO/kkcQLcRyPEQ=="})";

actio::Setting reader(Settings values) {
    return [values = std::move(values)](const std::string& key) {
        const auto found = values.find(key);
        return found == values.end() ? std::string() : found->second;
    };
}

template<class Work>
std::string failure(Work&& work) {
    try {
        work();
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

struct File {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "actio-platform-settings-test.enc";
    explicit File(const std::string& content) { std::ofstream(path, std::ios::binary) << content; }
    ~File() { std::error_code ignored; std::filesystem::remove(path, ignored); }
};

void checkEncryptedConfig() {
    const auto values = actio::platform::openLocalConfig(sealed, config_key);
    require(values.size() == 4 && values.at("DATABASE_URL") == "postgres://fixture" && values.at("ACTIO_DISCORD_TOKEN_A") == "日本語",
        "Node's encrypted config reads differently");
    auto damaged = sealed;
    damaged[damaged.find("Brfs")] = 'C';
    for (const auto& sample : std::vector<std::pair<std::string, std::string>>{
            {damaged, config_key}, {sealed, config_key + "x"}, {sealed, "short"}, {"{}", config_key}, {"", config_key}})
        require(failure([&] { actio::platform::openLocalConfig(sample.first, sample.second); })
            == "Cannot read Actio encrypted config; check its format and ACTIO_CONFIG_KEY", "damaged config accepted or described");
}

void checkSealing() {
    const auto path = std::filesystem::temp_directory_path() / "actio-platform-seal-test" / "deep" / "config.enc";
    std::filesystem::remove_all(path.parent_path().parent_path());
    const auto environment = reader({{"ACTIO_CONFIG_PATH", path.string()}, {"ACTIO_CONFIG_KEY", config_key}});
    const std::string settings = "\xEF\xBB\xBF{\"DATABASE_URL\":\"postgres://a\",\"ACTIO_DISCORD_TOKEN_A\":\"日本語\\n\"}";
    actio::platform::saveLocalConfig(settings, environment);
    const auto read = [&] { std::ifstream file(path, std::ios::binary); return std::string(std::istreambuf_iterator<char>(file), {}); };
    const auto first = read();
    require(!first.contains("postgres") && actio::platform::openLocalConfig(first, config_key)
        == std::map<std::string, std::string>{{"DATABASE_URL", "postgres://a"}, {"ACTIO_DISCORD_TOKEN_A", "日本語\n"}}, "a sealed config reads differently");
    require(actio::platform::sealLocalConfig(settings, config_key) != first, "a salt or a nonce repeated");
#ifndef _WIN32
    require(std::filesystem::status(path).permissions() == (std::filesystem::perms::owner_read | std::filesystem::perms::owner_write),
        "others may read the config");
#endif
    for (const char* refused : {"", "[]", "{", "{\"DATABASE_URL\":1}", "{\"PATH\":\"x\"}", "{\"ACTIO_CONFIG_KEY\":\"x\"}", "{\"ACTIO_DISCORD_\":\"x\"}"})
        require(!failure([&] { actio::platform::saveLocalConfig(refused, environment); }).empty(), "a wrong setting was sealed");
    require(!failure([&] { actio::platform::saveLocalConfig(settings, reader({{"ACTIO_CONFIG_PATH", path.string()}, {"ACTIO_CONFIG_KEY", "short"}})); }).empty(),
        "a short key was accepted");
    require(read() == first && std::distance(std::filesystem::directory_iterator(path.parent_path()), {}) == 1, "a refusal changed or left a file");
    std::filesystem::remove_all(path.parent_path().parent_path());
}

void checkLayers() {
    const File file(sealed);
    SettingsSource source(reader({
        {"ACTIO_CONFIG_PATH", file.path.string()}, {"REDIS_URL", "redis://injected"},
        {"EXCUBITOR_SERVICE_CONFIG_JSON", R"({"ACTIO_CONFIG_KEY":")" + config_key + R"(","REDIS_URL":"x","lower":"x","N":1,"GENIUS_URL":"g"})"},
        {"ACTIO_FRONTEND_URL", " http://127.0.0.1:9 "}, {"FRONTEND_URL", "http://old"}}), {});
    source.load();
    require(source.get("REDIS_URL") == "redis://injected" && source.get("DATABASE_URL") == "postgres://fixture"
        && source.get("GENIUS_URL") == "g" && source.get("FRONTEND_URL") == "http://127.0.0.1:9"
        && !source.find("lower") && !source.find("N") && !source.find("CERNERE_URL") && !source.external(), "layer order differs");
    require(source.stored("DATABASE_URL") && !source.stored("REDIS_URL"), "stored layer misreported");

    const auto refused = [](Settings values) { return failure([&] { SettingsSource(reader(std::move(values)), {}).load(); }); };
    require(refused({{"ACTIO_CONFIG_PATH", "/nonexistent/config.enc"}}) == "ACTIO_CONFIG_PATH does not exist"
        && refused({{"EXCUBITOR_SERVICE_CONFIG_JSON", "{secret"}}) == "EXCUBITOR_SERVICE_CONFIG_JSON is not valid JSON"
        && refused({{"EXCUBITOR_SERVICE_CONFIG_JSON", "[]"}}) == "EXCUBITOR_SERVICE_CONFIG_JSON must be a JSON object"
        && refused({{"SECRETS_PROVIDER", "vault"}}) == "Invalid SECRETS_PROVIDER"
        && refused({{"SECRETS_PROVIDER", "ssm"}}).starts_with("The SSM secret provider is not available")
        && refused({{"SSM_PATH_PREFIX", "/actio/"}}).starts_with("The SSM secret provider is not available")
        && refused({{"SECRETS_PROVIDER", "env"}, {"SSM_PATH_PREFIX", "/actio/"}}).empty()
        && refused({}).empty(), "startup checks differ");

    auto services = platform_test::services(false, {{"EXCUBITOR_SERVICE_CONFIG_JSON", R"({"ACTIO_LOCAL_MODE":"1"})"}});
    const auto installed = actio::platform::installSettings(*services);
    require(services->setting("ACTIO_LOCAL_MODE") == "1" && actio::platform::installSettings(*services) == installed,
        "a stored mode was not read, or a second call read the layers again");
}

void checkSecretAgent() {
    int status = 200;
    std::string answer = R"({"source":"vault","secrets":{"JWT_SECRET":"abcdefgh","EMPTY_ONE":""}})";
    std::string sentTo, sentBody, sentToken;
    const actio::Fetch fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        sentTo = url;
        sentBody = request.body;
        sentToken = request.headers.back().second;
        portus::FetchResponse response;
        response.status = status;
        response.body = answer;
        return response;
    };
    const Settings base{{"ACTIO_SECRET_KEYS", "JWT_SECRET, EMPTY_ONE ABSENT JWT_SECRET"}, {"EXCUBITOR_URL", "http://127.0.0.1:1/"},
                        {"EXCUBITOR_AGENT_TOKEN", " agent "}};
    SettingsSource source(reader(base), fetch);
    source.load();
    require(sentTo == "http://127.0.0.1:1/api/v1/secrets/resolve" && sentToken == "Bearer agent"
        && sentBody == R"({"service":"actio","keys":["JWT_SECRET","EMPTY_ONE","ABSENT"]})", "secret-agent request differs");
    const auto keys = source.cachedKeys();
    require(source.external() && source.get("JWT_SECRET") == "abcdefgh" && keys.size() == 2 && keys[0].hasValue && !keys[1].hasValue,
        "resolved secrets differ");

    for (const auto& [code, body] : std::vector<std::pair<int, std::string>>{
            {500, "leaked-value"}, {200, "leaked-value"}, {200, R"({"source":"env","secrets":{"JWT_SECRET":"leaked-value"}})"},
            {200, R"({"source":"vault","secrets":{"OTHER":"leaked-value"}})"}, {200, R"({"source":"vault","secrets":["leaked-value"]})"}}) {
        status = code;
        answer = body;
        const auto message = failure([&] { source.refresh(); });
        require(!message.empty() && !message.contains("leaked-value") && source.get("JWT_SECRET") == "abcdefgh",
            "a bad answer replaced the secrets or was quoted");
    }
    auto without = base;
    without.erase("EXCUBITOR_URL");
    require(failure([&] { SettingsSource(reader(without), fetch).load(); }).starts_with("EXCUBITOR_URL is not injected"),
        "missing endpoint accepted");

    const auto& holds = actio::contracts::parse_secret_keys_contract.post;
    const auto parsed = actio::platform::parseSecretKeys("A B,A");
    require(parsed == std::vector<std::string>{"A", "B"} && holds(parsed, "") && !holds({"NODE_ENV"}, "") && !holds({}, ""), "C-123 differs");
    for (const char* bad : {" , ", "lower", "NODE_ENV"})
        require(!failure([&] { actio::platform::parseSecretKeys(bad); }).empty(), "bad key list accepted");
}

void checkMask() {
    using actio::platform::maskSecret;
    require(maskSecret("") == "****" && maskSecret("abcd") == "****" && maskSecret("abcde") == "abcd****"
        && maskSecret("日本語です") == "日本語で****" && maskSecret("abc😀def") == "abc****", "mask differs");
}
}

int main() try {
    checkEncryptedConfig();
    checkSealing();
    checkLayers();
    checkSecretAgent();
    checkMask();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
