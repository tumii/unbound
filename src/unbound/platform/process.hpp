#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Process-level OS services: who am I, spawn a copy of me, open a browser.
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

/// Opens `url` in the user's default browser. Best-effort and fire-and-forget
/// -- no browser is not a failure the caller can act on.
void openUrl(std::string const& url);

}  // namespace unbound::platform
