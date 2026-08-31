#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Process-level OS services: who am I, spawn a copy of me, open a browser.
namespace unbound::platform {

/// Absolute path of the running executable, or empty when the OS will not say
/// (the caller falls back to argv[0]).
[[nodiscard]] std::string executablePath();

/// Runs `exe_path` with `args` as argv[1..] as an INDEPENDENT, detached child:
/// it outlives this process and nothing ever waits on it. Returns the child's
/// process id, or nullopt if it could not be started.
[[nodiscard]] std::optional<std::uint64_t> spawnSelf(std::string const& exe_path,
                                                     std::vector<std::string> const& args);

/// Opens `url` in the user's default browser. Best-effort and fire-and-forget
/// -- no browser is not a failure the caller can act on.
void openUrl(std::string const& url);

}  // namespace unbound::platform
