// Domain: identity-access
// The project connection to Cernere, against a real WebSocket server on this machine.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include "cernere_client.hpp"
#include "fixture.hpp"
#include "actio/bytes.hpp"
#include "portus/event_loop.hpp"
#include "portus/id.hpp"
#include "portus/tls.hpp"

namespace {
using portus::Json;
namespace access = actio::access;

// Answers the login over HTTP and the commands over /ws/project.
struct FakeCernere {
    portus::LoopThread thread;
    std::unique_ptr<portus::HttpServer> server;
    int port = 0;
    std::atomic<int> logins{0};
    std::atomic<int> loginStatus{200};
    std::mutex mutex;
    std::vector<Json> commands;
    std::vector<std::shared_ptr<portus::WebSocket>> sockets;

    explicit FakeCernere(std::shared_ptr<const portus::TlsServerContext> tls = {}) {
        portus::HttpServerOptions options;
        options.tls = std::move(tls);
        options.routes.emplace_back("POST", "/api/auth/login", [this](portus::RequestContext& request) {
            ++logins;
            const auto body = Json::parse(request.body);
            require(body == Json::object({{"grant_type", "project_credentials"}, {"client_id", "actio"},
                                          {"client_secret", "fixture-only"}}), "login body differs");
            if (loginStatus != 200) return portus::json(Json::object({{"error", "no"}}), loginStatus);
            return portus::json(Json::object({{"accessToken", "a token/with+signs"}}));
        });
        auto& upgrade = options.websocket_upgrade.emplace();
        upgrade.path = "/ws/project";
        upgrade.authorize = [](const auto& request, auto) -> std::optional<Json> {
            if (portus::first_query_value(request.target, "token") != "a token/with+signs") return std::nullopt;
            return Json();
        };
        upgrade.on_connection = [this](const auto& socket, const auto&, const auto&) {
            sockets.push_back(socket);
            socket->send(R"({"type":"connected"})");
            socket->on_message = [this, weak = std::weak_ptr(socket)](std::string_view frame, bool) {
                if (const auto ws = weak.lock()) answer(*ws, Json::parse(frame));
            };
        };
        thread.loop().dispatch_sync([&] {
            server = std::make_unique<portus::HttpServer>(thread.loop(), std::move(options));
            port = server->listen(0);
        });
    }
    ~FakeCernere() {
        thread.loop().dispatch_sync([&] {
            for (const auto& socket : sockets) socket->terminate();
            sockets.clear();
        });
        server->close();
        thread.loop().dispatch_sync([&] { server.reset(); });
    }

    void answer(portus::WebSocket& socket, const Json& message) {
        {
            const std::lock_guard lock(mutex);
            commands.push_back(message);
        }
        const auto& payload = message.at("payload");
        const auto& user = payload.at("userId").as_string();
        auto reply = Json::object({{"type", "module_response"}, {"request_id", message.at("request_id")}});
        if (user == "drop") return socket.terminate();
        if (user == "refused" || user == "coded") {
            reply.set("type", "error");
            reply.set("code", "not_found");
            if (user == "refused") reply.set("message", "User not found");
        } else if (message.at("action") == Json("resolve_user_by_claim")) {
            const auto& account = payload.at("value").as_string();
            reply.set("payload", account == "nobody" ? Json() : account == "broken" ? Json::object({{"userId", " "}})
                                                                                    : Json::object({{"userId", "user-" + account}}));
        } else {
            reply.set("payload", Json::object({{"id", user}, {"displayName", "Name " + user}, {"email", user + "@example.test"},
                                               {"role", "general"}, {"bio", payload.at("bio")}}));
        }
        socket.send(reply.dump());
    }
};

std::string pem(BIO* memory) {
    char* data = nullptr;
    const auto size = BIO_get_mem_data(memory, &data);
    std::string text(data, static_cast<std::size_t>(size));
    BIO_free(memory);
    return text;
}

// A throw-away certificate for `localhost`, trusted through SSL_CERT_FILE like a private CA.
struct Certificate {
    std::string certificate, key;
    std::filesystem::path file = std::filesystem::temp_directory_path() / ("actio-cernere-" + portus::uuidv4() + ".pem");

    Certificate() {
        const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pair(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"), EVP_PKEY_free);
        const std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
        X509_set_version(cert.get(), 2);
        ASN1_INTEGER_set(X509_get_serialNumber(cert.get()), 1);
        X509_gmtime_adj(X509_getm_notBefore(cert.get()), -60);
        X509_gmtime_adj(X509_getm_notAfter(cert.get()), 3600);
        X509_set_pubkey(cert.get(), pair.get());
        auto* name = X509_get_subject_name(cert.get());
        X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, actio::byteData("localhost"), -1, -1, 0);
        X509_set_issuer_name(cert.get(), name);
        auto* names = X509V3_EXT_conf_nid(nullptr, nullptr, NID_subject_alt_name, "DNS:localhost");
        X509_add_ext(cert.get(), names, -1);
        X509_EXTENSION_free(names);
        X509_sign(cert.get(), pair.get(), EVP_sha256());
        auto* memory = BIO_new(BIO_s_mem());
        PEM_write_bio_X509(memory, cert.get());
        certificate = pem(memory);
        memory = BIO_new(BIO_s_mem());
        PEM_write_bio_PrivateKey(memory, pair.get(), nullptr, nullptr, 0, nullptr, nullptr);
        key = pem(memory);
        std::ofstream(file, std::ios::binary) << certificate;
    }
    ~Certificate() {
        std::error_code ignored;
        std::filesystem::remove(file, ignored);
    }
};

template<class Work>
std::string failure(Work work) {
    try {
        work();
    } catch (const access::CernereError& error) {
        return error.what();
    }
    return {};
}

void checkClient() {
    FakeCernere cernere;
    auto services = actio::makeServices(true, {});
    std::map<std::string, std::string> settings;
    services->setting = [&](const std::string& key) { return settings.contains(key) ? settings.at(key) : std::string(); };
    services->users = access::makeCernereUsers(access::makeCernereClient(services));
    require(failure([&] { access::fetchProfile(*services, "a"); }).starts_with("Cernere project credentials not configured"),
        "missing credentials differ");
    require(services->users->find("0123456789").name == "user-01234567"
        && services->users->find("0123456789").email == "0123456789@unknown.local", "placeholder differs");
    require(cernere.logins == 0, "asked Cernere without credentials");

    settings = {{"CERNERE_URL", "http://127.0.0.1:" + std::to_string(cernere.port)},
                {"CERNERE_PROJECT_CLIENT_ID", "actio"}, {"CERNERE_PROJECT_CLIENT_SECRET", "fixture-only"}};
    // A fresh client, because the first one remembers its failure for a few seconds.
    services->users = access::makeCernereUsers(access::makeCernereClient(services));
    require(access::fetchProfile(*services, "a").at("displayName") == "Name a", "profile differs");
    require(access::updateProfile(*services, "a", Json::object({{"bio", "b"}})).at("bio") == "b", "update differs");
    {
        const std::lock_guard lock(cernere.mutex);
        const auto& update = cernere.commands.back();
        require(update.at("type") == "module_request" && update.at("module") == "profile" && update.at("action") == "update"
            && update.at("payload").at("userId") == "a", "command frame differs");
    }
    require(failure([&] { access::fetchProfile(*services, "refused"); }) == "User not found"
        && failure([&] { access::fetchProfile(*services, "coded"); }) == "Cernere error: not_found", "refusal differs");

    require(access::resolveDiscordUser(*services, "7") == "user-7" && !access::resolveDiscordUser(*services, "nobody"),
        "Discord lookup differs");
    require(failure([&] { access::resolveDiscordUser(*services, "broken"); }) == "Cernere identity response is invalid",
        "a broken identity passed as an answer");
    {
        const std::lock_guard lock(cernere.mutex);
        require(cernere.commands.back().at("payload") == Json::object({{"claim", "discord_id"}, {"value", "broken"}}),
            "claim differs");
    }

    const auto users = access::findUsers(*services, {"x", "refused", "x", "y"});
    require(users.size() == 3 && users.at("x").name == "Name x" && users.at("refused").name == "user-refused"
        && users.at("y").email == "y@example.test" && cernere.logins == 1, "batch lookup differs");
    const auto asked = [&] {
        const std::lock_guard lock(cernere.mutex);
        return cernere.commands.size();
    };
    const auto before = asked();
    services->users->find("x");
    require(asked() == before, "cached user asked again");

    std::vector<std::thread> callers;
    std::atomic<int> right{0};
    for (int i = 0; i < 8; ++i)
        callers.emplace_back([&, i] {
            const auto name = "t" + std::to_string(i);
            if (access::fetchProfile(*services, name).at("id") == Json(name)) ++right;
        });
    for (auto& caller : callers) caller.join();
    require(right == 8 && cernere.logins == 1, "answers were mixed up between callers");

    require(failure([&] { access::fetchProfile(*services, "drop"); }) == "WS closed", "lost connection differs");
    require(access::fetchProfile(*services, "again").at("id") == "again" && cernere.logins == 2, "did not connect again");

    services->users = access::makeCernereUsers(access::makeCernereClient(services));
    cernere.loginStatus = 401;
    require(failure([&] { access::fetchProfile(*services, "a"); }) == R"(Cernere project login failed: 401 {"error":"no"})",
        "failed login differs");
    failure([&] { access::fetchProfile(*services, "a"); });
    require(cernere.logins == 3, "a failed login was repeated at once");
}

#ifndef _WIN32
// An https Cernere: the login and the project connection both check its certificate. Runs in a process that has not read
// the CA list yet, so it comes before anything else that uses TLS.
void checkTls() {
    const Certificate trusted, other;
    setenv("SSL_CERT_FILE", trusted.file.c_str(), 1);
    const auto ask = [](const Certificate& certificate, const char* host, int& logins) {
        FakeCernere cernere(portus::TlsServerContext::from_pem(certificate.certificate, certificate.key));
        auto services = actio::makeServices(true, {});
        const std::map<std::string, std::string> settings{
            {"CERNERE_URL", std::string("https://") + host + ':' + std::to_string(cernere.port)},
            {"CERNERE_PROJECT_CLIENT_ID", "actio"}, {"CERNERE_PROJECT_CLIENT_SECRET", "fixture-only"}};
        services->setting = [&](const std::string& key) { return settings.contains(key) ? settings.at(key) : std::string(); };
        services->users = access::makeCernereUsers(access::makeCernereClient(services));
        const auto name = services->users->find("a").name;
        logins = cernere.logins;
        return name;
    };
    int logins = 0;
    require(ask(trusted, "localhost", logins) == "Name a" && logins == 1, "no answer from Cernere over TLS");
    require(ask(other, "localhost", logins) == "user-a" && logins == 0, "an unknown certificate was trusted");
    require(ask(trusted, "127.0.0.1", logins) == "user-a" && logins == 0, "a certificate for another host was trusted");
}
#else
void checkTls() {}
#endif
}

int main() try {
    checkClient();
    checkTls();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
