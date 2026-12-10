/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Process-level OS services: who am I, spawn a copy of me, run a child to completion, open a
// browser.
namespace unbound::platform {

/// \brief Absolute path of the running executable, or empty when the OS will
/// not say (the caller falls back to argv[0]).
/// \detail UTF-8 on both platforms; on Windows the separators are backslashes
/// as GetModuleFileNameW reports them, which std::filesystem accepts.
[[nodiscard]] std::string executablePath();

/// \brief Runs `exe_path` with `args` as argv[1..] as an INDEPENDENT, detached
/// child: it outlives this process and nothing ever waits on it. Returns the
/// child's process id, or nullopt if it could not be started.
/// \detail On Windows the child is created with CREATE_NEW_CONSOLE |
/// CREATE_NEW_PROCESS_GROUP and no inherited handles, so a spawned dedicated
/// server keeps a console of its own and neither process can kill the other
/// with a Ctrl-C; the command line is built by windowsCommandLine().
[[nodiscard]] std::optional<std::uint64_t> spawnSelf(std::string const& exe_path,
                                                     std::vector<std::string> const& args);

/// \brief Runs `exe_path` with `args` as argv[1..] and waits for it to exit.
/// \detail Returns the child's exit code (0..255 on POSIX, where a child killed by a signal
///   reports 128 + the signal number; the process exit code on Windows), or nullopt when it could
///   not be started or did not exit within `timeout` (it is then killed and reaped before the
///   call returns). Blocks the calling thread. Unlike spawnSelf the child is not detached and gets
///   no console of its own: it shares this process's standard streams. On POSIX the SIGCHLD
///   disposition is reset to the default for the call (so the child can be waited on even after
///   spawnSelf ignored child exits) and restored afterwards; the call is not thread-safe against
///   a concurrent spawnSelf or runAndWait.
[[nodiscard]] std::optional<int> runAndWait(std::string const& exe_path,
                                            std::vector<std::string> const& args,
                                            std::chrono::milliseconds timeout);

/// \brief A child process started by spawnTracked that this process still owns: it can be polled
///   and stopped, and its pid is never reused while this object exists.
/// \detail Move-only (copy deleted; a moved-from object reports running() false and stops nothing).
///   Destroying it neither stops nor waits for the child: on Windows the process handle is closed,
///   on POSIX an exited child that was never reaped stays a zombie until this process exits.
class TrackedChild {
   public:
    /// \brief Takes over `other`'s child; `other` is left tracking nothing.
    TrackedChild(TrackedChild&& other) noexcept;
    /// \brief Releases the child this object tracked (as the destructor does) and takes over
    ///   `other`'s; `other` is left tracking nothing. Self-assignment changes nothing.
    TrackedChild& operator=(TrackedChild&& other) noexcept;
    TrackedChild(TrackedChild const&) = delete;
    TrackedChild& operator=(TrackedChild const&) = delete;
    /// \brief Releases the child without stopping or waiting for it (see the class detail).
    ~TrackedChild();

    /// \brief The child's process id as spawnTracked reported it.
    [[nodiscard]] std::uint64_t pid() const;

    /// \brief True while the child has not exited.
    /// \detail POSIX: waitpid(pid, WNOHANG); the first call that sees the exit reaps the child,
    ///   that call and every later one return false (an ECHILD answer also counts as exited).
    ///   Windows: the process handle is not yet signalled. Non-blocking.
    [[nodiscard]] bool running();

    /// \brief Asks the child to stop; returns at once. No-op when !running().
    /// \detail POSIX: SIGTERM (an SDL client turns it into a quit and exits cleanly; a child may
    ///   ignore it). Windows: TerminateProcess(handle, 1), a hard stop.
    void terminate();

    /// \brief Stops the child for certain and reaps it; afterwards running() is false.
    /// \detail No-op when !running(). POSIX: SIGKILL, then a blocking waitpid. Windows:
    ///   TerminateProcess(handle, 1), then a wait for the handle.
    void kill();

   private:
    friend std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                                    std::vector<std::string> const& args);

    /// \brief Tracks the started child `pid` (`handle`: the Windows process handle, else null).
    TrackedChild(std::uint64_t pid, void* handle);

    std::uint64_t m_pid = 0;
    void* m_handle = nullptr;
    bool m_done = true;
};

/// \brief Runs `exe_path` with `args` as argv[1..] as a child this process keeps track of; the
///   tracked counterpart of spawnSelf (same Windows creation flags and command line).
/// \pre POSIX: spawnSelf has not been called in this process (it sets SIGCHLD to SIG_IGN, after
///   which the kernel reaps children itself and a tracked pid may be reused). spawnTracked itself
///   never changes the SIGCHLD disposition.
/// \return The tracked child, or nullopt when it could not be started (missing or
///   non-executable file).
[[nodiscard]] std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                                       std::vector<std::string> const& args);

/// Opens `url` in the user's default browser. Best-effort and fire-and-forget
/// -- no browser is not a failure the caller can act on.
void openUrl(std::string const& url);

/// \brief While alive, asks the OS to wake this process's timed sleeps (std::this_thread
///   sleep_until and the like) to within about 1 ms, so a fixed-rate loop paced by sleeps runs
///   evenly.
/// \detail Windows: timeBeginPeriod(1) at construction and the matching timeEndPeriod(1) at
///   destruction when the request was granted (the default timer period there is about 15.6 ms,
///   which bunches a 100 Hz loop into bursts). POSIX: nothing; sleeps already wake at that
///   precision. A process without a window of its own (the SDL-free dedicated server) needs it;
///   an SDL process already gets 1 ms from SDL.
class TimerResolutionRequest {
   public:
    TimerResolutionRequest();
    ~TimerResolutionRequest();
    TimerResolutionRequest(TimerResolutionRequest const&) = delete;
    TimerResolutionRequest& operator=(TimerResolutionRequest const&) = delete;
    TimerResolutionRequest(TimerResolutionRequest&&) = delete;
    TimerResolutionRequest& operator=(TimerResolutionRequest&&) = delete;

   private:
    [[maybe_unused]] bool m_raised = false;
};

}  // namespace unbound::platform
