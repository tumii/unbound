#pragma once

#include <string>
#include <vector>

namespace unbound {

/// \brief Sorted, unique stems of every regular `*.fpsmap` file directly in `dir`; empty when the
///   directory does not exist or cannot be read.
/// \detail Not pure (reads the filesystem). A subdirectory whose own name happens to end in
///   `.fpsmap` is not a regular file and is skipped. Callers discover once at session startup and
///   keep the returned vector -- never per-command I/O.
[[nodiscard]] std::vector<std::string> discoverMapNames(std::string const& dir);

}  // namespace unbound
