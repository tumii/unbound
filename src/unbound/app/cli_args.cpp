#include "src/unbound/app/cli_args.hpp"

#include <cstdio>
#include <cstdlib>

namespace unbound::app {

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
        } else if (arg == "--tutorial") {
            config.tutorial = true;
        } else if (arg == "--config-dir") {
            if (i + 1 < argc) config.config_dir = argv[++i];
        } else if (arg == "--config") {
            if (i + 1 < argc) config.config_name = argv[++i];
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

}  // namespace unbound::app
