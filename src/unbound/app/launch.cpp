#include "src/unbound/app/launch.hpp"

#include <filesystem>
#include <optional>
#include <vector>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/process.hpp"

namespace unbound::app {

std::string launchGameProcess(std::string const& self_path, unbound::StartAction const& action) {
    std::vector<std::string> args;
    switch (action.mode) {
        case unbound::StartAction::Mode::k_local:
            args.push_back("--play");
            break;
        case unbound::StartAction::Mode::k_host:
            args.push_back("--host");
            break;
        case unbound::StartAction::Mode::k_serve:
            args.push_back("--serve");
            break;
        case unbound::StartAction::Mode::k_tutorial:
            args.push_back("--tutorial");
            break;
        case unbound::StartAction::Mode::k_replay: {
            std::error_code ec;
            std::filesystem::path dir = platform::resolveRuntimePath("replays");
            std::filesystem::path const absolute = std::filesystem::absolute(dir, ec);
            if (!ec) dir = absolute;
            args.push_back("--replay");
            args.push_back((dir / action.replay_file).string());
            break;
        }
        case unbound::StartAction::Mode::k_connect: {
            std::string const& address = action.address;
            std::size_t const colon = address.rfind(':');
            args.push_back("--connect");
            args.push_back(colon == std::string::npos ? address : address.substr(0, colon));
            if (colon != std::string::npos) {
                args.push_back("--port");
                args.push_back(address.substr(colon + 1));
            }
            break;
        }
    }

    std::optional<std::uint64_t> const pid = platform::spawnSelf(self_path, args);
    if (!pid.has_value()) return "launch failed";
    if (action.mode == unbound::StartAction::Mode::k_replay) {
        return "watching " + action.replay_file;
    }
    std::string label = "launched";
    for (std::string const& arg : args) label += " " + arg;
    return label + " (pid " + std::to_string(*pid) + ")";
}

}  // namespace unbound::app
