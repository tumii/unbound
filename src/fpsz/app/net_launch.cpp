#include "src/fpsz/app/net_launch.hpp"

#include <spawn.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace fpsz::app {

NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port) {
    NetConfig config;
    config.port = default_port;
    for (int i = 1; i < argc; ++i) {
        std::string const arg = argv[i];
        if (arg == "--host") {
            config.mode = NetMode::k_host;
        } else if (arg == "--connect") {
            config.mode = NetMode::k_client;
            if (i + 1 < argc) config.host_address = argv[++i];
        } else if (arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "--serve") {
            config.mode = NetMode::k_serve;
        } else if (arg == "--configure") {
            config.configure_first = true;
        } else if (arg == "--config-dir") {
            if (i + 1 < argc) config.config_dir = argv[++i];
        } else if (arg == "--config-set") {
            if (i + 1 < argc) config.config_set = argv[++i];
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

std::string launchGameProcess(std::string const& self_path, fpsz::StartAction const& action) {
    std::vector<std::string> args{self_path};
    switch (action.mode) {
        case fpsz::StartAction::Mode::k_local:
            break;  // no flags = local single-player
        case fpsz::StartAction::Mode::k_host:
            args.push_back("--host");
            break;
        case fpsz::StartAction::Mode::k_serve:
            args.push_back("--serve");
            break;
        case fpsz::StartAction::Mode::k_connect: {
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
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    // SIGCHLD is ignored in main() so finished children are auto-reaped (no
    // zombies) -- the launcher never waits on them.
    if (::posix_spawn(&pid, self_path.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
        return "launch failed";
    }
    std::string label = "launched";
    for (std::size_t i = 1; i < args.size(); ++i) label += " " + args[i];
    return label + " (pid " + std::to_string(pid) + ")";
}

}  // namespace fpsz::app
