/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/ui/voice_menu.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"

// tools/scene_replay argv: the scene grammar of tools/scene_viewer plus the bridge's own options
// and the refusals of everything a server replay of a catalogue map cannot carry.

namespace unbound::tools {

/// \brief One `--route-agent <i>=<file>`: scene agent `agent` follows the route in `file`.
struct SceneRouteAgentArg {
    int agent = 0;
    std::string file;
    friend bool operator==(SceneRouteAgentArg const&, SceneRouteAgentArg const&) = default;
};

/// \brief One `--stats <i>=<kills>:<deaths>:<damage>[:<banked>]` or
///   `--stats <i>=<kills>:<deaths>:<damage>:<taken>:<top_mm_s>[:<banked>]`.
struct SceneStatsArg {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;       ///< the 4th of 5 or 6 fields; 0 with 3 or 4 fields
    std::int64_t top_speed_mm_s = 0;     ///< the 5th of 5 or 6 fields, <= INT32_MAX; 0 with 3 or 4
    std::optional<std::int64_t> banked;  ///< the last field with 4 or 6 fields
    friend bool operator==(SceneStatsArg const&, SceneStatsArg const&) = default;
};

/// \brief One `--voice <i>=<path>@<ms>`: agent `agent` says `call` (the leaf at `path`) on the
///   scene tick at_ms / 10.
struct SceneVoiceArg {
    int agent = 0;
    std::string path;  ///< canonical keys, root first, e.g. "VR4"
    VoiceCall call;    ///< the leaf's call, resolved at parse time
    std::int64_t at_ms = 0;
    friend bool operator==(SceneVoiceArg const&, SceneVoiceArg const&) = default;
};

/// \brief One `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<kmh>@<ms>`: before scene tick ms / 10,
///   agent `agent`'s body moves to (x, y, z) mm (feet), moving at `kmh` along (yaw, pitch) and
///   looking that way.
struct ScenePlaceArg {
    int agent = 0;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    double yaw_deg = 0.0;    ///< finite
    double pitch_deg = 0.0;  ///< in [-89, 89]
    int kmh = 0;             ///< in [0, 400]
    std::int64_t at_ms = 0;  ///< a positive multiple of k_scene_tick_ms
    friend bool operator==(ScenePlaceArg const&, ScenePlaceArg const&) = default;
};

/// \brief The bridge's own options, beside the scene grammar.
struct SceneReplayOptions {
    /// `--mode roam|ffa|tdm|ctf`, or a preset's kind (`rabbit`: ffa, `ftdm`: tdm); default ctf.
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
    /// `--mode <preset>`: the k_mode_presets name; nullopt for a plain mode.
    std::optional<std::string> preset;
    /// `--role <i>=<word>` by agent index.
    std::map<int, PlayerRole> roles;
    /// `--speed <i>=<km/h>` by agent index.
    std::map<int, int> speeds_kmh;
    /// `--stats <i>=...` by agent index.
    std::map<int, SceneStatsArg> stats;
    /// `--merc-flag <i>`: the agent that starts with the MERC flag.
    std::optional<int> merc_flag_agent;
    /// `--voice`, repeatable, in argv order.
    std::vector<SceneVoiceArg> voices;
    /// `--place`, repeatable, in argv order.
    std::vector<ScenePlaceArg> places;
};

/// \brief rulesFor(options.mode), with withModePreset(*findModePreset(*options.preset)) applied
///   when options.preset is set. Pure.
/// \pre options.preset, when set, names an entry of k_mode_presets.
[[nodiscard]] ModeRules optionRules(SceneReplayOptions const& options);

/// \brief The mode's name in messages: *options.preset when set, else modeName(options.mode).
///   Pure.
[[nodiscard]] std::string modeLabel(SceneReplayOptions const& options);

/// \brief The call agent `agent`'s menu says at `path`, or nullopt.
/// \detail Availability: role = options.roles[agent] (k_flex without an entry) when
///   modeHasRoles(options.mode), else nullopt; no vote, no ready. `path` must start with 'V';
///   stepping each later character from the page so far (stepVoiceMenu) must give a
///   VoiceMenuDescend for every character but the last and a VoiceMenuSay for the last, whose
///   call is returned. Anything else (empty, "V" alone, a miss, an action leaf such as "VW", a
///   leaf before the end such as "VBSX") is nullopt. Pure.
[[nodiscard]] std::optional<VoiceCall> sceneVoiceCall(SceneReplayOptions const& options, int agent,
                                                      std::string_view path);

/// \brief A parsed scene_replay invocation.
struct SceneReplayArgs {
    SceneReplayOptions options;
    SceneScript script;  ///< `script.out_dir` is the replay file path (`--out`)
};

/// \brief Parses scene_replay's argv tail (program name stripped): `--mode <v>`, `--viewer <v>`,
///   `--team-score <t>=<n>`, `--clock-left <s>`, `--route-agent <i>=<file>`, `--role <i>=<word>`,
///   `--speed <i>=<km/h>`, `--stats <i>=<k>:<d>:<dmg>[:<taken>:<top>][:<b>]`, `--merc-flag <i>` and
///   `--voice <i>=<path>@<ms>` and `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<km/h>@<ms>` are taken
///   out
///   wherever they stand (a repeated one: the last wins; for `--team-score` the last per team;
///   for `--role`, `--speed` and `--stats` the last per agent; every `--route-agent`, `--voice` and
///   `--place` is kept, in argv order), the rest goes to
///   `parseSceneArgs`, then the bridge's checks run.
/// \detail Returns the first error, in this order:
///   1. `--mode`, `--viewer`, `--team-score`, `--clock-left`, `--route-agent`, `--role`,
///      `--speed`, `--stats`, `--merc-flag`, `--voice` or `--place` as the last argument:
///      `"<flag> needs a value"` (e.g. `"--mode needs a value"`).
///   2. Any `parseSceneArgs` error, unchanged (so `"--out is required"` as there).
///   3. A mode other than `roam`, `ffa`, `tdm`, `ctf` (exact `modeName` spelling) or a preset
///      name of k_mode_presets (`rabbit`, `ftdm`): `"unsupported --mode '<v>'"`. A preset sets
///      `options.mode` to its kind and `options.preset` to its name. From here on `<mode>` in a
///      message is `modeLabel(options)`.
///   4. `script.map_name` empty, `"flat"` or ending in `.map.ubd`: `"--map must be a catalogue
///      map stem"`. The replay player loads the map by its stem.
///   5. The first of these that the script sets, in this order, gives `"scene_replay does not
///      take <name>"`. The checks and names: `flags` (`--flags`), `flag_dropped`
///      (`--flag-dropped`), `flag_ahead_mm` (`--flag-ahead`), `zone_owner` (`--zone-owner`),
///      `box_ahead_mm` (`--box`), `pole` (`--pole`), non-empty `structures` (`--structure`),
///      non-empty `rubber_patches` (`--rubber-patch`), `deployables` (`--deployables`), `match`
///      (`--match`), `verify_determinism` (`--verify-determinism`). These stage things that are
///      not on the catalogue map or not under the server's rules.
///   6. `script.out_dir` not ending in k_replay_file_suffix: `"--out must end in " +
///   k_replay_file_suffix`
///      (reads "--out must end in .replay.ubd").
///   7. The lowest index i whose agent team t exceeds `optionRules(options).team_count` n:
///      `"agent <i>: team <t> is beyond <mode>'s <n> teams"`. The scene's ego defaults to team
///      1, so ffa and roam scenes need `--ego-team 0`.
///   8. A `--viewer` value that is not a decimal integer in [0, agents.size()): `"invalid
///      --viewer '<v>'"`.
///   Steps 9 to 11 read `rules = optionRules(options)` (whose team count, scoring, score limit
///   and live clock equal `sceneReplayRules(options)`'s) and `n = rules.team_count`.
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
///   14. Each `--role <v>` in argv order: not a decimal integer, `=`, then one of `flex`,
///      `capper`, `offense`, `defense`, `on_flag`: `"invalid --role '<v>'"`; the index outside
///      [0, agents.size()): `"--role: no agent <i>"`; `!modeHasRoles(options.mode)`: `"--role:
///      <mode> has no roles"`; the agent's team outside 1..team_count: `"agent <i>: a role needs
///      a numbered team"`.
///   15. Each `--speed <v>` in argv order: not `<int>=<int>` with the speed in 0..400: `"invalid
///      --speed '<v>'"`; the index outside [0, agents.size()): `"--speed: no agent <i>"`; the
///      index a route agent: `"agent <i> follows a route and takes no --speed"`.
///   16. Each `--stats <v>` in argv order: not `<int>=` followed by 3 to 6 colon-separated
///      decimal integers, each >= 0, the 5th (top speed, mm/s) of 5 or 6 at most 2147483647:
///      `"invalid --stats '<v>'"`. 3 or 4 fields are kills, deaths, damage dealt[, banked]; 5 or 6
///      are kills, deaths, damage dealt, damage taken, top speed[, banked]. The index outside
///      [0, agents.size()): `"--stats: no agent <i>"`; in a teamless k_kills mode
///      (`team_count == 0`, scoring `k_kills`; ffa, rabbit) with 3 or 5 fields: `"--stats:
///      <mode> needs a banked score"`; with 4 or 6 in any other mode: `"--stats: <mode> has no
///      banked score"`; the banked value outside 0..score_limit - 1: `"--stats <v> is outside
///      0..<hi> for <mode>"`.
///   17. The (last) `--merc-flag <v>`: not a decimal integer in [0, agents.size()): `"invalid
///      --merc-flag '<v>'"`; `!flagScoringOn(optionRules(options))`: `"--merc-flag: <mode> has
///      no MERC flag"`; the agent also has `flag_team != 0`: `"agent <i>: carries a team flag
///      already"`; the agent a route agent: `"agent <i> follows a route and cannot start with a
///      flag"`.
///   18. Each `--voice <v>` in argv order: `<v>` not `<int>=<path>@<int>` with a non-empty path
///      (the path ends at the last `@`): `"invalid --voice '<v>'"`; the index outside
///      [0, agents.size()): `"--voice: no agent <i>"`; the time negative, not a multiple of
///      k_scene_tick_ms or above `lastSceneTick(script) * k_scene_tick_ms`: `"--voice: time <ms>
///      is not a scene tick"`; `sceneVoiceCall` nullopt: `"--voice: '<path>' is not a line agent
///      <i> can say in <mode>"`.
///   19. Each `--place <v>` in argv order: `<v>` not `<int>=` then six comma-separated values
///      and `@<int>` (x, y, z decimal integers in mm; yaw and pitch finite decimal numbers,
///      std::from_chars over the whole part; km/h a decimal integer), or the pitch outside
///      [-89, 89], or the km/h outside 0..400: `"invalid --place '<v>'"`; the index outside
///      [0, agents.size()): `"--place: no agent <i>"`; the index a route agent: `"agent <i>
///      follows a route and takes no --place"`; the time not positive, not a multiple of
///      k_scene_tick_ms or above `lastSceneTick(script) * k_scene_tick_ms`: `"--place: time <ms>
///      is not a scene tick"`; an earlier `--place` with the same agent and time: `"--place: agent
///      <i> is placed twice at <ms> ms"`.
///   `--agent armor=`/`energy=` and `--armor`/`--energy`/`--ego-flag` parse in parseSceneArgs.
///   Every other scene flag (cameras, render options, `--at`, `--trace`, `--until`) parses as in
///   parseSceneArgs. Only `--trace` and `--until` change the run; the rest are ignored. Pure.
/// \pre None.
/// \todo ISSUE 26-12-19-07 scene_replay: --merc-flag on a map without a MERC stand fails in the
/// run, not the parser
[[nodiscard]] std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::tools
