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

/// \brief Runs the model shot child and maps its outcome; see the header.
ModelRenderResult renderModelShot(std::string const& self_path, std::string const& config_dir,
                                  ModelShotSpec const& spec, std::string const& out_png,
                                  std::chrono::milliseconds timeout) {
    constexpr int k_exit_bad_spec = 2;
    constexpr int k_exit_no_gpu = 3;
    std::error_code ec;
    std::filesystem::path const parent = std::filesystem::path(out_png).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);

    std::vector<std::string> args{"--config-dir", config_dir, "--model-shot"};
    std::vector<std::string> const shot_args = modelShotArgs(spec);
    args.insert(args.end(), shot_args.begin(), shot_args.end());
    args.push_back("--out");
    args.push_back(out_png);

    auto const started = std::chrono::steady_clock::now();
    std::optional<int> const code = platform::runAndWait(self_path, args, timeout);
    if (!code.has_value()) {
        bool const timed_out = std::chrono::steady_clock::now() - started >= timeout;
        return {false, {}, timed_out ? "model shot timed out" : "launch failed"};
    }
    switch (*code) {
        case 0:
            return {true, out_png, {}};
        case k_exit_bad_spec:
            return {false, {}, "invalid model shot"};
        case k_exit_no_gpu:
            return {false, {}, "no GPU: the model viewer needs a display"};
        default:
            return {false, {}, "model shot failed (exit " + std::to_string(*code) + ")"};
    }
}

/// \brief The model viewer's PNG path; see the header.
std::string modelViewPngPath() { return platform::resolveRuntimePath("generated/model_view.png"); }

}  // namespace unbound::app
