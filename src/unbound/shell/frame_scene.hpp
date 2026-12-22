/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/types.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"

// The world-facing half of a FrameScene's assembly, factored out of
// main.cpp's render loop so a caller with no ImGui/roster/match state of its
// own (tools/scene_viewer) can build the same camera/ego/agents/projectiles
// fields the game does, from plain values instead of the shell's live
// buffers. GUIDELINES "the main loop shall be only minimal orchestration."
namespace unbound::app {

/// \brief Everything `buildFrameScene` needs.
/// \detail The purely HUD/overlay `FrameScene` fields (spawn markers, hit marker, scoreboard,
///   match HUD, spawn preview/zones) are NOT here -- they stay in main.cpp, next to the
///   roster/match/chat buffers they are joined from, and the returned `FrameScene` leaves them
///   default-constructed.
struct FrameSceneInput {
    std::int64_t now_ns = 0;
    std::int64_t snapshot_ns = 0;
    std::int64_t snapshot_arrival_ns = -1;
    /// Wall-clock ns one sim tick takes to arrive at the current time scale
    /// (`app::tickWallPeriodNs`); the sub-tick blends divide by it. Defaults to the sim tick, so a
    /// caller without a time scale (scene_viewer) is unchanged. Copied unchanged into
    /// `FrameScene::tick_wall_ns`.
    std::int64_t tick_wall_ns = k_physics_tick_ns;

    Slice slice;
    /// The plane of the movement constraint the drawn world steps under, `nullopt` in a
    /// free-heading world; copied to `FrameScene::aim_clamp`.
    std::optional<Slice> aim_clamp;
    AppMode app_mode = AppMode::k_playing;
    ViewMode view_mode = ViewMode::k_side;
    /// Whether `camera_override` is set (see `FrameScene::fly_active`); the caller sets both.
    bool fly_active = false;
    /// The free camera this frame, copied straight through (see `FrameScene::camera_override`).
    std::optional<CameraPose> camera_override;
    /// F3 / 2D debug-vector gate.
    bool debug_overlay = false;
    double look_heading_yaw = 0.0;
    double look_view_pitch = 0.0;
    /// Horizontal FOV target in degrees and its glide time in milliseconds -- see
    /// `FrameScene::fov_target_deg` / `FrameScene::fov_transition_ms`; the defaults (90 / 0)
    /// are what a caller with no FOV state of its own (tools/scene_viewer) leaves in place.
    double fov_target_deg = 90.0;
    double fov_transition_ms = 0.0;
    /// nullopt keeps the legacy third-person placement; set to the active port's rig -- see
    /// `FrameScene::third_person_rig`.
    std::optional<ThirdPersonRig> third_person_rig;
    /// nullopt keeps the ego aiming at the backend's own last aim point (ordinary game behaviour);
    /// set to aim it at a given world point instead -- see `FrameScene::ego_aim_point`.
    std::optional<Vec3d> ego_aim_point;

    /// Spectator follow camera; `follow_state` is read only when `follow_active`.
    bool follow_active = false;
    bool follow_first_person = false;
    PlayerState follow_state;

    bool ego_has_body = false;
    PlayerState ego;
    /// The ego's configured player colour (`player_color`), resolved into `FrameScene::ego_colors`.
    Color ego_player{255, 255, 255, 255};
    /// The ego's configured effect colour (`effect_color`), resolved into `FrameScene::ego_colors`.
    Color ego_effect{0, 255, 255, 255};
    std::string ego_name;
    /// The body the ego is drawn with (`FrameScene::ego_gender`); the caller resolves it from the
    ///   local `player_gender`.
    Gender ego_gender = Gender::k_male;

    /// Every other agent to draw; each is resolved against `roster` by `agent_id` into a
    /// `RenderAgent` (a matching tag's name, configured colours and gender, or no configured
    /// colours + `botDisplayName(suit_type)` (unbound/game/bot_name.hpp) + `botGender(agent_id)`
    /// when `roster` has no entry for it).
    /// `roster` may be empty (a scene with no other players).
    std::vector<PlayerState> bots;
    /// Agents with a body in the world that this frame must not draw (a team watcher's unknown
    /// enemies), not yet blended or posed; none of them is in `bots`. Become
    /// `FrameScene::withheld_agents`. Empty for every other viewer.
    std::vector<PlayerState> withheld_agents;
    /// `DeployableSpawn::id` of every deployable in the world that this frame must not draw; none
    /// of them is in `deployables`. Copied to `FrameScene::withheld_deployables`.
    std::vector<std::uint64_t> withheld_deployables;
    std::vector<AgentIdentity> roster;
    /// The viewing side's knowledge, or null for none. Non-owning. With it, each
    /// `RenderAgent::info` is `infoFor(*knowledge, bot)` of its (not interpolated) state; without,
    /// nullopt.
    TeamKnowledge const* knowledge = nullptr;

    std::vector<ProjectileState> projectiles;
    /// Every recently ended round (`SessionView::ended_rounds`), copied straight through (see
    /// `FrameScene::ended_rounds`).
    std::vector<EndedRound> ended_rounds;
    /// `SessionView::round_epoch`, copied straight through (see `FrameScene::round_epoch`).
    std::uint64_t round_epoch = 0;
    std::vector<Explosion> explosions;
    std::vector<DeployableState> deployables;
    /// The sim's rubber patches, copied straight through like `deployables` (see
    /// `FrameScene::rubber_patches`).
    std::vector<RubberPatch> rubber_patches;
    /// The sim's own flags, copied straight through like `deployables`.
    std::vector<FlagState> flags;
    /// The published presentation of the world (`SessionView::presentation`): every agent's by id
    ///   and every flag's. `buildFrameScene` resolves `FrameScene::ego_presentation`,
    ///   `follow_presentation` and each `RenderAgent::presentation` from it by agent id
    ///   (`presentationOf`, a default for an agent it has no entry for) and copies its flags into
    ///   `FrameScene::flag_presentation`.
    WorldPresentation presentation;
    /// Every agent's force breakdown of the current tick, copied straight through (see
    /// `FrameScene::agent_debug`).
    std::vector<AgentDebugSample> agent_debug;
    /// The map's own flag-stand objectives (static map data, the caller filters `map.objectives`
    /// to `k_flag_stand`); `buildFrameScene` keeps those `standsWithFlags` keeps against `flags`.
    std::vector<MapObjective> flag_stands;

    float mouse_x = 0.0f;
    float mouse_y = 0.0f;

    /// The sub-tick blend factor already resolved by the caller (main.cpp's
    /// `subTickFraction(now_ns, snapshot_arrival_ns, tick_wall_ns)`, or `1.0` for a caller
    /// with no wall clock to blend against -- e.g. scene_viewer renders at the exact simulated
    /// tick, so `1.0` keeps `position` as-is instead of lerping toward a stale `prev_position`).
    /// Applied to the ego, the follow target, every bot and every withheld agent alike, via
    /// `lerpPoint(prev_position, position, agent_frac)`; the blend moves a set `look.aim_target`
    /// by the same offset as the position, so `aim_target - position` is the tick's exactly.
    double agent_frac = 1.0;
    /// How far into the current tick the drawn poses are, as a fraction in [0, 1] (main.cpp: the
    /// same scaled fraction as `agent_frac`; 0 for a caller that draws exact ticks, e.g.
    /// scene_viewer). `buildFrameScene` turns it into `pose_ns` and advances every agent's
    /// animation timers with `subTickPoseState`.
    double pose_frac = 0.0;
};

/// \brief Builds the world-facing part of a `FrameScene` from `input`: timing, camera and
///   `aim_clamp` fields copied straight through, the ego/follow-target/bots sub-tick blended by
///   `input.agent_frac`, and each bot resolved to a `RenderAgent` against `input.roster`. Every
///   `FrameScene` field this function does not list on `FrameSceneInput` is left
///   default-constructed, except `pose_ns`: `snapshot_ns + llround(pose_frac * k_physics_tick_ns)`;
///   the ego, the follow target and every agent are also passed through `subTickPoseState(·,
///   pose_ns - snapshot_ns)` (animation/sub_tick.hpp) after the position blend. The blend moves
///   each agent's `look.aim_target`, when set, by the same whole-mm offset as its position
///   (`aim_target - position` is unchanged for every `agent_frac`, so the drawn eye-to-target
///   geometry, and with it `weaponAimOf`'s frame, is rigid within a tick); an unset `aim_target`
///   stays unset. Each `withheld_agents` entry is blended and posed exactly as an entry of `bots`;
///   `withheld_deployables` is copied. An agent whose `grapple.phase` is `k_flying` also has its
///   `grapple.anchor` (the hook) moved to round(anchor + hook_velocity * (agent_frac - 1) *
///   k_physics_tick), so the drawn hook flies smoothly between ticks (unchanged at `agent_frac` 1,
///   one tick back at 0). The ego, the follow target and every agent get their presentation from
///   `input.presentation` by agent id, and `flag_presentation` is `input.presentation.flags`.
///   `FrameScene::flag_stands` is `standsWithFlags(input.flag_stands, input.flags)`. Colours:
///   `ego_colors` is `paletteAgent(palette, {id, team, input.ego_player, input.ego_effect})`
///   converted with `renderAgentColorsOf`, with id and team `input.ego.spawn`'s when
///   `input.ego_has_body` (the body's own team wins over `palette.viewer.team_id`), else
///   `palette.viewer.agent_id` (or `input.ego.spawn.agent_id` when that is nullopt) and
///   `palette.viewer.team_id`, so a bodiless local player resolves on the team the server has it
///   on; each `RenderAgent::colors` is `paletteAgent(palette, {id, team, tag body_color, tag
///   effect_color})` for an agent with a roster tag (alpha forced to 255) and
///   `paletteAgent(palette, {id, team, nullopt, nullopt})` for one without (a bot). Genders:
///   `ego_gender` is `input.ego_gender`; each `RenderAgent::gender` is `agentGender(input.roster,
///   agent_id)` (its roster tag's gender, `botGender` without one); the gender changes no name or
///   colour. Pure.
/// \pre `0 <= input.pose_frac <= 1`.
/// \todo ISSUE 26-09-28-07 Close mesh-mode test gaps and code nits
[[nodiscard]] FrameScene buildFrameScene(FrameSceneInput const& input, ColorPalette const& palette);

/// \brief The stands of `stands` that have a flag in `flags`, in `stands`' order.
/// \detail A stand is kept when some flag has `spawn.team_id == stand.team_id` and `spawn.stand`
///   equal to the stand's x, y, z, each rounded to whole mm by llround (initialFlags' rounding).
///   The flag's phase is not read: a carried or dropped flag keeps its stand drawn. Empty
///   `flags` gives an empty result. Pure.
[[nodiscard]] std::vector<MapObjective> standsWithFlags(std::vector<MapObjective> const& stands,
                                                        std::vector<FlagState> const& flags);

}  // namespace unbound::app
