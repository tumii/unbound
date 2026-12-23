/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_effects.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/baton_parts.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/grapple_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_hover_fan.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/buckler_flash.hpp"
#include "src/unbound/render/core_beard.hpp"
#include "src/unbound/render/course_prop.hpp"
#include "src/unbound/render/detail_level.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/grapple_aim_mark.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/render/rigid_blend.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "src/unbound/render/tube_skin.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/kinematics/steer.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

namespace unbound::render {

namespace {

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3<unbound::Length> const& v) {
    return {v.x.numerical_value_in(unbound::mm), v.y.numerical_value_in(unbound::mm),
            v.z.numerical_value_in(unbound::mm)};
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3<double> const& v) { return {v.x, v.y, v.z}; }

unbound::render3d::Vec3 toRenderDir(unbound::Vec3<double> const& v) { return {v.x, v.y, v.z}; }

SDL_FColor withAlpha(SDL_FColor c, float alpha) { return {c.r, c.g, c.b, alpha}; }

SDL_FColor scaledRgb(SDL_FColor c, double scale) {
    return {static_cast<float>(c.r * scale), static_cast<float>(c.g * scale),
            static_cast<float>(c.b * scale), c.a};
}

SDL_FColor lerpToWhite(SDL_FColor c, float t) {
    return {c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}

/// \brief Rotates the unit vector `v` about the unit `axis` by `angle_rad` (Rodrigues' rotation
///   formula).
/// \pre `v`/`axis` are unit length; `axis` is not required to be perpendicular to `v`.
unbound::Vec3<double> rotateAboutUnitAxis(unbound::Vec3<double> const& v,
                                          unbound::Vec3<double> const& axis, double angle_rad) {
    double const cos_a = std::cos(angle_rad);
    double const sin_a = std::sin(angle_rad);
    return v * cos_a + cross(axis, v) * sin_a + axis * (dot(axis, v) * (1.0 - cos_a));
}

/// \brief The wrist laser stud `wristLaserBox(state.spawn.suit_type, left_arm)` as one oriented box
///   in `player_color`, without glow.
/// \pre `left_arm` is the left arm of `humanArmPoses` for the drawn state.
/// \todo ISSUE 26-09-30-09 Wrist laser box mount, clearance and nits
void addWristLaserBox(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::HumanArmPose const& left_arm,
                      SDL_FColor player_color) {
    unbound::WeaponBoxPose const box = unbound::wristLaserBox(state.spawn.suit_type, left_arm);
    entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                   toRenderDir(box.forward), toRenderDir(box.right),
                                   toRenderDir(box.up), player_color);
}

/// \brief The glowing optics of `state`'s suit seated on `seat`'s helmet on the head bone of
///   `pose` (`eyeOrbPosesOn`), each `addSphere(center, radius, eyeOrbColor(body_color),
///   glowForAlpha(k_glow_suit_optics, 1))`.
void addEyeOrbs(unbound::render3d::EntityRenderer& entity_renderer,
                unbound::PlayerState const& state, unbound::SkeletonPose const& pose,
                SDL_FColor body_color, unbound::EyeSeat seat) {
    float const glow = glowForAlpha(k_glow_suit_optics, 1.0f);
    SDL_FColor const color = eyeOrbColor(body_color);
    unbound::EyeOrbPoses const orbs = unbound::eyeOrbPosesOn(state, pose, seat);
    for (std::size_t i = 0; i < orbs.count; ++i) {
        unbound::EyeOrbPose const& orb = orbs.orbs[i];
        entity_renderer.addSphere(toRenderVec3(orb.center),
                                  orb.radius.numerical_value_in(unbound::mm), color, glow);
    }
}

/// \brief A posed `k_rounded_box` part drawn as `roundedBoxSolids(part)`: the two boxes via
///   `addOrientedBox`, the four cylinders via `addOrientedCylinder`, all in `color`.
void addRoundedBoxPart(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::WeaponPartPose const& part, SDL_FColor color) {
    RoundedBoxSolids const solids = roundedBoxSolids(part);
    for (unbound::WeaponBoxPose const& box : solids.boxes) {
        entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                       toRenderDir(box.forward), toRenderDir(box.right),
                                       toRenderDir(box.up), color);
    }
    for (unbound::WeaponBoxPose const& cylinder : solids.cylinders) {
        entity_renderer.addOrientedCylinder(
            toRenderVec3(cylinder.center), toRenderDir(cylinder.forward),
            cylinder.half_extents.x.numerical_value_in(unbound::mm),
            cylinder.half_extents.z.numerical_value_in(unbound::mm), color);
    }
}

/// \brief Draws one posed weapon part in `color`: a `k_rounded_box` via `addRoundedBoxPart`;
///   `k_box` via `addOrientedBox`, `k_cylinder` via `addOrientedCylinder` (radius
///   `half_extents.x`, half length `half_extents.z`).
void addWeaponPart(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::WeaponPartPose const& part, SDL_FColor color) {
    switch (part.shape) {
        case unbound::WeaponPartShape::k_box:
            entity_renderer.addOrientedBox(
                toRenderVec3(part.pose.center), toRenderVec3(part.pose.half_extents),
                toRenderDir(part.pose.forward), toRenderDir(part.pose.right),
                toRenderDir(part.pose.up), color);
            return;
        case unbound::WeaponPartShape::k_cylinder:
            entity_renderer.addOrientedCylinder(
                toRenderVec3(part.pose.center), toRenderDir(part.pose.forward),
                part.pose.half_extents.x.numerical_value_in(unbound::mm),
                part.pose.half_extents.z.numerical_value_in(unbound::mm), color);
            return;
        case unbound::WeaponPartShape::k_rounded_box:
            addRoundedBoxPart(entity_renderer, part, color);
            return;
    }
}

/// \brief A posed gripper: the hub sphere and each digit box via `addOrientedBox`, all in `color`.
/// \todo ISSUE 26-09-30-01 Fix gripper, hand and held-item art
void addGripper(unbound::render3d::EntityRenderer& entity_renderer,
                unbound::GripperPose const& gripper, SDL_FColor color) {
    entity_renderer.addSphere(toRenderVec3(gripper.hub_center),
                              gripper.hub_radius.numerical_value_in(unbound::mm), color);
    for (std::size_t i = 0; i < gripper.count; ++i) {
        unbound::WeaponBoxPose const& box = gripper.parts[i];
        entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                       toRenderDir(box.forward), toRenderDir(box.right),
                                       toRenderDir(box.up), color);
    }
}

/// \brief One arm segment cylinder from `start_joint` to `end_joint` (joint centre to joint
///   centre); nothing when the two coincide.
void addArmSegment(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::render3d::Vec3 const& start_joint,
                   unbound::render3d::Vec3 const& end_joint, double segment_radius_mm,
                   SDL_FColor color) {
    unbound::render3d::Vec3 const delta = end_joint - start_joint;
    double const length_mm = unbound::render3d::length(delta);
    if (length_mm <= 1e-6) return;
    entity_renderer.addOrientedCylinder(start_joint + delta * 0.5, delta * (1.0 / length_mm),
                                        segment_radius_mm, length_mm * 0.5, color);
}

/// \brief Any unit vector orthogonal to the unit `axis`.
unbound::Vec3<double> orthogonalTo(unbound::Vec3<double> const& axis) {
    unbound::Vec3<double> const reference = std::fabs(axis.z) < 0.9
                                                ? unbound::Vec3<double>{0.0, 0.0, 1.0}
                                                : unbound::Vec3<double>{1.0, 0.0, 0.0};
    return unbound::normalized(unbound::cross(reference, axis));
}

/// \brief The emissive peak of a generated suit mesh draw: `k_glow_peak_suit_seam`.
float suitMeshGlow() { return k_glow_peak_suit_seam; }

/// \brief `frame` as the renderer's placement.
unbound::render3d::RigidFrame toRigidFrame(unbound::render3d::CarryFrame const& frame) {
    return unbound::render3d::RigidFrame{.origin_mm = toRenderVec3(frame.origin),
                                         .right = toRenderDir(frame.right),
                                         .up = toRenderDir(frame.up),
                                         .forward = toRenderDir(frame.forward)};
}

/// \brief `carry` as the renderer's carry frames.
unbound::render3d::CarryFrames toCarryFrames(unbound::render3d::SeatCarry const& carry) {
    return unbound::render3d::CarryFrames{.right = toRigidFrame(carry.right),
                                          .left = toRigidFrame(carry.left)};
}

/// \brief Draws every entry of `draws` in `palette`, glowing at `suitMeshGlow()`, with its
///   `skin`, times its `glow_share`; a `translucent` entry at `k_core_dome_alpha`; an entry with a
///   `carry` blended toward those frames (`addBlendedRigidMesh`, `addTranslucentBlendedRigidMesh`).
void addSuitMeshDraws(unbound::render3d::EntityRenderer& entity_renderer,
                      std::vector<SuitMeshDraw> const& draws,
                      std::array<SDL_FColor, 4> const& palette) {
    for (SuitMeshDraw const& draw : draws) {
        float const glow = suitMeshGlow() * draw.glow_share;
        if (draw.carry.has_value()) {
            unbound::render3d::RigidFrame const frame{.origin_mm = toRenderVec3(draw.origin),
                                                      .right = toRenderDir(draw.right),
                                                      .up = toRenderDir(draw.up),
                                                      .forward = toRenderDir(draw.forward)};
            unbound::render3d::CarryFrames const carry = toCarryFrames(*draw.carry);
            if (draw.translucent) {
                entity_renderer.addTranslucentBlendedRigidMesh(draw.mesh, frame, carry, palette,
                                                               k_core_dome_alpha, glow, draw.skin);
            } else {
                entity_renderer.addBlendedRigidMesh(draw.mesh, frame, carry, palette, glow,
                                                    draw.skin);
            }
            continue;
        }
        if (draw.translucent) {
            entity_renderer.addTranslucentRigidMesh(
                draw.mesh, toRenderVec3(draw.origin), toRenderDir(draw.right), toRenderDir(draw.up),
                toRenderDir(draw.forward), palette, k_core_dome_alpha, glow, draw.skin);
            continue;
        }
        entity_renderer.addRigidMesh(draw.mesh, toRenderVec3(draw.origin), toRenderDir(draw.right),
                                     toRenderDir(draw.up), toRenderDir(draw.forward), palette, glow,
                                     draw.skin);
    }
}

/// \brief Draws `arm`'s meshes in `suitMeshPalette(armor_color, body_color, effect_color)` with
///   `suitMeshGlow()`, then its fallbacks as primitives in `body_color` darkened by
///   `k_arm_darken_scale`.
void addArmMeshDraws(unbound::render3d::EntityRenderer& entity_renderer, ArmMeshDraws const& arm,
                     SDL_FColor body_color, SDL_FColor armor_color, SDL_FColor effect_color) {
    addSuitMeshDraws(entity_renderer, arm.draws,
                     suitMeshPalette(armor_color, body_color, effect_color));
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    for (ArmFallbackBall const& ball : arm.fallback_balls) {
        entity_renderer.addSphere(toRenderVec3(ball.center),
                                  ball.radius.numerical_value_in(unbound::mm), darkened);
    }
    for (ArmFallbackSegment const& segment : arm.fallback_segments) {
        addArmSegment(entity_renderer, toRenderVec3(segment.start), toRenderVec3(segment.end),
                      segment.radius.numerical_value_in(unbound::mm), darkened);
    }
    for (unbound::WeaponBoxPose const& box : arm.fallback_boxes) {
        entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                       toRenderDir(box.forward), toRenderDir(box.right),
                                       toRenderDir(box.up), darkened);
    }
}

/// \brief The mannequin mesh indices of `suit_type`'s parts in `meshes`.
std::array<std::size_t, unbound::k_body_part_max> const& mannequinMeshesOf(
    SuitMeshTable const& meshes, unbound::suit::SuitType suit_type) {
    return meshes.mannequin_mesh[static_cast<std::size_t>(suit_type)];
}

/// \brief Mannequin mesh `mesh_index` on the posed bone frame of `part` (see `addSuitBody`'s
///   `k_body`), in `palette`, without glow; blended toward `carry` (`addBlendedRigidMesh`) when
///   given.
void addMannequinPart(unbound::render3d::EntityRenderer& entity_renderer, std::size_t mesh_index,
                      unbound::BodyPartPose const& part, std::array<SDL_FColor, 4> const& palette,
                      std::optional<unbound::render3d::SeatCarry> const& carry = std::nullopt) {
    if (carry.has_value()) {
        entity_renderer.addBlendedRigidMesh(
            mesh_index,
            unbound::render3d::RigidFrame{.origin_mm = toRenderVec3(part.frame_origin),
                                          .right = toRenderDir(part.frame_right),
                                          .up = toRenderDir(part.frame_up),
                                          .forward = toRenderDir(part.frame_forward)},
            toCarryFrames(*carry), palette, 0.0f);
        return;
    }
    entity_renderer.addRigidMesh(mesh_index, toRenderVec3(part.frame_origin),
                                 toRenderDir(part.frame_right), toRenderDir(part.frame_up),
                                 toRenderDir(part.frame_forward), palette, 0.0f);
}

/// \brief Whether `kind` is the head or the jaw: the parts the first-person body leaves out.
bool isHeadPart(unbound::BodyPartKind kind) {
    return kind == unbound::BodyPartKind::k_head || kind == unbound::BodyPartKind::k_jaw;
}

/// \brief Whether `kind` is an arm-side part (`k_shoulder_joint` through the hand): the parts
///   the first-person arms draw in every model (`suitMeshDraws`' `k_first_person_arms`, where the
///   hands are drawn as their boxes).
bool isArmSidePart(unbound::BodyPartKind kind) {
    return kind == unbound::BodyPartKind::k_shoulder_joint ||
           kind == unbound::BodyPartKind::k_upper_arm ||
           kind == unbound::BodyPartKind::k_elbow_joint ||
           kind == unbound::BodyPartKind::k_forearm || kind == unbound::BodyPartKind::k_hand;
}

}  // namespace

void addSkiDish(unbound::render3d::EntityRenderer& entity_renderer,
                std::optional<SkiDishDraw> const& draw, unbound::GameMap const& map,
                SDL_FColor effect_color, std::optional<SkiDiscLean> const& lean) {
    if (!draw.has_value()) return;
    SkiDishPose const pose =
        lean.has_value() ? leanedSkiDish(draw->pose, *lean) : skiDiscOverGround(draw->pose, map);
    auto const to_render = [](unbound::Vec3d const& v) {
        return unbound::render3d::Vec3{v.x, v.y, v.z};
    };
    SDL_FColor const color{effect_color.r, effect_color.g, effect_color.b,
                           skiDiscHalfAlpha(draw->alpha)};
    float const glow = glowForAlpha(k_glow_ski_dish, k_ski_dish_alpha);
    double const half_height_mm = pose.height_mm * 0.5;
    entity_renderer.addTranslucentDish(to_render(pose.bottom_mm), to_render(pose.up),
                                       to_render(pose.long_axis), pose.long_radius_mm,
                                       pose.short_radius_mm, half_height_mm, color, glow);
    entity_renderer.addTranslucentDish(to_render(pose.bottom_mm + pose.up * pose.height_mm),
                                       to_render(pose.up * -1.0), to_render(pose.long_axis),
                                       pose.long_radius_mm, pose.short_radius_mm, half_height_mm,
                                       color, glow);
}

ThrusterDemand thrusterDemand(unbound::PlayerState const& state,
                              unbound::AgentPresentation const& presentation,
                              unbound::Vec3<double> const& board_up,
                              unbound::MovementConstraint const& constraint) {
    unbound::HeldControls const& held = state.live.look.held;
    unbound::SteerAxes const axes = unbound::steerAxes(held);
    unbound::Vec3<double> const walk = unbound::steerWalkDirection(
        constraint, unbound::steerViewForward(state.live.look.view_yaw), axes.x, axes.f);
    unbound::Vec3<double> const down{0.0, 0.0, -1.0};
    if (state.live.body.jetting) {
        unbound::Vec3<double> const thrust = state.live.body.jet_thrust_dir;
        bool const has_thrust = unbound::dot(thrust, thrust) > 0.25;
        unbound::Vec3<double> const exhaust =
            has_thrust ? unbound::normalized(thrust) * -1.0 : down;
        if (unbound::jetHovers(walk, axes.z)) {
            auto const& v = state.live.body.velocity;
            unbound::Vec3<double> const velocity_mm_s{
                static_cast<double>(v.x.numerical_value_in(unbound::mm / unbound::s)),
                static_cast<double>(v.y.numerical_value_in(unbound::mm / unbound::s)),
                static_cast<double>(v.z.numerical_value_in(unbound::mm / unbound::s))};
            bool const slow =
                unbound::magnitude(velocity_mm_s) < unbound::k_thruster_hover_fan_speed_mm_s;
            return ThrusterDemand{
                .exhaust = exhaust, .lit = has_thrust, .aimed = true, .hover_fan = slow};
        }
        return ThrusterDemand{.exhaust = exhaust, .lit = true, .aimed = true};
    }
    if (presentation.ski_lock_assisting) {
        return ThrusterDemand{.exhaust = unbound::Vec3<double>{board_up.x, board_up.y, -board_up.z},
                              .lit = true,
                              .aimed = true};
    }
    unbound::Vec3<double> const wanted = unbound::steeredJetDirection(state, constraint);
    if (unbound::dot(wanted, wanted) > 1e-9) {
        return ThrusterDemand{
            .exhaust = unbound::normalized(wanted) * -1.0, .lit = false, .aimed = true};
    }
    return ThrusterDemand{.exhaust = down, .lit = false, .aimed = false};
}

namespace {

/// \brief The drawn axis of a dark pod under an aimed demand, as `thrusterPodPoses` documents.
unbound::Vec3<double> darkPodAxis(suit::SuitType suit, unbound::ThrusterGeometry const& spec,
                                  unbound::ThrusterPodInput const& frame,
                                  unbound::Vec3<double> const& chord,
                                  unbound::Vec3<double> const& exhaust,
                                  unbound::Vec3<double> const& idle_axis) {
    unbound::Vec3<double> const in_bone{unbound::dot(frame.right, exhaust),
                                        unbound::dot(frame.forward, exhaust),
                                        unbound::dot(frame.up, exhaust)};
    if (!unbound::thrusterForbidden(suit, spec.role, spec.side, in_bone) &&
        unbound::dot(exhaust, chord) >= 0.0) {
        return exhaust;
    }
    unbound::U32 const forbidden = unbound::thrusterForbiddenMask(suit, spec.role);
    unbound::Vec3<double> best = idle_axis;
    double best_match = -2.0;
    for (std::size_t k = 0; k < unbound::k_jet_direction_count; ++k) {
        if ((forbidden >> k) & 1U) continue;
        unbound::Vec3<double> const d = unbound::thrusterJetDirection(k, spec.side);
        unbound::Vec3<double> const direction =
            frame.right * d.x + frame.forward * d.y + frame.up * d.z;
        double const match = unbound::dot(direction, exhaust);
        if (unbound::dot(direction, chord) >= 0.0 && match > best_match) {
            best = direction;
            best_match = match;
        }
    }
    return best;
}

}  // namespace

ThrusterPodPoses thrusterPodPoses(unbound::PlayerState const& state,
                                  unbound::AgentPresentation const& presentation,
                                  unbound::WeaponAim const& aim, unbound::BodyMotion const& motion,
                                  unbound::ThrusterClearance const& clearance,
                                  unbound::MovementConstraint const& constraint) {
    ThrusterPodPoses poses{.torso = unbound::torsoSkeletonPose(state, aim.frame, motion)};
    ThrusterDemand const demand = thrusterDemand(
        state, presentation,
        poses.torso.bones[unbound::toUnderlying(unbound::Bone::k_right_foot)].up, constraint);
    std::span<unbound::ThrusterGeometry const> const thrusters =
        unbound::suitThrusters(state.spawn.suit_type);
    poses.count = thrusters.size();
    std::array<unbound::ThrusterPodInput, unbound::k_max_thrusters> inputs{};
    for (std::size_t index = 0; index < thrusters.size(); ++index) {
        unbound::Bone const bone = unbound::thrusterBone(thrusters[index]);
        unbound::render3d::Vec3 const center_render = toRenderVec3(unbound::restPointOn(
            state.spawn.suit_type, poses.torso, bone, thrusters[index].center));
        unbound::BoneFrame const& frame = poses.torso.bones[unbound::toUnderlying(bone)];
        inputs[index] = {.center_mm = {center_render.x, center_render.y, center_render.z},
                         .right = frame.right,
                         .forward = frame.forward,
                         .up = frame.up};
    }
    std::span<unbound::ThrusterPodInput const> const pod_inputs(inputs.data(), thrusters.size());
    std::array<unbound::ThrusterFire, unbound::k_max_thrusters> fires{};
    if (!demand.hover_fan) {
        fires = unbound::thrusterFiring(state.spawn.suit_type, clearance, pod_inputs,
                                        unbound::detail::headingBasis(aim.frame).horizontal,
                                        demand.exhaust, demand.aimed,
                                        k_thruster_flame_length_mm * unbound::mm);
    }
    std::span<ThrusterRoot const> const roots = thrusterRoots(state.spawn.suit_type);
    for (std::size_t index = 0; index < thrusters.size(); ++index) {
        ThrusterRoot const& root = roots[index];
        unbound::render3d::Vec3 const root_render = toRenderVec3(
            unbound::restPointOn(state.spawn.suit_type, poses.torso, root.bone, root.point));
        unbound::BoneFrame const& root_frame = poses.torso.bones[unbound::toUnderlying(root.bone)];
        unbound::Vec3<double> const root_mm{root_render.x, root_render.y, root_render.z};
        unbound::Vec3<double> const idle_axis =
            inputs[index].right * unbound::k_thruster_idle_axis.x +
            inputs[index].forward * unbound::k_thruster_idle_axis.y +
            inputs[index].up * unbound::k_thruster_idle_axis.z;
        unbound::Vec3<double> const stilt = inputs[index].center_mm - root_mm;
        unbound::Vec3<double> wanted = demand.exhaust;
        bool fires_wanted = fires[index].firing;
        unbound::Vec3<double> fire_axis = fires[index].axis;
        if (demand.hover_fan) {
            unbound::Vec3<double> const fan =
                unbound::thrusterHoverFanAxis(thrusters[index].role, thrusters[index].side);
            wanted = inputs[index].right * fan.x + inputs[index].forward * fan.y +
                     inputs[index].up * fan.z;
            fires_wanted = demand.lit && unbound::thrusterPodAllows(
                                             state.spawn.suit_type, clearance, pod_inputs, index,
                                             wanted, k_thruster_flame_length_mm * unbound::mm);
            fire_axis = wanted;
        }
        unbound::Vec3<double> const drawn_axis =
            demand.aimed && !fires_wanted
                ? darkPodAxis(state.spawn.suit_type, thrusters[index], inputs[index],
                              stilt / unbound::magnitude(stilt), wanted, idle_axis)
                : fire_axis;
        poses.pods[index] = {.center_mm = inputs[index].center_mm,
                             .axis = drawn_axis,
                             .firing = fires_wanted && demand.lit,
                             .idle_axis = idle_axis,
                             .root_mm = root_mm,
                             .root_tangent = root_frame.right * root.tangent.x +
                                             root_frame.forward * root.tangent.y +
                                             root_frame.up * root.tangent.z,
                             .arrival_reach_mm = root.arrival_reach_mm,
                             .arrival_reach_long_mm = root.arrival_reach_long_mm};
    }
    return poses;
}

ThrusterPodPoses slewedThrusterPodPoses(unbound::ThrusterAimHold& hold,
                                        unbound::PlayerState const& state,
                                        ThrusterPodPoses const& poses, std::int64_t pose_ns) {
    std::span<unbound::ThrusterGeometry const> const thrusters =
        unbound::suitThrusters(state.spawn.suit_type);
    std::array<unbound::Vec3<double>, unbound::k_max_thrusters> targets{};
    for (std::size_t i = 0; i < poses.count; ++i) {
        auto const& frame =
            poses.torso.bones[static_cast<std::size_t>(unbound::thrusterBone(thrusters[i]))];
        unbound::Vec3<double> const& axis = poses.pods[i].axis;
        targets[i] = {unbound::dot(frame.right, axis), unbound::dot(frame.forward, axis),
                      unbound::dot(frame.up, axis)};
    }
    auto const previous = hold.find(state.spawn.agent_id);
    std::array<bool, unbound::k_max_thrusters> const was_lit =
        previous == hold.end() ? std::array<bool, unbound::k_max_thrusters>{}
                               : previous->second.lit;
    std::array<unbound::ThrusterAim, unbound::k_max_thrusters> const aims =
        unbound::resolveThrusterAims(
            hold, state.spawn.agent_id,
            std::span<unbound::Vec3<double> const>(targets.data(), poses.count), pose_ns);
    unbound::ThrusterAimHoldEntry& entry = hold.at(state.spawn.agent_id);
    ThrusterPodPoses result = poses;
    for (std::size_t i = 0; i < poses.count; ++i) {
        auto const& frame =
            poses.torso.bones[static_cast<std::size_t>(unbound::thrusterBone(thrusters[i]))];
        unbound::ThrusterAim const& pod_aim = aims[i];
        if (!pod_aim.on_target) {
            unbound::Vec3<double> const& a = pod_aim.axis_in_bone;
            result.pods[i].axis = frame.right * a.x + frame.forward * a.y + frame.up * a.z;
        }
        result.pods[i].firing = poses.pods[i].firing && (pod_aim.on_target || was_lit[i]);
        entry.lit[i] = result.pods[i].firing;
        result.pods[i].arrival_reach_mm = thrusterArrivalReachMm(
            ThrusterRoot{.arrival_reach_mm = poses.pods[i].arrival_reach_mm,
                         .arrival_reach_long_mm = poses.pods[i].arrival_reach_long_mm},
            pod_aim.axis_in_bone);
        unbound::Vec3<double> const s = unbound::thrusterSlideMm(
            state.spawn.suit_type, thrusters[i].role, thrusters[i].side, pod_aim.axis_in_bone);
        result.pods[i].center_mm =
            poses.pods[i].center_mm + frame.right * s.x + frame.forward * s.y + frame.up * s.z;
    }
    return result;
}

namespace {

/// \brief The stalk of `pod` toward exhaust `axis` as `addThrusters` documents: from the root
///   along `root_tangent`, its arrival handle capped at `arrival_reach_mm`.
ThrusterStalk thrusterPodStalk(ThrusterPodPose const& pod, unbound::Vec3<double> const& axis,
                               double outlet_depth_mm) {
    return thrusterStalk(pod.root_mm, pod.root_tangent, pod.center_mm, axis, outlet_depth_mm,
                         k_thruster_stalk_radius_mm, pod.arrival_reach_mm);
}

/// \brief The sampled path of the trunk `stalk`: `stalk.curve` in `k_thruster_stalk_samples`
///   pieces, one radius, the stalk's, over the whole path.
std::vector<TubeSample> thrusterStalkPath(ThrusterStalk const& stalk) {
    return sampleTube(std::span<CubicSpan const>(&stalk.curve, 1), k_thruster_stalk_samples,
                      stalk.radius_mm, stalk.radius_mm);
}

/// \brief The depth (mm) of pod `spec`'s outlet below its centre along its axis:
///   `thrusterPodOutlet(spec.radius)`'s.
double podOutletDepthMm(unbound::ThrusterGeometry const& spec) {
    return static_cast<double>(unbound::render3d::thrusterPodOutlet(
                                   static_cast<float>(spec.radius.numerical_value_in(unbound::mm)))
                                   .center[2]);
}

/// \brief The two ends of a trunk ending in `stalk` as `addThrusters` documents: the socket sphere
///   on `socket_mm` and the bell from `stalk.bell_mm` to `stalk.nozzle_mm` in `armor_color`, the
///   nozzle disc of radius `disc_radius_mm` in `dish_color` at `dish_glow`.
void addThrusterStalkEnds(unbound::render3d::EntityRenderer& entity_renderer,
                          ThrusterStalk const& stalk, unbound::Vec3<double> const& socket_mm,
                          double disc_radius_mm, SDL_FColor armor_color, SDL_FColor dish_color,
                          float dish_glow) {
    entity_renderer.addSphere(toRenderVec3(socket_mm), stalk.radius_mm, armor_color);
    entity_renderer.addOrientedFrustum(
        toRenderVec3(stalk.bell_mm), toRenderVec3(stalk.nozzle_mm), stalk.radius_mm,
        k_thruster_nozzle_mouth_share * stalk.radius_mm, armor_color);
    entity_renderer.addOrientedCylinder(toRenderVec3(stalk.nozzle_mm), toRenderDir(stalk.axis),
                                        disc_radius_mm, k_thruster_disc_half_thickness_mm,
                                        dish_color, dish_glow);
}

}  // namespace

ThrusterPodPoses drawnThrusterPodPoses(unbound::PlayerState const& state,
                                       unbound::AgentPresentation const& presentation,
                                       unbound::WeaponAim const& aim,
                                       unbound::BodyMotion const& motion,
                                       SuitMeshTable const& meshes,
                                       unbound::ThrusterAimHold& aim_hold, std::int64_t pose_ns,
                                       unbound::MovementConstraint const& constraint) {
    auto const suit_index = static_cast<std::size_t>(state.spawn.suit_type);
    std::size_t const tuck_step =
        unbound::thrusterTuckStep(unbound::flightTuckOf(state.spawn.suit_type, motion));
    return slewedThrusterPodPoses(
        aim_hold, state,
        thrusterPodPoses(state, presentation, aim, motion, meshes.clearance[suit_index][tuck_step],
                         constraint),
        pose_ns);
}

ThrusterPodPoses addThrusters(unbound::render3d::EntityRenderer& entity_renderer,
                              unbound::GameMap const& map, unbound::PlayerState const& state,
                              unbound::AgentPresentation const& presentation,
                              unbound::TickPoint now, unbound::WeaponAim const& aim,
                              SDL_FColor body_color, SDL_FColor armor_color,
                              SDL_FColor effect_color, unbound::BodyMotion const& motion,
                              SuitModel model, SuitMeshTable const& meshes,
                              unbound::ThrusterAimHold& aim_hold, std::int64_t pose_ns,
                              unbound::MovementConstraint const& constraint, ThrusterParts parts) {
    ThrusterPodPoses const poses = drawnThrusterPodPoses(state, presentation, aim, motion, meshes,
                                                         aim_hold, pose_ns, constraint);
    auto const suit_index = static_cast<std::size_t>(state.spawn.suit_type);

    std::array<SDL_FColor, 4> const base_palette =
        model == SuitModel::k_mesh ? suitMeshPalette(armor_color, body_color, effect_color)
                                   : mannequinPalette(armor_color, body_color);
    auto const emissive = static_cast<std::size_t>(unbound::render3d::MeshTone::k_emissive);
    ThrusterStyle const style =
        model == SuitModel::k_mesh ? factionStyle(meshes.faction).thrusters : ThrusterStyle::k_orb;

    std::span<unbound::ThrusterGeometry const> const thrusters =
        unbound::suitThrusters(state.spawn.suit_type);
    std::array<std::vector<TubeSample>, unbound::k_max_thrusters> trunk_paths{};
    if (style == ThrusterStyle::k_antenna_stalk) {
        for (std::size_t index = 0; index < poses.count; ++index) {
            if (unbound::isHeelThruster(thrusters[index].role)) continue;
            ThrusterPodPose const& pod = poses.pods[index];
            trunk_paths[index] = thrusterStalkPath(
                thrusterPodStalk(pod, pod.axis, podOutletDepthMm(thrusters[index])));
        }
    }
    for (std::size_t index = 0; index < poses.count; ++index) {
        unbound::ThrusterGeometry const& spec = thrusters[index];
        ThrusterPodPose const& pod = poses.pods[index];
        unbound::Vec3<double> const thruster_center = pod.center_mm;
        bool const firing = pod.firing;
        unbound::Vec3<double> const e = pod.axis;

        SDL_FColor const dish_color =
            firing ? lerpToWhite(effect_color, k_thruster_outlet_firing_whiten)
                   : scaledRgb(effect_color, k_thruster_dish_idle_scale);
        float const glow = firing ? glowForAlpha(k_glow_thruster_outlet_firing, 1.0f)
                                  : k_glow_peak_thruster_dish_idle;
        unbound::render3d::NozzleOutlet const outlet = unbound::render3d::thrusterPodOutlet(
            static_cast<float>(spec.radius.numerical_value_in(unbound::mm)));
        auto const outlet_depth_mm = static_cast<double>(outlet.center[2]);
        unbound::Vec3<double> const outlet_center = thruster_center + e * outlet_depth_mm;
        double const flame_base_radius_mm =
            unbound::thrusterFlameRadiusMm(spec.radius, 0.0, k_thruster_flame_length_mm);

        auto const pod_stalk = [&] { return thrusterPodStalk(pod, e, outlet_depth_mm); };
        // ISSUE 26-11-19-15 heel orbs: below the sole, heavy inner orbs merge from behind, boot not
        // carved
        bool const heel = unbound::isHeelThruster(spec.role);
        bool const draw_hardware = parts == ThrusterParts::k_all;
        switch (heel ? ThrusterStyle::k_orb : style) {
            case ThrusterStyle::k_orb: {
                if (!draw_hardware) break;
                if (model == SuitModel::k_mesh && !heel) {
                    entity_renderer.addSphere(toRenderVec3(pod.root_mm),
                                              k_thruster_stilt_root_radius_mm, armor_color);
                    entity_renderer.addOrientedFrustum(toRenderVec3(pod.root_mm),
                                                       toRenderVec3(pod.center_mm),
                                                       k_thruster_stilt_root_radius_mm,
                                                       k_thruster_stilt_tip_radius_mm, armor_color);
                }
                std::array<SDL_FColor, 4> palette = base_palette;
                palette[emissive] = dish_color;
                unbound::Vec3<double> const pod_right = orthogonalTo(e);
                unbound::Vec3<double> const pod_up = unbound::cross(e, pod_right);
                entity_renderer.addRigidMesh(meshes.pod_mesh[suit_index],
                                             toRenderVec3(thruster_center), toRenderDir(pod_right),
                                             toRenderDir(pod_up), toRenderDir(e), palette, glow);
                break;
            }
            case ThrusterStyle::k_tentacle_stalk: {
                if (!draw_hardware) break;
                ThrusterStalk const stalk = pod_stalk();
                unbound::BoneFrame const& root_frame = poses.torso.bones[unbound::toUnderlying(
                    thrusterRoots(state.spawn.suit_type)[index].bone)];
                unbound::Vec3<double> const lead =
                    spec.role == unbound::ThrusterRole::k_shoulder
                        ? pod.root_tangent * -1.0
                        : thrusterLeadDirection(pod.root_tangent, root_frame.up,
                                                root_frame.forward);
                std::array<CubicSpan, 2> const spans{
                    thrusterLeadIn(pod.root_mm, pod.root_tangent, lead), stalk.curve};
                std::vector<TubeSample> const path =
                    sampleTube(spans, k_thruster_stalk_samples, stalk.radius_mm, stalk.radius_mm);
                addStripedTube(entity_renderer, path, armor_color, eyeOrbColor(effect_color),
                               k_glow_peak_tentacle_stripe);
                addThrusterStalkEnds(entity_renderer, stalk, path.front().center_mm,
                                     flame_base_radius_mm, armor_color, dish_color, glow);
                break;
            }
            case ThrusterStyle::k_antenna_stalk: {
                if (!draw_hardware) break;
                ThrusterStalk const stalk = pod_stalk();
                std::array<std::span<TubeSample const>, unbound::k_max_thrusters> others{};
                std::size_t other_count = 0;
                for (std::size_t other = 0; other < poses.count; ++other) {
                    if (other != index) others[other_count++] = trunk_paths[other];
                }
                std::vector<TubeSample> const& path = trunk_paths[index];
                double const ring_from = thrusterRingClearArcMm(
                    path, std::span<std::span<TubeSample const> const>(others.data(), other_count));
                addTelescopingTube(entity_renderer, thrusterAntennaFrom(path, ring_from),
                                   armor_color, eyeOrbColor(effect_color),
                                   k_glow_peak_telescope_ring);
                entity_renderer.addSphere(toRenderVec3(stalk.bell_mm), stalk.radius_mm,
                                          armor_color);
                addThrusterStalkEnds(entity_renderer, stalk, pod.root_mm, flame_base_radius_mm,
                                     armor_color, dish_color, glow);
                break;
            }
        }

        if (!firing) continue;

        bool const dash_active = unbound::dashFlashActive(presentation, now);
        SDL_FColor const flame_color =
            dash_active ? withAlpha(lerpToWhite(effect_color, k_thruster_dash_whiten),
                                    k_thruster_dash_flame_alpha)
                        : withAlpha(effect_color, k_thruster_flame_alpha);
        float const flame_glow =
            dash_active ? glowForAlpha(k_glow_thruster_dash_flame, k_thruster_dash_flame_alpha)
                        : glowForAlpha(k_glow_thruster_flame, k_thruster_flame_alpha);

        unbound::Vec3<double> const flame_apex = outlet_center + e * k_thruster_flame_length_mm;
        entity_renderer.addTranslucentOrientedCone(toRenderVec3(flame_apex),
                                                   toRenderVec3(outlet_center),
                                                   flame_base_radius_mm, flame_color, flame_glow);

        unbound::ClearanceHit const clearance = unbound::clearanceAlong(
            map, outlet_center, e, unbound::k_jet_ground_effect_range_mm,
            unbound::k_jet_clearance_step_mm, unbound::k_jet_clearance_probe_mm);
        if (!clearance.hit) continue;
        double const fade = 1.0 - clearance.distance_mm / unbound::k_jet_ground_effect_range_mm;
        double const backfire_radius_mm = k_thruster_backfire_max_radius_mm * fade * fade;
        if (backfire_radius_mm < k_thruster_backfire_min_radius_mm) continue;
        unbound::Vec3<double> const backfire_center = outlet_center + e * clearance.distance_mm;
        entity_renderer.addTranslucentSphere(toRenderVec3(backfire_center), backfire_radius_mm,
                                             withAlpha(effect_color, k_thruster_backfire_alpha));
    }
    return poses;
}

void addMeleeSwing(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    std::optional<double> const progress = unbound::meleeSwingProgress(state);
    if (!progress.has_value()) return;

    unbound::weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)];
    SDL_FColor const trail_color = melee_weapon == unbound::weapon::WeaponType::k_shock_baton
                                       ? unbound::weaponColor(melee_weapon)
                                       : effect_color;
    for (MeleeTrailSlab const& slab : buildMeleeTrail(state)) {
        SDL_FColor color = trail_color;
        color.a = slab.alpha;
        entity_renderer.addTranslucentOrientedBox(
            toRenderVec3(slab.pose.center), toRenderVec3(slab.pose.half_extents),
            toRenderDir(slab.pose.forward), toRenderDir(slab.pose.right), toRenderDir(slab.pose.up),
            color);
    }
}

// ISSUE 26-11-03-08 Speed lance rings are hard to read
void addSpeedLance(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor player_color) {
    std::optional<unbound::SpeedLancePose> const pose = unbound::speedLancePose(state);
    if (!pose.has_value()) return;

    SDL_FColor const shaft_color = unbound::weaponColor(unbound::weapon::WeaponType::k_speed_lance);
    double const shaft_radius_mm =
        static_cast<double>(unbound::k_speed_lance_shaft_radius.numerical_value_in(unbound::mm));
    unbound::render3d::Vec3 const direction = toRenderDir(pose->axis.direction);
    unbound::render3d::Vec3 const butt = toRenderVec3(pose->axis.butt);
    unbound::render3d::Vec3 const taper_start = toRenderVec3(pose->taper_start);
    unbound::render3d::Vec3 const tip = toRenderVec3(pose->axis.tip);
    unbound::render3d::Vec3 const shaft = taper_start - butt;
    double const shaft_half_length_mm =
        0.5 * std::sqrt((shaft.x * shaft.x) + (shaft.y * shaft.y) + (shaft.z * shaft.z));
    entity_renderer.addOrientedCylinder(butt + (shaft * 0.5), direction, shaft_radius_mm,
                                        shaft_half_length_mm, shaft_color);
    entity_renderer.addOrientedFrustum(taper_start, tip, shaft_radius_mm, 0.0, shaft_color);

    SDL_FColor const ring_color = eyeOrbColor(player_color);
    float const lit_glow = glowForAlpha(k_glow_suit_optics, 1.0f);
    double const ring_radius_mm =
        static_cast<double>(unbound::k_speed_lance_ring_radius.numerical_value_in(unbound::mm));
    double const ring_half_width_mm =
        static_cast<double>(unbound::k_speed_lance_ring_half_width.numerical_value_in(unbound::mm));
    for (unbound::SpeedLanceRing const& ring : pose->rings) {
        entity_renderer.addOrientedCylinder(toRenderVec3(ring.center), direction, ring_radius_mm,
                                            ring_half_width_mm, ring_color,
                                            ring.lit ? lit_glow : 0.0f);
    }
}

namespace {

/// \brief Four copies of `effect`'s rgb, entry `i` at `alphas[i]`: the view dome's ramp anchors.
///   Pure.
std::array<SDL_FColor, 4> tonePalette(SDL_FColor effect, std::array<float, 4> const& alphas) {
    std::array<SDL_FColor, 4> palette{};
    for (std::size_t i = 0; i < palette.size(); ++i) {
        palette[i] = SDL_FColor{effect.r, effect.g, effect.b, alphas[i]};
    }
    return palette;
}

/// \brief A shell's typed point as render3d's plain-double mm Vec3. Pure.
unbound::render3d::Vec3 shellPointMm(unbound::Vec3<unbound::Length> const& p) {
    return {p.x.numerical_value_in(unbound::mm), p.y.numerical_value_in(unbound::mm),
            p.z.numerical_value_in(unbound::mm)};
}

/// \brief `draw` into `entity_renderer`'s hemisphere draw, in mm.
void addBucklerHemisphere(unbound::render3d::EntityRenderer& entity_renderer,
                          BucklerHemisphereDraw const& draw) {
    unbound::BucklerShell const& shell = draw.shell;
    entity_renderer.addTranslucentHemisphere(
        shellPointMm(shell.center), {shell.pole.x, shell.pole.y, shell.pole.z},
        shell.radius.numerical_value_in(unbound::mm), draw.color, draw.glow, draw.rim_exponent);
}

}  // namespace

// ISSUE 26-12-08-04 the buckler dome and the shield capsule are the same translucent cyan
SDL_FColor bucklerProjectorColor(SDL_FColor effect) {
    return withAlpha(effect, k_buckler_projector_alpha);
}

SDL_FColor bucklerDomeColor(SDL_FColor effect, double open, double flash) {
    return withAlpha(effect, static_cast<float>(std::lerp(
                                 static_cast<double>(k_buckler_dome_alpha) * open,
                                 static_cast<double>(k_buckler_flash_dome_alpha), flash)));
}

float bucklerDomeGlow(double open, double flash) {
    double const alpha = std::lerp(static_cast<double>(k_buckler_dome_alpha) * open,
                                   static_cast<double>(k_buckler_flash_dome_alpha), flash);
    if (alpha <= 0.0) return 0.0f;
    double const rim = std::lerp(static_cast<double>(k_glow_peak_buckler_rim) * open,
                                 static_cast<double>(k_glow_peak_buckler_flash_rim), flash);
    return static_cast<float>(rim / alpha);
}

SDL_FColor bucklerBreakColor(SDL_FColor effect, double flash) {
    return withAlpha(effect,
                     static_cast<float>(static_cast<double>(k_buckler_break_dome_alpha) * flash));
}

float bucklerBreakGlow(double flash) {
    if (flash <= 0.0) return 0.0f;
    return k_glow_peak_buckler_break_rim / k_buckler_break_dome_alpha;
}

std::array<SDL_FColor, 4> bucklerViewDomePalette(SDL_FColor effect, double open, double flash) {
    double const gain = 1.0 + ((static_cast<double>(k_buckler_flash_view_gain) - 1.0) * flash);
    std::array<float, 4> alphas{};
    for (std::size_t i = 0; i < alphas.size(); ++i) {
        alphas[i] =
            static_cast<float>(static_cast<double>(k_buckler_view_dome_alphas[i]) * open * gain);
    }
    return tonePalette(effect, alphas);
}

std::array<SDL_FColor, 4> bucklerBreakViewPalette(SDL_FColor effect, double flash) {
    std::array<float, 4> alphas{};
    for (std::size_t i = 0; i < alphas.size(); ++i) {
        alphas[i] = static_cast<float>(static_cast<double>(k_buckler_view_dome_alphas[i]) *
                                       static_cast<double>(k_buckler_break_view_gain) * flash);
    }
    return tonePalette(effect, alphas);
}

float bucklerViewDomeRampAlpha(std::array<SDL_FColor, 4> const& palette, double theta_deg) {
    double const anchor_step = 15.0;
    double previous = 0.0;
    for (std::size_t i = 0; i < palette.size(); ++i) {
        double const end = anchor_step * static_cast<double>(i + 1);
        double const alpha = palette[i].a;
        if (theta_deg < end) {
            double const t = (theta_deg - (end - anchor_step)) / anchor_step;
            return static_cast<float>(previous + ((alpha - previous) * t));
        }
        previous = alpha;
    }
    return palette.back().a;
}

std::optional<BucklerHemisphereDraw> bucklerProjectorDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor effect_color,
    unbound::BodyMotion const& motion) {
    if (unbound::bucklerOpenShare(state, now) <= 0.0) return std::nullopt;
    std::optional<unbound::BucklerShell> const shell = unbound::bucklerProjectorShell(
        state, unbound::humanArmPoses(state, aim, now, motion, presentation).left, now);
    if (!shell.has_value()) return std::nullopt;
    return BucklerHemisphereDraw{.shell = *shell,
                                 .color = bucklerProjectorColor(effect_color),
                                 .glow = 0.0f,
                                 .rim_exponent = 0.0f};
}

void addBucklerProjector(unbound::render3d::EntityRenderer& entity_renderer,
                         unbound::PlayerState const& state,
                         unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                         unbound::WeaponAim const& aim, SDL_FColor effect_color,
                         unbound::BodyMotion const& motion) {
    std::optional<BucklerHemisphereDraw> const draw =
        bucklerProjectorDraw(state, presentation, now, aim, effect_color, motion);
    if (draw.has_value()) addBucklerHemisphere(entity_renderer, *draw);
}

std::optional<BucklerHemisphereDraw> bucklerDomeDraw(unbound::PlayerState const& state,
                                                     unbound::AgentPresentation const& presentation,
                                                     unbound::TickPoint now,
                                                     SDL_FColor effect_color) {
    std::optional<unbound::BucklerShell> const shell = unbound::bucklerDomeShell(state, now);
    if (shell.has_value()) {
        double const flash = bucklerFlash(presentation, now);
        return BucklerHemisphereDraw{.shell = *shell,
                                     .color = bucklerDomeColor(effect_color, shell->open, flash),
                                     .glow = bucklerDomeGlow(shell->open, flash),
                                     .rim_exponent = k_glow_buckler_rim_exponent};
    }
    double const broken = bucklerBreakFlash(presentation, now);
    if (broken <= 0.0) return std::nullopt;
    return BucklerHemisphereDraw{.shell = unbound::bucklerFullDomeShell(state),
                                 .color = bucklerBreakColor(effect_color, broken),
                                 .glow = bucklerBreakGlow(broken),
                                 .rim_exponent = k_glow_buckler_rim_exponent};
}

void addBucklerDome(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                    SDL_FColor effect_color) {
    std::optional<BucklerHemisphereDraw> const draw =
        bucklerDomeDraw(state, presentation, now, effect_color);
    if (draw.has_value()) addBucklerHemisphere(entity_renderer, *draw);
}

void addBucklerViewDome(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                        unbound::render3d::Camera3D const& camera, SDL_FColor effect_color) {
    std::optional<unbound::BucklerShell> const shell = unbound::bucklerDomeShell(state, now);
    std::array<SDL_FColor, 4> palette{};
    unbound::Length radius{};
    if (shell.has_value()) {
        palette =
            bucklerViewDomePalette(effect_color, shell->open, bucklerFlash(presentation, now));
        radius = shell->radius;
    } else {
        double const broken = bucklerBreakFlash(presentation, now);
        if (broken <= 0.0) return;
        palette = bucklerBreakViewPalette(effect_color, broken);
        radius = unbound::bucklerFullDomeShell(state).radius;
    }
    unbound::render3d::Vec3 const forward = unbound::render3d::cameraBasis(camera).forward;
    entity_renderer.addTranslucentHemisphereRamp(camera.position, forward,
                                                 radius.numerical_value_in(unbound::mm), palette);
}

void addCourseProp(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::CourseProp const& prop, std::int64_t now_ns,
                   SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType)) {
    using unbound::render3d::Vec3;
    Vec3 const center{prop.center_mm.x, prop.center_mm.y, prop.center_mm.z};
    Vec3 const world_up{0.0, 0.0, 1.0};
    SDL_FColor const outline_color{k_course_prop_outline_color.r, k_course_prop_outline_color.g,
                                   k_course_prop_outline_color.b, k_course_prop_outline_color.a};
    unbound::weapon::WeaponType const w = prop.weapon;
    switch (coursePropFigure(prop)) {
        case CoursePropFigure::k_none:
            break;
        case CoursePropFigure::k_suit: {
            unbound::Capsule const capsule = unbound::suitCapsule(*prop.suit);
            double const radius_mm = capsule.radius_mm.numerical_value_in(unbound::mm);
            double const half_length_mm =
                0.5 * capsule.segment_length_mm.numerical_value_in(unbound::mm);
            SDL_FColor const color{k_course_prop_suit_color.r, k_course_prop_suit_color.g,
                                   k_course_prop_suit_color.b, k_course_prop_suit_color.a};
            entity_renderer.addTranslucentOrientedCylinder(center, world_up, radius_mm,
                                                           half_length_mm, color);
            entity_renderer.addTranslucentSphere(center + (world_up * half_length_mm), radius_mm,
                                                 color);
            entity_renderer.addTranslucentSphere(center - (world_up * half_length_mm), radius_mm,
                                                 color);
            break;
        }
        case CoursePropFigure::k_gun: {
            unbound::WeaponPartPoses const parts = coursePropParts(prop, now_ns);
            SDL_FColor const color = w == unbound::weapon::WeaponType::k_grapple
                                         ? k_grapple_line_color
                                         : color_for_weapon(w);
            for (std::size_t j = 0; j < parts.count; ++j) {
                addWeaponPart(entity_renderer, parts.parts[j], color);
            }
            break;
        }
        case CoursePropFigure::k_grenade:
            entity_renderer.addSphere(center,
                                      projectileHeadRenderRadiusMm(unbound::weapon::projectile(w))
                                              .numerical_value_in(unbound::mm) *
                                          k_course_prop_scale,
                                      color_for_weapon(w));
            break;
        case CoursePropFigure::k_hover_mine: {
            HoverMineDiscAxes const axes = hoverMineDiscAxes(hoverMinePose(now_ns, 0));
            double const mine_radius_mm = unbound::toMillimetersF64(unbound::k_mine_radius_mm);
            double const half_thickness_mm =
                unbound::toMillimetersF64(unbound::k_mine_half_thickness_mm) * 0.5;
            SDL_FColor const color = mineCoreColor(unbound::weapon::payload(w));
            entity_renderer.addOrientedCylinder(center, toRenderDir(axes.horizontal),
                                                mine_radius_mm, half_thickness_mm, color);
            entity_renderer.addOrientedCylinder(center, toRenderDir(axes.vertical), mine_radius_mm,
                                                half_thickness_mm, color);
            break;
        }
        case CoursePropFigure::k_placed: {
            unbound::DeployableState deployable;
            if (w == unbound::weapon::WeaponType::k_protector) {
                deployable.spawn.kind = unbound::DeployableKind::k_protector_turret;
                deployable.live.hitpoints =
                    unbound::extension<unbound::weapon::Protector>(w)->hitpoints;
            } else if (w == unbound::weapon::WeaponType::k_marker) {
                deployable.spawn.kind = unbound::DeployableKind::k_marker_turret;
                deployable.live.hitpoints =
                    unbound::extension<unbound::weapon::Marker>(w)->hitpoints;
            } else {
                deployable.spawn.kind = unbound::DeployableKind::k_mine;
                deployable.live.hitpoints = unbound::k_mine_hitpoints;
                deployable.spawn.payload = unbound::weapon::payload(w);
            }
            deployable.spawn.half_extents = unbound::deployableHalfExtents(deployable.spawn.kind);
            deployable.spawn.hitpoints_max = deployable.live.hitpoints;
            deployable.spawn.mine_hovers = false;
            unbound::WeaponBoxPose frame = coursePropEnvelope(prop, now_ns);
            frame.half_extents = unbound::Vec3<unbound::Length>{deployable.spawn.half_extents.x,
                                                                deployable.spawn.half_extents.z,
                                                                deployable.spawn.half_extents.y};
            deployable.live.aim_yaw =
                unbound::yawToQuantum(std::atan2(frame.forward.y, frame.forward.x));
            addDeployableModel(entity_renderer, deployable, frame, now_ns, outline_color,
                               outline_color);
            break;
        }
    }
    Vec3 const forward{1.0, 0.0, 0.0};
    Vec3 const right{0.0, 1.0, 0.0};
    float const glow = unbound::render::glowForAlpha(unbound::render::GlowLevel::k_bright, 1.0F);
    for (CourseOutlineBar const& bar : coursePropOutline(prop)) {
        entity_renderer.addOrientedBox(
            Vec3{bar.center_mm.x, bar.center_mm.y, bar.center_mm.z},
            Vec3{bar.half_extents_mm.y, bar.half_extents_mm.z, bar.half_extents_mm.x}, forward,
            right, world_up, outline_color, glow);
    }
}

RoundedBoxSolids roundedBoxSolids(unbound::WeaponPartPose const& part) {
    using unbound::Length;
    using unbound::Vec3;
    unbound::WeaponBoxPose const& pose = part.pose;
    Length const r = part.corner_radius;
    Length const hx = pose.half_extents.x;
    Length const hy = pose.half_extents.y;
    Length const hz = pose.half_extents.z;
    RoundedBoxSolids out;
    out.boxes[0] = pose;
    out.boxes[0].half_extents = Vec3<Length>{hx - r, hy, hz};
    out.boxes[1] = pose;
    out.boxes[1].half_extents = Vec3<Length>{hx, hy - r, hz};
    std::size_t i = 0;
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            unbound::WeaponBoxPose cylinder = pose;
            cylinder.center =
                pose.center + (pose.right * ((hx - r) * sx)) + (pose.up * ((hy - r) * sy));
            cylinder.half_extents = Vec3<Length>{r, r, hz};
            out.cylinders[i++] = cylinder;
        }
    }
    return out;
}

SuitPoseFrame suitPoseFrame(unbound::PlayerState const& state,
                            unbound::AgentPresentation const& presentation,
                            unbound::WeaponAim const& aim, unbound::TickPoint now,
                            unbound::BodyMotion const& motion) {
    return SuitPoseFrame{
        .torso = unbound::torsoSkeletonPose(state, aim.frame, motion),
        .arms = unbound::humanArmPoses(state, aim, now, motion, presentation),
        .weapon_boxes = unbound::weaponBoxPoses(state, aim, now, motion, presentation)};
}

void addWeaponBoxes(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now,
                    SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                    unbound::BodyMotion const& motion, SuitPoseFrame const& frame) {
    std::array<std::optional<unbound::WeaponBoxPose>, unbound::k_inventory_slot_count> const&
        poses = frame.weapon_boxes;
    unbound::WeaponPartPoses const loose = unbound::looseReloadParts(state, aim, now);
    for (std::size_t i = 0; i < unbound::k_inventory_slot_count; ++i) {
        if (!poses[i].has_value()) continue;
        unbound::weapon::WeaponType const weapon = state.spawn.loadout.weapons[i];
        auto const slot = static_cast<unbound::InventorySlot>(i);
        double const spin_rad = unbound::chaingunSpinAngle(state, presentation, slot, now) +
                                unbound::crossbowSpinAngle(state, slot);
        double const fold = 1.0 - unbound::weaponOpenFraction(state, presentation, now, slot);
        unbound::weapon::WeaponCategoryType const carrier =
            unbound::carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
        unbound::WeaponPartPoses parts = unbound::drawnWeaponParts(
            *poses[i], weapon, spin_rad, fold, unbound::shotgunBreakRad(state, slot, now), carrier);
        if (loose.count > 0 && i == state.live.slots.current) {
            parts = unbound::withoutSeatedReloadPart(parts, weapon, carrier);
        }
        SDL_FColor const color = color_for_weapon(weapon);
        for (std::size_t j = 0; j < parts.count; ++j) {
            addWeaponPart(entity_renderer, parts.parts[j], color);
        }
    }
    for (std::size_t j = 0; j < loose.count; ++j) {
        addWeaponPart(entity_renderer, loose.parts[j],
                      color_for_weapon(state.spawn.loadout.weapons[state.live.slots.current]));
    }
}

namespace {

/// \brief A robot arm's chain as `armMeshDraws` reads it: `segment_count` segments starting at
///   `joints`, the last ending on `gripper.hub_center`.
struct RobotArmChain {
    std::array<unbound::Vec3<unbound::Length>, 6> joints{};
    std::size_t segment_count = 0;
    unbound::Length segment_radius{};
    unbound::GripperPose gripper{};
};

/// \brief The chain of `arm` of `state`; nullopt for `k_large` on a suit without a large arm.
std::optional<RobotArmChain> robotArmChain(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    RobotArm arm) {
    RobotArmChain chain;
    if (arm == RobotArm::k_utility) {
        unbound::ArmPose const pose =
            unbound::armPose(state, aim, now, flags, motion, presentation, flag_presentation);
        for (std::size_t i = 0; i < pose.joint.size(); ++i) chain.joints[i] = pose.joint[i];
        chain.segment_count = pose.segment_count;
        chain.segment_radius = pose.segment_radius;
        chain.gripper = unbound::utilityGripperPose(pose, state, aim, now, flags, motion,
                                                    presentation, flag_presentation);
        return chain;
    }
    std::optional<unbound::LargeArmPose> const pose =
        unbound::largeArmPose(state, aim, now, motion, presentation);
    if (!pose.has_value()) return std::nullopt;
    for (std::size_t i = 0; i < pose->joint.size(); ++i) chain.joints[i] = pose->joint[i];
    chain.segment_count = pose->joint.size() - 1;
    chain.segment_radius = pose->segment_radius;
    chain.gripper = unbound::largeGripperPose(*pose, state, aim, now, motion, presentation);
    return chain;
}

/// \brief The chain of the large arm `pose` ending on the solved `gripper`, as `robotArmChain`
///   builds it for `k_large`.
RobotArmChain largeArmChain(unbound::LargeArmPose const& pose,
                            unbound::GripperPose const& gripper) {
    RobotArmChain chain;
    for (std::size_t i = 0; i < pose.joint.size(); ++i) chain.joints[i] = pose.joint[i];
    chain.segment_count = pose.joint.size() - 1;
    chain.segment_radius = pose.segment_radius;
    chain.gripper = gripper;
    return chain;
}

/// \brief `robotArmCurve` of an already solved `chain`.
RobotArmCurve robotArmCurveOf(RobotArmChain const& chain);

/// \brief `gripperMeshDraws` of an already solved `chain`, matched in `table`.
ArmMeshDraws gripperMeshDrawsOf(RobotArmChain const& chain, ArmMeshIndices const& table);

/// \brief `armMeshDraws` of an already solved `chain`, matched in `table`.
ArmMeshDraws armMeshDrawsOf(RobotArmChain const& chain, ArmMeshIndices const& table);

/// \brief The tentacle of `curve`: the collar sphere on its first knot in `armor_color`, then the
///   striped tube along it, body `armor_color`, stripes `eyeOrbColor(body_color)`: a dark shade, so
///   lit colour plus glow keeps the player's hue instead of clipping to white.
void addTentacle(unbound::render3d::EntityRenderer& entity_renderer, RobotArmCurve const& curve,
                 SDL_FColor body_color, SDL_FColor armor_color) {
    entity_renderer.addSphere(toRenderVec3(curve.knots_mm.front()),
                              curve.root_radius_mm * unbound::k_arm_root_joint_radius_scale,
                              armor_color);
    std::vector<CubicSpan> const spans = knotSpline(curve.knots_mm);
    std::vector<TubeSample> const path =
        sampleTube(spans, k_tentacle_samples_per_span, curve.root_radius_mm, curve.tip_radius_mm);
    addStripedTube(entity_renderer, path, armor_color, eyeOrbColor(body_color),
                   k_glow_peak_tentacle_stripe);
}

/// \brief `path` as a telescope of `sleeves` sleeves, body `armor_color`, rings
///   `eyeOrbColor(body_color)`: a dark shade, so lit colour plus glow keeps the player's hue.
void addTelescope(unbound::render3d::EntityRenderer& entity_renderer,
                  std::span<TubeSample const> path, std::size_t sleeves, SDL_FColor body_color,
                  SDL_FColor armor_color) {
    addTelescopingTube(entity_renderer, telescopeTube(path, sleeves), armor_color,
                       eyeOrbColor(body_color), k_glow_peak_telescope_ring);
}

/// \brief The telescoping arm of `curve`: the collar sphere on its first knot in `armor_color`,
///   then `addTelescope` of the sampled curve, `k_telescope_utility_sleeves` sleeves for
///   `k_utility`, `k_telescope_large_sleeves` for `k_large`.
void addTelescopingArm(unbound::render3d::EntityRenderer& entity_renderer,
                       RobotArmCurve const& curve, RobotArm arm, SDL_FColor body_color,
                       SDL_FColor armor_color) {
    entity_renderer.addSphere(toRenderVec3(curve.knots_mm.front()),
                              curve.root_radius_mm * unbound::k_arm_root_joint_radius_scale,
                              armor_color);
    std::vector<CubicSpan> const spans = knotSpline(curve.knots_mm);
    std::vector<TubeSample> const path =
        sampleTube(spans, k_tentacle_samples_per_span, curve.root_radius_mm, curve.tip_radius_mm);
    addTelescope(
        entity_renderer, path,
        arm == RobotArm::k_utility ? k_telescope_utility_sleeves : k_telescope_large_sleeves,
        body_color, armor_color);
}

/// \brief Draws the solved `chain` of `arm` in the mesh model, in the style
///   `factionStyle(meshes.faction).arms`, matched in `meshes.arm[suit]`. `k_jointed`:
///   `armMeshDraws`. `k_tentacle`: `addTentacle` of `robotArmCurve`, then `gripperMeshDraws`.
///   `k_telescoping`: `addTelescopingArm` of it, then `gripperMeshDraws`.
void addMeshRobotArm(unbound::render3d::EntityRenderer& entity_renderer, RobotArmChain const& chain,
                     unbound::suit::SuitType suit, SuitMeshTable const& meshes, RobotArm arm,
                     SDL_FColor body_color, SDL_FColor armor_color, SDL_FColor effect_color) {
    ArmMeshIndices const& table = meshes.arm[static_cast<std::size_t>(suit)];
    switch (factionStyle(meshes.faction).arms) {
        case RobotArmStyle::k_jointed:
            addArmMeshDraws(entity_renderer, armMeshDrawsOf(chain, table), body_color, armor_color,
                            effect_color);
            return;
        case RobotArmStyle::k_tentacle:
            addTentacle(entity_renderer, robotArmCurveOf(chain), body_color, armor_color);
            addArmMeshDraws(entity_renderer, gripperMeshDrawsOf(chain, table), body_color,
                            armor_color, effect_color);
            return;
        case RobotArmStyle::k_telescoping:
            addTelescopingArm(entity_renderer, robotArmCurveOf(chain), arm, body_color,
                              armor_color);
            addArmMeshDraws(entity_renderer, gripperMeshDrawsOf(chain, table), body_color,
                            armor_color, effect_color);
            return;
    }
}

}  // namespace

void addArm(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
            unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
            unbound::TickPoint now, std::span<unbound::FlagState const> flags,
            std::span<unbound::FlagPresentation const> flag_presentation, SDL_FColor body_color,
            SDL_FColor effect_color, unbound::BodyMotion const& motion, SuitModel model,
            SuitMeshTable const& meshes, SDL_FColor armor_color) {
    if (model == SuitModel::k_mesh) {
        std::optional<RobotArmChain> const chain = robotArmChain(
            state, presentation, aim, now, flags, flag_presentation, motion, RobotArm::k_utility);
        if (chain.has_value()) {
            addMeshRobotArm(entity_renderer, *chain, state.spawn.suit_type, meshes,
                            RobotArm::k_utility, body_color, armor_color, effect_color);
        }
        return;
    }
    unbound::ArmPose const pose =
        unbound::armPose(state, aim, now, flags, motion, presentation, flag_presentation);
    double const segment_radius_mm = pose.segment_radius.numerical_value_in(unbound::mm);
    double const root_joint_radius_mm =
        (pose.segment_radius * unbound::k_arm_root_joint_radius_scale)
            .numerical_value_in(unbound::mm);
    double const joint_radius_mm = (pose.segment_radius * unbound::k_arm_elbow_joint_radius_scale)
                                       .numerical_value_in(unbound::mm);
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    bool const hand_holds_something =
        state.live.arm.item == unbound::ArmItem::k_weapon ||
        state.live.arm.item == unbound::ArmItem::k_grapple ||
        state.live.arm.item == unbound::ArmItem::k_flag ||
        unbound::armPlaces(state.live.arm.item, state.spawn.arm_weapon);
    SDL_FColor const hand_color = hand_holds_something ? body_color : darkened;
    unbound::GripperPose const gripper = unbound::utilityGripperPose(
        pose, state, aim, now, flags, motion, presentation, flag_presentation);

    for (std::size_t i = 0; i < pose.segment_count; ++i) {
        unbound::render3d::Vec3 const start = toRenderVec3(pose.joint[i]);
        unbound::render3d::Vec3 const end = i + 1 == pose.segment_count
                                                ? toRenderVec3(gripper.hub_center)
                                                : toRenderVec3(pose.joint[i + 1]);
        double const start_radius_mm = i == 0 ? root_joint_radius_mm : joint_radius_mm;
        entity_renderer.addSphere(start, start_radius_mm, darkened);
        addArmSegment(entity_renderer, start, end, segment_radius_mm, darkened);
    }
    addGripper(entity_renderer, gripper, hand_color);
}

HoverMineDiscAxes hoverMineDiscAxes(HoverMinePose const& pose) {
    unbound::Vec3<double> const world_x{1.0, 0.0, 0.0};
    unbound::Vec3<double> const world_y{0.0, 1.0, 0.0};
    unbound::Vec3<double> const world_z{0.0, 0.0, 1.0};
    return {rotateAboutUnitAxis(world_z, world_y, pose.horizontal_pitch_rad),
            rotateAboutUnitAxis(world_x, world_z, pose.vertical_yaw_rad)};
}

ShieldShellBox deployableShieldShellBox(unbound::DeployableState const& deployable) {
    unbound::render3d::Vec3 const center{
        static_cast<double>(unbound::toMillimeters(deployable.live.center.x)),
        static_cast<double>(unbound::toMillimeters(deployable.live.center.y)),
        static_cast<double>(unbound::toMillimeters(deployable.live.center.z))};
    double const half_x_mm =
        static_cast<double>(unbound::toMillimeters(deployable.spawn.half_extents.x));
    double const half_y_mm =
        static_cast<double>(unbound::toMillimeters(deployable.spawn.half_extents.y));
    double const half_z_mm =
        static_cast<double>(unbound::toMillimeters(deployable.spawn.half_extents.z));
    double const raise_mm = deployable.spawn.kind == unbound::DeployableKind::k_marker_turret
                                ? unbound::toMillimetersF64(unbound::k_marker_emitter_radius_mm)
                                : 0.0;
    return ShieldShellBox{
        unbound::render3d::Vec3{center.x, center.y, center.z + raise_mm},
        unbound::render3d::Vec3{half_x_mm + k_deployable_shield_shell_inflate_mm,
                                half_y_mm + k_deployable_shield_shell_inflate_mm,
                                half_z_mm + raise_mm + k_deployable_shield_shell_inflate_mm}};
}

void addDeployableModel(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::DeployableState const& deployable,
                        unbound::WeaponBoxPose const& frame, std::int64_t now_ns,
                        SDL_FColor owner_team, SDL_FColor owner_player) {
    using unbound::render3d::Vec3;
    Vec3 const center = toRenderVec3(frame.center);
    Vec3 const half_extents = toRenderVec3(frame.half_extents);
    Vec3 const forward = toRenderDir(frame.forward);
    Vec3 const right = toRenderDir(frame.right);
    Vec3 const up = toRenderDir(frame.up);
    auto const along_up = [&](double distance_mm) {
        return Vec3{center.x + up.x * distance_mm, center.y + up.y * distance_mm,
                    center.z + up.z * distance_mm};
    };
    double const hitpoint_fraction =
        deployable.spawn.hitpoints_max > 0
            ? static_cast<double>(deployable.live.hitpoints) / deployable.spawn.hitpoints_max
            : 0.0;
    switch (deployable.spawn.kind) {
        case unbound::DeployableKind::k_box:
            entity_renderer.addOrientedBox(center, half_extents, forward, right, up,
                                           deployableColor(owner_team, hitpoint_fraction));
            break;
        case unbound::DeployableKind::k_marker_turret: {
            entity_renderer.addOrientedBox(center, half_extents, forward, right, up,
                                           deployableColor(owner_team, hitpoint_fraction));
            Vec3 const emitter =
                along_up(static_cast<double>(
                             deployable.spawn.half_extents.z.numerical_value_in(unbound::mm)) +
                         unbound::toMillimetersF64(unbound::k_marker_emitter_radius_mm));
            entity_renderer.addSphere(
                emitter, unbound::toMillimetersF64(unbound::k_marker_emitter_radius_mm),
                owner_player);
            break;
        }
        case unbound::DeployableKind::k_mine: {
            double const mine_radius_mm = unbound::toMillimetersF64(unbound::k_mine_radius_mm);
            double const mine_half_thickness_mm =
                unbound::toMillimetersF64(unbound::k_mine_half_thickness_mm);
            if (deployable.spawn.mine_hovers) {
                HoverMineDiscAxes const axes =
                    hoverMineDiscAxes(hoverMinePose(now_ns, deployable.spawn.id));
                entity_renderer.addOrientedCylinder(center, toRenderDir(axes.horizontal),
                                                    mine_radius_mm, mine_half_thickness_mm * 0.5,
                                                    mineBodyColor(deployable, now_ns, owner_team));
                entity_renderer.addOrientedCylinder(center, toRenderDir(axes.vertical),
                                                    mine_radius_mm, mine_half_thickness_mm * 0.5,
                                                    mineCoreColor(deployable.spawn.payload));
                break;
            }
            entity_renderer.addOrientedCylinder(center, up, mine_radius_mm, mine_half_thickness_mm,
                                                mineBodyColor(deployable, now_ns, owner_team));
            double const core_half_extent_mm = mine_radius_mm * k_mine_core_radius_scale;
            entity_renderer.addOrientedBox(
                along_up(mine_half_thickness_mm + k_mine_core_cap_half_thickness_mm),
                Vec3{core_half_extent_mm, k_mine_core_cap_half_thickness_mm, core_half_extent_mm},
                forward, right, up, mineCoreColor(deployable.spawn.payload));
            break;
        }
        case unbound::DeployableKind::k_protector_turret: {
            // ISSUE 26-12-08-01 the intercept tracer is drawn after the blast it causes
            // ISSUE 26-12-08-02 a hit dome alternates teal and black frame to frame
            entity_renderer.addOrientedCylinder(
                along_up(-k_turret_tower_half_height_mm), up, k_protector_dome_radius_mm,
                k_turret_tower_half_height_mm, deployableColor(owner_team, hitpoint_fraction));
            entity_renderer.addSphere(center, k_protector_dome_radius_mm,
                                      deployableColor(owner_team, hitpoint_fraction));
            unbound::Vec3<double> const aim_dir =
                unbound::aimDirFromYawPitch(unbound::yawFromQuantum(deployable.live.aim_yaw),
                                            unbound::pitchFromQuantum(deployable.live.aim_pitch));
            Vec3 const barrel_center{center.x + aim_dir.x * k_protector_barrel_offset_mm,
                                     center.y + aim_dir.y * k_protector_barrel_offset_mm,
                                     center.z + aim_dir.z * k_protector_barrel_offset_mm};
            entity_renderer.addOrientedCylinder(
                barrel_center, Vec3{aim_dir.x, aim_dir.y, aim_dir.z}, k_protector_barrel_radius_mm,
                k_protector_barrel_half_length_mm,
                weaponColor(unbound::weapon::WeaponType::k_chaingun_s));
            break;
        }
    }
}

void addHeldPlaceable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now, unbound::BodyMotion const& motion,
                      SDL_FColor team_color, SDL_FColor player_color) {
    std::optional<unbound::WeaponBoxPose> const pose =
        unbound::heldPlaceablePose(state, aim, now, motion);
    std::optional<unbound::DeployableState> const held =
        unbound::heldDeployableState(state, aim, now, motion);
    if (!pose.has_value() || !held.has_value()) return;
    addDeployableModel(entity_renderer, *held, *pose, unbound::toNanos(now), team_color,
                       player_color);
}

void addHeldThrowable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now,
                      SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                      unbound::BodyMotion const& motion) {
    std::optional<unbound::Vec3<unbound::Length>> const center =
        unbound::heldThrowableCenter(state, aim, now, motion);
    if (!center.has_value()) return;
    unbound::weapon::WeaponType const round = state.spawn.arm_weapon;
    unbound::render3d::Vec3 const at = toRenderVec3(*center);
    if (unbound::weapon::behavior(round) == unbound::weapon::ImpactBehavior::k_hover) {
        HoverMineDiscAxes const axes = hoverMineDiscAxes(hoverMinePose(unbound::toNanos(now), 0));
        double const mine_radius_mm = unbound::toMillimetersF64(unbound::k_mine_radius_mm);
        double const half_thickness_mm =
            unbound::toMillimetersF64(unbound::k_mine_half_thickness_mm) * 0.5;
        SDL_FColor const color = mineCoreColor(unbound::weapon::payload(round));
        entity_renderer.addOrientedCylinder(at, toRenderDir(axes.horizontal), mine_radius_mm,
                                            half_thickness_mm, color);
        entity_renderer.addOrientedCylinder(at, toRenderDir(axes.vertical), mine_radius_mm,
                                            half_thickness_mm, color);
        return;
    }
    entity_renderer.addSphere(at,
                              projectileHeadRenderRadiusMm(unbound::weapon::projectile(round))
                                  .numerical_value_in(unbound::mm),
                              color_for_weapon(round));
}

std::vector<TubeDrawSegment> tubeDrawSegments(unbound::TubeCurve const& curve, bool flatten) {
    std::vector<TubeDrawSegment> segments;
    std::size_t const count = k_tube_draw_segments + k_tube_bend_draw_segments;
    segments.reserve(count);
    double const radius = curve.radius_mm;
    CubicSpan const leg{.control_mm = curve.shape.leg_mm};
    CubicSpan const bend{.control_mm = curve.shape.bend_mm};
    unbound::Vec3<double> normal{0.0, 0.0, 1.0};
    unbound::Vec3<double> across{1.0, 0.0, 0.0};
    unbound::Vec3<double> previous = cubicSpanPoint(leg, 0.0);
    for (std::size_t i = 0; i < count; ++i) {
        unbound::Vec3<double> const next =
            i < k_tube_draw_segments
                ? cubicSpanPoint(
                      leg, static_cast<double>(i + 1) / static_cast<double>(k_tube_draw_segments))
                : cubicSpanPoint(bend, static_cast<double>(i + 1 - k_tube_draw_segments) /
                                           static_cast<double>(k_tube_bend_draw_segments));
        unbound::Vec3<double> const delta = next - previous;
        double const length = unbound::magnitude(delta);
        if (length > 1e-9) {
            unbound::Vec3<double> const axis = delta * (1.0 / length);
            unbound::Vec3<double> const seed =
                i == 0 ? unbound::Vec3<double>{0.0, 0.0, 1.0} : normal;
            unbound::Vec3<double> candidate = seed - axis * unbound::dot(seed, axis);
            if (unbound::magnitude(candidate) < 1e-6) {
                unbound::Vec3<double> const fallback =
                    i == 0 ? unbound::Vec3<double>{1.0, 0.0, 0.0} : across;
                candidate = fallback - axis * unbound::dot(fallback, axis);
            }
            normal = unbound::normalized(candidate);
            across = unbound::cross(axis, normal);
        }
        double half_width = radius;
        double half_depth = radius;
        if (flatten) {
            double const share = std::min(
                1.0, static_cast<double>(i) / static_cast<double>(k_tube_flatten_segments));
            double const ratio = curve.base_flatten + ((1.0 - curve.base_flatten) * share);
            half_width = radius * std::sqrt(ratio);
            half_depth = radius / std::sqrt(ratio);
        }
        segments.push_back(TubeDrawSegment{.start = previous,
                                           .end = next,
                                           .across = across,
                                           .normal = normal,
                                           .half_width_mm = half_width,
                                           .half_depth_mm = half_depth});
        previous = next;
    }
    return segments;
}

std::vector<unbound::render3d::TubeRing> tubeArmSkinRings(
    std::span<TubeDrawSegment const> segments) {
    std::vector<unbound::render3d::TubeRing> rings;
    if (segments.empty()) return rings;
    rings.reserve(segments.size() + 1);
    for (TubeDrawSegment const& segment : segments) {
        rings.push_back({toRenderVec3(segment.start),
                         toRenderDir(segment.across) * segment.half_width_mm,
                         toRenderDir(segment.normal) * segment.half_depth_mm});
    }
    TubeDrawSegment const& last = segments.back();
    rings.push_back({toRenderVec3(last.end), toRenderDir(last.across) * last.half_width_mm,
                     toRenderDir(last.normal) * last.half_depth_mm});
    return rings;
}

void addTubeArms(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                 unbound::WeaponAim const& aim, unbound::TickPoint now,
                 unbound::BodyMotion const& motion, SuitModel model, SDL_FColor armor_color,
                 SDL_FColor body_color, AuxArmStyle aux_style) {
    bool const mesh = model == SuitModel::k_mesh;
    float const stripe_glow = glowForAlpha(k_glow_tube_stripe, 1.0f);
    for (unbound::TubeCurve const& curve :
         unbound::tubeCurves(state, aim, now, motion, presentation)) {
        if (mesh) {
            switch (aux_style) {
                case AuxArmStyle::k_striped_tube: {
                    std::vector<TubeDrawSegment> const segments = tubeDrawSegments(curve, true);
                    if (segments.empty()) continue;
                    entity_renderer.addSkinnedTube(
                        tubeArmSkinRings(segments),
                        {armor_color, armor_color, armor_color, body_color}, stripe_glow);
                    TubeDrawSegment const& first = segments.front();
                    unbound::Vec3<double> const delta = first.end - first.start;
                    double const length = unbound::magnitude(delta);
                    unbound::Vec3<double> const axis =
                        length > 1e-6 ? delta * (1.0 / length)
                                      : unbound::cross(first.normal, first.across);
                    entity_renderer.addOrientedEllipticCylinder(
                        toRenderVec3(first.start - axis * k_tube_root_cap_half_length_mm),
                        toRenderDir(axis), toRenderDir(first.across), toRenderDir(first.normal),
                        first.half_width_mm, first.half_depth_mm, k_tube_root_cap_half_length_mm,
                        armor_color);
                    entity_renderer.addSphere(toRenderVec3(segments.back().end),
                                              segments.back().half_depth_mm, armor_color);
                    continue;
                }
                case AuxArmStyle::k_telescoping: {
                    std::array<CubicSpan, 2> const spans{
                        CubicSpan{.control_mm = curve.shape.leg_mm},
                        CubicSpan{.control_mm = curve.shape.bend_mm}};
                    std::size_t const span_count = curve.shape.bend_rad > 0.0 ? 2 : 1;
                    std::vector<TubeSample> const path =
                        sampleTube(std::span<CubicSpan const>(spans.data(), span_count),
                                   k_tube_draw_segments, curve.radius_mm, curve.radius_mm);
                    addTelescope(entity_renderer, path, k_telescope_aux_sleeves, body_color,
                                 armor_color);
                    continue;
                }
            }
        }
        std::vector<TubeDrawSegment> const segments = tubeDrawSegments(curve, false);
        for (TubeDrawSegment const& segment : segments) {
            unbound::Vec3<double> const delta = segment.end - segment.start;
            double const length = unbound::magnitude(delta);
            entity_renderer.addSphere(toRenderVec3(segment.start), segment.half_depth_mm,
                                      armor_color);
            if (length <= 1e-6) continue;
            unbound::Vec3<double> const axis = delta * (1.0 / length);
            unbound::Vec3<double> const middle = segment.start + delta * 0.5;
            entity_renderer.addOrientedCylinder(toRenderVec3(middle), toRenderDir(axis),
                                                segment.half_width_mm, length * 0.5, armor_color);
        }
        if (!segments.empty()) {
            entity_renderer.addSphere(toRenderVec3(segments.back().end),
                                      segments.back().half_depth_mm, armor_color);
        }
    }
}

std::optional<SidearmHarnessDraw> sidearmHarnessDraw(unbound::PlayerState const& state,
                                                     unbound::AgentPresentation const& presentation,
                                                     unbound::WeaponAim const& aim,
                                                     unbound::TickPoint now,
                                                     unbound::BodyMotion const& motion) {
    std::optional<double> const share = unbound::sidearmHandShare(state, presentation, now);
    if (!share.has_value() || *share >= 1.0) return std::nullopt;
    return sidearmHarnessDraw(state, presentation, now,
                              unbound::torsoSkeletonPose(state, aim.frame, motion),
                              unbound::humanArmPoses(state, aim, now, motion, presentation).right);
}

std::optional<SidearmHarnessDraw> sidearmHarnessDraw(unbound::PlayerState const& state,
                                                     unbound::AgentPresentation const& presentation,
                                                     unbound::TickPoint now,
                                                     unbound::SkeletonPose const& torso,
                                                     unbound::HumanArmPose const& right) {
    std::optional<double> const share = unbound::sidearmHandShare(state, presentation, now);
    if (!share.has_value() || *share >= 1.0) return std::nullopt;
    std::optional<unbound::InventorySlot> const slot = unbound::sidearmSlot(state);
    if (!slot.has_value()) return std::nullopt;
    unbound::SidearmSnapPose const pose = unbound::sidearmSnapPose(
        state.spawn.suit_type, state.spawn.loadout.weapons[static_cast<std::size_t>(*slot)],
        unbound::forearmBone(torso, right, unbound::BodySide::k_right), right, *share);
    return SidearmHarnessDraw{
        .ring = pose.ring,
        .bar_radius = unbound::MilliMeterF64{unbound::k_sidearm_ring_bar_radius},
        .color = k_forearm_mount_color};
}

namespace {

/// \brief Emits `draw` as `addSidearmHarness` documents; nothing when `draw` is nullopt.
void emitSidearmHarness(unbound::render3d::EntityRenderer& entity_renderer,
                        std::optional<SidearmHarnessDraw> const& draw) {
    if (!draw.has_value()) return;
    double const radius_mm = draw->bar_radius.numerical_value_in(unbound::mm);
    auto const& points = draw->ring.points;
    for (std::size_t i = 0; i < points.size(); ++i) {
        unbound::render3d::Vec3 const from = toRenderVec3(points[i]);
        unbound::render3d::Vec3 const delta = toRenderVec3(points[(i + 1) % points.size()]) - from;
        double const length_mm = unbound::render3d::length(delta);
        entity_renderer.addOrientedCylinder(from + delta * 0.5, delta * (1.0 / length_mm),
                                            radius_mm, length_mm * 0.5, draw->color);
        entity_renderer.addSphere(from, radius_mm, draw->color);
    }
}

/// \brief Emits `draw` as `addMeleeRail` documents; nothing when `draw` is nullopt.
void emitMeleeRail(unbound::render3d::EntityRenderer& entity_renderer,
                   std::optional<MeleeRailDraw> const& draw) {
    if (!draw.has_value()) return;
    unbound::WeaponBoxPose const& rail = draw->rail;
    entity_renderer.addOrientedBox(toRenderVec3(rail.center), toRenderVec3(rail.half_extents),
                                   toRenderDir(rail.forward), toRenderDir(rail.right),
                                   toRenderDir(rail.up), draw->color);
}

}  // namespace

void addSidearmHarness(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::PlayerState const& state,
                       unbound::AgentPresentation const& presentation,
                       unbound::WeaponAim const& aim, unbound::TickPoint now,
                       unbound::BodyMotion const& motion) {
    emitSidearmHarness(entity_renderer, sidearmHarnessDraw(state, presentation, aim, now, motion));
}

std::optional<MeleeRailDraw> meleeRailDraw(unbound::PlayerState const& state,
                                           unbound::AgentPresentation const& presentation,
                                           unbound::WeaponAim const& aim, unbound::TickPoint now,
                                           unbound::BodyMotion const& motion) {
    if (state.spawn.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)] ==
        unbound::weapon::WeaponType::k_none) {
        return std::nullopt;
    }
    return meleeRailDraw(state, unbound::torsoSkeletonPose(state, aim.frame, motion),
                         unbound::humanArmPoses(state, aim, now, motion, presentation).left);
}

std::optional<MeleeRailDraw> meleeRailDraw(unbound::PlayerState const& state,
                                           unbound::SkeletonPose const& torso,
                                           unbound::HumanArmPose const& left) {
    if (state.spawn.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)] ==
        unbound::weapon::WeaponType::k_none) {
        return std::nullopt;
    }
    unbound::BoneFrame const forearm = unbound::forearmBone(torso, left, unbound::BodySide::k_left);
    return MeleeRailDraw{.rail = unbound::meleeRailBox(state.spawn.suit_type, forearm),
                         .color = k_forearm_mount_color};
}

void addMeleeRail(unbound::render3d::EntityRenderer& entity_renderer,
                  unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                  unbound::WeaponAim const& aim, unbound::TickPoint now,
                  unbound::BodyMotion const& motion) {
    emitMeleeRail(entity_renderer, meleeRailDraw(state, presentation, aim, now, motion));
}

void addCarrierArms(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now, SDL_FColor body_color,
                    unbound::BodyMotion const& motion, SuitModel model, SuitMeshTable const& meshes,
                    SDL_FColor armor_color, SDL_FColor effect_color, SuitPoseFrame const& poses) {
    emitSidearmHarness(entity_renderer,
                       sidearmHarnessDraw(state, presentation, now, poses.torso, poses.arms.right));
    emitMeleeRail(entity_renderer, meleeRailDraw(state, poses.torso, poses.arms.left));
    addTubeArms(entity_renderer, state, presentation, aim, now, motion, model, armor_color,
                body_color, factionStyle(meshes.faction).aux_arms);
    std::optional<unbound::LargeArmPose> const arm =
        unbound::largeArmPose(state, aim, now, motion, presentation);
    if (!arm.has_value()) return;
    unbound::GripperPose const gripper =
        unbound::largeGripperPose(*arm, state, poses.weapon_boxes, poses.torso);
    if (model == SuitModel::k_mesh) {
        addMeshRobotArm(entity_renderer, largeArmChain(*arm, gripper), state.spawn.suit_type,
                        meshes, RobotArm::k_large, body_color, armor_color, effect_color);
        return;
    }
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    double const segment_radius_mm = arm->segment_radius.numerical_value_in(unbound::mm);
    double const joint_radius_mm = (arm->segment_radius * unbound::k_arm_elbow_joint_radius_scale)
                                       .numerical_value_in(unbound::mm);
    for (std::size_t j = 0; j + 1 < arm->joint.size(); ++j) {
        unbound::render3d::Vec3 const start = toRenderVec3(arm->joint[j]);
        unbound::render3d::Vec3 const end = j + 2 == arm->joint.size()
                                                ? toRenderVec3(gripper.hub_center)
                                                : toRenderVec3(arm->joint[j + 1]);
        entity_renderer.addSphere(start, joint_radius_mm, darkened);
        addArmSegment(entity_renderer, start, end, segment_radius_mm, darkened);
    }
    addGripper(entity_renderer, gripper, darkened);
}

void addArmWeaponBox(unbound::render3d::EntityRenderer& entity_renderer,
                     unbound::PlayerState const& state,
                     unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                     unbound::TickPoint now,
                     SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                     unbound::BodyMotion const& motion) {
    if (state.live.arm.item == unbound::ArmItem::k_grapple) {
        unbound::WeaponBoxPose const pose =
            unbound::armWeaponBoxPose(state, aim, now, motion, presentation);
        unbound::WeaponPartPoses const parts =
            unbound::weaponPartPoses(pose, unbound::weapon::WeaponType::k_grapple, 0.0, 0.0, 0.0,
                                     unbound::weapon::WeaponCategoryType::k_arm);
        for (std::size_t i = 0; i < parts.count; ++i) {
            addWeaponPart(entity_renderer, parts.parts[i], k_grapple_line_color);
        }
        return;
    }
    if (state.live.arm.item != unbound::ArmItem::k_weapon) return;
    unbound::weapon::WeaponType const weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_arm)];
    if (weapon == unbound::weapon::WeaponType::k_none) return;
    unbound::WeaponBoxPose const pose =
        unbound::armWeaponBoxPose(state, aim, now, motion, presentation);
    unbound::WeaponPartPoses const parts = unbound::weaponPartPoses(
        pose, weapon, 0.0, 0.0, 0.0, unbound::weapon::WeaponCategoryType::k_arm);
    SDL_FColor const color = color_for_weapon(weapon);
    for (std::size_t i = 0; i < parts.count; ++i) {
        addWeaponPart(entity_renderer, parts.parts[i], color);
    }
}

unbound::render3d::Vec3 grappleLauncherFront(unbound::PlayerState const& state,
                                             unbound::AgentPresentation const& presentation,
                                             unbound::WeaponAim const& aim, unbound::TickPoint now,
                                             unbound::BodyMotion const& motion) {
    unbound::WeaponBoxPose const launcher =
        unbound::armWeaponBoxPose(state, aim, now, motion, presentation);
    unbound::Vec3<unbound::Length> const front =
        launcher.center + launcher.forward * launcher.half_extents.z;
    return unbound::render3d::Vec3{front.x.numerical_value_in(unbound::mm),
                                   front.y.numerical_value_in(unbound::mm),
                                   front.z.numerical_value_in(unbound::mm)};
}

namespace {

/// \brief The polyline `addGrappleLine` draws for `state`'s rope: `grappleRopeGeometry` of the
///   rope path from the simulation's rope start (`ropeOwnerEnd`) to the anchor, its first point
///   replaced by the drawn launcher front.
unbound::GrappleRope drawnGrappleRope(unbound::PlayerState const& state,
                                      unbound::GameMap const& map,
                                      unbound::AgentPresentation const& presentation,
                                      unbound::WeaponAim const& aim, unbound::TickPoint now,
                                      unbound::BodyMotion const& motion) {
    if (state.live.grapple.phase == unbound::GrapplePhase::k_idle) return {};
    unbound::Vec3<unbound::Length> const owner_end = unbound::ropeOwnerEnd(state);
    unbound::Vec3<double> const owner_end_mm{owner_end.x.numerical_value_in(unbound::mm),
                                             owner_end.y.numerical_value_in(unbound::mm),
                                             owner_end.z.numerical_value_in(unbound::mm)};
    unbound::render3d::Vec3 const launcher_front =
        grappleLauncherFront(state, presentation, aim, now, motion);
    unbound::Vec3<double> const hand_mm{launcher_front.x, launcher_front.y, launcher_front.z};
    unbound::Vec3<double> const anchor_mm{
        static_cast<double>(state.live.grapple.anchor.x.numerical_value_in(unbound::mm)),
        static_cast<double>(state.live.grapple.anchor.y.numerical_value_in(unbound::mm)),
        static_cast<double>(state.live.grapple.anchor.z.numerical_value_in(unbound::mm))};
    unbound::RopePath const path =
        unbound::ropePath(state.live.grapple, owner_end_mm, anchor_mm, map.structures);
    return unbound::grappleRopeGeometry(state, path.points_mm, hand_mm);
}

/// \brief `grappleHookHead` of the already drawn polyline `rope`.
std::optional<GrappleHookHead> hookHeadOf(unbound::GrapplePhase phase,
                                          unbound::GrappleRope const& rope,
                                          unbound::render3d::Vec3 const& camera_pos_mm,
                                          double viewport_px_per_radian) {
    bool const hook_out =
        phase == unbound::GrapplePhase::k_flying || phase == unbound::GrapplePhase::k_attached;
    if (!hook_out || rope.points_mm.size() < 2) return std::nullopt;
    unbound::render3d::Vec3 const hook = toRenderVec3(rope.points_mm.back());
    double const hook_camera_distance_mm = unbound::render3d::length(
        {camera_pos_mm.x - hook.x, camera_pos_mm.y - hook.y, camera_pos_mm.z - hook.z});
    double const hook_body_radius_mm =
        unbound::weapon::describe(unbound::weapon::ProjectileType::k_grapple_hook)
            .radius.numerical_value_in(unbound::mm);
    double const hook_radius_mm =
        std::max(hook_body_radius_mm, hook_camera_distance_mm * (k_grapple_hook_target_px * 0.5) /
                                          viewport_px_per_radian);
    return GrappleHookHead{.center_mm = hook, .radius_mm = hook_radius_mm};
}

}  // namespace

std::optional<GrappleHookHead> grappleHookHead(
    unbound::PlayerState const& state, unbound::GameMap const& map,
    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
    unbound::TickPoint now, unbound::BodyMotion const& motion,
    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian) {
    return hookHeadOf(state.live.grapple.phase,
                      drawnGrappleRope(state, map, presentation, aim, now, motion), camera_pos_mm,
                      viewport_px_per_radian);
}

void addGrappleLine(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::GameMap const& map,
                    unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                    unbound::TickPoint now, unbound::BodyMotion const& motion,
                    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian) {
    unbound::GrappleRope const rope = drawnGrappleRope(state, map, presentation, aim, now, motion);
    if (rope.points_mm.size() < 2) return;

    SDL_FColor const color = k_grapple_line_color;
    double const half_angle_rad = (k_grapple_line_target_px * 0.5) / viewport_px_per_radian;
    auto const camera_distance = [&](unbound::render3d::Vec3 const& p) {
        return unbound::render3d::length(
            {camera_pos_mm.x - p.x, camera_pos_mm.y - p.y, camera_pos_mm.z - p.z});
    };

    // Per-segment treatment applied to each leg of
    // the polyline in turn: a first-person view's eye sits right next to the rope's own near end,
    // so drawing a segment from there shows the cylinder end-on -- an opaque wedge filling much of
    // the frame regardless of radius.
    unbound::GrapplePhase const phase = state.live.grapple.phase;
    bool const launcher_leg_unpushed =
        phase == unbound::GrapplePhase::k_flying || phase == unbound::GrapplePhase::k_attached;
    for (std::size_t i = 0; i + 1 < rope.points_mm.size(); ++i) {
        unbound::render3d::Vec3 near_point = toRenderVec3(rope.points_mm[i]);
        unbound::render3d::Vec3 const far_point = toRenderVec3(rope.points_mm[i + 1]);
        unbound::render3d::Vec3 const full_delta = {
            far_point.x - near_point.x, far_point.y - near_point.y, far_point.z - near_point.z};
        double const full_length = unbound::render3d::length(full_delta);
        if (full_length < 1e-6) continue;
        unbound::render3d::Vec3 const dir = {full_delta.x / full_length, full_delta.y / full_length,
                                             full_delta.z / full_length};

        // Push the near end out along `dir` until it is at least
        // k_grapple_line_min_camera_distance_mm from the camera (a no-op once it already is, e.g.
        // every remote agent's own cord), never past the segment's own midpoint.
        double travelled = 0.0;
        bool const pushable = !(i == 0 && launcher_leg_unpushed);
        if (pushable && camera_distance(near_point) < k_grapple_line_min_camera_distance_mm) {
            travelled = std::min(k_grapple_line_min_camera_distance_mm, full_length * 0.5);
        }

        // Screen-space width bound, piece by piece: each piece's radius is sized from its own
        // closer end's distance to the camera, and a piece is at most a quarter of that distance
        // long, so the cord subtends close to k_grapple_line_target_px along its whole length --
        // a single radius for a long leg seen from one end would fall below a pixel toward the far
        // end and the drawn cord would stop short of the hook. Small-angle approximation (radius
        // = distance * half_angle_rad).
        while (full_length - travelled > 1e-6) {
            unbound::render3d::Vec3 const piece_start = {near_point.x + dir.x * travelled,
                                                         near_point.y + dir.y * travelled,
                                                         near_point.z + dir.z * travelled};
            double const start_distance =
                std::max(camera_distance(piece_start), k_grapple_line_min_camera_distance_mm);
            double const piece_length = std::min(full_length - travelled, start_distance * 0.25);
            unbound::render3d::Vec3 const piece_end = {piece_start.x + dir.x * piece_length,
                                                       piece_start.y + dir.y * piece_length,
                                                       piece_start.z + dir.z * piece_length};
            double const closer_distance =
                std::max(std::min(camera_distance(piece_start), camera_distance(piece_end)),
                         k_grapple_line_min_camera_distance_mm);
            double const radius_mm =
                std::max(k_grapple_line_min_radius_mm, closer_distance * half_angle_rad);
            unbound::render3d::Vec3 const midpoint = {(piece_start.x + piece_end.x) * 0.5,
                                                      (piece_start.y + piece_end.y) * 0.5,
                                                      (piece_start.z + piece_end.z) * 0.5};
            entity_renderer.addOrientedCylinder(midpoint, dir, radius_mm, piece_length * 0.5,
                                                color);
            travelled += piece_length;
        }
    }

    if (std::optional<GrappleHookHead> const head =
            hookHeadOf(phase, rope, camera_pos_mm, viewport_px_per_radian)) {
        entity_renderer.addSphere(head->center_mm, head->radius_mm, k_grapple_hook_color);
    }
}

void addTrajectoryTube(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::TrajectoryTube const& tube) {
    if (tube.centers_mm.size() < 2) return;
    SDL_FColor const color{tube.color.r, tube.color.g, tube.color.b, tube.color.a};
    auto const at = [&tube](std::size_t i) {
        return unbound::render3d::Vec3{tube.centers_mm[i].x, tube.centers_mm[i].y,
                                       tube.centers_mm[i].z};
    };
    for (std::size_t i = 0; i + 1 < tube.centers_mm.size(); ++i) {
        unbound::render3d::Vec3 const a = at(i);
        unbound::render3d::Vec3 const b = at(i + 1);
        unbound::render3d::Vec3 const delta{b.x - a.x, b.y - a.y, b.z - a.z};
        double const length = unbound::render3d::length(delta);
        if (length <= 1.0) continue;
        unbound::render3d::Vec3 const axis{delta.x / length, delta.y / length, delta.z / length};
        unbound::render3d::Vec3 const midpoint{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5,
                                               (a.z + b.z) * 0.5};
        entity_renderer.addTranslucentOrientedTube(midpoint, axis, tube.radius_mm, length * 0.5,
                                                   color);
    }
    entity_renderer.addTranslucentSphere(at(0), tube.radius_mm, color);
    entity_renderer.addTranslucentSphere(at(tube.centers_mm.size() - 1), tube.radius_mm, color);
}

namespace {

/// \brief Draws the beam from `start` to `end` in addMarkerBeam's pieces, starting `pushed_mm`
///   along it: each piece at most max(600 mm, k_marker_beam_segment_distance_fraction * its start's
///   camera distance) long (at most k_marker_beam_max_segments pieces, the last running to the
///   end), radius max(k_grapple_line_min_radius_mm, farthest camera distance *
///   k_marker_beam_target_px / 2 / viewport_px_per_radian). `opaque`: glowing cylinders
///   (k_glow_peak_marker_beam) in fullValueColor(color); else uncapped translucent tubes in its RGB
///   at alpha k_grapple_aim_no_attach_alpha, glow 0. Nothing for a zero-length beam.
void addBeamPieces(unbound::render3d::EntityRenderer& entity_renderer, unbound::Vec3d const& start,
                   unbound::Vec3d const& end, unbound::RenderColor beam_color, double pushed_mm,
                   bool opaque, unbound::render3d::Vec3 const& camera_pos_mm,
                   double viewport_px_per_radian) {
    using unbound::render3d::Vec3;
    Vec3 const full_delta{end.x - start.x, end.y - start.y, end.z - start.z};
    double const full_length = unbound::render3d::length(full_delta);
    if (full_length < 1e-6) return;
    Vec3 const dir{full_delta.x / full_length, full_delta.y / full_length,
                   full_delta.z / full_length};
    auto const camera_distance = [&camera_pos_mm](Vec3 const& p) {
        return unbound::render3d::length(
            Vec3{camera_pos_mm.x - p.x, camera_pos_mm.y - p.y, camera_pos_mm.z - p.z});
    };
    double const half_angle_rad = (k_marker_beam_target_px * 0.5) / viewport_px_per_radian;
    SDL_FColor color = fullValueColor(beam_color);
    if (!opaque) color.a = k_grapple_aim_no_attach_alpha;
    auto const point_at = [&](double t) {
        return Vec3{start.x + dir.x * t, start.y + dir.y * t, start.z + dir.z * t};
    };
    double t0 = pushed_mm;
    for (int segment = 0; segment < k_marker_beam_max_segments && t0 < full_length; ++segment) {
        Vec3 const a = point_at(t0);
        double const step_mm =
            std::max(k_grapple_line_min_camera_distance_mm,
                     k_marker_beam_segment_distance_fraction *
                         std::max(camera_distance(a), k_grapple_line_min_camera_distance_mm));
        double const t1 = segment + 1 == k_marker_beam_max_segments
                              ? full_length
                              : std::min(full_length, t0 + step_mm);
        Vec3 const b = point_at(t1);
        double const farthest_mm = std::max(
            {camera_distance(a), camera_distance(b), k_grapple_line_min_camera_distance_mm});
        double const radius_mm =
            std::max(k_grapple_line_min_radius_mm, farthest_mm * half_angle_rad);
        double const length = t1 - t0;
        if (length > 1e-6) {
            Vec3 const midpoint{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5, (a.z + b.z) * 0.5};
            if (opaque) {
                entity_renderer.addOrientedCylinder(midpoint, dir, radius_mm, length * 0.5, color,
                                                    k_glow_peak_marker_beam);
            } else {
                entity_renderer.addTranslucentOrientedTube(midpoint, dir, radius_mm, length * 0.5,
                                                           color);
            }
        }
        t0 = t1;
    }
}

}  // namespace

void addGrappleAim(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::GrappleAimOverlay const& aim, unbound::render3d::Vec3 const& start_mm,
                   unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian) {
    if (aim.path_mm.size() < 2) return;
    bool const attaches = aim.orb.has_value();
    unbound::Vec3d previous{start_mm.x, start_mm.y, start_mm.z};
    for (std::size_t i = 1; i < aim.path_mm.size(); ++i) {
        addBeamPieces(entity_renderer, previous, aim.path_mm[i], aim.path_color, 0.0, attaches,
                      camera_pos_mm, viewport_px_per_radian);
        previous = aim.path_mm[i];
    }
    if (!attaches) return;
    unbound::render3d::Vec3 const center{aim.orb->center_mm.x, aim.orb->center_mm.y,
                                         aim.orb->center_mm.z};
    SDL_FColor const color{aim.orb->color.r, aim.orb->color.g, aim.orb->color.b, aim.orb->color.a};
    if (aim.orb->opaque) {
        entity_renderer.addSphere(center, aim.orb->radius_mm, color);
    } else {
        entity_renderer.addTranslucentSphere(center, aim.orb->radius_mm, color);
    }
}

double markerBeamStartOffsetMm(unbound::MarkerBeam const& beam,
                               unbound::render3d::Vec3 const& camera_pos_mm) {
    using unbound::render3d::Vec3;
    if (beam.wrist_agent.has_value()) return 0.0;
    Vec3 const start{beam.start_mm.x, beam.start_mm.y, beam.start_mm.z};
    double const length = unbound::render3d::length(
        Vec3{beam.end_mm.x - start.x, beam.end_mm.y - start.y, beam.end_mm.z - start.z});
    double const camera_distance = unbound::render3d::length(
        Vec3{camera_pos_mm.x - start.x, camera_pos_mm.y - start.y, camera_pos_mm.z - start.z});
    if (camera_distance < k_grapple_line_min_camera_distance_mm) {
        return std::min(k_grapple_line_min_camera_distance_mm, length * 0.5);
    }
    return 0.0;
}

SDL_FColor fullValueColor(unbound::RenderColor color) {
    float const peak = std::max({color.r, color.g, color.b});
    if (peak <= 0.0f) return SDL_FColor{1.0f, 1.0f, 1.0f, color.a};
    return SDL_FColor{color.r / peak, color.g / peak, color.b / peak, color.a};
}

void addMarkerBeam(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                   double viewport_px_per_radian) {
    addBeamPieces(entity_renderer, beam.start_mm, beam.end_mm, beam.color,
                  markerBeamStartOffsetMm(beam, camera_pos_mm), true, camera_pos_mm,
                  viewport_px_per_radian);
}

void addLaserHitDot(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                    double viewport_px_per_radian) {
    if (!beam.wrist_agent.has_value() || !beam.hit) return;
    unbound::render3d::Vec3 const to_end{beam.end_mm.x - camera_pos_mm.x,
                                         beam.end_mm.y - camera_pos_mm.y,
                                         beam.end_mm.z - camera_pos_mm.z};
    double const end_distance_mm = unbound::render3d::length(to_end);
    double const distance_mm = std::max(end_distance_mm, k_grapple_line_min_camera_distance_mm);
    double const radius_mm =
        std::max(k_grapple_line_min_radius_mm,
                 distance_mm * (k_laser_dot_target_px * 0.5) / viewport_px_per_radian);
    double const pull = end_distance_mm > 1e-6 ? radius_mm / end_distance_mm : 0.0;
    unbound::render3d::Vec3 const center{beam.end_mm.x - to_end.x * pull,
                                         beam.end_mm.y - to_end.y * pull,
                                         beam.end_mm.z - to_end.z * pull};
    entity_renderer.addSphere(center, radius_mm, fullValueColor(beam.color),
                              k_glow_peak_marker_beam);
}

namespace {

/// \brief `suitMeshDraws` on the already posed body parts `poses` (`posedBodyPartPoses` of the
///   same arguments) and hands `hands` (`humanHandPoses` of the same arguments).
std::vector<SuitMeshDraw> suitMeshDrawsOn(unbound::PlayerState const& state,
                                          unbound::BodyPartPoses const& poses,
                                          unbound::HumanHandPoses const& hands,
                                          SuitMeshTable const& meshes, SuitMeshScope scope,
                                          bool armor) {
    auto const s = static_cast<std::size_t>(state.spawn.suit_type);
    unbound::render3d::SkinPattern const skin =
        armor ? unbound::render3d::drawPatternOf(factionStyle(meshes.faction).mesh.skin)
              : unbound::render3d::SkinPattern::k_none;
    std::vector<SuitMeshDraw> draws;
    draws.reserve(poses.count * 3 + 2 * unbound::k_hand_part_count);
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::BodyPartPose const& part = poses.parts[i];
        if (part.kind == unbound::BodyPartKind::k_hand) continue;
        if (scope == SuitMeshScope::k_first_person_arms && !isArmSidePart(part.kind)) continue;
        if (scope == SuitMeshScope::k_first_person_body && isHeadPart(part.kind)) continue;
        std::optional<unbound::render3d::SeatCarry> const carry =
            part.kind == unbound::BodyPartKind::k_pelvis
                ? std::optional(unbound::render3d::seatCarryFrames(state.spawn.suit_type, poses))
                : std::nullopt;
        auto const on_part = [&](std::size_t mesh) {
            return SuitMeshDraw{.mesh = mesh,
                                .origin = part.frame_origin,
                                .right = part.frame_right,
                                .up = part.frame_up,
                                .forward = part.frame_forward,
                                .skin = skin,
                                .carry = carry};
        };
        draws.push_back(on_part(meshes.base_mesh[s][i]));
        if (armor && meshes.armor_mesh[s][i].has_value()) {
            draws.push_back(on_part(*meshes.armor_mesh[s][i]));
        }
        if (armor && meshes.shell_mesh[s][i].has_value()) {
            SuitMeshDraw shell = on_part(*meshes.shell_mesh[s][i]);
            shell.skin = unbound::render3d::SkinPattern::k_milk_shell;
            shell.translucent = true;
            shell.glow_share = k_core_dome_glow_share;
            draws.push_back(shell);
        }
    }
    for (unbound::HandPose const* hand : {&hands.left, &hands.right}) {
        for (std::size_t p = 0; p < unbound::k_hand_part_count; ++p) {
            unbound::WeaponBoxPose const& box = hand->parts[p];
            draws.push_back(SuitMeshDraw{.mesh = meshes.hand_mesh[s][p],
                                         .origin = box.center,
                                         .right = box.right,
                                         .up = box.up,
                                         .forward = box.forward});
        }
    }
    return draws;
}

/// \brief The arms of `state` solved once and what is built on them: the posed skeleton, its body
///   parts and both hands, each bit for bit the value its own solving function returns for the
///   same arguments.
struct SolvedBody {
    unbound::HumanArmPoses arms;
    unbound::SkeletonPose skeleton;
    unbound::BodyPartPoses parts;
    unbound::HumanHandPoses hands;
};

/// \brief `SolvedBody` of `state` on already solved `arms`: `posedSkeleton` on those arms,
///   `bodyPartPosesOn` that skeleton and `humanHandPoses` on those arms.
/// \pre as `posedSkeleton`.
SolvedBody solvedBodyOn(unbound::PlayerState const& state, unbound::HumanArmPoses const& arms,
                        unbound::WeaponAim const& aim, unbound::BodyMotion const& motion) {
    SolvedBody body{.arms = arms};
    body.skeleton = unbound::posedSkeleton(state, aim, body.arms, motion);
    body.parts = unbound::bodyPartPosesOn(state, body.skeleton);
    body.hands = unbound::humanHandPoses(state.spawn.suit_type, body.arms);
    return body;
}

/// \brief `SolvedBody` of `state`: `humanArmPoses` once, then `solvedBodyOn` those arms.
/// \pre as `humanArmPoses`.
SolvedBody solvedBody(unbound::PlayerState const& state,
                      unbound::AgentPresentation const& presentation, unbound::WeaponAim const& aim,
                      unbound::TickPoint now, unbound::BodyMotion const& motion) {
    return solvedBodyOn(state, unbound::humanArmPoses(state, aim, now, motion, presentation), aim,
                        motion);
}

}  // namespace

std::vector<SuitMeshDraw> suitMeshDraws(unbound::PlayerState const& state,
                                        unbound::AgentPresentation const& presentation,
                                        unbound::WeaponAim const& aim, unbound::TickPoint now,
                                        unbound::BodyMotion const& motion,
                                        SuitMeshTable const& meshes, SuitMeshScope scope,
                                        bool armor) {
    SolvedBody const body = solvedBody(state, presentation, aim, now, motion);
    return suitMeshDrawsOn(state, body.parts, body.hands, meshes, scope, armor);
}

namespace {

/// \brief The pattern `faction`'s helmet optics draw with: `k_glass_orb` on a `k_twin_domes`
///   helmet, else `k_none`.
unbound::render3d::SkinPattern opticsPattern(Faction faction) {
    return factionStyle(faction).mesh.helmet == render::HelmetStyle::k_twin_domes
               ? unbound::render3d::SkinPattern::k_glass_orb
               : unbound::render3d::SkinPattern::k_none;
}

/// \brief `helmetOpticsDraw` on the already posed body parts `poses` (`posedBodyPartPoses` of the
///   same arguments).
std::optional<SuitMeshDraw> helmetOpticsDrawOn(unbound::PlayerState const& state,
                                               unbound::BodyPartPoses const& poses,
                                               SuitMeshTable const& meshes) {
    std::optional<std::size_t> const mesh =
        meshes.optics_mesh[static_cast<std::size_t>(state.spawn.suit_type)];
    if (!mesh.has_value()) return std::nullopt;
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::BodyPartPose const& part = poses.parts[i];
        if (part.kind != unbound::BodyPartKind::k_head) continue;
        return SuitMeshDraw{.mesh = *mesh,
                            .origin = part.frame_origin,
                            .right = part.frame_right,
                            .up = part.frame_up,
                            .forward = part.frame_forward,
                            .skin = opticsPattern(meshes.faction)};
    }
    return std::nullopt;
}

}  // namespace

std::optional<SuitMeshDraw> helmetOpticsDraw(unbound::PlayerState const& state,
                                             unbound::AgentPresentation const& presentation,
                                             unbound::WeaponAim const& aim, unbound::TickPoint now,
                                             unbound::BodyMotion const& motion,
                                             SuitMeshTable const& meshes) {
    if (!meshes.optics_mesh[static_cast<std::size_t>(state.spawn.suit_type)].has_value()) {
        return std::nullopt;
    }
    return helmetOpticsDrawOn(
        state, unbound::posedBodyPartPoses(state, aim, now, motion, presentation), meshes);
}

namespace {

/// \brief Whether two arm mesh keys match within `k_arm_mesh_match_mm`.
bool armMeshKeyNear(double a, double b) {
    return std::fabs(a - b) <= unbound::render3d::k_arm_mesh_match_mm;
}

/// \brief Appends the ball at `center` of `radius` to `out`: the first mesh of `table` matching
///   its radius, else a fallback ball.
void appendArmBall(ArmMeshDraws& out, ArmMeshIndices const& table,
                   unbound::Vec3<unbound::Length> const& center, unbound::Length radius) {
    double const radius_mm = radius.numerical_value_in(unbound::mm);
    for (auto const& [key, mesh] : table.balls) {
        if (!armMeshKeyNear(key, radius_mm)) continue;
        out.draws.push_back(SuitMeshDraw{.mesh = mesh,
                                         .origin = center,
                                         .right = {1.0, 0.0, 0.0},
                                         .up = {0.0, 0.0, 1.0},
                                         .forward = {0.0, 1.0, 0.0}});
        return;
    }
    out.fallback_balls.push_back(ArmFallbackBall{.center = center, .radius = radius});
}

/// \brief Appends `gripper`'s hub ball, then its parts, to `out`, each matched in `table` by
///   `armMeshDraws`'s rules, else a fallback.
void appendGripper(ArmMeshDraws& out, ArmMeshIndices const& table,
                   unbound::GripperPose const& gripper) {
    appendArmBall(out, table, gripper.hub_center, gripper.hub_radius);
    for (std::size_t i = 0; i < gripper.count; ++i) {
        unbound::WeaponBoxPose const& box = gripper.parts[i];
        unbound::render3d::Vec3 const half = toRenderVec3(box.half_extents);
        bool matched = false;
        for (auto const& [key, mesh] : table.blocks) {
            if (!armMeshKeyNear(key[0], half.x) || !armMeshKeyNear(key[1], half.y) ||
                !armMeshKeyNear(key[2], half.z)) {
                continue;
            }
            out.draws.push_back(SuitMeshDraw{.mesh = mesh,
                                             .origin = box.center,
                                             .right = box.right,
                                             .up = box.up,
                                             .forward = box.forward});
            matched = true;
            break;
        }
        if (!matched) out.fallback_boxes.push_back(box);
    }
}

/// \brief The world-mm point of `point`.
unbound::Vec3<double> pointInMm(unbound::Vec3<unbound::Length> const& point) {
    unbound::render3d::Vec3 const mm = toRenderVec3(point);
    return {mm.x, mm.y, mm.z};
}

RobotArmCurve robotArmCurveOf(RobotArmChain const& chain) {
    RobotArmCurve curve;
    curve.knots_mm.reserve(chain.segment_count + 1);
    for (std::size_t i = 0; i < chain.segment_count; ++i) {
        curve.knots_mm.push_back(pointInMm(chain.joints[i]));
    }
    curve.knots_mm.push_back(pointInMm(chain.gripper.hub_center));
    curve.root_radius_mm = chain.segment_radius.numerical_value_in(unbound::mm);
    curve.tip_radius_mm = k_tentacle_tip_share * curve.root_radius_mm;
    return curve;
}

ArmMeshDraws gripperMeshDrawsOf(RobotArmChain const& chain, ArmMeshIndices const& table) {
    ArmMeshDraws out;
    appendGripper(out, table, chain.gripper);
    return out;
}

ArmMeshDraws armMeshDrawsOf(RobotArmChain const& chain, ArmMeshIndices const& table) {
    ArmMeshDraws out;
    auto const& [joints, segment_count, segment_radius, gripper] = chain;
    unbound::Length const joint_radius = segment_radius * unbound::k_arm_elbow_joint_radius_scale;
    for (std::size_t i = 0; i < segment_count; ++i) {
        appendArmBall(out, table, joints[i], joint_radius);
    }
    for (std::size_t i = 0; i < segment_count; ++i) {
        unbound::Vec3<unbound::Length> const& start = joints[i];
        unbound::Vec3<unbound::Length> const& end =
            i + 1 == segment_count ? gripper.hub_center : joints[i + 1];
        unbound::render3d::Vec3 const delta = toRenderVec3(end) - toRenderVec3(start);
        double const length_mm = unbound::render3d::length(delta);
        if (length_mm <= 1e-6) continue;
        unbound::Vec3<double> const forward{delta.x / length_mm, delta.y / length_mm,
                                            delta.z / length_mm};
        unbound::Vec3<double> const ref = std::fabs(forward.z) >= 0.9
                                              ? unbound::Vec3<double>{1.0, 0.0, 0.0}
                                              : unbound::Vec3<double>{0.0, 0.0, 1.0};
        unbound::Vec3<double> const right = unbound::normalized(unbound::cross(forward, ref));
        unbound::Vec3<double> const up = unbound::cross(right, forward);
        bool matched = false;
        for (auto const& [key, mesh] : table.segments) {
            if (!armMeshKeyNear(key, length_mm)) continue;
            out.draws.push_back(SuitMeshDraw{
                .mesh = mesh, .origin = start, .right = right, .up = up, .forward = forward});
            matched = true;
            break;
        }
        if (!matched) {
            out.fallback_segments.push_back(
                ArmFallbackSegment{.start = start, .end = end, .radius = segment_radius});
        }
    }
    appendGripper(out, table, gripper);
    return out;
}

}  // namespace

std::optional<RobotArmCurve> robotArmCurve(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    RobotArm arm) {
    std::optional<RobotArmChain> const chain =
        robotArmChain(state, presentation, aim, now, flags, flag_presentation, motion, arm);
    if (!chain.has_value()) return std::nullopt;
    return robotArmCurveOf(*chain);
}

ArmMeshDraws gripperMeshDraws(unbound::PlayerState const& state,
                              unbound::AgentPresentation const& presentation,
                              unbound::WeaponAim const& aim, unbound::TickPoint now,
                              std::span<unbound::FlagState const> flags,
                              std::span<unbound::FlagPresentation const> flag_presentation,
                              unbound::BodyMotion const& motion, SuitMeshTable const& meshes,
                              RobotArm arm) {
    std::optional<RobotArmChain> const chain =
        robotArmChain(state, presentation, aim, now, flags, flag_presentation, motion, arm);
    if (!chain.has_value()) return {};
    return gripperMeshDrawsOf(*chain, meshes.arm[static_cast<std::size_t>(state.spawn.suit_type)]);
}

void addTelescopingTube(unbound::render3d::EntityRenderer& entity_renderer,
                        TelescopeTube const& tube, SDL_FColor body_color, SDL_FColor ring_color,
                        float ring_glow) {
    for (TelescopeSleeve const& sleeve : tube.sleeves) {
        if (unbound::magnitude(sleeve.end_mm - sleeve.start_mm) <= 1e-6) continue;
        entity_renderer.addOrientedFrustum(toRenderVec3(sleeve.start_mm),
                                           toRenderVec3(sleeve.end_mm), sleeve.start_radius_mm,
                                           sleeve.end_radius_mm, body_color);
    }
    for (TelescopeRing const& ring : tube.rings) {
        entity_renderer.addOrientedCylinder(toRenderVec3(ring.center_mm), toRenderDir(ring.axis),
                                            ring.radius_mm, ring.half_width_mm, ring_color,
                                            ring_glow);
    }
}

namespace {

/// \brief The radius of the largest sphere on `end`'s centre that stays inside the tube skin's
///   piece between `end` and its neighbour sample `next`, as `addStripedTube` documents.
double tubeEndCapRadius(TubeSample const& end, TubeSample const& next) {
    double const length_mm = unbound::magnitude(next.center_mm - end.center_mm);
    double const flare =
        length_mm > 1e-9 ? length_mm / std::hypot(length_mm, next.radius_mm - end.radius_mm) : 1.0;
    return end.radius_mm *
           std::cos(std::numbers::pi / static_cast<double>(unbound::render3d::k_tube_skin_sides)) *
           flare;
}

}  // namespace

void addStripedTube(unbound::render3d::EntityRenderer& entity_renderer,
                    std::span<TubeSample const> path, SDL_FColor body_color,
                    SDL_FColor stripe_color, float stripe_glow) {
    if (path.size() < 2) return;
    unbound::render3d::DetailLevel const level =
        unbound::render3d::tubeDetailLevel(entity_renderer.projectedSizePx(
            toRenderVec3(path[path.size() / 2].center_mm), path.front().radius_mm));
    std::vector<TubeSample> const thinned =
        thinnedTubePath(path, unbound::render3d::tubeDetailStride(level));
    std::vector<unbound::render3d::TubeRing> rings;
    rings.reserve(thinned.size());
    for (TubeSample const& sample : thinned) {
        rings.push_back({toRenderVec3(sample.center_mm),
                         toRenderDir(sample.across) * sample.radius_mm,
                         toRenderDir(sample.normal) * sample.radius_mm});
    }
    bool const striped = level != unbound::render3d::DetailLevel::k_far;
    entity_renderer.addSkinnedTube(
        rings, {body_color, body_color, body_color, striped ? stripe_color : body_color},
        striped ? stripe_glow : 0.0f);
    entity_renderer.addSphere(toRenderVec3(thinned.front().center_mm),
                              tubeEndCapRadius(thinned.front(), thinned[1]), body_color);
    entity_renderer.addSphere(toRenderVec3(thinned.back().center_mm),
                              tubeEndCapRadius(thinned.back(), thinned[thinned.size() - 2]),
                              body_color);
}

ArmMeshDraws armMeshDraws(unbound::PlayerState const& state,
                          unbound::AgentPresentation const& presentation,
                          unbound::WeaponAim const& aim, unbound::TickPoint now,
                          std::span<unbound::FlagState const> flags,
                          std::span<unbound::FlagPresentation const> flag_presentation,
                          unbound::BodyMotion const& motion, SuitMeshTable const& meshes,
                          RobotArm arm) {
    std::optional<RobotArmChain> const chain =
        robotArmChain(state, presentation, aim, now, flags, flag_presentation, motion, arm);
    if (!chain.has_value()) return {};
    return armMeshDrawsOf(*chain, meshes.arm[static_cast<std::size_t>(state.spawn.suit_type)]);
}

void addSuitBody(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                 unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                 SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                 SDL_FColor effect_color, unbound::BodyMotion const& motion, bool mesh_armor,
                 SuitPoseFrame const& poses) {
    if (model == SuitModel::k_capsule) {
        entity_renderer.addCapsule(suitMeshIndex(state.spawn.suit_type),
                                   toRenderVec3(state.live.body.position), armor_color);
        return;
    }
    SolvedBody const body = solvedBodyOn(state, poses.arms, aim, motion);
    unbound::SkeletonPose const& skeleton = body.skeleton;
    std::optional<SuitMeshDraw> const optics =
        model == SuitModel::k_mesh ? helmetOpticsDrawOn(state, body.parts, meshes) : std::nullopt;
    if (model == SuitModel::k_mesh) {
        addSuitMeshDraws(entity_renderer,
                         suitMeshDrawsOn(state, body.parts, body.hands, meshes,
                                         SuitMeshScope::k_whole, mesh_armor),
                         suitBodyPalette(armor_color, body_color, effect_color,
                                         factionStyle(meshes.faction).mesh.skin));
    } else {
        unbound::BodyPartPoses const& poses = body.parts;
        std::array<SDL_FColor, 4> const palette = mannequinPalette(armor_color, body_color);
        std::array<std::size_t, unbound::k_body_part_max> const& part_meshes =
            mannequinMeshesOf(meshes, state.spawn.suit_type);
        unbound::render3d::SeatCarry const carry =
            unbound::render3d::seatCarryFrames(state.spawn.suit_type, poses);
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (poses.parts[i].kind == unbound::BodyPartKind::k_backpack) continue;
            addMannequinPart(entity_renderer, part_meshes[i], poses.parts[i], palette,
                             poses.parts[i].kind == unbound::BodyPartKind::k_pelvis
                                 ? std::optional(carry)
                                 : std::nullopt);
        }
    }
    if (optics.has_value()) {
        SDL_FColor const eye = eyeOrbColor(body_color);
        entity_renderer.addRigidMesh(optics->mesh, toRenderVec3(optics->origin),
                                     toRenderDir(optics->right), toRenderDir(optics->up),
                                     toRenderDir(optics->forward), {eye, eye, eye, eye},
                                     glowForAlpha(k_glow_suit_optics, 1.0f), optics->skin);
    } else {
        addEyeOrbs(
            entity_renderer, state, skeleton, body_color,
            model == SuitModel::k_mesh ? unbound::EyeSeat::k_mesh : unbound::EyeSeat::k_drawn);
    }
    if (model == SuitModel::k_mesh &&
        factionStyle(meshes.faction).mesh.helmet == HelmetStyle::k_twin_domes) {
        if (coreBeardDrawn(entity_renderer.projectedSizePx(
                toRenderVec3(coreBeardRootMm(skeleton, state.spawn.suit_type)),
                coreBeardRootRadiusMm(state.spawn.suit_type)))) {
            for (std::vector<TubeSample> const& path :
                 coreBeardTubes(skeleton, state.spawn.suit_type)) {
                addStripedTube(entity_renderer, path, armor_color, eyeOrbColor(effect_color),
                               k_core_beard_stripe_glow);
            }
        }
    }
    addWristLaserBox(entity_renderer, state, body.arms.left, body_color);
}

void addFirstPersonArms(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation,
                        unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                        SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                        SDL_FColor effect_color, unbound::BodyMotion const& motion,
                        bool mesh_armor) {
    SolvedBody const body = solvedBody(state, presentation, aim, now, motion);
    if (model == SuitModel::k_mesh) {
        addSuitMeshDraws(entity_renderer,
                         suitMeshDrawsOn(state, body.parts, body.hands, meshes,
                                         SuitMeshScope::k_first_person_arms, mesh_armor),
                         suitBodyPalette(armor_color, body_color, effect_color,
                                         factionStyle(meshes.faction).mesh.skin));
    } else {
        unbound::BodyPartPoses const& poses = body.parts;
        std::array<SDL_FColor, 4> const palette = mannequinPalette(armor_color, body_color);
        std::array<std::size_t, unbound::k_body_part_max> const& part_meshes =
            mannequinMeshesOf(meshes, state.spawn.suit_type);
        for (std::size_t i = 0; i < poses.count; ++i) {
            unbound::BodyPartPose const& part = poses.parts[i];
            if (!isArmSidePart(part.kind)) continue;
            addMannequinPart(entity_renderer, part_meshes[i], part, palette);
        }
    }
    addWristLaserBox(entity_renderer, state, body.arms.left, body_color);
}

void addFirstPersonBody(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation,
                        unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                        SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                        SDL_FColor effect_color, unbound::BodyMotion const& motion,
                        bool mesh_armor) {
    SolvedBody const body = solvedBody(state, presentation, aim, now, motion);
    if (model == SuitModel::k_mesh) {
        addSuitMeshDraws(entity_renderer,
                         suitMeshDrawsOn(state, body.parts, body.hands, meshes,
                                         SuitMeshScope::k_first_person_body, mesh_armor),
                         suitBodyPalette(armor_color, body_color, effect_color,
                                         factionStyle(meshes.faction).mesh.skin));
    } else {
        unbound::BodyPartPoses const& poses = body.parts;
        std::array<SDL_FColor, 4> const palette = mannequinPalette(armor_color, body_color);
        std::array<std::size_t, unbound::k_body_part_max> const& part_meshes =
            mannequinMeshesOf(meshes, state.spawn.suit_type);
        unbound::render3d::SeatCarry const carry =
            unbound::render3d::seatCarryFrames(state.spawn.suit_type, poses);
        for (std::size_t i = 0; i < poses.count; ++i) {
            unbound::BodyPartPose const& part = poses.parts[i];
            if (part.kind == unbound::BodyPartKind::k_backpack || isHeadPart(part.kind)) continue;
            addMannequinPart(
                entity_renderer, part_meshes[i], part, palette,
                part.kind == unbound::BodyPartKind::k_pelvis ? std::optional(carry) : std::nullopt);
        }
    }
    addWristLaserBox(entity_renderer, state, body.arms.left, body_color);
}

void addDebris(unbound::render3d::EntityRenderer& entity_renderer,
               std::span<DebrisPiece const> pieces, std::int64_t pose_ns, SuitModel model,
               std::span<SuitMeshTable const, k_faction_count> tables,
               std::span<SuitMeshTable const, k_faction_count> female_tables) {
    std::vector<std::size_t> mesh_indices;
    mesh_indices.reserve(3);
    for (DebrisPiece const& piece : pieces) {
        float const alpha = debrisAlpha(pose_ns - piece.born_ns);
        if (alpha <= 0.0f) continue;
        if (piece.part_index >= unbound::k_body_part_max) continue;
        SuitMeshTable const& meshes =
            (piece.gender == Gender::k_female ? female_tables
                                              : tables)[factionIndex(piece.faction)];
        bool const mesh_model = model == SuitModel::k_mesh;
        if (!mesh_model && piece.part.kind == unbound::BodyPartKind::k_backpack) continue;
        auto const s = static_cast<std::size_t>(piece.suit_type);
        mesh_indices.clear();
        if (mesh_model) {
            mesh_indices.push_back(meshes.base_mesh[s][piece.part_index]);
            if (meshes.armor_mesh[s][piece.part_index].has_value()) {
                mesh_indices.push_back(*meshes.armor_mesh[s][piece.part_index]);
            }
            if (piece.part.kind == unbound::BodyPartKind::k_head &&
                meshes.optics_mesh[s].has_value()) {
                mesh_indices.push_back(*meshes.optics_mesh[s]);
            }
        } else {
            mesh_indices.push_back(mannequinMeshesOf(meshes, piece.suit_type)[piece.part_index]);
        }
        std::array<RenderColor, 4> const& stored = mesh_model ? piece.palette : piece.body_palette;
        std::array<SDL_FColor, 4> palette{};
        for (std::size_t tone = 0; tone < palette.size(); ++tone) {
            palette[tone] =
                SDL_FColor{stored[tone].r, stored[tone].g, stored[tone].b, stored[tone].a};
        }
        unbound::render3d::Vec3 const origin = toRenderVec3(piece.frame_origin);
        unbound::render3d::Vec3 const right = toRenderDir(piece.frame_right);
        unbound::render3d::Vec3 const up = toRenderDir(piece.frame_up);
        unbound::render3d::Vec3 const forward = toRenderDir(piece.frame_forward);
        float const glow = mesh_model ? suitMeshGlow() : 0.0f;
        unbound::render3d::SkinPattern const skin =
            mesh_model ? unbound::render3d::drawPatternOf(factionStyle(piece.faction).mesh.skin)
                       : unbound::render3d::SkinPattern::k_none;
        for (std::size_t const mesh_index : mesh_indices) {
            bool const eyes = mesh_model && piece.part.kind == unbound::BodyPartKind::k_head &&
                              mesh_index == meshes.optics_mesh[s];
            unbound::render3d::SkinPattern const mesh_skin =
                eyes && opticsPattern(piece.faction) != unbound::render3d::SkinPattern::k_none
                    ? opticsPattern(piece.faction)
                    : skin;
            if (alpha >= 1.0f) {
                entity_renderer.addRigidMesh(mesh_index, origin, right, up, forward, palette, glow,
                                             mesh_skin);
            } else {
                entity_renderer.addTranslucentRigidMesh(mesh_index, origin, right, up, forward,
                                                        palette, alpha, glow, mesh_skin);
            }
        }
        if (mesh_model && meshes.shell_mesh[s][piece.part_index].has_value()) {
            entity_renderer.addTranslucentRigidMesh(
                *meshes.shell_mesh[s][piece.part_index], origin, right, up, forward, palette,
                k_core_dome_alpha * alpha, glow * k_core_dome_glow_share,
                unbound::render3d::SkinPattern::k_milk_shell);
        }
    }
}

unbound::MarkerBeam wristAnchoredBeam(unbound::MarkerBeam beam, unbound::FrameScene const& scene,
                                      unbound::WeaponAim const& ego_aim,
                                      unbound::BodyMotionHold const& hold) {
    if (!beam.wrist_agent.has_value()) return beam;
    unbound::TickPoint const tick = unbound::tickFromNanos(scene.pose_ns);
    auto const place = [&](unbound::PlayerState const& state,
                           unbound::AgentPresentation const& presentation,
                           unbound::WeaponAim const& aim) {
        unbound::Vec3<unbound::Length> const p = unbound::wristLaserPoint(
            state, aim, tick, unbound::heldBodyMotion(hold, state.spawn.agent_id), presentation);
        beam.start_mm =
            unbound::Vec3d{p.x.numerical_value_in(unbound::mm), p.y.numerical_value_in(unbound::mm),
                           p.z.numerical_value_in(unbound::mm)};
    };
    if (scene.ego_has_body && scene.ego.spawn.agent_id == *beam.wrist_agent) {
        place(scene.ego, scene.ego_presentation, ego_aim);
        return beam;
    }
    for (unbound::RenderAgent const& agent : scene.agents) {
        if (agent.state.spawn.agent_id != *beam.wrist_agent) continue;
        place(agent.state, agent.presentation, unbound::weaponAimOf(agent.state, scene.aim_clamp));
        return beam;
    }
    return beam;
}

}  // namespace unbound::render
