/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// A polled child process whose output goes to a file and whose exit code is kept, for jobs the
// caller reports on.
namespace unbound::platform {

/// \brief A child process started by spawnLogged: its stdout and stderr go to a file, it is
///   polled, and its exit code is kept once it has exited.
/// \detail Move-only; a moved-from object reports running() false, exitCode() nullopt, and kill()
///   on it does nothing. Destroying a running child neither stops nor waits for it (as
///   TrackedChild). Not thread-safe: one owner polls it.
class LoggedChild {
   public:
    /// \brief Takes over `other`'s child and recorded exit code; `other` is left tracking
    ///   nothing.
    LoggedChild(LoggedChild&& other) noexcept;
    /// \brief Releases the child this object tracked (as the destructor does) and takes over
    ///   `other`'s child and recorded exit code; `other` is left tracking nothing.
    ///   Self-assignment changes nothing.
    LoggedChild& operator=(LoggedChild&& other) noexcept;
    LoggedChild(LoggedChild const&) = delete;
    LoggedChild& operator=(LoggedChild const&) = delete;
    /// \brief Releases the child without stopping or waiting for it (see the class detail).
    ~LoggedChild();

    /// \brief True while the child has not exited. Non-blocking.
    /// \detail The first call that sees the exit reaps the child and records its exit code; that
    ///   call and every later one return false.
    [[nodiscard]] bool running();

    /// \brief The child's exit code once running() has returned false: 0..255 from a normal exit
    ///   on POSIX, 128 + the signal number for a child killed by a signal, the process exit code
    ///   on Windows. nullopt while it runs, when the exit status could not be read (POSIX ECHILD),
    ///   and on a moved-from object.
    [[nodiscard]] std::optional<int> exitCode() const;

    /// \brief Stops the child for certain and reaps it (POSIX SIGKILL plus a blocking waitpid;
    ///   Windows TerminateProcess(handle, 1) plus a wait). Afterwards running() is false and
    ///   exitCode() holds what the kill produced (POSIX 128 + 9, Windows 1). No-op when not
    ///   running.
    void kill();

   private:
    friend std::optional<LoggedChild> spawnLogged(std::string const& exe_path,
                                                  std::vector<std::string> const& args,
                                                  std::string const& log_path);

    /// \brief Tracks the started child `pid` (`handle`: the Windows process handle, else null).
    LoggedChild(std::uint64_t pid, void* handle);

    std::uint64_t m_pid = 0;
    void* m_handle = nullptr;
    bool m_done = true;
    std::optional<int> m_exit_code;
};

/// \brief Starts `exe_path` with `args` as argv[1..]. Its stdout and stderr both go to `log_path`,
///   which is created or truncated first.
/// \pre POSIX: spawnSelf has not been called in this process (as spawnTracked).
/// \detail An `exe_path` without a directory separator ('/' anywhere; also '\' on Windows) is
///   searched for; otherwise it is used as given. POSIX searches PATH (posix_spawnp). Windows
///   leaves the search to CreateProcessW with no application name: the calling program's
///   directory, the current directory and the system directories come before PATH, and only
///   ".exe" is appended.
///   The child's standard input is empty: a read sees end of file at once. Besides that and the
///   log it inherits no other handle (POSIX: descriptor) of this process. It gets no console
///   window of its own (Windows CREATE_NO_WINDOW).
///   The parent keeps no handle on the log, so the caller may read it at any time, during the run
///   included. On Windows a reader during the run must open it with write sharing
///   (FILE_SHARE_WRITE).
///   A second call on the same path while anything started by the first still writes there: on
///   Windows it returns nullopt (the first child or a surviving grandchild holds the log); on
///   POSIX it truncates the log under the running writer.
/// \return The child, or nullopt when the log or the empty input could not be opened or the
///   program could not be started (missing, not executable, a bare name the search does not
///   find; on Windows that includes a name that exists only as a ".cmd" or ".bat" shim). The log
///   file may then exist, empty.
[[nodiscard]] std::optional<LoggedChild> spawnLogged(std::string const& exe_path,
                                                     std::vector<std::string> const& args,
                                                     std::string const& log_path);

}  // namespace unbound::platform
