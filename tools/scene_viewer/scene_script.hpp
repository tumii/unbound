/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/mesh_view.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

// A scripted scene for tools/scene_viewer: what to render (map, suit,
// loadout, camera, window size) and what to do to one agent, and when
// (scripted commands, screenshot times). Pure data plus pure parsing --
// nothing here touches SDL, the sim's stepWorld, or the filesystem, so it is
// unit-testable without a GPU. scene_viewer.cpp is the only consumer that
// turns this into pixels.
namespace unbound::tools {

/// \brief Milliseconds per sim tick: the one definition the scene tools share.
inline constexpr std::int64_t k_scene_tick_ms = k_physics_tick_ns / 1'000'000;

/// \brief Frames scene_viewer renders, untimed, before the timed `--bench-frames` frames.
inline constexpr int k_scene_bench_warmup_frames = 30;

/// \brief Longest `--name` / `--agent name=` in bytes: the value of the wire's
///   k_max_player_name_bytes (net/messages.hpp), which the viewer cannot include.
inline constexpr std::size_t k_scene_name_max_bytes = 32;

/// \brief `--match-banner <token>`: the one match event `--match` stages, as the ego sees it.
/// \detail Tokens are the enumerator names without `k_` (`round_start`, `round_won`,
///   `round_lost`, `round_draw`, `match_won`, `match_lost`, `up_next`, `eliminated`,
///   `opponent_down`, `overtime`, `go`); any other value is the parse error
///   `"unknown --match-banner '<v>'"`. The event of each token: `sceneMatchEvent`.
enum class SceneMatchBanner {
    k_round_start,
    k_round_won,
    k_round_lost,
    k_round_draw,
    k_match_won,
    k_match_lost,
    k_up_next,
    k_eliminated,
    k_opponent_down,
    k_overtime,
    k_go,
};

/// \brief Which renderer `--backend 2d|3d` boots. Any other value is the parse error
///   `"unknown --backend '<v>'"`. Default 3D.
enum class SceneBackend { k_3d, k_2d };

/// \brief Which hit marker `--hit-marker` stages over every shot.
/// \detail `k_confirmed`: the confirmed X in its normal colour. `k_blocked`: the confirmed X in the
///   blocked colour (the buckler's). `k_predicted`: the thin white predicted X alone. `k_both`:
///   the predicted X under the confirmed X in its normal colour, as a joined client sees a
///   prediction the host confirmed; the confirmed X covers the predicted one, so the shot looks
///   the same as `k_confirmed`.
enum class SceneHitMarker { k_confirmed, k_blocked, k_predicted, k_both };

/// \brief Which Player Debug tab `--debug-tab player|timing|controls` selects. Any other value is
///   the parse error `"unknown --debug-tab '<v>'"`. Needs `--debug-panel`, else
///   `"--debug-tab needs --debug-panel"`.
enum class SceneDebugTab { k_player, k_timing, k_controls };

/// \brief The structure kinds `--structure` stages.
enum class SceneStructureKind { k_box, k_wedge };

/// \brief `--death-prompt`'s value: `ready`, or hold left in ms.
struct SceneDeathPrompt {
    bool ready = false;
    std::int64_t hold_left_ms = 0;
};

/// \brief `--death-cam <elapsed_ms>,<hold_ms>`: the death cam `elapsed_ms` after a death whose
///   held body had `hold_ms` of hold at the death, so `hold_ms - elapsed_ms` remains.
struct SceneDeathCam {
    std::int64_t elapsed_ms = 0;
    std::int64_t hold_ms = 0;
};

/// \brief The most people `--scoreboard-spectators` stages.
inline constexpr std::int64_t k_scene_spectators_max = 128;

/// \brief `--scoreboard-spectators <n>[,open]`: `count` people watch, the group on the scoreboard
///   closed or `open`.
struct SceneSpectators {
    int count = 0;
    bool open = false;
};

/// \brief One `--structure <box|wedge>:<x>,<y>,<z>,<hx>,<hy>,<hz>[,<yaw_deg>]`: centre in world mm,
///   half extents in mm, yaw in degrees about the centre (default 0).
/// \detail Repeatable; flag order is kept. A wedge rises along its local +x. An unknown kind, a
///   wrong count, a non-finite number or a half extent <= 0 is the parse error
///   `"invalid --structure '<v>'"`.
struct SceneStructureSpec {
    SceneStructureKind kind = SceneStructureKind::k_box;
    Vec3d center_mm;
    Vec3d half_extents_mm;
    double yaw_deg = 0.0;
};

/// \brief The fixed camera choices scene_viewer supports.
/// \detail `k_front`/`k_side`/`k_back`/`k_top` are placed orbit poses (see
///   `sceneOrbitCameraPose`): they read scripted looks, so the camera stays on the same side of the
///   turning suit, follow `--distance` with no upper limit, and draw through `camera_override`;
///   `k_first`/`k_third` are the game's own mouselook cameras, driven by the scripted `look`
///   actions instead. `k_free` (`--camera free`) places the camera at `SceneScript::camera_at`
///   looking at `SceneScript::look_at`, both read in `SceneScript::camera_frame` (see
///   SceneCameraFrame); it follows the scripted `look`/`aim_at` actions of every agent like
///   `k_first`/`k_third`, and draws the ego's body. The model's own view vector is set with the
///   existing grammar: the ego's by `--do look:<yaw>,<pitch>@<ms>` (or `aim_at`), another agent's
///   by its `--agent` `yaw=`/`pitch=` keys plus its own `<i>:look:` actions.
/// \todo ISSUE 26-10-25-16 Scene viewer first-person shots at spawn show the flag stand and a body
/// column
enum class SceneCamera { k_front, k_side, k_back, k_top, k_first, k_third, k_free };

/// \brief How `--camera free`'s two points are read.
/// \detail `k_body`: (right, forward, up) mm in the frame of agent `SceneScript::camera_agent` at
///   the rendered tick (render::bodyFramePoint with its feet position and its current view yaw), so
///   the camera moves and turns with that agent; `k_world`: world mm, `camera_agent` ignored.
enum class SceneCameraFrame { k_body, k_world };

/// \brief An sRGB colour, each channel 0..255.
struct SceneColor {
    int r = 0;
    int g = 0;
    int b = 0;
};

/// \brief Parses "RRGGBB" or "#RRGGBB" (hex digits, either case) into a SceneColor.
/// \detail Returns nullopt for any other length, a non-hex character (including a space), an empty
///   string or a '#' without exactly six hex digits after it. Pure.
[[nodiscard]] std::optional<SceneColor> parseHexColor(std::string_view text);

/// \brief Which of the game's screens `--menu` puts on top of the scene.
/// \detail `k_config`: the settings menu (app/config_menu) over a dim backdrop; `k_loadout`: the
///   loadout screen (app/loadout_screen) over a dim backdrop; `k_map_select`: the game's join
///   screen -- bird's-eye camera (`AppMode::k_birds_eye_select_spawn`), spawn zones and the funnel
///   column at the `--funnel-stage` step; `k_connecting`: `AppMode::k_connecting` with the
///   "Connecting to ..." box. Menus receive no input: nothing is hovered or clicked.
enum class SceneMenu { k_none, k_config, k_loadout, k_map_select, k_connecting };

/// \brief Which step of the spawn funnel `--menu map-select` shows, with two teams.
/// \detail `k_team`: no team picked; `k_loadout`: team 1 picked; `k_spawn`: team 1 and a confirmed
///   loadout; `k_reopen`: as k_spawn with SELECT TEAM reopened.
enum class SceneFunnelStage { k_team, k_loadout, k_spawn, k_reopen };

/// \brief Where the scripted agent starts, vertically.
/// \detail `k_ground` places it standing on the highest surface over its column
///   (`spawnSurfaceHeight`, structures included), so ground-gated effects and near-ground shots are
///   live at `t = 0`; `k_air` keeps `makeSpawnState`'s own 10 m spawn height, falling from there.
enum class SceneSpawn { k_ground, k_air };

/// \brief Largest `aim_lead` lag, ms. Engineering choice.
inline constexpr std::int64_t k_scene_aim_lag_max_ms = 1000;

/// \brief One scripted command and when it starts.
/// \detail `duration_ms` is the held interval for the
/// `_hold`/`jet`/`ski`/`attach`/`laser`/`move`/`thrust_z` kinds (an instantaneous kind --
/// `k_fire`/`k_melee`/`k_throw`/`k_jump`/`k_dash`/`k_reload` -- ignores it: see `inputForTick`).
/// `slot` is only meaningful for `k_switch` (an `InventorySlot` value, 0..4); `move_dir` is the
/// travel direction for `k_move` (`'f'`/`'b'`/`'l'`/`'r'`) or the vertical thrust direction for
/// `k_thrust_z` (`'u'`/`'d'`); `yaw_deg`/`pitch_deg` only for `k_look`; `target_agent` only for
/// `k_aim_at`/`k_aim_lead`; `aim_lag_ms` only for `k_aim_lead`. `at_ms == 0` is a perfectly
/// ordinary start time, not a special case: tick 0 is stepped like every other tick (see
/// `inputForTick`), so a `fire@0`/`jump@0` action fires. `agent` is which scripted agent this
/// action drives -- 0 is the ego, the default when no `<i>:` `--do` prefix is given.
struct SceneAction {
    enum class Kind {
        k_fire,
        k_fire_hold,
        /// The melee key tapped on its start tick: `melee_pressed` and `melee_held` that tick
        /// only, like `k_fire`. Grammar `melee@<ms>`; any argument is rejected with
        /// "melee takes no arguments".
        k_melee,
        /// The melee key held for `duration_ms` from its start: `melee_held` on every tick in
        /// `[start, start + duration)`, `melee_pressed` on the start tick, like `k_fire_hold`.
        /// Grammar `melee_hold:<ms>@<ms>`; without a duration "melee_hold needs a duration".
        k_melee_hold,
        k_switch,
        k_throw,
        k_throw_hold,
        /// `jet:<ms>` burns energy but pushes nowhere alone; add `thrust_z:u:<ms>` to climb or
        /// `move:<dir>:<ms>` to thrust along the ground.
        k_jet,
        k_jump,
        k_ski,
        k_move,
        k_look,
        /// A dash impulse request this tick (`PlayerInputState::dash_pressed`) -- the real game
        /// derives this from a jet double-tap (`input/keymap.hpp`); the script sets it directly
        /// since it drives `PlayerInputState` without the key mapper. Instantaneous. A dash needs a
        /// held direction: `move:f:60@480,dash@500`, and a bare `dash@ms` does nothing, as in the
        /// game.
        k_dash,
        /// A manual-reload request this tick (`PlayerInputState::reload_pressed`). Instantaneous,
        /// like `k_fire`/`k_jump`.
        k_reload,
        /// Vertical thrust component (`PlayerInputState::thrust_z`), independent of `k_jet`'s own
        /// `jet_held` -- the real game's separate up/down keys (`input/keymap.hpp`'s `up`/`down`),
        /// combined here so a script can express "jet straight up/down" as `jet:<ms>` plus
        /// `thrust_z:u|d:<ms>` at the same `@ms`. Held.
        k_thrust_z,
        /// The acting agent's aim (`view_yaw`/`view_pitch`/`aim_target`) tracks `target_agent`'s
        /// capsule centre every tick this action is active -- level, latest-wins like `k_look`, and
        /// suppresses a `k_look` for the same agent/tick while active (see `sceneInputsForTick`,
        /// tools/scene_viewer/scene_runner.hpp). Not resolved by `inputForTick` itself (it has no
        /// world state); see `aimAtTargetForTick`.
        k_aim_at,
        /// The acting agent's `aim_target` is `aim_point` from `at_ms` on, level and latest-wins,
        /// while its view stays what `k_look` says. Not resolved by `inputForTick`; see
        /// `aimPointForTick`.
        k_aim_point,
        /// The acting agent aims where the round of the weapon it holds meets `target_agent`,
        ///   with `aim_lag_ms` of first-order lag; level, latest-wins among `k_aim_at`,
        ///   `k_aim_lead` and `k_aim_point` (see `aimLeadForTick`). Grammar
        ///   `aim_lead:<i>[:<lag_ms>]@<ms>`. The target is assumed to keep its velocity: against
        ///   a running or skiing target every ranged hand weapon leads well to 50 m, against a
        ///   jetting or falling one only bullets and short ranges do. With melee, the arm or an
        ///   empty slot held it faces the target like `k_aim_at`. Not resolved by `inputForTick`;
        ///   see `sceneInputsForTick` (scene_runner.hpp).
        k_aim_lead,
        /// The wrist laser (`PlayerControls::laser_held`), token `laser:<ms>`, the same form as
        /// `jet:<ms>`: held for `duration_ms`. The real game sets it from V; the sim copies it into
        /// `AgentLook::laser_on`, so the acting agent's left arm points and its beam is drawn. With
        /// a guided carrier current (`guidedCarrierCurrent`) the press instead toggles the guided
        /// latch (`AgentLook::guided`, `nextGuided`): a `laser:<ms>` tap switches guided on (the
        /// laser shows after the warm-up), a second tap back off.
        k_laser,
        /// The ski lock's attach key (`PlayerControls::attach_held`), token `attach:<ms>`, the same
        /// form as `ski:<ms>`: held for `duration_ms`.
        k_attach,
    };
    Kind kind = Kind::k_fire;
    std::int64_t at_ms = 0;
    std::int64_t duration_ms = 0;
    int slot = 0;
    char move_dir = 'f';
    double yaw_deg = 0.0;
    double pitch_deg = 0.0;
    /// Which `SceneScript::agents` index this action drives. 0 = the ego, the default.
    int agent = 0;
    /// `k_aim_at` and `k_aim_lead`: the `SceneScript::agents` index `agent` aims at.
    int target_agent = 0;
    /// `k_aim_lead` only: the lag in ms, 0..k_scene_aim_lag_max_ms.
    std::int64_t aim_lag_ms = 0;
    /// `k_aim_point` only: the point `agent` aims at, in world mm.
    Vec3d aim_point;
};

/// \brief The three `--box-style` colour overrides for the `--box` structure, one per
///   StructureStyle component; each `nullopt` means "keep the map's own default".
/// \detail Plain `{r, g, b, a}` in 0..1, not a world:: type -- scene_script.hpp stays free of a
///   `world` dependency; scene_viewer.cpp (which already links `world`) does the conversion onto
///   `StructurePrimitive::style`.
struct BoxStyleOverride {
    std::optional<std::array<float, 4>> fill_color;
    std::optional<std::array<float, 4>> grid_color;
    std::optional<std::array<float, 4>> outline_color;
};

/// \brief The `--pole` cylinder: its distance straight ahead of the spawn, its radius and its
///   height above the ground, all in mm.
struct PoleSpec {
    double distance_mm = 0.0;
    double radius_mm = 300.0;
    double height_mm = 8000.0;
};

/// \brief One scripted agent's initial state: suit/loadout/weapons/arm/grenade like the ego's own
///   top-level flags, plus placement, team, initial facing and an optional carried flag.
/// \detail `x_mm`/`y_mm` place the agent's spawn column; `z_mm` is `nullopt` for "on the surface"
///   (`scene_runner.hpp`'s `spawnOnSurface`, the same rule as `SceneSpawn::k_ground`) or an exact
///   world z when given. `team` is `0..4` (0 = MERC/FFA). `yaw_deg` is the agent's initial
///   `view_yaw`, `pitch_deg` its initial `view_pitch`. `flag_team` is `0` for "carries nothing",
///   else the team of a freshly seeded flag this agent starts carrying (`arm_item` becomes
///   `ArmItem::k_flag`; a release restores `armItemForWeapon` of the agent's own `arm_weapon`) --
///   `scene_runner.hpp`'s `buildSceneSetup` is what actually applies all of this to a
///   `PlayerState`/`WorldState`.
struct SceneAgentSpec {
    suit::SuitType suit = suit::SuitType::k_light;
    /// 0 => `defaultLoadout(suit)`; 1..9 => the matching saved config loadout.
    int loadout_index = 0;
    std::optional<std::array<weapon::WeaponType, k_inventory_slot_count>> weapons;
    /// `--agent arm=` and `--arm-item`: replaces the arm item of the base loadout (default or
    ///   saved row, before `weapons`). nullopt keeps that base loadout's own arm item.
    std::optional<ArmItem> arm_item;
    /// `--agent grenade=` and `--grenade`: behaviour and payload must each name an arm throwable's,
    ///   else `"--agent: unknown grenade '<v>'"` / `"unknown --grenade '<v>'"`. nullopt keeps the
    ///   loadout's own.
    std::optional<weapon::WeaponType> grenade;
    /// `--slot <0..5>` / `--agent slot=<0..5>`: the agent's starting slot. A value out of range is
    ///   `"invalid --slot '<v>'"` / `"--agent: invalid slot '<v>'"`. An EMPTY slot of the resolved
    ///   loadout keeps `defaultSpawnSlot`. nullopt: `defaultSpawnSlot`.
    std::optional<std::uint8_t> slot;
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::optional<double> z_mm;
    int team = 0;
    double yaw_deg = 0.0;
    /// `pitch=<deg>`: the starting view pitch in degrees (positive up), in [-89, 89] (else
    ///   `"invalid --agent pitch '<v>'"`). Default 0 (level).
    double pitch_deg = 0.0;
    /// 0 = carries no flag; otherwise the team of a flag this agent starts carrying. Set by
    ///   `--agent flag=<0..4>`, and for agents[0] by `--ego-flag <0..4>` (else `"invalid
    ///   --ego-flag '<v>'"`; the last occurrence wins).
    int flag_team = 0;
    /// `gender=<male|female>` (`genderFromName`; else `"--agent: unknown gender '<v>'"`), and for
    ///   `agents[0]` `--gender <male|female>` (else `"unknown --gender '<v>'"`; the last occurrence
    ///   wins): the body the agent is drawn with. Default `k_male` for every agent whatever its id
    ///   (the scene viewer sets `RenderAgent::gender` and `FrameScene::ego_gender` from it after
    ///   `buildFrameScene`, never through the roster's `botGender`).
    Gender gender = Gender::k_male;
    /// `body=<hex>` (parseHexColor; else `"invalid --agent body '<v>'"`): the agent's body colour.
    ///   Unset = the bot default tint for that role. For `agents[0]` (the ego) it is always set,
    ///   from `SceneScript::body_color`.
    std::optional<SceneColor> body_color;
    /// `effect=<hex>` (parseHexColor; else `"invalid --agent effect '<v>'"`): the agent's effect
    ///   colour. Unset = the bot default tint for that role. For `agents[0]` (the ego) it is always
    ///   set, from `SceneScript::effect_color`.
    std::optional<SceneColor> effect_color;
    /// `name=<text>`: the agent's display name, 1..k_scene_name_max_bytes bytes, else
    ///   `"--agent: invalid name '<v>'"`; kept as given, spaces included (a `,` ends the pair).
    ///   nullopt: `botDisplayName` of its suit. For `agents[0]` it is `SceneScript::name`.
    std::optional<std::string> name;
    /// `armor=<pct>` (and `--armor` for agents[0]): 1..100, the agent's starting armor as a
    ///   percent of its suit's full armor, else `"--agent: invalid armor '<v>'"` / `"invalid
    ///   --armor '<v>'"`. nullopt: full armor. buildSceneSetup applies it.
    std::optional<int> armor_pct;
    /// `energy=<pct>` (and `--energy` for agents[0]): 0..100, the starting energy as a percent of
    ///   the suit's full energy, else `"--agent: invalid energy '<v>'"` / `"invalid --energy
    ///   '<v>'"`. nullopt: full energy. buildSceneSetup applies it.
    std::optional<int> energy_pct;
    /// `shield=<pct>` (and `--shield` for agents[0]): 0..100, the agent's starting shield as a
    ///   percent of its spawned shield, else `"--agent: invalid shield '<v>'"` / `"invalid
    ///   --shield '<v>'"` (the last `--shield` wins). nullopt: full shield, no damage time.
    ///   buildSceneSetup applies it with the regen gate closed as after a hit at the setup's tick;
    ///   runSceneReplay closes it again at placement.
    std::optional<int> shield_pct;
    /// `hold=<ms>`: 1..10000, the agent starts inside a spawn hold of that length (its body is
    ///   held and drawn with the spawn shell until the hold runs out), else `"--agent: invalid
    ///   hold '<v>'"`; repeated: the last wins. nullopt: no hold, and always for `agents[0]` (the
    ///   ego has no such flag). buildSceneSetup applies it through makeSpawnState's spawn_hold
    ///   (spawnHoldFromDelay(ms / 1000)); scene_replay places it after the pre-roll, so the hold
    ///   runs from recording time 0.
    std::optional<int> hold_ms;
};

/// \brief A fully parsed scene_viewer invocation: the scene to build (map/suit/loadout/camera/
///   window) and the script to run it through (screenshot times + scripted actions).
struct SceneScript {
    /// Screenshot times (render-loop ms since tick 0), ascending, deduplicated by `parseSceneArgs`.
    /// `0` names the state after tick 0 -- the sim's first tick, stepped like every other -- not
    /// the untouched spawn pose (see `inputForTick`). A time `m` renders after its tick `m / 10`
    /// is stepped, with render time `world.tick + (m mod 10)` ms, the stepped world's own time
    /// (`sceneShotsInTick`).
    std::vector<std::int64_t> shots_ms;
    std::vector<SceneAction> actions;

    std::string out_dir;
    /// `--map`. Empty (no `--map`) => the viewers' stage (`viewerStageMap`); `"flat"` => the 400 m
    /// floor (`scene_map.hpp`); a name ending in `.map.ubd` => that file as-is;
    /// otherwise a map name resolved the same way the game resolves `config.map_path`
    /// (`maps/<name>.map.ubd` via `resolveRuntimePath`).
    std::string map_name;
    suit::SuitType suit = suit::SuitType::k_light;
    /// 0 => `defaultLoadout(suit)`; 1..9 => the matching saved config loadout
    /// (`loadoutFromConfig`).
    int loadout_index = 0;
    SceneCamera camera = SceneCamera::k_front;
    /// `--camera-at a,b,c`: the free camera's eye, three comma-separated finite doubles in mm, read
    ///   in `camera_frame`. Only valid with `--camera free` (`"--camera-at needs --camera free"`);
    ///   a malformed triple fails with `"invalid --camera-at '<v>'"`; `--camera free` without both
    ///   points fails with `"--camera free needs --camera-at and --look-at"`. Repeated: the last
    ///   wins.
    std::optional<Vec3d> camera_at;
    /// `--look-at a,b,c`: the free camera's target, same form and rules as `camera_at` (`"--look-at
    ///   needs --camera free"`, `"invalid --look-at '<v>'"`).
    std::optional<Vec3d> look_at;
    /// `--camera-frame body|world` (default body; any other value fails with `"unknown
    ///   --camera-frame '<v>'"`). Accepted with any camera; only `k_free` reads it.
    SceneCameraFrame camera_frame = SceneCameraFrame::k_body;
    /// `--camera-agent <i>`: the agent whose frame `k_body` reads, an index in [0, agents.size())
    ///   checked after every `--agent` is parsed; a non-integer or out-of-range value fails with
    ///   `"invalid --camera-agent '<v>'"`. Default 0 (the ego). Applies to the orbit cameras and to
    ///   `k_free`, whose `k_world` frame ignores it.
    int camera_agent = 0;
    /// `--body-color <hex>`: the ego's body colour (parseHexColor; else `"invalid --body-color
    ///   '<v>'"`), copied into `agents[0].body_color`. Default FFFFFF.
    SceneColor body_color{255, 255, 255};
    /// `--effect-color <hex>`: the ego's effect colour (parseHexColor; else `"invalid
    ///   --effect-color '<v>'"`), copied into `agents[0].effect_color`. Default 00FFFF.
    SceneColor effect_color{0, 255, 255};
    /// `--third-port <1|2|3>`: which third-person view port frames `--camera third`, placed from
    ///   `GameConfig{}`'s defaults for that port. Defaults to 1 (the game's default camera) when
    ///   `--camera third` is given without it. Only valid together with `--camera third`
    ///   (`"--third-port needs --camera third"`); any value other than 1, 2 or 3 fails with
    ///   `"--third-port must be 1, 2 or 3"`. Ignored by every other camera.
    int third_port = 1;
    /// `--distance`: how far the front/side/back/top cameras stand from the agent, see
    ///   `sceneOrbitCameraPose`; `--camera third` frames by its port rig instead and ignores it.
    double distance_mm = 4000.0;
    /// `--fov <deg>`: the perspective cameras' horizontal FOV in degrees, applied with no
    ///   transition (`FrameSceneInput::fov_target_deg`, `fov_transition_ms` 0), so a shot at 45
    ///   shows the zoomed view and the HUD minimap's narrower FOV wedge. Must be in (0, 180).
    double fov_deg = 90.0;
    /// `--agent-frac <f>`: the sub-tick blend every shot draws bodies at
    ///   (`FrameSceneInput::agent_frac`), a number in [0, 1]; anything else is a parse error
    ///   `"invalid --agent-frac '<v>'"`. 1 (the default) draws each body at its tick's end
    ///   position; 0 draws it at the tick's start (`prev_position`), where the game's first frame
    ///   after a fire draws it, so a moving shooter's newborn round leaves the drawn barrel.
    double agent_frac = 1.0;
    /// `--suit-model body|capsule|mesh`: how every suit draws (`FrameScene::suit_model`), the
    ///   `render::suitModelFromToken` words; any other value is a parse error (`"unknown
    ///   --suit-model '<v>'"`). Defaults to `k_mesh`, the game's default.
    render::SuitModel suit_model = render::SuitModel::k_mesh;
    /// `--mesh-quality high|ultra`: the level the renderer builds its suit meshes at
    ///   (`create3dRenderer`), the `render::meshQualityFromToken` words; any other value is a
    ///   parse error (`"unknown --mesh-quality '<v>'"`). Repeatable, the last one wins. Defaults
    ///   to `k_high`, the game's default.
    render::MeshQuality mesh_quality = render::MeshQuality::k_high;
    /// `--self-view no|med|high`: `FrameScene::self_view`, the
    ///   `render::selfViewFromToken` words; any other value is the parse error `"unknown
    ///   --self-view '<v>'"`; repeated: the last wins. Accepted with every camera; only
    ///   `--camera first` shows a difference. Defaults to `k_med`, the game's default.
    render::SelfView self_view = render::SelfView::k_med;
    /// `--mesh-armor on|off`: `FrameScene::mesh_armor`; any other value is the parse error
    ///   `"unknown --mesh-armor '<v>'"`; repeated: the last wins. Default on.
    bool mesh_armor = true;
    /// `--mesh-view shaded|wireframe|clay`: `FrameScene::mesh_view` (`meshViewFromToken`); any
    ///   other value is the parse error `"unknown --mesh-view '<v>'"`. Repeated: the last wins.
    ///   Default `k_shaded`. 3D only.
    render::MeshView mesh_view = render::MeshView::k_shaded;
    /// `--body-motion on|off`: `FrameScene::body_motion`; any other value is the parse error
    ///   `"unknown --body-motion '<v>'"`. Defaults to on, the game's default.
    bool body_motion = true;
    /// `--death-debris on|off`: `FrameScene::death_debris`; any other value is the parse error
    ///   `"unknown --death-debris '<v>'"`. Defaults to on, the game's default.
    bool death_debris = true;
    /// `--glow-percent N`: the 3D bloom strength copied into `FrameScene::glow_percent`, an integer
    ///   in [0, 200]; anything else (out of range, non-integer, empty) is a parse error `"invalid
    ///   --glow-percent '<v>'"`. Defaults to 100, the game's default.
    int glow_percent = 100;
    /// `--tilt-percent N`: the first-person tilt copied into
    ///   `FrameScene::first_person_tilt_percent`, an integer in [0, 100]; anything else (out of
    ///   range, non-integer, empty) is a parse error `"invalid --tilt-percent '<v>'"`. Defaults to
    ///   33, the game's default.
    int tilt_percent = 33;
    int width = 1280;
    int height = 720;
    SceneSpawn spawn = SceneSpawn::k_ground;
    /// `--debug-panel`: shows the ImGui "Player Debug" window (off by default -- a scripted
    /// screenshot has no interactive dev watching it).
    bool debug_panel = false;
    /// `--debug-overlay`: shows the 3D force widget and screen-space ground-normal line
    /// (`FrameScene::debug_overlay`, render/renderer_api.hpp), off by default -- the game itself
    /// starts with these hidden (`main.cpp`'s `debug3d_visible`, toggled by F3), so a scripted
    /// screenshot mirrors that starting state unless this flag asks for the overlay explicitly.
    bool debug_overlay = false;
    /// `--hud default|<file>`: empty = no HUD layout (only fps/ping-free bare frame, as before);
    /// "default" = the compiled-in default layout (`GameConfig{}`'s hud lines); otherwise a path
    /// to a `hud` domain config file (the `default.hud.cfg` format), stored as-is, read by
    /// scene_viewer.cpp, never here.
    std::string hud_source;
    /// `--voice-menu PATH`: draws the voice menu open at the page PATH ("V" root, "VG" Global,
    ///   "VR" the staged role's page) over the frame, in the `--hud` layout's voice_menu element
    ///   (the default element without `--hud`), with each row keyed by its default grid letter.
    ///   The check runs after all flags are parsed, so the order of `--voice-menu`, `--poll` and
    ///   `--voice-role` does not matter: a PATH that is not ui::voiceMenuOpen under
    ///   stagedVoiceAvailability of the script (the staged poll and role) is the parse error
    ///   "invalid --voice-menu '<PATH>'" (exit 2); "VR" needs `--voice-role` capper, offense,
    ///   defense or on_flag, "VR<to>" and "VR<to><from>" need capper. nullopt (absent flag): no
    ///   voice menu.
    std::optional<std::string> voice_menu;
    /// `--voice-role flex|capper|offense|defense|on_flag`: the staged speaker's role, the
    ///   ui::VoiceMenuAvailability::role the `--voice-menu` check and drawing use. Any other
    ///   value is the parse error "unknown --voice-role '<v>'" (exit 2). nullopt (absent flag):
    ///   no role, so no "VR" page. Without `--voice-menu` it has no effect.
    std::optional<PlayerRole> voice_role;
    /// `--poll vote|ready`: the staged poll state. `vote` is VotePoll{"map drop (ctf)", yes 2,
    ///   no 2, eligible 9, needed 5, own k_none, idle_remaining_ms 21000}; `ready` is two rows
    ///   (team 1: 3 humans, 1 ready; team 2: 2 humans, 2 ready), own_ready false, own_counts
    ///   true. scene_viewer.cpp draws ui::pollPanelView of it at age 0 (menu_reachable true, key
    ///   name "V", ready key name "W") in the `--hud` layout's voice_menu element; with
    ///   `--voice-menu` the menu takes that place instead and its rows follow
    ///   stagedVoiceAvailability of the script. Any other value is the parse error "unknown
    ///   --poll '<v>'" (exit 2). Absent flag: an empty state, no panel.
    PollState poll;
    /// `--voice-timer <side>:<name>:<what>:<seconds>[:<marks>]` (repeatable), side one of
    ///   `offense`, `defense`, `offense<t>` and `defense<t>` (t one digit 1..4): appends a
    ///   HudVoiceTimer{speaker 0, name, what} to that side's list (offense_timers,
    ///   defense_timers, team_offense_timers[t - 1], team_defense_timers[t - 1]), in flag order,
    ///   with `remaining_ns = seconds * 1e9` and alpha 1, or for seconds 0 `remaining_ns = 0` and
    ///   alpha 0.5 (a row half through its fade; add `bright` to draw it as the game does after the
    ///   zero). `seconds` is a decimal integer 0..45. `marks` is a
    ///   comma-separated list of distinct tokens: `bright` sets `bright`, `dim` sets `blink_off`,
    ///   `dead` sets `mark = k_dead`, `flag<t>` (t one digit 0..k_max_teams) sets `mark = k_flag`
    ///   and `flag_team = t`; without the field a row is not bright, not dim and has no mark. A
    ///   third row in one list, an unknown side (also t out of range), a missing field (fewer than
    ///   four `:`-separated fields), more than five fields, a bad number, an empty marks field, an
    ///   unknown or repeated token, more than one of `dead` and `flag<t>` (also two `flag<t>`) or t
    ///   out of range is the parse error "invalid --voice-timer '<v>'" (exit 2); `name` and `what`
    ///   may be empty but take no `:`. scene_viewer.cpp copies the lists into the HudState members
    ///   of the same names: offense_timers and defense_timers are drawn by the layout's
    ///   voice_timers elements whose `team` is 0, the team lists by those whose `team` is t.
    std::vector<HudVoiceTimer> offense_timers;
    /// The `--voice-timer defense:...` rows; see offense_timers.
    std::vector<HudVoiceTimer> defense_timers;
    /// The `--voice-timer offense<t>:...` rows (t 1..4), index t - 1; see offense_timers.
    std::array<std::vector<HudVoiceTimer>, 4> team_offense_timers;
    /// The `--voice-timer defense<t>:...` rows (t 1..4), index t - 1; see offense_timers.
    std::array<std::vector<HudVoiceTimer>, 4> team_defense_timers;
    /// `--menu config|loadout|map-select|connecting`: which screen (if any) draws on top of the
    /// scene this run. See `SceneMenu`.
    /// \todo ISSUE 26-09-15-12 Scene viewer: scoreboard, connect, advanced menu, death states
    SceneMenu menu = SceneMenu::k_none;
    /// `--menu-focus melee|weapon_1|weapon_2|weapon_3|weapon_4|arm`: with `--menu loadout`, the
    /// loadout screen's own `LoadoutScreen::focused_slot` -- which weapon card the right column
    /// highlights in a scripted screenshot (every card is drawn either way). `nullopt` (the
    /// default, absent flag) leaves it unset, matching `LoadoutScreen`'s own default (no card
    /// highlighted). No effect without `--menu loadout`.
    std::optional<InventorySlot> menu_focus;
    /// `--weapons a,b,...` (up to `k_inventory_slot_count` tokens): `weapon::name`s in
    /// `InventorySlot` order -- melee, then the four numbered weapon POSITIONS (`k_weapon_1..4`
    /// carry no size of their own; what a suit may carry is a per-suit capacity count), then the
    /// arm slot -- the rest `k_none`, replacing the loadout's weapons after `--loadout`;
    /// `parseSceneArgs` requires `validateLoadout` of that loadout with its arm set by
    /// `setArmChoices(arm_item.value_or(k_grenade), k_bouncy, k_explosive, weapons[k_arm])`.
    /// `nullopt` = the loadout's own weapons.
    std::optional<std::array<weapon::WeaponType, k_inventory_slot_count>> weapons;
    /// `--arm-item grenade|protector|marker|weapon|grapple`: replaces the loadout's `arm_item`
    /// after `--loadout`/`--weapons`; `resolveLoadout` then runs
    /// `sanitizeLoadout` so the result always satisfies `validateLoadout` regardless of what
    /// `--weapons` did or didn't set in the arm slot (e.g. `--arm-item weapon` with no
    /// railgun/pistol/... token in the sixth `--weapons` slot repairs to the railgun). `nullopt`
    /// (no `--arm-item`) keeps the base loadout's own arm item: `k_grenade` for the default
    /// loadout, the saved row's for `--loadout N`; an explicit `--arm-item grenade` replaces it.
    /// \todo ISSUE 26-09-07-16 Scene pictures: railgun back stack, protector arm, thruster
    std::optional<ArmItem> arm_item;
    /// `--grenade <chassis>:<payload>`: replaces the ego's arm throwable after
    /// `--loadout`/`--weapons`/`--arm-item`, copied into `agents[0].grenade`; see
    /// `SceneAgentSpec::grenade`. Parse input only: the loadout reads `agents[0]`. `nullopt` (the
    /// default) leaves the loadout's own throwable untouched.
    std::optional<weapon::WeaponType> grenade;
    /// `--deployables`: scene_viewer.cpp seeds a protector and a mine near the agent (off by
    /// default -- most scenes have no use for either).
    /// \todo ISSUE 26-09-07-17 Deployable scenes: camera range and cosmetic fixtures
    bool deployables = false;
    /// `--rubber-patch X,Y,Z` (mm, repeatable, three comma-separated finite doubles): the scene
    /// runner adds `RubberPatch{point, k_grenade_impact_rubber, first tick}` per point to the world
    /// at the scene's first tick, in flag order. A malformed triple fails with
    /// `"invalid --rubber-patch '<v>'"`. Empty by default.
    std::vector<Vec3d> rubber_patches;
    /// `--flags`: scene_viewer.cpp seeds a team-2 home flag on a stand 4m ahead of the spawn and
    /// makes the agent (forced to `ego_team`) carry a second team-2 flag (`arm_item = k_flag`; a
    /// release restores the arm item of its own `arm_weapon`) -- off by default. With `--map
    /// dangerous_crossing_t2` the map's own flag stands draw in addition.
    bool flags = false;
    /// \todo ISSUE 26-11-02-17 Faction colours look wrong in the scene viewer
    /// `--ego-team <0..4>`: the ego's team; 0 is teamless. Anything else: `"--ego-team must be
    /// 0..4"`. Default 1, set regardless of `--flags`, so a bodiless-team-border shot needs no
    /// flags of its own. With
    /// `--flags`, ego team 2 owns the scene's own team-2 flags, so `flagHighlights` marks its
    /// carried flag RETURN (rule (b): the viewer's own off-stand flag) and its home stand CAPTURE
    /// (rule (c): the viewer holds a flag, so its own team's home flag is marked too) -- the
    /// reverse of the ego-team-1 default, where those same two team-2 flags are "another team"'s
    /// and would-be CAPTURE markers are suppressed only because the ego itself is the holder
    /// (flagHighlights' own "not held by the viewer" clause).
    int ego_team = 1;
    /// `--match`: scene_viewer.cpp stages `sceneMatchView` (scene_fixtures.hpp: `match_mode`,
    /// `match_phase`, shootout lines from the scene's agents, the `match_banner` event) and derives
    /// its `MatchHudView` with `app::matchHudViewFrom`, the game's own derivation, for the `score`
    /// HUD element, the match strip, the banner and the Tab board's mode; with `--flags` a carried
    /// flag reads its carrier's scene name. Off by default (`HudState::match` stays null, so
    /// `score` draws nothing). In a scene with flags (the tick-0 world holds any), also fills
    /// `HudStateInput::announcements` with three scripted feed lines at alphas 1.0/0.6/0.2, seen
    /// by the ego's team, "flag" tinted as the enemy team's and the ego's scene name its own
    /// team-coloured segment: "the flag was taken by <ego>" (k_good), "the flag was returned"
    /// (k_bad, no name), "the flag was captured by <ego>" (k_good) -- the ego capturing the enemy
    /// team's flag; a scene without flags has no announcements. And `HudStateInput::event_log`
    /// with the lines `ui::eventLogFrom`
    /// derives, seen by the ego, from scripted events among the ego (agent 0) and the first two
    /// `--agent`s under their scene names and spawn teams; oldest first, newest last: the ego
    /// returning its own flag from 37 m, the ego catching the enemy flag after 41 m, the ego
    /// grabbing it at 143 km/h, the ego giving up (the suicide key), agent 1 cratered, a ram of
    /// agent 2 by agent 1, a Sword kill of the ego by agent 2, a midair Disc Launcher S kill of
    /// agent 1 by the ego over 84 m. A line naming an agent the scene lacks is left out (ego only:
    /// the first four lines), and the three flag lines (return, catch, grab) are left out in a
    /// scene without flags.
    bool match = false;
    /// `--match-mode <mode>`: the staged match's mode, a `modeName` (`modeKindFromName`); any
    ///   other value is `"unknown --match-mode '<v>'"`. Needs `--match`, else
    ///   `"--match-mode needs --match"`. Repeated: the last wins. Default k_tdm.
    ModeKind match_mode = ModeKind::k_tdm;
    /// `--match-phase warmup|live|intermission`; any other value is
    ///   `"unknown --match-phase '<v>'"`. Needs `--match`, else `"--match-phase needs --match"`.
    ///   Repeated: the last wins. Default k_live.
    MatchPhase match_phase = MatchPhase::k_live;
    /// `--match-banner <token>`: see SceneMatchBanner. Needs `--match`, else
    ///   `"--match-banner needs --match"`. Repeated: the last wins. nullopt: no event.
    std::optional<SceneMatchBanner> match_banner;
    /// `--name <text>`: the ego's display name, 1..k_scene_name_max_bytes bytes, else
    ///   `"invalid --name '<v>'"`; kept as given, spaces included. Copied into `agents[0].name`.
    ///   Repeated: the last wins.
    std::optional<std::string> name;
    /// `--flag-dropped`: with `--flags`, seeds a THIRD flag -- team 1, `k_dropped`, 6m ahead and
    /// 2.5m to the left of the spawn (mirroring the team-2 home flag's own ahead-right offset),
    /// `return_remaining_ns` = 42s -- so the `score` element's own team-1 column reads "dropped" /
    /// "back in 42 s" (with `--match`) and the 3D marker shows RETURN for a team-1 ego
    /// (`flagHighlights` rule (b): the viewer's own off-stand flag). No effect without `--flags`.
    bool flag_dropped = false;
    /// `--flag-ahead <mm>`: seeds one team-2 `k_home` flag (with `--zone-owner` zone 0's flag
    /// instead, see `zone_owner`) on a stand this many mm straight ahead
    /// of the ego's spawn (its default +x facing, view_yaw 0), the ego not carrying it -- an ego of
    /// another team reaches for it from `k_flag_reach_lead_mm` (horizontal) outside the grab
    /// radius and grabs it within the grab radius.
    /// Independent of `--flags`. `nullopt` (the default) seeds nothing.
    std::optional<double> flag_ahead_mm;
    /// `--zone-owner <0..4>`: stages the map's zone 0 as owned by this team (0 = nobody). The
    /// map-select screen's zones and, in every view, the outlines of structures marked for their
    /// base's team then draw by these owners (every other zone keeps its authored one), and the
    /// `--flag-ahead` flag becomes zone 0's flag: team 0, zone index 0, this owner.
    /// Any other value is the parse error `"invalid --zone-owner '<v>'"`. `nullopt` (absent flag):
    /// authored owners, and `--flag-ahead` seeds its team-2 flag. On a map without zones only the
    /// flag changes.
    std::optional<int> zone_owner;
    /// `--structure`: see SceneStructureSpec.
    std::vector<SceneStructureSpec> structures;
    /// `--box <mm>`: scene_viewer.cpp seeds one 2m-cube map structure directly ahead of the spawn
    /// (the agent's default +x facing, view_yaw 0, unless a scripted `look` action turns it), this
    /// many mm out, its base at the ego's spawn height (the ground on a flat map, the pillar top on
    /// the viewers' stage, where `--pole` starts too) -- an aim target for e.g. the grapple's own
    /// scenes. `nullopt` (the default) seeds nothing.
    std::optional<double> box_ahead_mm;
    /// `--box-yaw <deg>`: yaws the `--box` structure this many degrees about its own centre (no
    /// effect without `--box`) -- lets a scene put a non-axis-aligned box in front of the camera to
    /// check the structure-local grid follows the yawed box's own edges rather than world x/y.
    /// Defaults to 0 (axis-aligned).
    double box_yaw_deg = 0.0;
    /// `--box-style <fill>,<grid>,<outline>`: three comma-separated colour tokens applied to the
    /// `--box` structure (no effect without `--box`), each independently either empty (the box
    /// keeps the loaded map's own `structure_style` for that component) or `#RRGGBB`/`#RRGGBBAA`
    /// (straight RGBA in 0..1; alpha defaults to 1.0 when the 6-digit form is given).
    /// Default-constructed (flag absent) has all three `nullopt`, i.e. the box is styled exactly
    /// like every other unstyled structure on the map.
    BoxStyleOverride box_style;
    /// `--pole <distance_mm>[,<radius_mm>,<height_mm>]`: scene_viewer.cpp seeds one `k_frustum`
    ///   cylinder (both radii `radius_mm`, default 300; from the ground to `height_mm`, default
    ///   8000) centred `distance_mm` straight ahead of the spawn, as `--box` does -- a pole for the
    ///   grapple rope to wrap. Every value must be positive; one value or all three. Malformed:
    ///   the parse fails with `"invalid --pole '<value>'"` (scene_viewer exits 2). `nullopt` (the
    ///   default) seeds nothing.
    std::optional<PoleSpec> pole;
    /// `agents[0]` is the ego, always filled by `parseSceneArgs` from `suit`/`loadout_index`/
    /// `weapons`/`arm_item`/`ego_team` above plus `--spawn-xy`; each `--agent` occurrence appends
    /// one more, in argv order, at indices `1..N`. Every `SceneAction::agent` names an index into
    /// this vector.
    std::vector<SceneAgentSpec> agents;
    /// `--trace <path>|-`: `""` (the default) writes no trace; `"-"` writes it to stdout; anything
    /// else is a filesystem path (parent directories created by the writer, never here). See
    /// `scene_runner.hpp`'s `appendTrace` for the format.
    std::string trace_path;
    /// `--digest <path>|-`: `""` (the default) writes no digest; `"-"` writes it to stdout;
    ///   anything else is a filesystem path (parent directories created by the writer, never
    ///   here). `--digest -` with `--trace -` is `"--digest - and --trace - both write stdout"`.
    ///   scene_trace writes it (format: scene_digest.hpp); scene_viewer refuses it with exit 2
    ///   (`scene_viewer: --digest needs scene_trace`).
    std::string digest_path;
    /// `--until <ms>`: the last simulated tick's time when no `--at` is given. See
    /// `scene_runner.hpp`'s `lastSceneTick` for how it combines with `shots_ms`/ `actions`.
    std::int64_t until_ms = 0;
    /// `--verify-determinism`: run the scene twice from scratch and report the first tick, if any,
    /// whose `worldSignature` differs between the two runs. See `scene_runner.hpp`'s
    /// `firstDivergingTick`. Only scene_trace runs it: scene_viewer refuses it with exit 2 before
    /// SDL starts (`scene_viewer: --verify-determinism needs scene_trace`).
    bool verify_determinism = false;
    /// `--predict <i>`: every frame draws `agents[i]`'s trajectory tube predicted from its scripted
    ///   controls at the current tick (`sceneInputsForTick`), i.e. "if these keys stay held from
    ///   now". `nullopt` (the default) draws no path tube.
    std::optional<int> predict_agent;
    /// `--laser`: the ego holds its wrist laser for the whole run (`sceneInputsForTick`), so after
    ///   the 100 ms warm-up the beam is drawn, the left arm points, and the lasered agent's tube
    ///   shows when the beam ends on one. Off by default.
    bool laser = false;
    /// `--gpu-debug` (no value): the viewer sets `UNBOUND_GPU_DEBUG=1` for its own process
    ///   before the renderer boots, so the shots run with GPU debug mode (render/gpu_debug.hpp).
    ///   Off by default.
    bool gpu_debug = false;
    /// `--bench-frames <N>`: after the tick loop and its shots, scene_viewer renders the last
    ///   tick's world k_scene_bench_warmup_frames times untimed, then N times, each one frame of a
    ///   "main" thread profile, with synchronous GPU frames (it sets UNBOUND_GPU_SYNC=1 for its
    ///   own process before the renderer boots), and writes that profile with
    ///   profile::writeCapture to `<out>/bench/` (summary.json, trace.json; source
    ///   "scene_viewer"). N is an integer in [1, 100000], else the parse error
    ///   `"invalid --bench-frames '<v>'"` (exit 2). Repeated: the last one wins. nullopt (absent):
    ///   no bench frames. scene_trace and bench parse and ignore it. A capture that cannot be
    ///   written exits 5.
    std::optional<int> bench_frames;
    /// `--bench-from <ms>`: from the tick at `<ms>` (tick `<ms>` / k_scene_tick_ms) through the
    ///   run's last tick (`lastSceneTick`), scene_viewer renders each stepped tick once as one
    ///   frame of a "main" thread profile. The frame contains that tick's render_tick only: the
    ///   sim step, the presentation fold, the knowledge tracker and the trace stay outside every
    ///   frame. The GPU frames are synchronous (UNBOUND_GPU_SYNC=1 is set for its own process
    ///   before the renderer boots). The profile is written with profile::writeCapture to
    ///   `<out>/bench/` (summary.json, trace.json; source "scene_viewer"), as for
    ///   `--bench-frames`. The ticks before `<ms>` are rendered untimed and serve as the warm-up.
    ///   `<ms>` is an integer that is a multiple of k_scene_tick_ms and at least
    ///   k_scene_bench_warmup_frames * k_scene_tick_ms, else the parse error
    ///   `"invalid --bench-from '<v>'"`. Repeated: the last one wins. Checked after the whole argv,
    ///   in this order:
    ///   - together with `--bench-frames`: `"--bench-from and --bench-frames both given"`;
    ///   - when any `--at` time is >= `<ms>`: `"--at <m> is inside the --bench-from window"`, with
    ///     `<m>` the smallest such time.
    ///   nullopt (absent): no per-tick bench. scene_trace and bench parse and ignore it.
    ///   scene_viewer exits 2 with
    ///   `scene_viewer: --bench-from <ms> is past the last tick (<t> ms)`,
    ///   `<t>` = lastSceneTick * k_scene_tick_ms, when `<ms>` / k_scene_tick_ms > lastSceneTick.
    ///   It does so before the renderer boots. A capture that cannot be written exits 5.
    std::optional<std::int64_t> bench_from_ms;
    /// `--knowledge`: the scene's HUD follows the knowledge of agents[0]'s side
    ///   (`knowledgeSideFor(true, agents[0] id, agents[0] team)`), stepped every tick over the
    ///   stepped world by a `visibility::KnowledgeTracker` and passed to the frame scene (corner
    ///   markers, gated nameplates) and the overview (`--hud`'s minimap). Off by default: every
    ///   agent draws unrestricted.
    bool knowledge = false;
    /// `--spectator-hud`: draws the default spectator layout
    ///   (`app::spectatorHudLinesFromConfig(GameConfig{})`) instead of any `--hud` layout, with
    ///   player-list rows from `ui::buildSpectatorRows` -- over the scene's own agents (each its
    ///   own stats row, the ego followed), or over the `--spectator-rows` fixture. The layout's
    ///   follow keys (`when=`, `mirror=`, `team=follow`) resolve for the ego's team. Off by
    ///   default.
    bool spectator_hud = false;
    /// `--pov-hud`: draws the `--hud` layout as a spectator's first- or third-person follow of the
    ///   ego: the follow keys resolve for the ego's team, and the player-list rows of
    ///   `--spectator-hud` (or its `--spectator-rows` fixture) are supplied. Needs `--hud`, else
    ///   "--pov-hud needs --hud"; with `--spectator-hud`: "--pov-hud and --spectator-hud exclude
    ///   each other" (this error first when both apply). Off by default: a `--hud` layout's follow
    ///   keys then resolve for no followed player.
    bool pov_hud = false;
    /// `--spectator-rows <n>` (1..16): with `--spectator-hud` or `--pov-hud`, replaces the scene's
    ///   agents in the player lists by a fixture of `n` players on each of teams 1 and 2, long
    ///   names ("<Team>Player_With_A_Long_Name_<i>"), suits cycling light/medium/heavy, varied
    ///   vitals, speeds and weapons; the last player of team 1 is dead (a present stats row without
    ///   a body) and the first of team 2 carries team 1's flag. `nullopt` = the scene's agents.
    ///   Without `--spectator-hud` or `--pov-hud` the flag is accepted and has no effect.
    std::optional<int> spectator_rows;
    /// `--playback <pos_s>/<end_s>`: an active `PlaybackView` for the timeline/transport/speed
    ///   dial, recording time `pos_s` of `end_s` seconds (integers, 0 <= pos_s <= end_s, end_s >
    ///   0). `nullopt` = no playback (those elements hide).
    std::optional<std::pair<std::int64_t, std::int64_t>> playback_s;
    /// `--playback-speed <percent>` (non-zero integer in [-10000, 10000], default 100): the
    ///   `PlaybackView::percent`.
    int playback_percent = 100;
    /// `--playback-paused`: the `PlaybackView::paused`. Off by default.
    bool playback_paused = false;
    /// `--backend`: see SceneBackend. `--camera` given together with `--backend 2d` is the parse
    ///   error `"--backend 2d has no --camera"`.
    SceneBackend backend = SceneBackend::k_3d;
    /// `--scoreboard`: the Tab board over the frame, from `sceneScoreRows`.
    bool scoreboard = false;
    /// `--scoreboard-spectators <n>[,open]`: the spectators group under the board's teams, with n
    ///   people watching (an integer in 1..k_scene_spectators_max) from `sceneSpectatorList`;
    ///   closed, or open with `,open`. Not clickable. Any other value is the parse error
    ///   `"invalid --scoreboard-spectators '<v>'"`; a later occurrence replaces an earlier one.
    ///   Needs `--scoreboard`, else `"--scoreboard-spectators needs --scoreboard"` (checked after
    ///   the whole argv, so flag order does not matter). Absent = nobody watches, no group.
    std::optional<SceneSpectators> scoreboard_spectators;
    /// `--scoreboard-large`: the large scoreboard instead of the Tab board, its rows with the wide
    ///   numbers of `sceneScoreRows`. Needs `--scoreboard`, else
    ///   `"--scoreboard-large needs --scoreboard"` (checked after every flag is read).
    bool scoreboard_large = false;
    /// `--hit-marker confirmed|blocked|predicted|both`: the hit marker drawn over every shot (see
    ///   SceneHitMarker); absent = none. Any other value is the parse error
    ///   `"unknown --hit-marker '<v>'"`; a later occurrence replaces an earlier one.
    std::optional<SceneHitMarker> hit_marker;
    /// `--connect-seconds <s>`: seconds waited in the connecting box, finite and >= 0, else
    ///   `"invalid --connect-seconds '<v>'"`. Needs `--menu connecting`, else `"--connect-seconds
    ///   needs --menu connecting"`.
    std::optional<double> connect_seconds;
    /// `--menu-advanced`: the config menu's advanced tick. Needs `--menu config`, else
    ///   `"--menu-advanced needs --menu config"`.
    bool menu_advanced = false;
    /// `--menu-tab <name>`: with `--menu config`, the settings tab to show (a configSectionName or
    ///   "development"; the viewer rejects any other name with "unknown --menu-tab '<v>'", exit
    ///   2). Without `--menu config` the parse fails with "--menu-tab needs --menu config". Absent:
    ///   the first tab.
    std::optional<std::string> menu_tab;
    /// `--funnel-stage team|loadout|spawn|reopen`: see SceneFunnelStage. Both funnel flags' "needs"
    ///   checks run after the whole argv, so flag order does not matter. Needs `--menu map-select`,
    ///   else `"--funnel-stage needs --menu map-select"`; another value is
    ///   `"invalid --funnel-stage '<v>'"`.
    SceneFunnelStage funnel_stage = SceneFunnelStage::k_team;
    /// `--funnel-hover N`: team N (1..4, else `"invalid --funnel-hover '<v>'"`) counts as hovered:
    ///   its zones light. Needs `--menu map-select` at stage team or reopen, else
    ///   `"--funnel-hover needs --funnel-stage team or reopen"`.
    std::optional<std::uint8_t> funnel_hover;
    /// `--debug-tab`: see SceneDebugTab.
    std::optional<SceneDebugTab> debug_tab;
    /// `--profile-fixture`: feeds `sceneLiveProfile` to the Timing tab and the Profile window, the
    ///   window expanded. Needs `--debug-panel`, else `"--profile-fixture needs --debug-panel"`.
    bool profile_fixture = false;
    /// `--death-prompt <ms>|ready`: the K/M prompt, with `<ms>` of hold left (a non-negative
    ///   integer whose nanoseconds plus half a tenth of a second, the timer text's rounding, fit
    ///   `std::int64_t`: at most 9223372036804) or ready; anything else is `"invalid
    ///   --death-prompt '<v>'"`. See SceneDeathPrompt.
    std::optional<SceneDeathPrompt> death_prompt;
    /// `--death-prompt-blink`: the prompt blinks at the shot's time. Needs `--death-prompt`, else
    ///   `"--death-prompt-blink needs --death-prompt"`.
    bool death_prompt_blink = false;
    /// `--killcam-label <name>`: draws the kill-cam label naming `<name>`. Empty is `"invalid
    ///   --killcam-label ''"`.
    std::optional<std::string> killcam_label;
    /// `--death-cam <elapsed_ms>,<hold_ms>`: the camera is the game's death cam
    ///   (ui::deathCamPose) from the death point's start pose, along the rise path the shell builds
    ///   for it (app::deathCamRise), toward the map's top view and down to the ego's own
    ///   `--camera first|third` view; where the death cam gives no pose the own camera shows. Two
    ///   non-negative integers, else `"invalid --death-cam '<v>'"`; needs `--camera first` or
    ///   `--camera third`, else `"--death-cam needs --camera first or third"`.
    std::optional<SceneDeathCam> death_cam;
    /// `--death-point x,y,z`: the death's feet point in world mm (default: the ego's feet). Three
    ///   finite numbers, else `"invalid --death-point '<v>'"`; needs `--death-cam`, else
    ///   `"--death-point needs --death-cam"`.
    std::optional<Vec3d> death_point;
    /// `--death-yaw r`: the body's view yaw at the death in radians (default: the ego's view
    ///   yaw). A finite number, else `"invalid --death-yaw '<v>'"`; needs `--death-cam`, else
    ///   `"--death-yaw needs --death-cam"` (checked after `--death-point`'s).
    std::optional<double> death_yaw;
};

/// \brief Parses `args` into a `SceneScript`, or an error naming the offending flag or token.
/// \detail `args` is the argv tail with the program name already stripped, per the CLI grammar,
///   including `--agent <k=v>[,<k=v>...]` (repeatable; the i-th occurrence becomes `agents[i]`, i
///   >= 1 -- keys `suit`/`loadout`/`weapons` (`;`-separated tokens, NOT `,` -- that separates `k=v`
///   pairs)/ `arm`/`grenade` (`<chassis>:<payload>`
///   tokens)/`x`/`y`/`z`/`team`/`yaw`/`pitch`/`flag`/`slot`/ `body`/`effect`/`name`/`armor`
///   (1..100, else `"--agent: invalid armor '<v>'"`)/`energy` (0..100, else `"--agent: invalid
///   energy '<v>'"`)/`shield` (0..100, else `"--agent: invalid shield '<v>'"`)/`hold` (1..10000
///   ms, else `"--agent: invalid hold '<v>'"`), all optional,
///   see `SceneAgentSpec`), `--camera free` with `--camera-at`,
///   `--look-at`, `--camera-frame` and `--camera-agent`, `--body-color`, `--effect-color` (see
///   the `SceneScript` fields of those names for their errors), `--spawn-xy <x_mm>,<y_mm>[,<z_mm>]`
///   (`agents[0]`'s x/y and, with a third value, its exact feet z as `--agent z=`, which wins over
///   `--spawn`; two or three finite numbers, else `"invalid --spawn-xy '<v>'"`), `--slot`,
///   `--structure`, `--backend`, `--hit-marker`, `--scoreboard`, `--scoreboard-spectators`,
///   `--scoreboard-large`,
///   `--connect-seconds`,
///   `--menu-advanced`,
///   `--menu-tab`, `--funnel-stage`, `--funnel-hover`, `--debug-tab`, `--profile-fixture`,
///   `--death-prompt`,
///   `--death-prompt-blink`, `--name`, `--match-mode`, `--match-phase`, `--match-banner` (the three
///   match flags each need `--match`, checked after the whole argv in the order mode, phase,
///   banner, so flag order does not matter),
///   `--killcam-label`, `--death-cam`, `--death-point`, `--death-yaw` (see the `SceneScript`
///   fields), the ego's `--armor <pct>` (an integer in
///   1..100, else `"invalid --armor '<v>'"`) and `--energy <pct>` (an integer in 0..100, else
///   `"invalid --energy '<v>'"`), copied into `agents[0].armor_pct`/`energy_pct`, the ego's
///   `--shield <pct>` (an integer in 0..100, else `"invalid --shield '<v>'"`), copied into
///   `agents[0].shield_pct`, and
///   `--ego-flag <team>` (an integer in 0..4, else `"invalid --ego-flag '<v>'"`), copied into
///   `agents[0].flag_team` with the same meaning as `--agent flag=` (each of the four: the
///   last occurrence wins), the ego's `--gender <male|female>` (else `"unknown --gender '<v>'"`;
///   the last occurrence wins), copied into `agents[0].gender`, the `aim_point` action (see
///   `aimPointForTick`), `--trace <path>|-`, `--until <ms>`, `--fov <deg>` (0 < deg < 180),
///   `--agent-frac <f>` (0 <= f <= 1, see `SceneScript::agent_frac`),
///   `--suit-model body|capsule|mesh` (repeatable: a later occurrence replaces an earlier one, so
///   the last one wins and a script can override a wrapper's default), `--mesh-quality
///   high|ultra` (see `SceneScript::mesh_quality`), `--mesh-armor on|off` (see
///   `SceneScript::mesh_armor`), `--mesh-view shaded|wireframe|clay` (see
///   `SceneScript::mesh_view`), `--self-view no|med|high` (see `SceneScript::self_view`),
///   `--body-motion on|off` (see `SceneScript::body_motion`), `--death-debris on|off` (see
///   `SceneScript::death_debris`), `--glow-percent N` (see `SceneScript::glow_percent`),
///   `--tilt-percent N` (see `SceneScript::tilt_percent`), `--third-port <1|2|3>` (see
///   `SceneScript::third_port`), `--flag-ahead <mm>` (a positive number, else `"invalid
///   --flag-ahead '<v>'"`), `--zone-owner <0..4>` (see `SceneScript::zone_owner`),
///   `--verify-determinism`, `--predict <i>`, `--laser` (no value),
///   `--gpu-debug` (no value), `--bench-frames <N>` (see `SceneScript::bench_frames`),
///   `--bench-from <ms>` (see `SceneScript::bench_from_ms`),
///   `--knowledge` (no value), a `<i>:` prefix on a `--do` element (targets `agents[i]`; absent =
///   `agents[0]`), the `aim_at:<i>` action, the `aim_lead:<i>[:<lag_ms>]` action and `--digest
///   <path>|-` (see `SceneScript::digest_path`). On success, `shots_ms` comes back sorted ascending
///   and deduplicated, `agents[0]` is always present (built from
///   `--suit`/`--loadout`/`--weapons`/`--arm-item`/`--grenade <chassis>:<payload>`/`--ego-team`/
///   `--spawn-xy`/`--spawn`/`--name`/`--armor`/`--energy`/`--ego-flag`), and every field `args` did
///   not set keeps `SceneScript`'s own default.
///   `--suit <v>` and `--agent suit=<v>` accept exactly a `suit::name` value (case-sensitive, via
///   `suit::suitFromName`: `light`/`medium`/`heavy`); any other value, e.g. `Heavy`, fails with
///   `"unknown --suit '<v>'"` or `"--agent: unknown suit
///   '<v>'"` respectively. On failure, the returned string names what was wrong (e.g. `"--out is
///   required"`, `"unknown --camera 'sideways'"`, `"switch: slot 9 is out of range (0..4)"`, an
///   unknown `--agent` key, an out-of-range `--agent` `team`/`loadout`/`flag`, a `<i>:`/`aim_at`
///   target naming an agent that doesn't exist by the END of parsing, a malformed `--spawn-xy`, a
///   negative `--until`, a `--fov` that is not a number in (0, 180) (`"invalid --fov '<v>'"`),
///   `--verify-determinism` together with `--trace -` (the two runs would interleave on stdout),
///   `--digest -` together with `--trace -` (`"--digest - and --trace - both write stdout"`,
///   checked after the whole argv in either order), the `aim_lead` errors in the order the parser
///   meets them (not 2 or 3 tokens: `"aim_lead needs a target agent index"`; a target that is not a
///   decimal integer >= 0: `"aim_lead: invalid target '<v>'"`; a lag that is not a decimal integer
///   in `[0, k_scene_aim_lag_max_ms]`: `"aim_lead: invalid lag '<v>'"`; by the END of parsing a
///   target outside `0..agents.size()-1`: `"aim_lead: agent <i> does not exist"`, and a target
///   equal to the acting agent: `"aim_lead: agent <i> aims at itself"`), a `--spectator-rows`
///   value that is not an integer in 1..16 (`"invalid --spectator-rows '<v>'"`), a `--playback`
///   value that is not `<pos_s>/<end_s>` integers with 0 <= pos_s <= end_s and end_s > 0
///   (`"invalid --playback '<v>'"`), a `--playback-speed` value that is not a non-zero integer in
///   [-10000, 10000] (`"invalid --playback-speed '<v>'"`), a `--predict` value that
///   is not an integer (`"invalid --predict '<v>'"`), a repeated `--predict` (`"--predict given
///   twice"`), or a `--predict` index naming no agent by the END of parsing, i.e. outside
///   `0..agents.size()-1` (`"--predict: agent <i> does not exist"`)). Pure: no filesystem access
///   (`--out`/`--trace`'s values are stored as-is, never created or checked here).
/// \detail A value flag (`--digest`, `--trace`, `--until`, and every other flag documented with a
///   value) as the last argument fails with `"'<flag>' needs a value"`, <flag> as typed.
/// \pre None -- every input, including an empty `args`, either parses (using every default) or
///   returns a specific error; there is no undefined input.
[[nodiscard]] std::variant<SceneScript, std::string> parseSceneArgs(
    std::vector<std::string_view> const& args);

/// \brief What the staged voice menu offers: ui::voiceMenuAvailability(script.poll) with `role`
///   set to script.voice_role. The availability parseSceneArgs checks `--voice-menu` against and
///   scene_viewer.cpp draws the menu with. Pure.
[[nodiscard]] ui::VoiceMenuAvailability stagedVoiceAvailability(SceneScript const& script);

/// \brief The `PlayerInputState` for `agent_index` at tick `tick` (a 100 Hz tick index, tick 0 at
///   `t = 0`) under `script`: exactly `inputForTick(script, tick)`'s original single-agent rules
///   (below), applied to the actions whose `SceneAction::agent == agent_index` only.
/// \detail Every such action whose covered tick range (`[at_ms/10, at_ms/10 + duration_ms/10 - 1]`
///   for a held kind, or the single tick `at_ms/10` for an instantaneous one) includes `tick`
///   contributes its edge/level; `k_switch`/`k_look` are levels that persist from their tick
///   onward (the action with the greatest `at_ms <= tick*10` among actions of that kind AND agent
///   wins -- "latest wins"), independent of `actions`' order in the script. Before the agent's
///   first `k_look` (or with none), `view_yaw`/`view_pitch` are the agent's own starting
///   `SceneAgentSpec::yaw_deg`/`pitch_deg`, so `yaw=`/`pitch=` hold until a look replaces them.
///   `timestamp` is set
///   from `tick`. Tick 0 is not a special case: an action with `at_ms == 0` (e.g. `fire@0`)
///   contributes its edge on tick 0 exactly as any other tick would -- the caller steps tick 0
///   through `stepWorld` the same way it steps every later tick, so that edge reaches the sim.
///   `k_aim_at`, `k_aim_lead` and `k_aim_point` contribute nothing here (it needs live world
///   positions `inputForTick` doesn't have -- see `aimAtTargetForTick` and `scene_runner.hpp`'s
///   `sceneInputsForTick`, which resolves it and overwrites `view_yaw`/`view_pitch`/`aim_target`
///   when it applies, ignoring whatever a `k_look` for the same agent/tick set here).
///   `controls.aim_target` is otherwise left at its default (nullopt) -- this function has no world
///   state to derive a base point from; the caller overwrites it every tick from the agent's live
///   position and the returned view_yaw/view_pitch.
/// \pre `0 <= agent_index < script.agents.size()`.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, int agent_index,
                                            std::int64_t tick);

/// \brief `inputForTick(script, 0, tick)` -- the ego's input, kept as its own overload.
/// \pre None. Pure.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, std::int64_t tick);

/// \brief The active `k_aim_at` target for `agent_index` at `tick`: the `target_agent` of the
///   `k_aim_at` action of that agent with the greatest `at_ms <= tick * 10`, or `std::nullopt` when
///   no such action covers the tick (latest-wins, level, like `k_look`/ `k_switch` in
///   `inputForTick`), and nullopt whenever a `k_aim_lead` wins under `aimLeadForTick`'s rule.
///   `k_aim_point` does not affect it.
/// \pre None. Pure.
[[nodiscard]] std::optional<int> aimAtTargetForTick(SceneScript const& script, int agent_index,
                                                    std::int64_t tick);

/// \brief The active `k_aim_point` of `agent_index` at `tick`, or nullopt.
/// \detail Grammar `aim_point:<x>,<y>,<z>@<ms>` (world mm, three finite numbers, else
///   `"aim_point needs x,y,z"`), with the usual `<i>:` prefix: the agent's `aim_target` is that
///   point from `at_ms` on, level and latest-wins, while the view stays what `look` says, so the
///   agent aims off its view ray. Nullopt whenever a `k_aim_at` or a `k_aim_lead` wins under
///   `aimLeadForTick`'s rule. Pure.
[[nodiscard]] std::optional<Vec3d> aimPointForTick(SceneScript const& script, int agent_index,
                                                   std::int64_t tick);

/// \brief The active `k_aim_lead` of one agent at one tick.
struct SceneAimLead {
    int target_agent = 0;     ///< the `SceneScript::agents` index aimed at
    std::int64_t lag_ms = 0;  ///< 0..k_scene_aim_lag_max_ms
};

/// \brief The active `k_aim_lead` of `agent_index` at `tick`, or nullopt.
/// \detail Among the agent's `k_aim_at`, `k_aim_lead` and `k_aim_point` actions with `at_ms <=
///   tick * 10`, the greatest `at_ms` wins; on equal `at_ms` `k_aim_lead` beats `k_aim_at` beats
///   `k_aim_point`; within one kind the later action in script order wins. Returns the winning
///   `k_aim_lead`'s target and lag when one wins, else nullopt (also with no aim action at all).
///   Pure.
/// \pre None.
[[nodiscard]] std::optional<SceneAimLead> aimLeadForTick(SceneScript const& script, int agent_index,
                                                         std::int64_t tick);

}  // namespace unbound::tools
