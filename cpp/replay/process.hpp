// Domain: service-runtime
#pragma once
// Another program, running with nothing from this one's environment but what it needs to find its libraries and what it is given.
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace actio::replay {
class Process {
public:
    // Starts `program` in `folder` and writes what it says to `folder / log`. An argument holds no double quote.
    Process(const std::filesystem::path& program, const std::vector<std::string>& arguments, const std::filesystem::path& folder,
            const std::string& log, std::map<std::string, std::string> env);
    // Asks it to end as Ctrl+C does, and ends it after ten seconds.
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    bool running();
    // Ends it at once, for a program with nothing to put away.
    void kill();

private:
    struct Handle;
    std::unique_ptr<Handle> handle_;
};
}
