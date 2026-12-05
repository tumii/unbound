/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/weapon_pips.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound::render {

std::vector<float> weaponRowPipFills(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[i];

    if (weapon == weapon::WeaponType::k_shotgun) {
        weapon::WeaponDescription const& spec = weapon::describe(weapon);
        std::int64_t const cooldown_ns = toNanos(spec.cooldown);
        std::int64_t const remaining_ns = toNanos(state.live.slots.cooldown_remaining[i]);
        float const fraction = cooldown_ns > 0
                                   ? std::clamp(1.0f - static_cast<float>(remaining_ns) /
                                                           static_cast<float>(cooldown_ns),
                                                0.0f, 1.0f)
                                   : 1.0f;
        return {fraction, fraction};
    }

    if (!hasMagazine(weapon)) return {};
    weapon::WeaponDescription const& spec = weapon::describe(weapon);
    if (magazineRounds(spec.type) > k_weapon_row_max_pips) return {};

    std::vector<float> fills(magazineRounds(spec.type), 0.0f);
    std::uint8_t const rounds = state.live.slots.magazine_rounds[i];
    for (std::size_t p = 0; p < fills.size() && p < rounds; ++p) fills[p] = 1.0f;
    return fills;
}

std::optional<float> weaponRowReloadOverlay(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[i];
    if (!hasMagazine(weapon)) return std::nullopt;
    weapon::WeaponDescription const& spec = weapon::describe(weapon);
    if (magazineRounds(spec.type) > k_weapon_row_max_pips) return std::nullopt;

    std::int64_t const reload_remaining_ns = toNanos(state.live.slots.magazine_reload_remaining[i]);
    if (reload_remaining_ns <= 0) return std::nullopt;

    std::int64_t const reload_ns = toNanos(magazineReload(spec.type));
    float const fraction = reload_ns > 0
                               ? std::clamp(1.0f - static_cast<float>(reload_remaining_ns) /
                                                       static_cast<float>(reload_ns),
                                            0.0f, 1.0f)
                               : 1.0f;
    return fraction;
}

}  // namespace unbound::render
