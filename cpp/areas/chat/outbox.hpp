// Domain: external-modules
#pragma once
// The send queue. An operation keeps the state it had before a claim, so a transport knows whether an earlier
// attempt may already have reached the other side and must be reconciled instead of repeated.
#include <optional>
#include "records.hpp"

namespace actio::chat {
// The first 32 hex digits of SHA-256.
std::string operationId(std::string_view key);
// Adds one operation per key; a second call with the same key changes nothing.
void enqueue(Tx& tx, std::string_view team, std::string_view key, const portus::Json& payload, std::int64_t now);
portus::Json messageOperation(std::string_view channel, std::string text);

struct DeliveryFailure { std::string message; bool refused = false; };
// "failed" only when the provider refused the request; every other failure leaves the outcome "unknown".
std::string stateAfterFailure(const DeliveryFailure& failure);

class Outbox {
public:
    explicit Outbox(Records& records) : records_(records) {}
    void enqueue(std::string_view team, std::string_view key, const portus::Json& payload, std::int64_t now);
    // Unfinished operations, oldest first.
    std::vector<portus::Json> pending(std::string_view team);
    // Marks the operation as being sent and returns it as it was before. Null when it is already settled.
    portus::Json claim(const portus::Json& operation, std::int64_t now);
    void sent(const portus::Json& operation, std::string_view result, std::int64_t now);
    void failed(const portus::Json& operation, const DeliveryFailure& failure, std::int64_t now);

private:
    Records& records_;
};
}
