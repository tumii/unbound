#include "src/unbound/render/entity_effects.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/jet_ground_effect.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_pose.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/body_pose.hpp"
#include "src/unbound/pose/grapple_pose.hpp"
#include "src/unbound/pose/thruster_firing.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

namespace unbound::render {

namespace {

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3<unbound::Length> const& v) {
    return {v.x.numerical_value_in(unbound::mm), v.y.numerical_value_in(unbound::mm),
            v.z.numerical_value_in(unbound::mm)};
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3<double> const& v) { return {v.x, v.y, v.z}; }

unbound::render3d::Vec3 toRenderDir(unbound::Vec3<double> const& v) { return {v.x, v.y, v.z}; }

unbound::Vec3<double> toTypedVec3(unbound::Vec3d const& v) { return {v.x, v.y, v.z}; }

SDL_FColor withAlpha(SDL_FColor c, float alpha) { return {c.r, c.g, c.b, alpha}; }

SDL_FColor scaledRgb(SDL_FColor c, double scale) {
    return {static_cast<float>(c.r * scale), static_cast<float>(c.g * scale),
            static_cast<float>(c.b * scale), c.a};
}

SDL_FColor lerpToWhite(SDL_FColor c, float t) {
    return {c.r + (1.0f - c.r) * t, c.g + (1.0f - c.g) * t, c.b + (1.0f - c.b) * t, c.a};
}

void addWeaponPart(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::WeaponPartPose const& part, SDL_FColor color) {
    if (part.shape == unbound::WeaponPartShape::k_box) {
        entity_renderer.addOrientedBox(toRenderVec3(part.pose.center),
                                       toRenderVec3(part.pose.half_extents),
                                       toRenderDir(part.pose.forward), toRenderDir(part.pose.right),
                                       toRenderDir(part.pose.up), color);
    } else {
        entity_renderer.addOrientedCylinder(
            toRenderVec3(part.pose.center), toRenderDir(part.pose.forward),
            part.pose.half_extents.x.numerical_value_in(unbound::mm),
            part.pose.half_extents.z.numerical_value_in(unbound::mm), color);
    }
}

/// \brief One arm segment cylinder from `start_joint` to `end_joint`, trimmed at each end by that
///   end's own joint sphere radius (`start_trim_mm`/`end_trim_mm`) so the drawn cylinder starts
///   and ends flush with the joint spheres rather than poking into them.
void addArmSegment(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::render3d::Vec3 const& start_joint,
                   unbound::render3d::Vec3 const& end_joint, double start_trim_mm,
                   double end_trim_mm, double segment_radius_mm, SDL_FColor color) {
    unbound::render3d::Vec3 const delta = end_joint - start_joint;
    double const full_length_mm = unbound::render3d::length(delta);
    unbound::render3d::Vec3 const dir =
        full_length_mm > 1e-6 ? delta * (1.0 / full_length_mm) : unbound::render3d::Vec3{0, 0, 1};
    double const trimmed_length_mm = std::max(0.0, full_length_mm - start_trim_mm - end_trim_mm);
    double const half_length_mm = trimmed_length_mm * 0.5;
    unbound::render3d::Vec3 const segment_start = start_joint + dir * start_trim_mm;
    unbound::render3d::Vec3 const mid = segment_start + dir * half_length_mm;
    entity_renderer.addOrientedCylinder(mid, dir, segment_radius_mm, half_length_mm, color);
}
/// \brief One posed body part in `color`, by shape (see `addSuitBody`).
void addBodyPart(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::BodyPartPose const& part, SDL_FColor color) {
    double const radius_mm = part.radius.numerical_value_in(unbound::mm);
    unbound::render3d::Vec3 const a = toRenderVec3(part.a);
    unbound::render3d::Vec3 const b = toRenderVec3(part.b);
    switch (part.shape) {
        case unbound::BodyPartShape::k_sphere:
            entity_renderer.addSphere(a, radius_mm, color);
            return;
        case unbound::BodyPartShape::k_box:
            entity_renderer.addOrientedBox(
                toRenderVec3(part.box.center), toRenderVec3(part.box.half_extents),
                toRenderDir(part.box.forward), toRenderDir(part.box.right),
                toRenderDir(part.box.up), color);
            return;
        case unbound::BodyPartShape::k_capsule:
            entity_renderer.addSphere(a, radius_mm, color);
            entity_renderer.addSphere(b, radius_mm, color);
            break;
        case unbound::BodyPartShape::k_cylinder:
            break;
    }
    unbound::render3d::Vec3 const delta = b - a;
    double const length_mm = unbound::render3d::length(delta);
    if (length_mm <= 1e-6) return;
    entity_renderer.addOrientedCylinder(a + delta * 0.5, delta * (1.0 / length_mm), radius_mm,
                                        length_mm * 0.5, color);
}

/// \brief A solid of the own suit a thruster flame must not pass through: a sphere (`a == b`), a
///   capsule `a`-`b` swept by `radius`, or an oriented box (`is_box`).
struct FlameObstacle {
    unbound::Vec3<double> a;
    unbound::Vec3<double> b;
    double radius = 0.0;
    bool is_box = false;
    unbound::WeaponBoxPose box{};
};

/// \brief `v` in mm as plain doubles.
unbound::Vec3<double> toMmVec3(unbound::Vec3<unbound::Length> const& v) {
    return {v.x.numerical_value_in(unbound::mm), v.y.numerical_value_in(unbound::mm),
            v.z.numerical_value_in(unbound::mm)};
}

/// \brief Whether `p` (mm) lies inside `obstacle`. A cylinder part is treated as a capsule.
bool insideFlameObstacle(FlameObstacle const& obstacle, unbound::Vec3<double> const& p) {
    if (obstacle.is_box) {
        unbound::Vec3<double> const rel = p - toMmVec3(obstacle.box.center);
        unbound::Vec3<double> const half = toMmVec3(obstacle.box.half_extents);
        return std::abs(unbound::dot(rel, obstacle.box.right)) <= half.x &&
               std::abs(unbound::dot(rel, obstacle.box.up)) <= half.y &&
               std::abs(unbound::dot(rel, obstacle.box.forward)) <= half.z;
    }
    unbound::Vec3<double> const ab = obstacle.b - obstacle.a;
    double const ab_len_sq = unbound::dot(ab, ab);
    double const s =
        ab_len_sq > 1e-9 ? std::clamp(unbound::dot(p - obstacle.a, ab) / ab_len_sq, 0.0, 1.0) : 0.0;
    unbound::Vec3<double> const d = p - (obstacle.a + ab * s);
    return unbound::dot(d, d) <= obstacle.radius * obstacle.radius;
}

/// \brief The own-suit solids thruster flames stop at: every `bodyPartPoses(state, aim_dir)` part
///   and the utility arm's three segments (`armPose(state, aim_dir, now)`, radius
///   `segment_radius`).
std::vector<FlameObstacle> flameObstacles(unbound::PlayerState const& state,
                                          unbound::Vec3<double> const& aim_dir,
                                          unbound::TickPoint now) {
    std::vector<FlameObstacle> obstacles;
    unbound::BodyPartPoses const poses = unbound::bodyPartPoses(state, aim_dir);
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::BodyPartPose const& part = poses.parts[i];
        FlameObstacle obstacle;
        obstacle.a = toMmVec3(part.a);
        obstacle.b = part.shape == unbound::BodyPartShape::k_sphere ? obstacle.a : toMmVec3(part.b);
        obstacle.radius = part.radius.numerical_value_in(unbound::mm);
        obstacle.is_box = part.shape == unbound::BodyPartShape::k_box;
        obstacle.box = part.box;
        obstacles.push_back(obstacle);
    }
    unbound::ArmPose const arm = unbound::armPose(state, aim_dir, now);
    double const arm_radius_mm = arm.segment_radius.numerical_value_in(unbound::mm);
    std::array<unbound::Vec3<unbound::Length>, 4> const joints = {arm.root, arm.joint_1,
                                                                  arm.joint_2, arm.hand};
    for (std::size_t i = 0; i + 1 < joints.size(); ++i) {
        FlameObstacle obstacle;
        obstacle.a = toMmVec3(joints[i]);
        obstacle.b = toMmVec3(joints[i + 1]);
        obstacle.radius = arm_radius_mm;
        obstacles.push_back(obstacle);
    }
    return obstacles;
}

/// \brief How far from `outlet` along `e` a flame may reach before it enters one of `obstacles`.
/// \detail Samples every `k_thruster_flame_clip_step_mm` from `start_mm` up to `max_mm`; obstacles
///   that already contain the sample at `start_mm` (the part the thruster is mounted in) are
///   ignored. Returns the first sample distance inside another obstacle, or `max_mm`.
double flameReach(std::vector<FlameObstacle> const& obstacles, unbound::Vec3<double> const& outlet,
                  unbound::Vec3<double> const& e, double start_mm, double max_mm) {
    unbound::Vec3<double> const start = outlet + e * start_mm;
    std::vector<bool> ignored(obstacles.size());
    for (std::size_t i = 0; i < obstacles.size(); ++i) {
        ignored[i] = insideFlameObstacle(obstacles[i], start);
    }
    for (double d = start_mm; d < max_mm; d += k_thruster_flame_clip_step_mm) {
        unbound::Vec3<double> const p = outlet + e * d;
        for (std::size_t i = 0; i < obstacles.size(); ++i) {
            if (!ignored[i] && insideFlameObstacle(obstacles[i], p)) return d;
        }
    }
    return max_mm;
}

}  // namespace

void addSkiingGlow(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    if (!state.body.skiing) return;
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    unbound::render3d::Vec3 center = toRenderVec3(state.body.position);
    center.z += static_cast<double>(dims.radius_mm);  // feet anchor -> bottom cap center
    entity_renderer.addSphere(
        center, static_cast<double>(dims.radius_mm) * k_skiing_glow_inflate_scale, effect_color);
}

void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                  unbound::TickPoint now, double view_yaw_rad, SDL_FColor body_color,
                  SDL_FColor effect_color) {
    double const cos_yaw = std::cos(view_yaw_rad);
    double const sin_yaw = std::sin(view_yaw_rad);
    unbound::Vec3<double> const forward{cos_yaw, sin_yaw, 0.0};
    unbound::Vec3<double> const right{sin_yaw, -cos_yaw, 0.0};

    unbound::Vec3<double> const thrust = toTypedVec3(debug.thrust_accel);
    bool const has_thrust = unbound::dot(thrust, thrust) >
                            k_thruster_min_thrust_mm_per_s2 * k_thruster_min_thrust_mm_per_s2;
    unbound::Vec3<double> const t =
        has_thrust ? unbound::normalized(thrust) : unbound::Vec3<double>{0.0, 0.0, 1.0};
    unbound::Vec3<double> const e = t * -1.0;

    unbound::detail::HeadingBasis const heading = unbound::detail::headingBasis(forward);

    SDL_FColor const darkened_body_color = scaledRgb(body_color, k_thruster_body_darken_scale);
    std::vector<FlameObstacle> const obstacles =
        state.body.jetting ? flameObstacles(state, forward, now) : std::vector<FlameObstacle>{};

    for (unbound::ThrusterGeometry const& spec : unbound::suitThrusters(state.suit_type)) {
        unbound::render3d::Vec3 const center_render =
            toRenderVec3(unbound::detail::bodyPoint(state, heading, spec.center));
        unbound::Vec3<double> const thruster_center{center_render.x, center_render.y,
                                                    center_render.z};
        double const thruster_radius_mm =
            static_cast<double>(spec.radius.numerical_value_in(unbound::mm));

        entity_renderer.addSphere(toRenderVec3(thruster_center), thruster_radius_mm,
                                  darkened_body_color);

        unbound::Vec3<double> const outlet_center =
            thruster_center + e * (k_thruster_outlet_offset_scale * thruster_radius_mm);
        double const outlet_radius_mm = k_thruster_outlet_radius_scale * thruster_radius_mm;
        bool const fires = thrusterFires(spec.side, t, right);
        bool const firing = state.body.jetting && fires;

        if (firing) {
            entity_renderer.addSphere(toRenderVec3(outlet_center), outlet_radius_mm,
                                      lerpToWhite(effect_color, k_thruster_outlet_firing_whiten));
        } else {
            entity_renderer.addTranslucentSphere(
                toRenderVec3(outlet_center), outlet_radius_mm,
                withAlpha(effect_color, k_thruster_outlet_idle_alpha));
        }

        if (!firing) continue;

        bool const dash_active = unbound::dashFlashActive(state, now);
        double const flame_base_radius_mm = k_thruster_flame_base_radius_mm *
                                            (dash_active ? k_thruster_dash_base_radius_scale : 1.0);
        SDL_FColor const flame_color =
            dash_active ? withAlpha(lerpToWhite(effect_color, k_thruster_dash_whiten),
                                    k_thruster_dash_flame_alpha)
                        : withAlpha(effect_color, k_thruster_flame_alpha);

        double const flame_base_offset_mm = k_thruster_flame_base_offset_scale * thruster_radius_mm;
        double const flame_length_mm = flameReach(obstacles, outlet_center, e, flame_base_offset_mm,
                                                  k_thruster_flame_length_mm);
        bool const draws_flame =
            flame_length_mm - flame_base_offset_mm >= k_thruster_flame_min_visible_mm;
        unbound::Vec3<double> const flame_apex = outlet_center + e * flame_length_mm;
        unbound::Vec3<double> const flame_base_axis_point =
            outlet_center + e * flame_base_offset_mm;

        unbound::Vec3<double> ring_u{};
        unbound::Vec3<double> ring_v{};
        if (spec.flames > 1) {
            unbound::Vec3<double> u_raw = right - e * unbound::dot(right, e);
            if (unbound::dot(u_raw, u_raw) < 1e-9) u_raw = forward - e * unbound::dot(forward, e);
            ring_u = unbound::normalized(u_raw);
            ring_v = unbound::cross(e, ring_u);
        }

        for (int i = 0; draws_flame && i < spec.flames; ++i) {
            unbound::Vec3<double> base_center = flame_base_axis_point;
            if (spec.flames > 1) {
                double const theta =
                    static_cast<double>(i) * (2.0 * std::numbers::pi) / spec.flames;
                base_center =
                    base_center + (ring_u * std::cos(theta) + ring_v * std::sin(theta)) *
                                      (k_thruster_flame_ring_radius_scale * thruster_radius_mm);
            }
            entity_renderer.addTranslucentOrientedCone(toRenderVec3(flame_apex),
                                                       toRenderVec3(base_center),
                                                       flame_base_radius_mm, flame_color);
        }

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
}

void addMeleeSwing(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    std::optional<double> const progress = unbound::meleeSwingProgress(state);
    if (!progress.has_value()) return;

    unbound::weapon::WeaponType const melee_weapon =
        state.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)];
    SDL_FColor const trail_color = melee_weapon == unbound::weapon::WeaponType::k_shock_lance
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

void addWeaponBoxes(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                    unbound::TickPoint now,
                    SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType)) {
    std::array<std::optional<unbound::WeaponBoxPose>, unbound::k_inventory_slot_count> const poses =
        unbound::weaponBoxPoses(state, aim_dir, now);
    for (std::size_t i = 0; i < unbound::k_inventory_slot_count; ++i) {
        if (!poses[i].has_value()) continue;
        unbound::weapon::WeaponType const weapon = state.loadout.weapons[i];
        auto const slot = static_cast<unbound::InventorySlot>(i);
        double const spin_rad =
            unbound::chaingunSpinAngle(state, slot, now) + unbound::crossbowSpinAngle(state, slot);
        unbound::WeaponPartPoses const parts =
            unbound::weaponPartPoses(*poses[i], weapon, spin_rad);
        SDL_FColor const color = color_for_weapon(weapon);
        for (std::size_t j = 0; j < parts.count; ++j) {
            addWeaponPart(entity_renderer, parts.parts[j], color);
        }
    }
}

void addArm(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
            unbound::Vec3<double> const& aim_dir, unbound::TickPoint now, SDL_FColor body_color,
            SDL_FColor effect_color) {
    unbound::ArmPose const pose = unbound::armPose(state, aim_dir, now);
    double const segment_radius_mm = pose.segment_radius.numerical_value_in(unbound::mm);
    double const hand_radius_mm = segment_radius_mm * k_arm_hand_radius_scale;
    double const root_joint_radius_mm =
        (pose.segment_radius * unbound::k_arm_root_joint_radius_scale)
            .numerical_value_in(unbound::mm);
    double const joint_radius_mm = (pose.segment_radius * unbound::k_arm_elbow_joint_radius_scale)
                                       .numerical_value_in(unbound::mm);
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    bool const hand_holds_something = state.arm.item == unbound::ArmItem::k_weapon ||
                                      state.arm.item == unbound::ArmItem::k_grapple ||
                                      state.arm.item == unbound::ArmItem::k_flag;
    SDL_FColor const hand_color = hand_holds_something ? body_color : darkened;

    unbound::render3d::Vec3 const root = toRenderVec3(pose.root);
    unbound::render3d::Vec3 const joint_1 = toRenderVec3(pose.joint_1);
    unbound::render3d::Vec3 const joint_2 = toRenderVec3(pose.joint_2);
    unbound::render3d::Vec3 const hand = toRenderVec3(pose.hand);

    entity_renderer.addSphere(root, root_joint_radius_mm, darkened);
    entity_renderer.addSphere(joint_1, joint_radius_mm, darkened);
    entity_renderer.addSphere(joint_2, joint_radius_mm, darkened);

    addArmSegment(entity_renderer, root, joint_1, root_joint_radius_mm, joint_radius_mm,
                  segment_radius_mm, darkened);
    addArmSegment(entity_renderer, joint_1, joint_2, joint_radius_mm, joint_radius_mm,
                  segment_radius_mm, darkened);
    addArmSegment(entity_renderer, joint_2, hand, joint_radius_mm, 0.0, segment_radius_mm,
                  darkened);

    entity_renderer.addSphere(hand, hand_radius_mm, hand_color);
}

void addArmWeaponBox(unbound::render3d::EntityRenderer& entity_renderer,
                     unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                     unbound::TickPoint now,
                     SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType)) {
    if (state.arm.item == unbound::ArmItem::k_grapple) {
        unbound::WeaponBoxPose const pose = unbound::armWeaponBoxPose(state, aim_dir, now);
        addWeaponPart(entity_renderer,
                      unbound::WeaponPartPose{unbound::WeaponPartShape::k_box, pose},
                      k_grapple_line_color);
        return;
    }
    if (state.arm.item != unbound::ArmItem::k_weapon) return;
    unbound::weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_arm)];
    if (weapon == unbound::weapon::WeaponType::k_none) return;
    unbound::WeaponBoxPose const pose = unbound::armWeaponBoxPose(state, aim_dir, now);
    unbound::WeaponPartPoses const parts = unbound::weaponPartPoses(pose, weapon, 0.0);
    SDL_FColor const color = color_for_weapon(weapon);
    for (std::size_t i = 0; i < parts.count; ++i) {
        addWeaponPart(entity_renderer, parts.parts[i], color);
    }
}

void addGrappleLine(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian) {
    unbound::Vec3<unbound::Length> const muzzle = unbound::grappleMuzzlePoint(state, aim_dir);
    unbound::Vec3<double> const hand_mm{muzzle.x.numerical_value_in(unbound::mm),
                                        muzzle.y.numerical_value_in(unbound::mm),
                                        muzzle.z.numerical_value_in(unbound::mm)};
    unbound::GrappleRope const rope = unbound::grappleRopeGeometry(state, hand_mm);
    if (rope.points_mm.size() < 2) return;

    SDL_FColor color = k_grapple_line_color;
    color.a = static_cast<float>(color.a * rope.alpha);

    // Same per-segment treatment the old single hand->anchor line used (art critic finding,
    // PLAN-grapple-physics review round 1), now applied to each leg of the polyline in turn: a
    // first-person view's eye sits right next to the rope's own near end, so drawing a segment
    // from there shows the cylinder end-on -- an opaque wedge filling much of the frame regardless
    // of radius.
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
        unbound::render3d::Vec3 near_to_camera = {camera_pos_mm.x - near_point.x,
                                                  camera_pos_mm.y - near_point.y,
                                                  camera_pos_mm.z - near_point.z};
        double near_camera_distance_mm = unbound::render3d::length(near_to_camera);
        if (near_camera_distance_mm < k_grapple_line_min_camera_distance_mm) {
            double const push_mm =
                std::min(k_grapple_line_min_camera_distance_mm, full_length * 0.5);
            near_point = {near_point.x + dir.x * push_mm, near_point.y + dir.y * push_mm,
                          near_point.z + dir.z * push_mm};
            near_to_camera = {camera_pos_mm.x - near_point.x, camera_pos_mm.y - near_point.y,
                              camera_pos_mm.z - near_point.z};
            near_camera_distance_mm = unbound::render3d::length(near_to_camera);
        }

        unbound::render3d::Vec3 const delta = {
            far_point.x - near_point.x, far_point.y - near_point.y, far_point.z - near_point.z};
        double const length = unbound::render3d::length(delta);
        if (length < 1e-6) continue;
        unbound::render3d::Vec3 const midpoint = {(near_point.x + far_point.x) * 0.5,
                                                  (near_point.y + far_point.y) * 0.5,
                                                  (near_point.z + far_point.z) * 0.5};

        // Screen-space width bound: size the radius from the near end's own distance to the
        // camera (the segment's worst -- closest -- point, so this bounds the apparent width
        // everywhere along it), so the cord subtends a near-constant k_grapple_line_target_px
        // full width on screen regardless of range. Small-angle approximation (radius = distance
        // * half_angle_rad), safe at the sub-degree angles a 2-3px target implies at any sane
        // viewport height.
        double const half_angle_rad = (k_grapple_line_target_px * 0.5) / viewport_px_per_radian;
        double const radius_mm =
            std::max(k_grapple_line_min_radius_mm,
                     std::max(near_camera_distance_mm, k_grapple_line_min_camera_distance_mm) *
                         half_angle_rad);

        // A k_flying_off leg fades (rope.alpha < 1): addOrientedCylinder is the OPAQUE pass
        // (entity_renderer.hpp's own doc), so its alpha is never blended -- route a genuinely
        // translucent leg through addOrientedCylinder's translucent twin instead (same
        // placement/validity rules, alpha-blended and depth-sorted with the other translucent
        // draws), same convention as addThrusters' idle-outlet/addSkiingGlow shells. The attached
        // (alpha == 1, opaque colour) and k_retracting (alpha == 1 too) legs keep calling
        // addOrientedCylinder exactly as before -- byte-identical.
        if (color.a < 1.0f) {
            entity_renderer.addTranslucentOrientedCylinder(midpoint, dir, radius_mm, length * 0.5,
                                                           color);
        } else {
            entity_renderer.addOrientedCylinder(midpoint, dir, radius_mm, length * 0.5, color);
        }
    }
}

void addSuitBody(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                 SuitModel model, SDL_FColor body_color, SDL_FColor effect_color) {
    if (model == SuitModel::k_capsule) {
        entity_renderer.addCapsule(suitMeshIndex(state.suit_type),
                                   toRenderVec3(state.body.position), body_color);
        return;
    }
    unbound::BodyPartPoses const poses = unbound::bodyPartPoses(state, aim_dir);
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::BodyPartPose const& part = poses.parts[i];
        addBodyPart(entity_renderer, part, bodyPartTone(part.kind, body_color, effect_color));
    }
}

}  // namespace unbound::render
