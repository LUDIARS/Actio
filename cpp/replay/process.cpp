// Domain: service-runtime
#include "process.hpp"
#include <chrono>
#include <csignal>
#include <stdexcept>
#include <thread>
#include "portus/env.hpp"
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#endif

namespace actio::replay {
using namespace std::chrono_literals;
namespace fs = std::filesystem;

#ifdef _WIN32
namespace {
std::wstring wide(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())).wstring(); }
}

struct Process::Handle {
    PROCESS_INFORMATION info{};

    Handle(const fs::path& program, const std::vector<std::string>& arguments, const fs::path& log, const std::map<std::string, std::string>& env) {
        SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
        const HANDLE output = CreateFileW(log.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                       OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOW start{};
        start.cb = sizeof(start);
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = start.hStdError = output;
        std::wstring block;
        for (const auto& [name, value] : env) (block += wide(name) + L'=' + wide(value)) += L'\0';
        block += L'\0';
        std::wstring command = L'"' + program.wstring() + L'"';
        for (const auto& argument : arguments) command += L" \"" + wide(argument) + L'"';
        const bool started = CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NEW_PROCESS_GROUP | CREATE_UNICODE_ENVIRONMENT, block.data(), log.parent_path().c_str(), &start, &info);
        CloseHandle(output);
        if (!started) throw std::runtime_error("cannot start " + program.string());
        CloseHandle(info.hThread);
    }
    ~Handle() { CloseHandle(info.hProcess); }
    bool running() { return WaitForSingleObject(info.hProcess, 0) == WAIT_TIMEOUT; }
    void ask() { GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, info.dwProcessId); }
    void kill() { TerminateProcess(info.hProcess, 1); }
};
#else
struct Process::Handle {
    pid_t id = 0;
    bool ended = false;

    Handle(const fs::path& program, const std::vector<std::string>& arguments, const fs::path& log, const std::map<std::string, std::string>& env) {
        std::vector<std::string> pairs;
        for (const auto& [name, value] : env) pairs.push_back(name + '=' + value);
        std::vector<char*> block;
        for (auto& pair : pairs) block.push_back(pair.data());
        block.push_back(nullptr);
        std::vector<std::string> texts{program.string()};
        texts.insert(texts.end(), arguments.begin(), arguments.end());
        std::vector<char*> line;
        for (auto& text : texts) line.push_back(text.data());
        line.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, 1, log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
        posix_spawn_file_actions_adddup2(&actions, 1, 2);
        posix_spawn_file_actions_addchdir_np(&actions, log.parent_path().c_str());
        const int failed = posix_spawn(&id, line[0], &actions, nullptr, line.data(), block.data());
        posix_spawn_file_actions_destroy(&actions);
        if (failed) throw std::runtime_error("cannot start " + texts[0]);
    }
    bool running() {
        if (!ended && waitpid(id, nullptr, WNOHANG) != 0) ended = true;
        return !ended;
    }
    void ask() { ::kill(id, SIGTERM); }
    void kill() { ::kill(id, SIGKILL); }
};
#endif

Process::Process(const fs::path& program, const std::vector<std::string>& arguments, const fs::path& folder,
                 const std::string& log, std::map<std::string, std::string> env) {
    for (const char* name : {"PATH", "SystemRoot", "LD_PRELOAD", "ACTIO_CLOCK_SHIFT"}) if (auto value = portus::get_env(name); !value.empty()) env.try_emplace(name, std::move(value));
    handle_ = std::make_unique<Handle>(program, arguments, folder / log, env);
}

Process::~Process() {
    if (handle_->running()) handle_->ask();
    for (int attempt = 0; attempt < 500 && handle_->running(); ++attempt) std::this_thread::sleep_for(20ms);
    kill();
}

void Process::kill() {
    while (handle_->running()) {
        handle_->kill();
        std::this_thread::sleep_for(20ms);
    }
}

bool Process::running() { return handle_->running(); }
}
