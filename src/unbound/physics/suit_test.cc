/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/suit.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/entity.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_all_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Stiction is global (constants.hpp), not a suit property -- but still worth pinning against the
// original ego's values here.
// ISSUE 26-09-04-01 Physics tests pin literals no header promises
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

// dashImpulse is k_dash_jet_efficiency times the velocity
// change jetting dash_energy_cost energy adds (relation only, never a literal speed).
TEST(SuitTest, DashImpulseIsEfficiencyTimesJetEquivalentForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        EXPECT_QUANTITY_EQ(
            thrustAccel(t) * (k_dash_jet_efficiency * suit::describe(t).dash_energy_cost /
                              static_cast<double>(k_energy_drain_per_second) * s),
            dashImpulse(t, 0.0));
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
        EXPECT_LT(dashImpulse(t, 0.0), jet_equivalent) << suit::displayName(t);
        EXPECT_GT(dashImpulse(t, 0.0), 0.0 * jet_equivalent) << suit::displayName(t);
    }
}

// A level or downward dash (up <= 0, including -0) loses nothing to
// gravity -- every such up gives the up == 0 value.
TEST(SuitTest, DashImpulseForLevelAndDownwardDashesEqualsTheLevelValueForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        Speed const level = dashImpulse(t, 0.0);
        EXPECT_QUANTITY_EQ(level, dashImpulse(t, -0.0)) << suit::displayName(t);
        EXPECT_QUANTITY_EQ(level, dashImpulse(t, -0.5)) << suit::displayName(t);
        EXPECT_QUANTITY_EQ(level, dashImpulse(t, -1.0)) << suit::displayName(t);
    }
}

// An upward dash loses k_dash_gravity_loss_share * k_gravity * up over its burn, never negative,
// and non-increasing in up (strictly while positive). It exceeds jetting the same energy along its
// direction exactly when k_dash_gravity_loss_share * k_gravity * up > (1 - k_dash_jet_efficiency)
// * thrustAccel.
TEST(SuitTest, DashImpulseUpwardLosesAShareOfGravityForEverySuit) {
    constexpr std::array<double, 3> k_ups{0.25, 0.5, 1.0};
    for (suit::SuitType const t : k_all_suits) {
        SecondF64 const burn = static_cast<double>(suit::describe(t).dash_energy_cost) /
                               static_cast<double>(k_energy_drain_per_second) * s;
        Speed const level = dashImpulse(t, 0.0);
        Speed previous = level;
        for (double const up : k_ups) {
            Speed const impulse = dashImpulse(t, up);
            Speed const expected = level - k_dash_gravity_loss_share * k_gravity * up * burn;
            Speed const clamped = expected > 0.0 * expected ? expected : 0.0 * expected;
            EXPECT_QUANTITY_EQ(clamped, impulse) << suit::displayName(t) << " up " << up;
            EXPECT_GE(impulse, 0.0 * previous) << suit::displayName(t) << " up " << up;
            EXPECT_LE(impulse, previous) << suit::displayName(t) << " up " << up;
            if (previous > 0.0 * previous) {
                EXPECT_LT(impulse, previous) << suit::displayName(t) << " up " << up;
            }
            Speed const jet_equivalent = (thrustAccel(t) - k_gravity * up) * burn;
            bool const predicted = k_dash_gravity_loss_share * k_gravity * up >
                                   (1.0 - k_dash_jet_efficiency) * thrustAccel(t);
            if (impulse > 0.0 * impulse) {
                EXPECT_EQ(impulse > jet_equivalent, predicted)
                    << suit::displayName(t) << " up " << up;
            }
            previous = impulse;
        }
    }
}

// The up > 0 class, sampled from just above 0 to straight up: each value is the level value less
// the gravity share over the burn (clamped at 0), strictly below the previous sample, and positive
// for the shipped table.
TEST(SuitTest, DashImpulseUpwardFollowsTheDocumentedFormulaAcrossTheUpwardClass) {
    constexpr std::array<double, 5> k_ups{1e-6, 0.25, 0.5, 0.7071, 1.0};
    for (suit::SuitType const t : k_all_suits) {
        SecondF64 const burn = static_cast<double>(suit::describe(t).dash_energy_cost) /
                               static_cast<double>(k_energy_drain_per_second) * s;
        Speed const level = dashImpulse(t, 0.0);
        Speed previous = level;
        for (double const up : k_ups) {
            Speed const impulse = dashImpulse(t, up);
            Speed const raw = level - k_dash_gravity_loss_share * k_gravity * up * burn;
            Speed const expected = std::max(raw, 0.0 * raw);
            EXPECT_QUANTITY_NEAR(expected, impulse, level * 1e-9)
                << suit::displayName(t) << " up " << up;
            EXPECT_LT(impulse, previous) << suit::displayName(t) << " up " << up;
            EXPECT_GT(impulse, 0.0 * impulse) << suit::displayName(t) << " up " << up;
            previous = impulse;
        }
    }
}

// The class boundary at 0: any upward component loses something, a downward one loses nothing.
TEST(SuitTest, DashImpulseClassBoundaryAtZeroForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        Speed const level = dashImpulse(t, 0.0);
        EXPECT_LT(dashImpulse(t, 1e-6), level) << suit::displayName(t);
        EXPECT_QUANTITY_EQ(level, dashImpulse(t, -1e-6)) << suit::displayName(t);
    }
}

// A straight-up dash beats jetting the same energy straight up for every shipped suit.
TEST(SuitTest, AStraightUpDashExceedsTheJetEquivalentForEverySuit) {
    for (suit::SuitType const t : k_all_suits) {
        SecondF64 const burn = static_cast<double>(suit::describe(t).dash_energy_cost) /
                               static_cast<double>(k_energy_drain_per_second) * s;
        EXPECT_GT(dashImpulse(t, 1.0), (thrustAccel(t) - k_gravity * 1.0) * burn)
            << suit::displayName(t);
    }
}

// The documented crossing: one step below the steepness where the gravity share outweighs the
// efficiency loss the dash stays below jetting, one step above it exceeds jetting.
TEST(SuitTest, DashImpulseCrossesTheJetEquivalentAtTheDocumentedSteepness) {
    constexpr double k_step = 1e-3;
    for (suit::SuitType const t : k_all_suits) {
        SecondF64 const burn = static_cast<double>(suit::describe(t).dash_energy_cost) /
                               static_cast<double>(k_energy_drain_per_second) * s;
        double const crossing = ((1.0 - k_dash_jet_efficiency) * thrustAccel(t) /
                                 (k_dash_gravity_loss_share * k_gravity))
                                    .numerical_value_in(mp_units::one);
        ASSERT_GT(crossing - k_step, 0.0) << suit::displayName(t);
        ASSERT_LT(crossing + k_step, 1.0) << suit::displayName(t);
        for (double const up : {crossing - k_step, crossing + k_step}) {
            bool const predicted = k_dash_gravity_loss_share * k_gravity * up >
                                   (1.0 - k_dash_jet_efficiency) * thrustAccel(t);
            Speed const jet_equivalent = (thrustAccel(t) - k_gravity * up) * burn;
            EXPECT_EQ(dashImpulse(t, up) > jet_equivalent, predicted)
                << suit::displayName(t) << " up " << up;
        }
        EXPECT_FALSE(dashImpulse(t, crossing - k_step) >
                     (thrustAccel(t) - k_gravity * (crossing - k_step)) * burn)
            << suit::displayName(t);
        EXPECT_GT(dashImpulse(t, crossing + k_step),
                  (thrustAccel(t) - k_gravity * (crossing + k_step)) * burn)
            << suit::displayName(t);
    }
}

TEST(SuitTest, LevelDashImpulseRisesLightMediumHeavy) {
    EXPECT_LT(dashImpulse(suit::SuitType::k_light, 0.0),
              dashImpulse(suit::SuitType::k_medium, 0.0));
    EXPECT_LT(dashImpulse(suit::SuitType::k_medium, 0.0),
              dashImpulse(suit::SuitType::k_heavy, 0.0));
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
    PerMilliMeterF64 const air_drag = suit::airDrag(suit::describe(suit::SuitType::k_light));
    Vec3<Speed> const velocity{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const expected = velocity * (-air_drag * speed);

    Vec3<Acceleration> const actual = airDragAccel(air_drag, velocity);
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, 1e-9 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, 1e-9 * mm / (s * s));
}

TEST(PhysicsEntityTest, AirDragAccelIsZeroAtRest) {
    Vec3<Speed> const rest{0.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s};
    Vec3<Acceleration> const a =
        airDragAccel(suit::airDrag(suit::describe(suit::SuitType::k_heavy)), rest);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.z);
}

TEST(PhysicsEntityTest, AirDragAccelIsZeroForZeroCoefficient) {
    Vec3<Speed> const v{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Vec3<Acceleration> const a = airDragAccel(0.0 / mm, v);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), a.z);
}

TEST(PhysicsEntityTest, AirDragAccelOpposesVelocityAndScalesWithSpeedSquared) {
    PerMilliMeterF64 const c = suit::airDrag(suit::describe(suit::SuitType::k_medium));
    Vec3<Speed> const v{3000.0 * mm / s, -1000.0 * mm / s, 500.0 * mm / s};
    Vec3<Acceleration> const a = airDragAccel(c, v);
    Speed const speed = magnitude(v);
    EXPECT_QUANTITY_NEAR(c * speed * speed, magnitude(a), 1e-9 * mm / (s * s));
    // Antiparallel: the dot product equals -|a||v|.
    auto const dot = a.x * v.x + a.y * v.y + a.z * v.z;
    EXPECT_QUANTITY_NEAR(-(magnitude(a) * speed), dot, 1e-6 * mm * mm / (s * s * s));

    Vec3<Acceleration> const doubled = airDragAccel(c, v * 2.0);
    EXPECT_QUANTITY_NEAR(4.0 * magnitude(a), magnitude(doubled), 1e-9 * mm / (s * s));
}

TEST(SuitTest, CapsuleMatchesTheTableRadiusAndHeight) {
    for (suit::SuitType const t : k_all_suits) {
        Capsule const c = suitCapsule(t);
        EXPECT_QUANTITY_EQ(suit::describe(t).radius, c.radiusMm()) << suit::name(t);
        EXPECT_QUANTITY_NEAR(suit::describe(t).height, c.segmentLengthMm() + 2.0 * c.radiusMm(),
                             1e-9 * mm)
            << suit::name(t);
    }
}

TEST(SuitTest, ThrustAccelIsThrusterForceOverMass) {
    for (suit::SuitType const t : k_all_suits) {
        suit::SuitDescription const& row = suit::describe(t);
        Acceleration const expected =
            row.thruster_count * k_thruster_force_newtons_per_unit * N / row.mass;
        EXPECT_QUANTITY_NEAR(expected, thrustAccel(t), 1e-9 * expected) << suit::name(t);
    }
}

TEST(SuitTest, GroundFrictionCoeffFollowsTheDocumentedFormula) {
    for (suit::SuitType const t : k_all_suits) {
        PerSecondF64 const expected =
            (k_run_accel - suit::airDrag(suit::describe(t)) * k_run_top_speed * k_run_top_speed) /
            k_run_top_speed;
        EXPECT_QUANTITY_NEAR(expected, groundFrictionCoeff(t), 1e-9 * expected) << suit::name(t);
    }
}

TEST(SuitTest, FrictionPlusDragAtTopSpeedBalancesRunAccel) {
    for (suit::SuitType const t : k_all_suits) {
        Acceleration const resist =
            groundFrictionCoeff(t) * k_run_top_speed +
            suit::airDrag(suit::describe(t)) * k_run_top_speed * k_run_top_speed;
        EXPECT_QUANTITY_NEAR(k_run_accel, resist, 1e-9 * k_run_accel) << suit::name(t);
    }
}

TEST(SuitTest, DashOverchargeEqualsTheDocumentedIntegerExpression) {
    for (suit::SuitType const t : k_all_suits) {
        suit::SuitDescription const& row = suit::describe(t);
        std::int64_t const expected = static_cast<std::int64_t>(row.dash_energy_cost) *
                                      1'000'000'000LL /
                                      static_cast<std::int64_t>(row.energy_regen_per_second);
        EXPECT_EQ(expected, toNanos(dashOverchargeNs(t))) << suit::name(t);
    }
}

TEST(SuitTest, EyeHeightIsTheModellingEyeHeightAboveMidHeightAndBelowCapsuleTop) {
    for (suit::SuitType const t : k_all_suits) {
        EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(t).eye_height}, eyeHeightMm(t), 1e-9 * mm)
            << suit::name(t);
        EXPECT_GT(eyeHeightMm(t), suitCapsule(t).heightMm() * 0.5) << suit::name(t);
        EXPECT_LT(eyeHeightMm(t), suitCapsule(t).heightMm()) << suit::name(t);
    }
}

// --- skiTerminalSpeed: root of a v^2 + f v = g sin(theta). ---

constexpr std::array<double, 4> k_interior_slope_degrees{10.0, 20.0, 30.0, 45.0};

std::array<double, 6> slopeSines() {
    std::array<double, 6> sines{};
    sines[0] = 0.0;
    for (std::size_t i = 0; i < k_interior_slope_degrees.size(); ++i) {
        sines[i + 1] = std::sin(k_interior_slope_degrees[i] * std::numbers::pi / 180.0);
    }
    sines[5] = 1.0;
    return sines;
}

TEST(SkiTerminalSpeedTest, IsZeroOnLevelGroundForBothModes) {
    for (suit::SuitType const t : k_all_suits) {
        EXPECT_QUANTITY_EQ(0.0 * m / s, skiTerminalSpeed(t, 0.0, true)) << suit::name(t);
        EXPECT_QUANTITY_EQ(0.0 * m / s, skiTerminalSpeed(t, 0.0, false)) << suit::name(t);
    }
}

TEST(SkiTerminalSpeedTest, SolvesTheBalanceOfDragFrictionAndGravity) {
    for (suit::SuitType const t : k_all_suits) {
        PerMilliMeterF64 const a = suit::airDrag(suit::describe(t));
        for (double const sine : slopeSines()) {
            if (sine == 0.0) continue;
            for (bool const omni : {true, false}) {
                Speed const v = skiTerminalSpeed(t, sine, omni);
                PerSecondF64 const f = omni ? k_ski_friction_coeff : 0.0 / s;
                Acceleration const pull = k_gravity * sine;
                Acceleration const resist = a * v * v + f * v;
                EXPECT_GE(v, 0.0 * m / s);
                EXPECT_QUANTITY_NEAR(pull, resist, pull * 1e-9)
                    << suit::name(t) << " sin " << sine << " omni " << omni;
            }
        }
    }
}

TEST(SkiTerminalSpeedTest, StrictlyIncreasesWithSlopeAndOmniStaysBelowSteered) {
    for (suit::SuitType const t : k_all_suits) {
        std::array<double, 6> const sines = slopeSines();
        for (bool const omni : {true, false}) {
            for (std::size_t i = 1; i < sines.size(); ++i) {
                EXPECT_LT(skiTerminalSpeed(t, sines[i - 1], omni),
                          skiTerminalSpeed(t, sines[i], omni))
                    << suit::name(t) << " sin " << sines[i] << " omni " << omni;
            }
        }
        for (std::size_t i = 1; i < sines.size(); ++i) {
            EXPECT_LT(skiTerminalSpeed(t, sines[i], true), skiTerminalSpeed(t, sines[i], false))
                << suit::name(t) << " sin " << sines[i];
        }
    }
}

TEST(SkiTerminalSpeedTest, SteeredOnAVerticalIsTheFreeFallTerminalSpeed) {
    for (suit::SuitType const t : k_all_suits) {
        Speed const free_fall = sqrt(k_gravity / suit::airDrag(suit::describe(t)));
        Speed const v = skiTerminalSpeed(t, 1.0, false);
        EXPECT_QUANTITY_NEAR(free_fall, v, free_fall * 1e-9) << suit::name(t);
    }
}

TEST(SkiTerminalSpeedTest, LessDragGivesAGreaterTerminalSpeedOnEverySlope) {
    std::array<suit::SuitType, 3> by_drag_descending = k_all_suits;
    std::sort(by_drag_descending.begin(), by_drag_descending.end(),
              [](suit::SuitType x, suit::SuitType y) {
                  return suit::airDrag(suit::describe(x)) > suit::airDrag(suit::describe(y));
              });
    for (double const sine : slopeSines()) {
        if (sine == 0.0) continue;
        for (bool const omni : {true, false}) {
            for (std::size_t i = 1; i < by_drag_descending.size(); ++i) {
                suit::SuitType const more = by_drag_descending[i - 1];
                suit::SuitType const less = by_drag_descending[i];
                // The contract orders only distinct drags.
                if (suit::airDrag(suit::describe(more)) == suit::airDrag(suit::describe(less))) {
                    continue;
                }
                EXPECT_LT(skiTerminalSpeed(more, sine, omni), skiTerminalSpeed(less, sine, omni))
                    << suit::name(more) << " vs " << suit::name(less) << " sin " << sine;
            }
        }
    }
}

}  // namespace
}  // namespace unbound
