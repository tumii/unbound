/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/weapon_ttk.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/weapon_rating.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

std::int64_t nanos(NanosecondI64 d) { return d.numerical_value_in(ns); }

/// Whole ticks covering `d`, rounded up.
std::int64_t ceilTicks(NanosecondI64 d) {
    return (nanos(d) + k_weapon_tick_ns - 1) / k_weapon_tick_ns;
}

bool isModelled(WeaponType t) { return isSlotDamageRow(t) || t == WeaponType::k_railgun; }

std::int32_t pool(suit::SuitDescription const& s) { return k_shield_max_hitpoints + s.armor; }

std::vector<suit::SuitDescription> suitsLightToHeavy() {
    return {suit::describe(suit::SuitType::k_light), suit::describe(suit::SuitType::k_medium),
            suit::describe(suit::SuitType::k_heavy)};
}

/// A fresh suit taking instances through splitArmorHit with its own reduction.
struct Target {
    std::int32_t shield = k_shield_max_hitpoints;
    std::int64_t armor;
    std::int32_t reduction;

    explicit Target(suit::SuitDescription const& s)
        : armor(s.armor), reduction(s.armor_damage_reduction) {}

    void take(std::int32_t damage) {
        ArmorHit const hit = splitArmorHit(shield, damage, reduction);
        shield -= hit.shield_absorbed;
        armor -= hit.armor_demand;
    }

    [[nodiscard]] bool dead() const { return armor <= 0; }
};

TEST(WeaponTtk, SlotDamageRowsAreTheSlotCategoriesWithoutBallLauncherAndBoomBlaster) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        bool const slot_category = w.category == weapon::WeaponCategoryType::k_side_arm ||
                                   w.category == weapon::WeaponCategoryType::k_small ||
                                   w.category == weapon::WeaponCategoryType::k_medium ||
                                   w.category == weapon::WeaponCategoryType::k_large;
        bool const excluded =
            w.type == WeaponType::k_ball_launcher || w.type == WeaponType::k_boom_blaster;
        EXPECT_EQ(isSlotDamageRow(w.type), slot_category && !excluded) << w.name;
    }
}

TEST(WeaponTtk, NonSlotRowsAreNotSlotDamageRows) {
    for (WeaponType t :
         {WeaponType::k_none, WeaponType::k_sword, WeaponType::k_shock_baton, WeaponType::k_railgun,
          WeaponType::k_ball_launcher, WeaponType::k_boom_blaster, WeaponType::k_grapple,
          WeaponType::k_protector, WeaponType::k_marker, WeaponType::k_grenade_impact_explosive,
          WeaponType::k_grenade_sticky_shock, WeaponType::k_mine_rubber,
          WeaponType::k_ground_mine_explosive, WeaponType::k_flag_throw}) {
        EXPECT_FALSE(isSlotDamageRow(t)) << weapon::describe(t).name;
    }
}

TEST(WeaponTtk, DirectHitExistsExactlyForModelledRows) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        EXPECT_EQ(directHit(w.type).has_value(), isModelled(w.type)) << w.name;
    }
    EXPECT_TRUE(directHit(WeaponType::k_railgun).has_value());
}

TEST(WeaponTtk, DirectHitFollowsTheDocumentedFormulas) {
    int penetrating = 0;
    int exploding_impact = 0;
    int sticky = 0;
    int bouncy = 0;
    int multi_pellet = 0;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        auto const hit = directHit(w.type);
        if (!hit) continue;
        EXPECT_EQ(hit->impact_hp, std::llround(nominalDirectHitDemand(w.type))) << w.name;
        EXPECT_EQ(hit->blast_hp, std::llround(blastCentreHitpoints(w.type))) << w.name;
        EXPECT_EQ(hit->pellets, w.firing.pellets) << w.name;
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(w.type);
        bool const is_sticky = w.behavior == weapon::ImpactBehavior::k_sticky && fuse != nullptr;
        EXPECT_EQ(nanos(hit->impact_delay), fuse != nullptr ? nanos(fuse->arm_delay) : 0) << w.name;
        EXPECT_EQ(nanos(hit->blast_delay), is_sticky ? nanos(fuse->fuse_after_impact) : 0)
            << w.name;
        bool const explodes = extension<weapon::Explosion>(w.type) != nullptr;
        if (!explodes) {
            ++penetrating;
            EXPECT_EQ(hit->blast_hp, 0) << w.name;
            EXPECT_EQ(nanos(hit->blast_delay), 0) << w.name;
        } else if (is_sticky) {
            ++sticky;
        } else if (w.behavior == weapon::ImpactBehavior::k_bouncy) {
            ++bouncy;
        } else {
            ++exploding_impact;
        }
        if (explodes && w.firing.hit_yield == 0.0) {
            KilogramF64 const light = suit::describe(k_nominal_target_suit).mass;
            EXPECT_EQ(hit->impact_hp,
                      std::llround(contactHitpoints(reducedMass(weapon::roundMass(w.type), light),
                                                    0.0, Speed{w.launch_speed})))
                << w.name << ": exploding row without yield";
            EXPECT_GT(hit->impact_hp, 0) << w.name;
        }
        if (w.firing.pellets > 1) ++multi_pellet;
    }
    // Every class the contract names is represented by the table, so each formula is exercised.
    EXPECT_GT(penetrating, 0);
    EXPECT_GT(exploding_impact, 0);
    EXPECT_GT(sticky, 0);
    EXPECT_GT(bouncy, 0);
    EXPECT_GT(multi_pellet, 0);
}

TEST(WeaponTtk, AtLaunchSpeedTheMortarOutHitsTheDiscAndTheDiscTheLauncherGrenade) {
    std::int32_t const disc = directHit(weapon::WeaponType::k_disc_launcher_s)->impact_hp;
    EXPECT_GT(disc, directHit(weapon::WeaponType::k_grenade_launcher_s)->impact_hp);
    EXPECT_GT(directHit(weapon::WeaponType::k_mortar)->impact_hp, disc);
}

TEST(WeaponTtk, NoDiscDirectPlusBlastKillsAFreshLight) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
          weapon::WeaponType::k_disc_launcher_l}) {
        DirectHit const hit = *directHit(t);
        EXPECT_LT(hit.impact_hp + hit.blast_hp, killHitpoints(suit::SuitType::k_light))
            << static_cast<int>(t);
    }
}

TEST(WeaponTtk, CentreMassHitOfEveryExplodingRowIsAtFalloffOne) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!directHit(w.type)) continue;
        weapon::Explosion const* const explosion = extension<weapon::Explosion>(w.type);
        if (explosion == nullptr) continue;
        double const half_radius_mm = explosion->radius.numerical_value_in(mm) / 2.0;
        for (suit::SuitDescription const& s : suit::k_suits) {
            double const r = static_cast<double>(s.radius.numerical_value_in(mm));
            double const h = static_cast<double>(s.height.numerical_value_in(mm)) / 2.0;
            EXPECT_LE(std::sqrt(r * r + h * h), half_radius_mm) << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, ShotHitpointsIsPelletsTimesImpactPlusBlast) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        auto const hit = directHit(w.type);
        std::int32_t const expected = hit ? hit->pellets * (hit->impact_hp + hit->blast_hp) : 0;
        EXPECT_EQ(shotHitpoints(w.type), expected) << w.name;
    }
}

TEST(WeaponTtk, ShotTickIsEmptyForNonSlotRows) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        EXPECT_EQ(shotTick(w.type, 0).has_value(), isSlotDamageRow(w.type)) << w.name;
    }
    EXPECT_FALSE(shotTick(WeaponType::k_railgun, 0).has_value());
}

TEST(WeaponTtk, FirstShotIsOnTheFirstHeldTickUnlessTheRowSpinsUp) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        std::int64_t const first = *shotTick(w.type, 0);
        if (nanos(weaponSpinup(w.type)) == 0) {
            EXPECT_EQ(first, 0) << w.name;
        } else {
            EXPECT_GT(first, 0) << w.name;
            EXPECT_EQ(first, std::max<std::int64_t>(0, ceilTicks(weaponSpinup(w.type)) - 1))
                << w.name;
        }
    }
}

TEST(WeaponTtk, ShotSpacingIsCooldownWithinAMagazineAndReloadAfterTheEmptyingShot) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        std::size_t const mag = magazineRounds(w.type);
        std::int64_t const cooldown = ceilTicks(w.cooldown);
        std::int64_t const reload = 1 + ceilTicks(magazineReload(w.type));
        std::size_t const shots = mag > 0 ? 3 * mag + 1 : 12;
        for (std::size_t k = 0; k + 1 < shots; ++k) {
            std::int64_t const gap = *shotTick(w.type, k + 1) - *shotTick(w.type, k);
            bool const empties = mag > 0 && (k + 1) % mag == 0;
            EXPECT_EQ(gap, empties ? reload : cooldown) << w.name << " k=" << k;
        }
    }
}

TEST(WeaponTtk, MagazineBoundaryShotsAreCooldownThenReloadApart) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        std::size_t const mag = magazineRounds(w.type);
        if (mag == 0) continue;
        if (mag >= 2) {
            EXPECT_EQ(*shotTick(w.type, mag - 1) - *shotTick(w.type, mag - 2),
                      ceilTicks(w.cooldown))
                << w.name;
        }
        EXPECT_EQ(*shotTick(w.type, mag) - *shotTick(w.type, mag - 1),
                  1 + ceilTicks(magazineReload(w.type)))
            << w.name;
        EXPECT_GT(*shotTick(w.type, mag) - *shotTick(w.type, mag - 1), ceilTicks(w.cooldown))
            << w.name;
    }
}

TEST(WeaponTtk, MagazineScheduleIsPeriodicOverTwoMagazines) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        std::size_t const mag = magazineRounds(w.type);
        if (mag == 0) continue;
        std::int64_t const period = *shotTick(w.type, mag) - *shotTick(w.type, 0);
        for (std::size_t k = 0; k < 2 * mag; ++k) {
            EXPECT_EQ(*shotTick(w.type, k + mag) - *shotTick(w.type, k), period)
                << w.name << " k=" << k;
        }
    }
}

TEST(WeaponTtk, SustainedDpsIsZeroForNonSlotRows) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (isSlotDamageRow(w.type)) continue;
        EXPECT_EQ(sustainedDps(w.type), 0.0) << w.name;
    }
}

TEST(WeaponTtk, SustainedDpsIsShotDamageOverTheCycle) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        std::size_t const mag = magazineRounds(w.type);
        std::size_t const n = mag > 0 ? mag : 1;
        double const cycle_s =
            static_cast<double>((*shotTick(w.type, n) - *shotTick(w.type, 0)) * k_weapon_tick_ns) *
            1e-9;
        double const expected = shotHitpoints(w.type) * static_cast<double>(n) / cycle_s;
        EXPECT_DOUBLE_EQ(sustainedDps(w.type), expected) << w.name;
        double const interval_s =
            static_cast<double>(ceilTicks(w.cooldown) * k_weapon_tick_ns) * 1e-9;
        double const burst = shotHitpoints(w.type) / interval_s;
        if (mag > 0) {
            EXPECT_LT(sustainedDps(w.type), burst) << w.name;
        } else {
            EXPECT_DOUBLE_EQ(sustainedDps(w.type), burst) << w.name;
        }
    }
}

TEST(WeaponTtk, SustainedSplashDpsIsBetweenZeroAndSustainedDpsForARowWithImpactAndBlast) {
    bool saw_row = false;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        if (hit.blast_hp == 0 || hit.impact_hp == 0) continue;
        saw_row = true;
        EXPECT_GT(sustainedSplashDps(w.type), 0.0) << w.name;
        EXPECT_LT(sustainedSplashDps(w.type), sustainedDps(w.type)) << w.name;
    }
    EXPECT_TRUE(saw_row);
}

TEST(WeaponTtk, SustainedSplashDpsIsZeroForASlotRowWithoutABlast) {
    bool saw_row = false;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type) || directHit(w.type)->blast_hp != 0) continue;
        saw_row = true;
        EXPECT_EQ(sustainedSplashDps(w.type), 0.0) << w.name;
    }
    EXPECT_TRUE(saw_row);
}

TEST(WeaponTtk, SustainedSplashDpsIsZeroForNonSlotRows) {
    bool saw_railgun = false;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (isSlotDamageRow(w.type)) continue;
        saw_railgun = saw_railgun || w.type == WeaponType::k_railgun;
        EXPECT_EQ(sustainedSplashDps(w.type), 0.0) << w.name;
    }
    EXPECT_TRUE(saw_railgun);
}

// The same schedule as sustainedDps, so only the per-shot damage differs, magazine or not.
TEST(WeaponTtk, SustainedSplashDpsIsTheBlastShareOfSustainedDpsOnMagazineAndPlainRows) {
    bool saw_magazine = false;
    bool saw_plain = false;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        if (hit.blast_hp == 0) continue;
        (magazineRounds(w.type) > 0 ? saw_magazine : saw_plain) = true;
        double const share = static_cast<double>(hit.blast_hp) / (hit.impact_hp + hit.blast_hp);
        EXPECT_DOUBLE_EQ(sustainedSplashDps(w.type), sustainedDps(w.type) * share) << w.name;
    }
    EXPECT_TRUE(saw_magazine);
    EXPECT_TRUE(saw_plain);
}

TEST(WeaponTtk, SustainedSplashDpsEqualsSustainedDpsOnlyWithoutAnImpact) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type) || directHit(w.type)->blast_hp == 0) continue;
        EXPECT_EQ(sustainedSplashDps(w.type) == sustainedDps(w.type),
                  directHit(w.type)->impact_hp == 0)
            << w.name;
    }
}

TEST(WeaponTtk, ShownDpsRoundsAnExactTieUp) {
    EXPECT_EQ(shownDps(562.5), 563);
    EXPECT_EQ(shownDps(587.5), 588);
}

TEST(WeaponTtk, ShownDpsRoundsToTheNearestWholeNumberAroundATie) {
    EXPECT_EQ(shownDps(562.49), 562);
    EXPECT_EQ(shownDps(562.51), 563);
    EXPECT_EQ(shownDps(0.0), 0);
}

TEST(WeaponTtk, SustainedDpsDoesNotDecreaseFromSmallToLargeWithinAFamily) {
    std::map<std::string_view, std::map<weapon::WeaponCategoryType, WeaponType>> families;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        if (w.category == weapon::WeaponCategoryType::k_side_arm) continue;
        families[w.family][w.category] = w.type;
    }
    int checked = 0;
    for (auto const& [family, sizes] : families) {
        if (sizes.size() != 3) continue;
        double const s = sustainedDps(sizes.at(weapon::WeaponCategoryType::k_small));
        double const m = sustainedDps(sizes.at(weapon::WeaponCategoryType::k_medium));
        double const l = sustainedDps(sizes.at(weapon::WeaponCategoryType::k_large));
        EXPECT_LE(s, m) << family;
        EXPECT_LE(m, l) << family;
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(WeaponTtk, HitsToKillIsTheSmallestShotCountCoveringThePool) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isModelled(w.type)) continue;
        std::int64_t const shot = shotHitpoints(w.type);
        for (suit::SuitDescription const& s : suit::k_suits) {
            std::int64_t const n = hitsToKill(w.type, s.type);
            ASSERT_GE(n, 1) << w.name;
            EXPECT_GE(n * shot, pool(s)) << w.name << " vs " << s.name;
            std::int64_t const least_removed_per_shot =
                shot - std::int64_t{2} * directHit(w.type)->pellets * s.armor_damage_reduction;
            EXPECT_LT((n - 1) * least_removed_per_shot, pool(s)) << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, HitsToKillIsTheShotCountOfTheDocumentedWalk) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isModelled(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        for (suit::SuitDescription const& s : suit::k_suits) {
            if (std::max(hit.impact_hp, hit.blast_hp) <= s.armor_damage_reduction) {
                EXPECT_EQ(hitsToKill(w.type, s.type), 0) << w.name << " vs " << s.name;
                continue;
            }
            Target target{s};
            std::int32_t shots = 0;
            while (!target.dead()) {
                ++shots;
                for (int p = 0; p < hit.pellets; ++p) target.take(hit.impact_hp);
                for (int p = 0; p < hit.pellets; ++p) target.take(hit.blast_hp);
            }
            EXPECT_EQ(hitsToKill(w.type, s.type), shots) << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, MeleeHitsToKillCountsArmorOnly) {
    for (suit::SuitDescription const& s : suit::k_suits) {
        std::int64_t const swing =
            reducedArmorDamage(meleeHitArmorDamage(WeaponType::k_sword), s.armor_damage_reduction);
        std::int64_t const n = hitsToKill(WeaponType::k_sword, s.type);
        ASSERT_GE(n, 1) << s.name;
        EXPECT_GE(n * swing, s.armor) << s.name;
        EXPECT_LT((n - 1) * swing, s.armor) << s.name;
    }
}

TEST(WeaponTtk, HitsToKillIsZeroForShockBatonAndUnmodelledRows) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (isModelled(w.type) || w.type == WeaponType::k_sword) continue;
        for (suit::SuitDescription const& s : suit::k_suits) {
            EXPECT_EQ(hitsToKill(w.type, s.type), 0) << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, HitsToKillDoesNotDecreaseFromLightToHeavy) {
    // Holds when armor does not decrease light -> medium -> heavy; checked first.
    auto const suits = suitsLightToHeavy();
    ASSERT_LE(suits[0].armor, suits[1].armor);
    ASSERT_LE(suits[1].armor, suits[2].armor);
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        for (std::size_t i = 0; i + 1 < suits.size(); ++i) {
            EXPECT_LE(hitsToKill(w.type, suits[i].type), hitsToKill(w.type, suits[i + 1].type))
                << w.name;
        }
    }
}

TEST(WeaponTtk, TimeToKillExistsExactlyForSlotRowsAndMeleeThatCanKill) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        for (suit::SuitDescription const& s : suit::k_suits) {
            EXPECT_EQ(timeToKill(w.type, s.type).has_value(),
                      hitsToKill(w.type, s.type) > 0 &&
                          (isSlotDamageRow(w.type) || w.type == WeaponType::k_sword))
                << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, ShockBatonAndRailgunHaveNoTimeOnAnySuit) {
    for (suit::SuitDescription const& s : suit::k_suits) {
        EXPECT_FALSE(timeToKill(WeaponType::k_shock_baton, s.type).has_value()) << s.name;
        EXPECT_FALSE(timeToKill(WeaponType::k_railgun, s.type).has_value()) << s.name;
    }
}

TEST(WeaponTtk, MeleeTimeIsTheSwingsAfterTheFirstTimesTheCooldownTicks) {
    std::int64_t const cooldown = ticksCovering(meleeCooldown(WeaponType::k_sword));
    for (suit::SuitDescription const& s : suit::k_suits) {
        std::int64_t const swings = hitsToKill(WeaponType::k_sword, s.type);
        ASSERT_GE(swings, 1) << s.name;
        EXPECT_EQ(nanos(*timeToKill(WeaponType::k_sword, s.type)),
                  (swings - 1) * cooldown * k_weapon_tick_ns)
            << s.name;
    }
}

TEST(WeaponTtk, OneSwingNeverKillsASuitThatTakesSeveral) {
    int several = 0;
    std::int64_t const cooldown_ns =
        ticksCovering(meleeCooldown(WeaponType::k_sword)) * k_weapon_tick_ns;
    ASSERT_GT(cooldown_ns, 0);
    for (suit::SuitDescription const& s : suit::k_suits) {
        if (hitsToKill(WeaponType::k_sword, s.type) < 2) continue;
        ++several;
        EXPECT_GE(nanos(*timeToKill(WeaponType::k_sword, s.type)), cooldown_ns) << s.name;
    }
    EXPECT_GT(several, 0);
}

TEST(WeaponTtk, MeleeTimeGrowsFromLightToHeavy) {
    auto const suits = suitsLightToHeavy();
    for (std::size_t i = 0; i + 1 < suits.size(); ++i) {
        EXPECT_LE(nanos(*timeToKill(WeaponType::k_sword, suits[i].type)),
                  nanos(*timeToKill(WeaponType::k_sword, suits[i + 1].type)))
            << suits[i].name;
    }
    EXPECT_LT(nanos(*timeToKill(WeaponType::k_sword, suits.front().type)),
              nanos(*timeToKill(WeaponType::k_sword, suits.back().type)));
}

TEST(WeaponTtk, NoMortarKillComesBeforeTheArmingTick) {
    std::int64_t const arming =
        *shotTick(WeaponType::k_mortar, 0) +
        ticksCovering(extension<weapon::Fuse>(WeaponType::k_mortar)->arm_delay);
    ASSERT_GT(arming, 0);
    for (suit::SuitDescription const& s : suit::k_suits) {
        EXPECT_GE(nanos(*timeToKill(WeaponType::k_mortar, s.type)), arming * k_weapon_tick_ns)
            << s.name;
    }
}

// Impact and blast of a mortar shell share a tick, so a kill can only fall on a shell's own tick.
TEST(WeaponTtk, MortarKillsOnTheTickOfTheKillingShellWithImpactAndBlastTogether) {
    std::int64_t const arm = ticksCovering(directHit(WeaponType::k_mortar)->impact_delay);
    for (suit::SuitDescription const& s : suit::k_suits) {
        auto const n = static_cast<std::size_t>(hitsToKill(WeaponType::k_mortar, s.type));
        ASSERT_GE(n, 1U) << s.name;
        EXPECT_EQ(nanos(*timeToKill(WeaponType::k_mortar, s.type)),
                  (*shotTick(WeaponType::k_mortar, n - 1) + arm) * k_weapon_tick_ns)
            << s.name;
    }
}

TEST(WeaponTtk, TimeToKillWithoutBlastDelayIsTheKillingShotsTick) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type) || nanos(directHit(w.type)->blast_delay) != 0) continue;
        std::int64_t const impact_ticks = ticksCovering(directHit(w.type)->impact_delay);
        for (suit::SuitDescription const& s : suit::k_suits) {
            std::size_t const n = static_cast<std::size_t>(hitsToKill(w.type, s.type));
            EXPECT_EQ(nanos(*timeToKill(w.type, s.type)),
                      (*shotTick(w.type, n - 1) + impact_ticks) * k_weapon_tick_ns)
                << w.name << " vs " << s.name;
        }
    }
}

TEST(WeaponTtk, TimeToKillWithBlastDelayLiesWithinItsBounds) {
    int checked = 0;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        if (nanos(hit.blast_delay) == 0) continue;
        ++checked;
        std::int64_t const impact_ticks = ceilTicks(hit.impact_delay);
        for (suit::SuitDescription const& s : suit::k_suits) {
            std::size_t const n = static_cast<std::size_t>(hitsToKill(w.type, s.type));
            std::int64_t const per_shot = std::int64_t{hit.pellets} * hit.impact_hp +
                                          std::int64_t{hit.pellets} * hit.blast_hp;
            auto const lower_n = static_cast<std::size_t>((pool(s) + per_shot - 1) / per_shot);
            std::int64_t const ttk = nanos(*timeToKill(w.type, s.type));
            EXPECT_GE(ttk, (*shotTick(w.type, lower_n - 1) + impact_ticks) * k_weapon_tick_ns)
                << w.name << " vs " << s.name;
            EXPECT_LE(ttk, (*shotTick(w.type, n - 1) + impact_ticks + ceilTicks(hit.blast_delay)) *
                               k_weapon_tick_ns)
                << w.name << " vs " << s.name;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(WeaponTtk, TimeToKillIsTheFirstTickOfTheDocumentedInstanceWalk) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        std::int64_t const impact_ticks = ticksCovering(hit.impact_delay);
        std::int64_t const delay = ticksCovering(hit.blast_delay);
        for (suit::SuitDescription const& s : suit::k_suits) {
            auto const n = static_cast<std::size_t>(hitsToKill(w.type, s.type));
            if (n == 0) {
                EXPECT_FALSE(timeToKill(w.type, s.type).has_value()) << w.name << " vs " << s.name;
                continue;
            }
            // Per tick the impacts, then the blasts, of every shot leaving by the walk's end: the
            // last event of the shot after the n-th.
            std::int64_t const last_tick = *shotTick(w.type, n) + impact_ticks + delay;
            std::map<std::int64_t, std::pair<int, int>> pellets_on_tick;
            for (std::size_t k = 0; *shotTick(w.type, k) + impact_ticks <= last_tick; ++k) {
                std::int64_t const tick = *shotTick(w.type, k) + impact_ticks;
                pellets_on_tick[tick].first += hit.pellets;
                if (hit.blast_hp > 0 && tick + delay <= last_tick) {
                    pellets_on_tick[tick + delay].second += hit.pellets;
                }
            }
            Target target{s};
            std::int64_t kill_tick = -1;
            for (auto const& [tick, pellets] : pellets_on_tick) {
                for (int p = 0; p < pellets.first; ++p) target.take(hit.impact_hp);
                for (int p = 0; p < pellets.second; ++p) target.take(hit.blast_hp);
                if (target.dead()) {
                    kill_tick = tick;
                    break;
                }
            }
            if (kill_tick < 0) {
                std::optional<NanosecondI64> const late = timeToKill(w.type, s.type);
                ASSERT_TRUE(late.has_value()) << w.name << " vs " << s.name;
                EXPECT_GT(nanos(*late), last_tick * k_weapon_tick_ns) << w.name << " vs " << s.name;
                continue;
            }
            ASSERT_TRUE(timeToKill(w.type, s.type).has_value()) << w.name << " vs " << s.name;
            EXPECT_EQ(nanos(*timeToKill(w.type, s.type)), kill_tick * k_weapon_tick_ns)
                << w.name << " vs " << s.name;
        }
    }
}

// One magazine of 60 shots on ticks 0..59, the next magazine from tick 1000. The 60 impacts and the
// first 30 blasts empty the shield of 960 exactly on tick 59; the remaining blasts (10, at the
// reduction of 10) demand nothing, so the 13 armor falls by 1 per impact of the next magazine, the
// 13th landing on tick 1012.
TEST(WeaponTtk, KillTickWalksPastTheReloadWhenTrailingBlastsCannotDemandArmor) {
    std::vector<std::int64_t> shot_ticks;
    for (std::int64_t tick = 0; tick < 60; ++tick) shot_ticks.push_back(tick);
    shot_ticks.push_back(1000);
    DirectHit hit;
    hit.impact_hp = 11;
    hit.blast_hp = 10;
    hit.blast_delay = NanosecondI64{30 * k_weapon_tick_ns * ns};
    hit.pellets = 1;
    EXPECT_EQ(killTick(shot_ticks, hit, 960, 13, 10), std::optional<std::int64_t>{1012});
}

TEST(WeaponTtk, KillTickIsEmptyWhenNoInstanceExceedsTheReduction) {
    std::vector<std::int64_t> const shot_ticks{0, 10};
    DirectHit hit;
    hit.impact_hp = 10;
    hit.blast_hp = 10;
    hit.pellets = 1;
    EXPECT_FALSE(killTick(shot_ticks, hit, 0, 10, 10).has_value());
    hit.impact_hp = 11;
    EXPECT_EQ(killTick(shot_ticks, hit, 0, 10, 10), std::optional<std::int64_t>{90});
}

TEST(WeaponTtk, KillTickIsEmptyWithoutAnAdvancingSchedule) {
    DirectHit hit;
    hit.impact_hp = 50;
    hit.pellets = 1;
    std::vector<std::int64_t> const single{0};
    std::vector<std::int64_t> const standing{5, 5};
    EXPECT_FALSE(killTick(single, hit, 0, 100, 0).has_value());
    EXPECT_FALSE(killTick(standing, hit, 0, 100, 0).has_value());
    hit.pellets = 0;
    std::vector<std::int64_t> const plain{0, 10};
    EXPECT_FALSE(killTick(plain, hit, 0, 100, 0).has_value());
}

TEST(WeaponTtk, KillTickDelaysImpactsAndBlastsAfterThem) {
    std::vector<std::int64_t> const shot_ticks{0, 100};
    DirectHit hit;
    hit.impact_hp = 1;
    hit.blast_hp = 99;
    hit.impact_delay = NanosecondI64{5 * k_weapon_tick_ns * ns};
    hit.blast_delay = NanosecondI64{3 * k_weapon_tick_ns * ns};
    hit.pellets = 1;
    EXPECT_EQ(killTick(shot_ticks, hit, 0, 100, 0), std::optional<std::int64_t>{8});
}

// With the real table the reductions must move results, or the walks above prove nothing the
// plain `n * shotHitpoints` rule would not.
TEST(WeaponTtk, TheSuitReductionsChangeShotCountsAndKillTimesOfRealRows) {
    int more_shots = 0;
    int later_kills = 0;
    int delayed_rows = 0;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        if (nanos(hit.blast_delay) > 0) ++delayed_rows;
        std::int64_t const shot = shotHitpoints(w.type);
        for (suit::SuitDescription const& s : suit::k_suits) {
            std::int64_t const unreduced_shots = (pool(s) + shot - 1) / shot;
            std::int64_t const n = hitsToKill(w.type, s.type);
            EXPECT_GE(n, unreduced_shots) << w.name << " vs " << s.name;
            if (n > unreduced_shots) ++more_shots;
            if (nanos(hit.blast_delay) > 0 || nanos(hit.impact_delay) > 0) continue;
            std::int64_t const unreduced_ttk =
                *shotTick(w.type, static_cast<std::size_t>(unreduced_shots) - 1) * k_weapon_tick_ns;
            EXPECT_GE(nanos(*timeToKill(w.type, s.type)), unreduced_ttk)
                << w.name << " vs " << s.name;
            if (nanos(*timeToKill(w.type, s.type)) > unreduced_ttk) ++later_kills;
        }
    }
    EXPECT_GT(more_shots, 0);
    EXPECT_GT(later_kills, 0);
    EXPECT_GT(delayed_rows, 0);
}

TEST(WeaponTtk, TimeToKillDoesNotDecreaseFromLightToHeavy) {
    auto const suits = suitsLightToHeavy();
    ASSERT_LE(suits[0].armor, suits[1].armor);
    ASSERT_LE(suits[1].armor, suits[2].armor);
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        for (std::size_t i = 0; i + 1 < suits.size(); ++i) {
            EXPECT_LE(nanos(*timeToKill(w.type, suits[i].type)),
                      nanos(*timeToKill(w.type, suits[i + 1].type)))
                << w.name;
        }
    }
}

TEST(WeaponTtk, NoDamageGapUpToTheHeavyKillReachesShieldRegenDelay) {
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (!isSlotDamageRow(w.type)) continue;
        DirectHit const hit = *directHit(w.type);
        std::int64_t const kill_tick =
            nanos(*timeToKill(w.type, suit::SuitType::k_heavy)) / k_weapon_tick_ns;
        std::vector<std::int64_t> events;
        for (std::size_t k = 0;; ++k) {
            std::int64_t const shot = *shotTick(w.type, k) + ticksCovering(hit.impact_delay);
            if (shot > kill_tick) break;
            events.push_back(shot);
            if (hit.blast_hp > 0) events.push_back(shot + ceilTicks(hit.blast_delay));
        }
        std::ranges::sort(events);
        for (std::size_t i = 0; i + 1 < events.size() && events[i + 1] <= kill_tick; ++i) {
            EXPECT_LT((events[i + 1] - events[i]) * k_weapon_tick_ns, nanos(k_shield_regen_delay))
                << w.name << " gap after tick " << events[i];
        }
    }
}

TEST(WeaponTtk, TicksCoveringRoundsUpAndClampsNonPositiveToZero) {
    EXPECT_EQ(ticksCovering(0 * ns), 0);
    EXPECT_EQ(ticksCovering(-1 * ns), 0);
    EXPECT_EQ(ticksCovering(-k_weapon_tick_ns * ns), 0);
    EXPECT_EQ(ticksCovering(1 * ns), 1);
    EXPECT_EQ(ticksCovering(k_weapon_tick_ns * ns), 1);
    EXPECT_EQ(ticksCovering((k_weapon_tick_ns + 1) * ns), 2);
    EXPECT_EQ(ticksCovering(2 * k_weapon_tick_ns * ns), 2);
}

TEST(WeaponTtk, KillHitpointsIsFullShieldPlusArmor) {
    for (suit::SuitDescription const& s : suit::k_suits) {
        EXPECT_EQ(killHitpoints(s.type), std::int64_t{k_shield_max_hitpoints} + s.armor) << s.name;
    }
}

TEST(WeaponTtk, ImpactDelayIsTheArmDelayAndBlastDelayTheStickyFuse) {
    int armed = 0;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        auto const hit = directHit(w.type);
        if (!hit) continue;
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(w.type);
        if (fuse == nullptr) {
            EXPECT_EQ(nanos(hit->impact_delay), 0) << w.name;
            EXPECT_EQ(nanos(hit->blast_delay), 0) << w.name;
            continue;
        }
        EXPECT_EQ(nanos(hit->impact_delay), nanos(fuse->arm_delay)) << w.name;
        if (nanos(fuse->arm_delay) > 0) ++armed;
        EXPECT_EQ(nanos(hit->blast_delay), w.behavior == weapon::ImpactBehavior::k_sticky
                                               ? nanos(fuse->fuse_after_impact)
                                               : 0)
            << w.name;
    }
    EXPECT_GT(armed, 0);
}

TEST(WeaponTtk, TheMortarDelaysItsImpactByArmingAndItsBlastNotAtAll) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(WeaponType::k_mortar);
    ASSERT_NE(fuse, nullptr);
    ASSERT_GT(nanos(fuse->arm_delay), 0);
    DirectHit const hit = *directHit(WeaponType::k_mortar);
    EXPECT_EQ(nanos(hit.impact_delay), nanos(fuse->arm_delay));
    EXPECT_EQ(nanos(hit.blast_delay), 0);
}

TEST(WeaponTtk, AStickyRowThatArmsAtOnceDelaysOnlyItsBlast) {
    int rows = 0;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(w.type);
        if (!isSlotDamageRow(w.type) || fuse == nullptr) continue;
        if (w.behavior != weapon::ImpactBehavior::k_sticky || nanos(fuse->arm_delay) != 0) continue;
        ++rows;
        DirectHit const hit = *directHit(w.type);
        EXPECT_EQ(nanos(hit.impact_delay), 0) << w.name;
        EXPECT_EQ(nanos(hit.blast_delay), nanos(fuse->fuse_after_impact)) << w.name;
        EXPECT_GT(nanos(hit.blast_delay), 0) << w.name;
    }
    EXPECT_GT(rows, 0);
}

TEST(WeaponTtk, MortarOneShotKillWaitsForArming) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(WeaponType::k_mortar);
    ASSERT_NE(fuse, nullptr);
    DirectHit const hit = *directHit(WeaponType::k_mortar);
    int blast_kills = 0;
    for (suit::SuitDescription const& s : suit::k_suits) {
        if (hitsToKill(WeaponType::k_mortar, s.type) != 1) continue;
        if (std::int64_t{hit.pellets} * hit.impact_hp >= killHitpoints(s.type)) continue;
        EXPECT_EQ(nanos(*timeToKill(WeaponType::k_mortar, s.type)),
                  (*shotTick(WeaponType::k_mortar, 0) + ticksCovering(fuse->arm_delay)) *
                      k_weapon_tick_ns)
            << s.name;
        ++blast_kills;
    }
    EXPECT_GT(blast_kills, 0);
}

TEST(WeaponTtk, NoShotOfAnyRowButTheMortarKillsAFreshLightInOneHit) {
    std::int64_t const light = killHitpoints(suit::SuitType::k_light);
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        if (w.type == WeaponType::k_mortar) continue;
        if (w.category == weapon::WeaponCategoryType::k_melee) continue;  // swings, not shots
        if (isModelled(w.type)) {
            EXPECT_LT(shotHitpoints(w.type), light) << w.name;
            EXPECT_GT(hitsToKill(w.type, suit::SuitType::k_light), 1) << w.name;
        } else {
            std::int64_t const shot =
                directImpactHitpoints(w.type, suit::describe(suit::SuitType::k_light).mass,
                                      Speed{w.launch_speed}) +
                std::llround(blastCentreHitpoints(w.type));
            EXPECT_LT(shot, light) << w.name;
        }
    }
}

TEST(WeaponTtk, ImpalerLFullMagazineLeavesAFreshHeavyAlive) {
    EXPECT_GT(hitsToKill(WeaponType::k_impaler_l, suit::SuitType::k_heavy),
              magazineRounds(WeaponType::k_impaler_l));
}

// Neither crossbow out-damages one plain bolt per reload, and both sit below the rating band.
TEST(WeaponTtk, CrossbowSustainedDpsStaysAtTheBoltPerReloadCeilingBelowTheRatingBand) {
    double const reload_s =
        static_cast<double>(nanos(magazineReload(WeaponType::k_impaler_xs))) * 1e-9;
    double const ceiling = shotHitpoints(WeaponType::k_impaler_xs) / reload_s;
    for (WeaponType const t : {WeaponType::k_impaler_xs, WeaponType::k_imploder_xs}) {
        weapon::WeaponDescription const& w = weapon::describe(t);
        EXPECT_GT(sustainedDps(t), 0.0) << w.name;
        EXPECT_LE(sustainedDps(t), ceiling) << w.name;
        double const target = targetDps(w.category, w.firing.profile, w.payload);
        EXPECT_LT(sustainedDps(t), target * (1.0 - k_rating_tolerance)) << w.name;
    }
}

// The shot counts are a stated contract of the armor reduction, the one literal allowed here.
TEST(WeaponTtk, DiscSTakesThreeFiveAndNineFullSplashes) {
    std::int32_t const blast = directHit(WeaponType::k_disc_launcher_s)->blast_hp;
    std::array<std::pair<suit::SuitType, int>, 3> const cases = {{{suit::SuitType::k_light, 3},
                                                                  {suit::SuitType::k_medium, 5},
                                                                  {suit::SuitType::k_heavy, 9}}};
    for (auto const& [type, expected] : cases) {
        Target target{suit::describe(type)};
        int splashes = 0;
        while (!target.dead()) {
            ++splashes;
            target.take(blast);
        }
        EXPECT_EQ(splashes, expected) << suit::describe(type).name;
    }
}

// hitsToKill/timeToKill: rows other than slot damage rows, the railgun and k_sword give 0/empty.
TEST(WeaponTtk, SpeedLanceHasNoHitsToKillAndNoTimeToKill) {
    for (suit::SuitDescription const& s : suit::k_suits) {
        EXPECT_EQ(hitsToKill(weapon::WeaponType::k_speed_lance, s.type), 0);
        EXPECT_FALSE(timeToKill(weapon::WeaponType::k_speed_lance, s.type).has_value());
    }
    EXPECT_FALSE(ratingApplies(weapon::WeaponType::k_speed_lance));
}

// direct_hit.hpp's one-shot contract: no row's direct hit at k_no_one_shot_closing_speed kills a
// fresh light (each pellet on its own).
TEST(WeaponTtk, NoRowsDirectHitAtTheContractSpeedKillsAFreshLight) {
    KilogramF64 const light = suit::describe(suit::SuitType::k_light).mass;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        EXPECT_LT(directImpactHitpoints(w.type, light, k_no_one_shot_closing_speed),
                  killHitpoints(suit::SuitType::k_light))
            << w.name;
    }
}

}  // namespace
}  // namespace unbound
