/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_bar_values.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"

// hudBarFraction/hudBarLabel/armFillFraction: the `bar` element's reading, pure over PlayerState,
// exercised without ImGui/a GPU. Suit maxima are always read from suit.hpp's own accessors (never a
// literal number): which suit has which max is not tested here.
namespace unbound::render {
namespace {

// -- hudBarFraction: health/shield/energy ------------------------------------

TEST(HudBarFractionTest, HealthAtSuitsArmorMaxIsOne) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.armor = suit::describe(suit::SuitType::k_light).armor;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, HealthAtZeroIsZero) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.vitals.armor = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, HealthAtHalfSuitsArmorMaxIsOneHalf) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_health, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, HealthAboveSuitsArmorMaxClampsToOne) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.armor = suit::describe(suit::SuitType::k_light).armor * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeHealthClampsToZero) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.armor = -100;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtSuitsEnergyMaxIsOne) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_medium).energy;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, EnergyAtZeroIsZero) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.vitals.energy = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtHalfSuitsEnergyMaxIsOneHalf) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_energy, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, EnergyAboveSuitsEnergyMaxClampsToOne) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeEnergyClampsToZero) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.energy = -50;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtKShieldMaxHitpointsIsOne) {
    PlayerState state;
    state.live.vitals.shield = k_shield_max_hitpoints;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, ShieldAtZeroIsZero) {
    PlayerState state;
    state.live.vitals.shield = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtHalfKShieldMaxHitpointsIsOneHalf) {
    PlayerState state;
    state.live.vitals.shield = k_shield_max_hitpoints / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_shield, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, ShieldAboveKShieldMaxHitpointsClampsToOne) {
    PlayerState state;
    state.live.vitals.shield = k_shield_max_hitpoints * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeShieldClampsToZero) {
    PlayerState state;
    state.live.vitals.shield = -10;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

// -- hudBarFraction: speed ----------------------------------------------------

TEST(HudBarFractionTest, ZeroVelocityIsZero) {
    PlayerState state;
    state.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, state), 0.0f);
}

// The speed that fills the bar, in whole mm/s: k_hud_speed_bar_max_kph through speedInUnit's own
// km/h conversion.
std::int64_t fullBarMmPerS() {
    return std::llround(k_hud_speed_bar_max_kph / speedInUnit(1.0, SpeedUnit::k_kmh));
}

PlayerState movingAt(std::int64_t vx_mm_per_s, std::int64_t vy_mm_per_s) {
    PlayerState state;
    state.live.body.velocity =
        Vec3<ExactSpeed>{vx_mm_per_s * mm / s, vy_mm_per_s * mm / s, 0 * mm / s};
    return state;
}

TEST(HudBarFractionTest, TheBarsMaximumSpeedFillsTheBar) {
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, movingAt(fullBarMmPerS(), 0)), 1.0f, 1e-5f);
}

TEST(HudBarFractionTest, HalfTheBarsMaximumSpeedIsHalfTheBar) {
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, movingAt(fullBarMmPerS() / 2, 0)), 0.5f, 1e-5f);
}

TEST(HudBarFractionTest, SpeedAboveTheMaxClampsToOne) {
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, movingAt(2 * fullBarMmPerS(), 0)), 1.0f);
}

// A diagonal velocity uses the vector's magnitude, not any single axis: a 3-4-5 triangle whose
// hypotenuse is the full-bar speed fills the bar.
TEST(HudBarFractionTest, DiagonalVelocityUsesVectorMagnitude) {
    std::int64_t const full = fullBarMmPerS();
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, movingAt(3 * full / 5, 4 * full / 5)), 1.0f,
                1e-4f);
}

// -- armFillFraction --------------------------------------------------------------

TEST(ArmFillFractionTest, ArmChargingAtHalfSpinupIsOneHalf) {
    PlayerState state;
    state.live.arm.charge_ns = k_arm_spinup_ns / 2;
    EXPECT_NEAR(armFillFraction(state), 0.5f, 1e-6f);
}

TEST(ArmFillFractionTest, ArmChargingAtFullSpinupIsOne) {
    PlayerState state;
    state.live.arm.charge_ns = k_arm_spinup_ns;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, ArmChargeBeyondSpinupClampsToOne) {
    PlayerState state;
    state.live.arm.charge_ns = k_arm_spinup_ns * 2;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, ArmIdleWithNoCooldownIsOne) {
    PlayerState state;
    state.live.arm.charge_ns = 0 * ns;
    state.live.arm.cooldown_remaining = 0 * ns;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, ArmCooldownAtFullFireCooldownIsZero) {
    PlayerState state;
    state.live.arm.charge_ns = 0 * ns;
    state.live.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_NEAR(armFillFraction(state), 0.0f, 1e-6f);
}

TEST(ArmFillFractionTest, ArmCooldownAtAQuarterFireCooldownIsThreeQuarters) {
    PlayerState state;
    state.live.arm.charge_ns = 0 * ns;
    state.live.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown / 4;
    EXPECT_NEAR(armFillFraction(state), 0.75f, 1e-6f);
}

// Charging takes precedence over a nonzero cooldown reading, per its own \detail.
TEST(ArmFillFractionTest, ChargingTakesPrecedenceOverANonzeroCooldown) {
    PlayerState state;
    state.live.arm.charge_ns = k_arm_spinup_ns / 2;
    state.live.arm.cooldown_remaining = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_NEAR(armFillFraction(state), 0.5f, 1e-6f);
}

// The reload drain reads armFireCooldownNs(snap.arm_item), not always weapon::describe(an arm
// throwable).cooldown -- the grapple's own 1.5s cycle is a different value from the
// grenade/protector throw's own cooldown every case above measures against.
TEST(ArmFillFractionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(weapon::describe(weapon::WeaponType::k_grapple).cooldown,
              weapon::describe(weapon::k_default_arm_throw).cooldown)
        << "test setup: the two cooldowns must differ for this to distinguish them";

    PlayerState state;
    state.live.arm.item = ArmItem::k_grapple;
    state.live.arm.charge_ns = 0 * ns;
    state.live.arm.cooldown_remaining =
        weapon::describe(weapon::WeaponType::k_grapple).cooldown / 4;
    EXPECT_NEAR(armFillFraction(state), 0.75f, 1e-6f);
}

// hudBarFraction's arm bar is armFillFraction, whatever the arm is doing.
TEST(HudBarFractionTest, ArmIsArmFillFraction) {
    PlayerState charging;
    charging.live.arm.charge_ns = k_arm_spinup_ns / 3;
    PlayerState cooling;
    cooling.live.arm.cooldown_remaining =
        weapon::describe(weapon::k_default_arm_throw).cooldown / 3;
    PlayerState grappling;
    grappling.live.arm.item = ArmItem::k_grapple;
    grappling.live.arm.cooldown_remaining =
        weapon::describe(weapon::WeaponType::k_grapple).cooldown / 3;
    for (PlayerState const& state : {PlayerState{}, charging, cooling, grappling}) {
        EXPECT_EQ(hudBarFraction(HudBarStat::k_arm, state), armFillFraction(state));
    }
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
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.vitals.armor = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh),
              "250/" + std::to_string(suit::describe(suit::SuitType::k_medium).armor));
}

TEST(HudBarValueTextTest, ShieldReadsShieldOverKShieldMaxHitpoints) {
    PlayerState state;
    state.live.vitals.shield = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh),
              "250/" + std::to_string(k_shield_max_hitpoints));
}

TEST(HudBarValueTextTest, EnergyReadsEnergyOverSuitsEnergyMax) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.vitals.energy = 500;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "500/" + std::to_string(suit::describe(suit::SuitType::k_heavy).energy));
}

// Overcharge adds no " OC" text suffix (the yellow drawOverchargePulse overlay on the bar itself is
// the cue) -- the reading is identical overcharged or not.
TEST(HudBarValueTextTest, EnergyTextIsUnaffectedByOvercharge) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.vitals.energy = 500;
    state.live.vitals.overcharge_remaining_ns = 1'000'000 * ns;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state, SpeedUnit::k_kmh),
              "500/" + std::to_string(suit::describe(suit::SuitType::k_heavy).energy));
}

// None of hudBarValueText's per-stat formulas (health/shield/speed/arm) name overcharge as an
// input at all -- only energy's own \detail even mentions it (to say the reading is unaffected).
// Setting overcharge_remaining_ns must leave every other stat's text exactly as it was.
TEST(HudBarValueTextTest, EveryStatOtherThanEnergyTextIsUnaffectedByOvercharge) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.vitals.armor = 250;
    state.live.vitals.shield = 300;
    state.live.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::string const health_before =
        hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh);
    std::string const shield_before =
        hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh);
    std::string const speed_before = hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh);
    std::string const arm_before = hudBarValueText(HudBarStat::k_arm, state, SpeedUnit::k_kmh);

    state.live.vitals.overcharge_remaining_ns = 1'000'000 * ns;

    EXPECT_EQ(hudBarValueText(HudBarStat::k_health, state, SpeedUnit::k_kmh), health_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_shield, state, SpeedUnit::k_kmh), shield_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh), speed_before);
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, state, SpeedUnit::k_kmh), arm_before);
}

// 50 m/s = 180 km/h, rounded to a bare integer with NO unit suffix -- the unit suffix is now
// hudBarUnitCaption's own job, not hudBarValueText's.
TEST(HudBarValueTextTest, SpeedIsABareRoundedInteger) {
    PlayerState state;
    state.live.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_kmh), "180");
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_ms), "50");
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state, SpeedUnit::k_mph), "112");
}

// Arm's bar is a plain gauge with no discrete number -- only its hudBarStatName caption draws,
// regardless of charging/cooldown state.
TEST(HudBarValueTextTest, ArmIsAlwaysEmpty) {
    PlayerState charging;
    charging.live.arm.charge_ns = k_arm_spinup_ns / 2;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, charging, SpeedUnit::k_kmh), "");

    PlayerState cooling;
    cooling.live.arm.cooldown_remaining =
        weapon::describe(weapon::k_default_arm_throw).cooldown / 2;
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

// 50 m/s = 180 km/h, rounded to an integer, plus the unit's own caption.
TEST(HudBarLabelTest, SpeedLabelIsRoundedIntegerPlusUnitCaption) {
    PlayerState state;
    state.live.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarLabel(HudBarStat::k_speed, state, SpeedUnit::k_kmh), "Speed 180 km/h");
    EXPECT_EQ(hudBarLabel(HudBarStat::k_speed, state, SpeedUnit::k_ms), "Speed 50 m/s");
}

TEST(HudBarLabelTest, ArmLabelIsAlwaysArmRegardlessOfState) {
    PlayerState charging;
    charging.live.arm.charge_ns = k_arm_spinup_ns / 3;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, charging, SpeedUnit::k_kmh), "Arm");

    PlayerState cooling;
    cooling.live.arm.cooldown_remaining =
        weapon::describe(weapon::k_default_arm_throw).cooldown / 2;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, cooling, SpeedUnit::k_kmh), "Arm");
}

// hudBarLabel composes hudBarStatName, hudBarValueText and hudBarUnitCaption, joined by single
// spaces with empty parts skipped -- health/shield/energy have no unit caption (hudBarUnitCaption
// is empty), so their composition collapses to "name value" exactly as before.
TEST(HudBarLabelTest, ComposesStatNameValueTextAndUnitCaptionWithSpaces) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.vitals.armor = 111;
    state.live.body.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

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

// -- weaponRowFill / weaponRowMagazineText ---------------------

TEST(WeaponRowFillTest, MagazineWeaponReloadingAtHalfIsOneHalf) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.live.slots.magazine_reload_remaining[slot] =
        magazineReload(weapon::WeaponType::k_impaler_m) / 2;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.5f, 1e-6f);
}

TEST(WeaponRowFillTest, MagazineWeaponNotReloadingIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.live.slots.magazine_reload_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 1.0f, 1e-6f);
}

// A magazine weapon's bar never reflects the burst interval itself -- mid-burst (cooldown
// ticking, no reload running) still reads a full bar.
TEST(WeaponRowFillTest, MagazineWeaponMidBurstWithNoReloadRunningIsStillOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_impaler_m).cooldown / 2;
    state.live.slots.magazine_reload_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 1.0f, 1e-6f);
}

// The pistol has a magazine, so k_chaingun_s (a plain cooldown weapon) is the non-magazine
// exemplar here.
TEST(WeaponRowFillTest, NonMagazineWeaponReadsTheOrdinaryCooldownFraction) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, NonMagazineWeaponAtZeroCooldownIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.live.slots.cooldown_remaining[slot] = 0 * ns;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 1.0f, 1e-6f);
}

// The current chaingun's spin is not part of its bar (it is the grey not-ready overlay); the bar
// reads the cooldown rule whatever the spin.

TEST(WeaponRowFillTest, CurrentChaingunHalfSpunReadsItsCooldownFill) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_m;
    state.live.slots.current = slot;
    state.live.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_m).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, CurrentChaingunAtRestFallsBackToTheCooldownRule) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.live.slots.current = slot;
    state.live.slots.spin_ns = 0 * ns;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ANonCurrentChaingunIgnoresTheSpin) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    std::uint8_t const other = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    state.spawn.loadout.weapons[other] = weapon::WeaponType::k_chaingun_m;
    state.live.slots.current = other;
    state.live.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ACurrentWeaponWithoutSpinupIgnoresAStraySpin) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weaponSpinup(weapon::WeaponType::k_disc_launcher_s), 0 * ns);
    ASSERT_FALSE(hasMagazine(weapon::WeaponType::k_disc_launcher_s));
    state.live.slots.current = slot;
    state.live.slots.spin_ns = 100'000'000 * ns;
    state.live.slots.cooldown_remaining[slot] =
        weapon::describe(weapon::WeaponType::k_disc_launcher_s).cooldown / 4;
    EXPECT_NEAR(weaponRowFill(state, static_cast<InventorySlot>(slot)), 0.75f, 1e-6f);
}

TEST(WeaponRowFillTest, ChaingunMidSpinWithNoCooldownIsOne) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_m;
    state.live.slots.current = slot;
    state.live.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_m) / 2;
    EXPECT_FLOAT_EQ(weaponRowFill(state, static_cast<InventorySlot>(slot)), 1.0f);
}

// -- weaponRowReadiness --------------------------------

constexpr InventorySlot k_readiness_slot = InventorySlot::k_weapon_2;
constexpr auto k_readiness_index = static_cast<std::uint8_t>(k_readiness_slot);
constexpr TickPoint k_readiness_t0 = tickFromNanos(1'000'000'000);

PlayerState currentChaingun(NanosecondI64 spin) {
    PlayerState state;
    state.spawn.loadout.weapons[k_readiness_index] = weapon::WeaponType::k_chaingun_m;
    state.live.slots.current = k_readiness_index;
    state.live.slots.spin_ns = spin;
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
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[state.live.slots.current] = weapon::WeaponType::k_pistol;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

TEST(WeaponRowReadinessTest, ACurrentWeaponWithoutSpinupHasNoOverlay) {
    PlayerState state;
    state.spawn.loadout.weapons[k_readiness_index] = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weaponSpinup(weapon::WeaponType::k_disc_launcher_s), 0 * ns);
    state.live.slots.current = k_readiness_index;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

TEST(WeaponRowReadinessTest, AnOrdinaryDrawMidSwitchHasNoOverlay) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.spawn.loadout.weapons[k_readiness_index] = weapon::WeaponType::k_disc_launcher_s;
    state.live.slots.current = k_readiness_index;
    state.live.slots.switched_at = k_readiness_t0;
    state.live.slots.cooldown_remaining[k_readiness_index] =
        suit::describe(suit::SuitType::k_medium).slot_switch_duration / 2;
    EXPECT_FALSE(weaponRowReadiness(state, k_readiness_slot).has_value());
}

// -- armRowReadiness -----------------------------------

PlayerState armSlotRailgun(bool current) {
    PlayerState state;
    state.live.arm.item = ArmItem::k_weapon;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    state.live.slots.current = current ? static_cast<std::uint8_t>(InventorySlot::k_arm)
                                       : static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.slots.switched_at = k_readiness_t0;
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
    state.live.arm.item = ArmItem::k_grenade;
    state.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade) / 2;
    std::optional<float> const r = armRowReadiness(state, k_readiness_t0);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, GrenadeChargedToOrPastTheSpinupHasNoOverlay) {
    PlayerState state;
    state.live.arm.item = ArmItem::k_grenade;
    state.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
    state.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade) * 2;
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
}

TEST(ArmRowReadinessTest, GrappleHalfChargedReadsOneHalf) {
    PlayerState state;
    state.live.arm.item = ArmItem::k_grapple;
    state.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple) / 2;
    std::optional<float> const r = armRowReadiness(state, k_readiness_t0);
    ASSERT_TRUE(r.has_value());
    EXPECT_NEAR(*r, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, AnIdleArmHasNoOverlay) {
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_grapple}) {
        PlayerState state;
        state.live.arm.item = item;
        EXPECT_FALSE(armRowReadiness(state, k_readiness_t0).has_value());
    }
}

PlayerState armSlotChaingunDrawn(NanosecondI64 spin) {
    PlayerState state;
    state.live.arm.item = ArmItem::k_weapon;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_chaingun_s;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.live.slots.switched_at = k_readiness_t0;
    state.live.slots.spin_ns = spin;
    return state;
}

TEST(ArmRowReadinessTest, ArmSlotChaingunAfterTheDrawReadsItsSpinFraction) {
    ASSERT_GT(weaponSpinup(weapon::WeaponType::k_chaingun_s), 0 * ns);
    TickPoint const drawn = k_readiness_t0 + k_robot_arm_draw_duration;
    std::optional<float> const rest = armRowReadiness(armSlotChaingunDrawn(0 * ns), drawn);
    ASSERT_TRUE(rest.has_value());
    EXPECT_FLOAT_EQ(*rest, 0.0f);
    std::optional<float> const half = armRowReadiness(
        armSlotChaingunDrawn(weaponSpinup(weapon::WeaponType::k_chaingun_s) / 2), drawn);
    ASSERT_TRUE(half.has_value());
    EXPECT_NEAR(*half, 0.5f, 1e-6f);
    EXPECT_FALSE(
        armRowReadiness(armSlotChaingunDrawn(weaponSpinup(weapon::WeaponType::k_chaingun_s)), drawn)
            .has_value());
}

TEST(ArmRowReadinessTest, ArmSlotChaingunMidDrawReadsTheDrawFraction) {
    std::optional<float> const half = armRowReadiness(
        armSlotChaingunDrawn(0 * ns), k_readiness_t0 + k_robot_arm_draw_duration / 2);
    ASSERT_TRUE(half.has_value());
    EXPECT_NEAR(*half, 0.5f, 1e-6f);
}

TEST(ArmRowReadinessTest, ArmSlotChaingunNotCurrentHasNoOverlay) {
    PlayerState state = armSlotChaingunDrawn(0 * ns);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    EXPECT_FALSE(armRowReadiness(state, k_readiness_t0 + k_robot_arm_draw_duration).has_value());
}

TEST(WeaponRowMagazineTextTest, MagazineWeaponReadsRoundsOverMagazine) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.live.slots.magazine_rounds[slot] = 2;
    EXPECT_EQ(weaponRowMagazineText(state, static_cast<InventorySlot>(slot)),
              "2/" + std::to_string(magazineRounds(weapon::WeaponType::k_impaler_m)));
}

// The pistol has a magazine, so k_chaingun_s (a plain cooldown weapon) is the non-magazine
// exemplar here.
TEST(WeaponRowMagazineTextTest, NonMagazineWeaponIsEmpty) {
    PlayerState state;
    std::uint8_t const slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(weaponRowMagazineText(state, static_cast<InventorySlot>(slot)), "");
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

// -- weaponRowName: the guided cue on the large carrier's row ----------------

// A heavy with a medium weapon in position 3 and a mortar in position 4; which slot is the large
// carrier is read from carrierClass, never assumed.
PlayerState heavyWithMortar() {
    PlayerState p;
    p.spawn.suit_type = suit::SuitType::k_heavy;
    for (std::size_t i = 0; i < p.spawn.loadout.weapons.size(); ++i) {
        p.spawn.loadout.weapons[i] = weapon::WeaponType::k_none;
    }
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    return p;
}

std::string plainName(PlayerState const& p, InventorySlot slot) {
    return std::string{
        weapon::displayName(p.spawn.loadout.weapons[static_cast<std::size_t>(slot)])};
}

TEST(WeaponRowNameTest, WithoutTheLatchEveryRowIsTheDisplayName) {
    PlayerState const p = heavyWithMortar();
    for (InventorySlot const s : {InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        EXPECT_EQ(weaponRowName(p, s), plainName(p, s));
    }
}

TEST(WeaponRowNameTest, TheLatchMarksOnlyTheLargeCarriersRowCurrentOrNot) {
    PlayerState p = heavyWithMortar();
    p.live.look.guided = true;
    ASSERT_EQ(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_4),
              weapon::WeaponCategoryType::k_large);
    ASSERT_NE(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_3),
              weapon::WeaponCategoryType::k_large);
    for (InventorySlot const current : {InventorySlot::k_weapon_4, InventorySlot::k_weapon_3}) {
        p.live.slots.current = static_cast<std::uint8_t>(current);
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_4),
                  plainName(p, InventorySlot::k_weapon_4) + " (guided)");
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_3),
                  plainName(p, InventorySlot::k_weapon_3));
    }
}

TEST(WeaponRowNameTest, TheLatchMarksOnlyALargeWeaponWithABallisticAim) {
    bool saw_ballistic = false;
    bool saw_plain = false;
    for (auto w = static_cast<U8>(weapon::WeaponType::k_none);
         w <= static_cast<U8>(weapon::WeaponType::k_flag_throw); ++w) {
        auto const type = static_cast<weapon::WeaponType>(w);
        if (weapon::category(type) != weapon::WeaponCategoryType::k_large) continue;
        PlayerState p = heavyWithMortar();
        p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = type;
        p.live.look.guided = true;
        ASSERT_EQ(
            carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_4),
            weapon::WeaponCategoryType::k_large)
            << weapon::displayName(type);
        std::string const plain = plainName(p, InventorySlot::k_weapon_4);
        if (hasBallisticAim(type)) {
            saw_ballistic = true;
            EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_4), plain + " (guided)");
        } else {
            saw_plain = true;
            EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_4), plain);
        }
    }
    EXPECT_TRUE(saw_ballistic);
    EXPECT_TRUE(saw_plain);
}

// The heavy with a mortar on its large carrier, a pistol in position 1 and `arm_weapon` on an arm
// that fires it.
PlayerState heavyWithArmWeapon(weapon::WeaponType arm_weapon) {
    PlayerState p = heavyWithMortar();
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    p.live.arm.item = ArmItem::k_weapon;
    return p;
}

TEST(WeaponRowNameTest, TheArmsGravityWeaponRowCarriesTheCueOnlyWhileGuided) {
    for (InventorySlot const current : {InventorySlot::k_arm, InventorySlot::k_weapon_1}) {
        PlayerState p = heavyWithArmWeapon(weapon::WeaponType::k_grenade_launcher_s);
        p.live.slots.current = static_cast<std::uint8_t>(current);
        ASSERT_TRUE(hasBallisticAim(weapon::WeaponType::k_grenade_launcher_s));
        std::string const plain = plainName(p, InventorySlot::k_arm);
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_arm), plain);
        p.live.look.guided = true;
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_arm), plain + " (guided)");
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_4),
                  plainName(p, InventorySlot::k_weapon_4) + " (guided)");
    }
}

TEST(WeaponRowNameTest, AGuidedCarrierWithoutGravityNeverCarriesTheCue) {
    PlayerState rail = heavyWithArmWeapon(weapon::WeaponType::k_railgun);
    PlayerState disc = heavyWithMortar();
    disc.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_l;
    ASSERT_FALSE(hasBallisticAim(weapon::WeaponType::k_railgun));
    ASSERT_FALSE(hasBallisticAim(weapon::WeaponType::k_disc_launcher_l));
    for (bool const guided : {false, true}) {
        rail.live.look.guided = guided;
        disc.live.look.guided = guided;
        EXPECT_EQ(weaponRowName(rail, InventorySlot::k_arm), plainName(rail, InventorySlot::k_arm));
        EXPECT_EQ(weaponRowName(disc, InventorySlot::k_weapon_4),
                  plainName(disc, InventorySlot::k_weapon_4));
    }
}

TEST(WeaponRowNameTest, AHandHeldGravityWeaponNeverCarriesTheCue) {
    PlayerState p = heavyWithArmWeapon(weapon::WeaponType::k_grenade_launcher_s);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_grenade_launcher_m;
    ASSERT_NE(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_3),
              weapon::WeaponCategoryType::k_large);
    ASSERT_TRUE(hasBallisticAim(weapon::WeaponType::k_grenade_launcher_m));
    for (bool const guided : {false, true}) {
        p.live.look.guided = guided;
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_3),
                  plainName(p, InventorySlot::k_weapon_3));
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_weapon_1),
                  plainName(p, InventorySlot::k_weapon_1));
    }
}

TEST(WeaponRowNameTest, AnArmThatDoesNotFireAWeaponNeverCarriesTheCue) {
    PlayerState p = heavyWithArmWeapon(weapon::WeaponType::k_grenade_launcher_s);
    p.live.look.guided = true;
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_grapple, ArmItem::k_flag}) {
        p.live.arm.item = item;
        EXPECT_EQ(weaponRowName(p, InventorySlot::k_arm), plainName(p, InventorySlot::k_arm))
            << static_cast<int>(item);
    }
}

}  // namespace
}  // namespace unbound::render
