#pragma once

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

/// \brief The bridge's own options, beside the scene grammar.
struct SceneReplayOptions {
    /// `--mode roam|ffa|tdm|ctf`; default ctf.
    ModeKind mode = ModeKind::k_ctf;
    /// `--viewer <i>`: the agent the file follows (its k_viewer records); nullopt = none (the
    ///   player starts on a free camera).
    std::optional<int> viewer;
};

/// \brief A parsed scene_replay invocation.
struct SceneReplayArgs {
    SceneReplayOptions options;
    SceneScript script;  ///< `script.out_dir` is the replay file path (`--out`)
};

/// \brief Parses scene_replay's argv tail (program name stripped): `--mode <v>` and
///   `--viewer <v>` are taken out wherever they stand (a repeated one: the last wins), the rest
///   goes to `parseSceneArgs`, then the bridge's checks run.
/// \detail Returns the first error, in this order:
///   1. `--mode` or `--viewer` as the last argument: `"--mode needs a value"` /
///      `"--viewer needs a value"`.
///   2. Any `parseSceneArgs` error, unchanged (so `"--out is required"` as there).
///   3. A mode other than `roam`, `ffa`, `tdm`, `ctf` (exact `modeName` spelling): `"unsupported
///      --mode '<v>'"`.
///   4. `script.map_name` empty, `"flat"` or ending in `.ubdmap`: `"--map must be a catalogue
///      map stem"`. The replay player loads the map by its stem.
///   5. The first of these that the script sets, in this order, gives `"scene_replay does not
///      take <name>"`. The checks and names: `flags` (`--flags`), `flag_dropped`
///      (`--flag-dropped`), `flag_ahead_mm` (`--flag-ahead`), any agent's `flag_team != 0`
///      (`--agent flag=`), `box_ahead_mm` (`--box`), `pole` (`--pole`), non-empty `structures`
///      (`--structure`), non-empty `rubber_patches` (`--rubber-patch`), `deployables`
///      (`--deployables`), `match` (`--match`), `verify_determinism` (`--verify-determinism`).
///      These stage things that are not on the catalogue map or not under the server's rules.
///   6. `script.out_dir` not ending in `.ubreplay`: `"--out must end in .ubreplay"`.
///   7. The lowest index i whose agent team t exceeds `rulesFor(mode).team_count` n:
///      `"agent <i>: team <t> is beyond <mode>'s <n> teams"`. The scene's ego defaults to team
///      1, so ffa and roam scenes need `--ego-team 0`.
///   8. A `--viewer` value that is not a decimal integer in [0, agents.size()): `"invalid
///      --viewer '<v>'"`.
///   Every other scene flag (cameras, render options, `--at`, `--trace`, `--until`) parses as in
///   parseSceneArgs. Only `--trace` and `--until` change the run; the rest are ignored. Pure.
/// \pre None.
[[nodiscard]] std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::tools
