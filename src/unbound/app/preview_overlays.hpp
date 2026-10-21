#pragma once

#include <cstdint>
#include <optional>
#include <utility>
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
    /// The controls the ego (or, in the scene viewer, the predicted agent) holds this frame.
    PlayerControls held;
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
///   (1) when show_path and path_subject is set, predictTrajectory(*path_subject, held,
///   world->tick, *map, constraint, worldSolids(*map, world->deployables),
///   k_trajectory_preview_ticks, k_trajectory_sample_ticks);
///   Let `L = laserShown(ego)` (kinematics/wrist_laser.hpp: V held, or the large weapon drawn and
///   not latched off, for at least the 100 ms warm-up -- the predicted ego's own state, never the
///   local key, so a tap shorter than the warm-up never shows a beam).
///   (2) when L, ego_has_body and castMarkerLaser(*world, *map, ego.spawn.agent_id,
///   eyePoint(ego), aimDirFromViewAngles(ego), k_marker_laser_range_mm) ends on an agent that
///   is in world->agents, that agent's predictTrajectory with
///   inferHeldControls(agent, constraint) (a grounded runner is assumed to keep running), same
///   start tick, constraint, solids, ticks and sampling.
///   Tubes (1) and (2) use `scene.ego_colors.effect`'s RGB with alpha k_trajectory_tube_alpha, and
///   every tube has its radius and centres converted to mm doubles. `beam` is set exactly when L
///   and ego_has_body: from wristLaserPoint(ego, weaponAimOf(ego), world->tick, {}, its
///   presentation) to the cast's `end` (mm doubles), in `scene.ego_colors.player`'s RGB at alpha 1,
///   `wrist_agent = ego.spawn.agent_id` (the renderer moves the start to the drawn wrist,
///   `render::wristAnchoredBeam`). `lasered_agent` is the cast's agent id when tube (2) exists,
///   else empty. With L false or no body: no beam, no second tube, lasered_agent empty. A lasered
///   agent equal to path_subject's id still gets its own tube. `grapple_aim` is set iff
///   ego_has_body and previewGrappleAim(*world, *map, ego, held.aim_target) has a value: origin_mm
///   and range_mm from it (mm doubles), shell_color = k_grapple_line_color's RGB at
///   k_grapple_aim_shell_alpha. Its orb, by the cast's outcome: k_attached, at hit.anchor with
///   radius grappleAimOrbRadiusMm(|anchor - origin| in mm), in k_grapple_line_color (alpha 1),
///   opaque; k_ground, at hit.anchor with the same radius rule, in k_grapple_aim_ground_color, not
///   opaque; k_miss, no orb. It is independent of show_path and L. `turret_beams`: one per
///   deployable with kind k_marker_turret, hitpoints > 0 and tracked_agent set (a marker with no
///   target draws no beam), in world->deployables order, from markerEmitterPoint(d) to
///   castLaserRay(world->agents, *map, nullopt, markerEmitterPoint(d), markerAimDirection(d),
///   Marker::range, k_marker_laser_solid_step_mm).end (mm doubles), in markerBeamColor(d, scene,
///   palette); for every viewer, with or without a body. `agent_beams`: one per agent of
///   world->agents with laserShown(agent), in world->agents order, skipping the ego (the agent with
///   ego.spawn.agent_id) when ego_has_body (a bodiless viewer skips none), from
///   wristLaserPoint(agent, weaponAimOf(agent), world->tick, {}, its presentation) to
///   castMarkerLaser(*world, *map, agent.spawn.agent_id, eyePoint(agent),
///   aimDirFromViewAngles(agent), k_marker_laser_range_mm).end (mm doubles), in
///   `sceneAgentColors(scene, palette, agent.spawn.agent_id, agent.spawn.team_id).player`'s RGB at
///   alpha 1, `wrist_agent = agent.spawn.agent_id`;
///   for every viewer, spectators included. Turret beams leave `wrist_agent` empty. `start_mm` here
///   is the snapshot state's wrist point, the fallback; the drawn beam starts at the interpolated
///   agent's wrist at the drawn pose time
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
///   tube for that agent (e.g. a standing enemy). None for the agent tube (2) shows
///   (`lasered_agent`). With null knowledge there are no tracked tubes. Marker turret marks give a
///   tube only through the knowledge (a side's mark tracks its target).
/// \todo ISSUE 26-09-30-31 Ground-target prediction jet inference and overlay test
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
};

/// \brief The world a preview runs in, rebuilt from `frame`: `tick = frame.tick`, `agents` = the
///   ego first when `frame.ego_has_body`, then `*frame.others` in order, `deployables =
///   *frame.deployables`, `flags = *frame.flags`; every other field default.
/// \pre `frame.others`, `frame.deployables` and `frame.flags` are non-null.
[[nodiscard]] WorldState previewWorld(PreviewFrame const& frame);

/// \brief main.cpp's per-frame preview state: rebuilds each preview part only when its inputs
///   change, so predictTrajectory runs at most once per shown path per world tick while the held
///   keys stay unchanged.
/// \detail `update` answers what `buildPreviewOverlays` would for the inputs {world =
///   previewWorld(frame), map, constraint, ego_has_body, ego, held, path_subject = ego,
///   show_path, presentation, knowledge} with `scene` and `palette`, but from cached
///   parts. "The colours" below are the RGB of `scene.ego_colors.player` and
///   `scene.ego_colors.effect` together with `palette` (compared with `operator==` against the
///   copy the cache keeps of the palette it last built with). Rebuild rules:
///   - the own path (tube 1, shown when show_path and ego_has_body) is rebuilt when it is shown
///     and there is no cached path, or the tick, the colours or the held movement keys
///     (move_left/right/forward/back, jet_held, thrust_z, ski_held, attach_held; view angles, aim
///     point and tick of `held` are ignored) differ from those it was built with;
///   - the laser part (beam, lasered agent and its tube, shown when `laserShown(ego)` and
///     ego_has_body) is
///     rebuilt when it is shown and there is none cached, or the tick or the colours changed since
///     it was built; a change of the held keys alone never rebuilds it.
///   A part not shown this frame is not built and draws nothing; a cached part survives hidden
///   frames only within the same tick and colour. Everything else in `frame` (ego state, others,
///   constraint, map, knowledge) is assumed to change only with the tick.
///   `pathBuilds()`/`laserBuilds()` count the rebuilds since construction.
///   - the marker part (turret_beams, agent_beams and the tracked tubes, always shown) is rebuilt
///     when the tick or the palette changes or it has not been built yet; a change of anything
///     else within a tick (the ego colours, keys, knowledge, the scene's agent colours) never
///     rebuilds it. Its tubes are built for every tracked agent and the one for
///     the agent the shown laser part tubes (`lasered_agent`) is dropped when the overlays are
///     assembled. `markerBuilds()` counts its rebuilds.
///   `grapple_aim` is never cached: every update call computes it as buildPreviewOverlays does
///   (shown iff ego_has_body and the ego charges a grapple).
/// \todo ISSUE 26-10-21-03 Laser previews and ballistic tilt cost ~140 ms per frame with many
/// lasers
class PreviewOverlayCache {
   public:
    /// \brief The overlays for `frame` (see the class \detail); valid until the next call.
    /// \pre `frame.map`, `frame.others`, `frame.deployables` and `frame.flags` are non-null.
    PreviewOverlays const& update(PreviewFrame const& frame, FrameScene const& scene,
                                  ColorPalette const& palette);
    /// \brief Forgets every cached part (the next shown part is rebuilt); counters are kept.
    void reset();
    /// \brief How many times the own path was rebuilt.
    [[nodiscard]] std::uint64_t pathBuilds() const { return m_path_builds; }
    /// \brief How many times the laser part was rebuilt.
    [[nodiscard]] std::uint64_t laserBuilds() const { return m_laser_builds; }
    /// \brief How many times the marker part was rebuilt.
    [[nodiscard]] std::uint64_t markerBuilds() const { return m_marker_builds; }

   private:
    bool m_valid = false;
    TickPoint m_tick = tickFromNanos(0);
    RenderAgentColors m_ego_colors;
    ColorPalette m_palette;
    PlayerControls m_held;
    std::optional<TrajectoryTube> m_path;
    bool m_laser_built = false;
    std::optional<MarkerBeam> m_beam;
    std::optional<TrajectoryTube> m_laser_tube;
    std::optional<std::uint64_t> m_lasered_agent;
    bool m_marker_built = false;
    TickPoint m_marker_tick = tickFromNanos(0);
    std::vector<MarkerBeam> m_turret_beams;
    std::vector<MarkerBeam> m_agent_beams;
    std::vector<std::pair<std::uint64_t, TrajectoryTube>> m_marker_tubes;
    PreviewOverlays m_overlays;
    std::uint64_t m_path_builds = 0;
    std::uint64_t m_laser_builds = 0;
    std::uint64_t m_marker_builds = 0;
};

}  // namespace unbound::app
