/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

/// \brief What buildPreviewOverlays reads: the world and map to predict in, the ego, the held
///   controls and which previews are on.
struct PreviewOverlayInputs {
    WorldState const* world = nullptr;
    GameMap const* map = nullptr;
    MovementConstraint constraint;
    bool ego_has_body = false;
    PlayerState ego;
    /// The controls the ego holds this frame.
    PlayerControls held;
    /// The controls the path tube predicts from, when they differ from `held`: `--predict`'s agent
    /// in the scene viewer. nullopt: `held`. `held` stays the ego's, which every other overlay
    /// reads.
    std::optional<PlayerControls> path_held;
    /// The agent whose path the own-path tube shows: the ego in play, `--predict`'s agent in
    /// the scene viewer.
    std::optional<PlayerState> path_subject;
    bool show_path = false;
    /// The published presentation of `world` (`SessionView::presentation`), or null for none;
    ///   every wrist laser start reads the beam owner's entry (`presentationOf`; a default
    ///   presentation when null).
    WorldPresentation const* presentation = nullptr;
    /// The viewing side's knowledge of its enemies, or null for none (no tracked tubes).
    /// Non-owning.
    TeamKnowledge const* knowledge = nullptr;
};

/// \brief What the frame previews: tubes in draw order, the ego's wrist laser beam, the lasered
///   agent, the grapple aim help, the marker turrets' beams and the other agents' laser beams.
/// \todo ISSUE 26-07-18-01 Weapon trajectory prediction overlay (hold a button)
struct PreviewOverlays {
    std::vector<TrajectoryTube> tubes;
    std::optional<MarkerBeam> beam;
    /// The agent the laser ends on, if any (for the caller's cache key).
    std::optional<std::uint64_t> lasered_agent;
    std::optional<GrappleAimOverlay> grapple_aim;
    /// One per live marker turret, in `world->deployables` order.
    std::vector<MarkerBeam> turret_beams;
    /// One per agent other than the ego whose wrist laser is shown (`laserShown`), in
    /// `world->agents` order, for every viewer.
    std::vector<MarkerBeam> agent_beams;
};

/// \brief The marker turret's beam colour: its owner's player colour,
///   `sceneAgentColors(scene, palette, turret.spawn.owner, turret.spawn.team_id).player` (the
///   colour the 3D emitter sphere draws in too; the owner's team triple from the palette when the
///   owner is not in the scene) at alpha 1. Pure.
[[nodiscard]] RenderColor markerBeamColor(DeployableState const& turret, FrameScene const& scene,
                                          ColorPalette const& palette);

/// \brief The beam colour of a marker turret owned by `owner` in team `team_id`:
///   `sceneAgentColors(scene, palette, owner, team_id).player` at alpha 1. The `DeployableState`
///   form is this with `turret.spawn.owner` and `turret.spawn.team_id`. Pure.
[[nodiscard]] RenderColor markerBeamColor(std::uint64_t owner, std::uint8_t team_id,
                                          FrameScene const& scene, ColorPalette const& palette);

/// \brief Whether any agent of `world.agents` shows its wrist laser (`laserShown`,
///   kinematics/wrist_laser.hpp); false for a world without agents. Pure.
/// \pre every agent's `slots.current < k_inventory_slot_count`.
[[nodiscard]] bool anyLaserShown(WorldState const& world);

/// \brief What the frame previews.
/// \pre `world` and `map` are non-null.
/// \detail Tubes, in this order:
///   (1) when show_path and path_subject is set, predictTrajectory(*path_subject,
///   path_held.value_or(held),
///   world->tick, *map, constraint, SolidSet{*map, deployableSolids(world->deployables)},
///   k_trajectory_preview_ticks, k_trajectory_sample_ticks);
///   Let `L = laserShown(ego)` (kinematics/wrist_laser.hpp: V held, or a guided carrier current
///   (the large weapon or the arm's weapon) while guided, for at least the 100 ms warm-up -- the
///   predicted ego's own state, never the local key, so a tap shorter than the warm-up never shows
///   a beam). (2) when L, ego_has_body and castMarkerLaser(*world, *map, ego.spawn.agent_id,
///   eyePoint(ego), aimDirFromViewAngles(ego), k_marker_laser_range_mm) ends on an agent that
///   is in world->agents, that agent's predictTrajectory with
///   inferHeldControls(agent, constraint) (a grounded runner is assumed to keep running), same
///   start tick, constraint, solids, ticks and sampling.
///   Tubes (1) and (2) use `scene.ego_colors.effect`'s RGB with alpha k_trajectory_tube_alpha, and
///   every tube has its radius and centres converted to mm doubles. `beam` is set exactly when L
///   and ego_has_body: from wristLaserPoint(ego, weaponAimOf(ego, constraint.plane), world->tick,
///   {}, its presentation) to the cast's `end` (mm doubles), in `scene.ego_colors.player`'s RGB at
///   alpha 1, `wrist_agent = ego.spawn.agent_id` (the renderer moves the start to the drawn wrist,
///   `render::wristAnchoredBeam`), `hit` = the cast's `hit`. `lasered_agent` is the cast's agent id
///   when tube (2) exists, else empty. With L false or no body: no beam, no second tube,
///   lasered_agent empty. A lasered agent equal to path_subject's id still gets its own tube.
///   `grapple_aim` is set iff ego_has_body and previewGrappleAim(*world, *map, ego,
///   held.aim_target) has a value: path_mm = the preview's path (mm doubles), path_color =
///   k_grapple_line_color's RGB at alpha 1, for every outcome. `orb` is set iff the cast's outcome
///   is k_attached: at hit.anchor with radius grappleAimOrbRadiusMm(|anchor - preview origin| in
///   mm), in k_grapple_line_color (alpha 1), opaque. k_ground and k_miss leave `orb` empty, which
///   means "would not attach" to the renderer (translucent line, X at the path's end). It is
///   independent of show_path and L.
///   `turret_beams`: one per deployable with kind k_marker_turret, hitpoints > 0 and tracked_agent
///   set (a marker with no target draws no beam), in world->deployables order, from
///   markerEmitterPoint(d) to castLaserRay(world->agents, *map, nullopt, markerEmitterPoint(d),
///   markerAimDirection(d), Marker::range, k_marker_laser_solid_step_mm).end (mm doubles), in
///   markerBeamColor(d, scene, palette); for every viewer, with or without a body. `agent_beams`:
///   one per agent of world->agents with laserShown(agent), in world->agents order, skipping the
///   ego (the agent with ego.spawn.agent_id) when ego_has_body (a bodiless viewer skips none), from
///   wristLaserPoint(agent, weaponAimOf(agent, constraint.plane), world->tick, {}, its
///   presentation) to castMarkerLaser(*world, *map, agent.spawn.agent_id, eyePoint(agent),
///   aimDirFromViewAngles(agent), k_marker_laser_range_mm).end (mm doubles), in
///   `sceneAgentColors(scene, palette, agent.spawn.agent_id, agent.spawn.team_id).player`'s RGB at
///   alpha 1, `wrist_agent = agent.spawn.agent_id`, `hit` = that cast's `hit`;
///   for every viewer, spectators included. Turret beams leave `wrist_agent` empty and `hit` false.
///   `start_mm` here is the snapshot state's wrist point, the fallback; the drawn beam starts at
///   the interpolated agent's wrist at the drawn pose time
///   (`render::wristAnchoredBeam`).
///   Tracked tubes, appended to `tubes` after (1) and (2): with `knowledge` non-null, for each
///   agent of world->agents in order with `infoFor(*knowledge, agent)->tracked`
///   (kinematics/knowledge.hpp; a teammate or the viewer, nullopt, never), that agent's
///   predictTrajectory with inferHeldControls(agent, constraint) (same start tick, constraint,
///   solids, ticks and sampling as tube (2)), in `sceneAgentColors(scene, palette,
///   agent.spawn.agent_id, agent.spawn.team_id).effect`'s RGB at k_trajectory_tube_alpha, starting
///   outside the agent's body: the leading centres closer than
///   `suit::describe(agent.spawn.suit_type).height / 2 + tube radius` to the first centre (the
///   agent's current capsule centre) are dropped, and with fewer than 2 centres left there is no
///   tube for that agent (e.g. a standing enemy). So every tracked tube shown starts at least
///   `height / 2 + tube radius` from the agent's current centre: only a predicted path that
///   leaves the agent's body gives one. In a clamped session (`constraint.clamped()`) the
///   inferred keys are the slice keys (`inferHeldControls` with that same constraint). None for
///   the agent tube (2) shows (`lasered_agent`). With null knowledge there are no tracked tubes.
///   Marker turret marks give a tube only through the knowledge (a side's mark tracks its
///   target).
[[nodiscard]] PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs,
                                                   FrameScene const& scene,
                                                   ColorPalette const& palette);

/// \brief One play frame's preview request, read straight from the published SessionView: the
///   world pieces (not yet a WorldState), the ego, its held controls and which previews are on.
struct PreviewFrame {
    TickPoint tick = tickFromNanos(0);
    GameMap const* map = nullptr;
    MovementConstraint constraint;
    bool ego_has_body = false;
    PlayerState ego;
    /// Every agent but the ego (SessionView::others).
    std::vector<PlayerState> const* others = nullptr;
    std::vector<DeployableState> const* deployables = nullptr;
    std::vector<FlagState> const* flags = nullptr;
    PlayerControls held;
    bool show_path = false;
    /// See PreviewOverlayInputs::presentation; non-owning, may be null.
    WorldPresentation const* presentation = nullptr;
    /// See PreviewOverlayInputs::knowledge; non-owning, may be null.
    TeamKnowledge const* knowledge = nullptr;
    /// The agent a spectator camera follows in first person this frame, or nullopt for none:
    ///   main.cpp passes `crosshairOwner(scene)` (app/ballistic_tilt.hpp) while
    ///   `scene.follow_active`, nullopt otherwise. When set, `grapple_aim` is this agent's instead
    ///   of the ego's (PreviewOverlayCache, `grapple_aim`).
    std::optional<std::uint64_t> first_person_follow;
};

/// \brief The world a preview runs in, rebuilt from `frame`: `tick = frame.tick`, `agents` = the
///   ego first when `frame.ego_has_body`, then `*frame.others` in order, `deployables =
///   *frame.deployables`, `flags = *frame.flags`; every other field default.
/// \pre `frame.others`, `frame.deployables` and `frame.flags` are non-null.
[[nodiscard]] WorldState previewWorld(PreviewFrame const& frame);

/// \brief main.cpp's per-frame previews: the own path tube, the own wrist-laser beam on the live
///   look, and the grapple aim help. The world's overlays (other agents' beams, turret beams,
///   tracked tubes, the lasered agent's tube) come from `OverlaysWorker`.
/// \detail `update(frame, scene, palette)` returns:
///   - Own path (tube 1, shown when `show_path` and `ego_has_body`): `buildPreviewOverlays`' tube
///     (1) for {world = previewWorld(frame), path_subject = ego, held}. It is rebuilt when shown
///     and there is no cached path, or when the tick, the colours (the RGB of
///     `scene.ego_colors.player` and `scene.ego_colors.effect` together with `palette`, compared
///     with `operator==` against the copy the cache keeps) or the held movement keys
///     (move_left/right/forward/back, jet_held, thrust_z, ski_held, attach_held; view angles, aim
///     point and tick of `held` are ignored) differ from those it was built with. A path not
///     shown this frame draws nothing; a cached path survives hidden frames only within the same
///     tick and colours. `pathBuilds()` counts the rebuilds.
///   - Own beam (shown when `laserShown(frame.ego)` and `ego_has_body`), computed on every call:
///     with `yaw = yawFromQuantum(frame.held.view_yaw)` and `pitch =
///     pitchFromQuantum(frame.held.view_pitch)`, the hit is `castMarkerLaser(previewWorld(frame),
///     *frame.map, ego id, eyePointForLook(frame.ego, yaw, pitch), aimDirFromYawPitch(yaw,
///     pitch), k_marker_laser_range_mm)`. The beam goes from `wristLaserPoint(frame.ego,
///     weaponAimOf(frame.ego, frame.constraint.plane), frame.tick, {}, its presentation)` to the
///     hit's `end` (mm doubles), in `scene.ego_colors.player`'s RGB at alpha 1, with `wrist_agent`
///     = ego id and `hit` = the hit's `hit`. `lasered_agent` = the hit's agent when it names an
///     agent of the world, else empty. With the beam hidden (below the warm-up, laser off, or no
///     body): no beam, `lasered_agent` empty, whatever the held look. `laserCasts()` counts the
///     casts (one per call with the beam shown).
///   - `grapple_aim`, every call:
///     - `frame.first_person_follow` empty: as `buildPreviewOverlays` computes it for
///       {world = previewWorld(frame), ego, ego_has_body, held} (shown iff ego_has_body and the
///       ego charges a grapple).
///     - `frame.first_person_follow` set: with `f` the first agent of
///       `previewWorld(frame).agents` whose `spawn.agent_id` equals it, `buildPreviewOverlays'`
///       `grapple_aim` for {world = previewWorld(frame), ego = f, ego_has_body = true, held =
///       default controls with `aim_target = f.live.look.aim_target`} (so its `previewGrappleAim`
///       aims at `effectiveAimTarget(f, f.live.look.aim_target)`, the point the sim launches
///       toward); empty when no agent has that id or `f` is not charging a grapple
///       (`live.arm.item != ArmItem::k_grapple` or `live.arm.charge_ns <= 0`). Independent of
///       `frame.ego_has_body`, the ego's own arm and `frame.held`.
///     `first_person_follow` changes nothing else: beam, lasered agent, path, `pathBuilds()` and
///     `laserCasts()` are as with it empty.
///   - `turret_beams` and `agent_beams` are empty, and `tubes` holds at most the own path.
///   So a held look that changes between two calls of one tick moves the beam's end, and a held
///   look equal to the ego's committed look gives `buildPreviewOverlays`' beam and
///   `lasered_agent`. Everything else in `frame` (ego state, others, constraint, map) is assumed
///   to change only with the tick.
class PreviewOverlayCache {
   public:
    /// \brief The overlays for `frame` (see the class \detail); valid until the next call.
    /// \pre `frame.map`, `frame.others`, `frame.deployables` and `frame.flags` are non-null.
    PreviewOverlays const& update(PreviewFrame const& frame, FrameScene const& scene,
                                  ColorPalette const& palette);
    /// \brief Forgets the cached path (the next shown path is rebuilt); counters are kept.
    void reset();
    /// \brief How many times the own path was rebuilt.
    [[nodiscard]] std::uint64_t pathBuilds() const { return m_path_builds; }
    /// \brief How many times the own beam was cast.
    [[nodiscard]] std::uint64_t laserCasts() const { return m_laser_casts; }

   private:
    bool m_valid = false;
    TickPoint m_tick = tickFromNanos(0);
    RenderAgentColors m_ego_colors;
    ColorPalette m_palette;
    PlayerControls m_held;
    std::optional<TrajectoryTube> m_path;
    PreviewOverlays m_overlays;
    std::uint64_t m_path_builds = 0;
    std::uint64_t m_laser_casts = 0;
};

}  // namespace unbound::app
