#pragma once

#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// The client's `--model-shot` mode: one suit on the flat floor, posed for a while, drawn once from
// a camera placed in the suit's body frame, written as a PNG. The configure page's model viewer
// runs it as a child process.
namespace unbound::app {

/// \brief The size of a model shot, pixels.
inline constexpr int k_model_shot_width_px = 1280;
inline constexpr int k_model_shot_height_px = 720;

/// \brief How far along the view the held aim target lies, mm.
inline constexpr double k_model_shot_aim_distance_mm = 1'000'000.0;

/// \brief The world a model shot draws, on `world::flatGroundMap()`'s floor: one agent (id 1,
///   team 0) standing at the origin (feet exactly on z = 0), with its loadout, its view and a
///   flag when asked.
/// \detail The loadout is `defaultLoadout(spec.suit)` for `spec.loadout == 0`, else
///   `loadoutFromConfig(config, spec.loadout)`, whose own suit wins over `spec.suit`. The body
///   comes from makeSpawnStateOnSurface with the spawn hold cleared (`spawn_hold_remaining_ns ==
///   0`); `live.look.view_yaw` / `view_pitch` are the spec's degrees quantised with yawToQuantum /
///   pitchToQuantum and `live.look.aim_target` is modelShotAimTarget of that look. With
///   `spec.flag_team` 1 or 2 the agent's arm item is `ArmItem::k_flag` (one ready) and
///   `world.flags` holds exactly one flag of that team in phase `k_carried` with the agent as
///   holder, its position and stand at the agent's feet; with 0 there is no flag and the arm item
///   is the loadout's. Free heading, tick 0, not yet stepped. Pure.
[[nodiscard]] WorldState buildModelShotWorld(ModelShotSpec const& spec, GameConfig const& config);

/// \brief The point `k_model_shot_aim_distance_mm` from `eyePoint(agent)` along the look given by
///   the quantised `view_yaw` / `view_pitch` (yaw 0 along +x, positive pitch up), rounded to whole
///   mm. Pure.
[[nodiscard]] Vec3Point<ExactLength> modelShotAimTarget(PlayerState const& agent,
                                                        std::uint16_t view_yaw,
                                                        std::int16_t view_pitch);

/// \brief The input that holds `agent`'s current look and nothing else: default controls with
///   `view_yaw` / `view_pitch` from `agent.live.look` and `aim_target` = modelShotAimTarget of
///   them; no keys, empty intents. Pure.
[[nodiscard]] PlayerInputState modelShotHoldInput(PlayerState const& agent);

/// \brief The camera for `agent`: render::lookAtCameraPose from spec.camera_at to spec.look_at,
///   both mapped through render::bodyFramePoint with the agent's feet position (whole mm) and its
///   current view yaw (yawFromQuantum of `live.look.view_yaw`).
/// \pre spec.camera_at and spec.look_at are at least 1 mm apart (parseModelShotText and
///   parseModelShotArgs reject the rest).
[[nodiscard]] CameraPose modelShotCamera(ModelShotSpec const& spec, PlayerState const& agent);

/// \brief The `--model-shot` mode: parses `args` with parseModelShotArgs, builds the world,
///   steps it `settle_ms / 10` ticks with stepWorld on the flat floor feeding modelShotHoldInput
///   every tick, then renders one 1280x720 frame in the third-person view with modelShotCamera as
///   the camera override (no HUD, no debug panel, the spec's suit model, mesh armour and colours)
///   and writes it as a PNG to the `--out` path (parent directory created if absent).
/// \detail Returns 0 on success; 2 for a bad spec, after printing "model-shot: <parser message>"
///   to stderr (no window is opened); 3 when the renderer cannot start (no display, no GPU) or the
///   PNG cannot be written.
[[nodiscard]] int runModelShot(std::vector<std::string> const& args, GameConfig const& config);

}  // namespace unbound::app
