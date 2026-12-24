// Domain: external-modules
#pragma once
// The subset of zod 4.3 that the planning routes declare their inputs with. A Type reports the same accepted values,
// output key order and messages as its zod counterpart, so fingerprints and 400 answers match the Node backend.
#include <functional>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "portus/json.hpp"

namespace actio::plansupport::shape {
// Every issue message joined with "; ", as planningRoutes.onError reports a ZodError.
class Mismatch : public std::runtime_error { using std::runtime_error::runtime_error; };

struct Issue {
    std::string message;
    // Later refinements still run after this issue (zod's `continue: true`).
    bool soft = false;
};

// A value on its way through a Type. No value stands for JavaScript's undefined.
struct Draft {
    std::optional<portus::Json> value;
    std::vector<Issue> issues;
};

class Type {
public:
    using Step = std::function<void(Draft&)>;
    explicit Type(Step parse) : parse_(std::move(parse)) {}

    // Strings and arrays. Text is measured in UTF-16 units.
    Type min(std::size_t length) const;
    Type max(std::size_t length) const;
    Type trim() const;
    Type matches(std::function<bool(std::string_view)> accepts, std::string message) const;
    // Numbers.
    Type integer() const;
    Type atLeast(double minimum) const;
    Type atMost(double maximum) const;
    Type positive() const;

    Type refine(std::function<bool(const portus::Json&)> accepts, std::string message) const;
    Type nullable() const;
    Type optional() const;
    Type withDefault(portus::Json value) const;

    void run(Draft& draft) const;
    bool optionalKey() const { return optional_; }

private:
    struct Check {
        Step run;
        // Length checks also run on a value that already failed, when it has a length.
        bool always = false;
    };
    Type with(Step check, bool always = false) const;

    Step parse_;
    std::vector<Check> checks_;
    bool optional_ = false;
};

enum class Extra { Strip, Reject, Keep };
using Fields = std::vector<std::pair<std::string, Type>>;

Type text();
Type number();
Type boolean();
Type any();
Type oneOf(std::vector<std::string> values);
Type constant(portus::Json value);
Type array(Type element);
Type object(Fields fields, Extra extra = Extra::Strip);
Type record(Type value);
// The first type that accepts the value.
Type either(std::vector<Type> options);
// z.discriminatedUnion on a string property.
Type tagged(std::string key, std::vector<std::pair<std::string, Type>> options);
// A fixed-length array of finite numbers. Its messages are not zod's.
Type numbers(std::size_t length);
// z.iso.datetime({ offset: true })
Type instant();

// Throws Mismatch.
portus::Json parse(const Type& type, std::optional<portus::Json> value);
// nullopt instead of an exception, as safeParse.
std::optional<portus::Json> tryParse(const Type& type, const portus::Json& value);
}
