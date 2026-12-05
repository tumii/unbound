/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_render.hpp"

#include <algorithm>

#include "src/unbound/render/shield_regen.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"  // toRenderVec3i
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound::render {

unbound::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(
    unbound::suit::SuitType suit_type) {
    unbound::Capsule const capsule = unbound::suitCapsule(suit_type);
    return {static_cast<float>(capsule.radiusMm().numerical_value_in(unbound::mm)),
            static_cast<float>(capsule.segment_length_mm.numerical_value_in(unbound::mm))};
}

double capsuleCenterUpMm(unbound::suit::SuitType suit_type) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit_type);
    return static_cast<double>(dims.cylinder_height_mm) / 2.0 + static_cast<double>(dims.radius_mm);
}

double spawnGhostShellRadiusMm(unbound::suit::SuitType suit_type, double margin_scale) {
    return capsuleCenterUpMm(suit_type) * margin_scale;
}

int suitMeshIndex(unbound::suit::SuitType suit_type) {
    return static_cast<int>(unbound::toUnderlying(suit_type));
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3i const& p) {
    return {static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)};
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3Point<unbound::ExactLength> const& p) {
    return toRenderVec3(unbound::toRenderVec3i(p));
}

float shieldFraction(unbound::PlayerState const& state) {
    return static_cast<float>(std::clamp(
        static_cast<double>(state.live.vitals.shield) / unbound::k_shield_max_hitpoints, 0.0, 1.0));
}

bool shieldDrawBorder(std::int32_t shield, std::int32_t shield_max,
                      std::optional<unbound::TickPoint> last_damage, unbound::TickPoint now) {
    if (shield_max <= 0) return false;
    bool const regenerating = shieldRegenerating(shield, shield_max, last_damage, now);
    bool const blink_on = (unbound::toNanos(now) / unbound::k_shield_blink_half_period_ns) % 2 == 0;
    return regenerating ? blink_on : (shield > 0);
}

}  // namespace unbound::render
