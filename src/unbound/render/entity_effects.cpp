#include "src/unbound/render/entity_effects.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/grapple_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/physics/jet_ground_effect.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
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

/// \brief Rotates the unit vector `v` about the unit `axis` by `angle_rad` (Rodrigues' rotation
///   formula).
/// \pre `v`/`axis` are unit length; `axis` is not required to be perpendicular to `v`.
unbound::Vec3<double> rotateAboutUnitAxis(unbound::Vec3<double> const& v,
                                          unbound::Vec3<double> const& axis, double angle_rad) {
    double const cos_a = std::cos(angle_rad);
    double const sin_a = std::sin(angle_rad);
    return v * cos_a + cross(axis, v) * sin_a + axis * (dot(axis, v) * (1.0 - cos_a));
}

/// \brief The wrist laser box `wristLaserBox(state, aim, now, motion)` as one oriented box in
///   `color`.
/// \pre as `humanArmPoses` (`aim.frame` unit).
void addWristLaserBox(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now, SDL_FColor color, unbound::BodyMotion const& motion) {
    unbound::WeaponBoxPose const box = unbound::wristLaserBox(state, aim, now, motion);
    entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                   toRenderDir(box.forward), toRenderDir(box.right),
                                   toRenderDir(box.up), color);
}

/// \brief Both hands of `humanHandPoses(state, aim, now, motion)`, the left hand's seven boxes then
///   the right hand's, each one `addOrientedBox` in `color`.
/// \pre as `humanArmPoses` (`aim.frame` unit).
void addHands(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
              unbound::WeaponAim const& aim, unbound::TickPoint now, SDL_FColor color,
              unbound::BodyMotion const& motion) {
    unbound::HumanHandPoses const hands = unbound::humanHandPoses(state, aim, now, motion);
    for (std::reference_wrapper<unbound::HandPose const> const hand :
         {std::cref(hands.left), std::cref(hands.right)}) {
        for (unbound::WeaponBoxPose const& box : hand.get().parts) {
            entity_renderer.addOrientedBox(toRenderVec3(box.center), toRenderVec3(box.half_extents),
                                           toRenderDir(box.forward), toRenderDir(box.right),
                                           toRenderDir(box.up), color);
        }
    }
}

/// \brief Draws one posed weapon part in `color`: `k_box` via `addOrientedBox`, `k_cylinder` via
///   `addOrientedCylinder` (radius `half_extents.x`, half length `half_extents.z`), `k_frustum` via
///   `addOrientedFrustum` from the rear end (radius `half_extents.y`) to the front end (radius
///   `half_extents.x`), the ends `half_extents.z` either side of the centre along `forward`.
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
        case unbound::WeaponPartShape::k_frustum: {
            unbound::render3d::Vec3 const center = toRenderVec3(part.pose.center);
            unbound::render3d::Vec3 const forward = toRenderDir(part.pose.forward);
            double const half_length_mm = part.pose.half_extents.z.numerical_value_in(unbound::mm);
            entity_renderer.addOrientedFrustum(
                center - (forward * half_length_mm), center + (forward * half_length_mm),
                part.pose.half_extents.y.numerical_value_in(unbound::mm),
                part.pose.half_extents.x.numerical_value_in(unbound::mm), color);
            return;
        }
    }
}

/// \brief A posed gripper: the hub sphere and each digit box via `addOrientedBox`, all in `color`.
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

/// \brief A box part with `taper_bottom_half_right > 0`: a central box of that half width plus one
///   wedge per side filling the slant from the bottom face's half width to the top face's.
void addTaperedBox(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::BodyPartPose const& part, SDL_FColor color) {
    unbound::render3d::Vec3 const center = toRenderVec3(part.box.center);
    unbound::render3d::Vec3 const half_extents = toRenderVec3(part.box.half_extents);
    unbound::render3d::Vec3 const forward = toRenderDir(part.box.forward);
    unbound::render3d::Vec3 const right = toRenderDir(part.box.right);
    unbound::render3d::Vec3 const up = toRenderDir(part.box.up);
    double const taper_mm = part.taper_bottom_half_right.numerical_value_in(unbound::mm);
    entity_renderer.addOrientedBox(center, {taper_mm, half_extents.y, half_extents.z}, forward,
                                   right, up, color);
    double const wedge_half_width_mm = (half_extents.x - taper_mm) * 0.5;
    unbound::render3d::Vec3 const wedge_half_extents{wedge_half_width_mm, half_extents.y,
                                                     half_extents.z};
    double const wedge_offset_mm = taper_mm + wedge_half_width_mm;
    entity_renderer.addOrientedWedge(center + right * wedge_offset_mm, wedge_half_extents, forward,
                                     right, up, color);
    entity_renderer.addOrientedWedge(center - right * wedge_offset_mm, wedge_half_extents, forward,
                                     right * -1.0, up, color);
}

/// \brief A pod's glowing outlet disc in world space (mm): its centre, its unit facing axis and
///   its radius.
struct NozzleDisc {
    unbound::Vec3<double> center;
    unbound::Vec3<double> axis;
    double radius_mm;
};

/// \brief The outlet disc's half thickness as a share of its radius (the disc is a tenth of its
///   radius thick).
constexpr double k_nozzle_disc_half_thickness_share = 0.05;

/// \brief Any unit vector orthogonal to the unit `axis`.
unbound::Vec3<double> orthogonalTo(unbound::Vec3<double> const& axis) {
    unbound::Vec3<double> const reference = std::fabs(axis.z) < 0.9
                                                ? unbound::Vec3<double>{0.0, 0.0, 1.0}
                                                : unbound::Vec3<double>{1.0, 0.0, 0.0};
    return unbound::normalized(unbound::cross(reference, axis));
}

/// \brief `disc` as a short cylinder in `effect_color`: opaque, whitened and glowing like the
///   firing outlet sphere while `firing`, translucent like the idle one otherwise.
void addNozzleDisc(unbound::render3d::EntityRenderer& entity_renderer, NozzleDisc const& disc,
                   SDL_FColor effect_color, bool firing) {
    double const half_thickness_mm = disc.radius_mm * k_nozzle_disc_half_thickness_share;
    if (firing) {
        entity_renderer.addOrientedCylinder(
            toRenderVec3(disc.center), toRenderVec3(disc.axis), disc.radius_mm, half_thickness_mm,
            lerpToWhite(effect_color, k_thruster_outlet_firing_whiten),
            glowForAlpha(k_glow_thruster_outlet_firing, 1.0f));
        return;
    }
    entity_renderer.addTranslucentOrientedCylinder(
        toRenderVec3(disc.center), toRenderVec3(disc.axis), disc.radius_mm, half_thickness_mm,
        withAlpha(effect_color, k_thruster_outlet_idle_alpha),
        glowForAlpha(k_glow_thruster_outlet_idle, k_thruster_outlet_idle_alpha));
}

/// \brief The emissive peak of a generated suit mesh draw: `k_glow_suit_seam` at full alpha.
float suitMeshGlow() { return glowForAlpha(k_glow_suit_seam, 1.0f); }

/// \brief The emissive peak of a generated suit mesh part of `kind`: `k_glow_suit_optics` at full
///   alpha for the visor (the optics), `suitMeshGlow()` for every other part.
float suitPartGlow(unbound::BodyPartKind kind) {
    return kind == unbound::BodyPartKind::k_visor ? glowForAlpha(k_glow_suit_optics, 1.0f)
                                                  : suitMeshGlow();
}

/// \brief Extra mesh `mesh_index` on the posed bone frame of `part` (see `addSuitBody`'s
///   `k_mesh`), glowing at `suitPartGlow(part.kind)`.
void addBodyPartMesh(unbound::render3d::EntityRenderer& entity_renderer, std::size_t mesh_index,
                     unbound::BodyPartPose const& part, std::array<SDL_FColor, 4> const& palette) {
    entity_renderer.addRigidMesh(mesh_index, toRenderVec3(part.frame_origin),
                                 toRenderDir(part.frame_right), toRenderDir(part.frame_up),
                                 toRenderDir(part.frame_forward), palette, suitPartGlow(part.kind));
}

/// \brief The mesh indices of `suit_type`'s parts in `meshes`.
std::array<std::size_t, unbound::k_body_part_max> const& partMeshesOf(
    SuitMeshTable const& meshes, unbound::suit::SuitType suit_type) {
    return meshes.part_mesh[static_cast<std::size_t>(suit_type)];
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
        case unbound::BodyPartShape::k_ellipsoid:
        case unbound::BodyPartShape::k_box:
            if (part.taper_bottom_half_right > unbound::MilliMeterF64{}) {
                addTaperedBox(entity_renderer, part, color);
                return;
            }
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
                              unbound::PlayerDebugInfo const& debug,
                              unbound::Vec3<double> const& board_up) {
    if (state.body.jetting) {
        unbound::Vec3<double> const thrust = toTypedVec3(debug.thrust_accel);
        bool const has_thrust = unbound::dot(thrust, thrust) >
                                k_thruster_min_thrust_mm_per_s2 * k_thruster_min_thrust_mm_per_s2;
        return ThrusterDemand{.exhaust = has_thrust ? unbound::normalized(thrust) * -1.0
                                                    : unbound::Vec3<double>{0.0, 0.0, -1.0},
                              .lit = true};
    }
    if (state.body.ski_lock_assisting) {
        return ThrusterDemand{.exhaust = unbound::Vec3<double>{board_up.x, board_up.y, -board_up.z},
                              .lit = true,
                              .exact_only = true};
    }
    return ThrusterDemand{.exhaust = unbound::Vec3<double>{0.0, 0.0, -1.0}, .lit = false};
}

ThrusterPodPoses thrusterPodPoses(unbound::PlayerState const& state,
                                  unbound::PlayerDebugInfo const& debug,
                                  unbound::WeaponAim const& aim, unbound::BodyMotion const& motion,
                                  unbound::ThrusterClearance const& clearance) {
    ThrusterPodPoses poses{.torso = unbound::torsoSkeletonPose(state, aim.frame, motion)};
    ThrusterDemand const demand = thrusterDemand(
        state, debug, poses.torso.bones[unbound::toUnderlying(unbound::Bone::k_right_foot)].up);
    std::span<unbound::ThrusterGeometry const> const thrusters =
        unbound::suitThrusters(state.suit_type);
    poses.count = thrusters.size();
    for (std::size_t index = 0; index < thrusters.size(); ++index) {
        unbound::ThrusterGeometry const& spec = thrusters[index];
        unbound::Bone const bone = unbound::thrusterBone(spec);
        unbound::render3d::Vec3 const center_render =
            toRenderVec3(unbound::restPointOn(state.suit_type, poses.torso, bone, spec.center));
        unbound::BoneFrame const& frame = poses.torso.bones[unbound::toUnderlying(bone)];
        unbound::Vec3<double> const wanted = unbound::normalized(unbound::Vec3<double>{
            unbound::dot(frame.right, demand.exhaust), unbound::dot(frame.forward, demand.exhaust),
            unbound::dot(frame.up, demand.exhaust)});
        unbound::ThrusterAim const pod_aim =
            unbound::thrusterAim(clearance, state.suit_type, index, wanted);
        bool const exact_allowed =
            !demand.exact_only ||
            clearance.clear[index].test(unbound::thrusterClearanceCell(wanted));
        bool const firing = demand.lit && pod_aim.fires && exact_allowed;
        poses.pods[index] = {
            .center_mm = {center_render.x, center_render.y, center_render.z},
            .axis = unbound::boneDirection(
                frame, firing ? pod_aim.exhaust : unbound::thrusterIdleAxis(spec.role, spec.side)),
            .firing = firing,
        };
    }
    return poses;
}

void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                  unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor body_color,
                  SDL_FColor armor_color, SDL_FColor effect_color,
                  unbound::BodyMotion const& motion, SuitModel model, SuitMeshTable const& meshes) {
    auto const suit_index = static_cast<std::size_t>(state.suit_type);
    ThrusterPodPoses const poses =
        thrusterPodPoses(state, debug, aim, motion, meshes.clearance[suit_index]);

    SDL_FColor const darkened_body_color = scaledRgb(body_color, k_thruster_body_darken_scale);
    bool const mesh_model = model == SuitModel::k_mesh;
    std::array<SDL_FColor, 4> const palette =
        suitMeshPalette(armor_color, body_color, effect_color);

    if (mesh_model) {
        std::array<unbound::Bone, 3> const housing_bones{
            unbound::Bone::k_chest, unbound::Bone::k_left_shin, unbound::Bone::k_right_shin};
        for (std::size_t j = 0; j < housing_bones.size(); ++j) {
            unbound::BoneFrame const& frame =
                poses.torso.bones[unbound::toUnderlying(housing_bones[j])];
            entity_renderer.addRigidMesh(meshes.housing_mesh[suit_index][j],
                                         toRenderVec3(frame.origin), toRenderDir(frame.right),
                                         toRenderDir(frame.up), toRenderDir(frame.forward), palette,
                                         suitMeshGlow());
        }
    }

    std::span<unbound::ThrusterGeometry const> const thrusters =
        unbound::suitThrusters(state.suit_type);
    for (std::size_t index = 0; index < poses.count; ++index) {
        unbound::ThrusterGeometry const& spec = thrusters[index];
        ThrusterPodPose const& pod = poses.pods[index];
        unbound::Vec3<double> const thruster_center = pod.center_mm;
        double const thruster_radius_mm =
            static_cast<double>(spec.radius.numerical_value_in(unbound::mm));
        bool const firing = pod.firing;
        unbound::Vec3<double> const e = pod.axis;

        unbound::Vec3<double> outlet_center =
            thruster_center + e * (k_thruster_outlet_offset_scale * thruster_radius_mm);
        if (mesh_model) {
            auto const radius = static_cast<float>(thruster_radius_mm);
            unbound::Vec3<double> const pod_right = orthogonalTo(e);
            unbound::Vec3<double> const pod_up = unbound::cross(e, pod_right);
            entity_renderer.addRigidMesh(meshes.pod_mesh[suit_index], toRenderVec3(thruster_center),
                                         toRenderDir(pod_right), toRenderDir(pod_up),
                                         toRenderDir(e), palette, suitMeshGlow());
            unbound::render3d::NozzleOutlet const outlet =
                unbound::render3d::thrusterPodOutlet(radius);
            NozzleDisc const disc{
                .center = thruster_center + e * static_cast<double>(outlet.center[2]),
                .axis = e,
                .radius_mm = static_cast<double>(outlet.radius),
            };
            outlet_center = disc.center;
            addNozzleDisc(entity_renderer, disc, effect_color, firing);
        } else {
            entity_renderer.addSphere(toRenderVec3(thruster_center), thruster_radius_mm,
                                      darkened_body_color);
            double const outlet_radius_mm = k_thruster_outlet_radius_scale * thruster_radius_mm;
            if (firing) {
                entity_renderer.addSphere(
                    toRenderVec3(outlet_center), outlet_radius_mm,
                    lerpToWhite(effect_color, k_thruster_outlet_firing_whiten),
                    glowForAlpha(k_glow_thruster_outlet_firing, 1.0f));
            } else {
                entity_renderer.addTranslucentSphere(
                    toRenderVec3(outlet_center), outlet_radius_mm,
                    withAlpha(effect_color, k_thruster_outlet_idle_alpha),
                    glowForAlpha(k_glow_thruster_outlet_idle, k_thruster_outlet_idle_alpha));
            }
        }

        if (!firing) continue;

        bool const dash_active = unbound::dashFlashActive(state, now);
        double const flame_base_radius_mm =
            unbound::thrusterFlameRadiusMm(spec.radius, 0.0, k_thruster_flame_length_mm);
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
                    unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                    unbound::TickPoint now,
                    SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                    unbound::BodyMotion const& motion) {
    std::array<std::optional<unbound::WeaponBoxPose>, unbound::k_inventory_slot_count> const poses =
        unbound::weaponBoxPoses(state, aim, now, motion);
    for (std::size_t i = 0; i < unbound::k_inventory_slot_count; ++i) {
        if (!poses[i].has_value()) continue;
        unbound::weapon::WeaponType const weapon = state.loadout.weapons[i];
        auto const slot = static_cast<unbound::InventorySlot>(i);
        double const spin_rad =
            unbound::chaingunSpinAngle(state, slot, now) + unbound::crossbowSpinAngle(state, slot);
        double const fold = 1.0 - unbound::weaponOpenFraction(state, now, slot);
        unbound::WeaponPartPoses const parts = unbound::weaponPartPoses(
            *poses[i], weapon, spin_rad, fold, unbound::shotgunBreakRad(state, slot, now),
            unbound::carrierClass(state.suit_type, state.loadout.weapons, slot));
        SDL_FColor const color = color_for_weapon(weapon);
        for (std::size_t j = 0; j < parts.count; ++j) {
            addWeaponPart(entity_renderer, parts.parts[j], color);
        }
    }
    std::optional<unbound::WeaponBoxPose> const magazine =
        unbound::pistolMagazinePose(state, aim, now, motion);
    if (magazine.has_value()) {
        addWeaponPart(entity_renderer,
                      unbound::WeaponPartPose{unbound::WeaponPartShape::k_box, *magazine},
                      color_for_weapon(unbound::weapon::WeaponType::k_pistol));
    }
}

void addArm(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
            unbound::WeaponAim const& aim, unbound::TickPoint now,
            std::span<unbound::FlagState const> flags, SDL_FColor body_color,
            SDL_FColor effect_color, unbound::BodyMotion const& motion) {
    unbound::ArmPose const pose = unbound::armPose(state, aim, now, flags, motion);
    double const segment_radius_mm = pose.segment_radius.numerical_value_in(unbound::mm);
    double const root_joint_radius_mm =
        (pose.segment_radius * unbound::k_arm_root_joint_radius_scale)
            .numerical_value_in(unbound::mm);
    double const joint_radius_mm = (pose.segment_radius * unbound::k_arm_elbow_joint_radius_scale)
                                       .numerical_value_in(unbound::mm);
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    bool const hand_holds_something = state.arm.item == unbound::ArmItem::k_weapon ||
                                      state.arm.item == unbound::ArmItem::k_grapple ||
                                      state.arm.item == unbound::ArmItem::k_flag ||
                                      unbound::armPlaces(state.arm.item, state.arm.weapon);
    SDL_FColor const hand_color = hand_holds_something ? body_color : darkened;
    unbound::GripperPose const gripper =
        unbound::utilityGripperPose(state, aim, now, flags, motion);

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
        static_cast<double>(unbound::toMillimeters(deployable.center.x)),
        static_cast<double>(unbound::toMillimeters(deployable.center.y)),
        static_cast<double>(unbound::toMillimeters(deployable.center.z))};
    double const half_x_mm = static_cast<double>(unbound::toMillimeters(deployable.half_extents.x));
    double const half_y_mm = static_cast<double>(unbound::toMillimeters(deployable.half_extents.y));
    double const half_z_mm = static_cast<double>(unbound::toMillimeters(deployable.half_extents.z));
    double const raise_mm = deployable.kind == unbound::DeployableKind::k_marker_turret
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
                        unbound::WeaponBoxPose const& frame, std::int64_t now_ns) {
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
        deployable.hitpoints_max > 0
            ? static_cast<double>(deployable.hitpoints) / deployable.hitpoints_max
            : 0.0;
    switch (deployable.kind) {
        case unbound::DeployableKind::k_box:
            entity_renderer.addOrientedBox(center, half_extents, forward, right, up,
                                           deployableColor(hitpoint_fraction));
            break;
        case unbound::DeployableKind::k_marker_turret: {
            entity_renderer.addOrientedBox(center, half_extents, forward, right, up,
                                           deployableColor(hitpoint_fraction));
            Vec3 const emitter = along_up(
                static_cast<double>(deployable.half_extents.z.numerical_value_in(unbound::mm)) +
                unbound::toMillimetersF64(unbound::k_marker_emitter_radius_mm));
            entity_renderer.addSphere(
                emitter, unbound::toMillimetersF64(unbound::k_marker_emitter_radius_mm),
                markerTeamColor(deployable.team_id));
            break;
        }
        case unbound::DeployableKind::k_mine: {
            double const mine_radius_mm = unbound::toMillimetersF64(unbound::k_mine_radius_mm);
            double const mine_half_thickness_mm =
                unbound::toMillimetersF64(unbound::k_mine_half_thickness_mm);
            if (deployable.mine_hovers) {
                HoverMineDiscAxes const axes =
                    hoverMineDiscAxes(hoverMinePose(now_ns, deployable.id));
                entity_renderer.addOrientedCylinder(center, toRenderDir(axes.horizontal),
                                                    mine_radius_mm, mine_half_thickness_mm * 0.5,
                                                    mineDisplayColor(deployable, now_ns));
                entity_renderer.addOrientedCylinder(center, toRenderDir(axes.vertical),
                                                    mine_radius_mm, mine_half_thickness_mm * 0.5,
                                                    mineCoreColor(deployable.payload));
                break;
            }
            entity_renderer.addOrientedCylinder(center, up, mine_radius_mm, mine_half_thickness_mm,
                                                mineDisplayColor(deployable, now_ns));
            double const core_half_extent_mm = mine_radius_mm * k_mine_core_radius_scale;
            entity_renderer.addOrientedBox(
                along_up(mine_half_thickness_mm + k_mine_core_cap_half_thickness_mm),
                Vec3{core_half_extent_mm, k_mine_core_cap_half_thickness_mm, core_half_extent_mm},
                forward, right, up, mineCoreColor(deployable.payload));
            break;
        }
        case unbound::DeployableKind::k_protector_turret: {
            entity_renderer.addOrientedCylinder(
                along_up(-k_turret_tower_half_height_mm), up, k_protector_dome_radius_mm,
                k_turret_tower_half_height_mm, deployableColor(hitpoint_fraction));
            entity_renderer.addSphere(center, k_protector_dome_radius_mm,
                                      deployableColor(hitpoint_fraction));
            unbound::Vec3<double> const aim_dir =
                unbound::aimDirFromYawPitch(unbound::yawFromQuantum(deployable.aim_yaw),
                                            unbound::pitchFromQuantum(deployable.aim_pitch));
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
                      unbound::TickPoint now, unbound::BodyMotion const& motion) {
    std::optional<unbound::WeaponBoxPose> const pose =
        unbound::heldPlaceablePose(state, aim, now, motion);
    std::optional<unbound::DeployableState> const held =
        unbound::heldDeployableState(state, aim, now, motion);
    if (!pose.has_value() || !held.has_value()) return;
    addDeployableModel(entity_renderer, *held, *pose, unbound::toNanos(now));
}

void addHeldThrowable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now,
                      SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                      unbound::BodyMotion const& motion) {
    std::optional<unbound::Vec3<unbound::Length>> const center =
        unbound::heldThrowableCenter(state, aim, now, motion);
    if (!center.has_value()) return;
    unbound::weapon::WeaponType const round = state.arm.weapon;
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

void addCarrierArms(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                    unbound::TickPoint now, SDL_FColor body_color,
                    unbound::BodyMotion const& motion) {
    unbound::CarrierArmPoses const poses = unbound::carrierArmPoses(state, aim, now, motion);
    unbound::CarrierGripperPoses const grippers =
        unbound::carrierGripperPoses(state, aim, now, motion);
    SDL_FColor const darkened = scaledRgb(body_color, k_arm_darken_scale);
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::CarrierArmPose const& arm = poses.arms[i];
        unbound::GripperPose const& gripper = grippers.grippers[i];
        double const segment_radius_mm = arm.segment_radius.numerical_value_in(unbound::mm);
        double const joint_radius_mm =
            (arm.segment_radius * unbound::k_arm_elbow_joint_radius_scale)
                .numerical_value_in(unbound::mm);
        for (std::size_t j = 0; j < arm.segment_count; ++j) {
            unbound::render3d::Vec3 const start = toRenderVec3(arm.joint[j]);
            unbound::render3d::Vec3 const end = j + 1 == arm.segment_count
                                                    ? toRenderVec3(gripper.hub_center)
                                                    : toRenderVec3(arm.joint[j + 1]);
            entity_renderer.addSphere(start, joint_radius_mm, darkened);
            addArmSegment(entity_renderer, start, end, segment_radius_mm, darkened);
        }
        addGripper(entity_renderer, gripper, darkened);
    }
}

void addArmWeaponBox(unbound::render3d::EntityRenderer& entity_renderer,
                     unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                     unbound::TickPoint now,
                     SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType),
                     unbound::BodyMotion const& motion) {
    if (state.arm.item == unbound::ArmItem::k_grapple) {
        unbound::WeaponBoxPose const pose = unbound::armWeaponBoxPose(state, aim, now, motion);
        unbound::WeaponPartPoses const parts =
            unbound::weaponPartPoses(pose, unbound::weapon::WeaponType::k_grapple, 0.0, 0.0, 0.0,
                                     unbound::weapon::WeaponCategoryType::k_arm);
        for (std::size_t i = 0; i < parts.count; ++i) {
            addWeaponPart(entity_renderer, parts.parts[i], k_grapple_line_color);
        }
        return;
    }
    if (state.arm.item != unbound::ArmItem::k_weapon) return;
    unbound::weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_arm)];
    if (weapon == unbound::weapon::WeaponType::k_none) return;
    unbound::WeaponBoxPose const pose = unbound::armWeaponBoxPose(state, aim, now, motion);
    unbound::WeaponPartPoses const parts = unbound::weaponPartPoses(
        pose, weapon, 0.0, 0.0, 0.0, unbound::weapon::WeaponCategoryType::k_arm);
    SDL_FColor const color = color_for_weapon(weapon);
    for (std::size_t i = 0; i < parts.count; ++i) {
        addWeaponPart(entity_renderer, parts.parts[i], color);
    }
}

void addGrappleLine(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                    unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian) {
    unbound::Vec3<unbound::Length> const muzzle = unbound::grappleMuzzlePoint(state, aim.frame);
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
        // draws), same convention as addThrusters' idle-outlet shells. The attached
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

void addGrappleAim(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::GrappleAimOverlay const& aim) {
    entity_renderer.addGhostShell(
        unbound::render3d::Vec3{aim.origin_mm.x, aim.origin_mm.y, aim.origin_mm.z}, aim.range_mm,
        SDL_FColor{aim.shell_color.r, aim.shell_color.g, aim.shell_color.b, aim.shell_color.a});
    if (!aim.orb.has_value()) return;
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

void addMarkerBeam(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                   double viewport_px_per_radian) {
    using unbound::render3d::Vec3;
    Vec3 const near_point{beam.start_mm.x, beam.start_mm.y, beam.start_mm.z};
    Vec3 const far_point{beam.end_mm.x, beam.end_mm.y, beam.end_mm.z};
    Vec3 const full_delta{far_point.x - near_point.x, far_point.y - near_point.y,
                          far_point.z - near_point.z};
    double const full_length = unbound::render3d::length(full_delta);
    if (full_length < 1e-6) return;
    Vec3 const dir{full_delta.x / full_length, full_delta.y / full_length,
                   full_delta.z / full_length};
    auto const camera_distance = [&camera_pos_mm](Vec3 const& p) {
        return unbound::render3d::length(
            Vec3{camera_pos_mm.x - p.x, camera_pos_mm.y - p.y, camera_pos_mm.z - p.z});
    };
    double const pushed_mm = markerBeamStartOffsetMm(beam, camera_pos_mm);
    float const glow = glowForAlpha(k_glow_marker_beam, 1.0f);
    double const half_angle_rad = (k_marker_beam_target_px * 0.5) / viewport_px_per_radian;
    SDL_FColor const color{beam.color.r, beam.color.g, beam.color.b, beam.color.a};
    auto const point_at = [&](double t) {
        return Vec3{beam.start_mm.x + dir.x * t, beam.start_mm.y + dir.y * t,
                    beam.start_mm.z + dir.z * t};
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
            entity_renderer.addOrientedCylinder(midpoint, dir, radius_mm, length * 0.5, color,
                                                glow);
        }
        t0 = t1;
    }
}

void addSuitBody(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                 unbound::TickPoint now, SuitModel model, SuitMeshTable const& meshes,
                 SDL_FColor body_color, SDL_FColor armor_color, SDL_FColor effect_color,
                 unbound::BodyMotion const& motion) {
    if (model == SuitModel::k_capsule) {
        entity_renderer.addCapsule(suitMeshIndex(state.suit_type),
                                   toRenderVec3(state.body.position), body_color);
        return;
    }
    unbound::BodyPartPoses const poses = unbound::posedBodyPartPoses(state, aim, now, motion);
    if (model == SuitModel::k_mesh) {
        std::array<SDL_FColor, 4> const palette =
            suitMeshPalette(armor_color, body_color, effect_color);
        std::array<std::size_t, unbound::k_body_part_max> const& part_meshes =
            partMeshesOf(meshes, state.suit_type);
        for (std::size_t i = 0; i < poses.count; ++i) {
            addBodyPartMesh(entity_renderer, part_meshes[i], poses.parts[i], palette);
        }
    } else {
        for (std::size_t i = 0; i < poses.count; ++i) {
            unbound::BodyPartPose const& part = poses.parts[i];
            addBodyPart(entity_renderer, part, bodyPartTone(part.kind, body_color, effect_color));
        }
    }
    addHands(entity_renderer, state, aim, now,
             bodyPartTone(unbound::BodyPartKind::k_wrist_joint, body_color, effect_color), motion);
    addWristLaserBox(entity_renderer, state, aim, now, effect_color, motion);
}

void addFirstPersonArms(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                        unbound::TickPoint now, SuitModel model, SuitMeshTable const& meshes,
                        SDL_FColor body_color, SDL_FColor armor_color, SDL_FColor effect_color,
                        unbound::BodyMotion const& motion) {
    unbound::BodyPartPoses const poses = unbound::posedBodyPartPoses(state, aim, now, motion);
    std::array<SDL_FColor, 4> const palette =
        suitMeshPalette(armor_color, body_color, effect_color);
    std::array<std::size_t, unbound::k_body_part_max> const& part_meshes =
        partMeshesOf(meshes, state.suit_type);
    for (std::size_t i = 0; i < poses.count; ++i) {
        unbound::BodyPartPose const& part = poses.parts[i];
        if (part.kind != unbound::BodyPartKind::k_elbow_joint &&
            part.kind != unbound::BodyPartKind::k_forearm &&
            part.kind != unbound::BodyPartKind::k_wrist_joint) {
            continue;
        }
        if (model == SuitModel::k_mesh) {
            addBodyPartMesh(entity_renderer, part_meshes[i], part, palette);
        } else {
            addBodyPart(entity_renderer, part, bodyPartTone(part.kind, body_color, effect_color));
        }
    }
    addHands(entity_renderer, state, aim, now,
             bodyPartTone(unbound::BodyPartKind::k_wrist_joint, body_color, effect_color), motion);
    addWristLaserBox(entity_renderer, state, aim, now, effect_color, motion);
}

void addDebris(unbound::render3d::EntityRenderer& entity_renderer,
               std::span<DebrisPiece const> pieces, std::int64_t pose_ns, SuitModel model,
               SuitMeshTable const& meshes) {
    for (DebrisPiece const& piece : pieces) {
        float const alpha = debrisAlpha(pose_ns - piece.born_ns);
        if (alpha <= 0.0f) continue;
        if (model == SuitModel::k_mesh && piece.part_index < unbound::k_body_part_max) {
            std::size_t const mesh_index = partMeshesOf(meshes, piece.suit_type)[piece.part_index];
            std::array<SDL_FColor, 4> palette{};
            for (std::size_t tone = 0; tone < palette.size(); ++tone) {
                palette[tone] = SDL_FColor{piece.palette[tone].r, piece.palette[tone].g,
                                           piece.palette[tone].b, piece.palette[tone].a};
            }
            unbound::render3d::Vec3 const origin = toRenderVec3(piece.frame_origin);
            unbound::render3d::Vec3 const right = toRenderDir(piece.frame_right);
            unbound::render3d::Vec3 const up = toRenderDir(piece.frame_up);
            unbound::render3d::Vec3 const forward = toRenderDir(piece.frame_forward);
            if (alpha >= 1.0f) {
                entity_renderer.addRigidMesh(mesh_index, origin, right, up, forward, palette,
                                             suitMeshGlow());
            } else {
                entity_renderer.addTranslucentRigidMesh(mesh_index, origin, right, up, forward,
                                                        palette, alpha, suitMeshGlow());
            }
            continue;
        }
        SDL_FColor color{piece.color.r, piece.color.g, piece.color.b, piece.color.a};
        unbound::BodyPartPose const& part = piece.part;
        if (alpha >= 1.0f) {
            addBodyPart(entity_renderer, part, color);
            continue;
        }
        color.a *= alpha;
        double const radius_mm = part.radius.numerical_value_in(unbound::mm);
        unbound::render3d::Vec3 const a = toRenderVec3(part.a);
        unbound::render3d::Vec3 const b = toRenderVec3(part.b);
        switch (part.shape) {
            case unbound::BodyPartShape::k_sphere:
                entity_renderer.addTranslucentSphere(a, radius_mm, color);
                continue;
            case unbound::BodyPartShape::k_ellipsoid:
            case unbound::BodyPartShape::k_box:
                entity_renderer.addTranslucentOrientedBox(
                    toRenderVec3(part.box.center), toRenderVec3(part.box.half_extents),
                    toRenderDir(part.box.forward), toRenderDir(part.box.right),
                    toRenderDir(part.box.up), color);
                continue;
            case unbound::BodyPartShape::k_capsule:
                entity_renderer.addTranslucentSphere(a, radius_mm, color);
                entity_renderer.addTranslucentSphere(b, radius_mm, color);
                break;
            case unbound::BodyPartShape::k_cylinder:
                break;
        }
        unbound::render3d::Vec3 const delta = b - a;
        double const length_mm = unbound::render3d::length(delta);
        if (length_mm <= 1e-6) continue;
        entity_renderer.addTranslucentOrientedCylinder(a + delta * 0.5, delta * (1.0 / length_mm),
                                                       radius_mm, length_mm * 0.5, color);
    }
}

unbound::MarkerBeam wristAnchoredBeam(unbound::MarkerBeam beam, unbound::FrameScene const& scene,
                                      unbound::WeaponAim const& ego_aim,
                                      unbound::BodyMotionHold const& hold) {
    if (!beam.wrist_agent.has_value()) return beam;
    unbound::TickPoint const tick = unbound::tickFromNanos(scene.pose_ns);
    auto const place = [&](unbound::PlayerState const& state, unbound::WeaponAim const& aim) {
        unbound::Vec3<unbound::Length> const p = unbound::wristLaserPoint(
            state, aim, tick, unbound::heldBodyMotion(hold, state.agent_id));
        beam.start_mm =
            unbound::Vec3d{p.x.numerical_value_in(unbound::mm), p.y.numerical_value_in(unbound::mm),
                           p.z.numerical_value_in(unbound::mm)};
    };
    if (scene.ego_has_body && scene.ego.agent_id == *beam.wrist_agent) {
        place(scene.ego, ego_aim);
        return beam;
    }
    for (unbound::RenderAgent const& agent : scene.agents) {
        if (agent.state.agent_id != *beam.wrist_agent) continue;
        place(agent.state, unbound::weaponAimOf(agent.state));
        return beam;
    }
    return beam;
}

}  // namespace unbound::render
