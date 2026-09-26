#include "src/unbound/physics/suit.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// --- SuitEntityType: every concrete suit must satisfy the CRTP+concept
// contract movement.hpp/physics_world.hpp constrain their templates on. ---

static_assert(SuitEntityType<LightSuit>);
static_assert(SuitEntityType<MediumSuit>);
static_assert(SuitEntityType<HeavySuit>);

// --- LightSuit: a regression pin against the original ego constants --
// any drift here silently changes the baseline movement feel. ---

TEST(LightSuitTest, MatchesOriginalEgoConstantsExactly) {
    LightSuit const suit;
    EXPECT_QUANTITY_EQ(100.0 * kg, suit.mass());
    EXPECT_QUANTITY_EQ(1800.0 * mm, suit.heightMm());
    EXPECT_QUANTITY_EQ(300.0 * mm, suit.radiusMm());
    EXPECT_QUANTITY_EQ(300.0 * mm, suit.collisionVolume().radius_mm);
    EXPECT_QUANTITY_EQ(1200.0 * mm, suit.collisionVolume().segment_length_mm);
    EXPECT_QUANTITY_EQ(2e-6 / mm, suit.airDragCoeff());
    EXPECT_QUANTITY_EQ(19500.0 * mm / (s * s), suit.thrustAccel());
    EXPECT_QUANTITY_EQ(10000.0 * mm / s, suit.runTopSpeed());
    EXPECT_QUANTITY_EQ(64000.0 * mm / (s * s), suit.runAccel());
    EXPECT_QUANTITY_NEAR(6.38 / s, suit.groundFrictionCoeff(), 1e-9 / s);
    EXPECT_QUANTITY_EQ(0.01 / s, suit.skiFrictionCoeff());
    EXPECT_QUANTITY_EQ(8000.0 * mm / s, suit.skiMinSpeed());
    EXPECT_QUANTITY_EQ(4500.0 * mm / s, suit.jumpImpulse());
    EXPECT_QUANTITY_EQ(3000.0 * mm / s, suit.jumpDirectionalBoost());
    EXPECT_EQ(suit.dashEnergyCost(), 300);
    EXPECT_EQ(suit.energyMax(), 1000);
    EXPECT_EQ(suit.energyDrainPerSecond(), 1000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 500);
    EXPECT_EQ(suit.armorMax(), 500);
    EXPECT_EQ(LightSuit::suitType(), SuitType::k_light);
}

// Stiction is global (constants.hpp), not a suit accessor -- see
// suit.hpp's comment on why -- but still worth pinning against the
// original ego's values here.
TEST(StictionConstantsTest, MatchOriginalEgoConstantsExactly) {
    EXPECT_QUANTITY_EQ(3000.0 * mm / s, k_stiction_speed);
    EXPECT_QUANTITY_EQ(20000.0 * mm / (s * s), k_stiction_max_decel);
}

// --- Medium/Heavy: sanity-check the CSV-sourced values (armors.csv) and
// the documented derivations (radius proportional to height, thrust
// force scaled by thruster count). ---

TEST(MediumSuitTest, MatchesArmorsCsv) {
    MediumSuit const suit;
    EXPECT_QUANTITY_EQ(300.0 * kg, suit.mass());
    EXPECT_QUANTITY_EQ(2000.0 * mm, suit.heightMm());
    EXPECT_QUANTITY_EQ(500.0 * mm, suit.radiusMm());
    EXPECT_QUANTITY_EQ(4e-6 / mm, suit.airDragCoeff());  // relative air drag: 2x
    EXPECT_QUANTITY_EQ(13000.0 * mm / (s * s), suit.thrustAccel());
    EXPECT_EQ(suit.dashEnergyCost(), 800);
    EXPECT_EQ(suit.energyMax(), 2000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 750);
    EXPECT_EQ(suit.armorMax(), 1500);
    EXPECT_EQ(MediumSuit::suitType(), SuitType::k_medium);
}

TEST(HeavySuitTest, MatchesArmorsCsv) {
    HeavySuit const suit;
    EXPECT_QUANTITY_EQ(700.0 * kg, suit.mass());
    EXPECT_QUANTITY_EQ(2200.0 * mm, suit.heightMm());
    EXPECT_QUANTITY_EQ(700.0 * mm, suit.radiusMm());
    EXPECT_QUANTITY_EQ(8e-6 / mm, suit.airDragCoeff());  // relative air drag: 4x
    EXPECT_QUANTITY_NEAR(11142.857142857143 * mm / (s * s), suit.thrustAccel(),
                         1e-6 * mm / (s * s));
    EXPECT_EQ(suit.dashEnergyCost(), 3200);
    EXPECT_EQ(suit.energyMax(), 4000);
    EXPECT_EQ(suit.energyRegenPerSecond(), 1000);
    EXPECT_EQ(suit.armorMax(), 3500);
    EXPECT_EQ(HeavySuit::suitType(), SuitType::k_heavy);
}

// Heavier suits get *less* acceleration per kg despite more thrusters,
// since mass grows faster (7x) than thruster count (4x) -- a confirmed,
// intentional design choice.
TEST(SuitTest, ThrustAccelDecreasesWithSuitWeight) {
    EXPECT_GT(LightSuit{}.thrustAccel(), MediumSuit{}.thrustAccel());
    EXPECT_GT(MediumSuit{}.thrustAccel(), HeavySuit{}.thrustAccel());
}

// Despite differing drag, the derived ground friction should still let
// every suit cap out around the same ~10 m/s run top speed (drag's
// contribution at that speed is deliberately small) -- the payoff of
// deriving groundFrictionCoeff() per-suit instead of copying one suit's
// number to the others.
TEST(SuitTest, GroundFrictionCoeffStaysCloseAcrossSuitsDespiteDifferingDrag) {
    PerSecondF64 const light = LightSuit{}.groundFrictionCoeff();
    PerSecondF64 const medium = MediumSuit{}.groundFrictionCoeff();
    PerSecondF64 const heavy = HeavySuit{}.groundFrictionCoeff();
    EXPECT_QUANTITY_NEAR(light, medium, 0.1 / s);
    EXPECT_QUANTITY_NEAR(medium, heavy, 0.1 / s);
}

// PLAN-dash-energy-and-magazine-swap: dashImpulse is k_dash_jet_efficiency times the velocity
// change jetting dashEnergyCost() energy adds (relation only, never a literal speed).
TEST(SuitTest, DashImpulseIsEfficiencyTimesJetEquivalentForEverySuit) {
    EXPECT_QUANTITY_EQ(
        LightSuit::thrustAccel() * (k_dash_jet_efficiency * LightSuit::dashEnergyCost() /
                                    static_cast<double>(LightSuit::energyDrainPerSecond()) * s),
        LightSuit::dashImpulse());
    EXPECT_QUANTITY_EQ(
        MediumSuit::thrustAccel() * (k_dash_jet_efficiency * MediumSuit::dashEnergyCost() /
                                     static_cast<double>(MediumSuit::energyDrainPerSecond()) * s),
        MediumSuit::dashImpulse());
    EXPECT_QUANTITY_EQ(
        HeavySuit::thrustAccel() * (k_dash_jet_efficiency * HeavySuit::dashEnergyCost() /
                                    static_cast<double>(HeavySuit::energyDrainPerSecond()) * s),
        HeavySuit::dashImpulse());
}

// Criterion 2: a dash is less energy-efficient than jetting -- strictly below the velocity change
// jetting the same energy adds.
template <typename Suit>
void expectDashWeakerThanJetEquivalent() {
    Speed const jet_equivalent =
        Suit::thrustAccel() * (static_cast<double>(Suit::dashEnergyCost()) /
                               static_cast<double>(Suit::energyDrainPerSecond()) * s);
    EXPECT_LT(Suit::dashImpulse(), jet_equivalent) << Suit::name();
    EXPECT_GT(Suit::dashImpulse(), 0.0 * jet_equivalent) << Suit::name();
}

TEST(SuitTest, DashImpulseIsStrictlyBelowTheJetEquivalentForEverySuit) {
    EXPECT_LT(k_dash_jet_efficiency, 1.0);
    expectDashWeakerThanJetEquivalent<LightSuit>();
    expectDashWeakerThanJetEquivalent<MediumSuit>();
    expectDashWeakerThanJetEquivalent<HeavySuit>();
}

// Criterion 3: dashOverchargeNs is the regen time for one dash's energy, floored to the ns --
// dashOverchargeNs * regen lies in (cost * 1 s - regen ns, cost * 1 s].
template <typename Suit>
void expectDashOverchargeIsRegenTimeOfTheCost() {
    std::int64_t const product =
        toNanos(Suit::dashOverchargeNs()) * static_cast<std::int64_t>(Suit::energyRegenPerSecond());
    std::int64_t const cost_seconds_ns =
        static_cast<std::int64_t>(Suit::dashEnergyCost()) * 1'000'000'000LL;
    EXPECT_LE(product, cost_seconds_ns) << Suit::name();
    EXPECT_GT(product, cost_seconds_ns - Suit::energyRegenPerSecond()) << Suit::name();
}

TEST(SuitTest, DashOverchargeIsTheRegenTimeOfOneDashesEnergyForEverySuit) {
    expectDashOverchargeIsRegenTimeOfTheCost<LightSuit>();
    expectDashOverchargeIsRegenTimeOfTheCost<MediumSuit>();
    expectDashOverchargeIsRegenTimeOfTheCost<HeavySuit>();
}

// Monotonic only where the formula says so: a larger cost/regen ratio gives a longer overcharge.
TEST(SuitTest, DashOverchargeOrdersSuitsByCostOverRegen) {
    auto ratio = [](std::int32_t cost, std::int32_t regen) {
        return static_cast<double>(cost) / static_cast<double>(regen);
    };
    struct Row {
        double ratio;
        NanosecondI64 overcharge;
    };
    std::array<Row, 3> const rows{
        Row{ratio(LightSuit::dashEnergyCost(), LightSuit::energyRegenPerSecond()),
            LightSuit::dashOverchargeNs()},
        Row{ratio(MediumSuit::dashEnergyCost(), MediumSuit::energyRegenPerSecond()),
            MediumSuit::dashOverchargeNs()},
        Row{ratio(HeavySuit::dashEnergyCost(), HeavySuit::energyRegenPerSecond()),
            HeavySuit::dashOverchargeNs()},
    };
    for (Row const& a : rows) {
        for (Row const& b : rows) {
            if (a.ratio > b.ratio) EXPECT_GT(a.overcharge, b.overcharge);
        }
    }
}

// --- name(): the one piece of per-suit data with no formula behind it.
// Runtime-SuitType call sites (main.cpp/renderer.cpp) bridge to this and
// the other static accessors with their own small local switch instead of
// a shared suit.hpp helper -- see those files' capsuleForSuitType/
// nameForSuitType. ---

TEST(SuitNameTest, ReturnsDistinctNamesForEachSuit) {
    EXPECT_EQ(LightSuit::name(), "Light");
    EXPECT_EQ(MediumSuit::name(), "Medium");
    EXPECT_EQ(HeavySuit::name(), "Heavy");
}

// --- suit::describe(suit).grenades: CSV "#grenades" 3/4/5, mirrored by each suit's own
// grenadeCount(). ---

TEST(GrenadeCountForSuitTest, MatchesTheCsvsThreeFourFive) {
    EXPECT_EQ(suit::describe(SuitType::k_light).grenades, 3);
    EXPECT_EQ(suit::describe(SuitType::k_medium).grenades, 4);
    EXPECT_EQ(suit::describe(SuitType::k_heavy).grenades, 5);
}

TEST(GrenadeCountForSuitTest, AgreesWithEachConcreteSuitsOwnGrenadeCount) {
    EXPECT_EQ(suit::describe(SuitType::k_light).grenades, LightSuit::grenadeCount());
    EXPECT_EQ(suit::describe(SuitType::k_medium).grenades, MediumSuit::grenadeCount());
    EXPECT_EQ(suit::describe(SuitType::k_heavy).grenades, HeavySuit::grenadeCount());
}

// --- PhysicsEntity's shared formula (entity.hpp) -- implemented once,
// in terms of airDragCoeff(), not per-suit. ---

TEST(PhysicsEntityTest, AirDragAccelMatchesDirectFormula) {
    LightSuit const suit;
    Vec3<Speed> const velocity{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const expected = velocity * (-suit.airDragCoeff() * speed);

    Vec3<Acceleration> const actual = airDragAccel(suit, velocity);
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, 1e-9 * mm / (s * s));
}

}  // namespace
}  // namespace unbound
