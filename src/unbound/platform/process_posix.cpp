/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <thread>

#include "src/unbound/platform/process.hpp"

namespace unbound::platform {

namespace {

// A detached child must not become a zombie, and nobody wait()s on one. Set
// once, lazily, so no caller can forget it.
void ignoreChildExits() {
    [[maybe_unused]] static bool const k_once = [] {
        std::signal(SIGCHLD, SIG_IGN);
        return true;
    }();
}

}  // namespace

std::string executablePath() {
    std::string path(4096, '\0');
    ssize_t const length = ::readlink("/proc/self/exe", path.data(), path.size() - 1);
    if (length <= 0) return {};
    path.resize(static_cast<std::size_t>(length));
    return path;
}

std::optional<std::uint64_t> spawnSelf(std::string const& exe_path,
                                       std::vector<std::string> const& args) {
    ignoreChildExits();
    std::vector<std::string> owned{exe_path};  // argv[0]
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(owned.size() + 1);
    for (std::string& arg : owned) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    if (::posix_spawn(&pid, exe_path.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(pid);
}

/// \brief Runs the child and waits for it; see the header.
/// \detail Polls waitpid(WNOHANG) every 5 ms until the deadline; on timeout sends SIGKILL and
///   reaps the child with a blocking waitpid.
std::optional<int> runAndWait(std::string const& exe_path, std::vector<std::string> const& args,
                              std::chrono::milliseconds timeout) {
    constexpr auto k_poll_interval = std::chrono::milliseconds(5);
    constexpr int k_signal_exit_base = 128;
    struct sigaction default_action{};
    default_action.sa_handler = SIG_DFL;
    sigemptyset(&default_action.sa_mask);
    struct sigaction previous_action{};
    ::sigaction(SIGCHLD, &default_action, &previous_action);

    std::vector<std::string> owned{exe_path};
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(owned.size() + 1);
    for (std::string& arg : owned) argv.push_back(arg.data());
    argv.push_back(nullptr);

    std::optional<int> result;
    pid_t pid = 0;
    if (::posix_spawn(&pid, exe_path.c_str(), nullptr, nullptr, argv.data(), environ) == 0) {
        auto const deadline = std::chrono::steady_clock::now() + timeout;
        int status = 0;
        pid_t waited = 0;
        while ((waited = ::waitpid(pid, &status, WNOHANG)) == 0 &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(k_poll_interval);
        }
        if (waited == 0) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, &status, 0);
        } else if (waited == pid && WIFEXITED(status)) {
            result = WEXITSTATUS(status);
        } else if (waited == pid && WIFSIGNALED(status)) {
            result = k_signal_exit_base + WTERMSIG(status);
        }
    }
    ::sigaction(SIGCHLD, &previous_action, nullptr);
    return result;
}

TrackedChild::TrackedChild(std::uint64_t pid, void* handle)
    : m_pid(pid), m_handle(handle), m_done(false) {}

TrackedChild::TrackedChild(TrackedChild&& other) noexcept
    : m_pid(other.m_pid), m_handle(other.m_handle), m_done(other.m_done) {
    other.m_handle = nullptr;
    other.m_done = true;
}

std::uint64_t TrackedChild::pid() const { return m_pid; }

TrackedChild& TrackedChild::operator=(TrackedChild&& other) noexcept {
    if (this == &other) return *this;
    m_pid = other.m_pid;
    m_handle = other.m_handle;
    m_done = other.m_done;
    other.m_handle = nullptr;
    other.m_done = true;
    return *this;
}

TrackedChild::~TrackedChild() = default;

bool TrackedChild::running() {
    if (m_done) return false;
    int status = 0;
    pid_t const waited = ::waitpid(static_cast<pid_t>(m_pid), &status, WNOHANG);
    if (waited == 0) return true;
    m_done = true;
    return false;
}

void TrackedChild::terminate() {
    if (!running()) return;
    ::kill(static_cast<pid_t>(m_pid), SIGTERM);
}

void TrackedChild::kill() {
    if (!running()) return;
    ::kill(static_cast<pid_t>(m_pid), SIGKILL);
    int status = 0;
    ::waitpid(static_cast<pid_t>(m_pid), &status, 0);
    m_done = true;
}

std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                         std::vector<std::string> const& args) {
    std::vector<std::string> owned{exe_path};
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(owned.size() + 1);
    for (std::string& arg : owned) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    if (::posix_spawn(&pid, exe_path.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
        return std::nullopt;
    }
    return TrackedChild(static_cast<std::uint64_t>(pid), nullptr);
}

void openUrl(std::string const& url) {
    (void)std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
}

TimerResolutionRequest::TimerResolutionRequest() = default;

TimerResolutionRequest::~TimerResolutionRequest() = default;

}  // namespace unbound::platform
