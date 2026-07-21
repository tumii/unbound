#include "src/fpsz/app/entity_effects.hpp"

#include "src/fpsz/app/entity_visual_tuning.hpp"
#include "src/fpsz/app/suit_render.hpp"

namespace fpsz::app {

void addSkiingGlow(fpsz::render3d::EntityRenderer& entity_renderer, fpsz::PlayerState const& state,
                   SDL_FColor effect_color) {
    if (!state.skiing) return;
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    fpsz::render3d::Vec3 center = toRenderVec3(state.position);
    center.z += static_cast<double>(dims.radius_mm);  // feet anchor -> bottom cap center
    entity_renderer.addSphere(
        center, static_cast<double>(dims.radius_mm) * k_skiing_glow_inflate_scale, effect_color);
}

void addThrusterPlume(fpsz::render3d::EntityRenderer& entity_renderer,
                      fpsz::PlayerState const& state, SDL_FColor effect_color) {
    if (!state.jetting) return;
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const radius_mm = static_cast<double>(dims.radius_mm);
    double const half_height_mm = static_cast<double>(dims.cylinder_height_mm) / 2.0 + radius_mm;

    fpsz::Vec3d const thrust = state.debug.thrust_accel;
    bool const has_thrust = fpsz::dot(thrust, thrust) > k_thruster_plume_min_thrust_mm_per_s2 *
                                                            k_thruster_plume_min_thrust_mm_per_s2;
    fpsz::Vec3d const plume_dir =
        has_thrust ? fpsz::normalized(thrust) * -1.0 : fpsz::Vec3d{0.0, 0.0, -1.0};

    fpsz::render3d::Vec3 origin = toRenderVec3(state.position);
    origin.z += half_height_mm * k_thruster_plume_origin_height_fraction;

    for (int i = 0; i < k_thruster_plume_sphere_count; ++i) {
        double const t = (static_cast<double>(i) + 1.0) / k_thruster_plume_sphere_count;
        fpsz::render3d::Vec3 const center{origin.x + plume_dir.x * k_thruster_plume_length_mm * t,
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

}  // namespace fpsz::app
