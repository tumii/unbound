/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_ENTITY_EFFECTS_HPP
#define UNBOUND_APP_ENTITY_EFFECTS_HPP

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/entity_renderer.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/hover_mine_pose.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/seat_carry.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "src/unbound/render/tube_skin.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
struct GameMap;
}  // namespace unbound

// Per-agent 3D entity-pass effects submitted CPU-side each frame: the ski
// dish under the feet and the modelled thrusters (bodies, outlets, flames, dash
// flash, backfire). Both read a snapshot's PlayerState and push spheres/cones
// into the entity renderer; drawn only while the respective flag is set. Pure
// presentation, no history buffer.
namespace unbound::render {

/// \brief The poses every draw of one suit shares in one frame, solved once: the torso skeleton,
///   the human arms and the weapon boxes.
struct SuitPoseFrame {
    unbound::SkeletonPose torso;
    unbound::HumanArmPoses arms;
    std::array<std::optional<unbound::WeaponBoxPose>, unbound::k_inventory_slot_count> weapon_boxes;
};

/// \brief The shared poses of `state` drawn at `now` with `aim`, `motion` and `presentation`.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`; every field of
///   `motion` finite (as `humanArmPoses` and `weaponBoxPoses`).
/// \detail `torso = torsoSkeletonPose(state, aim.frame, motion)`, `arms = humanArmPoses(state,
///   aim, now, motion, presentation)`, `weapon_boxes = weaponBoxPoses(state, aim, now, motion,
///   presentation)`, each bit for bit. Pure: equal arguments give equal frames.
[[nodiscard]] SuitPoseFrame suitPoseFrame(unbound::PlayerState const& state,
                                          unbound::AgentPresentation const& presentation,
                                          unbound::WeaponAim const& aim, unbound::TickPoint now,
                                          unbound::BodyMotion const& motion);

/// \brief The protector turret's drawn dome radius: `weapon::Protector::radius`, the number the
///   physics solid uses.
inline constexpr double k_protector_dome_radius_mm =
    toMillimetersF64(weapon::k_protector_spec.radius);

/// \brief Half the protector's drawn tower height (`weapon::Protector::tower_height / 2`); the
///   dome sits above the tower, centred on the turret's centre.
inline constexpr double k_turret_tower_half_height_mm =
    toMillimetersF64(weapon::k_protector_spec.tower_height) * 0.5;

/// \brief The protector barrel's drawn radius. Thick enough to read at 20-30 m; presentation
///   only, not tied to the muzzle spawn point `weapon::Protector::muzzle` uses for the round.
inline constexpr double k_protector_barrel_radius_mm = 90.0;

/// \brief How deep the protector barrel sinks into the dome for a solid mount; it protrudes about
///   one dome radius past the dome's silhouette.
inline constexpr double k_protector_barrel_embed_mm = 200.0;

/// \brief The barrel's start and end along its axis from the turret's centre, and its centre
///   offset and half length derived from them.
inline constexpr double k_protector_barrel_start_mm =
    k_protector_dome_radius_mm - k_protector_barrel_embed_mm;
inline constexpr double k_protector_barrel_end_mm = 2.0 * k_protector_dome_radius_mm;
inline constexpr double k_protector_barrel_offset_mm =
    (k_protector_barrel_start_mm + k_protector_barrel_end_mm) * 0.5;
inline constexpr double k_protector_barrel_half_length_mm =
    (k_protector_barrel_end_mm - k_protector_barrel_start_mm) * 0.5;

/// \brief Where one suit's arm meshes (`armMeshSet`, render/arm_mesh.hpp) sit among the
///   `EntityRenderer` extra meshes: `segments` pairs a drawn segment length (mm) with its mesh
///   index, `balls` a ball radius (mm), `blocks` a block's half extents (mm, x right, y up, z
///   forward).
struct ArmMeshIndices {
    std::vector<std::pair<double, std::size_t>> segments;
    std::vector<std::pair<double, std::size_t>> balls;
    std::vector<std::pair<std::array<double, 3>, std::size_t>> blocks;
};

/// \brief Which `EntityRenderer` extra mesh draws each body part with `SuitModel::k_mesh`:
///   `base_mesh[s][i]` the base layer of part `i` of `suitBody(suit)` (`buildSuitMeshes`,
///   render/suit_mesh.hpp), `s` the suit's `SuitType` value; `armor_mesh[s][i]` its armour layer,
///   empty when the part has none; `shell_mesh[s][i]` its translucent shell layer, empty when it
///   has none; `hand_mesh[s][p]` the mesh-mode hand box `p`
///   (`buildHandPartMesh`, render/anatomy_mesh.hpp), both hands; `mannequin_mesh[s][i]` the
///   mid-detail mannequin mesh of that part (`buildMannequinMeshes`, render/mannequin_mesh.hpp),
///   drawn with `SuitModel::k_body`; `pod_mesh[s]` the `buildThrusterOrb` of suit `s`'s orb radius;
///   `clearance[s][n]`, `buildThrusterClearance(s, n, k_thruster_flame_length_mm)`
///   (animation/thruster_firing.hpp), the table of tuck step `n`. The 3D backend fills it when it
///   hands every suit's meshes (render/suit_mesh.hpp) to its `EntityRenderer`, and builds the
///   clearance tables once beside them. `arm[s]` finds suit `s`'s arm meshes (`armMeshSet`,
///   render/arm_mesh.hpp). `optics_mesh[s]`: the glowing helmet parts of suit `s` in this table's
///   faction style
///   (`buildHelmetStyleMeshes(suit, factionStyle(faction).mesh.helmet).optics`), empty when that
///   style has none (then the optics are the spheres of `eyeOrbPosesOn`).
///   `faction`: the faction whose body meshes `base_mesh`, `armor_mesh`, `shell_mesh` and
///   `optics_mesh` hold (built by `buildSuitMeshes(suit, factionStyle(faction).mesh)`); every other
///   member is the same for every faction.
struct SuitMeshTable {
    static constexpr std::size_t k_suits =
        static_cast<std::size_t>(unbound::suit::SuitType::k_count);
    std::array<std::array<std::size_t, unbound::k_body_part_max>, k_suits> base_mesh{};
    std::array<std::array<std::optional<std::size_t>, unbound::k_body_part_max>, k_suits>
        armor_mesh{};
    std::array<std::array<std::optional<std::size_t>, unbound::k_body_part_max>, k_suits>
        shell_mesh{};
    std::array<std::optional<std::size_t>, k_suits> optics_mesh{};
    std::array<std::array<std::size_t, unbound::k_hand_part_count>, k_suits> hand_mesh{};
    std::array<std::array<std::size_t, unbound::k_body_part_max>, k_suits> mannequin_mesh{};
    std::array<std::size_t, k_suits> pod_mesh{};
    std::array<std::array<unbound::ThrusterClearance, unbound::k_thruster_tuck_steps>, k_suits>
        clearance{};
    std::array<ArmMeshIndices, k_suits> arm{};
    Faction faction = Faction::k_merc;
};

/// \brief One rigid mesh draw of a mesh-mode suit: uploaded mesh `mesh` on the world frame
///   `origin`, `right`, `up`, `forward` (axes unit, orthogonal, `up == cross(right, forward)`).
///   `skin`: for a part's base and armour draws `drawPatternOf(factionStyle(meshes.faction).mesh.
///   skin)` when the armour layer is drawn, `SkinPattern::k_none` when it is not (the pattern is
///   part of the armour look); `k_none` for every hand draw, `k_milk_shell` for every shell draw.
///   `translucent`: the draw is a part's shell layer, drawn with `addTranslucentRigidMesh` at
///   `k_core_dome_alpha`; false for every other draw. `glow_share`: the share of the suit glow the
///   draw takes: `k_core_dome_glow_share` for a translucent draw, 1 for every other draw.
///   `carry`: for a `k_pelvis` draw of `suitMeshDraws` (base, armour and shell), the
///   `seatCarryFrames(suit, poses)` of the posed parts, and the draw goes through
///   `addBlendedRigidMesh` (`addTranslucentBlendedRigidMesh` when translucent); empty for every
///   other draw.
struct SuitMeshDraw {
    std::size_t mesh = 0;
    unbound::Vec3<unbound::Length> origin{};
    unbound::Vec3<double> right{};
    unbound::Vec3<double> up{};
    unbound::Vec3<double> forward{};
    unbound::render3d::SkinPattern skin = unbound::render3d::SkinPattern::k_none;
    bool translucent = false;
    float glow_share = 1.0f;
    std::optional<unbound::render3d::SeatCarry> carry;
};

/// \brief Which draws `suitMeshDraws` makes: the whole suit, the first-person arms, or the
///   first-person body (the whole suit without head and jaw).
enum class SuitMeshScope : std::uint8_t { k_whole, k_first_person_arms, k_first_person_body };

/// \brief The mesh-mode draws of `state`'s suit, in draw order. `k_whole`: for every part `i` of
///   `posedBodyPartPoses(state, aim, now, motion)` in part order except the two `k_hand` parts,
///   `base_mesh[s][i]` on the part's posed bone frame (`frame_origin`, `frame_right`, `frame_up`,
///   `frame_forward`), then, when `armor` and `armor_mesh[s][i]` has a value, that mesh on the same
///   frame, both with the `SuitMeshDraw::skin` of the rule there, then, when `armor` and
///   `shell_mesh[s][i]` has a value, that mesh on the same frame with `translucent` true and `skin`
///   `k_milk_shell`; then the left hand's seven boxes
///   in `HandPart` order, then the right hand's, each `hand_mesh[s][p]` on its box of
///   `humanHandPoses(state, aim, now, motion)` (origin the box centre, axes the box's `right`,
///   `up`, `forward`; `skin` `k_none`).
///   `k_first_person_arms`: the same rule restricted to the `k_shoulder_joint`, `k_upper_arm`,
///   `k_elbow_joint` and `k_forearm` parts (both sides, base, armour and shell), then the two
///   hands. `k_first_person_body`: the `k_whole` list without the draws on the `k_head` and `k_jaw`
///   parts (base, armour and shell), in the same order, hands included; every other part, the
///   backpack included, draws as in `k_whole`. `s` is
///   `state.spawn.suit_type`. No draw uses a `k_hand` base mesh. Every draw on the `k_pelvis` part
///   (base, armour and shell) has `carry` = `seatCarryFrames(s, poses)` of the same posed parts;
///   every other draw has none. Pure.
/// \pre as `posedBodyPartPoses`; `meshes` filled for `state.spawn.suit_type`.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
[[nodiscard]] std::vector<SuitMeshDraw> suitMeshDraws(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, SuitMeshScope scope, bool armor);

/// \brief The helmet optics draw of `state`: nothing when
///   `meshes.optics_mesh[state.spawn.suit_type]` is empty; otherwise that mesh on the posed
///   `k_head` part's bone frame of `posedBodyPartPoses(state, aim, now, motion, presentation)`
///   (`frame_origin`, `frame_right`, `frame_up`, `frame_forward`; the same frame `suitMeshDraws`
///   gives the head's base draw), `skin` `k_glass_orb` when `meshes.faction`'s helmet is
///   `k_twin_domes`, else `k_none`. Pure.
/// \pre as `posedBodyPartPoses`.
[[nodiscard]] std::optional<SuitMeshDraw> helmetOpticsDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes);

/// \brief Which robot arm `armMeshDraws` draws: the utility arm or the large carrier arm.
enum class RobotArm : std::uint8_t { k_utility, k_large };

/// \brief An arm segment mesh mode could not match, drawn as today's cylinder of `radius` from
///   `start` to `end`.
struct ArmFallbackSegment {
    unbound::Vec3<unbound::Length> start{};
    unbound::Vec3<unbound::Length> end{};
    unbound::Length radius{};
};

/// \brief A joint or hub ball mesh mode could not match, drawn as today's sphere.
struct ArmFallbackBall {
    unbound::Vec3<unbound::Length> center{};
    unbound::Length radius{};
};

/// \brief The mesh-mode draws of one robot arm, plus what fell back to primitives.
struct ArmMeshDraws {
    std::vector<SuitMeshDraw> draws;
    std::vector<ArmFallbackSegment> fallback_segments;
    std::vector<ArmFallbackBall> fallback_balls;
    std::vector<unbound::WeaponBoxPose> fallback_boxes;
};

/// \brief The mesh-mode draws of `arm` of `state`, in draw order. Pure.
/// \pre as `armPose` (`k_utility`) or `largeArmPose` (`k_large`); `meshes.arm` filled for
///   `state.spawn.suit_type`.
/// \detail `k_utility`: `A = armPose(state, aim, now, flags, motion)`, `G =
///   utilityGripperPose(state, aim, now, flags, motion)`. `k_large`: `A` the
///   `largeArmPose(state, aim, now, motion)` (its `segment_count` 2) and `G` its
///   `largeGripperPose`; all lists empty when there is none (light, medium). With `n =
///   A.segment_count`, `r = A.segment_radius`, in order: the ball at
///   `A.joint[i]` of radius `r * k_arm_elbow_joint_radius_scale` for every `i < n`; then segment
///   `i < n` from `A.joint[i]` to `A.joint[i + 1]` (the last to `G.hub_center`), skipped (no draw,
///   no fallback) when at most 1e-6 mm long; then the ball at `G.hub_center` of `G.hub_radius`;
///   then `G.parts[0 .. G.count)`. Each element is matched in `meshes.arm[state.spawn.suit_type]`:
///   a segment by its length `|end - start|`, a ball by its radius, a block by its `half_extents`
///   per axis, each within `k_arm_mesh_match_mm` (0.5 mm; the first entry in table order that
///   matches wins), and becomes a `SuitMeshDraw` of that mesh on its frame. Segment frame:
///   `origin` the start, `forward` the unit direction to the end, `right = unit(cross(forward,
///   ref))`, `up = cross(right, forward)`, `ref` world `(0, 0, 1)` unless `|forward.z| >= 0.9`,
///   then `(1, 0, 0)`. Ball frame: its centre, `right (1, 0, 0)`, `up (0, 0, 1)`, `forward (0, 1,
///   0)`. Block frame: the part's `center`, `right`, `up`, `forward`. An unmatched element goes to
///   `fallback_segments` (start, end, `r`), `fallback_balls` (centre, radius) or `fallback_boxes`
///   (the part) instead, in draw order; `draws` keeps the order of the matched elements.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \detail `flag_presentation` is parallel to `flags` (FrameScene::flag_presentation). `flags`
///   and `flag_presentation` are read for `k_utility` only; `k_large` ignores them.
/// \detail A matched mesh can differ from its element by up to `k_arm_mesh_match_mm` (a segment
///   up to that much shorter or longer, a ball's radius or a block's half extent likewise), so
///   the drawn mesh contains the posed geometry only up to that tolerance.
[[nodiscard]] ArmMeshDraws armMeshDraws(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, RobotArm arm);

/// \brief The tentacle curve of a robot arm: the knots it passes through (world mm, root first,
///   the gripper hub last) and its root and tip radius.
struct RobotArmCurve {
    std::vector<unbound::Vec3<double>> knots_mm;
    double root_radius_mm = 0.0;
    double tip_radius_mm = 0.0;
};

/// \brief The tentacle curve of `arm` of `state`; nullopt for `k_large` on a suit without a
///   large arm (light, medium).
/// \pre as `armMeshDraws`.
/// \detail `k_utility`: `A = armPose(state, aim, now, flags, motion, presentation,
///   flag_presentation)`, `G = utilityGripperPose(...)` with the same arguments: knots
///   `A.joint[0 .. A.segment_count - 1]` then `G.hub_center` (`A.segment_count + 1` knots).
///   `k_large`: `A = largeArmPose(state, aim, now, motion, presentation)`, `G =
///   largeGripperPose(...)`: knots `A.joint[0]`, `A.joint[1]`, `G.hub_center`. Both:
///   `root_radius_mm = A.segment_radius` in mm, `tip_radius_mm = k_tentacle_tip_share *
///   root_radius_mm`. So the curve starts at the arm's root and ends at the hub `armMeshDraws`
///   draws. Pure.
[[nodiscard]] std::optional<RobotArmCurve> robotArmCurve(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    RobotArm arm);

/// \brief The gripper's part of `armMeshDraws(same arguments)`: the hub ball at `G.hub_center`
///   of `G.hub_radius`, then `G.parts[0 .. G.count)`, matched and falling back exactly as there.
///   `draws` equals the matched draws `armMeshDraws` emits from the hub ball on, in the same
///   order; the fallback lists hold only gripper elements. All lists empty for `k_large` without
///   a large arm. Pure.
/// \pre as `armMeshDraws`.
[[nodiscard]] ArmMeshDraws gripperMeshDraws(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, RobotArm arm);

/// \brief Draws `tube`: each sleeve one `addOrientedFrustum` in `body_color` (skipped when its
///   ends are closer than 1e-6 mm), each ring one `addOrientedCylinder` of its radius and half
///   width about its axis in `ring_color` glowing `ring_glow`. Lighting unchanged.
/// \detail The sleeves keep their end caps: at a bend a ring does not cover the outer side of a
///   junction, and a cap closes the gap there.
void addTelescopingTube(unbound::render3d::EntityRenderer& entity_renderer,
                        TelescopeTube const& tube, SDL_FColor body_color, SDL_FColor ring_color,
                        float ring_glow);

// ISSUE 26-12-05-04 CORE back bars' stripe ignores the colour override
/// \brief Draws `path` as a round tube with three glowing stripes. Nothing for fewer than two
///   samples.
/// \detail With `L = tubeDetailLevel(entity_renderer.projectedSizePx(path[path.size() /
///   2].center_mm, path.front().radius_mm))` and `Q = thinnedTubePath(path, tubeDetailStride(L))`:
///   one `EntityRenderer::addSkinnedTube` through the rings `{Q[j].center_mm,
///   Q[j].across * r_j, Q[j].normal * r_j}` with body `body_color` and, at `k_near` and `k_mid`,
///   stripes `stripe_color` glowing `stripe_glow`; at `k_far` the stripe sides take `body_color`
///   and no glow, so a stripe is switched off once it is narrower than about half a pixel (its
///   width `2π r k_tube_skin_stripe_sides / k_tube_skin_sides = π r / 6` at a radius below
///   `k_tube_mid_radius_px`). A sphere on the first and on the last sample of `Q` in `body_color`
///   closes the ends. Its radius is that of the largest sphere inside the skin's end piece: with
///   `E` the end sample, `N` its neighbour in `Q` and `d = |N.center_mm - E.center_mm|`,
///   `E.radius_mm cos(π / k_tube_skin_sides) d / hypot(d, N.radius_mm - E.radius_mm)` (the last
///   factor 1 for `d <= 1e-9`): the first factor is the flat sides' distance from the axis, the
///   second the taper's. So on a straight end piece the sphere touches the skin from inside and
///   never shows through a side or over a stripe. A stripe fades into the body colour, glow
///   included, where the tube faces the camera by less than `k_tube_stripe_facing_end` or the
///   stripe would be narrower than `k_tube_stripe_fade_end_px` face-on
///   (`EntityRenderer::addSkinnedTube`, `tubeStripeFacingWeight`, `tubeStripeEdgeWeight`), so no
///   stripe reaches the tube's outline. Lighting unchanged.
void addStripedTube(unbound::render3d::EntityRenderer& entity_renderer,
                    std::span<TubeSample const> path, SDL_FColor body_color,
                    SDL_FColor stripe_color, float stripe_glow);

/// \brief The hover mine's two drawn disc axes.
struct HoverMineDiscAxes {
    unbound::Vec3<double> horizontal;
    unbound::Vec3<double> vertical;
};

/// \brief `pose`'s two disc axes: `horizontal` is world +z rotated `pose.horizontal_pitch_rad`
///   about world +y; `vertical` is world +x rotated `pose.vertical_yaw_rad` about world +z (right-
///   hand rule, Rodrigues' formula). Both unit. Pure.
[[nodiscard]] HoverMineDiscAxes hoverMineDiscAxes(HoverMinePose const& pose);

/// \brief A suit's ski disc `draw` (render/ski_dish.hpp resolveSkiDish's result for this frame:
///   lifted over a dip and fitted to the ground by skiDiscGroundFit, smoothed there), moved by
///   leanedSkiDish when `lean` has a value and otherwise thinned by skiDiscOverGround over `map`
///   (its rule: the layer-0 terrain under the top only; structures are not consulted). On a lock
///   the leaned lens is not checked against the ground (the sim keeps a lock above it,
///   physics/ski_field.hpp `skiLockMinHeight`). Drawn as two halves with
///   EntityRenderer::addTranslucentDish in `effect_color` at skiDiscHalfAlpha(draw->alpha): the
///   lower cap at (bottom_mm, up, long_axis, long_r, short_r, height_mm / 2) and the upper cap at
///   (bottom_mm + up * height_mm, -up, long_axis, long_r, short_r, height_mm / 2). Nothing when
///   `draw` is empty. Mirrors the 2D backend's lens profile (render/renderer.cpp).
void addSkiDish(unbound::render3d::EntityRenderer& entity_renderer,
                std::optional<SkiDishDraw> const& draw, unbound::GameMap const& map,
                SDL_FColor effect_color, std::optional<SkiDiscLean> const& lean);

/// \brief What a suit's thrusters want this frame: the world exhaust direction, whether they are
///   lit, whether the pods aim along `exhaust` at all (lit, or pre-aimed while dark), and whether
///   they show the hover fan instead.
struct ThrusterDemand {
    unbound::Vec3<double> exhaust;  ///< unit, world
    bool lit = false;
    bool aimed = false;
    bool hover_fan = false;
};

/// \brief The thruster demand of `state`, whose drawn board (feet) faces `board_up`, steered
///   under `constraint`.
/// \pre `board_up` unit.
/// \detail With `h = state.live.look.held`, `A = steerAxes(h)`, `w =
///   steerWalkDirection(constraint, steerViewForward(state.live.look.view_yaw), A.x, A.f)`
///   (kinematics/steer.hpp, the sim's own composition), `t = state.live.body.jet_thrust_dir`,
///   `has_thrust = |t|² > 0.25`, `slow = |state.live.body.velocity| <
///   k_thruster_hover_fan_speed_mm_s` (mm/s; animation/thruster_hover_fan.hpp). By case, first
///   match:
///   - `state.live.body.jetting` and `jetHovers(w, A.z)` (a hover): `hover_fan = slow`,
///     `aimed = true`, `lit = has_thrust`, exhaust `-normalized(t)` when `has_thrust`, else
///     `(0, 0, -1)`. So a hover with zero thrust (a climb braked by gravity alone) is dark.
///   - `state.live.body.jetting`: lit, aimed; exhaust `-normalized(t)` when `has_thrust` (a stored
///     unit direction, renormalized so the exhaust is unit despite the storage grid), else
///     `(0, 0, -1)`.
///   - `presentation.ski_lock_assisting` (the steadying jets of a ski lock): lit, aimed; exhaust
///     `(board_up.x, board_up.y, -board_up.z)` -- down and away from the face (the board's sole
///     faces the wall, so its up points away from it), so the reaction pushes the suit up and onto
///     the face. With a level `board_up` of (0, 0, 1) the exhaust is (0, 0, -1).
///   - `d = (w.x, w.y, h.jet_held ? A.z : 0)` with `|d|² > 1e-9` (pre-aim: the exhaust a jet would
///     burn along if pressed now): not lit, aimed, exhaust `-normalized(d)`.
///   - otherwise: not lit, not aimed, exhaust `(0, 0, -1)`.
///   `hover_fan` implies `aimed`; `lit` implies `aimed`. With `FrameScene::body_motion` off the
///   renderer poses the feet unrolled, so the `board_up` it passes is world up and the steadying
///   exhaust is straight down. Pure.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
[[nodiscard]] ThrusterDemand thrusterDemand(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::Vec3<double> const& board_up,
    unbound::MovementConstraint const& constraint = unbound::freeHeading());

/// \brief One pod as drawn: centre (mm, world), unit exhaust axis (world), whether it fires, its
///   unit rest exhaust direction (world), and where it grows from the body: its root (mm, world)
///   and the root's unit tangent (world), and the longest arrival handle of its trunk (mm, the
///   root's `arrival_reach_mm`, `+inf` but on a main pod) and its cap for a backward-pointing
///   exhaust (the root's `arrival_reach_long_mm`).
struct ThrusterPodPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    bool firing = false;
    unbound::Vec3<double> idle_axis;
    unbound::Vec3<double> root_mm;
    unbound::Vec3<double> root_tangent;
    double arrival_reach_mm = std::numeric_limits<double>::infinity();
    double arrival_reach_long_mm = std::numeric_limits<double>::infinity();
};

/// \brief Every pod of a suit as drawn, and the torso they ride: `pods[i]` for `i < count` is pod
///   `i` of `suitThrusters(suit)`; entries at or past `count` are value-initialised.
struct ThrusterPodPoses {
    unbound::SkeletonPose torso;
    std::array<ThrusterPodPose, unbound::k_max_thrusters> pods{};
    std::size_t count = 0;
};

/// \brief The orbs of `state` posed on the drawn torso, with the firing rule's outcome.
/// \pre `aim.frame` unit; every field of `motion` finite; `clearance` is
///   `buildThrusterClearance(state.spawn.suit_type, thrusterTuckStep(flightTuckOf(
///   state.spawn.suit_type, motion)), ...)` (the table of the drawn legs' tuck).
/// \detail `torso = torsoSkeletonPose(state, aim.frame, motion)`, the torso `posedBodyPartPoses(
///   state, aim, now, motion)` places every non-arm part on, so a pod rides its bone exactly as
///   the pack (on `k_chest`) and the feet do; only the heading of `aim.frame` matters, as for
///   `torsoSkeletonPose`. `count = suitThrusters(state.spawn.suit_type).size()`; orb `i` (`spec`,
///   bone `B = thrusterBone(spec)`, frame `F = torso.bones[B]`) has `center_mm = restPointOn(
///   state.spawn.suit_type, torso, B, spec.center)` in mm and input axes `F.right, F.forward,
///   F.up`; `pods[i] = {center_mm, axis, firing, idle_axis}` with `idle_axis = F.right a.x +
///   F.forward a.y + F.up a.z`, `a = k_thruster_idle_axis` (animation/thruster_firing.hpp), unit,
///   and with `D = thrusterDemand(state, presentation, torso.bones[k_right_foot].up, constraint)`
///   (the foot's up is the board's):
///   - `D.hover_fan`: pod `i` with `v_i = F_i(thrusterHoverFanAxis(role_i, side_i))` (its bone's
///     axes to world): `firing = D.lit && thrusterPodAllows(state.spawn.suit_type, clearance,
///     inputs, i, v_i, k_thruster_flame_length_mm)`; `axis = v_i` when firing, else the calm pose
///     below with `v_i` in place of `D.exhaust`.
///   - otherwise: `fires = thrusterFiring(state.spawn.suit_type, clearance, inputs,
///     detail::headingBasis(aim.frame).horizontal, D.exhaust, D.aimed,
///     k_thruster_flame_length_mm)`; `firing = fires[i].firing && D.lit`; `axis = fires[i].axis`
///     unless `D.aimed` and `!fires[i].firing`, when it is the calm pose. So a pre-aimed pod
///     (`D.aimed`, not lit) points where it would fire and fires nothing; when `D` is not aimed,
///     `axis == idle_axis` and nothing fires.
///   With `R` the pod's `thrusterRoots` entry and
///   `G = torso.bones[R.bone]`: `root_mm = restPointOn(state.spawn.suit_type, torso, R.bone,
///   R.point)` in mm, `root_tangent = G.right t.x
///   + G.forward t.y + G.up t.z`, `t = R.tangent`, unit; `arrival_reach_mm = R.arrival_reach_mm`,
///   `arrival_reach_long_mm = R.arrival_reach_long_mm`.
///   So a root rides the root's bone, which need not be the pod's. The calm pose of a dark pod
///   under an aimed `D`, for the direction it is given (`D.exhaust`, or `v_i` in the fan): with `u
///   = unit(center_mm - root_mm)`, `A = D.exhaust` when its bone-frame direction is not
///   `thrusterForbidden` and `D.exhaust · u >= 0` (a pod dark only for clearance stays on the
///   exhaust, so it does not move when it lights); otherwise `A` is the jet direction allowed by
///   `thrusterForbiddenMask`, in the pod's bone axes, nearest `D.exhaust` among those with
///   `direction · u >= 0`, or `idle_axis` when there is none. Ties for nearest go to the lowest
///   `k`. So under an aimed `D` a dark pod's outlet does not face its own root (`A · u >= 0`),
///   unless no allowed direction qualifies and it falls back on `idle_axis`, which carries no such
///   bound: `idle_axis` itself may face the root (the heavy's waist pods), and without an aimed `D`
///   every pod rests on it. Consequence: each chest orb's centre, expressed in the posed
///   `k_backpack` part's frame (`frame_origin`, `frame_right`, `frame_forward`, `frame_up` of
///   `posedBodyPartPoses`), does not depend on `aim` or `motion` (within 1e-6 mm); each heel orb's
///   likewise in its `k_foot` part's frame. Pure.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
[[nodiscard]] ThrusterPodPoses thrusterPodPoses(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::BodyMotion const& motion,
    unbound::ThrusterClearance const& clearance,
    unbound::MovementConstraint const& constraint = unbound::freeHeading());

/// \brief `poses` with every pod's axis slewed through `hold`, its centre slid with that axis,
///   and `firing` kept on pods that have reached their axis or were drawn firing the frame before.
/// \pre `poses` is `thrusterPodPoses(state, ...)` of this frame.
/// \detail For pod `i < poses.count`, with `F = poses.torso.bones[thrusterBone(suitThrusters(
///   state.spawn.suit_type)[i])]` and `t_i = (dot(F.right, A), dot(F.forward, A), dot(F.up, A))`,
///   `A = poses.pods[i].axis`: `aims = resolveThrusterAims(hold, state.spawn.agent_id, {t_i},
///   pose_ns)`. The result's pod `i` has `axis = poses.pods[i].axis` when `aims[i].on_target`,
///   else `F.right * a.x + F.forward * a.y + F.up * a.z` with `a = aims[i].axis_in_bone`;
///   `firing = poses.pods[i].firing && (aims[i].on_target || L_i)`, `L_i` the entry's `lit[i]`
///   (animation/thruster_slew.hpp) as it stood before this call (false for a new entry); then the
///   entry's `lit[i] = firing` for `i < poses.count`. So a pod that was firing keeps its flame
///   along its turning axis until its target stops firing, and a pod lighting from dark waits until
///   it arrives. A second call with the same `pose_ns` and the same poses returns the same result.
///   `center_mm = poses.pods[i].center_mm
///   + F.right s.x + F.forward s.y + F.up s.z` with `s = thrusterSlideMm(suit, role_i, side_i,
///   aims[i].axis_in_bone)` (modelling/suit/thruster_slide.hpp): the orb slides with its drawn
///   axis, by zero for a role without a row (heel, waist), for a shoulder when
///   `e.y <= 0 || e.z >= 0 || |e.x| >= max(|e.y|, |e.z|)` in its bone axes (non-zero exactly when
///   `e.y > 0 && e.z < 0 && |e.x| < max(|e.y|, |e.z|)`), and on `k_thruster_idle_axis`.
///   `arrival_reach_mm = thrusterArrivalReachMm(r, aims[i].axis_in_bone)` with `r` the root caps of
///   `poses.pods[i]`
///   (`arrival_reach_mm`, `arrival_reach_long_mm`), so the trunk's arrival follows its drawn axis.
///   `torso`, `count` and every other pod field but `arrival_reach_mm` are those of `poses`. So a
///   pod that lights from dark does so on exactly the axis `thrusterPodPoses` gave it; a pod kept
///   lit through a turn fires along its drawn axis, which `thrusterPodAllows` did not check. A
///   firing pod on its target has the slid centre `thrusterPodAllows` checked its flame from; a pod
///   kept lit mid-turn has its centre slid for its drawn axis, which nothing checked.
[[nodiscard]] ThrusterPodPoses slewedThrusterPodPoses(unbound::ThrusterAimHold& hold,
                                                      unbound::PlayerState const& state,
                                                      ThrusterPodPoses const& poses,
                                                      std::int64_t pose_ns);

/// \brief Which parts of a suit's thrusters `addThrusters` draws: everything, or only the flames
///   (cones and backfire spheres) when the camera is inside the suit and its body is hidden.
enum class ThrusterParts : std::uint8_t { k_all, k_flames_only };

/// \brief The pods `addThrusters` draws for `state` this frame, without drawing them:
///   `slewedThrusterPodPoses(aim_hold, state, thrusterPodPoses(state, presentation, aim, motion,
///   meshes.clearance[s][n], constraint), pose_ns)` with `s = state.spawn.suit_type` as an index
///   and `n =
///   thrusterTuckStep(flightTuckOf(state.spawn.suit_type, motion))`. Steps `aim_hold` exactly as
///   that call does.
/// \pre `aim.frame` unit; every field of `motion` finite; `meshes.clearance` filled (as for
///   `addThrusters`).
[[nodiscard]] ThrusterPodPoses drawnThrusterPodPoses(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::BodyMotion const& motion, SuitMeshTable const& meshes,
    unbound::ThrusterAimHold& aim_hold, std::int64_t pose_ns,
    unbound::MovementConstraint const& constraint = unbound::freeHeading());

/// \brief The thrusters (`suitThrusters`, //unbound/modelling:suit; `thrusterFiring`,
///   animation/thruster_firing.hpp), drawn from `P = slewedThrusterPodPoses(aim_hold, state,
///   thrusterPodPoses(state, presentation, aim, motion, meshes.clearance[suit][n], constraint),
///   pose_ns)` with
///   `n = thrusterTuckStep(flightTuckOf(suit, motion))`, one pod body plus, when firing, its flame
///   and backfire. A pod turning toward its axis is drawn dark unless it was drawn firing the
///   frame before (`slewedThrusterPodPoses`): no flame, no backfire, the idle dish. The dish colour
///   of a pod is `scaledRgb(effect_color, k_thruster_dish_idle_scale)` while dark and
///   `lerpToWhite(effect_color, k_thruster_outlet_firing_whiten)` while firing; its dish glow is
///   `k_glow_peak_thruster_dish_idle` while dark (below the bloom threshold) or `glowForAlpha(
///   k_glow_thruster_outlet_firing, 1)` while firing. The pod body follows the style `S`:
///   `factionStyle(meshes.faction).thrusters` in `k_mesh`, `k_orb` in `k_body` and `k_capsule`. A
///   heel pod (`isHeelThruster(spec.role)`) draws, whatever `S` and `model`, only the `k_orb` orb
///   mesh below: no stilt, stalk, bell, nozzle disc or antenna.
///   - `k_orb`: one `addRigidMesh(meshes.pod_mesh[suit], center_mm, ...)` (the `buildThrusterOrb`
///     of the suit's orb radius) with forward `axis`, in the model's palette (`k_body`,
///     `k_capsule`: `mannequinPalette(armor_color, body_color)`; `k_mesh`:
///     `suitMeshPalette(armor_color, body_color, effect_color)`) with its `k_emissive` entry the
///     dish colour, at the dish glow. No housing, nozzle disc or outlet sphere. With `model ==
///     k_mesh` also the stilt, in `armor_color`: a sphere of `k_thruster_stilt_root_radius_mm` on
///     `root_mm` and an oriented frustum from `root_mm` to `center_mm`, radii
///     `k_thruster_stilt_root_radius_mm` and `k_thruster_stilt_tip_radius_mm`. `k_body` and
///     `k_capsule` draw no stilt.
///   - `k_tentacle_stalk`, `k_antenna_stalk`: no orb mesh. `T = thrusterStalk(root_mm,
///     root_tangent, center_mm, axis, thrusterPodOutlet(spec.radius) depth,
///     k_thruster_stalk_radius_mm, arrival_reach_mm)` and `Q = sampleTube({T.curve},
///     k_thruster_stalk_samples, T.radius_mm, T.radius_mm)`, one span and one radius over the
///     whole trunk. Then the stalk, body `armor_color`, and a socket sphere of `T.radius_mm` in
///     `armor_color` at its start:
///     - `k_tentacle_stalk`: `addStripedTube(P)` with stripes `eyeOrbColor(effect_color)` at
///       `k_glow_peak_tentacle_stripe`, `P = sampleTube({thrusterLeadIn(root_mm, root_tangent,
///       d), T.curve}, k_thruster_stalk_samples, T.radius_mm, T.radius_mm)`, `d =
///       -root_tangent` on a shoulder pod (the lead-in continues the trunk's own line into the
///       spine ridge), else `d = thrusterLeadDirection(root_tangent, G.up, G.forward)`,
///       `G = torso.bones[R.bone]` the root's bone frame (`R` its `thrusterRoots` entry): `Q`
///       led in from `s = root_mm + k_thruster_lead_in_mm d`, on every pod but a shoulder level
///       with the root along `G.up` (`(s - root_mm) · G.up == 0` within 1e-9), the socket sphere on
///       `P`'s first centre `s`. At rest on every shipped suit (body frame, measured): on a main
///       pod `spineRidgeOutsideMm(suit, s) < spineRidgeOutsideMm(suit, root) < 0` and `s.up <
///       stow_floor_up`, so the lead-in starts deeper in the ridge's foot than the root; on the
///       waist `s` lies inside `suitBody(suit)`, deeper than the root; on a shoulder pod `s` lies
///       inside `spineRidgeOutsideMm`, deeper than the root. Its end sphere lies on `T.bell_mm`,
///       just inside the skin, so every stripe runs unbroken to the bell's back;
///     - `k_antenna_stalk`: the socket sphere on `root_mm`; `addTelescopingTube(
///       thrusterAntennaFrom(Q, c))` with rings `eyeOrbColor(effect_color)` at
///       `k_glow_peak_telescope_ring`, a dark shade so lit colour plus glow keeps the hue, `c =
///       thrusterRingClearArcMm(Q, O)`, `O` the `Q` of every other pod of the suit but a heel pod
///       (each with its own axis), so every ring lies on the part of `Q` whose samples all keep
///       `k_thruster_ring_clearance_mm` from every other trunk's samples (the clearance holds at
///       sample centres); and a sphere of `T.radius_mm` on `T.bell_mm` in
///       `armor_color`.
///     Then the bell, a frustum from
///     `T.bell_mm` to `T.nozzle_mm`, from the stalk radius to `k_thruster_nozzle_mouth_share` of
///     it, in `armor_color`; a nozzle disc on `T.nozzle_mm` about `T.axis` of the flame's base
///     radius and half thickness `k_thruster_disc_half_thickness_mm` in the dish colour, at the
///     dish glow. The sphere on `T.bell_mm` reaches at most the disc's plane, so the disc shows
///     whole whichever way the trunk arrives.
///   Every style fires alike. A firing pod draws exactly one flame cone along the axis: its base on
///   the outlet (`thrusterPodOutlet` along the axis, equal to `T.nozzle_mm` on a stalk) with radius
///   `thrusterFlameRadiusMm(orb radius, 0, k_thruster_flame_length_mm)` (`k_pod_outlet_radius_share
///   * r`, narrower than the ball), its apex `k_thruster_flame_length_mm` further along, so its
///   radius shrinks linearly to 0 and is `thrusterFlameRadiusMm` at every point; during
///   `dashFlashActive(state, now)` the same cone, opaque and whitened (no wider); and the backfire
///   sphere from `world::clearanceAlong` along the axis -- the render-side counterpart of
///   `kinematics/jet_ground_effect.hpp`'s own cast. Lighting: `setLighting` is never called; every
///   draw keeps the lighting current at the call. The caller passes the same `aim` and `motion`
///   it passes to `addSuitBody` for that agent, so the pods ride the drawn torso. Returns the
///   poses it drew from, `drawnThrusterPodPoses` of its arguments, `constraint` included (it calls
///   that function once):
///   pod `i`'s flame is drawn exactly when `pods[i].firing`.
/// \pre `aim.frame` unit; every field of `motion` finite. `meshes` filled for the `EntityRenderer`
/// drawn into.
/// \todo ISSUE 26-09-05-00 Tune thruster flame, plume and backfire look
/// \todo ISSUE 26-09-28-05 Jet flames pass through the suit own limbs and weapons
/// \todo ISSUE 26-10-01-01 Close plate contract and test gaps
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \todo ISSUE 26-11-02-11 Thruster bands near the roots
/// \todo ISSUE 26-11-16-06 DEEP feet shots: leftovers seen around the boots
/// \todo ISSUE 26-11-16-03 addThrusters piece counts are untestable
/// \detail With `parts == ThrusterParts::k_flames_only` (the active camera inside the suit's
///   capsule, where the body is hidden) the per-pod hardware above -- roots, stilts, trunks,
///   rings, bells, nozzle discs and orbs -- is skipped; flame cones and backfire spheres draw as
///   with `k_all`, and the returned poses are the same.
ThrusterPodPoses addThrusters(
    unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor body_color,
    SDL_FColor armor_color, SDL_FColor effect_color, unbound::BodyMotion const& motion,
    SuitModel model, SuitMeshTable const& meshes, unbound::ThrusterAimHold& aim_hold,
    std::int64_t pose_ns, unbound::MovementConstraint const& constraint = unbound::freeHeading(),
    ThrusterParts parts = ThrusterParts::k_all);

/// \brief The melee swing trail: `render/melee_trail.hpp`'s `buildMeleeTrail`'s slabs as
///   translucent boxes at each slab's own alpha, in `effect_color` -- EXCEPT while the melee slot
///   holds the shock baton, when the trail draws in `render/visuals.hpp`'s `weaponColor` (cyan)
///   instead: the blade's trail personalizes to the wielder, the baton's announces the payload.
///   Draws nothing when no swing is in flight or fading (`meleeSwingProgress` is `nullopt`). The
///   blade slab itself is not drawn here -- `addWeaponBoxes`' `poses.weapon_boxes`
///   (`weaponBoxPoses`) already puts it at `meleeBladePose` for the melee slot during the swing's
///   arc (`meleeSlotBox`), so drawing it again here would submit it twice; this keeps the swing's
///   blade correct in every view (first person included, where only `addWeaponBoxes` runs) and for
///   remote agents (who have no first-person special case). From state alone, so a joined client
///   draws a remote swing identically.
void addMeleeSwing(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color);

/// \brief `state`'s held-out speed lance (animation/speed_lance_pose.hpp `speedLancePose`); draws
///   nothing when it is `nullopt`. The shaft is an `addOrientedCylinder` from the butt to
///   `taper_start` and the taper an `addOrientedFrustum` from `taper_start` (shaft radius) to the
///   tip (radius 0), both in `weaponColor(k_speed_lance)` without glow. Each ring is an
///   `addOrientedCylinder` about the lance's direction at its centre (radius
///   `k_speed_lance_ring_radius`, half length `k_speed_lance_ring_half_width`) in
///   `eyeOrbColor(player_color)`, glowing `glowForAlpha(k_glow_suit_optics, 1.0f)` when lit and
///   not at all when dark: the suit optics' look. `player_color` is the agent's palette `player`
///   colour. From state alone, so a joined client draws a remote lance and its rings identically.
void addSpeedLance(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor player_color);

/// \brief The projector shell's colour: `effect`'s rgb at `k_buckler_projector_alpha`. Pure.
[[nodiscard]] SDL_FColor bucklerProjectorColor(SDL_FColor effect);

/// \brief The dome's colour seen from outside: `effect`'s rgb at alpha
///   `std::lerp(k_buckler_dome_alpha * open, k_buckler_flash_dome_alpha, flash)`.
/// \pre `open` and `flash` in [0, 1].
/// \detail `flash == 0` gives `k_buckler_dome_alpha * open` (the dome without a block);
///   `flash == 1` gives `k_buckler_flash_dome_alpha` for every `open`; non-decreasing in `flash`
///   and in `open`. Pure.
[[nodiscard]] SDL_FColor bucklerDomeColor(SDL_FColor effect, double open, double flash = 0.0);

/// \brief The outside dome's per-draw glow (EntityRenderer's `glow`): `R / a`, with `a` the alpha
///   of `bucklerDomeColor(effect, open, flash)` and `R = std::lerp(k_glow_peak_buckler_rim *
///   open, k_glow_peak_buckler_flash_rim, flash)` the rim's emissive peak; 0 when `a <= 0`.
/// \pre `open` and `flash` in [0, 1].
/// \detail So `a * bucklerDomeGlow(open, flash) == R`: at `flash == 0` and `open > 0` it equals
///   `k_glow_peak_buckler_rim / k_buckler_dome_alpha` (the rim without a block); at
///   `flash == 1` the rim's emissive peak is `k_glow_peak_buckler_flash_rim`, below
///   `k_bloom_threshold`, for every `open`. Pure.
[[nodiscard]] float bucklerDomeGlow(double open, double flash);

/// \brief The broken dome's colour seen from outside: `effect`'s rgb at
///   `k_buckler_break_dome_alpha * flash`.
/// \pre `flash` in [0, 1].
/// \detail 0 alpha at `flash == 0`, `k_buckler_break_dome_alpha` at 1, linear between. Pure.
[[nodiscard]] SDL_FColor bucklerBreakColor(SDL_FColor effect, double flash);

/// \brief The broken dome's per-draw glow: `k_glow_peak_buckler_break_rim /
///   k_buckler_break_dome_alpha` for `flash > 0`, 0 otherwise.
/// \pre `flash` in [0, 1].
/// \detail So the alpha of `bucklerBreakColor(effect, flash)` times it is
///   `k_glow_peak_buckler_break_rim * flash`. Pure.
[[nodiscard]] float bucklerBreakGlow(double flash);

/// \brief The first-person dome's palette: tone `i` is `effect`'s rgb at
///   `k_buckler_view_dome_alphas[i] * open * (1 + (k_buckler_flash_view_gain - 1) * flash)`, the
///   ramp anchors `bucklerViewDomeRampAlpha` reads.
/// \pre `open` and `flash` in [0, 1].
/// \detail For `open > 0` the alphas strictly increase with the tone (clear at the view centre,
///   strongest toward the edges) for every `flash`; at `open == 1` and `flash == 0` the largest
///   stays below `bucklerDomeColor(effect, 1)`'s. Every alpha at `flash` equals the one at
///   `flash == 0` times `1 + (k_buckler_flash_view_gain - 1) * flash`. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerViewDomePalette(SDL_FColor effect, double open,
                                                               double flash = 0.0);

/// \brief The broken first-person dome's palette: tone `i` is `effect`'s rgb at
///   `k_buckler_view_dome_alphas[i] * k_buckler_break_view_gain * flash`.
/// \pre `flash` in [0, 1].
/// \detail For `flash > 0` the alphas strictly increase with the tone, and every tone is above
///   the block flash's peak tone (`bucklerViewDomePalette(effect, 1, 1)`). Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerBreakViewPalette(SDL_FColor effect, double flash);

/// \brief The first-person dome's alpha at polar angle `theta_deg` from the view axis: the
///   continuous piecewise-linear ramp through `(0, 0)`, `(15, palette[0].a)`, `(30,
///   palette[1].a)`, `(45, palette[2].a)` and `(60, palette[3].a)` (degrees from the pole, alpha),
///   held at `palette[3].a` beyond 60. The entity shader draws exactly this function per fragment
///   (`SkinPattern::k_view_ramp`). Pure.
/// \pre `theta_deg >= 0`.
/// \detail Continuous in `theta_deg`: 0 at 0, `palette[i].a` at `15 * (i + 1)`. For `open > 0`
///   palettes (`bucklerViewDomePalette`, `bucklerBreakViewPalette` at `flash > 0`) it is strictly
///   increasing up to 60 degrees and constant beyond.
[[nodiscard]] float bucklerViewDomeRampAlpha(std::array<SDL_FColor, 4> const& palette,
                                             double theta_deg);

/// \brief One buckler half-orb as `addTranslucentHemisphere(shell.center, shell.pole,
///   shell.radius (mm), color, glow, rim_exponent)` draws it.
struct BucklerHemisphereDraw {
    unbound::BucklerShell shell;
    SDL_FColor color{};
    float glow = 0.0f;
    float rim_exponent = 0.0f;
};

/// \brief `state`'s projector shell over its raised left fist: with `S =
///   bucklerProjectorShell(state, humanArmPoses(state, aim, now, motion, presentation).left,
///   now)` (animation/buckler_pose.hpp), `nullopt` when it is `nullopt`, else `{S,
///   bucklerProjectorColor(effect_color), 0, 0}`: no glow, no rim, a tinted bubble the fist
///   shows through. Grows over the setup with the shell's radius. From state alone, so a joined
///   client draws a remote buckler identically. Pure.
[[nodiscard]] std::optional<BucklerHemisphereDraw> bucklerProjectorDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor effect_color,
    unbound::BodyMotion const& motion);

/// \brief Draws `bucklerProjectorDraw(state, presentation, now, aim, effect_color, motion)` with
///   `addTranslucentHemisphere` when it is set; nothing otherwise.
void addBucklerProjector(unbound::render3d::EntityRenderer& entity_renderer,
                         unbound::PlayerState const& state,
                         unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                         unbound::WeaponAim const& aim, SDL_FColor effect_color,
                         unbound::BodyMotion const& motion);

/// \brief `state`'s dome as others see it. With `D = bucklerDomeShell(state, now)`,
///   `f = bucklerFlash(presentation, now)` and `b = bucklerBreakFlash(presentation, now)`
///   (render/buckler_flash.hpp):
///   - when `D` is set: `{D, bucklerDomeColor(effect_color, D.open, f), bucklerDomeGlow(D.open,
///     f), k_glow_buckler_rim_exponent}`. That is the half dome the block covers, fading in over
///     the setup, a thin unbloomed rim at its edge, flaring for `k_buckler_flash_duration_ns` after
///     a block;
///   - when `D` is `nullopt` and `b > 0`: `{bucklerFullDomeShell(state),
///     bucklerBreakColor(effect_color, b), bucklerBreakGlow(b), k_glow_buckler_rim_exponent}`.
///     That is the broken dome's bright pop, fading to nothing over
///     `k_buckler_break_flash_duration_ns`;
///   - otherwise `nullopt`.
/// \detail The dome's centre is `bucklerCentreMm` and its pole `aimDirFromViewAngles` (committed
///   look; the ego is passed on the frame's look). Pure.
[[nodiscard]] std::optional<BucklerHemisphereDraw> bucklerDomeDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, SDL_FColor effect_color);

/// \brief Draws `bucklerDomeDraw(state, presentation, now, effect_color)` with
///   `addTranslucentHemisphere` when it is set; nothing otherwise.
void addBucklerDome(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                    SDL_FColor effect_color);

/// \brief `state`'s dome as seen from inside its own head (the ego in first person, or a spectator
///   following it in first person). With `D`, `f` and `b` as in `addBucklerDome`, one
///   `addTranslucentHemisphereRamp(camera.position, cameraBasis(camera).forward, R (mm), P)`, so
///   the alpha of effect_color's rgb at polar angle `t` from the view axis is
///   `bucklerViewDomeRampAlpha(P, t)`, continuous in `t` (no step at any ring edge) at every flash
///   level:
///   - when `D` is set: `R = D.radius` and `P = bucklerViewDomePalette(effect_color, D.open, f)`;
///   - when `D` is `nullopt` and `b > 0`: `R = bucklerFullDomeShell(state).radius` and
///     `P = bucklerBreakViewPalette(effect_color, b)`;
///   - otherwise nothing.
///   Unlit, no glow, a ramp from clear at the crosshair to a tint toward the screen edges.
///   Centred on the camera, so its pole is the crosshair and its rim is never on screen at any
///   field of view the game allows.
void addBucklerViewDome(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                        unbound::render3d::Camera3D const& camera, SDL_FColor effect_color);

/// \brief One tutorial booth item, by `render/course_prop.hpp`'s coursePropFigure(prop):
///   - k_suit: suitCapsule of that suit as a translucent vertical cylinder of the capsule's
///     radius and segment length plus a translucent sphere at each end, centred on
///     `prop.center_mm`, in k_course_prop_suit_color;
///   - k_gun: every part of coursePropParts(prop, now_ns) drawn as a held weapon's part (opaque)
///     in `color_for_weapon(prop.weapon)`, the grapple's in `k_grapple_line_color` (as
///     addArmWeaponBox);
///   - k_grenade: an opaque sphere at `prop.center_mm` of
///     `projectileHeadRenderRadiusMm(weapon::projectile(prop.weapon)) * k_course_prop_scale` in
///     `color_for_weapon(prop.weapon)`;
///   - k_hover_mine: the two hover-mine discs of `hoverMineDiscAxes(hoverMinePose(now_ns, 0))` at
///     their own size (as addHeldThrowable) in `mineCoreColor(weapon::payload(prop.weapon))`;
///   - k_placed: addDeployableModel of a DeployableState of kind k_protector_turret
///     (k_protector), k_marker_turret (k_marker) or k_mine (payload weapon::payload, not
///     hovering), its own half extents and full hit points, in a frame at `prop.center_mm`
///     in coursePropEnvelope(prop, now_ns)'s turning frame with the deployable's own half
///     extents `(x, y, z)` as `(x, z, y)` in place of the envelope's (`z` along the frame's up;
///     the turret aimed along its forward), both owner colours
///     k_course_prop_outline_color;
///   - k_none: nothing.
///   Then every bar of coursePropOutline(prop) as an opaque box in k_course_prop_outline_color
///   glowing at GlowLevel::k_bright.
/// \pre now_ns >= 0.
void addCourseProp(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::CourseProp const& prop, std::int64_t now_ns,
                   SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType));

/// \brief The solids a posed `k_rounded_box` part is drawn from: two boxes and four cylinders
///   whose union is the rounded box.
struct RoundedBoxSolids {
    /// Both in the part's frame and centre: half extents `(right - r, up, forward)` and `(right,
    ///   up - r, forward)` (`WeaponBoxPose::half_extents` x, y, z), `r` the part's corner radius.
    std::array<unbound::WeaponBoxPose, 2> boxes;
    /// Cylinders along the part's `forward`, each as a pose with `half_extents = (r, r,
    ///   forward)` (x the radius, z the half length), centred at `center + right * (sx * (right -
    ///   r)) + up * (sy * (up - r))` for (sx, sy) = (-1, -1), (-1, +1), (+1, -1), (+1, +1) in that
    ///   order.
    std::array<unbound::WeaponBoxPose, 4> cylinders;
};

/// \brief `part`'s rounded-box decomposition (see `RoundedBoxSolids`), whatever its shape; the
///   union's bounding box is the part's own box. Pure.
/// \pre `0 <= part.corner_radius <= min(half_extents.x, half_extents.y)`.
[[nodiscard]] RoundedBoxSolids roundedBoxSolids(unbound::WeaponPartPose const& part);

/// \brief Every part of every entry of `poses.weapon_boxes` (`animation/weapon_motion.hpp`'s
///   `weaponBoxPoses(state, aim, now, motion, presentation)`): mount, swap blend and melee sweep
///   are all `weaponBoxPoses`' own decision -- this expands each returned pose through
///   `drawnWeaponParts(pose, weapon, chaingunSpinAngle(state, slot) + crossbowSpinAngle(state,
///   slot), 1 - weaponOpenFraction(state, now, slot), shotgunBreakRad(state, slot, now),
///   carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot))` (exactly one of the
///   two spins is ever nonzero; the fold; the shotgun's break; the carrier picks the trigger box or
///   the rail) and draws whatever comes back (`drawnWeaponParts` is `weaponPartPoses` except the
///   swung shock baton, which comes back as a rod and a thicker head, see
///   `animation/baton_parts.hpp`; `k_box` parts via `addOrientedBox`, `k_cylinder` parts via
///   `addOrientedCylinder(center, forward, half_extents.x, half_extents.z, colour)`), plus every
///   part of `looseReloadParts(state, aim, now)` in the colour of the weapon being reloaded,
///   `color_for_weapon(state.spawn.loadout.weapons[state.live.slots.current])`; while it is not
///   empty, the current slot's parts are drawn through `withoutSeatedReloadPart` (the loose parts
///   replace the seated magazine or drum, so neither is ever drawn twice). `aim` drives every
///   hand/shoulder/side/back pose's orientation -- the caller supplies it (the ego's own
///   `weaponAim` of its own aim point for itself; a remote agent's comes off the wire, see
///   `kinematics/weapon_pose.hpp`'s `weaponAimOf`). `color_for_weapon` resolves each part's colour
///   (the caller passes `render/visuals.hpp`'s `weaponColor` or `weaponColor` -- this file itself
///   stays decoupled from the colour palette, same as `effect_color` above being a parameter rather
///   than a lookup here; `weaponColor` is the one every call site actually passes so the melee
///   slot's own box reads cyan for the shock baton
///   -- it is identical to `weaponColor` for every other `weapon::WeaponType`, since only the melee
///   slot can ever hold `k_shock_baton`). Each part is drawn by its shape; a `k_rounded_box` part
///   as `roundedBoxSolids` (two oriented boxes, four oriented cylinders). A slot holding
///   `weapon::WeaponType::k_none` draws
///   nothing. `now` is the published world tick (the chaingun barrel spin reads it). `motion`: the
///   drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the agent, zero with the
///   graphics setting `body_motion` off), passed to every pose call.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \pre `poses == suitPoseFrame(state, presentation, aim, now, motion)` for this call's
///   arguments; then the draws are those the call made with its own solves, in the same order, bit
///   for bit, and the call solves no torso, arm or weapon box itself. Other frames: draws of
///   those poses, no further promise.
/// \todo ISSUE 26-11-28-12 Weapon part rendering has no test seam
void addWeaponBoxes(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now,
                    SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                    unbound::BodyMotion const& motion, SuitPoseFrame const& poses);

/// \brief The arm-held item's own box. `ArmItem::k_weapon`: `animation/arm_pose.hpp`'s
///   `armWeaponBoxPose(state, aim, now)` expanded through `weaponPartPoses(pose, weapon, 0, 0, 0,
///   k_arm)` (the arm-slot gun ends in its rail, `weaponBoxPoses` itself skips
///   `InventorySlot::k_arm`, so this is the arm-slot weapon's only draw call); draws nothing while
///   the arm slot is empty. `ArmItem::k_grapple` (the launcher hangs at rest and swings to the
///   firing position over its spin-up, `grappleReadyWeight`): the same `armWeaponBoxPose` expanded
///   through `weaponPartPoses(pose, k_grapple, 0, 0, 0, k_arm)` (the launcher's envelope plus its
///   rail), every part in `k_grapple_line_color` (the cord's own colour, `render/visuals.hpp`;
///   `color_for_weapon` does not apply to it). Draws nothing for any other `arm_item`.
/// \pre `aim.frame` is a unit vector.
///   `now` is the published world tick the swap animation reads.
///   `motion`: the drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the
///   agent, zero with the graphics setting `body_motion` off), passed to every pose call.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \todo ISSUE 26-09-16-06 Render geometry helper gaps
void addArmWeaponBox(unbound::render3d::EntityRenderer& entity_renderer,
                     unbound::PlayerState const& state,
                     unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                     unbound::TickPoint now,
                     SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                     unbound::BodyMotion const& motion);

/// \brief The utility arm (`animation/arm_pose.hpp`'s `armPose(state, aim, now, flags)`): per
///   segment `i < segment_count` a cylinder of `segment_radius` from `joint[i]` to `joint[i+1]`
///   (joint centre to joint centre), except the last, which ends at the gripper's `hub_center`;
///   joint spheres of `segment_radius * k_arm_root_joint_radius_scale` at
///   `joint[0]` and `segment_radius * k_arm_elbow_joint_radius_scale` at `joint[1] ..
///   joint[segment_count - 1]`, the joints and every segment in `body_color` scaled by
///   `render/entity_visual_tuning.hpp`'s `k_arm_darken_scale` (both scales from
///   animation/weapon_parts.hpp). The gripper
///   `utilityGripperPose(state, aim, now, flags)` (animation/gripper_pose.hpp): a sphere of
///   `hub_radius` at `hub_center` and each of its `count` digit boxes via `addOrientedBox`; no
///   sphere at the effector. The hub and digits read in the plain `body_color` (undarkened)
///   whenever something hangs off it -- `state.live.arm.item` is `k_weapon`, `k_grapple` or
///   `k_flag`, or the arm places (`armPlaces(item, state.spawn.arm_weapon)`: protector, marker,
///   ground mine) -- and in the darkened body colour otherwise (`effect_color` is unused here but
///   kept for the signature every other `add*` entity-effect function in this header shares). Drawn
///   in every phase. From state alone, so a joined client draws a remote throw identically.
///   `motion`: the drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the agent,
///   zero with the graphics setting `body_motion` off), passed to every pose call. The above is the
///   draw of every `model` but `k_mesh`; `meshes` and `armor_color` are not read then. `k_mesh`:
///   one `addRigidMesh(draw.mesh, draw.origin, draw.right, draw.up, draw.forward,
///   suitMeshPalette(armor_color, body_color, effect_color), k_glow_peak_suit_seam)`
///   per entry of `armMeshDraws(state, aim, now, flags, motion, meshes,
///   RobotArm::k_utility).draws`, in order, then its fallbacks as the primitives above in the
///   darkened body colour (each fallback segment a cylinder from its start to its end, each
///   fallback ball a sphere, each fallback box an oriented box); no hold cue. `k_mesh` with
///   `factionStyle(meshes.faction).arms == k_tentacle`: instead a collar sphere in `armor_color`
///   at the first knot of `robotArmCurve(..., k_utility)` of `root_radius_mm *
///   k_arm_root_joint_radius_scale`, `addStripedTube` of that curve sampled by `sampleTube(
///   knotSpline(knots_mm), k_tentacle_samples_per_span, root_radius_mm, tip_radius_mm)` with body
///   `armor_color`, stripes `eyeOrbColor(body_color)` glowing `k_glow_peak_tentacle_stripe`, then
///   `gripperMeshDraws` as the `k_jointed` branch draws them. `k_telescoping`: the same collar
///   sphere, `addTelescopingTube(telescopeTube(P, k_telescope_utility_sleeves), armor_color,
///   eyeOrbColor(body_color), k_glow_peak_telescope_ring)` with `P` that sampled curve, then
///   `gripperMeshDraws` likewise.
/// \pre `aim.frame` is a unit vector; for `k_mesh`, `meshes.arm` filled for the suit.
/// \todo ISSUE 26-09-07-07 Fix arm joint, cap and hand sphere art
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \detail `flag_presentation` is parallel to `flags` (FrameScene::flag_presentation).
void addArm(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
            unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
            unbound::TickPoint now, std::span<unbound::FlagState const> flags,
            std::span<unbound::FlagPresentation const> flag_presentation, SDL_FColor body_color,
            SDL_FColor effect_color, unbound::BodyMotion const& motion, SuitModel model,
            SuitMeshTable const& meshes, SDL_FColor armor_color);

/// \brief An axis-aligned-in-yaw box: centre and half extents (right, forward, up order of the
///   deployable's own `half_extents` x, y, z), in mm.
struct ShieldShellBox {
    unbound::render3d::Vec3 center_mm;
    unbound::render3d::Vec3 half_extents_mm;
};

/// \brief The translucent shield shell box of a box-shaped deployable (every kind but the
///   protector, whose shell is a capsule).
/// \pre `deployable.spawn.kind != DeployableKind::k_protector_turret`.
/// \detail With `h = deployable.spawn.half_extents` (mm) and `i =
///   k_deployable_shield_shell_inflate_mm` (`i > 0`): for `k_box` and `k_mine`, centre
///   `deployable.live.center` and half extents `(h.x + i, h.y + i, h.z + i)`, so the solid lies
///   strictly inside the shell.
///   For `k_marker_turret`, with `r = k_marker_emitter_radius_mm`: centre `deployable.live.center
///   + (0, 0, r)` and half extents `(h.x + i, h.y + i, h.z + r + i)`, so the shell's bottom stays
///   `i` below the solid's bottom face and its top is `i` above the top of the emitter ball: the
///   solid and the whole ball lie strictly inside it. The box is not rotated here: the caller
///   orients it with the deployable's yaw axes about the returned centre (the centre only moves
///   along world up, so yaw does not change it). Pure.
[[nodiscard]] ShieldShellBox deployableShieldShellBox(unbound::DeployableState const& deployable);

/// \brief One deployable's model placed in `frame` (its centre and axes; `frame.up` is the
///   model's up, `frame.half_extents` the body box's half extents in the `WeaponBoxPose`
///   convention) at sim time `now_ns` (mine blink and hover-disc spin), coloured by hit points
///   (`deployableColor(owner_team, hitpoints / hitpoints_max)`, fraction 0 for
///   `hitpoints_max <= 0`; `owner_team` is the owner's resolved team colour), the owner's resolved
///   player colour `owner_player` and payload:
///   - `k_box`: one box `addOrientedBox(frame.center, frame.half_extents, frame.forward,
///     frame.right, frame.up)`.
///   - `k_marker_turret`: that box; an emitter sphere of `k_marker_emitter_radius_mm` in
///     `owner_player` at `frame.center + frame.up * (deployable.spawn.half_extents.z +
///     k_marker_emitter_radius_mm)` (`markerEmitterPoint` for a placed turret). No barrel: the
///     beam shows the aim.
///   - `k_mine`: when `mine_hovers`, the two discs of `hoverMineDiscAxes(hoverMinePose(now_ns,
///     id))` (radius `k_mine_radius_mm`, half thickness half of `k_mine_half_thickness_mm`) at
///     `frame.center` in `mineBodyColor(deployable, now_ns, owner_team)` and
///     `mineCoreColor(payload)`;
///     otherwise a disc about `frame.up` (radius `k_mine_radius_mm`, half thickness
///     `k_mine_half_thickness_mm`) in `mineBodyColor(deployable, now_ns, owner_team)` and the flat
///     payload core plate on its top face (`frame.center + frame.up * (k_mine_half_thickness_mm +
///     k_mine_core_cap_half_thickness_mm)`) in `mineCoreColor(payload)`.
///   - `k_protector_turret`: a tower cylinder about `frame.up` below `frame.center`
///     (`k_turret_tower_half_height_mm`), the dome sphere at `frame.center`
///     (`k_protector_dome_radius_mm`), both in the hit-point colour, and a barrel cylinder along
///     `aimDirFromYawPitch(aim_yaw, aim_pitch)` in `weaponColor(k_chaingun_s)`.
///   The placed-deployable pass passes the deployable's own centre, its yaw axes (`forward =
///   (cos yaw, sin yaw, 0)`, `right = (-sin yaw, cos yaw, 0)`), world up and its `half_extents`
///   `(x, y, z)` (`z` vertical) as `frame.half_extents = (x, z, y)` along (right, up, forward), as
///   `heldPlaceablePose` does, so a placed box or marker stands as the held one does; the shield
///   shell is not part of the model (the placed pass draws it).
/// \pre `frame`'s axes unit and mutually orthogonal.
/// \todo ISSUE 26-09-07-03 Fix held/placed marker and protector deployable look
void addDeployableModel(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::DeployableState const& deployable,
                        unbound::WeaponBoxPose const& frame, std::int64_t now_ns,
                        SDL_FColor owner_team, SDL_FColor owner_player);

/// \brief The deployable held into view while it is charged for placing: `addDeployableModel` of
///   `animation/arm_pose.hpp`'s `heldDeployableState(state, aim, now)` in `heldPlaceablePose(state,
///   aim, now)` at `toNanos(now)` (the protector, marker or ground mine as it will stand, hung from
///   the hand by its top-rear edge) in the holder's resolved `team_color` and `player_color`;
///   draws nothing when either is `nullopt`.
///   `motion`: the drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the
///   agent, zero with the graphics setting `body_motion` off), passed to every pose call.
/// \pre `aim.frame` is a unit vector.
void addHeldPlaceable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now, unbound::BodyMotion const& motion,
                      SDL_FColor team_color, SDL_FColor player_color);

/// \brief The round in the throwing hand: at `animation/arm_pose.hpp`'s `heldThrowableCenter(state,
///   aim, now)`, the figure the 3D projectile pass draws for a live round of
///   `state.spawn.arm_weapon`: a hover-mine chassis (`weapon::behavior(state.spawn.arm_weapon) ==
///   k_hover`) as the two hover-mine discs of `hoverMineDiscAxes(hoverMinePose(toNanos(now), 0))`
///   (radius `k_mine_radius_mm`, half thickness half of `k_mine_half_thickness_mm`) in
///   `mineCoreColor(weapon::payload( state.spawn.arm_weapon))`; every other round as an opaque
///   sphere of `projectileHeadRenderRadiusMm(weapon::projectile(state.spawn.arm_weapon))` in
///   `color_for_weapon(state.spawn.arm_weapon)`. Nothing when `heldThrowableCenter` is `nullopt`.
///   From state alone, so a joined client draws a remote throw identically. `motion`: the drawn
///   body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the agent, zero with the
///   graphics setting `body_motion` off), passed to every pose call.
/// \pre `aim.frame` is a unit vector.
void addHeldThrowable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now,
                      SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                      unbound::BodyMotion const& motion);

/// \brief How many straight pieces a drawn tube's leg is cut into.
inline constexpr std::size_t k_tube_draw_segments = 16;

/// \brief How many straight pieces a drawn tube's bend is cut into: 8 (engineering: 22.5 degrees
///   per piece on a full U).
inline constexpr std::size_t k_tube_bend_draw_segments = 8;

/// \brief Over how many pieces from the root the mesh model's flattened base section rounds out.
inline constexpr std::size_t k_tube_flatten_segments = 4;

/// \brief One drawn piece of a tube: from `start` to `end` (world mm), its section's half width
///   along `across` and half depth along `normal` (both unit, orthogonal to each other and to the
///   piece).
struct TubeDrawSegment {
    unbound::Vec3<double> start;
    unbound::Vec3<double> end;
    unbound::Vec3<double> across;
    unbound::Vec3<double> normal;
    double half_width_mm;
    double half_depth_mm;
};

/// \brief The `k_tube_draw_segments + k_tube_bend_draw_segments` pieces of `curve`
///   (animation/tube_switch.hpp `TubeCurve`): with `n = k_tube_draw_segments` and `m =
///   k_tube_bend_draw_segments`, piece `i < n` runs along the leg cubic `curve.shape.leg_mm` from
///   parameter `i / n` to `(i + 1) / n`, piece `n + j` along the bend cubic `curve.shape.bend_mm`
///   from `j / m` to `(j + 1) / m`. So the chain runs from `tubeCurvePoint(curve, 0)` to
///   `tubeCurvePoint(curve, 1)` and every piece end lies on the curve. With no bend (`bend_rad`
///   0) the bend pieces have zero length and are kept.
/// \detail `flatten` true (the mesh model): with `f = curve.base_flatten` and `s = min(1, i /
///   k_tube_flatten_segments)`, the section's width : depth is `w = f + (1 - f) s` (the base
///   flattened `f : 1`, round from piece `k_tube_flatten_segments` on) at the same area as the
///   round section: `half_width = r sqrt(w)`, `half_depth = r / sqrt(w)` (`r = curve.radius_mm`).
///   `flatten` false: every piece round, both `r`. `normal` is transported along the curve: for
///   piece 0 the world up made orthogonal to the piece (world +x when that is shorter than 1e-6),
///   for every later piece the previous `normal` made orthogonal to this piece (the previous
///   `across` when that is shorter than 1e-6), normalised; `across = cross(axis, normal)` with
///   `axis` the piece's unit direction (`normal` and `across` keep the previous piece's when the
///   piece is shorter than 1e-9 mm). Pure.
[[nodiscard]] std::vector<TubeDrawSegment> tubeDrawSegments(unbound::TubeCurve const& curve,
                                                            bool flatten);

/// \brief Half length of the flat disc that closes a mesh-model striped tube at its root.
inline constexpr double k_tube_root_cap_half_length_mm = 1.0;

/// \brief The skin rings of a tube cut into `segments` (as `tubeDrawSegments` returns them): one
///   ring per piece start, `{start, across * half_width_mm, normal * half_depth_mm}` of that piece,
///   then one ring at the last piece's end with the last piece's frame and section. `n` pieces give
///   `n + 1` rings; no pieces give no ring. Pure.
/// \detail Ring `j`'s `across_mm x normal_mm` is `-(half_width_j * half_depth_j) * axis_j` for the
///   frames `tubeDrawSegments` builds, so the rings meet `EntityRenderer::addSkinnedTube`'s `\pre`.
///   A zero-length piece gives two rings at one centre.
[[nodiscard]] std::vector<unbound::render3d::TubeRing> tubeArmSkinRings(
    std::span<TubeDrawSegment const> segments);

/// \brief The CORE-style tubes of `state` (`tubeCurves(state, aim, now, motion, presentation)`,
///   animation/tube_switch.hpp), each as its `tubeDrawSegments`. `k_capsule` and `k_body`: a chain
///   of capsules (an oriented cylinder per piece of `radius_mm`, a sphere of the same radius at
///   every piece's start and at the end) in `armor_color`. `k_mesh` with `aux_style ==
///   k_striped_tube`: per curve, with `S = tubeDrawSegments(curve, true)` non-empty, one
///   `addSkinnedTube(tubeArmSkinRings(S), {armor_color, armor_color, armor_color, body_color},
///   glowForAlpha(k_glow_tube_stripe, 1))` (the skin's three emissive bands are the stripes, so
///   the bloom pass picks them up); one `addOrientedEllipticCylinder` of `S[0]`'s across, normal,
///   half width and half depth and half length `k_tube_root_cap_half_length_mm`, centred that far
///   behind `S[0].start` along piece 0's axis (`cross(normal, across)` when piece 0 is shorter
///   than 1e-6 mm), so its outer face lies on the first ring; and `addSphere(S.back().end,
///   S.back().half_depth_mm, armor_color)`. Three draws per tube. `k_mesh`
///   with `k_telescoping` instead draws per curve `T` `addTelescopingTube(telescopeTube(
///   sampleTube(spans, k_tube_draw_segments, T.radius_mm, T.radius_mm), k_telescope_aux_sleeves),
///   armor_color, eyeOrbColor(body_color), k_glow_peak_telescope_ring)` with `spans`
///   `{CubicSpan{T.shape.leg_mm}, CubicSpan{T.shape.bend_mm}}` when `T.shape.bend_rad > 0` and
///   `{CubicSpan{T.shape.leg_mm}}` otherwise. `k_capsule` and `k_body` ignore `aux_style`. From
///   state alone, so a joined client draws the same. The 2D renderer draws no tubes.
/// \pre `aim.frame` is a unit vector; as `tubeCurves`.
/// \todo ISSUE 26-10-19-03 Tubes read as rails, not CORE tubes
void addTubeArms(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                 unbound::WeaponAim const& aim, unbound::TickPoint now,
                 unbound::BodyMotion const& motion, SuitModel model, SDL_FColor armor_color,
                 SDL_FColor body_color, AuxArmStyle aux_style);

/// \brief What `addSidearmHarness` draws: the ring's centreline loop, its bar radius and colour.
struct SidearmHarnessDraw {
    unbound::SidearmRing ring;
    unbound::Length bar_radius;
    SDL_FColor color;
};

/// \brief The side arm's link at rest and on its arc: when `s = sidearmHandShare(state,
///   presentation, now)` is engaged with `s < 1` and `sidearmSnapPoseOf(state, aim, now, motion,
///   presentation)` is engaged (`p`): `{p.ring, k_sidearm_ring_bar_radius,
///   k_forearm_mount_color}`; nullopt otherwise: no side arm, or the gun in the hand (`s == 1`,
///   the round end and legs would cross the hand and wrist). On the arc the legs may cross a wide
///   side arm's body, and at rest they cross an impaler or imploder XS whose limbs are still
///   unfolded; both are accepted. From state alone, so a joined client draws the same. Pure.
/// \pre `aim.frame` unit; as `humanArmPoses`.
/// \todo ISSUE 26-11-29-06 Side-arm hand contacts left
/// \todo ISSUE 26-12-01-08 Side-arm fork reads as an outline box and shimmers
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);

/// \brief `sidearmHarnessDraw(state, presentation, aim, now, motion)` on an already solved torso
///   and right arm: with `torso == torsoSkeletonPose(state, aim.frame, motion)` and `right ==
///   humanArmPoses(state, aim, now, motion, presentation).right` it equals that call bit for bit
///   and solves neither. With `s = sidearmHandShare(state, presentation, now)`: nullopt when `s` is
///   empty or `*s >= 1`, or when `state` has no side-arm slot; else `{sidearmSnapPose(suit, w,
///   forearmBone(torso, right, k_right), right, *s).ring, k_sidearm_ring_bar_radius,
///   k_forearm_mount_color}` with `w` the weapon in `*sidearmSlot(state)`. Pure.
/// \pre `torso` and `right` as above for some aim, motion and the same `state`, `presentation`
///   and `now`; other values give a harness on those poses, with no promise beyond the formula.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, unbound::SkeletonPose const& torso, unbound::HumanArmPose const& right);

/// \brief Emits `sidearmHarnessDraw(state, presentation, aim, now, motion)` when engaged: for
///   each `i` of the link's `n = k_sidearm_ring_point_count` points, one `addOrientedCylinder`
///   from `points[i]` to `points[(i + 1) % n]` (centre the midpoint, axis the unit direction,
///   radius `bar_radius`, half length half the distance, the colour) and one `addSphere(points[i],
///   bar_radius, colour)` (the bends); nothing otherwise. The 2D renderer draws no link.
/// \pre as `sidearmHarnessDraw`.
void addSidearmHarness(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::PlayerState const& state,
                       unbound::AgentPresentation const& presentation,
                       unbound::WeaponAim const& aim, unbound::TickPoint now,
                       unbound::BodyMotion const& motion);

/// \brief What `addMeleeRail` draws: the rail's box and colour.
struct MeleeRailDraw {
    unbound::WeaponBoxPose rail;
    SDL_FColor color;
};

/// \brief The melee rail on the drawn left forearm: when the melee slot holds a weapon,
///   `{meleeRailBox(suit, forearmBone(T, A.left, k_left)), k_forearm_mount_color}` (`T =
///   torsoSkeletonPose(state, aim.frame, motion)`, `A = humanArmPoses(state, aim, now, motion,
///   presentation)`); nullopt when the melee slot holds `k_none`. From state alone, so a joined
///   client draws the same. Pure.
/// \pre as `sidearmHarnessDraw`.
[[nodiscard]] std::optional<MeleeRailDraw> meleeRailDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);

/// \brief `meleeRailDraw(state, presentation, aim, now, motion)` on an already solved torso and
///   left arm: nullopt when the melee slot holds `k_none`; else `{meleeRailBox(suit,
///   forearmBone(torso, left, k_left)), k_forearm_mount_color}`. With `torso ==
///   torsoSkeletonPose(state, aim.frame, motion)` and `left == humanArmPoses(state, aim, now,
///   motion, presentation).left` it equals that call bit for bit and solves neither. Pure.
[[nodiscard]] std::optional<MeleeRailDraw> meleeRailDraw(unbound::PlayerState const& state,
                                                         unbound::SkeletonPose const& torso,
                                                         unbound::HumanArmPose const& left);

/// \brief Emits `meleeRailDraw(state, presentation, aim, now, motion)` when engaged: one
///   `addOrientedBox` (the rail's centre, half extents, axes, colour); nothing otherwise. The 2D
///   renderer draws no rail.
/// \pre as `meleeRailDraw`.
void addMeleeRail(unbound::render3d::EntityRenderer& entity_renderer,
                  unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                  unbound::WeaponAim const& aim, unbound::TickPoint now,
                  unbound::BodyMotion const& motion);

/// \brief The carrier arms of `state`: first the side arm's link (what `addSidearmHarness(
///   entity_renderer, state, presentation, aim, now, motion)` draws, from `sidearmHarnessDraw(
///   state, presentation, now, poses.torso, poses.arms.right)`, in every `model`), then the melee
///   rail (what `addMeleeRail(entity_renderer, state, presentation, aim, now, motion)` draws, from
///   `meleeRailDraw(state, poses.torso, poses.arms.left)`, in every `model`), then its tubes
///   (`addTubeArms(entity_renderer, state, presentation, aim, now, motion, model, armor_color,
///   body_color, aux_style)`), then the heavy's large arm when the suit has one (`largeArmPose`,
///   animation/large_arm_pose.hpp) with its gripper (`largeGripperPose(arm, state,
///   poses.weapon_boxes, poses.torso)`, animation/gripper_pose.hpp): in every `model` but `k_mesh`
///   a sphere of `segment_radius * k_arm_elbow_joint_radius_scale` at `joint[0]` and `joint[1]` and
///   a cylinder of `segment_radius` from `joint[0]` to `joint[1]` and from `joint[1]` to the
///   gripper's `hub_center`, then the gripper (a sphere of `hub_radius` at `hub_center` and each of
///   its `count` digit boxes via `addOrientedBox`), everything in `body_color` darkened by
///   `k_arm_darken_scale` (`meshes` and `effect_color` not read); in `k_mesh` as `addArm`'s
///   `k_mesh` branch with `armMeshDraws(state, aim, now, {}, motion, meshes, RobotArm::k_large)`
///   (meshes in `suitMeshPalette(armor_color, body_color, effect_color)`, fallbacks as primitives
///   in the darkened body colour); `k_mesh` with `factionStyle(meshes.faction).arms ==
///   k_tentacle`: the collar sphere, `addStripedTube` of the sampled `robotArmCurve` and
///   `gripperMeshDraws`, as `addArm` with `RobotArm::k_large`; `k_telescoping`: as `addArm`'s
///   `k_telescoping` with `RobotArm::k_large` and `k_telescope_large_sleeves` sleeves. The tubes'
///   `aux_style` is `factionStyle(meshes.faction).aux_arms`. From state alone, so a joined client
///   draws the same. `motion`:
///   the drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the agent, zero with
///   the graphics setting `body_motion` off), passed to every pose call.
/// \pre `aim.frame` is a unit vector; as `largeArmPose` and `tubeCurves`; for `k_mesh`,
///   `meshes.arm` filled for the suit.
/// \pre `poses == suitPoseFrame(state, presentation, aim, now, motion)` for this call's
///   arguments; then the draws are those the call made with its own solves, in the same order, bit
///   for bit, and the call solves no torso, arm or weapon box itself (it still solves
///   `largeArmPose` and the tube curves). Other frames: draws of those poses, no further promise.
/// \todo ISSUE 26-09-30-01 Fix gripper, hand and held-item art
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
void addCarrierArms(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now, SDL_FColor body_color,
                    unbound::BodyMotion const& motion, SuitModel model, SuitMeshTable const& meshes,
                    SDL_FColor armor_color, SDL_FColor effect_color, SuitPoseFrame const& poses);

/// \brief The front-face centre of the arm launcher as `addArmWeaponBox` draws it, mm world:
///   with pose = armWeaponBoxPose(state, aim, now, motion, presentation),
///   pose.center + pose.forward * pose.half_extents.z.
/// \pre `aim.frame` unit; `state.live.arm.item == ArmItem::k_grapple`; every field of `motion`
///   finite (armWeaponBoxPose's preconditions).
/// \detail At ready weight 1 (the hook flying or attached, or a cast tick) the launcher is its
///   held pose, so the result lies on `grappleMuzzlePoint(state, aim.frame)` within 1 mm; while
///   the arm readies or stows it follows the drawn box. Pure.
[[nodiscard]] unbound::render3d::Vec3 grappleLauncherFront(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);

/// \brief The hook head `addGrappleLine` draws: its centre and radius (mm).
struct GrappleHookHead {
    unbound::render3d::Vec3 center_mm{};
    double radius_mm = 0.0;
};

/// \brief The hook head of `state`'s rope as `addGrappleLine` draws it: while the hook flies or
///   holds (`k_flying`, `k_attached`) and the rope polyline (`grappleRopeGeometry` of the rope
///   path, as in `addGrappleLine`) has at least two points, centred on that polyline's last point
///   with radius max(the `k_grapple_hook` body radius, the centre's distance to `camera_pos_mm` *
///   `k_grapple_hook_target_px` / 2 / `viewport_px_per_radian`); nullopt otherwise (`k_idle`,
///   `k_retracting`). Pure.
/// \pre as `addGrappleLine`.
[[nodiscard]] std::optional<GrappleHookHead> grappleHookHead(
    unbound::PlayerState const& state, unbound::GameMap const& map,
    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
    unbound::TickPoint now, unbound::BodyMotion const& motion,
    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian);

/// \brief The grapple rope (a polyline with a screen-space width bound): draws
///   `animation/grapple_pose.hpp`'s `grappleRopeGeometry(state, ropePath(state.live.grapple,
///   hand, state.live.grapple.anchor, map.structures).points_mm, hand)` (kinematics/rope.hpp) with
///   hand = `grappleLauncherFront(state, presentation, aim, now, motion)` (the drawn launcher's
///   front-face centre), so the rope leaves the launcher wherever it is drawn, also while it swings
///   back on a retract or a stow; at ready weight 1 hand is the launcher's muzzle. Drawn as opaque
///   cylinders in `k_grapple_line_color`. The bends are `state`'s own pivots, with their arcs; the
///   caller gives a state whose pivots suit a rope from the launcher (app/drawn_ropes.hpp), not the
///   sim's, which suit one from the capsule centre. While the hook flies or holds (`k_flying`,
///   `k_attached`) a hook head is added at the rope's last point: an opaque sphere in
///   `k_grapple_hook_color` of `grappleHookHead`'s centre and radius. Draws nothing when
///   `grappleRopeGeometry` returns fewer than two points (a `k_idle` grapple) or for a segment
///   whose own two points coincide (a degenerate, zero-length leg -- skipped, not a reason to skip
///   the rest of the polyline). From state alone, so a joined client draws a remote hook in flight,
///   its pivots and its retract identically -- an attached rope's anchor follows a hooked
///   agent/flag every tick (`applyGrappleTethers`), so the last leg stays attached to it, not a
///   fixed cast point.
/// \detail A fixed physical cylinder radius reads as a wide opaque wedge in first person, where
///   `camera_pos_mm` can sit right at a segment's own near end and view the cylinder end-on. Two
///   corrections per segment, both keyed off `camera_pos_mm`: (1) the near end is pushed out along
///   that segment's own direction to at least `render::k_grapple_line_min_camera_distance_mm` from
///   the camera before drawing (a no-op once it already is, e.g. every remote agent's own rope, and
///   never past the segment's own midpoint). The first leg (i == 0) is never pushed while the phase
///   is k_flying or k_attached: it starts at grappleLauncherFront, on the drawn launcher, in every
///   view. k_retracting pushes every leg as above; (2) the segment is drawn as consecutive pieces,
///   each at most a quarter of its start's camera distance (floored at that minimum distance) long,
///   whose radius is its closer end's camera distance (floored the same way) times
///   `render::k_grapple_line_target_px` / 2 / `viewport_px_per_radian`
///   (`viewport_height_px / vertical_fov_rad` of the camera drawing this frame), floored at
///   `render::k_grapple_line_min_radius_mm`; so the cord subtends close to the target width all
///   the way to the hook at any range, instead of thinning below a pixel along a long leg seen
///   from its near end.
/// \pre `aim.frame` is a unit vector; `viewport_px_per_radian > 0`.
/// \detail `presentation`, `now` and `motion` are the agent's, as `addArmWeaponBox` gets them.
void addGrappleLine(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::GameMap const& map,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now, unbound::BodyMotion const& motion,
                    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian);

/// \brief Draws `tube` as one even translucent capsule tube: per consecutive centre pair farther
///   apart than 1 mm, an UNCAPPED translucent cylinder wall of `tube.radius_mm`
///   (`EntityRenderer::addTranslucentOrientedTube`; a closer pair is skipped and the rest of the
///   polyline still drawn), and a translucent sphere of the same radius at the first and at the
///   last centre only, all in `tube.color` with its alpha. No flat cap is drawn between segments.
///   Nothing for fewer than 2 centres.
void addTrajectoryTube(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::TrajectoryTube const& tube);

/// \brief Draws the grapple aim help from `start_mm` along the flight, and its end by outcome.
/// \detail The drawn polyline is `start_mm`, then `aim.path_mm[1..]` (path_mm[0], the sim's
///   launch origin from the tick state, is replaced by the caller's drawn launcher front). Each
///   consecutive pair is drawn in `addMarkerBeam`'s pieces (same piece lengths, radius
///   max(k_grapple_line_min_radius_mm, farthest camera distance * k_marker_beam_target_px / 2 /
///   viewport_px_per_radian)) but with NO near-camera push on any segment (start offset 0).
///   - `aim.orb` set (the cast attaches): opaque cylinders in fullValueColor(path_color) with glow
///     k_glow_peak_marker_beam, as addMarkerBeam; then the orb, `addSphere` when `orb.opaque`,
///     else `addTranslucentSphere`, at center_mm with radius_mm and its colour.
///   - `aim.orb` empty (the cast would not attach: ground hit or miss): uncapped translucent tubes
///     (`addTranslucentOrientedTube`) in fullValueColor(path_color)'s RGB at alpha
///     k_grapple_aim_no_attach_alpha, glow 0; no orb. The red X at the end is drawn by
///     drawGrappleNoAttachMark3d (hud_overlays_3d.hpp), not here.
///   Fewer than two path points: nothing. A zero-length pair is skipped, the rest still drawn.
/// \pre `viewport_px_per_radian > 0`.
/// \todo ISSUE 26-09-28-04 Aim aids art: 1 px beam, owner's body blocks beam
void addGrappleAim(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::GrappleAimOverlay const& aim, unbound::render3d::Vec3 const& start_mm,
                   unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian);

/// \brief How far along `beam` (from `start_mm` toward `end_mm`, in mm) its drawn part starts.
/// \detail 0 when `beam.wrist_agent` is set (a wrist laser starts on its box, in every view),
///   also when `wristAnchoredBeam` could not anchor it and left `start_mm` at the fallback (the
///   field stays set, so that beam skips the push-out too). For
///   a beam without `wrist_agent`: `min(k_grapple_line_min_camera_distance_mm, length / 2)` when
///   `start_mm` is strictly closer than `k_grapple_line_min_camera_distance_mm` to
///   `camera_pos_mm`, else 0 (`length` = `|end_mm - start_mm|`; a zero-length beam gives 0). Never
///   negative, never above `length / 2`. Pure.
[[nodiscard]] double markerBeamStartOffsetMm(unbound::MarkerBeam const& beam,
                                             unbound::render3d::Vec3 const& camera_pos_mm);

/// \brief `color`'s RGB divided by its largest channel (full value, same hue, never lifted toward
///   white), alpha kept; opaque white with `color`'s alpha when every channel is 0. Pure.
[[nodiscard]] SDL_FColor fullValueColor(unbound::RenderColor color);

/// \brief Draws `beam` as an unbroken chain of opaque, emissive cylinders in
///   `fullValueColor(beam.color)` from
///   `markerBeamStartOffsetMm(beam, camera_pos_mm)` along the beam to `end_mm`, each with glow
///   `k_glow_peak_marker_beam`, every point at least `k_marker_beam_target_px` wide
///   on screen; nothing when start and end coincide.
/// \detail From the start offset, consecutive segments each span
///   `max(k_grapple_line_min_camera_distance_mm,
///   k_marker_beam_segment_distance_fraction * max(d_near, k_grapple_line_min_camera_distance_mm))`
///   (d_near = the segment start's camera distance), clipped to the end; the
///   `k_marker_beam_max_segments`-th segment runs to `end_mm`. Each segment's radius is
///   `max(k_grapple_line_min_radius_mm, d_far * half_angle)` with d_far the larger camera distance
///   of its two ends (floored at k_grapple_line_min_camera_distance_mm) and `half_angle =
///   k_marker_beam_target_px / 2 / viewport_px_per_radian`; the distance to a segment is largest
///   at one of its ends, so no point of the beam is drawn thinner than the target. With the
///   renderer's glow percent at 0 the glow is ignored and the beam draws without glow, as before.
/// \pre `viewport_px_per_radian > 0`.
/// \todo ISSUE 26-09-28-00 Fix trajectory preview beam visibility, seams and test gaps
/// \todo ISSUE 26-09-30-00 Fix wrist laser and turret beam glow, lag and nits
void addMarkerBeam(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                   double viewport_px_per_radian);

/// \brief Draws the wrist laser's hit dot: an opaque, emissive sphere in
///   `fullValueColor(beam.color)` centred `radius` short of `beam.end_mm` on the line from
///   `camera_pos_mm` to `beam.end_mm` (at `beam.end_mm` when the two coincide), with glow
///   `k_glow_peak_marker_beam`, its radius `max(k_grapple_line_min_radius_mm, d *
///   k_laser_dot_target_px / 2 / viewport_px_per_radian)` with d = max(|end_mm - camera_pos_mm|,
///   k_grapple_line_min_camera_distance_mm), so it is `k_laser_dot_target_px` wide on screen at any
///   distance; nothing unless `beam.wrist_agent` is set and `beam.hit`. With the renderer's glow
///   percent at 0 the glow is ignored, as for the beam.
/// \pre `viewport_px_per_radian > 0`.
/// \detail The radius scales with the camera distance so the sphere's angular size, and with it
///   its on-screen width, stays fixed; the floors keep it from vanishing at the camera. Pulling
///   the centre toward the camera by the radius puts the sphere's far point at `end_mm` and keeps
///   it at the same screen position as `end_mm`; a surface facing the camera leaves the sphere
///   wholly in front of it, while at a grazing view the surface can hide part of it.
void addLaserHitDot(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                    double viewport_px_per_radian);

/// \brief `beam` with its start moved to the front face of the wrist laser box as drawn this
///   frame: the beam starts at `wristLaserPoint` of the interpolated agent at the drawn pose time,
///   on the body as the renderer draws it this frame.
/// \detail With `tick = tickFromNanos(scene.pose_ns)` and `m(id) = heldBodyMotion(hold, id)` (the
///   motion the named agent's body is drawn with; zero when `hold` has no entry for it): when
///   `beam.wrist_agent` is empty, `beam` unchanged; when it names the ego (`scene.ego_has_body`
///   and `scene.ego.spawn.agent_id`), `start_mm = wristLaserPoint(scene.ego, ego_aim, tick,
///   m(scene.ego.spawn.agent_id), scene.ego_presentation)` (`ego_aim` the aim the ego's body is
///   drawn with); else when it names the first `scene.agents` entry with that id, `start_mm =
///   wristLaserPoint(agent.state, weaponAimOf(agent.state, scene.aim_clamp), tick,
///   m(agent.state.agent_id), agent.presentation)`; otherwise `beam` unchanged (the fallback
///   start). `scene.ego`/`scene.agents` are `buildFrameScene`'s interpolated, sub-tick posed
///   states, so the start is the drawn box's front face. `end_mm` and `color` are never changed
///   (the end stays the cast from the snapshot state, at most a tick of travel away from the drawn
///   one). Pure.
/// \pre `ego_aim.frame` unit; every named agent's state as `humanArmPoses`.
[[nodiscard]] unbound::MarkerBeam wristAnchoredBeam(unbound::MarkerBeam beam,
                                                    unbound::FrameScene const& scene,
                                                    unbound::WeaponAim const& ego_aim,
                                                    unbound::BodyMotionHold const& hold);

/// \brief Adds `state`'s suit body as posed by `posedBodyPartPoses(state, aim, now, motion)`
///   (animation/body_pose.hpp: the static body facing `aim.frame`'s heading with the human arms
///   holding what the current carrier holds). `k_capsule`: the suit's capsule mesh in `armor_color`
///   (the team role)
///   (`addCapsule(suitMeshIndex(suit), feet, armor_color)`). `k_mesh`:
///   per entry of `suitMeshDraws(state, aim, now, motion, meshes, SuitMeshScope::k_whole,
///   mesh_armor)`, in order, one `addRigidMesh(draw.mesh, draw.origin, draw.right, draw.up,
///   draw.forward, suitBodyPalette(armor_color, body_color, effect_color,
///   factionStyle(meshes.faction).mesh.skin),
///   k_glow_peak_suit_seam * draw.glow_share, draw.skin)`, or for a `translucent` draw one
///   `addTranslucentRigidMesh` with that palette, glow and skin at `k_core_dome_alpha`; a draw
///   with a `carry` goes through `addBlendedRigidMesh` (`addTranslucentBlendedRigidMesh`) with
///   those frames instead. `k_body`: per part `i` except the
///   `k_backpack` part (the pack is not drawn; the orbs still ride its posed frame), one
///   `addRigidMesh(meshes.mannequin_mesh[suit][i], frame_origin, frame_right, frame_up,
///   frame_forward, mannequinPalette(armor_color, body_color), 0)` on the part's posed bone frame
///   (no glow), the `k_pelvis` part through `addBlendedRigidMesh` with `seatCarryFrames(suit,
///   poses)` of the posed parts; the hands are the `k_hand` parts (the fourteen-box hand of
///   animation/hand_pose.hpp is not drawn). `k_mesh` then, when `helmetOpticsDraw(state,
///   presentation, aim, now, motion, meshes)` has a value, draws it with one `addRigidMesh` with
///   all four palette entries `eyeOrbColor(body_color)` and glow `glowForAlpha(k_glow_suit_optics,
///   1)`, and no optic spheres. Otherwise `k_mesh`, and `k_body` always, draw the helmet optics of
///   `eyeOrbPosesOn(state, posedSkeleton(state, aim, now, motion), seat)` (animation/body_pose.hpp;
///   `seat` `k_mesh` for `k_mesh`, `k_drawn` for `k_body`; `2 * armorLayout(suit).eyes_per_side`
///   optics), each `addSphere(center, radius, eyeOrbColor(body_color),
///   glowForAlpha(k_glow_suit_optics, 1))` (the player colour in a dark shade, so the glow keeps
///   its hue, entity_visual_tuning.hpp). `k_mesh` on a faction whose helmet is `k_twin_domes` then
///   draws the beard: when `coreBeardDrawn(projectedSizePx(c, r))` for the first sample (`c`, `r`)
///   of the first path of `coreBeardTubes(posedSkeleton(...), suit)` (render/core_beard.hpp), one
///   `addStripedTube(path, armor_color, eyeOrbColor(effect_color), k_core_beard_stripe_glow)` per
///   path. No other model and no other helmet style draws a beard. Then the
///   wrist laser box `wristLaserBox(state, aim, now, motion)` (animation/human_arm_pose.hpp) as one
///   `addOrientedBox` in `body_color` (the player colour). `armor_color` and `meshes` are not read
///   for `k_capsule`; `effect_color` is read for `k_mesh` only. `k_capsule` draws no orb and no box
///   (and ignores `motion`: the capsule is the collision shape). `motion`: the drawn body's motion
///   (`BodyMotion`, the renderer's `heldBodyMotion` of the agent, zero with the graphics setting
///   `body_motion` off), passed to every pose call. `mesh_armor`: whether `k_mesh` draws the armour
///   layer (`FrameScene::mesh_armor`); read by `k_mesh` only.
/// \pre as `posedBodyPartPoses` (`aim.frame` unit).
/// \todo ISSUE 26-10-12-01 No test seam for which suit meshes the entity renderer draws
/// \todo ISSUE 26-09-28-06 Give visor and undersuit colours their own roles
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it. The posed body is built on `poses.arms`: `posedSkeleton(state, aim,
///   poses.arms, motion)`, its `bodyPartPosesOn` and `humanHandPoses` on `poses.arms`.
/// \pre `poses == suitPoseFrame(state, presentation, aim, now, motion)` for this call's
///   arguments; then the draws are those the call made with its own solves, in the same order, bit
///   for bit, and the call solves no torso, arm or weapon box itself. Other frames: draws of
///   those poses, no further promise.
void addSuitBody(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                 unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                 SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                 SDL_FColor effect_color, unbound::BodyMotion const& motion, bool mesh_armor,
                 SuitPoseFrame const& poses);

/// \brief The first-person arms of `state`, from `posedBodyPartPoses(state, aim, now, motion)`,
///   both sides: shoulder joint, upper arm, elbow joint, forearm and hand in every model.
///   `k_mesh`: one draw (`addSuitBody`'s rule, translucent or not) per entry of
///   `suitMeshDraws(state, aim, now, motion, meshes, SuitMeshScope::k_first_person_arms,
///   mesh_armor)`, in order, in `suitBodyPalette(armor_color, body_color, effect_color,
///   factionStyle(meshes.faction).mesh.skin)` with `k_glow_peak_suit_seam` times
///   `draw.glow_share`. Any
///   other model: the arm-side parts (`k_shoulder_joint`, `k_upper_arm`, `k_elbow_joint`,
///   `k_forearm`, `k_hand`), each its mesh from `meshes.mannequin_mesh` on its bone frame in
///   `mannequinPalette(armor_color, body_color)` without glow. Then the wrist laser box on the back
///   of the left hand (`wristLaserBox`, one `addOrientedBox` in `body_color` (the player colour)),
///   all with `motion`. No eye orb and no fourteen-box hand. The 3D backend does not call it for
///   `k_capsule`.
///   `motion`: the drawn body's motion (`BodyMotion`, the renderer's `heldBodyMotion` of the
///   agent, zero with the graphics setting `body_motion` off), passed to every pose call.
///   `mesh_armor`: as `addSuitBody`'s.
/// \pre as `posedBodyPartPoses` (`aim.frame` unit).
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \todo ISSUE 26-10-24-08 Mannequin forearm shows white ring bands in first person
void addFirstPersonArms(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation,
                        unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                        SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                        SDL_FColor effect_color, unbound::BodyMotion const& motion,
                        bool mesh_armor);

/// \brief The ego's headless first-person body (`self_view` high) of `state`, from
///   `posedBodyPartPoses(state, aim, now, motion)`. `k_mesh`: one draw (`addSuitBody`'s rule,
///   translucent or not) per entry of `suitMeshDraws(state, presentation, aim, now, motion, meshes,
///   SuitMeshScope::k_first_person_body, mesh_armor)`, in order, in
///   `suitBodyPalette(armor_color, body_color, effect_color,
///   factionStyle(meshes.faction).mesh.skin)` with `k_glow_peak_suit_seam` times
///   `draw.glow_share` (as
///   `addSuitBody`'s `k_mesh`). Any other model: per part as `addSuitBody`'s `k_body` (mannequin
///   mesh on its bone frame in `mannequinPalette(armor_color, body_color)`, no glow, the pelvis
///   blended with its seat carry, backpack not drawn) except the `k_head` and `k_jaw` parts. Then
///   the wrist laser box (`wristLaserBox`, one `addOrientedBox` in `body_color` (the player
///   colour)). Never the helmet optics. The 3D backend does not call it for `k_capsule`. `motion`,
///   `mesh_armor`, `presentation`: as `addFirstPersonArms`'.
/// \pre as `posedBodyPartPoses` (`aim.frame` unit).
/// \todo ISSUE 26-10-24-05 First person at self_view high: chest and collar fill the look-down view
void addFirstPersonBody(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation,
                        unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                        SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                        SDL_FColor effect_color, unbound::BodyMotion const& motion,
                        bool mesh_armor);

/// \brief Draws every piece of `pieces` (render/debris.hpp) at pose time `pose_ns` while
///   `debrisAlpha(pose_ns - born_ns)` is above 0 (a piece at alpha 0 draws nothing). A piece with
///   `part_index < k_body_part_max` draws on its frame (`frame_origin`, `frame_right`, `frame_up`,
///   `frame_forward`), with `meshes = (piece.gender == Gender::k_female ? female_tables :
///   tables)[factionIndex(piece.faction)]`: with `model == k_mesh`
///   `meshes.base_mesh[suit_type][part_index]`, then
///   `meshes.armor_mesh[suit_type][part_index]` when it has a value (never affected by
///   `FrameScene::mesh_armor`), each in its `palette` with `k_glow_peak_suit_seam` and
///   `drawPatternOf(factionStyle(piece.faction).mesh.skin)`, and a piece whose part is the suit's
///   `k_head` part (`part.kind`) then also draws `meshes.optics_mesh[suit_type]`, when it has a
///   value, in the same way (its domes take the palette's emissive entry) but for the pattern,
///   `k_glass_orb` on a `k_twin_domes` helmet;
///   with any other model one mesh, `meshes.mannequin_mesh[suit_type][part_index]` in its
///   `body_palette` without glow and with `k_none`, and nothing for a piece whose part is the
///   suit's `k_backpack` part (`part.kind`; the pack is not drawn); `addRigidMesh` while the alpha
///   is 1, `addTranslucentRigidMesh` with that alpha below 1. With `model == k_mesh` the piece then
///   draws `meshes.shell_mesh[suit_type][part_index]`, when it has a value, always with
///   `addTranslucentRigidMesh` at `k_core_dome_alpha * alpha`, same palette, glow times
///   `k_core_dome_glow_share`, pattern `k_milk_shell`. A piece with `part_index >=
///   k_body_part_max` draws nothing.
/// \todo ISSUE 26-12-17-13 addDebris draws are not observable in tests
void addDebris(unbound::render3d::EntityRenderer& entity_renderer,
               std::span<DebrisPiece const> pieces, std::int64_t pose_ns, SuitModel model,
               std::span<SuitMeshTable const, k_faction_count> tables,
               std::span<SuitMeshTable const, k_faction_count> female_tables);

}  // namespace unbound::render

#endif  // UNBOUND_APP_ENTITY_EFFECTS_HPP
