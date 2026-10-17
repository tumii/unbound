#include "src/unbound/render/melee_trail.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound::render {

std::vector<MeleeTrailSlab> buildMeleeTrail(unbound::PlayerState const& state) {
    std::optional<double> const progress = unbound::meleeSwingProgress(state);
    if (!progress.has_value()) return {};

    unbound::weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(unbound::InventorySlot::k_melee)];
    unbound::weapon::Melee const& spec = unbound::meleeOf(melee_weapon);
    double const swing_ns = static_cast<double>(unbound::toNanos(spec.swing));
    double const elapsed_ns = static_cast<double>(unbound::toNanos(
        unbound::meleeCooldown(melee_weapon) - state.live.melee.cooldown_remaining));
    double const fading_ns = std::max(0.0, elapsed_ns - swing_ns);

    std::vector<MeleeTrailSlab> slabs;
    slabs.reserve(static_cast<std::size_t>(k_melee_trail_segment_count));
    for (int i = 1; i <= k_melee_trail_segment_count; ++i) {
        double const q =
            *progress * static_cast<double>(i) / static_cast<double>(k_melee_trail_segment_count);
        double const age_ns = (*progress - q) * swing_ns + fading_ns;
        double const alpha =
            k_melee_trail_alpha * std::max(0.0, 1.0 - age_ns / k_melee_trail_window_ns);
        if (alpha <= 0.0) continue;

        unbound::WeaponBoxPose pose = unbound::meleeBladeReachPose(state, q);
        pose.half_extents.x = k_melee_trail_half_thickness_mm * unbound::mm;
        slabs.push_back(MeleeTrailSlab{pose, static_cast<float>(alpha)});
    }
    return slabs;
}

}  // namespace unbound::render
