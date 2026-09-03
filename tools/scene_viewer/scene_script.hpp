#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"

// A scripted scene for tools/scene_viewer: what to render (map, suit,
// loadout, camera, window size) and what to do to one agent, and when
// (scripted commands, screenshot times). Pure data plus pure parsing --
// nothing here touches SDL, the sim's stepWorld, or the filesystem, so it is
// unit-testable without a GPU. scene_viewer.cpp is the only consumer that
// turns this into pixels.
namespace unbound::tools {

// The fixed camera choices scene_viewer supports. `k_front/k_side/k_back/
// k_top` orbit the agent at a script-fixed yaw/pitch and the CLI's
// `--distance` (ignoring any scripted `look` actions); `k_first`/`k_third`
// are the game's own mouselook cameras, driven by the scripted `look`
// actions instead.
enum class SceneCamera { k_front, k_side, k_back, k_top, k_first, k_third };

// One scripted command and when it starts. `duration_ms` is the held
// interval for the `_hold`/`jet`/`ski`/`move` kinds (an instantaneous kind --
// `k_fire`/`k_throw`/`k_jump` -- ignores it: see `inputForTick`). `slot` is
// only meaningful for `k_switch` (an `InventorySlot` value, 0..4);
// `move_dir` only for `k_move` (`'f'`/`'b'`/`'l'`/`'r'`); `yaw_deg`/
// `pitch_deg` only for `k_look`.
struct SceneAction {
    enum class Kind {
        k_fire,
        k_fire_hold,
        k_switch,
        k_throw,
        k_throw_hold,
        k_jet,
        k_jump,
        k_ski,
        k_move,
        k_look
    };
    Kind kind = Kind::k_fire;
    std::int64_t at_ms = 0;
    std::int64_t duration_ms = 0;
    int slot = 0;
    char move_dir = 'f';
    double yaw_deg = 0.0;
    double pitch_deg = 0.0;
};

// A fully parsed scene_viewer invocation: the scene to build (map/suit/
// loadout/camera/window) and the script to run it through (screenshot times
// + scripted actions).
struct SceneScript {
    // Screenshot times (render-loop ms since tick 0), ascending, deduplicated
    // by `parseSceneArgs`.
    std::vector<std::int64_t> shots_ms;
    std::vector<SceneAction> actions;

    std::string out_dir;
    // Empty => the flat test-fixture plane (`testing::flatSlabWithShaft`);
    // otherwise a map name resolved the same way the game resolves
    // `config.map_path` (`maps/<name>.fpsmap` via `resolveRuntimePath`).
    std::string map_name;
    SuitType suit = SuitType::k_light;
    // 0 => `defaultLoadout(suit)`; 1..9 => the matching saved config loadout
    // (`app::loadoutFromConfig`).
    int loadout_index = 0;
    SceneCamera camera = SceneCamera::k_front;
    double distance_mm = 4000.0;
    int width = 1280;
    int height = 720;
};

// Parses `args` (the argv tail, program name already stripped) per the CLI
// grammar in PLAN-weapon-models.md's Phase A design section. On success,
// returns a `SceneScript` with `shots_ms` sorted ascending and deduplicated.
// On failure, returns a one-line message naming the offending flag or token
// (e.g. `"--out is required"`, `"unknown --camera 'sideways'"`, `"switch:
// slot 9 is out of range (0..4)"`). Every field not given by `args` keeps
// `SceneScript`'s own default. Pure (no filesystem access -- `--out`'s value
// is stored as-is, never created or checked here).
[[nodiscard]] std::variant<SceneScript, std::string> parseSceneArgs(
    std::vector<std::string_view> const& args);

// The `PlayerInputState` for tick `tick` (a 100 Hz tick index, tick 0 at
// `t=0`) under `script`: every action whose covered tick range
// (`[at_ms/10, at_ms/10 + duration_ms/10 - 1]` for a held kind, or the single
// tick `at_ms/10` for an instantaneous one) includes `tick` contributes its
// edge/level; `k_switch`/`k_look` are levels that persist from their tick
// onward (the action with the greatest `at_ms <= tick*10` among actions of
// that kind wins -- "latest wins"), independent of `actions`' order in the
// script. `timestamp` is set from `tick`.
// \detail `aim_target` is left at its default (the origin) -- this function
//   has no world state to derive a base point from, so scene_viewer.cpp
//   overwrites it every tick from the ego's live position and the returned
//   view_yaw/view_pitch before calling `stepWorld`. Pure.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, std::int64_t tick);

}  // namespace unbound::tools
