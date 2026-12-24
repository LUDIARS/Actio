// Domain: external-modules
#pragma once
// What a chat provider can do. Connections, messages and operations are the stored JSON records.
#include <string>
#include <vector>
#include "errors.hpp"
#include "portus/json.hpp"

namespace actio::chat {
struct MessagePage {
    std::vector<portus::Json> messages;
    portus::Json cursor;
    bool complete = false;
};

class Transport {
public:
    virtual ~Transport() = default;
    // Throws ChatError 400 when the destination may not be used.
    virtual void validate(const portus::Json& connection) = 0;
    virtual std::vector<std::string> threads(const portus::Json& connection, const std::string& channel) = 0;
    virtual MessagePage messages(const portus::Json& connection, const std::string& channel, const portus::Json& cursor) = 0;
    // Which of the given messages no longer exist.
    virtual std::vector<std::string> deleted(const portus::Json& connection, const std::string& channel,
                                             const std::vector<std::string>& ids) = 0;
    // A message named by an intake request.
    virtual portus::Json sourceMessage(const portus::Json&, const std::string&, const std::string&) {
        throw std::runtime_error("この接続では元投稿の参照に対応していません");
    }
    // Returns the ID of the result. Reconciles an unknown earlier outcome and never repeats a mutation blindly.
    virtual std::string deliver(const portus::Json& connection, const portus::Json& operation) = 0;
};

class IntakeReviewer {
public:
    virtual ~IntakeReviewer() = default;
    // The checked review. Throws when no review is available.
    virtual portus::Json review(const std::string& content, const std::vector<std::string>& existingTitles) = 0;
};
}
