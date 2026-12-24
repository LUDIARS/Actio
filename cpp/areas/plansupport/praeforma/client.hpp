// Domain: planning-support
#pragma once
#include <chrono>
#include <stdexcept>
#include <string>
#include "actio/area.hpp"

namespace actio::plansupport {
// Any failed exchange with Pf. Its text never reaches a caller; each route answers with its own message.
class PraeformaError : public std::runtime_error { using std::runtime_error::runtime_error; };

// Pf answered that it has no such project, specification or task.
class PraeformaMissing : public PraeformaError { using PraeformaError::PraeformaError; };
inline constexpr const char* praeforma_missing = "Pf に見つかりません";

// Reads stay plain; Pf's personal mode requires its own Origin on writes.
portus::HeaderList praeformaRequestHeaders(const std::string& baseUrl, const std::string& token, const std::string& method);

// Pf's read contract plus the one write-back. Every method throws when Pf cannot be reached or answers out of contract.
class PraeformaClient {
public:
    // All requests of one client share `limit`. Throws when PRAEFORMA_URL is missing or invalid, before anything is sent.
    explicit PraeformaClient(Services& services, std::chrono::milliseconds limit = std::chrono::seconds(8));

    portus::Json implementationManifest(const std::string& project) const;
    portus::Json projects() const;
    portus::Json specs(const std::string& project) const;
    // {spec, targets, acceptance, fingerprint}
    portus::Json spec(const std::string& project, const std::string& spec) const;
    portus::Json revisionTasks(const std::string& project, const std::string& status, int offset) const;
    portus::Json revisionTask(const std::string& project, const std::string& task) const;
    struct Image { std::string contentType, bytes; };
    Image revisionTaskImage(const std::string& project, const std::string& task, const std::string& shot) const;
    void updateRevisionTask(const std::string& project, const std::string& task, const portus::Json& patch) const;

private:
    portus::FetchResponse send(const std::string& method, const std::string& path, const portus::Json* body = nullptr) const;
    portus::Json get(const std::string& path) const;

    Services& services_;
    std::chrono::steady_clock::time_point until_;
    std::string base_;
    std::string token_;
};
}
