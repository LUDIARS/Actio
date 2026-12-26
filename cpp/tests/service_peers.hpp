// Domain: service-link
#pragma once
// The other services of the tests: their keys, made for one run, and Cernere, which says who may talk to whom.
#include <celeritas/node.hpp>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <openssl/pem.h>
#include <stdexcept>
#include <thread>
#include <utility>
#include "paseto_signer.hpp"
#include "portus/cbor.hpp"
#include "portus/id.hpp"
#include "portus/service_session.hpp"
#include "portus/tls_mutual.hpp"
#include "portus/util.hpp"

namespace service_peers {
using namespace std::chrono_literals;
using portus::Json;

inline void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

inline std::string cbor(const Json& value) { return portus::cbor_encode(value).bytes.value(); }

template<class Condition>
bool eventually(const Condition& condition) {
    const auto until = std::chrono::steady_clock::now() + 60s;
    while (std::chrono::steady_clock::now() < until) {
        if (condition()) return true;
        std::this_thread::sleep_for(20ms);
    }
    return false;
}

struct Key {
    Key() {
        const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), EVP_PKEY_free);
        const std::unique_ptr<BIO, decltype(&BIO_free_all)> out(BIO_new(BIO_s_mem()), BIO_free_all);
        require(key && out && PEM_write_bio_PrivateKey(out.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) == 1, "no key for the test");
        privatePem.resize(static_cast<std::size_t>(BIO_pending(out.get())));
        require(BIO_read(out.get(), privatePem.data(), static_cast<int>(privatePem.size())) > 0, "no key for the test");
        identity = {.certificate_pem = portus::tls_self_signed(privatePem), .private_key_pem = privatePem};
        fingerprint = celeritas::public_key_sha256(identity.certificate_pem).value();
    }
    std::string privatePem, fingerprint;
    celeritas::Identity identity;
};

// What Cernere's register says about the callers. A change reaches Actio at once.
class Cernere {
public:
    Cernere(const Key& actio, std::string name) : localName(std::move(name)) {
        celeritas::NodeOptions options;
        options.service = "cernere";
        options.local_name = localName;
        options.identity = key.identity;
        options.peer_check = [known = actio.fingerprint](const celeritas::PeerKey& peer) {
            return peer.sha256 == known ? std::optional<std::string>("actio") : std::nullopt;
        };
        options.verify = [](const celeritas::Credentials& call) -> std::optional<celeritas::Caller> {
            const bool opening = call.operation == std::to_underlying(portus::ServiceLinkOperation::open_session);
            if (call.service_auth != (opening ? "client:secret" : "session-token")) return std::nullopt;
            return celeritas::Caller{.service = call.connected_service};
        };
        const auto serve = [&](portus::ServiceLinkOperation number, std::function<Json(const Json&)> answer) {
            options.operations.push_back({.number = std::to_underlying(number), .contract_versions = {portus::kServiceLinkVersion},
                .errors = {.version_unsupported = 0x0501, .unauthenticated = 0x0502, .busy = 0x0506, .unavailable = 0x0507},
                .handle = [answer = std::move(answer)](celeritas::Request&& request, const celeritas::Reply& reply) {
                    reply.finish(cbor(answer(request.params)));
                }});
        };
        serve(portus::ServiceLinkOperation::open_session, [this](const Json&) {
            const std::lock_guard lock(mutex_);
            return Json::object({{"session", "s"}, {"token", "session-token"}, {"expiresInMs", 900'000}, {"register", current()}});
        });
        serve(portus::ServiceLinkOperation::wait_register, [this](const Json& params) {
            std::unique_lock lock(mutex_);
            changed_.wait_for(lock, 200ms, [&] { return params.at("revision") != Json(std::to_string(revision_)); });
            return params.at("revision") == Json(std::to_string(revision_)) ? Json::object() : Json::object({{"register", current()}});
        });
        serve(portus::ServiceLinkOperation::issue_service_auth, [this](const Json& params) {
            const std::lock_guard lock(mutex_);
            return Json::object({{"token", "for-" + params.at("audience").as_string() + "-" + std::to_string(++issued_)}, {"expiresInMs", 900'000}});
        });
        auto started = celeritas::Node::start(std::move(options));
        require(started.node != nullptr, "the test's Cernere did not start: " + started.detail);
        node_ = std::move(started.node);
    }

    // A service that may call Actio with these scopes.
    void admit(const std::string& service, const std::string& fingerprint, std::vector<std::string> scopes) {
        change([&] { peers_[service] = {fingerprint, true, false, std::move(scopes)}; });
    }
    // A service that Actio may call.
    void offer(const std::string& service, const std::string& fingerprint) {
        change([&] { peers_[service] = {fingerprint, false, true, {}}; });
    }
    void remove(const std::string& service) {
        change([&] { peers_.erase(service); });
    }

    Json claims(const std::string& service, const std::string& fingerprint) const {
        const auto now = portus::now_ms();
        return Json::object({{"kind", "service"}, {"sub", service}, {"aud", "actio"}, {"scope", Json::array()}, {"gen", 1},
                             {"cnf", Json::object({{"spki", fingerprint}})}, {"iat", portus::iso_time(now)},
                             {"exp", portus::iso_time(now + 900'000)}, {"jti", portus::uuidv4()}});
    }

    const Key key;
    const paseto_test::Signer signer;
    const std::string localName;

private:
    struct Peer { std::string fingerprint; bool inbound = false, outbound = false; std::vector<std::string> scopes; };

    template<class Change>
    void change(const Change& apply) {
        const std::lock_guard lock(mutex_);
        apply();
        ++revision_;
        changed_.notify_all();
    }
    Json current() const {
        auto peers = Json::array();
        for (const auto& [service, peer] : peers_) {
            auto scopes = Json::array();
            for (const auto& scope : peer.scopes) scopes.push_back(scope);
            peers.push_back(Json::object({{"service", service}, {"keys", Json::array({Json(peer.fingerprint)})}, {"generation", 1},
                                          {"inbound", peer.inbound}, {"outbound", peer.outbound}, {"scopes", std::move(scopes)}}));
        }
        return Json::object({{"revision", std::to_string(revision_)}, {"peers", std::move(peers)},
                             {"signingKeys", Json::array({Json::object({{"kid", "k"}, {"publicKey", portus::base64_encode(signer.publicKey())}})})}});
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::map<std::string, Peer> peers_;
    int revision_ = 1, issued_ = 0;
    std::unique_ptr<celeritas::Node> node_;
};
}
