# PLAN-map-editor-child-output: a tracked child whose output goes to a file and whose exit code is known

Status: ready
Branch: feature/map-editor
Pair: low
Backlog source: docs/backlog/improve-map-editor.md line 1 (via the runway `docs/plans/PLAN-RUNWAY-map-editor.md`, piece 1)
Concept sources: none (platform service)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The configure page's map editor (runway piece 2) bakes by running a child process: `bazel build //maps:<n>` in the repo, `map_compile` in a shipped folder. The child must not block the single-threaded panel loop. The editor shows whether the child succeeded and the tail of its output. Today's `platform::TrackedChild` gives neither an exit code nor the output, and `runAndWait` blocks. This plan adds a small polled child type that writes its stdout and stderr to a file and reports its exit code.

## Scope

- In:
  - New target `//src/unbound/platform:logged_child` (header `logged_child.hpp`, `logged_child_posix.cpp`, `logged_child_windows.cpp`), with `spawnLogged` and `LoggedChild`.
  - An executable name without a directory separator is looked up in `PATH` (so `bazel` resolves as on a shell).
  - `scripts/dependency_rules.txt`: nothing new (a platform-internal target with no first-party deps; see Design).
- Out:
  - Any change to `platform/process.hpp`, `TrackedChild`, `spawnTracked`, `spawnSelf` or `runAndWait`.
  - Any caller (the editor's bake is piece 2).
  - Reading the output file back (piece 2 reads it with ordinary file I/O).

## Current state

- `src/unbound/platform/process.hpp`:
  - `TrackedChild` has `pid()`, `running()` (POSIX `waitpid(WNOHANG)`, which discards the status; Windows `WaitForSingleObject(h, 0)`), `terminate()` and `kill()`, and no exit code.
  - `spawnTracked(exe, args)` uses `posix_spawn` with `environ` and no file actions, so the child shares this process's stdout and stderr. On Windows it uses `CreateProcessW` with `CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP`, `bInheritHandles = FALSE`.
  - Its `\pre`: `spawnSelf` has not been called in this process, because `spawnSelf` sets `SIGCHLD` to `SIG_IGN`.
  - `rdeps(//..., //src/unbound/platform:process)` is 96 targets.
- `process_posix.cpp` builds argv as `{exe_path, args...}` and uses `posix_spawn`, never `posix_spawnp`, so a bare name is not looked up in `PATH`. `process_windows.cpp` builds the command line with `windowsCommandLine(exe, args)` from `:windows_command_line` (`windows_command_line.hpp`) and converts it with a file-local `widen()`.
- `//src/unbound/platform:process_test` is Linux-only (`target_compatible_with = ["@platforms//os:linux"]`) and spawns `/bin/true`, `/bin/sleep` and `/bin/sh`.
- The `--configure` process (which will use this) never calls `spawnSelf`; the panel launcher uses `spawnTracked` (`app/launch.cpp:62`). The game process's `spawnSelf` (`app/main.cpp:2101`) runs in the game process, not the panel.

## Design

New leaf target in `src/unbound/platform/BUILD.bazel`, modelled on `:process`:

```python
# A polled child process whose stdout and stderr go to a file and whose exit code is kept once it
# has exited; for jobs the caller reports on (the configure page's map bake).
cc_library(
    name = "logged_child",
    srcs = select({
        "@platforms//os:linux": ["logged_child_posix.cpp"],
        "@platforms//os:windows": ["logged_child_windows.cpp"],
    }),
    hdrs = ["logged_child.hpp"],
    visibility = ["//visibility:public"],
    deps = select({
        "@platforms//os:windows": [":windows_command_line"],
        "//conditions:default": [],
    }),
)
```

- POSIX:
  - Open the log with `open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)`. Build `posix_spawn_file_actions` that `adddup2` the fd onto 1 and 2. Spawn with `posix_spawnp` when `exe_path` contains no `/`, else `posix_spawn`; argv `{exe_path, args...}`, `environ`.
  - Close the parent's fd after the spawn. On a failed open or spawn, return `nullopt`; a log already created stays (empty).
  - `poll()` uses `waitpid(pid, &status, WNOHANG)`. On the first sighting of the exit it stores the code: `WEXITSTATUS`, or 128 + `WTERMSIG` (`runAndWait`'s rule). An `ECHILD` answer counts as exited with an unknown code (`exitCode()` stays `nullopt`).
- Windows:
  - Open the log with `CreateFileW(widen(path), GENERIC_WRITE, FILE_SHARE_READ, sa_inheritable, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)`.
  - Use `STARTUPINFOEXW` with `STARTF_USESTDHANDLES` (stdout and stderr = the log, stdin = `GetStdHandle(STD_INPUT_HANDLE)` or null) and a `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` holding only the log handle, so no other inheritable handle leaks. Pass `bInheritHandles = TRUE`, flags `EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW`.
  - `lpApplicationName = nullptr` when `exe_path` has neither `\` nor `/`, so CreateProcess searches `PATH` and appends `.exe`; else `widen(exe_path)`. The command line comes from `windowsCommandLine(exe_path, args)`.
  - Close the parent's log handle and the thread handle after the spawn. `poll()` uses `WaitForSingleObject(h, 0)`, then `GetExitCodeProcess`.
  - A file-local `widen` (copy of `process_windows.cpp`'s; `:process` does not export it).
- No new first-party edge: `:logged_child` depends only on `:windows_command_line` (Windows), as `:process` does. `scripts/dependency_rules.txt` lists edges between modules, and this edge stays inside `platform`.
- No threads; the caller polls. Not thread-safe; one owner.

### Public API sketch (`src/unbound/platform/logged_child.hpp`)

```cpp
namespace unbound::platform {

/// \brief A child process started by spawnLogged: its stdout and stderr go to a file, it is
///   polled, and its exit code is kept once it has exited.
/// \detail Move-only; a moved-from object reports running() false, exitCode() nullopt, and kill()
///   on it does nothing. Destroying a running child neither stops nor waits for it (as
///   TrackedChild). Not thread-safe: one owner polls it.
class LoggedChild {
   public:
    LoggedChild(LoggedChild&& other) noexcept;
    LoggedChild& operator=(LoggedChild&& other) noexcept;
    LoggedChild(LoggedChild const&) = delete;
    LoggedChild& operator=(LoggedChild const&) = delete;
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
///   looked up in PATH (POSIX posix_spawnp; Windows CreateProcessW with no application name,
///   which also tries ".exe"). Otherwise it is used as given. The child gets no console window
///   of its own (Windows CREATE_NO_WINDOW) and inherits no handle of this process but the log
///   file. The parent keeps no handle on the log, so the caller may read it at any time, during
///   the run included.
/// \return The child, or nullopt when the log could not be opened or the program could not be
///   started (missing, not executable, not in PATH). The log file may then exist, empty.
[[nodiscard]] std::optional<LoggedChild> spawnLogged(std::string const& exe_path,
                                                     std::vector<std::string> const& args,
                                                     std::string const& log_path);

}  // namespace unbound::platform
```

### Blast radius

- New target `//src/unbound/platform:logged_child`: 0 dependents (only its test). `process.hpp` is not touched.
- Files: `logged_child.hpp`, `logged_child_posix.cpp`, `logged_child_windows.cpp` (new), `src/unbound/platform/BUILD.bazel` (changed), plus the tester's `logged_child_test.cc`. One module, about 30 to 50 coder turns.

### Derived data

None.

## Acceptance criteria

1. `src/unbound/platform/logged_child.hpp` declares exactly the sketch's API with its Doxygen; `process.hpp`, `process_posix.cpp` and `process_windows.cpp` are unchanged in the diff.
2. `//src/unbound/platform:logged_child` exists as in Design; `bazel build //src/unbound/platform:logged_child` passes on Linux.
3. `logged_child_posix.cpp` uses `posix_spawn_file_actions_adddup2` onto fds 1 and 2, and `posix_spawnp` exactly when `exe_path` has no `/`.
4. `logged_child_windows.cpp` uses `STARTF_USESTDHANDLES`, a `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` with only the log handle, `CREATE_NO_WINDOW`, and a null application name exactly when `exe_path` has neither `/` nor `\`.
5. The tester's `//src/unbound/platform:logged_child_test` (Linux-only, like `process_test`) passes.
6. `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

Target `//src/unbound/platform:logged_child_test`, `cc_test`, `target_compatible_with = ["@platforms//os:linux"]`, deps `:logged_child` and gtest. Log paths go under `::testing::TempDir()`. Poll `running()` with a bounded loop (5 ms sleeps, give up after 10 s) rather than a fixed sleep.

- `spawnLogged`:
  - stdout and stderr both land: `/bin/sh -c 'echo out; echo err 1>&2'`; after exit the log holds the lines `out` and `err`.
  - truncation: a log file pre-filled with text is replaced. After a child that prints nothing (`/bin/true`), the log is empty.
  - PATH lookup: `spawnLogged("sh", {"-c", "exit 0"}, log)` starts (bare name). `spawnLogged("unbound-no-such-binary-xyz", {}, log)` is `nullopt`. An absolute missing path is `nullopt`.
  - log not openable (a path in a directory that does not exist): `nullopt`, and no child is started.
  - the log is readable during the run: `/bin/sh -c 'echo early; sleep 30'`. Once `early` is in the file (bounded poll), the child still `running()`; then `kill()`.
- `running()` / `exitCode()`:
  - `exitCode()` is `nullopt` while running;
  - exit codes 0, 1 and 255 (`sh -c 'exit N'`) are reported exactly;
  - after `running()` first returns false, later calls return false and `exitCode()` stays the same.
- `kill()`: on a long child, afterwards `running()` is false and `exitCode()` is 128 + 9. On an exited child it changes nothing (the code stays as before).
- Move: the moved-from object has `running()` false and `exitCode()` nullopt, and `kill()` on it does nothing; the moved-to one tracks the child to its exit code.
- Smoke: `spawnLogged("sh", {"-c", "echo baking; exit 3"}, log)`, poll to exit: `exitCode() == 3`, and the log's last line is `baking`. This is the bake's use.
- Not to test: Windows (no Windows test runner; the Windows file compiles on the Windows build PC), timing, pid values.

## Playtest steps

None. Every behaviour is in the test contract; the Windows half is covered by piece 2's held steps, which bake in a shipped Windows folder.

## Sequencing

1. `logged_child.hpp` with the API, `logged_child_posix.cpp`, and the BUILD target with the Windows source listed. `logged_child_windows.cpp` comes in the same commit, because the `select()` names it.
2. Nothing else. The tester adds `logged_child_test.cc` and its `cc_test` block.

Runs in parallel with any plan that does not edit `src/unbound/platform/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (128 + signal and SIGKILL 9 from `runAndWait`'s rule; Windows TerminateProcess code 1 from `TrackedChild::kill`).
- [x] "Current state" is cited from `process.hpp`, `process_posix.cpp`, `process_windows.cpp`, `platform/BUILD.bazel`, `process_test.cc` and `app/launch.cpp` on the branch. The relied-on OS calls are POSIX `posix_spawn_file_actions_adddup2`/`posix_spawnp` and Win32 `STARTUPINFOEXW`/`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`/`CREATE_NO_WINDOW`, plus CreateProcess's PATH search with a null application name (documented Win32 behaviour, not checkable on Linux).
- [x] No geometric premise; derived data none.
- [x] No playtest step; no issue or step IDs used.
- [x] No new module edge; no include cycle.
- [x] Blast radius: a new leaf, 0 dependents.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
