#include "tools/scene_replay/scene_replay_args.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound::tools {

namespace {

/// \brief The mode a scene may run under named `text` (`modeName` spelling of roam, ffa, tdm or
///   ctf); nullopt for any other text.
[[nodiscard]] std::optional<ModeKind> sceneMode(std::string_view text) {
    for (ModeKind const kind :
         {ModeKind::k_roam, ModeKind::k_ffa, ModeKind::k_tdm, ModeKind::k_ctf}) {
        if (modeName(kind) == text) return kind;
    }
    return std::nullopt;
}

/// \brief The option name of the first staging option `script` sets (step 5 of
///   parseSceneReplayArgs' refusal list), or nullopt when it sets none.
[[nodiscard]] std::optional<std::string_view> firstStagingOption(SceneScript const& script) {
    bool carries_flag = false;
    for (SceneAgentSpec const& agent : script.agents) {
        carries_flag = carries_flag || agent.flag_team != 0;
    }
    std::array<std::pair<bool, std::string_view>, 11> const checks{{
        {script.flags, "--flags"},
        {script.flag_dropped, "--flag-dropped"},
        {script.flag_ahead_mm.has_value(), "--flag-ahead"},
        {carries_flag, "--agent flag="},
        {script.box_ahead_mm.has_value(), "--box"},
        {script.pole.has_value(), "--pole"},
        {!script.structures.empty(), "--structure"},
        {!script.rubber_patches.empty(), "--rubber-patch"},
        {script.deployables, "--deployables"},
        {script.match, "--match"},
        {script.verify_determinism, "--verify-determinism"},
    }};
    for (auto const& [set, name] : checks) {
        if (set) return name;
    }
    return std::nullopt;
}

}  // namespace

std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args) {
    std::optional<std::string_view> mode_text;
    std::optional<std::string_view> viewer_text;
    std::vector<std::string_view> scene_args;
    scene_args.reserve(args.size());
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const arg = args[i];
        if (arg == "--mode" || arg == "--viewer") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            (arg == "--mode" ? mode_text : viewer_text) = args[i + 1];
            ++i;
            continue;
        }
        scene_args.push_back(arg);
    }

    std::variant<SceneScript, std::string> parsed = parseSceneArgs(scene_args);
    if (std::string* error = std::get_if<std::string>(&parsed)) return std::move(*error);

    SceneReplayArgs out;
    out.script = std::move(std::get<SceneScript>(parsed));
    SceneScript const& script = out.script;

    if (mode_text) {
        std::optional<ModeKind> const mode = sceneMode(*mode_text);
        if (!mode) return "unsupported --mode '" + std::string(*mode_text) + "'";
        out.options.mode = *mode;
    }
    if (script.map_name.empty() || script.map_name == "flat" ||
        script.map_name.ends_with(".ubdmap")) {
        return std::string("--map must be a catalogue map stem");
    }
    if (std::optional<std::string_view> const option = firstStagingOption(script)) {
        return "scene_replay does not take " + std::string(*option);
    }
    if (!script.out_dir.ends_with(".ubreplay")) return std::string("--out must end in .ubreplay");

    int const team_count = rulesFor(out.options.mode).team_count;
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        int const team = script.agents[i].team;
        if (team > team_count) {
            return "agent " + std::to_string(i) + ": team " + std::to_string(team) + " is beyond " +
                   std::string(modeName(out.options.mode)) + "'s " + std::to_string(team_count) +
                   " teams";
        }
    }

    if (viewer_text) {
        int viewer = -1;
        char const* const first = viewer_text->data();
        char const* const last = first + viewer_text->size();
        auto const [end, ec] = std::from_chars(first, last, viewer);
        if (ec != std::errc{} || end != last || viewer < 0 ||
            static_cast<std::size_t>(viewer) >= script.agents.size()) {
            return "invalid --viewer '" + std::string(*viewer_text) + "'";
        }
        out.options.viewer = viewer;
    }
    return out;
}

}  // namespace unbound::tools
