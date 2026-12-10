/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include "unbound/common/extension.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace {

using namespace unbound;

/// \brief `duration` in seconds.
double seconds(NanosecondI64 duration) {
    return static_cast<double>(
               duration.numerical_value_in(mp_units::si::nano<mp_units::si::second>)) /
           1e9;
}

/// \brief Prints the shot schedule of a slot row, `[]` for any other row.
void printShotTicks(weapon::WeaponType type) {
    std::printf("\"shot_ticks\":[");
    if (isSlotDamageRow(type)) {
        std::size_t const rounds =
            std::max<std::size_t>(1, static_cast<std::size_t>(magazineRounds(type)));
        for (std::size_t k = 0; k <= rounds; ++k) {
            std::printf("%s%lld", k == 0 ? "" : ",", static_cast<long long>(*shotTick(type, k)));
        }
    }
    std::printf("]");
}

/// \brief Prints one weapon's entry of the reference's `weapons` object.
void printWeapon(weapon::WeaponDescription const& w) {
    weapon::Fuse const none{};
    weapon::Fuse const* const found = extension<weapon::Fuse>(w.type);
    weapon::Fuse const& fuse = found != nullptr ? *found : none;
    auto const hit = directHit(w.type);
    NanosecondI64 const blast_delay = hit ? hit->blast_delay : NanosecondI64{};
    NanosecondI64 const impact_delay = hit ? hit->impact_delay : NanosecondI64{};
    std::printf("\"%.*s\":{\"graphed\":%s,", static_cast<int>(w.name.size()), w.name.data(),
                isSlotDamageRow(w.type) ? "true" : "false");
    bool const pouch = w.type == weapon::WeaponType::k_railgun;
    std::printf("\"pouch_shots\":[");
    for (std::size_t i = 0; pouch && i < suit::k_suits.size(); ++i) {
        std::printf("%s%d", i == 0 ? "" : ",",
                    static_cast<int>(armCapacity(suit::k_suits[i].type, ArmItem::k_weapon)));
    }
    std::printf("],\"pouch_refill_s\":%.9g,",
                pouch ? seconds(armReloadNs(ArmItem::k_weapon)) : 0.0);
    printShotTicks(w.type);
    std::printf(
        ",\"arm_delay_s\":%.9g,\"fuse_after_impact_s\":%.9g,\"bounce_window_s\":%.9g,"
        "\"hard_fuse_s\":%.9g,\"blast_delay_s\":%.9g,\"blast_delay_ticks\":%lld,"
        "\"impact_delay_ticks\":%lld,\"dps\":%lld,\"splash_dps\":%lld}",
        seconds(fuse.arm_delay), seconds(fuse.fuse_after_impact), seconds(fuse.bounce_window),
        seconds(fuse.hard_fuse), seconds(blast_delay),
        static_cast<long long>(ticksCovering(blast_delay)),
        static_cast<long long>(ticksCovering(impact_delay)),
        static_cast<long long>(shownDps(sustainedDps(w.type))),
        static_cast<long long>(shownDps(sustainedSplashDps(w.type))));
}

}  // namespace

/// \brief Prints the game's values for the info_stats keys as one JSON object: `tick_s`,
///   `full_falloff_fraction`, `kill_hp` and `armor_damage_reduction` by suit name and `weapons` by
///   weapon name, and `game_version` as `formatGameVersion(k_game_version)`.
int main() {
    std::printf(
        "{\"game_version\":\"%s\",\"tick_s\":%.9g,\"full_falloff_fraction\":%.9g,\"kill_hp\":{",
        formatGameVersion(k_game_version).c_str(), static_cast<double>(k_physics_tick_ns) / 1e9,
        k_explosion_full_falloff_fraction);
    char const* separator = "";
    for (suit::SuitDescription const& s : suit::k_suits) {
        std::printf("%s\"%.*s\":%lld", separator, static_cast<int>(s.name.size()), s.name.data(),
                    static_cast<long long>(killHitpoints(s.type)));
        separator = ",";
    }
    std::printf("},\"armor_damage_reduction\":{");
    separator = "";
    for (suit::SuitDescription const& s : suit::k_suits) {
        std::printf("%s\"%.*s\":%d", separator, static_cast<int>(s.name.size()), s.name.data(),
                    static_cast<int>(s.armor_damage_reduction));
        separator = ",";
    }
    std::printf("},\"weapons\":{");
    separator = "";
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        std::printf("%s", separator);
        printWeapon(w);
        separator = ",";
    }
    std::printf("}}\n");
    return 0;
}
