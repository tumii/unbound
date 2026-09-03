#include "src/unbound/render/entity_effects.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/jet_ground_effect.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/thruster_layout.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"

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

void addWeaponBox(unbound::render3d::EntityRenderer& entity_renderer,
                  unbound::WeaponBoxPose const& pose, SDL_FColor color) {
    entity_renderer.addOrientedBox(toRenderVec3(pose.center), toRenderVec3(pose.half_extents),
                                   toRenderDir(pose.forward), toRenderDir(pose.right),
                                   toRenderDir(pose.up), color);
}

}  // namespace

void addSkiingGlow(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    if (!state.skiing) return;
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    unbound::render3d::Vec3 center = toRenderVec3(state.position);
    center.z += static_cast<double>(dims.radius_mm);  // feet anchor -> bottom cap center
    entity_renderer.addSphere(
        center, static_cast<double>(dims.radius_mm) * k_skiing_glow_inflate_scale, effect_color);
}

void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, double view_yaw_rad, SDL_FColor body_color,
                  SDL_FColor effect_color) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const capsule_radius_mm = static_cast<double>(dims.radius_mm);
    double const half_segment_mm = static_cast<double>(dims.cylinder_height_mm) / 2.0;

    double const cos_yaw = std::cos(view_yaw_rad);
    double const sin_yaw = std::sin(view_yaw_rad);
    unbound::Vec3<double> const forward{cos_yaw, sin_yaw, 0.0};
    unbound::Vec3<double> const right{sin_yaw, -cos_yaw, 0.0};
    unbound::Vec3<double> const up{0.0, 0.0, 1.0};

    unbound::Vec3<double> const thrust = toTypedVec3(state.debug.thrust_accel);
    bool const has_thrust = unbound::dot(thrust, thrust) >
                            k_thruster_min_thrust_mm_per_s2 * k_thruster_min_thrust_mm_per_s2;
    unbound::Vec3<double> const t =
        has_thrust ? unbound::normalized(thrust) : unbound::Vec3<double>{0.0, 0.0, 1.0};
    unbound::Vec3<double> const e = t * -1.0;

    unbound::render3d::Vec3 const feet = toRenderVec3(state.position);
    unbound::Vec3<double> capsule_center{feet.x, feet.y, feet.z};
    capsule_center.z += capsuleCenterUpMm(state.suit_type);

    SDL_FColor const darkened_body_color = scaledRgb(body_color, k_thruster_body_darken_scale);

    for (ThrusterSpec const& spec : thrusterLayout(state.suit_type)) {
        unbound::Vec3<double> const local_offset{spec.offset_fraction.x * capsule_radius_mm,
                                                 spec.offset_fraction.y * capsule_radius_mm,
                                                 spec.offset_fraction.z * half_segment_mm};
        unbound::Vec3<double> const world_offset =
            right * local_offset.x + forward * local_offset.y + up * local_offset.z;
        unbound::Vec3<double> const thruster_center = capsule_center + world_offset;
        double const thruster_radius_mm = spec.radius_fraction * capsule_radius_mm;

        entity_renderer.addSphere(toRenderVec3(thruster_center), thruster_radius_mm,
                                  darkened_body_color);

        unbound::Vec3<double> const outlet_center =
            thruster_center + e * (k_thruster_outlet_offset_scale * thruster_radius_mm);
        double const outlet_radius_mm = k_thruster_outlet_radius_scale * thruster_radius_mm;
        bool const fires = thrusterFires(spec.side, t, right);
        bool const firing = state.jetting && fires;

        if (firing) {
            entity_renderer.addSphere(toRenderVec3(outlet_center), outlet_radius_mm,
                                      lerpToWhite(effect_color, k_thruster_outlet_firing_whiten));
        } else {
            entity_renderer.addTranslucentSphere(
                toRenderVec3(outlet_center), outlet_radius_mm,
                withAlpha(effect_color, k_thruster_outlet_idle_alpha));
        }

        if (!firing) continue;

        bool const dash_active = state.dash_flash_ticks > 0;
        double const flame_base_radius_mm = k_thruster_flame_base_radius_mm *
                                            (dash_active ? k_thruster_dash_base_radius_scale : 1.0);
        SDL_FColor const flame_color =
            dash_active ? withAlpha(lerpToWhite(effect_color, k_thruster_dash_whiten),
                                    k_thruster_dash_flame_alpha)
                        : withAlpha(effect_color, k_thruster_flame_alpha);

        unbound::Vec3<double> const flame_apex = outlet_center + e * k_thruster_flame_length_mm;
        unbound::Vec3<double> const flame_base_axis_point =
            outlet_center + e * (k_thruster_flame_base_offset_scale * thruster_radius_mm);

        unbound::Vec3<double> ring_u{};
        unbound::Vec3<double> ring_v{};
        if (spec.flames > 1) {
            unbound::Vec3<double> u_raw = right - e * unbound::dot(right, e);
            if (unbound::dot(u_raw, u_raw) < 1e-9) u_raw = forward - e * unbound::dot(forward, e);
            ring_u = unbound::normalized(u_raw);
            ring_v = unbound::cross(e, ring_u);
        }

        for (int i = 0; i < spec.flames; ++i) {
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

void addMeleeWedge(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    if (state.melee_swing_remaining_ns <= 0 * unbound::ns) return;
    unbound::MeleeSpec const& spec = unbound::meleeSpec(
        state.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)]);
    if (spec.swing <= 0 * unbound::ns) return;

    double const fade =
        std::clamp(static_cast<double>(unbound::toNanos(state.melee_swing_remaining_ns)) /
                       static_cast<double>(unbound::toNanos(spec.swing)),
                   0.0, 1.0);
    SDL_FColor color = effect_color;
    color.a = k_melee_wedge_alpha * static_cast<float>(fade);

    unbound::render3d::Vec3 apex = toRenderVec3(state.position);
    apex.z += capsuleCenterUpMm(state.suit_type);

    double const heading = unbound::yawFromQuantum(state.melee_swing_yaw);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const range_mm = unbound::toMillimetersF64(spec.range_mm);

    entity_renderer.addTranslucentSphere(apex, k_melee_wedge_apex_radius_mm, color);
    for (int i = 0; i <= k_melee_wedge_arc_sphere_count; ++i) {
        double const t = static_cast<double>(i) / k_melee_wedge_arc_sphere_count;
        double const angle = heading - half_angle + 2.0 * half_angle * t;
        unbound::render3d::Vec3 const point{apex.x + std::cos(angle) * range_mm,
                                            apex.y + std::sin(angle) * range_mm, apex.z};
        entity_renderer.addTranslucentSphere(point, k_melee_wedge_edge_radius_mm, color);
    }
}

void addWeaponBoxes(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                    SDL_FColor (*color_for_weapon)(unbound::WeaponType)) {
    unbound::WeaponType const held_weapon = unbound::currentWeapon(state);
    if (held_weapon != unbound::WeaponType::k_none) {
        addWeaponBox(entity_renderer, unbound::heldWeaponPose(state, aim_dir),
                     color_for_weapon(held_weapon));
    }
    for (std::size_t i = 0; i < unbound::k_inventory_slot_count; ++i) {
        if (i == state.current_slot) continue;
        unbound::WeaponType const weapon = state.weapons[i];
        if (weapon == unbound::WeaponType::k_none) continue;
        auto const slot = static_cast<unbound::InventorySlot>(i);
        addWeaponBox(entity_renderer, unbound::holsteredWeaponPose(state, aim_dir, slot),
                     color_for_weapon(weapon));
    }
}

}  // namespace unbound::render
