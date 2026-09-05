#include "src/unbound/render/hud_bar_values.hpp"

#include <gtest/gtest.h>

#include <string>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/render/hud_layout.hpp"

// hudBarFraction/hudBarLabel/armFillFraction: the `bar` element's reading, pure over PlayerState,
// exercised without ImGui/a GPU per the plan's test contract. Suit maxima are always read from
// suit.hpp's own accessors (never a literal number), per "do not test which suit has which max".
namespace unbound::render {
namespace {

// -- hudBarFraction: health/shield/energy ------------------------------------

TEST(HudBarFractionTest, HealthAtSuitsArmorMaxIsOne) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.armor = LightSuit::armorMax();
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, HealthAtZeroIsZero) {
    PlayerState state;
    state.suit_type = SuitType::k_medium;
    state.armor = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, HealthAtHalfSuitsArmorMaxIsOneHalf) {
    PlayerState state;
    state.suit_type = SuitType::k_heavy;
    state.armor = HeavySuit::armorMax() / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_health, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, HealthAboveSuitsArmorMaxClampsToOne) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.armor = LightSuit::armorMax() * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeHealthClampsToZero) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.armor = -100;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_health, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtSuitsEnergyMaxIsOne) {
    PlayerState state;
    state.suit_type = SuitType::k_medium;
    state.energy = MediumSuit::energyMax();
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, EnergyAtZeroIsZero) {
    PlayerState state;
    state.suit_type = SuitType::k_medium;
    state.energy = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, EnergyAtHalfSuitsEnergyMaxIsOneHalf) {
    PlayerState state;
    state.suit_type = SuitType::k_heavy;
    state.energy = HeavySuit::energyMax() / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_energy, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, EnergyAboveSuitsEnergyMaxClampsToOne) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.energy = LightSuit::energyMax() * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeEnergyClampsToZero) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.energy = -50;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_energy, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtKShieldMaxHitpointsIsOne) {
    PlayerState state;
    state.shield = k_shield_max_hitpoints;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, ShieldAtZeroIsZero) {
    PlayerState state;
    state.shield = 0;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

TEST(HudBarFractionTest, ShieldAtHalfKShieldMaxHitpointsIsOneHalf) {
    PlayerState state;
    state.shield = k_shield_max_hitpoints / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_shield, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, ShieldAboveKShieldMaxHitpointsClampsToOne) {
    PlayerState state;
    state.shield = k_shield_max_hitpoints * 2;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 1.0f);
}

TEST(HudBarFractionTest, NegativeShieldClampsToZero) {
    PlayerState state;
    state.shield = -10;
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_shield, state), 0.0f);
}

// -- hudBarFraction: speed ----------------------------------------------------

TEST(HudBarFractionTest, ZeroVelocityIsZero) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, state), 0.0f);
}

// 100 m/s = 360 km/h = k_hud_speed_bar_max_kph exactly -- the bar's full point.
TEST(HudBarFractionTest, OneHundredMetersPerSecondFillsTheBar) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 1.0f, 1e-6f);
}

// 50 m/s = 180 km/h = half of k_hud_speed_bar_max_kph.
TEST(HudBarFractionTest, FiftyMetersPerSecondIsHalfTheBar) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, SpeedAboveTheMaxClampsToOne) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{200'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FLOAT_EQ(hudBarFraction(HudBarStat::k_speed, state), 1.0f);
}

// A diagonal velocity uses the vector's magnitude, not any single axis: 60/80/0 m/s has magnitude
// 100 m/s (3-4-5 triangle scaled by 20), the exact full-bar speed.
TEST(HudBarFractionTest, DiagonalVelocityUsesVectorMagnitude) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{60'000 * mm / s, 80'000 * mm / s, 0 * mm / s};
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_speed, state), 1.0f, 1e-6f);
}

// -- hudBarFraction: arm -------------------------------------------------------

TEST(HudBarFractionTest, ArmChargingAtHalfSpinupIsOneHalf) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns / 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.5f, 1e-6f);
}

TEST(HudBarFractionTest, ArmChargingAtFullSpinupIsOne) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmChargeBeyondSpinupClampsToOne) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns * 2;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmIdleWithNoCooldownIsOne) {
    PlayerState state;
    state.arm_charge_ns = 0 * ns;
    state.arm_cooldown_remaining = 0 * ns;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 1.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmCooldownAtFullFireCooldownIsZero) {
    PlayerState state;
    state.arm_charge_ns = 0 * ns;
    state.arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.0f, 1e-6f);
}

TEST(HudBarFractionTest, ArmCooldownAtAQuarterFireCooldownIsThreeQuarters) {
    PlayerState state;
    state.arm_charge_ns = 0 * ns;
    state.arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown / 4;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.75f, 1e-6f);
}

// Charging takes precedence over a nonzero cooldown reading, per armFillFraction's own \detail.
TEST(HudBarFractionTest, ChargingTakesPrecedenceOverANonzeroCooldown) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns / 2;
    state.arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown;
    EXPECT_NEAR(hudBarFraction(HudBarStat::k_arm, state), 0.5f, 1e-6f);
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
    state.suit_type = SuitType::k_medium;
    state.armor = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_health, state),
              "250/" + std::to_string(MediumSuit::armorMax()));
}

TEST(HudBarValueTextTest, ShieldReadsShieldOverKShieldMaxHitpoints) {
    PlayerState state;
    state.shield = 250;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_shield, state),
              "250/" + std::to_string(k_shield_max_hitpoints));
}

TEST(HudBarValueTextTest, EnergyReadsEnergyOverSuitsEnergyMax) {
    PlayerState state;
    state.suit_type = SuitType::k_heavy;
    state.energy = 500;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_energy, state),
              "500/" + std::to_string(HeavySuit::energyMax()));
}

// 50 m/s = 180 km/h, rounded to an integer -- the same conversion hudBarFraction's speed cases use.
TEST(HudBarValueTextTest, SpeedIsARoundedIntegerKphWithUnit) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarValueText(HudBarStat::k_speed, state), "180 km/h");
}

// Arm's bar is a plain gauge with no discrete number -- only its hudBarStatName caption draws,
// regardless of charging/cooldown state.
TEST(HudBarValueTextTest, ArmIsAlwaysEmpty) {
    PlayerState charging;
    charging.arm_charge_ns = k_arm_spinup_ns / 2;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, charging), "");

    PlayerState cooling;
    cooling.arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown / 2;
    EXPECT_EQ(hudBarValueText(HudBarStat::k_arm, cooling), "");
}

// -- hudBarLabel ---------------------------------------------------------------

TEST(HudBarLabelTest, HealthLabelReadsArmorAndSuitsArmorMax) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.armor = 250;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_health, state),
              "Health 250/" + std::to_string(LightSuit::armorMax()));
}

TEST(HudBarLabelTest, ShieldLabelReadsShieldAndKShieldMaxHitpoints) {
    PlayerState state;
    state.shield = 250;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_shield, state),
              "Shield 250/" + std::to_string(k_shield_max_hitpoints));
}

TEST(HudBarLabelTest, EnergyLabelReadsEnergyAndSuitsEnergyMax) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.energy = 500;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_energy, state),
              "Energy 500/" + std::to_string(LightSuit::energyMax()));
}

// 50 m/s = 180 km/h, rounded to an integer -- matches the fraction test's own conversion.
TEST(HudBarLabelTest, SpeedLabelIsRoundedIntegerKph) {
    PlayerState state;
    state.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_EQ(hudBarLabel(HudBarStat::k_speed, state), "Speed 180 km/h");
}

TEST(HudBarLabelTest, ArmLabelIsAlwaysArmRegardlessOfState) {
    PlayerState charging;
    charging.arm_charge_ns = k_arm_spinup_ns / 3;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, charging), "Arm");

    PlayerState cooling;
    cooling.arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown / 2;
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, cooling), "Arm");
}

// hudBarLabel composes hudBarStatName and hudBarValueText, joined by a space, for every stat whose
// value text is non-empty.
TEST(HudBarLabelTest, ComposesStatNameAndValueTextWithASpace) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.armor = 111;
    state.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    for (HudBarStat const stat :
         {HudBarStat::k_health, HudBarStat::k_shield, HudBarStat::k_energy, HudBarStat::k_speed}) {
        EXPECT_EQ(hudBarLabel(stat, state),
                  hudBarStatName(stat) + " " + hudBarValueText(stat, state));
    }
}

// Arm is the one stat whose value text is empty -- hudBarLabel then falls back to just the name,
// not "Arm " with a trailing space.
TEST(HudBarLabelTest, ArmLabelIsJustTheStatNameWhenTheValueTextIsEmpty) {
    PlayerState const state;
    ASSERT_TRUE(hudBarValueText(HudBarStat::k_arm, state).empty());
    EXPECT_EQ(hudBarLabel(HudBarStat::k_arm, state), hudBarStatName(HudBarStat::k_arm));
}

// -- armFillFraction (standalone; mirrors the k_arm cases above through the dedicated symbol) ----

TEST(ArmFillFractionTest, ChargeBeyondSpinupClampsToOne) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns * 3;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
}

TEST(ArmFillFractionTest, HalfSpinupIsOneHalf) {
    PlayerState state;
    state.arm_charge_ns = k_arm_spinup_ns / 2;
    EXPECT_NEAR(armFillFraction(state), 0.5f, 1e-6f);
}

TEST(ArmFillFractionTest, IdleWithNoCooldownIsOne) {
    PlayerState state;
    state.arm_charge_ns = 0 * ns;
    state.arm_cooldown_remaining = 0 * ns;
    EXPECT_NEAR(armFillFraction(state), 1.0f, 1e-6f);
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
        EXPECT_FALSE(hudBarLabel(e.stat, state).empty());
        ++checked;
    }
    EXPECT_EQ(checked, 3);
}

}  // namespace
}  // namespace unbound::render
