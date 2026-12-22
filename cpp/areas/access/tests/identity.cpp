// The five ways in, and the settings that decide between them.
#include <cstdio>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include "actio/access/identity.hpp"
#include "contracts/public_read_contract.hpp"
#include "contracts/tunnel_request_contract.hpp"
#include "deployment.hpp"
#include "fixture.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "tokens.hpp"
#include "upgrade.hpp"
#include "vectors.hpp"

namespace {
using actio::Access;
using portus::Json;
namespace access = actio::access;
using Upgrade = access::AccessIdentity::Upgrade::Kind;
constexpr const char* publicHost = "actio.example.test";
constexpr const char* localHost = "127.0.0.1:17880";

const std::map<std::string, std::string> tunnel{
    {"ACTIO_CLOUDFLARE_ENABLED", "1"}, {"ACTIO_CF_ACCESS_TEAM_DOMAIN", "Team.cloudflareaccess.com"},
    {"ACTIO_CF_PUBLIC_ORIGIN", "https://actio.example.test"}};

std::string bearer(const char* id, const char* role = "general") {
    return "Bearer " + access::signServiceToken(Json::object({{"sub", id}, {"role", role}, {"name", "N"}}), vectors::hmacKey());
}

// A Cloudflare Access team with one key made for this run.
struct Team {
    access::PublicKey key{EVP_RSA_gen(2048), EVP_PKEY_free};

    std::string certs() const {
        BIGNUM* modulus = nullptr;
        require(EVP_PKEY_get_bn_param(key.get(), OSSL_PKEY_PARAM_RSA_N, &modulus) == 1, "no test key");
        std::string raw(static_cast<std::size_t>(BN_num_bytes(modulus)), '\0');
        BN_bn2bin(modulus, reinterpret_cast<unsigned char*>(raw.data()));
        BN_free(modulus);
        return Json::object({{"keys", Json::array({Json::object({{"kid", "k"}, {"kty", "RSA"},
            {"n", portus::base64url_encode(raw)}, {"e", "AQAB"}})})}}).dump();
    }
    std::string assertion(const char* issuer = "https://team.cloudflareaccess.com") const {
        const auto now = portus::now_ms() / 1000;
        const auto text = portus::base64url_encode(R"({"alg":"RS256","kid":"k"})") + '.' + portus::base64url_encode(
            Json::object({{"iss", issuer}, {"exp", now + 600}, {"email", "owner@example.test"}}).dump());
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        std::string signature(256, '\0');
        std::size_t size = signature.size();
        require(EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) == 1
            && EVP_DigestSign(context.get(), reinterpret_cast<unsigned char*>(signature.data()), &size,
                              reinterpret_cast<const unsigned char*>(text.data()), text.size()) == 1, "signing failed");
        return text + '.' + portus::base64url_encode(signature);
    }
};

// The access kind of a caller, or nullopt when the boundary refused with Node's answer.
std::optional<actio::Principal> enter(AppFixture& fixture, const portus::RequestContext& request) {
    try {
        return fixture.services->identity->resolve(request);
    } catch (const actio::HttpReject& rejected) {
        require(rejected.status == 403 && rejected.body == Json::object({{"error", "local_access_required"}}),
            "boundary answer differs");
        return std::nullopt;
    }
}

void checkLoopback() {
    AppFixture fixture;
    fixture.settings["JWT_SECRET"] = vectors::hmacKey();
    fixture.start(true);
    const auto from = [&](const portus::HeaderList& headers, const char* peer = "127.0.0.1", const char* host = localHost) {
        return enter(fixture, makeRequest("GET", "/api/profile/me", peer, host, headers));
    };
    const auto owner = from({});
    require(owner && owner->access == Access::Loopback && owner->id == "actio-local" && owner->role == "general"
        && owner->name == "Local user", "direct caller is not the owner");
    require(from({{"Origin", "http://localhost:17881"}, {"Sec-Fetch-Site", "same-origin"}, {"Sec-Fetch-Mode", "cors"}})
        && from({{"Sec-Fetch-Site", "none"}}, "::1", "[::1]:17880") && from({}, "::ffff:127.0.0.1", "localhost"),
        "local browser refused");
    // A token never lowers or raises the owner.
    require(from({{"Authorization", bearer("other", "admin")}})->id == "actio-local", "token replaced the owner");
    for (const char* name : {"CF-Ray", "X-Forwarded-For", "X-Forwarded-Proto", "Forwarded", "X-Real-IP", "Via", "True-Client-IP"})
        require(!from({{name, "127.0.0.1"}}), "proxied request admitted");
    require(!from({}, "192.0.2.1") && !from({}, "127.0.0.1", publicHost) && !from({{"Origin", "https://evil.example"}})
        && !from({{"Sec-Fetch-Site", "same-site"}}) && !from({{"Sec-Fetch-Site", "cross-site"}})
        && !from({{"Sec-Fetch-Mode", "no-cors"}}) && !from({{"Authorization", bearer("user")}}, "192.0.2.1"),
        "foreign request admitted");
    require(fixture.app.options.allowed_hosts == std::vector<std::string>{"localhost", "127.0.0.1", "[::1]"}, "hosts differ");
}

void checkPublicMode() {
    AppFixture fixture;
    fixture.settings = {{"JWT_SECRET", vectors::hmacKey()}, {"CERNERE_URL", "http://cernere.test"},
                        {"ACTIO_PUBLIC_URL", "https://actio.example.test/"}};
    fixture.respond = [](const std::string&) {
        portus::FetchResponse response;
        response.status = 200;
        response.body = Json::object({{"keys", Json::array({
            Json::object({{"kid", "k"}, {"public_key", vectors::pasetoKey}})})}}).dump();
        return response;
    };
    fixture.start(false);
    require(fixture.app.options.allowed_hosts.empty(), "public deployment pins its host");
    const auto as = [&](const portus::HeaderList& headers) {
        return *enter(fixture, makeRequest("GET", "/api/profile/me", "192.0.2.1", publicHost, headers));
    };
    require(as({}).anonymous() && as({{"Authorization", "Basic x"}}).anonymous() && as({{"Authorization", "Bearer x"}}).anonymous(),
        "missing or broken token is not anonymous");
    const auto user = as({{"Authorization", bearer("user", "admin")}});
    require(user.access == Access::Token && user.id == "user" && user.role == "admin", "service token refused");
    require(as({{"Cookie", "actio_token=" + bearer("cookie").substr(7)}}).id == "cookie"
        && as({{"Cookie", "actio_token=" + bearer("cookie").substr(7)}, {"Authorization", bearer("header")}}).id == "header",
        "cookie or its precedence differs");
    const auto hub = as({{"Authorization", std::string("Bearer ") + vectors::paseto}});
    require(hub.id == "user-1" && hub.role == "admin" && hub.name == "Person" && hub.email.empty(), "PASETO refused");
    require(as({{"Authorization", std::string("Bearer ") + vectors::pasetoOtherKind}}).anonymous()
        && as({{"Authorization", std::string("Bearer ") + vectors::hs512WithUserId}}).id == "user-2", "fallback order differs");
    // Claiming the owner's ID gives a login with that ID, not the owner.
    require(!as({{"Authorization", bearer("actio-local")}}).localOwner(), "claimed ID became the owner");
    require(as({{"Authorization", bearer("anonymous", "admin")}}).anonymous(), "token named itself anonymous");
    // Nobody is local here, not even a direct caller.
    require(enter(fixture, makeRequest("GET", "/api/profile/me", "127.0.0.1", localHost))->anonymous(), "loopback trusted");
}

void checkTunnel(bool login) {
    // Before the fixture: its deferred audit may still ask for the keys while the fixture is torn down.
    const Team team;
    AppFixture fixture;
    fixture.settings = tunnel;
    fixture.settings["JWT_SECRET"] = vectors::hmacKey();
    fixture.settings["CERNERE_URL"] = "http://cernere.test";
    if (login) fixture.settings["ACTIO_TUNNEL_AUTH"] = "cernere";
    fixture.respond = [&](const std::string& url) {
        require(url == "https://team.cloudflareaccess.com/cdn-cgi/access/certs", "asked somebody else for the keys");
        portus::FetchResponse response;
        response.status = 200;
        response.body = team.certs();
        return response;
    };
    fixture.start(true);
    require(fixture.app.options.allowed_hosts.back() == publicHost, "public host not admitted");
    const auto from = [&](portus::HeaderList headers, const char* peer = "127.0.0.1", const char* host = publicHost) {
        headers.emplace_back("CF-Ray", "1");
        return enter(fixture, makeRequest("GET", "/api/profile/me", peer, host, headers));
    };
    require(enter(fixture, makeRequest("GET", "/api/profile/me", "127.0.0.1", localHost))->access == Access::Loopback,
        "tunnel setting closed the loopback");
    const portus::HeaderList assertion{{"Cf-Access-Jwt-Assertion", team.assertion()}, {"Authorization", bearer("user")}};
    const portus::HeaderList forged{{"Cf-Access-Jwt-Assertion", team.assertion("https://other.cloudflareaccess.com")}};
    if (login) {
        require(from({})->anonymous() && from(forged)->anonymous() && from(assertion)->id == "user" && from(assertion)->access == Access::Token,
            "tunnel visitor is not identified by the login");
        require(from({{"Origin", "https://actio.example.test"}, {"Sec-Fetch-Site", "same-origin"}}).has_value(), "own origin refused");
    } else {
        const auto owner = from(assertion);
        require(owner && owner->access == Access::CfAccess && owner->id == "actio-local" && owner->role == "general"
            && owner->email.empty(), "verified Access visitor is not the owner");
        require(!from({}) && !from(forged) && !from({{"Authorization", bearer("user")}}), "tunnel admitted without Access");
    }
    require(!from(assertion, "192.0.2.1") && !from(assertion, "127.0.0.1", "other.example.test")
        && !from({{"Origin", "https://other.example.test"}}) && !from({{"Sec-Fetch-Site", "cross-site"}}),
        "a request that is not shaped like the tunnel passed");
}

void checkUpgrade() {
    AppFixture fixture;
    fixture.settings = tunnel;
    fixture.settings["JWT_SECRET"] = vectors::hmacKey();
    fixture.start(true);
    auto& identity = dynamic_cast<access::AccessIdentity&>(*fixture.services->identity);
    const auto upgrade = [](access::AccessIdentity& target, const std::string& path, const char* host,
                            const portus::HeaderList& headers = {}) {
        portus::RequestHead head{"GET", path, 1, {}};
        head.headers.add("Host", host);
        for (const auto& [name, value] : headers) head.headers.add(name, value);
        return actio::admitWebSocket(target, head, "127.0.0.1");
    };
    const auto owner = upgrade(identity, "/ws", localHost);
    require(owner && owner->at("localMode") == Json(true) && actio::sessionPrincipal(*owner).access == Access::Loopback,
        "owner cannot open a socket");
    require(!upgrade(identity, "/ws", publicHost), "tunnel socket without an assertion passed");
    const auto pending = upgrade(identity, "/ws", publicHost, {{"Cf-Access-Jwt-Assertion", vectors::accessAssertion}});
    require(pending && pending->at("assertion") == vectors::accessAssertion && fixture.posted.empty(),
        "upgrade waited for the network or decided without the key");
    require(identity.confirmOwner(vectors::accessAssertion).anonymous() && fixture.posted.size() == 1,
        "unconfirmed assertion became the owner");

    // Once the key is known the upgrade decides at once.
    const Team team;
    AppFixture ready;
    ready.settings = tunnel;
    ready.respond = [&](const std::string&) {
        portus::FetchResponse response;
        response.status = 200;
        response.body = team.certs();
        return response;
    };
    ready.start(true);
    auto& known = dynamic_cast<access::AccessIdentity&>(*ready.services->identity);
    require(known.confirmOwner(team.assertion()).access == Access::CfAccess, "assertion not confirmed");
    const auto visitor = upgrade(known, "/ws", publicHost, {{"Cf-Access-Jwt-Assertion", team.assertion()}});
    require(visitor && visitor->at("access") == "cf-access" && visitor->at("localMode") == Json(true)
        && !upgrade(known, "/ws", publicHost, {{"Cf-Access-Jwt-Assertion", team.assertion("https://x.cloudflareaccess.com")}}),
        "upgrade with a known key differs");

    AppFixture open;
    open.settings["JWT_SECRET"] = vectors::hmacKey();
    open.start(false);
    auto& visitors = dynamic_cast<access::AccessIdentity&>(*open.services->identity);
    require(upgrade(visitors, "/ws", publicHost) == Json::object({{"refuse", "auth_required"}, {"message", "Missing token"}}),
        "missing token differs");
    const auto failed = Json::object({{"refuse", "auth_failed"}, {"message", "Authentication failed"}});
    require(upgrade(visitors, "/ws?token=x", publicHost) == failed
        && upgrade(visitors, std::string("/ws?token=") + vectors::paseto, publicHost) == failed, "bad token differs");
    const auto user = upgrade(visitors, "/ws?token=" + bearer("user", "admin").substr(7), publicHost);
    require(user && user->at("localMode").is_null(), "token session differs");
    const auto principal = actio::sessionPrincipal(*user);
    require(principal.access == Access::Token && principal.id == "user" && principal.role == "admin" && principal.name == "N",
        "token session principal differs");
}

void checkSettings() {
    const auto fails = [](bool localMode, std::map<std::string, std::string> settings, std::string_view key) {
        const auto setting = [&](const std::string& name) { return settings.contains(name) ? settings.at(name) : ""; };
        try {
            access::requireStartupSettings(access::readDeployment(setting, localMode));
        } catch (const std::invalid_argument& error) {
            const std::string_view message = error.what();
            for (const auto& [name, value] : settings)
                require(!value.ends_with("-value") || !message.contains(value), "a startup error shows a secret");
            return message.contains(key);
        }
        return false;
    };
    const auto with = [](std::string key, std::string value) {
        auto settings = tunnel;
        settings[std::move(key)] = std::move(value);
        return settings;
    };
    require(!fails(true, {}, "") && !fails(true, tunnel, "") && !fails(false, {{"JWT_SECRET", "secret-value"}}, "")
        && !fails(true, {{"ACTIO_CLOUDFLARE_ENABLED", "0"}, {"ACTIO_TUNNEL_AUTH", "wrong"}}, ""), "valid settings refused");
    require(fails(false, {}, "JWT_SECRET"), "public deployment started without its secret");
    require(fails(true, {{"TUNNEL_TOKEN", "tunnel-value"}}, "tunnel") && fails(true, {{"CLOUDFLARE_TUNNEL_TOKEN", "tunnel-value"}}, "tunnel")
        && fails(true, {{"ACTIO_PUBLIC_URL", "https://actio.example.test"}}, "ACTIO_PUBLIC_URL")
        && fails(true, {{"FRONTEND_URL", "https://actio.example.test"}}, "FRONTEND_URL"), "contradicting settings accepted");
    require(fails(true, {{"ACTIO_CLOUDFLARE_ENABLED", "yes-please"}}, "ACTIO_CLOUDFLARE_ENABLED"), "flag not checked");
    for (const char* domain : {"", "example.test-domain", ".cloudflareaccess.com", "a.b.cloudflareaccess.com"})
        require(fails(true, with("ACTIO_CF_ACCESS_TEAM_DOMAIN", domain), "ACTIO_CF_ACCESS_TEAM_DOMAIN"), "team domain not checked");
    for (const char* origin : {"", "http://actio.example.test", "https://actio.example.test/path", "https://actio.example.test/?q",
                               "https://actio.example.test#x", "https://user@actio.example.test", "https://localhost"})
        require(fails(true, with("ACTIO_CF_PUBLIC_ORIGIN", origin), "ACTIO_CF_PUBLIC_ORIGIN"), "public origin not checked");
    require(fails(true, with("ACTIO_CF_ACCESS_AUD", "good, not-good"), "ACTIO_CF_ACCESS_AUD")
        && fails(true, with("ACTIO_TUNNEL_AUTH", "password"), "ACTIO_TUNNEL_AUTH"), "Access settings not checked");
    auto login = with("ACTIO_TUNNEL_AUTH", "cernere");
    require(fails(true, login, "JWT_SECRET"), "login deployment started without a secret");
    login["JWT_SECRET"] = "secret-value";
    require(fails(true, login, "CERNERE_URL"), "login deployment started without Cernere");
    login["CERNERE_URL"] = "http://cernere.test";
    require(!fails(true, login, ""), "login deployment refused");

    // A real start fails, while tools that only list the routes do not need a deployment.
    AppFixture listing;
    listing.start(false);
    bool refused = false;
    try {
        AppFixture real;
        real.start(false, {}, true);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    require(refused, "process started without JWT_SECRET");
}

void checkContracts() {
    const access::CfAccess config{"team.cloudflareaccess.com", {}, "https://actio.example.test", publicHost};
    for (const char* peer : {"127.0.0.1", "192.0.2.1"})
        for (const char* origin : {"https://actio.example.test", "https://evil.example"}) {
            portus::Headers headers;
            headers.add("Host", publicHost);
            headers.add("Origin", origin);
            require(actio::contracts::tunnel_request.post(access::isTunnelRequest(peer, headers, config), peer, headers, config),
                "isTunnelRequest contract broken");
        }
    for (const char* method : {"GET", "HEAD", "POST", "DELETE"})
        for (const char* path : {"/api/public/issues", "/api/public/issues/", "/api/tasks"})
            require(actio::contracts::public_read.post(access::isPublicRead(method, path), method, path), "isPublicRead contract broken");
}
}

int main() try {
    checkContracts();
    checkLoopback();
    checkPublicMode();
    checkTunnel(false);
    checkTunnel(true);
    checkUpgrade();
    checkSettings();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
