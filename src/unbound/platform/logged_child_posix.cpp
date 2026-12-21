/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>

#include "src/unbound/platform/logged_child.hpp"

namespace unbound::platform {

namespace {

/// \brief The exit code a waitpid status stands for: the exit status of a normal exit, 128 + the
///   signal number for a child killed by a signal, else nullopt.
std::optional<int> exitCodeOf(int status) {
    constexpr int k_signal_exit_base = 128;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return k_signal_exit_base + WTERMSIG(status);
    return std::nullopt;
}

}  // namespace

LoggedChild::LoggedChild(std::uint64_t pid, void* handle)
    : m_pid(pid), m_handle(handle), m_done(false) {}

LoggedChild::LoggedChild(LoggedChild&& other) noexcept
    : m_pid(other.m_pid),
      m_handle(other.m_handle),
      m_done(other.m_done),
      m_exit_code(other.m_exit_code) {
    other.m_handle = nullptr;
    other.m_done = true;
    other.m_exit_code.reset();
}

LoggedChild& LoggedChild::operator=(LoggedChild&& other) noexcept {
    if (this == &other) return *this;
    m_pid = other.m_pid;
    m_handle = other.m_handle;
    m_done = other.m_done;
    m_exit_code = other.m_exit_code;
    other.m_handle = nullptr;
    other.m_done = true;
    other.m_exit_code.reset();
    return *this;
}

LoggedChild::~LoggedChild() = default;

bool LoggedChild::running() {
    if (m_done) return false;
    int status = 0;
    pid_t const waited = ::waitpid(static_cast<pid_t>(m_pid), &status, WNOHANG);
    if (waited == 0) return true;
    m_done = true;
    if (waited > 0) m_exit_code = exitCodeOf(status);
    return false;
}

std::optional<int> LoggedChild::exitCode() const { return m_exit_code; }

void LoggedChild::kill() {
    if (!running()) return;
    ::kill(static_cast<pid_t>(m_pid), SIGKILL);
    int status = 0;
    pid_t waited = 0;
    do {
        waited = ::waitpid(static_cast<pid_t>(m_pid), &status, 0);
    } while (waited < 0 && errno == EINTR);
    m_done = true;
    if (waited > 0) m_exit_code = exitCodeOf(status);
}

std::optional<LoggedChild> spawnLogged(std::string const& exe_path,
                                       std::vector<std::string> const& args,
                                       std::string const& log_path) {
    int const log = ::open(log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (log < 0) return std::nullopt;

    std::vector<std::string> owned{exe_path};
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(owned.size() + 1);
    for (std::string& arg : owned) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    bool started = false;
    posix_spawn_file_actions_t actions;
    if (::posix_spawn_file_actions_init(&actions) == 0) {
        if (::posix_spawn_file_actions_adddup2(&actions, log, STDOUT_FILENO) == 0 &&
            ::posix_spawn_file_actions_adddup2(&actions, log, STDERR_FILENO) == 0 &&
            ::posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) ==
                0 &&
            ::posix_spawn_file_actions_addclosefrom_np(&actions, STDERR_FILENO + 1) == 0) {
            auto const spawn =
                exe_path.find('/') == std::string::npos ? &::posix_spawnp : &::posix_spawn;
            started = spawn(&pid, exe_path.c_str(), &actions, nullptr, argv.data(), environ) == 0;
        }
        ::posix_spawn_file_actions_destroy(&actions);
    }
    ::close(log);
    if (!started) return std::nullopt;
    return LoggedChild(static_cast<std::uint64_t>(pid), nullptr);
}

}  // namespace unbound::platform
