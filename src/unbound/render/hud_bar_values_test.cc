#include "src/unbound/render/hud_bar_values.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"

// hudBarFraction/hudBarLabel/armFillFraction: the `bar` element's reading, pure over PlayerState,
// exercised without ImGui/a GPU per the plan's test contract. Suit maxima are always read from
// suit.hpp's own accessors (never a literal number), per "do not test which suit has which max".
namespace unbound::render {
namespace {

// -- hudBarFraction: health/shield/energy ------------------------------------

TEST(HudBarFractionTest, HealthAtSuitsArmorMaxIsOne) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.armor = suit::describe(suit::SuitType::k_light).armor;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, HealthAtZeroIsZero) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.vitals.armor = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, HealthAtHalfSuitsArmorMaxIsOneHalf) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_health, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, HealthAboveSuitsArmorMaxClampsToOne) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.armor = suit::describe(suit::SuitType::k_light).armor * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeHealthClampsToZero) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.armor = -100;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtSuitsEnergyMaxIsOne) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.vitals.energy = suit::describe(suit::SuitType::k_medium).energy;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, EnergyAtZeroIsZero) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.vitals.energy = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtHalfSuitsEnergyMaxIsOneHalf) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_energy, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, EnergyAboveSuitsEnergyMaxClampsToOne) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.energy = suit::describe(suit::SuitType::k_light).energy * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeEnergyClampsToZero) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.energy = -50;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtKShieldMaxHitpointsIsOne) {
    PlayerState state;
    state.vitals.shield = k_shield_max_hitpoints;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, ShieldAtZeroIsZero) {
    PlayerState state;
    state.vitals.shield = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtHalfKShieldMaxHitpointsIsOneHalf) {
    PlayerState state;
    state.vitals.shield = k_shield_max_hitpoints / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_shield, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, ShieldAboveKShieldMaxHitpointsClampsToOne) {
    PlayerState state;
    state.vitals.shield = k_shield_max_hitpoints * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeShieldClampsToZero) {
    PlayerState state;
    state.vitals.shield = -10;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

// -- hudBarFraction: speed ----------------------------------------------------

TEST(HudBarFractionTest, ZeroVelocityIsZero) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, state), 0.0f);
}

// 100 m/s = 360 km/h = k_hud_speed_bar_max_kph exactly -- the bar's full point.
TEST(HudBarFractionTest, OneHundredMetersPerSecondFillsTheBar) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 1.0f, 1e-6f);
}

// 50 m/s = 180 km/h = half of k_hud_speed_bar_max_kph.
TEST(HudBarFractionTest, FiftyMetersPerSecondIsHalfTheBar) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, SpeedAboveTheMaxClampsToOne) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{200'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, state), 1.0f);
}

// A diagonal velocity uses the vector's magnitude, not any single axis: 60/80/0 m/s has magnitude
// 100 m/s (3-4-5 triangle scaled by 20), the exact full-bar speed.
TEST(HudBarFractionTest, DiagonalVelocityUsesVectorMagnitude) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{60'000 * mm / s, 80'000 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 1.0f, 1e-6f);
}

// -- hudBarFraction: arm -------------------------------------------------------

TEST(HudBarFractionTest, ArmChargingAtHalfSpinupIsOneHalf) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, ArmChargingAtFullSpinupIsOne) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmChargeBeyondSpinupClampsToOne) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns * 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmIdleWithNoCooldownIsOne) {
    PlayerState state;
    state.arm.charge_ns = 0 * ns;
    state.arm.cooldown_remaining = 0 * ns;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmCooldownAtFullFireCooldownIsZero) {
    PlayerState state;
    state.arm.charge_ns = 0 * ns;
    state.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmCooldownAtAQuarterFireCooldownIsThreeQuarters) {
    PlayerState state;
    state.arm.charge_ns = 0 * ns;
    state.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown / 4;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.75f, 1e-6f);
}

// Charging takes precedence over a nonzero cooldown reading, per armFillFraction's own \detail.
TEST(HudBarFractionTest, ChargingTakesPrecedenceOverANonzeroCooldown) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns / 2;
    state.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.5f, 1e-6f);
}

// PLAN-arm-alternatives: the reload drain reads armFireCooldownNs(snap.arm_item), not always
// weapon::describe(an arm throwable).cooldown -- the grapple's own 1.5s cycle is a different value
// from the grenade/protector throw's own cooldown every case above measures against.
TEST(HudBarFractionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(weapon::describe(weapon::WeaponType::k_grapple).cooldown,
              weapon::describe(weapon::k_default_arm_throw).cooldown)
        << "test setup: the two cooldowns must differ for this to distinguish them";

    PlayerState state;
    state.arm.item = ArmItem::k_grapple;
    state.arm.charge_ns = 0 * ns;
    state.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown / 4;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.75f, 1e-6f);
}

// -- hudBarStatName -------------------------------------------------------------

TEST(HudBarStatNameTest, EachStatNameIsItsOwnCaptionWord) {
    EXPECT_EQ(hudBarStatName(HudBarStat::k_health), "Health");
    EXPECT_EQ(hudBarStatName(HudBarStat::k_shield), "Shield");
    EXPECT_EQ(hudBarStatName(HudBarStat::k_energy), "Energy");
    EXPECT_EQ(hudBarStatName(HudBarStat::k_speed), "Speed");
    EXPECT_EQ(hudBarStatName(HudBarStat::k_arm), "Arm");
}

// -- hudBarValueText --------------------------------------------------------------

TEST(HudBarValueTextTest, HealthReadsArmorOverSuitsArmorMax) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.vitals.armor = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh),
              "250/" + std::to_string(suit::describe(suit::SuitType::k_medium).armor));
}

TEST(HudBarValueTextTest, ShieldReadsShieldOverKShieldMaxHitpoints) {
    PlayerState state;
    state.vitals.shield = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh),
              "250/" + std::to_string(k_shield_max_hitpoints));
}

TEST(HudBarValueTextTest, EnergyReadsEnergyOverSuitsEnergyMax) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.vitals.energy = 500;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "500/" + std::to_string(suit::describe(suit::SuitType::k_heavy).energy));
}

// PLAN-overcharge-visuals: overcharge no longer adds an " OC" text suffix (the yellow
// drawOverchargePulse overlay on the bar itself is the cue now) -- the reading is identical
// overcharged or not.
TEST(HudBarValueTextTest, EnergyTextIsUnaffectedByOvercharge) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.vitals.energy = 500;
    state.vitals.overcharge_remaining_ns = 1'000'000 * ns;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "500/" + std::to_string(suit::describe(suit::SuitType::k_heavy).energy));
}

TEST(HudBarValueTextTest, EnergyHasNoOCSuffixWhenNotOvercharged) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.vitals.energy = 500;
    ASSERT_EQ(state.vitals.overcharge_remaining_ns, 0 * ns);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "500/" + std::to_string(suit::describe(suit::SuitType::k_heavy).energy));
}

// None of hudBarValueText's per-stat formulas (health/shield/speed/arm) name overcharge as an
// input at all -- only energy's own \detail even mentions it (to say the reading is unaffected).
// Setting overcharge_remaining_ns must leave every other stat's text exactly as it was.
TEST(HudBarValueTextTest, EveryStatOtherThanEnergyTextIsUnaffectedByOvercharge) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.vitals.armor = 250;
    state.vitals.shield = 300;
    state.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::string const health_before =
        hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh);
    std::string const shield_before =
        hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh);
    std::string const speed_before = hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh);
    std::string const arm_before = hudBarValueText(HudBarStat::k_arm, state, SpeedUnit::k_kmh);

    state.vitals.overcharge_remaining_ns = 1'000'000 * ns;

    EXPECT_EQ(hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh), health_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh), shield_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh), speed_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, state, SpeedUnit::k_kmh), arm_before);
}

// 50 m/s = 180 km/h, rounded to a bare integer with NO unit suffix -- the unit suffix is now
// hudBarUnitCaption's own job, not hudBarValueText's.
TEST(HudBarValueTextTest, SpeedIsABareRoundedInteger) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh), "180");
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_ms), "50");
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_mph), "112");
}

// Arm's bar is a plain gauge with no discrete number -- only its hudBarStatName caption draws,
// regardless of charging/cooldown state.
TEST(HudBarValueTextTest, ArmIsAlwaysEmpty) {
    PlayerState charging;
    charging.arm.charge_ns = k_arm_spinup_ns / 2;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, charging, SpeedUnit::k_kmh), "");

    PlayerState cooling;
    cooling.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown / 2;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, cooling, SpeedUnit::k_kmh), "");
}

// -- hudBarUnitCaption -----------------------------------------------------------

TEST(HudBarUnitCaptionTest, SpeedReadsTheUnitsOwnCaption) {
    EXPECT_EQ(hudBarUnitCaption(HudBarStat::k_speed, SpeedUnit::k_kmh), "km/h");
    EXPECT_EQ(hudBarUnitCaption(HudBarStat::k_speed, SpeedUnit::k_ms), "m/s");
    EXPECT_EQ(hudBarUnitCaption(HudBarStat::k_speed, SpeedUnit::k_mph), "mph");
}

TEST(HudBarUnitCaptionTest, EveryOtherStatIsEmptyRegardlessOfUnit) {
    for (HudBarStat const stat :
         {HudBarStat::k_health, HudBarStat::k_shield, HudBarStat::k_energy, HudBarStat::k_arm}) {
        EXPECT_EQ(hudBarUnitCaption(stat, SpeedUnit::k_kmh), "");
        EXPECT_EQ(hudBarUnitCaption(stat, SpeedUnit::k_mph), "");
    }
}

// -- hudBarLabel ---------------------------------------------------------------

TEST(HudBarLabelTest, HealthLabelReadsArmorAndSuitsArmorMax) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.armor = 250;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_health, state, SpeedUnit::k_kmh),
              "Health 250/" + std::to_string(suit::describe(suit::SuitType::k_light).armor));
}

TEST(HudBarLabelTest, ShieldLabelReadsShieldAndKShieldMaxHitpoints) {
    PlayerState state;
    state.vitals.shield = 250;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_shield, state, SpeedUnit::k_kmh),
              "Shield 250/" + std::to_string(k_shield_max_hitpoints));
}

TEST(HudBarLabelTest, EnergyLabelReadsEnergyAndSuitsEnergyMax) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.energy = 500;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "Energy 500/" + std::to_string(suit::describe(suit::SuitType::k_light).energy));
}

// 50 m/s = 180 km/h, rounded to an integer, plus the unit's own caption -- matches the fraction
// test's own conversion.
TEST(HudBarLabelTest, SpeedLabelIsRoundedIntegerPlusUnitCaption) {
    PlayerState state;
    state.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarLabel(HudBarStat::k_speed, state, SpeedUnit::k_kmh), "Speed 180 km/h");
    EXPECT_EQ(hudBarLabel(HudBarStat::k_speed, state, SpeedUnit::k_ms), "Speed 50 m/s");
}

TEST(HudBarLabelTest, ArmLabelIsAlwaysArmRegardlessOfState) {
    PlayerState charging;
    charging.arm.charge_ns = k_arm_spinup_ns / 3;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, charging, SpeedUnit::k_kmh), "Arm");

    PlayerState cooling;
    cooling.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown / 2;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, cooling, SpeedUnit::k_kmh), "Arm");
}

// hudBarLabel composes hudBarStatName, hudBarValueText and hudBarUnitCaption, joined by single
// spaces with empty parts skipped -- health/shield/energy have no unit caption (hudBarUnitCaption
// is empty), so their composition collapses to "name value" exactly as before.
TEST(HudBarLabelTest, ComposesStatNameValueTextAndUnitCaptionWithSpaces) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.vitals.armor = 111;
    state.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (HudBarStat const stat :
         {HudBarStat::k_health, HudBarStat::k_shield, HudBarStat::k_energy, HudBarStat::k_speed}) {
        std::string expected = hudBarStatName(stat);
        std::string const value = hudBarValueText(stat, state, SpeedUnit::k_kmh);
        if (!value.empty()) expected += " " + value;
        std::string const unit_caption = hudBarUnitCaption(stat, SpeedUnit::k_kmh);
        if (!unit_caption.empty()) expected += " " + unit_caption;
        EXPECT_EQ(hudBarLabel(stat, state, SpeedUnit::k_kmh), expected);
    }
}

// Arm is the one stat whose value text is empty -- hudBarLabel then falls back to just the name,
// not "Arm " with a trailing space.
TEST(HudBarLabelTest, ArmLabelIsJustTheStatNameWhenTheValueTextIsEmpty) {
    PlayerState const state;
    ASSERT_TRUE(hudBarValueText(HudBarStat::k_arm, state, SpeedUnit::k_kmh).empty());
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, state, SpeedUnit::k_kmh),
              hudBarStatName(HudBarStat::k_arm));
}

// -- armFillFraction (standalone; mirrors the k_arm cases above through the dedicated symbol) ----

TEST(ArmFillFractionTest, ChargeBeyondSpinupClampsToOne) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns * 3;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, HalfSpinupIsOneHalf) {
    PlayerState state;
    state.arm.charge_ns = k_arm_spinup_ns / 2;
    EXPECT_NEAR(armFillFraction(state), 0.5f, 1e-6f);
}

TEST(ArmFillFractionTest, IdleWithNoCooldownIsOne) {
    PlayerState state;
    state.arm.charge_ns = 0 * ns;
    state.arm.cooldown_remaining = 0 * ns;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, GrappleCooldownAtAQuarterOfItsOwnFireCooldownIsThreeQuarters) {
    PlayerState state;
    state.arm.item = ArmItem::k_grapple;
    state.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown / 4;
    EXPECT_NEAR(armFillFraction(state), 0.75f, 1e-6f);
}

// -- weaponRowFill / weaponRowMagazineText (PLAN-impaler) ---------------------

TEST(WeaponRowFillTest, MagazineWeaponReloadingAtHalfIsOneHalf) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.slots.magazine_reload_remaining[slot] =
        magazineReload(weapon::WeaponType::k_impaler_m) / 2;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.5f, 1e-6f);
}

TEST(WeaponRowFillTest, MagazineWeaponNotReloadingIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.slots.magazine_reload_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, slot), 1.0f, 1e-6f);
}

// A magazine weapon's bar never reflects the burst interval itself -- mid-burst (cooldown
// ticking, no reload running) still reads a full bar.
TEST(WeaponRowFillTest, MagazineWeaponMidBurstWithNoReloadRunningIsStillOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_impaler_m).cooldown / 2;
    state.slots.magazine_reload_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, slot), 1.0f, 1e-6f);
}

// PLAN-night4-weapon-pips-pistol-magazine: the pistol gained a magazine, so k_chaingun_s (still a
// plain cooldown weapon) is the non-magazine exemplar here instead.
TEST(WeaponRowFillTest, NonMagazineWeaponReadsTheOrdinaryCooldownFraction) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, NonMagazineWeaponAtZeroCooldownIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.slots.cooldown_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, slot), 1.0f, 1e-6f);
}

// PLAN-weapon-readiness: the current chaingun's spin is not part of its bar (it is the grey
// not-ready overlay); the bar reads the cooldown rule whatever the spin.

TEST(WeaponRowFillTest, CurrentChaingunHalfSpunReadsItsCooldownFill) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_m;
    state.slots.current = slot;
    state.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    state.slots.spin_rising = true;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_m).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
    state.slots.spin_rising = false;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, CurrentChaingunAtRestFallsBackToTheCooldownRule) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.slots.current = slot;
    state.slots.spin_ns = 0 * ns;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ANonCurrentChaingunIgnoresTheSpin) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    std::uint8_t const other = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.loadout.weapons[other] = weapon::WeaponType::k_chaingun_m;
    state.slots.current = other;
    state.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ACurrentWeaponWithoutSpinupIgnoresAStraySpin) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.loadout.weapons[slot] = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weaponSpinup(weapon::WeaponType::k_disc_launcher_s), 0 * ns);
    ASSERT_FALSE(hasMagazine(weapon::WeaponType::k_disc_launcher_s));
    state.slots.current = slot;
    state.slots.spin_ns = 100'000'000 * ns;
    state.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_disc_launcher_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, slot), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ChaingunMidSpinWithNoCooldownIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_m;
    state.slots.current = slot;
    state.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    state.slots.spin_rising = true;
    EXPECT_FLOAT_EQ(weaponRowFill(state, slot), 1.0f);
}

// -- weaponRowReadiness (PLAN-weapon-readiness) --------------------------------

constexpr std::uint8_t k_readiness_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr TickPoint k_readiness_t0 = tickFromNanos(1'000'000'000);

PlayerState currentChaingun(NanosecondI64 spin) {
    PlayerState state;
    state.loadout.weapons[k_readiness_slot] = weapon::WeaponType::k_chaingun_m;
    state.slots.current = k_readiness_slot;
    state.slots.spin_ns = spin;
    state.slots.spin_rising = true;
    return state;
}

TEST(WeaponRowReadinessTest, CurrentChaingunAtRestIsFullyNotReady) {
    std::optional<float> const r = weaponRowReadiness(currentChaingun(0 * ns), k_readiness_slot);
    ASSERT_TRUE(r.has_value());
    EXPECT_FLOAT_EQ(*r, 0.0f);
}

TEST(WeaponRowReadinessTest, CurrentChaingunMidSpinReadsTheSpinFraction) {
    std::optional<float> const r = weaponRowReadiness(
        currentChaingun(weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2), k_readiness_slot);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, 0.5f, 1e-6f);
}

TEST(WeaponRowReadinessTest, ASpunUpChaingunHasNoOverlay) {
    PlayerState const state = currentChaingun(weaponSpinup(weapon::WeaponType::k_chaingun_m));
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

TEST(WeaponRowReadinessTest, ANonCurrentChaingunHasNoOverlay) {
    PlayerState state = currentChaingun(0 * ns);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[state.slots.current] = weapon::WeaponType::k_pistol;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

TEST(WeaponRowReadinessTest, ACurrentWeaponWithoutSpinupHasNoOverlay) {
    PlayerState state;
    state.loadout.weapons[k_readiness_slot] = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weaponSpinup(weapon::WeaponType::k_disc_launcher_s), 0 * ns);
    state.slots.current = k_readiness_slot;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

TEST(WeaponRowReadinessTest, AnOrdinaryDrawMidSwitchHasNoOverlay) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    state.loadout.weapons[k_readiness_slot] = weapon::WeaponType::k_disc_launcher_s;
    state.slots.current = k_readiness_slot;
    state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.switched_at = k_readiness_t0;
    state.slots.cooldown_remaining[k_readiness_slot] =
        suit::describe(suit::SuitType::k_medium).slot_switch_duration / 2;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

// -- armRowReadiness (PLAN-weapon-readiness) -----------------------------------

PlayerState armSlotRailgun(bool current) {
    PlayerState state;
    state.arm.item = ArmItem::k_weapon;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.current = current ? static_cast<std::uint8_t>(InventorySlot::k_arm)
                                  : static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.switched_at = k_readiness_t0;
    return state;
}

TEST(ArmRowReadinessTest, ArmSlotMidDrawReadsTheDrawFraction) {
    PlayerState const state = armSlotRailgun(true);
    std::optional<float> const start = armRowReadiness(state, k_readiness_t0);
    ASSERT_TRUE(start.has_value());
    EXPECT_FLOAT_EQ(*start, 0.0f);
    std::optional<float> const half =
        armRowReadiness(state, k_readiness_t0 + k_robot_arm_draw_duration / 2);
    ASSERT_TRUE(half.has_value());
    EXPECT_NEAR(*half, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, ArmSlotAfterTheDrawHasNoOverlay) {
    PlayerState const state = armSlotRailgun(true);
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0 + k_robot_arm_draw_duration).has_value());
}

TEST(ArmRowReadinessTest, ArmSlotNotCurrentHasNoOverlay) {
    PlayerState const state = armSlotRailgun(false);
    EXPECT_FALSE(
        armRowReadiness(state, k_readiness_t0 + k_robot_arm_draw_duration / 2).has_value());
}

TEST(ArmRowReadinessTest, GrenadeHalfChargedReadsOneHalf) {
    PlayerState state;
    state.arm.item = ArmItem::k_grenade;
    state.arm.charge_ns = armSpinupNs(ArmItem::k_grenade) / 2;
    std::optional<float> const r = armRowReadiness(state, k_readiness_t0);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, GrenadeChargedToOrPastTheSpinupHasNoOverlay) {
    PlayerState state;
    state.arm.item = ArmItem::k_grenade;
    state.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
    state.arm.charge_ns = armSpinupNs(ArmItem::k_grenade) * 2;
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
}

TEST(ArmRowReadinessTest, GrappleHalfChargedReadsOneHalf) {
    PlayerState state;
    state.arm.item = ArmItem::k_grapple;
    state.arm.charge_ns = armSpinupNs(ArmItem::k_grapple) / 2;
    std::optional<float> const r = armRowReadiness(state, k_readiness_t0);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, AnIdleArmHasNoOverlay) {
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_grapple}) {
        PlayerState state;
        state.arm.item = item;
        EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
    }
}

TEST(WeaponRowMagazineTextTest, MagazineWeaponReadsRoundsOverMagazine) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.slots.magazine_rounds[slot] = 2;
    EXPECT_EQ(weaponRowMagazineText(state, slot),
              "2/" + std::to_string(magazineRounds(weapon::WeaponType::k_impaler_m)));
}

// PLAN-night4-weapon-pips-pistol-magazine: the pistol gained a magazine, so k_chaingun_s (still a
// plain cooldown weapon) is the non-magazine exemplar here instead.
TEST(WeaponRowMagazineTextTest, NonMagazineWeaponIsEmpty) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(weaponRowMagazineText(state, slot), "");
}

// -- Smoke: the path drawHudLayout takes for a `bar`, minus ImGui --------------

TEST(HudBarValuesSmokeTest, DefaultLayoutsStatusBarsReadInRangeNonEmptyLabels) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    ASSERT_TRUE(layout.errors.empty());
    PlayerState const state;  // default-constructed snapshot
    int checked = 0;
    for (HudElement const& e : layout.elements) {
        if (e.type != HudElementType::k_bar) continue;
        if (e.stat != HudBarStat::k_health && e.stat != HudBarStat::k_shield &&
            e.stat != HudBarStat::k_energy) {
            continue;
        }
        float const fraction = hudBarFraction(e.stat, state);
        EXPECT_GE(fraction, 0.0f);
        EXPECT_LE(fraction, 1.0f);
        EXPECT_FALSE(hudBarLabel(e.stat, state, SpeedUnit::k_kmh).empty());
        ++checked;
    }
    EXPECT_EQ(checked, 3);
}

// -- armPipColor -------------------------------------------------------------------------------

// k_grenade: the thrown weapon's payload colour, white when the payload has none -- for every
// arm-throwable weapon in the table.
TEST(ArmPipColorTest, GrenadeWearsThePayloadColourOrWhiteForEveryArmThrowable) {
    int checked = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (!weapon::isArmThrowable(w)) continue;
        Color const expected =
            weapon::describe(weapon::payload(w)).color.value_or(Color{255, 255, 255, 255});
        EXPECT_EQ(armPipColor(ArmItem::k_grenade, w), expected) << i;
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(ArmPipColorTest, WeaponArmWearsTheRailgunColour) {
    EXPECT_EQ(armPipColor(ArmItem::k_weapon, weapon::k_default_arm_throw),
              weapon::color(weapon::WeaponType::k_railgun));
}

TEST(ArmPipColorTest, GrappleArmWearsTheGrappleColour) {
    EXPECT_EQ(armPipColor(ArmItem::k_grapple, weapon::k_default_arm_throw),
              weapon::color(weapon::WeaponType::k_grapple));
}

TEST(ArmPipColorTest, ProtectorAndFlagWearTheDefaultThrowColour) {
    for (ArmItem item : {ArmItem::k_protector_turret, ArmItem::k_flag}) {
        EXPECT_EQ(armPipColor(item, weapon::k_default_arm_throw),
                  weapon::color(weapon::k_default_arm_throw));
    }
}

// arm_weapon is read only for k_grenade: any other item ignores it.
TEST(ArmPipColorTest, NonGrenadeItemsIgnoreTheArmWeapon) {
    for (ArmItem item :
         {ArmItem::k_protector_turret, ArmItem::k_weapon, ArmItem::k_grapple, ArmItem::k_flag}) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (!weapon::isArmThrowable(w)) continue;
            EXPECT_EQ(armPipColor(item, w), armPipColor(item, weapon::k_default_arm_throw))
                << static_cast<int>(item) << " " << i;
        }
    }
}

// -- dashMarkerFractions ---------------------------------------------------------------------

TEST(DashMarkerFractionsTest, OneMarkerPerAffordableDashAtKCostOverEnergyForEverySuit) {
    for (std::size_t s = 0; s < static_cast<std::size_t>(suit::SuitType::k_count); ++s) {
        auto const t = static_cast<suit::SuitType>(s);
        auto const energy = suit::describe(t).energy;
        auto const cost = suit::describe(t).dash_energy_cost;
        std::vector<float> const marks = dashMarkerFractions(t);
        ASSERT_EQ(marks.size(), static_cast<std::size_t>(energy / cost)) << s;
        ASSERT_FALSE(marks.empty()) << s;
        for (std::size_t k = 0; k < marks.size(); ++k) {
            float const expected = static_cast<float>((k + 1) * static_cast<std::size_t>(cost)) /
                                   static_cast<float>(energy);
            EXPECT_FLOAT_EQ(marks[k], expected) << s << " k=" << k + 1;
            EXPECT_GT(marks[k], 0.0f);
            EXPECT_LE(marks[k], 1.0f);
            if (k > 0) EXPECT_GT(marks[k], marks[k - 1]);
        }
        EXPECT_EQ(marks.back() == 1.0f, energy % cost == 0) << s;
    }
}

// -- weaponRowName: the dumb-fire cue on the large carrier's row -------------

// A heavy with a medium weapon in position 3 and a mortar in position 4; which slot is the large
// carrier is read from carrierClass, never assumed.
PlayerState heavyWithMortar() {
    PlayerState p;
    p.suit_type = suit::SuitType::k_heavy;
    for (std::size_t i = 0; i < p.loadout.weapons.size(); ++i) {
        p.loadout.weapons[i] = weapon::WeaponType::k_none;
    }
    p.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    p.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    p.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    return p;
}

std::string plainName(PlayerState const& p, InventorySlot slot) {
    return std::string{weapon::displayName(p.loadout.weapons[static_cast<std::size_t>(slot)])};
}

TEST(WeaponRowNameTest, WithoutTheLatchEveryRowIsTheDisplayName) {
    PlayerState const p = heavyWithMortar();
    for (InventorySlot const s : {InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        EXPECT_EQ(weaponRowName(p, static_cast<std::uint8_t>(s)), plainName(p, s));
    }
}

TEST(WeaponRowNameTest, TheLatchMarksOnlyTheLargeCarriersRowCurrentOrNot) {
    PlayerState p = heavyWithMortar();
    p.look.large_laser_off = true;
    ASSERT_EQ(carrierClass(p.suit_type, p.loadout.weapons, InventorySlot::k_weapon_4),
              weapon::WeaponCategoryType::k_large);
    ASSERT_NE(carrierClass(p.suit_type, p.loadout.weapons, InventorySlot::k_weapon_3),
              weapon::WeaponCategoryType::k_large);
    for (InventorySlot const current : {InventorySlot::k_weapon_4, InventorySlot::k_weapon_3}) {
        p.slots.current = static_cast<std::uint8_t>(current);
        EXPECT_EQ(weaponRowName(p, static_cast<std::uint8_t>(InventorySlot::k_weapon_4)),
                  plainName(p, InventorySlot::k_weapon_4) + " (dumb fire)");
        EXPECT_EQ(weaponRowName(p, static_cast<std::uint8_t>(InventorySlot::k_weapon_3)),
                  plainName(p, InventorySlot::k_weapon_3));
    }
}

}  // namespace
}  // namespace unbound::render
