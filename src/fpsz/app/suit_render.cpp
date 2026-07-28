#include "src/fpsz/app/suit_render.hpp"

#include <algorithm>

#include "src/fpsz/app/session.hpp"  // toRenderVec3i
#include "src/fpsz/physics/sim_constants.hpp"
#include "src/fpsz/render/visuals.hpp"

namespace fpsz::app {

char const* botName(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return "bot_light";
        case fpsz::SuitType::k_medium:
            return "bot_medium";
        case fpsz::SuitType::k_heavy:
            return "bot_heavy";
    }
    return "bot";
}

fpsz::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(fpsz::SuitType suit_type) {
    fpsz::Capsule const capsule = [suit_type] {
        switch (suit_type) {
            case fpsz::SuitType::k_light:
                return fpsz::volumeOf<fpsz::LightSuit>();
            case fpsz::SuitType::k_medium:
                return fpsz::volumeOf<fpsz::MediumSuit>();
            case fpsz::SuitType::k_heavy:
                return fpsz::volumeOf<fpsz::HeavySuit>();
        }
        return fpsz::volumeOf<fpsz::LightSuit>();
    }();
    return {static_cast<float>(capsule.radiusMm().numerical_value_in(fpsz::mm)),
            static_cast<float>(capsule.segment_length_mm.numerical_value_in(fpsz::mm))};
}

std::int32_t armorMaxForSuitType(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return fpsz::LightSuit::armorMax();
        case fpsz::SuitType::k_medium:
            return fpsz::MediumSuit::armorMax();
        case fpsz::SuitType::k_heavy:
            return fpsz::HeavySuit::armorMax();
    }
    return fpsz::LightSuit::armorMax();
}

int suitMeshIndex(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return 0;
        case fpsz::SuitType::k_medium:
            return 1;
        case fpsz::SuitType::k_heavy:
            return 2;
    }
    return 0;
}

fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3i const& p) {
    return {static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)};
}

fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3Point<fpsz::ExactLength> const& p) {
    return toRenderVec3(fpsz::toRenderVec3i(p));
}

float shieldFraction(fpsz::PlayerState const& state) {
    return static_cast<float>(
        std::clamp(static_cast<double>(state.shield) / fpsz::k_shield_max_hitpoints, 0.0, 1.0));
}

bool shieldDrawBorder(fpsz::PlayerState const& state) {
    bool const gate_open = !state.last_damage.has_value() ||
                           (state.timestamp - *state.last_damage) >= fpsz::k_shield_regen_delay;
    bool const regenerating = gate_open && state.shield < fpsz::k_shield_max_hitpoints;
    bool const blink_on =
        (fpsz::toNanos(state.timestamp) / fpsz::k_shield_blink_half_period_ns) % 2 == 0;
    return regenerating ? blink_on : (state.shield > 0);
}

}  // namespace fpsz::app
