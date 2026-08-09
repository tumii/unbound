#include <spawn.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>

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

void openUrl(std::string const& url) {
    (void)std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
}

}  // namespace unbound::platform
