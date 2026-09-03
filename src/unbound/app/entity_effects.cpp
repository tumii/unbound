#include "src/unbound/app/entity_effects.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/suit_render.hpp"

namespace unbound::app {

using namespace unbound::render;

void addSkiingGlow(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color) {
    if (!state.skiing) return;
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    unbound::render3d::Vec3 center = toRenderVec3(state.position);
    center.z += static_cast<double>(dims.radius_mm);  // feet anchor -> bottom cap center
    entity_renderer.addSphere(
        center, static_cast<double>(dims.radius_mm) * k_skiing_glow_inflate_scale, effect_color);
}

void addThrusterPlume(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, SDL_FColor effect_color) {
    if (!state.jetting) return;
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const radius_mm = static_cast<double>(dims.radius_mm);
    double const half_height_mm = static_cast<double>(dims.cylinder_height_mm) / 2.0 + radius_mm;

    unbound::Vec3d const thrust = state.debug.thrust_accel;
    bool const has_thrust =
        unbound::dot(thrust, thrust) >
        k_thruster_plume_min_thrust_mm_per_s2 * k_thruster_plume_min_thrust_mm_per_s2;
    unbound::Vec3d const plume_dir =
        has_thrust ? unbound::normalized(thrust) * -1.0 : unbound::Vec3d{0.0, 0.0, -1.0};

    unbound::render3d::Vec3 origin = toRenderVec3(state.position);
    origin.z += half_height_mm * k_thruster_plume_origin_height_fraction;

    for (int i = 0; i < k_thruster_plume_sphere_count; ++i) {
        double const t = (static_cast<double>(i) + 1.0) / k_thruster_plume_sphere_count;
        unbound::render3d::Vec3 const center{
            origin.x + plume_dir.x * k_thruster_plume_length_mm * t,
            origin.y + plume_dir.y * k_thruster_plume_length_mm * t,
            origin.z + plume_dir.z * k_thruster_plume_length_mm * t};
        double const sphere_radius_mm =
            k_thruster_plume_start_radius_mm +
            (k_thruster_plume_end_radius_mm - k_thruster_plume_start_radius_mm) * t;
        SDL_FColor color = effect_color;
        color.a =
            k_thruster_plume_start_alpha +
            (k_thruster_plume_end_alpha - k_thruster_plume_start_alpha) * static_cast<float>(t);
        entity_renderer.addTranslucentSphere(center, sphere_radius_mm, color);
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

}  // namespace unbound::app
