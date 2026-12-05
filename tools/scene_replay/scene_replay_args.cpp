/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_args.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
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
    std::array<std::pair<bool, std::string_view>, 10> const checks{{
        {script.flags, "--flags"},
        {script.flag_dropped, "--flag-dropped"},
        {script.flag_ahead_mm.has_value(), "--flag-ahead"},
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

/// \brief `text` as a decimal std::int64_t (an optional leading `-`, nothing else around it);
///   nullopt otherwise.
[[nodiscard]] std::optional<std::int64_t> decimal(std::string_view text) {
    std::int64_t value = 0;
    char const* const first = text.data();
    char const* const last = first + text.size();
    auto const [end, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || end != last || text.empty()) return std::nullopt;
    return value;
}

}  // namespace

std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args) {
    std::optional<std::string_view> mode_text;
    std::optional<std::string_view> viewer_text;
    std::optional<std::string_view> clock_text;
    std::vector<std::string_view> score_texts;
    std::vector<std::string_view> route_texts;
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
        if (arg == "--route-agent") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            route_texts.push_back(args[i + 1]);
            ++i;
            continue;
        }
        if (arg == "--team-score" || arg == "--clock-left") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            if (arg == "--team-score") {
                score_texts.push_back(args[i + 1]);
            } else {
                clock_text = args[i + 1];
            }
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

    // ISSUE 26-11-30-03 scene_replay: argument checks and the run read different rules, unguarded
    ModeRules const rules = rulesFor(out.options.mode);
    std::string const mode_name(modeName(out.options.mode));
    for (std::string_view const text : score_texts) {
        std::size_t const eq = text.find('=');
        std::optional<std::int64_t> const team =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(0, eq));
        std::optional<std::int64_t> const value =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(eq + 1));
        if (!team || !value) return "invalid --team-score '" + std::string(text) + "'";
        if (*team < 1 || *team > team_count) {
            return "--team-score: team " + std::to_string(*team) + " is beyond " + mode_name +
                   "'s " + std::to_string(team_count) + " teams";
        }
        bool const lives = rules.scoring == ScoringKind::k_lives;
        std::int64_t const lo = lives ? 1 : 0;
        std::int64_t const hi = lives ? static_cast<std::int64_t>(rules.score_limit)
                                      : static_cast<std::int64_t>(rules.score_limit) - 1;
        if (*value < lo || *value > hi) {
            return "--team-score " + std::to_string(*team) + "=" + std::to_string(*value) +
                   " is outside " + std::to_string(lo) + ".." + std::to_string(hi) + " for " +
                   mode_name;
        }
        out.options.team_scores[static_cast<std::size_t>(*team)] = *value;
    }

    if (clock_text) {
        std::optional<std::int64_t> const clock = decimal(*clock_text);
        if (!clock) return "invalid --clock-left '" + std::string(*clock_text) + "'";
        if (rules.time_limit_s == 0) return "--clock-left: " + mode_name + " has no live clock";
        if (*clock < 1 || *clock > static_cast<std::int64_t>(rules.time_limit_s)) {
            return "--clock-left " + std::to_string(*clock) + " is outside 1.." +
                   std::to_string(rules.time_limit_s) + " for " + mode_name;
        }
        out.options.clock_left_s = *clock;
    }

    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        int const flag_team = script.agents[i].flag_team;
        if (flag_team == 0) continue;
        std::string const agent = "agent " + std::to_string(i) + ": ";
        if (flag_team > team_count) {
            return agent + "flag team " + std::to_string(flag_team) + " is beyond " + mode_name +
                   "'s " + std::to_string(team_count) + " teams";
        }
        if (flag_team == script.agents[i].team) return agent + "cannot carry its own team's flag";
        for (std::size_t j = 0; j < i; ++j) {
            if (script.agents[j].flag_team == flag_team) {
                return agent + "team " + std::to_string(flag_team) +
                       "'s flag is already carried by agent " + std::to_string(j);
            }
        }
    }

    std::vector<bool> follows(script.agents.size(), false);
    for (std::string_view const text : route_texts) {
        std::size_t const eq = text.find('=');
        std::optional<std::int64_t> const index =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(0, eq));
        if (!index || eq + 1 >= text.size()) {
            return "invalid --route-agent '" + std::string(text) + "'";
        }
        if (*index < 0 || static_cast<std::uint64_t>(*index) >= script.agents.size()) {
            return "--route-agent: no agent " + std::to_string(*index);
        }
        std::size_t const agent = static_cast<std::size_t>(*index);
        if (follows[agent]) {
            return "--route-agent: agent " + std::to_string(agent) + " already follows a route";
        }
        follows[agent] = true;
        out.options.route_agents.push_back(
            SceneRouteAgentArg{static_cast<int>(agent), std::string(text.substr(eq + 1))});
    }
    for (SceneAction const& action : script.actions) {
        if (action.agent >= 0 && static_cast<std::size_t>(action.agent) < follows.size() &&
            follows[static_cast<std::size_t>(action.agent)]) {
            return "agent " + std::to_string(action.agent) +
                   " follows a route and takes no --do actions";
        }
    }
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        if (follows[i] && script.agents[i].flag_team != 0) {
            return "agent " + std::to_string(i) + " follows a route and cannot start with a flag";
        }
    }
    return out;
}

}  // namespace unbound::tools
