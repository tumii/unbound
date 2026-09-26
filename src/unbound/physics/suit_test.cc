#include "src/unbound/physics/suit.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_all_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Stiction is global (constants.hpp), not a suit property -- but still worth pinning against the
// original ego's values here.
TEST(StictionConstantsTest, MatchOriginalEgoConstantsExactly) {
    EXPECT_QUANTITY_EQ(3000.0 * mm / s, k_stiction_speed);
    EXPECT_QUANTITY_EQ(20000.0 * mm / (s * s), k_stiction_max_decel);
}

// Heavier suits get *less* acceleration per kg despite more thrusters,
// since mass grows faster (7x) than thruster count (4x) -- a confirmed,
// intentional design choice.
TEST(SuitTest, ThrustAccelDecreasesWithSuitWeight) {
    EXPECT_GT(thrustAccel(suit::SuitType::k_light), thrustAccel(suit::SuitType::k_medium));
    EXPECT_GT(thrustAccel(suit::SuitType::k_medium), thrustAccel(suit::SuitType::k_heavy));
}

// Despite differing drag, the derived ground friction should still let
// every suit cap out around the same ~10 m/s run top speed (drag's
// contribution at that speed is deliberately small) -- the payoff of
// deriving groundFrictionCoeff() per-suit instead of copying one suit's
// number to the others.
TEST(SuitTest, GroundFrictionCoeffStaysCloseAcrossSuitsDespiteDifferingDrag) {
    PerSecondF64 const light = groundFrictionCoeff(suit::SuitType::k_light);
    PerSecondF64 const medium = groundFrictionCoeff(suit::SuitType::k_medium);
    PerSecondF64 const heavy = groundFrictionCoeff(suit::SuitType::k_heavy);
    EXPECT_QUANTITY_NEAR(light, medium, 0.1 / s);
    EXPECT_QUANTITY_NEAR(medium, heavy, 0.1 / s);
}

// PLAN-dash-energy-and-magazine-swap: dashImpulse is k_dash_jet_efficiency times the velocity
// change jetting dash_energy_cost energy adds (relation only, never a literal speed).
TEST(SuitTest, DashImpulseIsEfficiencyTimesJetEquivalentForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        EXPECT_QUANTITY_EQ(
            thrustAccel(t) * (k_dash_jet_efficiency * suit::describe(t).dash_energy_cost /
                              static_cast<double>(k_energy_drain_per_second) * s),
            dashImpulse(t));
    }
}

// Criterion 2: a dash is less energy-efficient than jetting -- strictly below the velocity change
// jetting the same energy adds.
TEST(SuitTest, DashImpulseIsStrictlyBelowTheJetEquivalentForEverySuit) {
    EXPECT_LT(k_dash_jet_efficiency, 1.0);
    for (suit::SuitType const t : k_all_suits) {
        Speed const jet_equivalent =
            thrustAccel(t) * (static_cast<double>(suit::describe(t).dash_energy_cost) /
                              static_cast<double>(k_energy_drain_per_second) * s);
        EXPECT_LT(dashImpulse(t), jet_equivalent) << suit::displayName(t);
        EXPECT_GT(dashImpulse(t), 0.0 * jet_equivalent) << suit::displayName(t);
    }
}

// Criterion 3: dashOverchargeNs is the regen time for one dash's energy, floored to the ns --
// dashOverchargeNs * regen lies in (cost * 1 s - regen ns, cost * 1 s].
TEST(SuitTest, DashOverchargeIsTheRegenTimeOfOneDashesEnergyForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        suit::SuitDescription const& row = suit::describe(t);
        std::int64_t const product =
            toNanos(dashOverchargeNs(t)) * static_cast<std::int64_t>(row.energy_regen_per_second);
        std::int64_t const cost_seconds_ns =
            static_cast<std::int64_t>(row.dash_energy_cost) * 1'000'000'000LL;
        EXPECT_LE(product, cost_seconds_ns) << suit::displayName(t);
        EXPECT_GT(product, cost_seconds_ns - row.energy_regen_per_second) << suit::displayName(t);
    }
}

// Monotonic only where the formula says so: a larger cost/regen ratio gives a longer overcharge.
TEST(SuitTest, DashOverchargeOrdersSuitsByCostOverRegen) {
    struct Row {
        double ratio;
        NanosecondI64 overcharge;
    };
    std::array<Row, 3> rows{};
    for (std::size_t i = 0; i < k_all_suits.size(); ++i) {
        suit::SuitDescription const& row = suit::describe(k_all_suits[i]);
        rows[i] = Row{static_cast<double>(row.dash_energy_cost) /
                          static_cast<double>(row.energy_regen_per_second),
                      dashOverchargeNs(k_all_suits[i])};
    }
    for (Row const& a : rows) {
        for (Row const& b : rows) {
            if (a.ratio > b.ratio) EXPECT_GT(a.overcharge, b.overcharge);
        }
    }
}

// --- airDragAccel (entity.hpp): one formula over a drag coefficient. ---

TEST(PhysicsEntityTest, AirDragAccelMatchesDirectFormula) {
    PerMilliMeterF64 const air_drag = suit::describe(suit::SuitType::k_light).air_drag;
    Vec3<Speed> const velocity{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const expected = velocity * (-air_drag * speed);

    Vec3<Acceleration> const actual = airDragAccel(air_drag, velocity);
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, 1e-9 * mm / (s * s));
}

}  // namespace
}  // namespace unbound
