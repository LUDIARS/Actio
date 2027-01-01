#pragma once
// What a declared screen may read and do, and the one door it does it through (contract actio-front/1, the format is
// AIFormat's FORMAT_SCREEN.md). A screen names operations. Addresses, permissions and judgments stay on this side.
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "portus/json.hpp"
#include "screen.hpp"

namespace actio::screens::front {
inline constexpr std::string_view contract = "actio-front/1";

// read only reads. write can be undone. human deletes, approves or hands out rights: a person does it on Actio's own screen.
enum class Level { read, write, human };
std::string_view nameOf(Level level);

struct Field {
    enum class Kind { text, integer, flag, choice, when };
    std::string_view name;
    Kind kind = Kind::text;
    // The longest text in UTF-16 units, or the largest integer.
    std::size_t max = 200;
    bool required = false;
    // null, and "" for a text, empties the value.
    bool clears = false;
    std::vector<std::string_view> choices;
};

struct Operation {
    std::string_view name;
    Level level;
    std::string_view about;
    std::vector<Field> fields;
    // Receives input that fits `fields`. It asks the API as the signed-in person, so nothing here grants a right.
    std::function<Answer(const Screen&, const portus::Json& input)> run;
};
const std::vector<Operation>& operations();
const Operation* find(std::string_view name);
// The table as the format's "operations" declaration. cpp/web/public/ui/actio.operations.json is a copy of it.
portus::Json describe();
// What is wrong with the input, or empty.
std::string problemOf(const Operation& operation, const portus::Json& input);

// The connections of the pages that are open now. They live in memory: after a restart a page connects again, and an
// operation whose answer it never saw is reported as unknown instead of being sent twice.
class Door {
public:
    explicit Door(std::function<std::int64_t()> clock);
    portus::Reply connect(const Screen& screen, const portus::Json& ask);
    portus::Reply sync(const Screen& screen, const portus::Json& ask);
    portus::Reply act(const Screen& screen, const portus::Json& ask);
    portus::Reply close(const Screen& screen, const portus::Json& ask);

private:
    struct Act {
        std::string what;
        std::optional<portus::Json> answer;
        int status = 200;
    };
    struct Connection {
        std::string user;
        std::int64_t usedAt = 0;
        double left = 0;
        std::map<std::string, Act> acts;
        std::vector<std::string> order;
    };
    // The refusal, or nothing when the session belongs to this person and may go on.
    std::optional<portus::Reply> enter(const Screen& screen, const portus::Json& ask);

    const std::function<std::int64_t()> clock_;
    std::mutex mutex_;
    std::map<std::string, Connection> connections_;
};
}
