/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/paths.hpp"

#include <cstdlib>
#include <filesystem>

#include "src/unbound/platform/process.hpp"

// Where a packaged install keeps its data tree; set at build time
// (-DUNBOUND_INSTALL_PREFIX="...") for a distro-style layout, unused when empty.
#ifndef UNBOUND_INSTALL_PREFIX
#define UNBOUND_INSTALL_PREFIX ""
#endif

namespace unbound::platform {

namespace {

/// \brief The bazel-baked runfiles tree of the running binary, or empty when
/// it cannot be determined.
/// \detail Bazel sets $RUNFILES_DIR to the `<binary>.runfiles` directory when
/// it launches a binary or test itself; when unset (a directly-invoked
/// executable, e.g. via the `./play` symlink), the runfiles tree still sits
/// beside the binary at `<exe path>.runfiles`. Either way the repo's own
/// files live one level down, under the bzlmod main-repository name `_main`.
std::string runfilesRoot() {
    if (char const* const env = std::getenv("RUNFILES_DIR"); env != nullptr && env[0] != '\0') {
        return (std::filesystem::path(env) / "_main").string();
    }
    std::string const exe = executablePath();
    if (exe.empty()) return {};
    return exe + ".runfiles/_main";
}

}  // namespace

std::string executableDir() {
    std::string const exe = executablePath();
    if (exe.empty()) return {};
    return std::filesystem::path(exe).parent_path().string();
}

std::vector<std::string> runtimeSearchRoots() {
    constexpr std::string_view k_install_prefix = UNBOUND_INSTALL_PREFIX;
    std::vector<std::string> roots;
    if (std::string dir = executableDir(); !dir.empty()) roots.push_back(std::move(dir));
    if (std::string runfiles = runfilesRoot(); !runfiles.empty())
        roots.push_back(std::move(runfiles));
    roots.emplace_back(".");
    if (!k_install_prefix.empty()) roots.emplace_back(k_install_prefix);
    return roots;
}

std::string resolveUnder(std::vector<std::string> const& roots, std::string_view relative_path) {
    std::filesystem::path const relative(relative_path);
    if (relative.is_absolute()) return std::string(relative_path);
    for (std::string const& root : roots) {
        std::filesystem::path const candidate = std::filesystem::path(root) / relative;
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec)) return candidate.string();
    }
    return std::string(relative_path);
}

std::string resolveRuntimePath(std::string_view relative_path) {
    return resolveUnder(runtimeSearchRoots(), relative_path);
}

}  // namespace unbound::platform
