/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/reload_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound {

namespace {

/// \brief The smoothstep `x * x * (3 - 2 * x)` of `x`. Pure.
/// \pre `x` in [0, 1].
[[nodiscard]] double smoothstep(double x) { return x * x * (3.0 - 2.0 * x); }

}  // namespace

ReloadPitchBand reloadPitchBand(suit::SuitType suit, weapon::WeaponType weapon) {
    static constexpr std::array<ReloadPitchBand, 3> k_pistol_bands{
        {{-31.0, 31.0}, {-36.0, 29.0}, {-7.0, 82.0}}};
    static constexpr std::array<ReloadPitchBand, 3> k_revolver_bands{
        {{-43.0, 54.0}, {-32.0, 77.0}, {-64.0, 67.0}}};
    std::size_t const index = static_cast<std::size_t>(suit);
    return weapon == weapon::WeaponType::k_revolver ? k_revolver_bands[index]
                                                    : k_pistol_bands[index];
}

double reloadPoseShare(double progress) {
    double const p = std::clamp(progress, 0.0, 1.0);
    if (p < k_reload_pose_in) return smoothstep(p / k_reload_pose_in);
    if (p > k_reload_pose_out) return smoothstep((1.0 - p) / (1.0 - k_reload_pose_out));
    return 1.0;
}

WeaponAim reloadHoldAim(PlayerState const& state, WeaponAim const& aim, TickPoint now) {
    std::optional<ReloadMotion> const motion = reloadMotion(state, now);
    if (!motion.has_value()) return aim;
    std::size_t const slot = state.live.slots.current;
    weapon::WeaponType const w = state.spawn.loadout.weapons[slot];
    if (w != weapon::WeaponType::k_pistol && w != weapon::WeaponType::k_revolver) return aim;
    if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                     static_cast<InventorySlot>(slot)) != weapon::WeaponCategoryType::k_side_arm) {
        return aim;
    }
    double const e = detail::aimElevationDeg(aim.frame);
    ReloadPitchBand const band = reloadPitchBand(state.spawn.suit_type, w);
    double const r = std::clamp(e, band.lo_deg, band.hi_deg);
    double const s = reloadPoseShare(motion->progress);
    if (s == 0.0 || r == e) return aim;
    double const q = (e + (r - e) * s) * (std::numbers::pi / 180.0);
    Vec3<double> const h = detail::headingBasis(aim.frame).horizontal;
    WeaponAim result = aim;
    result.frame = Vec3<double>{h.x * std::cos(q), h.y * std::cos(q), std::sin(q)};
    return result;
}

}  // namespace unbound
