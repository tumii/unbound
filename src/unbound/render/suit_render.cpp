#include "src/unbound/render/suit_render.hpp"

#include <algorithm>

#include "src/unbound/core/vec3.hpp"  // toRenderVec3i
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/render/shield_regen.hpp"
#include "src/unbound/render/visuals.hpp"

namespace unbound::render {

char const* botName(unbound::SuitType suit_type) {
    switch (suit_type) {
        case unbound::SuitType::k_light:
            return "bot_light";
        case unbound::SuitType::k_medium:
            return "bot_medium";
        case unbound::SuitType::k_heavy:
            return "bot_heavy";
    }
    return "bot";
}

unbound::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(unbound::SuitType suit_type) {
    unbound::Capsule const capsule = [suit_type] {
        switch (suit_type) {
            case unbound::SuitType::k_light:
                return unbound::volumeOf<unbound::LightSuit>();
            case unbound::SuitType::k_medium:
                return unbound::volumeOf<unbound::MediumSuit>();
            case unbound::SuitType::k_heavy:
                return unbound::volumeOf<unbound::HeavySuit>();
        }
        return unbound::volumeOf<unbound::LightSuit>();
    }();
    return {static_cast<float>(capsule.radiusMm().numerical_value_in(unbound::mm)),
            static_cast<float>(capsule.segment_length_mm.numerical_value_in(unbound::mm))};
}

double capsuleCenterUpMm(unbound::SuitType suit_type) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit_type);
    return static_cast<double>(dims.cylinder_height_mm) / 2.0 + static_cast<double>(dims.radius_mm);
}

double spawnGhostShellRadiusMm(unbound::SuitType suit_type, double margin_scale) {
    return capsuleCenterUpMm(suit_type) * margin_scale;
}

std::int32_t armorMaxForSuitType(unbound::SuitType suit_type) {
    switch (suit_type) {
        case unbound::SuitType::k_light:
            return unbound::LightSuit::armorMax();
        case unbound::SuitType::k_medium:
            return unbound::MediumSuit::armorMax();
        case unbound::SuitType::k_heavy:
            return unbound::HeavySuit::armorMax();
    }
    return unbound::LightSuit::armorMax();
}

int suitMeshIndex(unbound::SuitType suit_type) {
    switch (suit_type) {
        case unbound::SuitType::k_light:
            return 0;
        case unbound::SuitType::k_medium:
            return 1;
        case unbound::SuitType::k_heavy:
            return 2;
    }
    return 0;
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3i const& p) {
    return {static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)};
}

unbound::render3d::Vec3 toRenderVec3(unbound::Vec3Point<unbound::ExactLength> const& p) {
    return toRenderVec3(unbound::toRenderVec3i(p));
}

float shieldFraction(unbound::PlayerState const& state) {
    return static_cast<float>(
        std::clamp(static_cast<double>(state.shield) / unbound::k_shield_max_hitpoints, 0.0, 1.0));
}

bool shieldDrawBorder(std::int32_t shield, std::int32_t shield_max,
                      std::optional<unbound::TickPoint> last_damage, unbound::TickPoint now) {
    if (shield_max <= 0) return false;
    bool const regenerating = shieldRegenerating(shield, shield_max, last_damage, now);
    bool const blink_on = (unbound::toNanos(now) / unbound::k_shield_blink_half_period_ns) % 2 == 0;
    return regenerating ? blink_on : (shield > 0);
}

bool shieldDrawBorder(unbound::PlayerState const& state) {
    return shieldDrawBorder(state.shield, unbound::k_shield_max_hitpoints, state.last_damage,
                            state.timestamp);
}

}  // namespace unbound::render
