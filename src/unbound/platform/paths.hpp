/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <string_view>
#include <vector>

// Where the run tree's data lives. Maps and configs resolve against the
// EXECUTABLE first, so an installed or unzipped tree works from any working
// directory, with the working directory kept as a fallback so a repo-root run
// still finds the checked-in trees.
namespace unbound::platform {

/// The directory holding the running executable, or empty if unresolvable.
[[nodiscard]] std::string executableDir();

/// The roots resolveRuntimePath searches, in order: <exe dir>, the Bazel
/// runfiles tree ($RUNFILES_DIR/_main if set, else <exe path>.runfiles/_main),
/// ".", and the compiled-in install prefix (UNBOUND_INSTALL_PREFIX, empty by
/// default). The runfiles root comes before "." so a fresh `bazel build //...`
/// bake is never shadowed by a stale hand-copied maps/ in the working
/// directory. Empty roots are omitted.
[[nodiscard]] std::vector<std::string> runtimeSearchRoots();

/// First root under which `relative_path` exists, joined; `relative_path`
/// unchanged when no root has it -- so a caller that CREATES the path lands
/// in the working directory. An absolute `relative_path` is returned
/// unchanged.
[[nodiscard]] std::string resolveUnder(std::vector<std::string> const& roots,
                                       std::string_view relative_path);

/// resolveUnder(runtimeSearchRoots(), p): the run-tree lookup every asset and
/// config path goes through ("maps/x.map.ubd", "configs").
[[nodiscard]] std::string resolveRuntimePath(std::string_view relative_path);

}  // namespace unbound::platform
