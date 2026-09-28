#include "src/unbound/app/preview_overlays.hpp"

#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/preview/grapple_aim.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/game/arm_item.hpp"

namespace unbound::app {
namespace {

/// \brief `v` as render mm doubles.
Vec3d toRenderMm(Vec3<Length> const& v) {
    return Vec3d{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                 v.z.numerical_value_in(mm)};
}

/// \brief `path` as a tube in `color`'s RGB at the tube alpha.
TrajectoryTube toTube(TrajectoryPreview const& path, RenderColor color) {
    TrajectoryTube tube;
    tube.centers_mm.reserve(path.centers.size());
    for (Vec3<Length> const& center : path.centers) tube.centers_mm.push_back(toRenderMm(center));
    tube.radius_mm = path.radius.numerical_value_in(mm);
    tube.color = RenderColor{color.r, color.g, color.b, render::k_trajectory_tube_alpha};
    return tube;
}

}  // namespace

namespace {

/// \brief The laser part of buildPreviewOverlays: beam, lasered agent and its tube.
struct LaserPart {
    std::optional<MarkerBeam> beam;
    std::optional<TrajectoryTube> tube;
    std::optional<std::uint64_t> lasered_agent;
};

/// \brief buildPreviewOverlays' tube (1), or nullopt when it is not shown.
std::optional<TrajectoryTube> buildPathPart(PreviewOverlayInputs const& inputs,
                                            std::span<StructurePrimitive const> solids) {
    if (!inputs.show_path || !inputs.path_subject.has_value()) return std::nullopt;
    return toTube(predictTrajectory(*inputs.path_subject, inputs.held, inputs.world->tick,
                                    *inputs.map, inputs.constraint, solids,
                                    k_trajectory_preview_ticks, k_trajectory_sample_ticks),
                  inputs.effect_color);
}

/// \brief buildPreviewOverlays' beam, tube (2) and lasered agent.
LaserPart buildLaserPart(PreviewOverlayInputs const& inputs,
                         std::span<StructurePrimitive const> solids) {
    LaserPart part;
    if (!inputs.laser_on || !inputs.ego_has_body) return part;
    WorldState const& world = *inputs.world;
    Vec3<double> const aim_dir = aimDirFromViewAngles(inputs.ego);
    MarkerLaserHit const hit =
        castMarkerLaser(world, *inputs.map, inputs.ego.agent_id, eyePoint(inputs.ego), aim_dir,
                        k_marker_laser_range_mm);
    part.beam = MarkerBeam{
        toRenderMm(markerLaserOrigin(inputs.ego, aim_dir)), toRenderMm(hit.end),
        RenderColor{inputs.effect_color.r, inputs.effect_color.g, inputs.effect_color.b, 1.0f}};
    if (!hit.agent_id.has_value()) return part;
    for (PlayerState const& agent : world.agents) {
        if (agent.agent_id != *hit.agent_id) continue;
        part.tube = toTube(predictTrajectory(agent, inferHeldControls(agent), world.tick,
                                             *inputs.map, inputs.constraint, solids,
                                             k_trajectory_preview_ticks, k_trajectory_sample_ticks),
                           inputs.effect_color);
        part.lasered_agent = agent.agent_id;
        break;
    }
    return part;
}

/// \brief buildPreviewOverlays' grapple aim help, or nullopt when it is not shown.
std::optional<GrappleAimOverlay> buildGrappleAimPart(PreviewOverlayInputs const& inputs) {
    if (!inputs.ego_has_body) return std::nullopt;
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(*inputs.world, *inputs.map, inputs.ego, inputs.held.aim_target);
    if (!preview.has_value()) return std::nullopt;
    GrappleAimOverlay overlay;
    overlay.origin_mm = toRenderMm(preview->origin);
    overlay.range_mm = preview->range.numerical_value_in(mm);
    overlay.shell_color = RenderColor{k_grapple_line_color.r, k_grapple_line_color.g,
                                      k_grapple_line_color.b, render::k_grapple_aim_shell_alpha};
    GrappleCastOutcome const outcome = preview->hit.outcome;
    if (outcome == GrappleCastOutcome::k_miss) return overlay;
    Vec3d const anchor_mm = toRenderMm(toLength(preview->hit.anchor));
    Vec3d const offset{anchor_mm.x - overlay.origin_mm.x, anchor_mm.y - overlay.origin_mm.y,
                       anchor_mm.z - overlay.origin_mm.z};
    double const distance_mm =
        std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
    bool const attached = outcome == GrappleCastOutcome::k_attached;
    SDL_FColor const color = attached ? k_grapple_line_color : render::k_grapple_aim_ground_color;
    overlay.orb = GrappleAimOverlay::Orb{
        anchor_mm, grappleAimOrbRadiusMm(distance_mm),
        RenderColor{color.r, color.g, color.b, attached ? 1.0f : color.a}, attached};
    return overlay;
}

/// \brief Whether `a` and `b` hold the same movement keys (every field but tick, view and aim).
bool sameMovementKeys(PlayerControls const& a, PlayerControls const& b) {
    return a.move_left == b.move_left && a.move_right == b.move_right &&
           a.move_forward == b.move_forward && a.move_back == b.move_back &&
           a.jet_held == b.jet_held && a.thrust_z == b.thrust_z && a.ski_held == b.ski_held &&
           a.attach_held == b.attach_held;
}

/// \brief Whether `a` and `b` have the same RGB.
bool sameRgb(RenderColor a, RenderColor b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

}  // namespace

PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs) {
    PreviewOverlays out;
    out.grapple_aim = buildGrappleAimPart(inputs);
    bool const want_laser = inputs.laser_on && inputs.ego_has_body;
    bool const want_path = inputs.show_path && inputs.path_subject.has_value();
    if (!want_laser && !want_path) return out;
    std::vector<StructurePrimitive> const solids =
        worldSolids(*inputs.map, inputs.world->deployables);
    if (std::optional<TrajectoryTube> path = buildPathPart(inputs, solids)) {
        out.tubes.push_back(std::move(*path));
    }
    LaserPart laser = buildLaserPart(inputs, solids);
    out.beam = laser.beam;
    if (laser.tube.has_value()) out.tubes.push_back(std::move(*laser.tube));
    out.lasered_agent = laser.lasered_agent;
    return out;
}

WorldState previewWorld(PreviewFrame const& frame) {
    WorldState world;
    world.tick = frame.tick;
    world.agents.reserve(frame.others->size() + 1);
    if (frame.ego_has_body) world.agents.push_back(frame.ego);
    world.agents.insert(world.agents.end(), frame.others->begin(), frame.others->end());
    world.deployables = *frame.deployables;
    world.flags = *frame.flags;
    return world;
}

PreviewOverlays const& PreviewOverlayCache::update(PreviewFrame const& frame) {
    bool const want_path = frame.show_path && frame.ego_has_body;
    bool const want_laser = frame.laser_on && frame.ego_has_body;
    bool const same_tick = m_valid && m_tick == frame.tick;
    bool const same_color = m_valid && sameRgb(m_effect_color, frame.effect_color);
    bool const path_stale = want_path && !(same_tick && same_color && m_path.has_value() &&
                                           sameMovementKeys(m_held, frame.held));
    bool const laser_stale = want_laser && !(same_tick && same_color && m_laser_built);
    bool const want_grapple_aim = frame.ego_has_body && frame.ego.arm.item == ArmItem::k_grapple &&
                                  frame.ego.arm.charge_ns > 0 * ns;
    std::optional<GrappleAimOverlay> grapple_aim;
    if (path_stale || laser_stale || want_grapple_aim) {
        WorldState const world = previewWorld(frame);
        PreviewOverlayInputs inputs;
        inputs.world = &world;
        inputs.map = frame.map;
        inputs.constraint = frame.constraint;
        inputs.ego_has_body = frame.ego_has_body;
        inputs.ego = frame.ego;
        inputs.held = frame.held;
        inputs.path_subject = frame.ego;
        inputs.show_path = true;
        inputs.laser_on = true;
        inputs.effect_color = frame.effect_color;
        if (want_grapple_aim) grapple_aim = buildGrappleAimPart(inputs);
        std::vector<StructurePrimitive> const solids = worldSolids(*frame.map, world.deployables);
        if (path_stale) {
            m_path = buildPathPart(inputs, solids);
            ++m_path_builds;
        }
        if (laser_stale) {
            LaserPart laser = buildLaserPart(inputs, solids);
            m_beam = laser.beam;
            m_laser_tube = std::move(laser.tube);
            m_lasered_agent = laser.lasered_agent;
            m_laser_built = true;
            ++m_laser_builds;
        }
    }
    if (!same_tick || !same_color) {
        if (!path_stale) m_path.reset();
        if (!laser_stale) m_laser_built = false;
    }
    m_valid = true;
    m_tick = frame.tick;
    m_effect_color = frame.effect_color;
    if (path_stale) m_held = frame.held;
    m_overlays = PreviewOverlays{};
    m_overlays.grapple_aim = grapple_aim;
    if (want_path && m_path.has_value()) m_overlays.tubes.push_back(*m_path);
    if (want_laser && m_laser_built) {
        m_overlays.beam = m_beam;
        if (m_laser_tube.has_value()) m_overlays.tubes.push_back(*m_laser_tube);
        m_overlays.lasered_agent = m_lasered_agent;
    }
    return m_overlays;
}

void PreviewOverlayCache::reset() {
    m_valid = false;
    m_path.reset();
    m_laser_built = false;
    m_overlays = PreviewOverlays{};
}

}  // namespace unbound::app
