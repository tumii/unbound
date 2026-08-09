#include "src/unbound/platform/paths.hpp"

#include <filesystem>

#include "src/unbound/platform/process.hpp"

// Where a packaged install keeps its data tree; set at build time
// (-DUNBOUND_INSTALL_PREFIX="...") for a distro-style layout, unused when empty.
#ifndef UNBOUND_INSTALL_PREFIX
#define UNBOUND_INSTALL_PREFIX ""
#endif

namespace unbound::platform {

std::string executableDir() {
    std::string const exe = executablePath();
    if (exe.empty()) return {};
    return std::filesystem::path(exe).parent_path().string();
}

std::vector<std::string> runtimeSearchRoots() {
    constexpr std::string_view k_install_prefix = UNBOUND_INSTALL_PREFIX;
    std::vector<std::string> roots;
    if (std::string dir = executableDir(); !dir.empty()) roots.push_back(std::move(dir));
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
