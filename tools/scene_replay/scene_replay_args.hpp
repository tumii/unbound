/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"

// tools/scene_replay argv: the scene grammar of tools/scene_viewer plus the bridge's own options
// and the refusals of everything a server replay of a catalogue map cannot carry.

namespace unbound::tools {

/// \brief One `--route-agent <i>=<file>`: scene agent `agent` follows the route in `file`.
struct SceneRouteAgentArg {
    int agent = 0;
    std::string file;
    friend bool operator==(SceneRouteAgentArg const&, SceneRouteAgentArg const&) = default;
};

/// \brief The bridge's own options, beside the scene grammar.
struct SceneReplayOptions {
    /// `--mode roam|ffa|tdm|ctf`; default ctf.
    ModeKind mode = ModeKind::k_ctf;
    /// `--viewer <i>`: the agent the file follows (its k_viewer records); nullopt = none (the
    ///   player starts on a free camera).
    std::optional<int> viewer;
    /// `--team-score <t>=<n>`: index = team, nullopt = the mode's starting score.
    std::array<std::optional<std::int64_t>, k_max_teams + 1> team_scores{};
    /// `--clock-left <s>`: seconds left on the live clock at recording time 0; 0 = not staged.
    std::int64_t clock_left_s = 0;
    /// `--route-agent <i>=<file>`, repeatable, in argv order.
    std::vector<SceneRouteAgentArg> route_agents;
};

/// \brief A parsed scene_replay invocation.
struct SceneReplayArgs {
    SceneReplayOptions options;
    SceneScript script;  ///< `script.out_dir` is the replay file path (`--out`)
};

/// \brief Parses scene_replay's argv tail (program name stripped): `--mode <v>`, `--viewer <v>`,
///   `--team-score <t>=<n>`, `--clock-left <s>` and `--route-agent <i>=<file>` are taken out
///   wherever they stand (a repeated one: the last wins; for `--team-score` the last per team;
///   every `--route-agent` is kept, in argv order), the rest goes to
///   `parseSceneArgs`, then the bridge's checks run.
/// \detail Returns the first error, in this order:
///   1. `--mode`, `--viewer`, `--team-score`, `--clock-left` or `--route-agent` as the last
///      argument:
///      `"<flag> needs a value"` (e.g. `"--mode needs a value"`).
///   2. Any `parseSceneArgs` error, unchanged (so `"--out is required"` as there).
///   3. A mode other than `roam`, `ffa`, `tdm`, `ctf` (exact `modeName` spelling): `"unsupported
///      --mode '<v>'"`.
///   4. `script.map_name` empty, `"flat"` or ending in `.map.ubd`: `"--map must be a catalogue
///      map stem"`. The replay player loads the map by its stem.
///   5. The first of these that the script sets, in this order, gives `"scene_replay does not
///      take <name>"`. The checks and names: `flags` (`--flags`), `flag_dropped`
///      (`--flag-dropped`), `flag_ahead_mm` (`--flag-ahead`), `box_ahead_mm` (`--box`), `pole`
///      (`--pole`), non-empty `structures`
///      (`--structure`), non-empty `rubber_patches` (`--rubber-patch`), `deployables`
///      (`--deployables`), `match` (`--match`), `verify_determinism` (`--verify-determinism`).
///      These stage things that are not on the catalogue map or not under the server's rules.
///   6. `script.out_dir` not ending in k_replay_file_suffix: `"--out must end in " +
///   k_replay_file_suffix`
///      (reads "--out must end in .replay.ubd").
///   7. The lowest index i whose agent team t exceeds `rulesFor(mode).team_count` n:
///      `"agent <i>: team <t> is beyond <mode>'s <n> teams"`. The scene's ego defaults to team
///      1, so ffa and roam scenes need `--ego-team 0`.
///   8. A `--viewer` value that is not a decimal integer in [0, agents.size()): `"invalid
///      --viewer '<v>'"`.
///   Steps 9 to 11 read `rules = rulesFor(mode)` (whose team count, scoring, score limit and
///   live clock equal `sceneReplayRules(mode)`'s) and `n = rules.team_count`.
///   9. Each `--team-score <v>` in argv order: not two decimal integers around one `=`:
///      `"invalid --team-score '<v>'"`; team t outside 1..n: `"--team-score: team <t> is beyond
///      <mode>'s <n> teams"`; the value outside 1..score_limit for ScoringKind::k_lives, or
///      outside 0..score_limit - 1 for any other scoring: `"--team-score <t>=<v> is outside
///      <lo>..<hi> for <mode>"`.
///   10. The (last) `--clock-left <v>`: not a decimal integer: `"invalid --clock-left '<v>'"`;
///      `time_limit_s == 0`: `"--clock-left: <mode> has no live clock"`; outside
///      1..time_limit_s: `"--clock-left <s> is outside 1..<limit> for <mode>"`.
///   11. For each agent i with `flag_team = t != 0`, in index order: `t > n`: `"agent <i>: flag
///      team <t> is beyond <mode>'s <n> teams"`; t equal to the agent's own team: `"agent <i>:
///      cannot carry its own team's flag"`; a lower index j already carrying t: `"agent <i>: team
///      <t>'s flag is already carried by agent <j>"`. So ffa and roam refuse every team score and
///      carry, and roam refuses the clock.
///   12. Each `--route-agent <v>` in argv order: `<v>` not a decimal integer, `=`, then a
///      non-empty path: `"invalid --route-agent '<v>'"`; the index i outside [0, agents.size()):
///      `"--route-agent: no agent <i>"`; i named by an earlier `--route-agent`: `"--route-agent:
///      agent <i> already follows a route"`. The file is not read here.
///   13. The first `--do` action (in `script.actions` order) whose agent is a route agent:
///      `"agent <i> follows a route and takes no --do actions"`. Then the lowest-index route
///      agent with `flag_team != 0`: `"agent <i> follows a route and cannot start with a flag"`.
///   `--agent armor=`/`energy=` and `--armor`/`--energy`/`--ego-flag` parse in parseSceneArgs.
///   Every other scene flag (cameras, render options, `--at`, `--trace`, `--until`) parses as in
///   parseSceneArgs. Only `--trace` and `--until` change the run; the rest are ignored. Pure.
/// \pre None.
[[nodiscard]] std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::tools
