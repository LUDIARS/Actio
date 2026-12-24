// Domain: service-runtime
#pragma once
// The program under test.
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include "process.hpp"

namespace actio::replay {
class Backend {
public:
    // Starts `program` in `folder`, writes what it says to folder/backend.log and returns once it answers. Throws with
    // the end of that log when it does not.
    Backend(const std::filesystem::path& program, const std::filesystem::path& folder, std::map<std::string, std::string> env);
    const std::string& origin() const { return origin_; }
    // See Process.
    void stop();

private:
    std::unique_ptr<Process> process_;
    std::string origin_;
};
}
