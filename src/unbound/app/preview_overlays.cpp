#include "src/unbound/app/preview_overlays.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/preview/grapple_aim.hpp"
#include "src/unbound/preview/marker_laser.hpp"
#include "src/unbound/preview/trajectory.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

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
                                            FrameScene const& scene, SolidSet solids) {
    if (!inputs.show_path || !inputs.path_subject.has_value()) return std::nullopt;
    return toTube(predictTrajectory(*inputs.path_subject, inputs.path_held.value_or(inputs.held),
                                    inputs.world->tick, *inputs.map, inputs.constraint, solids,
                                    k_trajectory_preview_ticks, k_trajectory_sample_ticks),
                  scene.ego_colors.effect);
}

/// \brief The presentation of `agent_id` in `inputs.presentation`, a default one when null.
AgentPresentation presentationIn(PreviewOverlayInputs const& inputs, std::uint64_t agent_id) {
    return inputs.presentation != nullptr ? presentationOf(*inputs.presentation, agent_id)
                                          : AgentPresentation{};
}

/// \brief buildPreviewOverlays' beam, tube (2) and lasered agent.
LaserPart buildLaserPart(PreviewOverlayInputs const& inputs, FrameScene const& scene,
                         SolidSet solids) {
    LaserPart part;
    if (!laserShown(inputs.ego) || !inputs.ego_has_body) return part;
    WorldState const& world = *inputs.world;
    Vec3<double> const aim_dir = aimDirFromViewAngles(inputs.ego);
    MarkerLaserHit const hit =
        castMarkerLaser(world, *inputs.map, inputs.ego.spawn.agent_id, eyePoint(inputs.ego),
                        aim_dir, k_marker_laser_range_mm);
    part.beam =
        MarkerBeam{toRenderMm(wristLaserPoint(
                       inputs.ego, weaponAimOf(inputs.ego, inputs.constraint.plane), world.tick,
                       BodyMotion{}, presentationIn(inputs, inputs.ego.spawn.agent_id))),
                   toRenderMm(hit.end),
                   RenderColor{scene.ego_colors.player.r, scene.ego_colors.player.g,
                               scene.ego_colors.player.b, 1.0f},
                   inputs.ego.spawn.agent_id, hit.hit};
    if (!hit.agent_id.has_value()) return part;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != *hit.agent_id) continue;
        part.tube = toTube(predictTrajectory(agent, inferHeldControls(agent, inputs.constraint),
                                             world.tick, *inputs.map, inputs.constraint, solids,
                                             k_trajectory_preview_ticks, k_trajectory_sample_ticks),
                           scene.ego_colors.effect);
        part.lasered_agent = agent.spawn.agent_id;
        break;
    }
    return part;
}

/// \brief The own beam along the held look and the agent it ends on.
struct LiveBeam {
    std::optional<MarkerBeam> beam;
    std::optional<std::uint64_t> lasered_agent;
};

/// \brief `PreviewOverlayCache`'s own beam: cast from the ego's eye along `inputs.held`'s view
///   angles instead of the committed look.
/// \pre the beam is shown (`laserShown(inputs.ego)` and `inputs.ego_has_body`).
LiveBeam buildLiveBeam(PreviewOverlayInputs const& inputs, FrameScene const& scene) {
    WorldState const& world = *inputs.world;
    double const yaw = yawFromQuantum(inputs.held.view_yaw);
    double const pitch = pitchFromQuantum(inputs.held.view_pitch);
    MarkerLaserHit const hit = castMarkerLaser(
        world, *inputs.map, inputs.ego.spawn.agent_id, eyePointForLook(inputs.ego, yaw, pitch),
        aimDirFromYawPitch(yaw, pitch), k_marker_laser_range_mm);
    LiveBeam out;
    out.beam =
        MarkerBeam{toRenderMm(wristLaserPoint(
                       inputs.ego, weaponAimOf(inputs.ego, inputs.constraint.plane), world.tick,
                       BodyMotion{}, presentationIn(inputs, inputs.ego.spawn.agent_id))),
                   toRenderMm(hit.end),
                   RenderColor{scene.ego_colors.player.r, scene.ego_colors.player.g,
                               scene.ego_colors.player.b, 1.0f},
                   inputs.ego.spawn.agent_id, hit.hit};
    if (hit.agent_id.has_value() &&
        std::ranges::any_of(world.agents, [&hit](PlayerState const& agent) {
            return agent.spawn.agent_id == *hit.agent_id;
        })) {
        out.lasered_agent = hit.agent_id;
    }
    return out;
}

/// \brief buildPreviewOverlays' grapple aim help, or nullopt when it is not shown.
std::optional<GrappleAimOverlay> buildGrappleAimPart(PreviewOverlayInputs const& inputs) {
    if (!inputs.ego_has_body) return std::nullopt;
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(*inputs.world, *inputs.map, inputs.ego, inputs.held.aim_target);
    if (!preview.has_value()) return std::nullopt;
    GrappleAimOverlay overlay;
    overlay.path_mm.reserve(preview->path.size());
    for (Vec3<Length> const& point : preview->path) overlay.path_mm.push_back(toRenderMm(point));
    overlay.path_color =
        RenderColor{k_grapple_line_color.r, k_grapple_line_color.g, k_grapple_line_color.b, 1.0f};
    GrappleCastOutcome const outcome = preview->hit.outcome;
    if (outcome == GrappleCastOutcome::k_miss) return overlay;
    Vec3d const anchor_mm = toRenderMm(toLength(preview->hit.anchor));
    Vec3d const origin_mm = toRenderMm(preview->origin);
    Vec3d const offset{anchor_mm.x - origin_mm.x, anchor_mm.y - origin_mm.y,
                       anchor_mm.z - origin_mm.z};
    double const distance_mm =
        std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
    bool const attached = outcome == GrappleCastOutcome::k_attached;
    SDL_FColor const color = attached ? k_grapple_line_color : render::k_grapple_aim_ground_color;
    overlay.orb = GrappleAimOverlay::Orb{
        anchor_mm, grappleAimOrbRadiusMm(distance_mm),
        RenderColor{color.r, color.g, color.b, attached ? 1.0f : color.a}, attached};
    return overlay;
}

/// \brief The marker part of buildPreviewOverlays: one beam per live marker turret, the other
///   agents' wrist laser beams and the marker tubes, each with the id of the agent it predicts.
struct MarkerPart {
    std::vector<MarkerBeam> beams;
    std::vector<MarkerBeam> agent_beams;
    std::vector<std::pair<std::uint64_t, TrajectoryTube>> tubes;
};

/// \brief Whether `knowledge` reads `agent` as tracked.
bool isTracked(TeamKnowledge const& knowledge, PlayerState const& agent) {
    std::optional<AgentInfo> const info = infoFor(knowledge, agent);
    return info.has_value() && info->tracked;
}

/// \brief buildPreviewOverlays' turret beams and tracked tubes, before the tube of the lasered
///   agent is dropped.
// ISSUE 26-10-21-12 World overlay geometry exists twice
MarkerPart buildMarkerPart(PreviewOverlayInputs const& inputs, FrameScene const& scene,
                           ColorPalette const& palette, SolidSet solids) {
    MarkerPart part;
    WorldState const& world = *inputs.world;
    double const range_mm =
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->range.numerical_value_in(mm);
    for (PlayerState const& agent : world.agents) {
        if (inputs.ego_has_body && agent.spawn.agent_id == inputs.ego.spawn.agent_id) continue;
        if (!laserShown(agent)) continue;
        MarkerLaserHit const hit =
            castMarkerLaser(world, *inputs.map, agent.spawn.agent_id, eyePoint(agent),
                            aimDirFromViewAngles(agent), k_marker_laser_range_mm);
        RenderColor const color =
            sceneAgentColors(scene, palette, agent.spawn.agent_id, agent.spawn.team_id).player;
        part.agent_beams.push_back(MarkerBeam{
            toRenderMm(wristLaserPoint(agent, weaponAimOf(agent, inputs.constraint.plane),
                                       world.tick, BodyMotion{},
                                       presentationIn(inputs, agent.spawn.agent_id))),
            toRenderMm(hit.end), RenderColor{color.r, color.g, color.b, 1.0f}, agent.spawn.agent_id,
            hit.hit});
    }
    for (DeployableState const& turret : world.deployables) {
        if (turret.spawn.kind != DeployableKind::k_marker_turret || turret.live.hitpoints <= 0)
            continue;
        RenderColor const color = markerBeamColor(turret, scene, palette);
        if (turret.live.tracked_agent.has_value()) {
            Vec3<Length> const emitter = markerEmitterPoint(turret);
            LaserRayHit const hit =
                // ISSUE 26-09-28-00 Fix trajectory preview beam visibility, seams and test gaps
                castLaserRay(world.agents, *inputs.map, std::nullopt, emitter,
                             markerAimDirection(turret), range_mm, k_marker_laser_solid_step_mm);
            part.beams.push_back(MarkerBeam{toRenderMm(emitter), toRenderMm(hit.end), color});
        }
    }
    if (inputs.knowledge == nullptr) return part;
    for (PlayerState const& agent : world.agents) {
        if (!isTracked(*inputs.knowledge, agent)) continue;
        TrajectoryPreview path = predictTrajectory(
            agent, inferHeldControls(agent, inputs.constraint), world.tick, *inputs.map,
            inputs.constraint, solids, k_trajectory_preview_ticks, k_trajectory_sample_ticks);
        Length const clearance = suit::describe(agent.spawn.suit_type).height * 0.5 + path.radius;
        Vec3<Length> const start = path.centers.front();
        auto const first_clear = std::ranges::find_if(
            path.centers,
            [&](Vec3<Length> const& center) { return magnitude(center - start) >= clearance; });
        if (std::distance(first_clear, path.centers.end()) < 2) continue;
        path.centers.erase(path.centers.begin(), first_clear);
        RenderColor const color =
            sceneAgentColors(scene, palette, agent.spawn.agent_id, agent.spawn.team_id).effect;
        part.tubes.emplace_back(agent.spawn.agent_id, toTube(path, color));
    }
    return part;
}

/// \brief Appends `tubes` to `out`, skipping the one predicting `lasered_agent`.
void appendMarkerTubes(std::vector<TrajectoryTube>& out,
                       std::vector<std::pair<std::uint64_t, TrajectoryTube>> const& tubes,
                       std::optional<std::uint64_t> lasered_agent) {
    for (auto const& [agent_id, tube] : tubes) {
        if (lasered_agent.has_value() && *lasered_agent == agent_id) continue;
        out.push_back(tube);
    }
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

/// \brief Whether `a` and `b` have the same player and effect RGB.
bool sameEgoColors(RenderAgentColors const& a, RenderAgentColors const& b) {
    return sameRgb(a.player, b.player) && sameRgb(a.effect, b.effect);
}

}  // namespace

bool anyLaserShown(WorldState const& world) {
    return std::ranges::any_of(world.agents,
                               [](PlayerState const& agent) { return laserShown(agent); });
}

RenderColor markerBeamColor(std::uint64_t owner, std::uint8_t team_id, FrameScene const& scene,
                            ColorPalette const& palette) {
    RenderColor const color = sceneAgentColors(scene, palette, owner, team_id).player;
    return RenderColor{color.r, color.g, color.b, 1.0f};
}

RenderColor markerBeamColor(DeployableState const& turret, FrameScene const& scene,
                            ColorPalette const& palette) {
    return markerBeamColor(turret.spawn.owner, turret.spawn.team_id, scene, palette);
}

PreviewOverlays buildPreviewOverlays(PreviewOverlayInputs const& inputs, FrameScene const& scene,
                                     ColorPalette const& palette) {
    PreviewOverlays out;
    out.grapple_aim = buildGrappleAimPart(inputs);
    std::vector<StructurePrimitive> const deployable_solids =
        deployableSolids(inputs.world->deployables);
    SolidSet const solids{*inputs.map, deployable_solids};
    if (std::optional<TrajectoryTube> path = buildPathPart(inputs, scene, solids)) {
        out.tubes.push_back(std::move(*path));
    }
    LaserPart laser = buildLaserPart(inputs, scene, solids);
    out.beam = laser.beam;
    if (laser.tube.has_value()) out.tubes.push_back(std::move(*laser.tube));
    out.lasered_agent = laser.lasered_agent;
    MarkerPart marker = buildMarkerPart(inputs, scene, palette, solids);
    out.turret_beams = std::move(marker.beams);
    out.agent_beams = std::move(marker.agent_beams);
    appendMarkerTubes(out.tubes, marker.tubes, out.lasered_agent);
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

PreviewOverlays const& PreviewOverlayCache::update(PreviewFrame const& frame,
                                                   FrameScene const& scene,
                                                   ColorPalette const& palette) {
    bool const want_path = frame.show_path && frame.ego_has_body;
    bool const want_laser = laserShown(frame.ego) && frame.ego_has_body;
    bool const same_tick = m_valid && m_tick == frame.tick;
    bool const same_palette = m_valid && m_palette == palette;
    bool const same_color =
        m_valid && same_palette && sameEgoColors(m_ego_colors, scene.ego_colors);
    bool const path_stale = want_path && !(same_tick && same_color && m_path.has_value() &&
                                           sameMovementKeys(m_held, frame.held));
    bool const want_grapple_aim = frame.ego_has_body &&
                                  frame.ego.live.arm.item == ArmItem::k_grapple &&
                                  frame.ego.live.arm.charge_ns > 0 * ns;
    m_overlays = PreviewOverlays{};
    if (path_stale || want_laser || want_grapple_aim) {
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
        inputs.presentation = frame.presentation;
        if (want_grapple_aim) m_overlays.grapple_aim = buildGrappleAimPart(inputs);
        if (path_stale) {
            std::vector<StructurePrimitive> const deployable_solids =
                deployableSolids(world.deployables);
            SolidSet const solids{*frame.map, deployable_solids};
            m_path = buildPathPart(inputs, scene, solids);
            ++m_path_builds;
        }
        if (want_laser) {
            LiveBeam beam = buildLiveBeam(inputs, scene);
            m_overlays.beam = beam.beam;
            m_overlays.lasered_agent = beam.lasered_agent;
            ++m_laser_casts;
        }
    }
    if ((!same_tick || !same_color) && !path_stale) m_path.reset();
    m_valid = true;
    m_tick = frame.tick;
    m_ego_colors = scene.ego_colors;
    if (!same_palette) m_palette = palette;
    if (path_stale) m_held = frame.held;
    if (want_path && m_path.has_value()) m_overlays.tubes.push_back(*m_path);
    return m_overlays;
}

void PreviewOverlayCache::reset() {
    m_valid = false;
    m_path.reset();
    m_overlays = PreviewOverlays{};
}

}  // namespace unbound::app
