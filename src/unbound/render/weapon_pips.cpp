#include "src/unbound/render/weapon_pips.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound::render {

std::vector<float> weaponRowPipFills(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    WeaponType const weapon = state.weapons[i];

    if (weapon == WeaponType::k_shotgun) {
        WeaponSpec const& spec = weaponSpec(weapon);
        std::int64_t const cooldown_ns = toNanos(spec.fire_cooldown);
        std::int64_t const remaining_ns = toNanos(state.slot_cooldown_remaining[i]);
        float const fraction = cooldown_ns > 0
                                   ? std::clamp(1.0f - static_cast<float>(remaining_ns) /
                                                           static_cast<float>(cooldown_ns),
                                                0.0f, 1.0f)
                                   : 1.0f;
        return {fraction, fraction};
    }

    if (!hasMagazine(weapon)) return {};
    WeaponSpec const& spec = weaponSpec(weapon);
    if (spec.magazine > k_weapon_row_max_pips) return {};

    std::vector<float> fills(spec.magazine, 0.0f);
    std::int64_t const reload_remaining_ns = toNanos(state.magazine_reload_remaining[i]);
    if (reload_remaining_ns <= 0) {
        std::uint8_t const rounds = state.magazine_rounds[i];
        for (std::size_t p = 0; p < fills.size() && p < rounds; ++p) fills[p] = 1.0f;
        return fills;
    }

    std::int64_t const reload_ns = toNanos(spec.magazine_reload);
    double const p = reload_ns > 0 ? 1.0 - static_cast<double>(reload_remaining_ns) /
                                               static_cast<double>(reload_ns)
                                   : 1.0;
    double const n = static_cast<double>(spec.magazine);
    for (std::size_t idx = 0; idx < fills.size(); ++idx) {
        double const raw = p * n - static_cast<double>(idx);
        fills[idx] = static_cast<float>(std::clamp(raw, 0.0, 1.0));
    }
    return fills;
}

}  // namespace unbound::render
