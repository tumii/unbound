/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/cli_args.hpp"

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <system_error>

namespace unbound::app {

namespace {

constexpr int k_profile_seconds_max = 86'400;

/// \brief `text` as a decimal integer in 1..k_profile_seconds_max, nullopt for anything else.
std::optional<int> parseProfileSeconds(std::string_view text) {
    int value = 0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size() || value < 1 ||
        value > k_profile_seconds_max) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port) {
    NetConfig config;
    config.port = default_port;
    for (int i = 1; i < argc; ++i) {
        std::string const arg = argv[i];
        if (arg == "--host") {
            config.mode = NetMode::k_host;
            config.explicit_mode = true;
        } else if (arg == "--connect") {
            config.mode = NetMode::k_client;
            if (i + 1 < argc) config.host_address = argv[++i];
            config.explicit_mode = true;
        } else if (arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "--serve") {
            config.mode = NetMode::k_serve;
            config.explicit_mode = true;
        } else if (arg == "--configure") {
            config.configure_first = true;
            config.explicit_mode = true;
        } else if (arg == "--map-editor") {
            config.map_editor = true;
            config.configure_first = true;
            config.explicit_mode = true;
        } else if (arg == "--tutorial") {
            config.tutorial = true;
            config.explicit_mode = true;
        } else if (arg == "--replay") {
            config.mode = NetMode::k_replay;
            if (i + 1 < argc) config.replay_path = argv[++i];
            config.explicit_mode = true;
        } else if (arg == "--camera-track") {
            config.camera_track_path = i + 1 < argc ? std::string(argv[++i]) : std::string();
        } else if (arg == "--ui-script") {
            config.ui_script_path = i + 1 < argc ? std::string(argv[++i]) : std::string();
        } else if (arg == "--ui-capture") {
            config.ui_capture_dir = i + 1 < argc ? std::string(argv[++i]) : std::string();
        } else if (arg == "--model-shot") {
            config.mode = NetMode::k_model_shot;
            config.explicit_mode = true;
            config.model_shot_args.assign(argv + i + 1, argv + argc);
            break;
        } else if (arg == "--model-view") {
            config.mode = NetMode::k_model_view;
            config.explicit_mode = true;
            config.model_view_args.assign(argv + i + 1, argv + argc);
            break;
        } else if (arg == "--play") {
            config.explicit_mode = true;
        } else if (arg == "--config-dir") {
            if (i + 1 < argc) config.config_dir = argv[++i];
        } else if (arg == "--config") {
            if (i + 1 < argc) config.config_name = argv[++i];
        } else if (arg == "--profile-out") {
            if (i + 1 < argc) {
                config.profile_out = argv[++i];
            } else {
                config.profile_out.clear();
                std::printf("[profile] --profile-out needs a directory\n");
            }
        } else if (arg == "--profile-seconds") {
            std::string_view const value =
                i + 1 < argc ? std::string_view(argv[++i]) : std::string_view();
            config.profile_seconds = parseProfileSeconds(value);
            if (!config.profile_seconds.has_value()) {
                std::printf("[profile] --profile-seconds needs a whole number in 1..%d\n",
                            k_profile_seconds_max);
            }
        } else if (arg == "--capture" || arg.starts_with("--capture-")) {
            config.capture_args.push_back(arg);
            if (i + 1 < argc) config.capture_args.emplace_back(argv[++i]);
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

NetConfig applyPortableDefaults(NetConfig parsed, bool portable_marker) {
    if (portable_marker && !parsed.explicit_mode) {
        parsed.configure_first = true;
    }
    return parsed;
}

NetConfig applyFirstStartGuard(NetConfig parsed, bool setup_needed) {
    if (setup_needed && !parsed.explicit_mode) {
        parsed.configure_first = true;
    }
    return parsed;
}

std::string commandLineText(std::string_view program, int argc, char** argv) {
    std::string text(program);
    for (int i = 1; i < argc; ++i) {
        text += ' ';
        text += argv[i];
    }
    return text;
}

}  // namespace unbound::app
