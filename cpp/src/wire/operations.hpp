// Domain: service-link
#pragma once
// What other services may ask for, and the HTTP route that does each. The numbers and names are a contract
// (spec/interface/service-link.md): never give a number another meaning.
#include <cstdint>
#include <string_view>
#include <vector>

namespace actio::wire {
inline constexpr std::uint16_t contractVersion = 1;

enum class Failure : std::uint16_t {
    VersionUnsupported = 0x0b01,
    Unauthenticated = 0x0b02,
    InvalidArgument = 0x0b03,
    Forbidden = 0x0b04,
    NotFound = 0x0b05,
    Conflict = 0x0b06,
    TooLarge = 0x0b07,
    Busy = 0x0b08,
    Unavailable = 0x0b09,
};

// Outside local mode this scope lets a service read tasks as itself: those it made, is assigned to, or whose team it is in
// (spec/feature/task-visibility.md). Every other scope opens nothing there that needs a login.
inline constexpr std::string_view readTasks = "actio-task:read";

// Where a key of `params` goes in the HTTP request. Only a Query may be left out.
enum class Place { Path, Query, Field, Body };
struct Param {
    std::string_view name;
    Place place;
};

struct Operation {
    std::uint16_t number;
    std::string_view name;
    std::string_view method;
    std::string_view path;   // as registered
    std::string_view scope;  // what Cernere's register must grant the caller
    std::vector<Param> params;
    // Adds `created`: whether this request made the row or found one with the same source.
    bool tellsCreated = false;
    // The setting that holds the secret the address asks for.
    std::string_view secret{};
};

const std::vector<Operation>& operations();
}
