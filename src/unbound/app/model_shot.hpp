/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"

// The client's `--model-shot` mode: one suit on the viewer stage's pillar, posed for a while, drawn
// once from a camera placed in the suit's body frame, written as a PNG. The configure page's model
// viewer runs it as a child process.
namespace unbound::app {

/// \brief The size of a model shot, pixels.
inline constexpr int k_model_shot_width_px = 1280;
inline constexpr int k_model_shot_height_px = 720;

/// \brief The world a model shot draws, on `viewerStageMap()`: one agent (id `agent_id`,
///   team `spec.team`) standing at the origin on the pillar top (feet exactly at
///   `spawnSurfaceHeight(viewerStageMap(), 0, 0)`, 1000 mm), with its loadout, the in-hand slot,
///   its view and a flag when asked.
/// \detail The loadout is `loadoutFromTokens` of the spec's `loadout_tokens` with the suit
///   `spec.suit` and every "default" token replaced by that field of
///   `loadoutTokens(defaultLoadout(spec.suit))` (so an all-default spec wears
///   `defaultLoadout(spec.suit)`; unknown tokens are repaired as `loadoutFromTokens` documents).
///   `live.slots.current` is `defaultSpawnSlot` of that loadout for `ModelInHand::k_default`, else
///   the named slot (`k_melee` .. `k_weapon_4`, `k_arm` = InventorySlot 0 .. 5). The body comes
///   from makeSpawnStateOnSurface with the spawn hold cleared (`spawn_hold_remaining_ns ==
///   0`); `live.look.view_yaw` / `view_pitch` are the spec's degrees quantised with yawToQuantum /
///   pitchToQuantum and `live.look.aim_target` is modelShotAimTarget of that look. With
///   `spec.flag_team` 1 or 2 the agent's arm item is `ArmItem::k_flag` (one ready) and
///   `world.flags` holds exactly one flag of that team in phase `k_carried` with the agent as
///   holder, its position and stand at the agent's feet; with 0 there is no flag and the arm item
///   is the loadout's. `world.rules.constraint` is `freeHeading()`, so the look's yaw turns the
///   suit (no slice clamp). Tick 0, not yet stepped. No saved loadout or config is read. Pure.
/// \pre `modelShotSpecError(spec)` is empty; `agent_id` is not 0 (a flag's holder 0 is nobody).
[[nodiscard]] WorldState buildModelShotWorld(ModelShotSpec const& spec, std::uint64_t agent_id = 1);

/// \brief The spec's conflicts the parser cannot see, against the loadout buildModelShotWorld
///   resolves: "in_hand arm needs an arm weapon and no flag" when `in_hand` is `k_arm` and the
///   resolved arm item is not `ArmItem::k_weapon` or `flag_team` is non-zero; otherwise "in_hand
///   names an empty slot" when `in_hand` names a slot (not `k_default`) whose resolved weapon is
///   `k_none`; empty otherwise. Pure.
[[nodiscard]] std::string modelShotSpecError(ModelShotSpec const& spec);

/// \brief `effectiveAimTarget(agent', std::nullopt)` (kinematics/weapon_pose.hpp: the point
///   `k_view_aim_distance_mm` from the eye along the view, whole mm) for `agent'` = `agent` with
///   its look set to the quantised `view_yaw` / `view_pitch` (yaw 0 along +x, positive pitch up).
///   Pure.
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

/// \brief modelShotCamera, or nullopt when the two points, mapped with the agent's feet and yaw,
///   are less than 1 mm apart.
/// \detail Points the parsers accepted at about 1 mm can shrink below it under the yaw rotation's
///   rounding. Pure.
[[nodiscard]] std::optional<CameraPose> modelShotCameraIfDefined(ModelShotSpec const& spec,
                                                                 PlayerState const& agent);

/// \brief The scene of one model picture: `world`'s only agent as the ego in the third-person view
///   from `camera`, with its flags, in the spec's suit model, armour, gender and colours.
/// \detail `body_color` feeds the ego's player role and `effect_color` its effect role
///   (`FrameSceneInput::ego_player`, `ego_effect`); the team role is `palette`'s for the agent's
///   team. `snapshot_ns` is `world.tick`'s time and `pose_ns` and the scene's `now_ns` are
///   `now_ns`; positions are the tick's. `death_debris` is false: a suit that is replaced does not
///   fall apart. Everything else is as runModelShot documents. Pure.
/// \pre `world` holds exactly one agent and came from buildModelShotWorld, stepped or not;
///   0 <= now_ns - toNanos(world.tick) <= k_physics_tick_ns.
[[nodiscard]] FrameScene modelShotScene(ModelShotSpec const& spec, WorldState const& world,
                                        WorldPresentation const& presentation, std::int64_t now_ns,
                                        CameraPose const& camera, ColorPalette const& palette);

/// \brief The `--model-shot` mode: parses `args` with parseModelShotArgs, builds the world,
///   steps it `settle_ms * 1'000'000 / k_physics_tick_ns` physics ticks with stepWorld on the
///   stage feeding modelShotHoldInput every tick, then renders one 1280x720 frame in the
///   third-person view with modelShotCamera as the camera override and writes it as a PNG to the
///   `--out` path (parent directory created if absent). The picture is the suit alone: the spec's
///   suit model, mesh armour, gender and colours, no HUD, no debug panel, no nameplate or health
///   bar, no flag CAPTURE/RETURN markers (the HUD state is drawn with `overlays_hidden`, which
///   hides the HUD and every world overlay).
/// \todo ISSUE 26-10-18-08 Model shot: framing leftover
/// \detail Every diagnostic line is written to `err` (the caller passes std::cerr for the real
///   mode). Returns 0 on success; 2 for a bad spec, after writing "model-shot: <parser message>"
///   to `err` (no window is opened), likewise for a non-empty modelShotSpecError ("model-shot:
///   <that message>", no window), and also when the two camera points, mapped into the
///   settled body frame, come out less than 1 mm apart (points the parser accepted at about 1 mm
///   can shrink under the yaw rotation's rounding; "model-shot: camera_at and look_at coincide",
///   no window); 3 when the renderer cannot start (no display, no GPU) or the
///   PNG cannot be written.
[[nodiscard]] int runModelShot(std::vector<std::string> const& args, std::ostream& err);

}  // namespace unbound::app
