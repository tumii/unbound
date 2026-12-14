/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// --- thruster pods test contract ---

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol = 1e-9) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

// --- thrusterFlameRadiusMm ---

// ISSUE 26-10-01-16 Raised mains, test gaps
TEST(ThrusterFlameRadiusTest, IsTheOutletShareOfThePodRadiusAtTheOutletAndNarrowerThanTheBall) {
    for (int const r : {20, 35, 45}) {
        double const outlet = k_pod_outlet_radius_share * r;
        EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), outlet);
        EXPECT_LT(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), static_cast<double>(r));
        EXPECT_GT(thrusterFlameRadiusMm(r * mm, 0.0, 400.0), 0.0);
    }
}

TEST(ThrusterFlameRadiusTest, NarrowsLinearlyToZeroAtTheApex) {
    double const length = 400.0;
    double const outlet = thrusterFlameRadiusMm(40 * mm, 0.0, length);
    EXPECT_NEAR(thrusterFlameRadiusMm(40 * mm, length / 2.0, length), outlet / 2.0, 1e-12);
    EXPECT_NEAR(thrusterFlameRadiusMm(40 * mm, length / 4.0, length), outlet * 0.75, 1e-12);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, length, length), 0.0);
    double previous = outlet;
    for (double along = 10.0; along <= length; along += 10.0) {
        double const now = thrusterFlameRadiusMm(40 * mm, along, length);
        EXPECT_LT(now, previous) << along;
        previous = now;
    }
}

TEST(ThrusterFlameRadiusTest, IsClampedBetweenZeroAndTheOutletRadius) {
    double const outlet = thrusterFlameRadiusMm(40 * mm, 0.0, 400.0);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, -100.0, 400.0), outlet);
    EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, 900.0, 400.0), 0.0);
}

TEST(ThrusterFlameRadiusTest, ANonPositiveLengthGivesTheOutletRadiusEverywhere) {
    double const outlet = k_pod_outlet_radius_share * 40.0;
    for (double const length : {0.0, -50.0}) {
        for (double const along : {-10.0, 0.0, 10.0, 1000.0}) {
            EXPECT_DOUBLE_EQ(thrusterFlameRadiusMm(40 * mm, along, length), outlet);
        }
    }
}

// --- exhaustClearsBody ---

MilliMeterF64 const k_long = 3000.0 * mm;

std::vector<Vec3<double>> latticeDirections() {
    std::vector<Vec3<double>> directions;
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            for (int z = -2; z <= 2; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                directions.push_back(normalized(Vec3<double>{
                    static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)}));
            }
        }
    }
    return directions;
}

// A longer flame never clears where a shorter one does not (lengths 0, 500 and 3000 mm on the
// 124 directions of {-2..2}^3), and some flame of the suits' pods is clear at its outlet but
// blocked further out.
TEST(ExhaustClearsBodyTest, ALongerFlameNeverClearsMore) {
    int outlet_clear_but_blocked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (Vec3<double> const& e : latticeDirections()) {
                bool const at_outlet = exhaustClearsBody(suit, i, e, 0.0 * mm);
                bool const middle = exhaustClearsBody(suit, i, e, 500.0 * mm);
                bool const longer = exhaustClearsBody(suit, i, e, k_long);
                if (middle) EXPECT_TRUE(at_outlet) << suit::name(suit) << " " << i;
                if (longer) EXPECT_TRUE(middle) << suit::name(suit) << " " << i;
                if (at_outlet && !longer) ++outlet_clear_but_blocked;
            }
        }
    }
    EXPECT_GT(outlet_clear_but_blocked, 0);
}

// --- thrusterClearanceCell / thrusterClearanceCellCenter ---

constexpr std::size_t k_n = k_thruster_clearance_cells_per_edge;

std::size_t faceOf(std::size_t cell) { return cell / (k_n * k_n); }
std::size_t iOf(std::size_t cell) { return (cell / k_n) % k_n; }
std::size_t jOf(std::size_t cell) { return cell % k_n; }

TEST(ThrusterClearanceCellTest, EachAxisDirectionLandsOnItsFace) {
    struct Case {
        Vec3<double> d;
        std::size_t face;
    };
    for (Case const& c :
         {Case{{1.0, 0.2, -0.3}, 0}, Case{{-1.0, 0.2, -0.3}, 1}, Case{{0.2, 1.0, -0.3}, 2},
          Case{{0.2, -1.0, -0.3}, 3}, Case{{0.2, -0.3, 1.0}, 4}, Case{{0.2, -0.3, -1.0}, 5}}) {
        std::size_t const cell = thrusterClearanceCell(c.d);
        EXPECT_LT(cell, k_thruster_clearance_cells);
        EXPECT_EQ(faceOf(cell), c.face) << c.d.x << " " << c.d.y << " " << c.d.z;
    }
}

TEST(ThrusterClearanceCellTest, MinusOneZeroAndPlusOneMapToTheFirstMiddleAndLastIndex) {
    // On face +x, u = y / x and v = z / x; a tie |x| = |y| or |x| = |z| goes to x.
    std::size_t const lo = thrusterClearanceCell({1.0, -1.0, -1.0});
    EXPECT_EQ(faceOf(lo), 0u);
    EXPECT_EQ(iOf(lo), 0u);
    EXPECT_EQ(jOf(lo), 0u);
    std::size_t const mid = thrusterClearanceCell({1.0, 0.0, 0.0});
    EXPECT_EQ(iOf(mid), k_n / 2);
    EXPECT_EQ(jOf(mid), k_n / 2);
    std::size_t const hi = thrusterClearanceCell({1.0, 1.0, 1.0});
    EXPECT_EQ(faceOf(hi), 0u);
    EXPECT_EQ(iOf(hi), k_n - 1);
    EXPECT_EQ(jOf(hi), k_n - 1);
    // A tie |y| = |z| goes to y.
    EXPECT_EQ(faceOf(thrusterClearanceCell({0.0, -1.0, 1.0})), 3u);
}

TEST(ThrusterClearanceCellTest, ScalingTheDirectionKeepsTheCell) {
    for (Vec3<double> const& d : latticeDirections()) {
        std::size_t const cell = thrusterClearanceCell(d);
        EXPECT_EQ(thrusterClearanceCell(d * 0.001), cell);
        EXPECT_EQ(thrusterClearanceCell(d * 1000.0), cell);
    }
}

TEST(ThrusterClearanceCellTest, EveryCentreIsUnitAndRoundTripsToItsCell) {
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        Vec3<double> const centre = thrusterClearanceCellCenter(c);
        EXPECT_NEAR(magnitude(centre), 1.0, 1e-12) << c;
        EXPECT_EQ(thrusterClearanceCell(centre), c);
    }
}

// --- the odd grid ---

// The cell of `c`'s centre with x negated.
std::size_t mirrorCell(std::size_t c) {
    Vec3<double> const centre = thrusterClearanceCellCenter(c);
    return thrusterClearanceCell({-centre.x, centre.y, centre.z});
}

TEST(ThrusterClearanceCellTest, TheEdgeIsOddSoEveryFaceAxisIsACellCentre) {
    EXPECT_EQ(k_n % 2, 1u);
    for (Vec3<double> const& axis :
         {Vec3<double>{1, 0, 0}, Vec3<double>{-1, 0, 0}, Vec3<double>{0, 1, 0},
          Vec3<double>{0, -1, 0}, Vec3<double>{0, 0, 1}, Vec3<double>{0, 0, -1}}) {
        expectDirNear(axis, thrusterClearanceCellCenter(thrusterClearanceCell(axis)), 1e-12);
    }
}

TEST(ThrusterClearanceCellTest, NegatingXMapsEveryCellOntoACell) {
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        SCOPED_TRACE(c);
        std::size_t const m = mirrorCell(c);
        ASSERT_LT(m, k_thruster_clearance_cells);
        EXPECT_EQ(mirrorCell(m), c);
        Vec3<double> const centre = thrusterClearanceCellCenter(c);
        expectDirNear({-centre.x, centre.y, centre.z}, thrusterClearanceCellCenter(m), 1e-12);
    }
}

// --- buildThrusterClearance ---

// --- exhaustClearsPack ---

TEST(ExhaustClearsPackTest, EveryAllowedJetOfAChestOrbClearsAtTheOutletAndAtLength) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::size_t checked = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (thrusterBone(pods[i]) != Bone::k_chest) continue;
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                Vec3<double> const jet = thrusterJetDirection(k, pods[i].side);
                EXPECT_TRUE(exhaustClearsPack(suit, i, jet, 0.0 * mm))
                    << suit::name(suit) << " pod " << i << " jet " << k;
                EXPECT_TRUE(exhaustClearsPack(suit, i, jet, k_long))
                    << suit::name(suit) << " pod " << i << " jet " << k;
                ++checked;
            }
        }
        EXPECT_GT(checked, 0U) << suit::name(suit);
    }
}

// At the flame length, every open cell's representative the body leaves clear also clears the pack.
TEST(ExhaustClearsPackTest, EveryOpenRepresentativeTheBodyClearsAlsoClearsThePack) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::size_t checked = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                if (!thrusterCellOpen(suit, pods[i].role, pods[i].side, c)) continue;
                Vec3<double> const e = thrusterClearanceCellRepresentative(c);
                if (!exhaustClearsBody(suit, i, e, length)) continue;
                ++checked;
                EXPECT_TRUE(exhaustClearsPack(suit, i, e, length))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
        EXPECT_GT(checked, 0U) << suit::name(suit);
    }
}

TEST(ExhaustClearsPackTest, AMainOrbFiringStraightForwardIntoTheSpineDoesNotClear) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_main_lower) continue;
            EXPECT_FALSE(exhaustClearsPack(suit, i, Vec3<double>{0.0, 1.0, 0.0}, k_long))
                << suit::name(suit) << " pod " << i;
        }
    }
}

TEST(ExhaustClearsPackTest, EveryAllowedJetOfAFootOrbClears) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_heel_outer &&
                pods[i].role != ThrusterRole::k_heel_inner) {
                continue;
            }
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                EXPECT_TRUE(
                    exhaustClearsPack(suit, i, thrusterJetDirection(k, pods[i].side), k_long))
                    << suit::name(suit) << " pod " << i << " jet " << k;
            }
        }
    }
}

ThrusterClearance const& tableOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_long),
        buildThrusterClearance(suit::SuitType::k_medium, k_long),
        buildThrusterClearance(suit::SuitType::k_heavy, k_long)};
    return k_tables[static_cast<std::size_t>(suit)];
}

TEST(BuildThrusterClearanceTest, CoversExactlyTheSuitsPods) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        EXPECT_EQ(t.pods, suitThrusters(suit).size());
        for (std::size_t i = t.pods; i < k_max_thrusters; ++i) {
            EXPECT_TRUE(t.clear[i].none()) << i;
        }
    }
}

TEST(BuildThrusterClearanceTest, EachBitIsExhaustClearsBodyAtTheCellsRepresentative) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            for (std::size_t c = i % 7; c < k_thruster_clearance_cells; c += 9) {
                Vec3<double> const representative = thrusterClearanceCellRepresentative(c);
                EXPECT_EQ(t.clear[i].test(c), exhaustClearsBody(suit, i, representative, k_long))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
    }
}

// The pack body is no flame obstacle: a cell the body leaves clear is clear in the table even
// where the pack blocks its representative.
TEST(BuildThrusterClearanceTest, APackBlockedCellTheBodyClearsIsClear) {
    std::size_t pack_blocked = 0;
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t i = 0; i < t.pods; ++i) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                Vec3<double> const representative = thrusterClearanceCellRepresentative(c);
                if (exhaustClearsPack(suit, i, representative, k_long)) continue;
                if (!exhaustClearsBody(suit, i, representative, k_long)) continue;
                ++pack_blocked;
                EXPECT_TRUE(t.clear[i].test(c))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
    }
    EXPECT_GT(pack_blocked, 0U);
}

// Every main's allowed jets are clear in the rest table: the cell of each jet holds its bit.
TEST(BuildThrusterClearanceTest, EveryMainsAllowedJetCellIsClear) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (!isMainThruster(pods[i].role)) continue;
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                EXPECT_TRUE(
                    t.clear[i].test(thrusterClearanceCell(thrusterJetDirection(k, pods[i].side))))
                    << suit::name(suit) << " pod " << i << " jet " << k;
            }
        }
    }
}

TEST(BuildThrusterClearanceTest, MirrorPairsHaveMirroredClearBits) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = tableOf(suit);
        for (std::size_t q = 0; (2 * q) + 1 < t.pods; ++q) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                Vec3<double> const r = thrusterClearanceCellRepresentative(c);
                std::size_t const m = thrusterClearanceCell({-r.x, r.y, r.z});
                EXPECT_EQ(t.clear[2 * q].test(c), t.clear[(2 * q) + 1].test(m))
                    << suit::name(suit) << " pair " << q << " cell " << c;
            }
        }
    }
}

// --- buildThrusterClearance(parts, pods, length) ---

ThrusterClearance const& spanTableOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suitBody(suit::SuitType::k_light),
                               suitThrusters(suit::SuitType::k_light), k_long),
        buildThrusterClearance(suitBody(suit::SuitType::k_medium),
                               suitThrusters(suit::SuitType::k_medium), k_long),
        buildThrusterClearance(suitBody(suit::SuitType::k_heavy),
                               suitThrusters(suit::SuitType::k_heavy), k_long)};
    return k_tables[static_cast<std::size_t>(suit)];
}

bool slidesAlong(suit::SuitType suit, ThrusterGeometry const& pod, Vec3<double> const& e) {
    Vec3<double> const s = thrusterSlideMm(suit, pod.role, pod.side, e);
    return s.x != 0.0 || s.y != 0.0 || s.z != 0.0;
}

// On every cell whose representative does not slide the pod, the suit table's bit is the span
// table's (the pack body is no obstacle).
TEST(BuildThrusterClearanceOverloadTest, TheSuitOverloadEqualsItOnEveryUnslidCell) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const& t = spanTableOf(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        EXPECT_EQ(t.pods, tableOf(suit).pods) << suit::name(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                if (slidesAlong(suit, pods[i], thrusterClearanceCellRepresentative(c))) continue;
                EXPECT_EQ(tableOf(suit).clear[i].test(c), t.clear[i].test(c))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
        for (std::size_t i = pods.size(); i < k_max_thrusters; ++i) {
            EXPECT_TRUE(tableOf(suit).clear[i].none()) << suit::name(suit) << " pod " << i;
        }
    }
}

TEST(BuildThrusterClearanceOverloadTest, TheSuitOverloadEqualsItOnEveryAllowedJetCell) {
    std::array<Vec3<double>, k_thruster_clearance_cells> representatives{};
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        representatives[c] = thrusterClearanceCellRepresentative(c);
    }
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                Vec3<double> const jet = thrusterJetDirection(k, pods[i].side);
                if (slidesAlong(suit, pods[i], jet)) continue;
                for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                    Vec3<double> const& r = representatives[c];
                    if (r.x != jet.x || r.y != jet.y || r.z != jet.z) continue;
                    EXPECT_EQ(tableOf(suit).clear[i].test(c), spanTableOf(suit).clear[i].test(c))
                        << suit::name(suit) << " pod " << i << " jet " << k << " cell " << c;
                }
            }
        }
    }
}

// At `k_thruster_flame_length` (here `k_long`), for every pod and every cell open for its role (so
// every cell whose representative is not forbidden), the suit table's bit equals the body table's.
TEST(BuildThrusterClearanceOverloadTest, TheSuitOverloadEqualsItOnEveryOpenCell) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        int open = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                bool const representative_allowed = !thrusterForbidden(
                    suit, pods[i].role, pods[i].side, thrusterClearanceCellRepresentative(c));
                bool const cell_open = thrusterCellOpen(suit, pods[i].role, pods[i].side, c);
                EXPECT_TRUE(cell_open || !representative_allowed) << i << " cell " << c;
                if (!cell_open ||
                    slidesAlong(suit, pods[i], thrusterClearanceCellRepresentative(c))) {
                    continue;
                }
                ++open;
                EXPECT_EQ(tableOf(suit).clear[i].test(c), spanTableOf(suit).clear[i].test(c))
                    << suit::name(suit) << " pod " << i << " cell " << c;
            }
        }
        EXPECT_GT(open, 0) << suit::name(suit);
    }
}

TEST(BuildThrusterClearanceOverloadTest, MovingOnePodChangesOnlyThatPodsBits) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterGeometry> pods(suitThrusters(suit).begin(), suitThrusters(suit).end());
        std::size_t const moved = 1;
        pods[moved].center.right += 60 * mm;
        pods[moved].center.forward -= 80 * mm;
        ThrusterClearance const t = buildThrusterClearance(suitBody(suit), pods, k_long);
        ASSERT_EQ(t.pods, pods.size());
        for (std::size_t i = 0; i < k_max_thrusters; ++i) {
            if (i == moved) continue;
            EXPECT_EQ(t.clear[i], spanTableOf(suit).clear[i]) << suit::name(suit) << " pod " << i;
        }
        for (std::size_t c = 0; c < k_thruster_clearance_cells; c += 5) {
            Vec3<double> const centre{
                static_cast<double>(pods[moved].center.right.numerical_value_in(mm)),
                static_cast<double>(pods[moved].center.forward.numerical_value_in(mm)),
                static_cast<double>(pods[moved].center.up.numerical_value_in(mm))};
            bool const clear =
                !flameObstaclePart(suitBody(suit), centre, pods[moved].radius,
                                   thrusterClearanceCellRepresentative(c), k_long, pods[moved].role)
                     .has_value();
            EXPECT_EQ(t.clear[moved].test(c), clear) << suit::name(suit) << " cell " << c;
        }
    }
}

TEST(BuildThrusterClearanceOverloadTest, CoversOnlyThePassedPods) {
    std::span<ThrusterGeometry const> const all = suitThrusters(suit::SuitType::k_medium);
    ThrusterClearance const t =
        buildThrusterClearance(suitBody(suit::SuitType::k_medium), all.first(2), k_long);
    EXPECT_EQ(t.pods, 2u);
    for (std::size_t i = 2; i < k_max_thrusters; ++i) EXPECT_TRUE(t.clear[i].none()) << i;
}

// --- thruster orbs test contract ---

/// \brief Every `(suit, role)` with `role` one of `thrusterRoles(suit)`.
std::vector<std::pair<suit::SuitType, ThrusterRole>> suitRoles() {
    std::vector<std::pair<suit::SuitType, ThrusterRole>> out;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        auto const [roles, count] = thrusterRoles(suit);
        for (std::size_t q = 0; q < count; ++q) out.emplace_back(suit, roles[q]);
    }
    return out;
}

Vec3<double> jetUnit(std::size_t k) {
    JetDirection const g = k_jet_directions[k];
    return normalized(Vec3<double>{static_cast<double>(g.out), static_cast<double>(g.forward),
                                   static_cast<double>(g.up)});
}

std::size_t jetIndex(int o, int f, int u) {
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        if (g.out == o && g.forward == f && g.up == u) return k;
    }
    ADD_FAILURE() << "no jet direction " << o << f << u;
    return 0;
}

bool forbiddenBit(suit::SuitType suit, ThrusterRole role, std::size_t k) {
    return ((thrusterForbiddenMask(suit, role) >> k) & 1U) != 0;
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(normalized(a), normalized(b)), -1.0, 1.0));
}

constexpr double k_degree = std::numbers::pi / 180.0;

Vec3<double> mirrored(Vec3<double> const& v) { return {-v.x, v.y, v.z}; }

Vec3<double> yawed(Vec3<double> const& v, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return {(c * v.x) - (s * v.y), (s * v.x) + (c * v.y), v.z};
}

Vec3<double> centreOf(ThrusterGeometry const& g) {
    return {static_cast<double>(g.center.right.numerical_value_in(mm)),
            static_cast<double>(g.center.forward.numerical_value_in(mm)),
            static_cast<double>(g.center.up.numerical_value_in(mm))};
}

// --- thrusterJetDirection ---

TEST(ThrusterJetDirectionTest, IsUnitTheNormalisedTripleOnTheRightAndXNegatedOnTheLeft) {
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        SCOPED_TRACE(k);
        Vec3<double> const right = thrusterJetDirection(k, ThrusterSide::k_right);
        Vec3<double> const left = thrusterJetDirection(k, ThrusterSide::k_left);
        EXPECT_NEAR(magnitude(right), 1.0, 1e-12);
        EXPECT_NEAR(magnitude(left), 1.0, 1e-12);
        expectDirNear(jetUnit(k), right, 1e-12);
        expectDirNear(mirrored(jetUnit(k)), left, 1e-12);
    }
}

// --- thrusterForbidden ---

TEST(ThrusterForbiddenTest, ExactlyAForbiddenJetDirectionIsForbiddenAndEveryAllowedOneIsNot) {
    for (auto const& [suit, role] : suitRoles()) {
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                EXPECT_EQ(thrusterForbidden(suit, role, side, thrusterJetDirection(k, side)),
                          forbiddenBit(suit, role, k))
                    << static_cast<int>(role) << " side " << static_cast<int>(side) << " k " << k;
            }
        }
    }
}

double forbiddenConeRad() {
    return static_cast<double>(k_thruster_forbidden_cone.numerical_value_in(deg)) * k_degree;
}

TEST(ThrusterForbiddenTest, InsideTheConeOfAForbiddenDirectionTowardAnAllowedOneIsForbidden) {
    double const inside = forbiddenConeRad() - k_degree;
    for (auto const& [suit, role] : suitRoles()) {
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if (!forbiddenBit(suit, role, k)) continue;
            Vec3<double> const u = thrusterJetDirection(k, ThrusterSide::k_right);
            for (std::size_t a = 0; a < k_jet_direction_count; ++a) {
                if (forbiddenBit(suit, role, a)) continue;
                Vec3<double> const toward = thrusterJetDirection(a, ThrusterSide::k_right);
                if (dot(u, toward) < -0.99) continue;
                Vec3<double> const w = normalized(toward - (u * dot(u, toward)));
                Vec3<double> const d = (u * std::cos(inside)) + (w * std::sin(inside));
                EXPECT_TRUE(thrusterForbidden(suit, role, ThrusterSide::k_right, d))
                    << static_cast<int>(role) << " k " << k << " toward " << a;
            }
        }
    }
}

/// \brief Directions on a 9^3 lattice: at least a degree outside `k_thruster_forbidden_cone` of
///   every forbidden jet direction means allowed; at least a degree inside it of one means
///   forbidden.
TEST(ThrusterForbiddenTest, FarFromEveryForbiddenDirectionIsAllowedAndNearOneIsForbidden) {
    double const outside = forbiddenConeRad() + k_degree;
    double const inside = forbiddenConeRad() - k_degree;
    int far = 0;
    int near = 0;
    for (auto const& [suit, role] : suitRoles()) {
        if (role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner) continue;
        for (int x = -4; x <= 4; ++x) {
            for (int y = -4; y <= 4; ++y) {
                for (int z = -4; z <= 4; ++z) {
                    if (x == 0 && y == 0 && z == 0) continue;
                    Vec3<double> const d{static_cast<double>(x), static_cast<double>(y),
                                         static_cast<double>(z)};
                    double closest = 10.0;
                    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                        if (!forbiddenBit(suit, role, k)) continue;
                        closest = std::min(closest, angleBetween(d, thrusterJetDirection(
                                                                        k, ThrusterSide::k_right)));
                    }
                    bool const got = thrusterForbidden(suit, role, ThrusterSide::k_right, d);
                    if (closest >= outside) {
                        ++far;
                        EXPECT_FALSE(got) << static_cast<int>(role) << " " << x << y << z;
                    } else if (closest <= inside) {
                        ++near;
                        EXPECT_TRUE(got) << static_cast<int>(role) << " " << x << y << z;
                    }
                }
            }
        }
    }
    EXPECT_GT(far, 0);
    EXPECT_GT(near, 0);
}

TEST(ThrusterForbiddenTest, TheLeftSideIsTheRightSideWithXNegated) {
    for (auto const& [suit, role] : suitRoles()) {
        for (Vec3<double> const& d : latticeDirections()) {
            EXPECT_EQ(thrusterForbidden(suit, role, ThrusterSide::k_left, d),
                      thrusterForbidden(suit, role, ThrusterSide::k_right, mirrored(d)))
                << static_cast<int>(role) << " " << d.x << " " << d.y << " " << d.z;
        }
    }
}

TEST(ThrusterForbiddenTest, IsScaleInvariant) {
    for (auto const& [suit, role] : suitRoles()) {
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            for (Vec3<double> const& d : latticeDirections()) {
                bool const unit = thrusterForbidden(suit, role, side, d);
                EXPECT_EQ(thrusterForbidden(suit, role, side, d * 0.5), unit);
                EXPECT_EQ(thrusterForbidden(suit, role, side, d * 3.0), unit);
            }
        }
    }
}

// --- thrusterForbidden, heel roles: the hull rule ---

bool isHeel(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

/// \brief `thrusterForbidden` for a right-side direction `d` (pod axes `(out, forward, up)`),
///   asserted equal on both sides (left with x negated) and at three scales.
bool heelForbidden(suit::SuitType suit, ThrusterRole role, Vec3<double> const& d) {
    bool const right = thrusterForbidden(suit, role, ThrusterSide::k_right, d);
    EXPECT_EQ(thrusterForbidden(suit, role, ThrusterSide::k_left, mirrored(d)), right);
    EXPECT_EQ(thrusterForbidden(suit, role, ThrusterSide::k_right, d * 0.25), right);
    EXPECT_EQ(thrusterForbidden(suit, role, ThrusterSide::k_left, mirrored(d) * 4.0), right);
    return right;
}

double fireConeRad() {
    return static_cast<double>(k_heel_fire_cone.numerical_value_in(deg)) * k_degree;
}

TEST(ThrusterForbiddenHeelTest, OuterFromDownTowardForwardFlipsAtTheFireCone) {
    for (auto const& [suit, role] : suitRoles()) {
        if (role != ThrusterRole::k_heel_outer) continue;
        for (double const delta : {-1.0, 1.0}) {
            double const a = fireConeRad() + (delta * k_degree);
            Vec3<double> const d{0.0, std::sin(a), -std::cos(a)};
            EXPECT_EQ(heelForbidden(suit, role, d), delta > 0.0) << delta;
        }
    }
}

TEST(ThrusterForbiddenHeelTest, FromBackTowardUpFlipsAtTheFireCone) {
    for (auto const& [suit, role] : suitRoles()) {
        if (!isHeel(role)) continue;
        for (double const delta : {-1.0, 1.0}) {
            double const a = fireConeRad() + (delta * k_degree);
            Vec3<double> const d{0.0, -std::cos(a), std::sin(a)};
            EXPECT_EQ(heelForbidden(suit, role, d), delta > 0.0)
                << static_cast<int>(role) << " " << delta;
        }
    }
}

TEST(ThrusterForbiddenHeelTest, InnerFromDownTowardInwardFlipsAtTheFireCone) {
    for (auto const& [suit, role] : suitRoles()) {
        if (role != ThrusterRole::k_heel_inner) continue;
        for (double const delta : {-1.0, 1.0}) {
            double const a = fireConeRad() + (delta * k_degree);
            Vec3<double> const d{-std::sin(a), 0.0, -std::cos(a)};
            EXPECT_EQ(heelForbidden(suit, role, d), delta > 0.0) << delta;
        }
    }
}

TEST(ThrusterForbiddenHeelTest, ForwardUpAndInwardAreForbiddenOutwardOnlyForTheInnerOrb) {
    for (auto const& [suit, role] : suitRoles()) {
        if (!isHeel(role)) continue;
        EXPECT_TRUE(heelForbidden(suit, role, {0.0, 1.0, 0.0})) << static_cast<int>(role);
        EXPECT_TRUE(heelForbidden(suit, role, {0.0, 0.0, 1.0})) << static_cast<int>(role);
        EXPECT_TRUE(heelForbidden(suit, role, {-1.0, 0.0, 0.0})) << static_cast<int>(role);
        EXPECT_EQ(heelForbidden(suit, role, {1.0, 0.0, 0.0}), role == ThrusterRole::k_heel_inner);
    }
}

/// \brief Mirror rule and scale invariance off the lattice: a 9^3 grid, each direction checked
///   through `heelForbidden`, which asserts both.
TEST(ThrusterForbiddenHeelTest, TheLeftSideMirrorsTheRightAndScaleDoesNotMatter) {
    for (auto const& [suit, role] : suitRoles()) {
        if (!isHeel(role)) continue;
        for (int x = -4; x <= 4; ++x) {
            for (int y = -4; y <= 4; ++y) {
                for (int z = -4; z <= 4; ++z) {
                    if (x == 0 && y == 0 && z == 0) continue;
                    static_cast<void>(heelForbidden(
                        suit, role,
                        {static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)}));
                }
            }
        }
    }
}

// Straight out is in every main's field (the mask allows `(1, 0, 0)` for every main role), on both
// sides, on every suit.
TEST(ThrusterForbiddenTest, StraightOutIsAllowedForEveryMainOnBothSidesAsTheMaskDoes) {
    for (auto const& [suit, role] : suitRoles()) {
        if (!isMainThruster(role)) continue;
        for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
            Vec3<double> const out{side == ThrusterSide::k_right ? 1.0 : -1.0, 0.0, 0.0};
            EXPECT_FALSE(thrusterForbidden(suit, role, side, out))
                << suit::name(suit) << " role " << static_cast<int>(role);
        }
    }
}

// --- isThrusterObstacle ---

TEST(IsThrusterObstacleTest, TheFourArmKindsAreNotObstaclesEveryOtherKindIs) {
    for (int k = 0; k <= static_cast<int>(BodyPartKind::k_foot); ++k) {
        auto const kind = static_cast<BodyPartKind>(k);
        bool const arm = kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
                         kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
        EXPECT_EQ(isThrusterObstacle(kind), !arm) << k;
    }
}

// --- flameObstaclePart ---

BodyPart sphereAt(BodyPartKind kind, int right, int forward, int up, int radius) {
    return BodyPart{.kind = kind,
                    .side = BodySide::k_center,
                    .shape = BodyPartShape::k_sphere,
                    .a = {.right = right * mm, .forward = forward * mm, .up = up * mm},
                    .b = {},
                    .radius = radius * mm};
}

constexpr int k_orb_r = 40;
Vec3<double> const k_origin{0.0, 0.0, 0.0};
Vec3<double> const k_down{0.0, 0.0, -1.0};
MilliMeterF64 const k_flame = 400.0 * mm;

TEST(FlameObstaclePartTest, AnEmptySpanClears) {
    EXPECT_FALSE(flameObstaclePart({}, k_origin, k_orb_r * mm, k_down, k_flame).has_value());
}

TEST(FlameObstaclePartTest, ASphereOnTheAxisIsHitAndTheSameSphereBehindTheOrbIsNot) {
    std::array<BodyPart, 1> const ahead{sphereAt(BodyPartKind::k_chest, 0, 0, -200, 30)};
    std::array<BodyPart, 1> const behind{sphereAt(BodyPartKind::k_chest, 0, 0, 200, 30)};
    EXPECT_EQ(flameObstaclePart(ahead, k_origin, k_orb_r * mm, k_down, k_flame),
              std::optional<std::size_t>{0});
    EXPECT_FALSE(flameObstaclePart(behind, k_origin, k_orb_r * mm, k_down, k_flame).has_value());
}

TEST(FlameObstaclePartTest, TwoHitsGiveTheLowerIndexAndAnArmPartIsIgnored) {
    std::array<BodyPart, 3> const parts{sphereAt(BodyPartKind::k_forearm, 0, 0, -120, 30),
                                        sphereAt(BodyPartKind::k_pelvis, 0, 0, -300, 30),
                                        sphereAt(BodyPartKind::k_thigh, 0, 0, -200, 30)};
    EXPECT_EQ(flameObstaclePart(parts, k_origin, k_orb_r * mm, k_down, k_flame),
              std::optional<std::size_t>{1});
    std::array<BodyPart, 1> const arm_only{sphereAt(BodyPartKind::k_hand, 0, 0, -120, 30)};
    EXPECT_FALSE(flameObstaclePart(arm_only, k_origin, k_orb_r * mm, k_down, k_flame).has_value());
}

/// \brief A sphere beside the outlet sample: its surface `f_0 + margin + 1` from it clears, at `-
///   1` it is hit. The outlet sample and `f_0` must be whole millimetres for the sphere centre.
TEST(FlameObstaclePartTest, ASphereBesideTheOutletClearsJustOutsideTheFlameAndMargin) {
    double const outlet_down = k_pod_outlet_depth_share * k_orb_r;
    double const f0 = thrusterFlameRadiusMm(k_orb_r * mm, 0.0, k_flame.numerical_value_in(mm));
    int const sphere_r = 10;
    ASSERT_DOUBLE_EQ(outlet_down, std::round(outlet_down));
    ASSERT_DOUBLE_EQ(f0, std::round(f0));
    int const up = -static_cast<int>(outlet_down);
    int const reach = static_cast<int>(f0 + k_thruster_clearance_margin_mm) + sphere_r;
    std::array<BodyPart, 1> const clear{
        sphereAt(BodyPartKind::k_chest, reach + 1, 0, up, sphere_r)};
    std::array<BodyPart, 1> const hit{sphereAt(BodyPartKind::k_chest, reach - 1, 0, up, sphere_r)};
    EXPECT_FALSE(flameObstaclePart(clear, k_origin, k_orb_r * mm, k_down, k_flame).has_value());
    EXPECT_EQ(flameObstaclePart(hit, k_origin, k_orb_r * mm, k_down, k_flame),
              std::optional<std::size_t>{0});
}

/// \brief The exhaust is a column of the outlet's width over the whole length: a sphere beside the
///   sample at 0.9 of the length is hit one millimetre inside `f + margin` (where a cone narrowing
///   to its apex would clear it) and clears at exactly `f + margin`.
TEST(FlameObstaclePartTest, NearTheApexTheColumnKeepsTheOutletWidthAndEqualityClears) {
    double const length = k_flame.numerical_value_in(mm);
    double const along = (k_pod_outlet_depth_share * k_orb_r) + (0.9 * length);
    double const f = k_pod_outlet_radius_share * k_orb_r;
    ASSERT_DOUBLE_EQ(along, std::round(along));
    ASSERT_DOUBLE_EQ(f, std::round(f));
    int const sphere_r = 10;
    int const up = -static_cast<int>(along);
    int const reach = static_cast<int>(f + k_thruster_clearance_margin_mm) + sphere_r;
    std::array<BodyPart, 1> const inside{
        sphereAt(BodyPartKind::k_chest, reach - 1, 0, up, sphere_r)};
    std::array<BodyPart, 1> const equal{sphereAt(BodyPartKind::k_chest, reach, 0, up, sphere_r)};
    EXPECT_EQ(flameObstaclePart(inside, k_origin, k_orb_r * mm, k_down, k_flame),
              std::optional<std::size_t>{0});
    EXPECT_FALSE(flameObstaclePart(equal, k_origin, k_orb_r * mm, k_down, k_flame).has_value());
}

TEST(FlameObstaclePartTest, AZeroLengthSamplesOnlyTheOutlet) {
    std::array<BodyPart, 1> const ahead{sphereAt(BodyPartKind::k_chest, 0, 0, -200, 30)};
    EXPECT_FALSE(flameObstaclePart(ahead, k_origin, k_orb_r * mm, k_down, 0.0 * mm).has_value());
    std::array<BodyPart, 1> const at_outlet{sphereAt(BodyPartKind::k_chest, 0, 0, -30, 5)};
    EXPECT_EQ(flameObstaclePart(at_outlet, k_origin, k_orb_r * mm, k_down, 0.0 * mm),
              std::optional<std::size_t>{0});
}

// --- isThrusterObstacle(kind, role) / flameObstaclePart(..., role) ---

TEST(IsThrusterObstacleTest, TheRoleFormDiffersFromTheKindFormExactlyAtAHeelOrbAndTheFoot) {
    for (int k = 0; k <= static_cast<int>(BodyPartKind::k_foot); ++k) {
        auto const kind = static_cast<BodyPartKind>(k);
        for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner,
                                        ThrusterRole::k_main_lower, ThrusterRole::k_shoulder}) {
            bool const heel_foot = isHeelThruster(role) && kind == BodyPartKind::k_foot;
            EXPECT_EQ(isThrusterObstacle(kind, role), isThrusterObstacle(kind) && !heel_foot)
                << k << " role " << static_cast<int>(role);
        }
    }
    EXPECT_TRUE(isThrusterObstacle(BodyPartKind::k_foot));
    EXPECT_FALSE(isThrusterObstacle(BodyPartKind::k_foot, ThrusterRole::k_heel_outer));
    EXPECT_TRUE(isThrusterObstacle(BodyPartKind::k_shin, ThrusterRole::k_heel_outer));
}

// A synthetic leg: one foot box below the orb (index 0), one shin capsule to its right (index 1).
std::array<BodyPart, 2> footAndShin() {
    BodyPart const foot{.kind = BodyPartKind::k_foot,
                        .side = BodySide::k_right,
                        .shape = BodyPartShape::k_box,
                        .a = {.right = 0 * mm, .forward = 0 * mm, .up = -200 * mm},
                        .b = {},
                        .radius = 0 * mm,
                        .half_extents = {.right = 50 * mm, .forward = 50 * mm, .up = 30 * mm}};
    BodyPart const shin{.kind = BodyPartKind::k_shin,
                        .side = BodySide::k_right,
                        .shape = BodyPartShape::k_capsule,
                        .a = {.right = 250 * mm, .forward = 0 * mm, .up = -300 * mm},
                        .b = {.right = 250 * mm, .forward = 0 * mm, .up = 300 * mm},
                        .radius = 40 * mm,
                        .end_radius = 40 * mm,
                        .half_extents = {}};
    return {foot, shin};
}

Vec3<double> const k_right_dir{1.0, 0.0, 0.0};

TEST(FlameObstaclePartRoleTest, AHeelOrbsColumnThroughTheFootOnlyClears) {
    std::array<BodyPart, 2> const parts = footAndShin();
    for (ThrusterRole const heel : {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner}) {
        EXPECT_FALSE(
            flameObstaclePart(parts, k_origin, k_orb_r * mm, k_down, k_flame, heel).has_value());
    }
}

TEST(FlameObstaclePartRoleTest, AMainOrbsColumnThroughTheFootReturnsTheFoot) {
    std::array<BodyPart, 2> const parts = footAndShin();
    for (ThrusterRole const main : {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper}) {
        EXPECT_EQ(flameObstaclePart(parts, k_origin, k_orb_r * mm, k_down, k_flame, main),
                  std::optional<std::size_t>{0});
    }
    EXPECT_EQ(flameObstaclePart(parts, k_origin, k_orb_r * mm, k_down, k_flame,
                                ThrusterRole::k_main_lower),
              flameObstaclePart(parts, k_origin, k_orb_r * mm, k_down, k_flame));
}

TEST(FlameObstaclePartRoleTest, AColumnThroughTheShinReturnsTheShinForAHeelAndAMainRole) {
    std::array<BodyPart, 2> const parts = footAndShin();
    for (ThrusterRole const role :
         {ThrusterRole::k_heel_outer, ThrusterRole::k_heel_inner, ThrusterRole::k_main_lower}) {
        EXPECT_EQ(flameObstaclePart(parts, k_origin, k_orb_r * mm, k_right_dir, k_flame, role),
                  std::optional<std::size_t>{1})
            << static_cast<int>(role);
    }
}

bool isLeg(BodyPartKind kind) {
    return kind == BodyPartKind::k_thigh || kind == BodyPartKind::k_knee_joint ||
           kind == BodyPartKind::k_shin || kind == BodyPartKind::k_ankle_joint ||
           kind == BodyPartKind::k_foot;
}

// On the light, a main's forward-and-down column from its rest centre is blocked on the role-less
// overload, and the role overload reports no leg part for it.
TEST(FlameObstaclePartRoleTest, ALightMainsForwardDownColumnReportsNoLegOnTheRoleOverload) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::span<BodyPart const> const parts = suitBody(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    Vec3<double> const d = normalized(Vec3<double>{0.0, 1.0, -1.0});
    std::size_t mains = 0;
    for (ThrusterGeometry const& pod : pods) {
        if (!isMainThruster(pod.role)) continue;
        ++mains;
        EXPECT_TRUE(flameObstaclePart(parts, centreOf(pod), pod.radius, d, k_long).has_value());
        std::optional<std::size_t> const hit =
            flameObstaclePart(parts, centreOf(pod), pod.radius, d, k_long, pod.role);
        if (hit.has_value()) EXPECT_FALSE(isLeg(parts[*hit].kind)) << *hit;
    }
    EXPECT_GT(mains, 0U);
}

TEST(FlameObstaclePartRoleTest, AnEmptySpanClearsForEveryRole) {
    for (ThrusterRole const role : {ThrusterRole::k_heel_outer, ThrusterRole::k_main_lower}) {
        EXPECT_FALSE(
            flameObstaclePart({}, k_origin, k_orb_r * mm, k_down, k_flame, role).has_value());
    }
}

// --- exhaustClearsBody ---

TEST(ExhaustClearsBodyTest, IsTheFlameObstacleCheckOverTheSuitBody) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            std::vector<Vec3<double>> const dirs = latticeDirections();
            for (std::size_t n = i % 3; n < dirs.size(); n += 3) {
                EXPECT_EQ(
                    exhaustClearsBody(suit, i, dirs[n], k_long),
                    !flameObstaclePart(suitBody(suit),
                                       centreOf(pods[i]) + thrusterSlideMm(suit, pods[i].role,
                                                                           pods[i].side, dirs[n]),
                                       pods[i].radius, dirs[n], k_long, pods[i].role)
                         .has_value())
                    << suit::name(suit) << " pod " << i << " dir " << n;
            }
        }
    }
}

TEST(ExhaustClearsBodyTest, AnExhaustAtTheChestCentreDoesNotClear) {
    for (suit::SuitType const suit : k_suits) {
        Vec3<double> chest{};
        bool found = false;
        for (BodyPart const& p : suitBody(suit)) {
            if (p.kind != BodyPartKind::k_chest) continue;
            chest = {static_cast<double>(p.a.right.numerical_value_in(mm)),
                     static_cast<double>(p.a.forward.numerical_value_in(mm)),
                     static_cast<double>(p.a.up.numerical_value_in(mm))};
            found = true;
        }
        ASSERT_TRUE(found);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            Vec3<double> const toward = normalized(chest - centreOf(pods[i]));
            EXPECT_FALSE(exhaustClearsBody(suit, i, toward, k_long))
                << suit::name(suit) << " pod " << i;
        }
    }
}

// On every shipped suit the right mains clear the body straight down and tilted forward (+y) by
// 2 and 4 degrees, for a 3000 mm flame.
TEST(ExhaustClearsBodyTest, TheRightMainsClearTheBodyDownAndTiltedSlightlyForward) {
    std::size_t mains = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            ThrusterRole const role = pods[i].role;
            bool const main =
                role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
                role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
            if (!main || pods[i].side != ThrusterSide::k_right) continue;
            ++mains;
            for (double const degrees : {0.0, 2.0, 4.0}) {
                double const a = degrees * std::numbers::pi / 180.0;
                Vec3<double> const down_forward{0.0, std::sin(a), -std::cos(a)};
                EXPECT_TRUE(exhaustClearsBody(suit, i, down_forward, k_long))
                    << suit::name(suit) << " pod " << i << " tilt " << degrees;
            }
        }
    }
    EXPECT_GT(mains, 0U);
}

// --- flameClearsOrb ---

/// \brief The clearance distance for a 40 mm orb's flame past a 30 mm orb.
double orbClearance() {
    return 30.0 + (k_pod_outlet_radius_share * k_orb_r) + k_thruster_clearance_margin_mm;
}

TEST(FlameClearsOrbTest, AnOrbInsideTheSegmentBlocksOneBehindTheStartOrPastTheEndDoesNot) {
    double const start = k_pod_outlet_depth_share * k_orb_r;
    double const end = start + k_flame.numerical_value_in(mm);
    EXPECT_FALSE(
        flameClearsOrb(k_origin, k_orb_r * mm, k_down, k_flame, {0.0, 0.0, -200.0}, 30 * mm));
    EXPECT_TRUE(flameClearsOrb(k_origin, k_orb_r * mm, k_down, k_flame,
                               {0.0, 0.0, -start + orbClearance() + 1.0}, 30 * mm));
    EXPECT_TRUE(flameClearsOrb(k_origin, k_orb_r * mm, k_down, k_flame,
                               {0.0, 0.0, -end - orbClearance() - 1.0}, 30 * mm));
}

TEST(FlameClearsOrbTest, ExactlyAtTheClearanceClearsAndOneMillimetreLessDoesNot) {
    double const d = orbClearance();
    EXPECT_TRUE(flameClearsOrb(k_origin, k_orb_r * mm, k_down, k_flame, {d, 0.0, -200.0}, 30 * mm));
    EXPECT_FALSE(
        flameClearsOrb(k_origin, k_orb_r * mm, k_down, k_flame, {d - 1.0, 0.0, -200.0}, 30 * mm));
}

TEST(FlameClearsOrbTest, IsUnchangedByARigidMotionOfAllInputs) {
    Vec3<double> const shift{250.0, -1300.0, 700.0};
    auto const move = [](Vec3<double> const& v) {
        Vec3<double> const y = yawed(v, 37.0 * k_degree);
        double const c = std::cos(23.0 * k_degree);
        double const s = std::sin(23.0 * k_degree);
        return Vec3<double>{y.x, (c * y.y) - (s * y.z), (s * y.y) + (c * y.z)};
    };
    Vec3<double> const centre{12.0, -40.0, 900.0};
    Vec3<double> const axis = normalized(Vec3<double>{0.3, -0.5, -1.0});
    double const clearance = orbClearance();
    int checked = 0;
    for (int a = -6; a <= 6; ++a) {
        for (int b = -6; b <= 6; ++b) {
            Vec3<double> const orb = centre + Vec3<double>{a * 37.0, b * 41.0, -a * b * 9.0};
            bool const plain = flameClearsOrb(centre, k_orb_r * mm, axis, k_flame, orb, 30 * mm);
            bool const near_boundary =
                flameClearsOrb(centre, k_orb_r * mm, axis, k_flame, orb, 31 * mm) != plain ||
                flameClearsOrb(centre, k_orb_r * mm, axis, k_flame, orb, 29 * mm) != plain;
            if (near_boundary) continue;
            ++checked;
            EXPECT_EQ(flameClearsOrb(move(centre) + shift, k_orb_r * mm, move(axis), k_flame,
                                     move(orb) + shift, 30 * mm),
                      plain)
                << a << " " << b << " clearance " << clearance;
        }
    }
    EXPECT_GT(checked, 100);
}

// --- thrusterFieldViolations ---

ThrusterGeometry mainAt(int right, int up) {
    return ThrusterGeometry{.center = {.right = right * mm, .forward = 0 * mm, .up = up * mm},
                            .radius = k_orb_r * mm,
                            .side = ThrusterSide::k_right,
                            .role = ThrusterRole::k_main_lower};
}

TEST(ThrusterFieldViolationsTest, OnePodAloneInEmptySpaceHasNone) {
    std::array<ThrusterGeometry, 1> const pods{mainAt(100, 1000)};
    EXPECT_TRUE(thrusterFieldViolations(suit::SuitType::k_light, {}, pods, k_long).empty());
}

TEST(ThrusterFieldViolationsTest, AnUpperMainFiringDownMeetsTheLowerOneButNotTheReverse) {
    std::array<ThrusterGeometry, 2> const pods{mainAt(100, 1000), mainAt(100, 0)};
    std::vector<FieldViolation> const v =
        thrusterFieldViolations(suit::SuitType::k_light, {}, pods, k_long);
    FieldViolation const down{
        .pod = 0, .direction = jetIndex(0, 0, -1), .kind = FieldObstacleKind::k_orb, .obstacle = 1};
    FieldViolation const up{
        .pod = 1, .direction = jetIndex(0, 0, 1), .kind = FieldObstacleKind::k_orb, .obstacle = 0};
    EXPECT_NE(std::find(v.begin(), v.end(), down), v.end());
    EXPECT_EQ(std::find(v.begin(), v.end(), up), v.end());
}

bool fieldLess(FieldViolation const& a, FieldViolation const& b) {
    if (a.pod != b.pod) return a.pod < b.pod;
    if (a.direction != b.direction) return a.direction < b.direction;
    if (a.kind != b.kind) return a.kind < b.kind;
    return a.obstacle < b.obstacle;
}

TEST(ThrusterFieldViolationsTest, TheSuitFormIsTheSpanFormAndSorted) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<FieldViolation> const v = suitThrusterFieldViolations(suit, k_long);
        EXPECT_EQ(v, thrusterFieldViolations(suit, suitBody(suit), suitThrusters(suit), k_long));
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end(), fieldLess));
        for (FieldViolation const& f : v) {
            EXPECT_FALSE(forbiddenBit(suit, suitThrusters(suit)[f.pod].role, f.direction));
        }
    }
}

std::size_t podOf(suit::SuitType suit, ThrusterRole role, ThrusterSide side) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role == role && pods[i].side == side) return i;
    }
    ADD_FAILURE() << "no pod";
    return 0;
}

// The strict field tests the heavy upper main's inward-back-down jet from the slid centres: no orb
// blocks it there, while from the rest centres the same side's outer lower main does.
TEST(ThrusterFieldViolationsTest, TheHeavyUpperMainsInwardBackDownJetMeetsNoOrbFromSlidCentres) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::size_t const k = jetIndex(-1, -1, -1);
    ASSERT_FALSE(forbiddenBit(suit, ThrusterRole::k_main_upper, k));
    std::vector<FieldViolation> const v =
        thrusterFieldViolations(suit, suitBody(suit), pods, length);
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        SCOPED_TRACE(static_cast<int>(side));
        std::size_t const upper = podOf(suit, ThrusterRole::k_main_upper, side);
        std::size_t const outer = podOf(suit, ThrusterRole::k_main_lower_outer, side);
        for (FieldViolation const& f : v) {
            EXPECT_FALSE(f.pod == upper && f.direction == k && f.kind == FieldObstacleKind::k_orb)
                << "orb " << f.obstacle;
        }
        Vec3<double> const d = thrusterJetDirection(k, side);
        EXPECT_FALSE(flameClearsOrb(centreOf(pods[upper]), pods[upper].radius, d, length,
                                    centreOf(pods[outer]), pods[outer].radius));
    }
}

// The span table goes through the role overload: a thigh in a main's forward-and-down column
// leaves that cell clear for a main and blocks it for a waist orb at the same place; a thigh
// straight below blocks both.
TEST(BuildThrusterClearanceOverloadTest, AMainsForwardDownColumnPassesALegAWaistsDoesNot) {
    Vec3<double> const fd = normalized(Vec3<double>{0.0, 1.0, -1.0});
    std::size_t const cell = thrusterClearanceCell(fd);
    std::size_t const down = thrusterClearanceCell(Vec3<double>{0.0, 0.0, -1.0});
    ASSERT_NEAR(magnitude(thrusterClearanceCellRepresentative(cell) - fd), 0.0, 1e-12);
    std::array<BodyPart, 1> const ahead{sphereAt(BodyPartKind::k_thigh, 0, 200, -200, 30)};
    std::array<BodyPart, 1> const below{sphereAt(BodyPartKind::k_thigh, 0, 0, -250, 30)};
    for (ThrusterRole const role : {ThrusterRole::k_main_lower, ThrusterRole::k_waist}) {
        std::array<ThrusterGeometry, 1> pods{mainAt(0, 0)};
        pods[0].role = role;
        bool const main = isMainThruster(role);
        EXPECT_EQ(buildThrusterClearance(ahead, pods, k_flame).clear[0].test(cell), main)
            << static_cast<int>(role);
        EXPECT_FALSE(buildThrusterClearance(below, pods, k_flame).clear[0].test(down))
            << static_cast<int>(role);
    }
}

// --- thrusterClearanceCellRepresentative ---

TEST(ThrusterClearanceCellRepresentativeTest,
     EveryCellAJetDirectionTouchesMapsBackToItOthersToTheCentre) {
    std::vector<bool> jet_cell(k_thruster_clearance_cells, false);
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        Vec3<double> const g = jetUnit(k);
        std::array<double, 3> const c{g.x, g.y, g.z};
        double const top = std::max({std::fabs(g.x), std::fabs(g.y), std::fabs(g.z)});
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (std::fabs(c[axis]) < top - 1e-12) continue;
            std::array<double, 3> nudged = c;
            nudged[axis] *= 1.0 + 1e-9;
            std::size_t const cell =
                thrusterClearanceCell(Vec3<double>{nudged[0], nudged[1], nudged[2]});
            jet_cell[cell] = true;
            expectDirNear(g, thrusterClearanceCellRepresentative(cell), 1e-12);
        }
    }
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        if (jet_cell[c]) continue;
        expectDirNear(thrusterClearanceCellCenter(c), thrusterClearanceCellRepresentative(c),
                      1e-12);
    }
}

// --- thrusterPodAllows / thrusterFiring at rest ---

std::vector<ThrusterPodInput> restInputs(suit::SuitType suit) {
    std::vector<ThrusterPodInput> inputs;
    for (ThrusterGeometry const& g : suitThrusters(suit)) {
        inputs.push_back({.center_mm = centreOf(g),
                          .right = {1.0, 0.0, 0.0},
                          .forward = {0.0, 1.0, 0.0},
                          .up = {0.0, 0.0, 1.0}});
    }
    return inputs;
}

Vec3<double> const k_heading{0.0, 1.0, 0.0};

TEST(ThrusterPodAllowsTest, IsNotForbiddenClearOfTheBodyAndClearOfEveryOtherOrb) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                Vec3<double> const v = jetUnit(k);
                bool expected = !thrusterForbidden(suit, specs[i].role, specs[i].side, v) &&
                                tableOf(suit).clear[i].test(thrusterClearanceCell(v));
                auto const slid = [&](std::size_t n) {
                    return pods[n].center_mm +
                           thrusterSlideMm(suit, specs[n].role, specs[n].side, v);
                };
                for (std::size_t j = 0; j < pods.size(); ++j) {
                    if (j == i) continue;
                    if (!isThrusterOrbObstacle(specs[i].role, specs[j].role, v)) continue;
                    expected = expected && flameClearsOrb(slid(i), specs[i].radius, v, k_long,
                                                          slid(j), specs[j].radius);
                }
                EXPECT_EQ(thrusterPodAllows(suit, tableOf(suit), pods, i, v, k_long), expected)
                    << suit::name(suit) << " pod " << i << " k " << k;
            }
        }
    }
}

TEST(ThrusterFiringTest, UnlitEveryOrbIsDarkAlongTheIdleAxis) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        auto const fires = thrusterFiring(suit, tableOf(suit), pods, k_heading,
                                          normalized(Vec3<double>{0.0, 1.0, -1.0}), false, k_long);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            EXPECT_FALSE(fires[i].firing) << i;
            expectDirNear(k_thruster_idle_axis, fires[i].axis, 1e-12);
        }
    }
}

/// \brief The split members of rule 3 for `exhaust` at the rest heading.
std::vector<Vec3<double>> splitMembers(Vec3<double> const& exhaust) {
    std::vector<Vec3<double>> members;
    for (Vec3<double> const& h :
         {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0}}) {
        double const c = dot(exhaust, h);
        if (std::abs(c) >= k_thruster_split_min_share) members.push_back(h * (c < 0 ? -1.0 : 1.0));
    }
    return members;
}

bool sameDir(Vec3<double> const& a, Vec3<double> const& b) { return magnitude(a - b) < 1e-9; }

TEST(ThrusterFiringTest, LitAlongEachJetDirectionFollowsTheExactOrSplitRule) {
    int exact = 0;
    int split = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        ThrusterClearance const& table = tableOf(suit);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " k " << k);
            Vec3<double> const e = jetUnit(k);
            auto const fires = thrusterFiring(suit, table, pods, k_heading, e, true, k_long);
            std::size_t allowing = 0;
            for (std::size_t i = 0; i < pods.size(); ++i) {
                allowing += thrusterPodAllows(suit, table, pods, i, e, k_long) ? 1 : 0;
            }
            for (std::size_t i = 0; i < pods.size(); ++i) {
                SCOPED_TRACE(i);
                bool const allows = thrusterPodAllows(suit, table, pods, i, e, k_long);
                if (!fires[i].firing) expectDirNear(e, fires[i].axis, 1e-12);
                if (allowing >= k_thruster_min_firing) {
                    EXPECT_EQ(fires[i].firing, allows);
                    expectDirNear(e, fires[i].axis, 1e-12);
                    continue;
                }
                if (allows) EXPECT_TRUE(fires[i].firing);
                if (!fires[i].firing) continue;
                bool member = sameDir(fires[i].axis, e);
                for (Vec3<double> const& m : splitMembers(e)) {
                    member = member || sameDir(fires[i].axis, m);
                }
                EXPECT_TRUE(member);
                EXPECT_TRUE(thrusterPodAllows(suit, table, pods, i, fires[i].axis, k_long));
            }
            (allowing >= k_thruster_min_firing ? exact : split) += 1;
        }
    }
    EXPECT_GT(exact, 0);
}

/// \brief Rule 3 of `thrusterFiring` exactly, at the rest inputs, over the 124 lattice exhausts on
///   every suit: each non-allowing orb takes the candidate of least coverage, then largest
///   `|c_a|`, then first of right, forward, up. Some cases tie on coverage and on `|c_a|` (the
///   lattice has exactly equal shares), so the last tie-break is exercised.
TEST(ThrusterFiringTest, TheFallbackPicksLeastCoverageThenLargestShareThenRightForwardUp) {
    int ties = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        ThrusterClearance const& table = tableOf(suit);
        auto const ok = [&](std::size_t i, Vec3<double> const& v) {
            return thrusterPodAllows(suit, table, pods, i, v, k_long);
        };
        for (Vec3<double> const& e : latticeDirections()) {
            std::size_t allowing = 0;
            for (std::size_t i = 0; i < pods.size(); ++i) allowing += ok(i, e) ? 1 : 0;
            if (allowing >= k_thruster_min_firing) continue;
            struct Member {
                Vec3<double> m;
                double share;
                std::size_t cov;
            };
            std::vector<Member> members;
            for (Vec3<double> const& h : {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
                                          Vec3<double>{0.0, 0.0, 1.0}}) {
                double const c = dot(e, h);
                if (std::abs(c) < k_thruster_split_min_share) continue;
                Vec3<double> const m = h * (c < 0 ? -1.0 : 1.0);
                std::size_t cov = 0;
                for (std::size_t j = 0; j < pods.size(); ++j) cov += ok(j, m) ? 1 : 0;
                members.push_back({m, std::abs(c), cov});
            }
            auto const fires = thrusterFiring(suit, table, pods, k_heading, e, true, k_long);
            for (std::size_t i = 0; i < pods.size(); ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pod " << i << " e "
                                                  << e.x << " " << e.y << " " << e.z);
                if (ok(i, e)) {
                    EXPECT_TRUE(fires[i].firing);
                    expectDirNear(e, fires[i].axis, 1e-12);
                    continue;
                }
                Member const* best = nullptr;
                int tied = 0;
                for (Member const& m : members) {
                    if (!ok(i, m.m)) continue;
                    if (best == nullptr || m.cov < best->cov ||
                        (m.cov == best->cov && m.share > best->share)) {
                        best = &m;
                        tied = 0;
                    } else if (m.cov == best->cov && m.share == best->share) {
                        ++tied;
                    }
                }
                if (best == nullptr) {
                    EXPECT_FALSE(fires[i].firing);
                    expectDirNear(e, fires[i].axis, 1e-12);
                    continue;
                }
                ties += tied > 0 ? 1 : 0;
                EXPECT_TRUE(fires[i].firing);
                expectDirNear(best->m, fires[i].axis, 1e-12);
            }
        }
    }
    EXPECT_GT(ties, 0);
}

// Jetting up and back on the light (exhaust forward and down): the mains and the shoulders all
// allow the exhaust itself (a jet of their field), so every orb fires along it.
TEST(ThrusterFiringTest, TheLightUpAndBackFiresMainsAndShouldersAlongTheExhaust) {
    suit::SuitType const suit = suit::SuitType::k_light;
    std::vector<ThrusterPodInput> const pods = restInputs(suit);
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    Vec3<double> const exhaust = normalized(Vec3<double>{0.0, 1.0, -1.0});
    auto const fires = thrusterFiring(suit, tableOf(suit), pods, k_heading, exhaust, true, k_long);
    for (std::size_t i = 0; i < specs.size(); ++i) {
        SCOPED_TRACE(i);
        expectDirNear(exhaust, fires[i].axis, 1e-12);
        EXPECT_TRUE(isMainThruster(specs[i].role) || specs[i].role == ThrusterRole::k_shoulder);
        EXPECT_TRUE(fires[i].firing);
    }
}

/// \brief Exhausts with distinct component magnitudes, none near a split share or a cell tie.
std::vector<Vec3<double>> genericExhausts() {
    std::vector<Vec3<double>> out;
    for (Vec3<double> const& d :
         {Vec3<double>{0.11, 0.53, -0.84}, Vec3<double>{-0.62, 0.07, -0.78},
          Vec3<double>{0.71, -0.41, -0.57}, Vec3<double>{-0.08, -0.93, 0.36},
          Vec3<double>{0.88, 0.36, 0.31}, Vec3<double>{-0.47, 0.81, 0.13},
          Vec3<double>{0.03, 0.12, -0.99}, Vec3<double>{-0.91, -0.33, -0.18}}) {
        out.push_back(normalized(d));
    }
    return out;
}

TEST(ThrusterFiringTest, AYawOfAllInputsRotatesTheAxesAndKeepsTheFiringSet) {
    double const yaw = 37.0 * k_degree;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        std::vector<ThrusterPodInput> turned;
        for (ThrusterPodInput const& p : pods) {
            turned.push_back({.center_mm = yawed(p.center_mm, yaw),
                              .right = yawed(p.right, yaw),
                              .forward = yawed(p.forward, yaw),
                              .up = p.up});
        }
        for (Vec3<double> const& e : genericExhausts()) {
            auto const a = thrusterFiring(suit, tableOf(suit), pods, k_heading, e, true, k_long);
            auto const b = thrusterFiring(suit, tableOf(suit), turned, yawed(k_heading, yaw),
                                          yawed(e, yaw), true, k_long);
            for (std::size_t i = 0; i < pods.size(); ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pod " << i);
                EXPECT_EQ(a[i].firing, b[i].firing);
                expectDirNear(yawed(a[i].axis, yaw), b[i].axis, 1e-9);
            }
        }
    }
}

TEST(ThrusterFiringTest, MirroringTheExhaustSwapsMirrorPairs) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        std::vector<Vec3<double>> exhausts = genericExhausts();
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) exhausts.push_back(jetUnit(k));
        for (Vec3<double> const& e : exhausts) {
            auto const a = thrusterFiring(suit, tableOf(suit), pods, k_heading, e, true, k_long);
            auto const b =
                thrusterFiring(suit, tableOf(suit), pods, k_heading, mirrored(e), true, k_long);
            for (std::size_t i = 0; i < pods.size(); ++i) {
                std::size_t const twin = i ^ 1U;
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pod " << i << " e "
                                                  << e.x << " " << e.y << " " << e.z);
                EXPECT_EQ(b[i].firing, a[twin].firing);
                expectDirNear(mirrored(a[twin].axis), b[i].axis, 1e-9);
            }
        }
    }
}

// At rest on the medium and the heavy, no main's straight-down exhaust, tilted forward by 0 to 3
// degrees, is stopped by a foot orb at the full flame length.
TEST(FlameClearsOrbTest, NoMainsDownExhaustTiltedSlightlyForwardMeetsAFootOrb) {
    auto const is_main = [](ThrusterRole r) {
        return r == ThrusterRole::k_main_lower || r == ThrusterRole::k_main_lower_outer ||
               r == ThrusterRole::k_main_upper || r == ThrusterRole::k_main_rear;
    };
    auto const is_foot = [](ThrusterRole r) {
        return r == ThrusterRole::k_heel_outer || r == ThrusterRole::k_heel_inner;
    };
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (ThrusterGeometry const& main : pods) {
            if (!is_main(main.role)) continue;
            for (double deg = 0.0; deg <= 3.0; deg += 0.5) {
                double const a = deg * std::numbers::pi / 180.0;
                Vec3<double> const axis{0.0, std::sin(a), -std::cos(a)};
                for (ThrusterGeometry const& foot : pods) {
                    if (!is_foot(foot.role)) continue;
                    EXPECT_TRUE(flameClearsOrb(centreOf(main), main.radius, axis, length,
                                               centreOf(foot), foot.radius))
                        << suit::name(suit) << " main " << static_cast<int>(main.role) << " " << deg
                        << " deg foot " << static_cast<int>(foot.role);
                }
            }
        }
    }
}

// --- the tucked legs: thrusterTuckStep, thrusterTuckedBody, the stepped tables ---

constexpr double k_tuck_deg = std::numbers::pi / 180.0;

TEST(ThrusterTuckStepTest, IsZeroAtOrBelowZeroAndBelowOneStep) {
    EXPECT_EQ(thrusterTuckStep(0.0), 0U);
    EXPECT_EQ(thrusterTuckStep(-1.0), 0U);
    EXPECT_EQ(thrusterTuckStep(k_thruster_tuck_step * 0.5), 0U);
    EXPECT_EQ(thrusterTuckStep(k_thruster_tuck_step - 1e-6), 0U);
}

TEST(ThrusterTuckStepTest, EachWholeStepStartsAStepAndJustBelowItIsTheLowerOne) {
    for (std::size_t n = 1; n < k_thruster_tuck_steps; ++n) {
        double const boundary = static_cast<double>(n) * k_thruster_tuck_step;
        EXPECT_EQ(thrusterTuckStep(boundary), n);
        EXPECT_EQ(thrusterTuckStep(boundary - 1e-6), n - 1);
        EXPECT_EQ(thrusterTuckStep(boundary + 0.5 * k_thruster_tuck_step),
                  std::min(n, k_thruster_tuck_steps - 1));
    }
}

TEST(ThrusterTuckStepTest, IsCappedAtTheLastStep) {
    std::size_t const last = k_thruster_tuck_steps - 1;
    EXPECT_EQ(thrusterTuckStep(static_cast<double>(last) * k_thruster_tuck_step), last);
    EXPECT_EQ(thrusterTuckStep(static_cast<double>(k_thruster_tuck_steps) * k_thruster_tuck_step),
              last);
    EXPECT_EQ(thrusterTuckStep(10.0), last);
}

TEST(ThrusterTuckStepTest, IsMonotone) {
    std::size_t previous = 0;
    for (int i = 0; i <= 600; ++i) {
        std::size_t const n = thrusterTuckStep(i * 0.1 * k_tuck_deg);
        EXPECT_GE(n, previous);
        previous = n;
    }
}

bool isLegBelowTheHip(BodyPartKind kind) {
    return kind == BodyPartKind::k_thigh || kind == BodyPartKind::k_knee_joint ||
           kind == BodyPartKind::k_shin || kind == BodyPartKind::k_ankle_joint ||
           kind == BodyPartKind::k_foot;
}

bool isFootPod(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

TEST(ThrusterTuckedBodyTest, AtZeroIsTheRestBodyAndPods) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterTuckedBody const body = thrusterTuckedBody(suit, 0.0);
        std::span<BodyPart const> const parts = suitBody(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        ASSERT_EQ(body.parts.size(), parts.size());
        ASSERT_EQ(body.pods.size(), pods.size());
        for (std::size_t i = 0; i < parts.size(); ++i) EXPECT_EQ(body.parts[i], parts[i]) << i;
        for (std::size_t i = 0; i < pods.size(); ++i) EXPECT_EQ(body.pods[i], pods[i]) << i;
    }
}

// Tucked, the counts, order, kinds and roles stay; only the legs below the hip and the foot pods
// move, and the knees and feet move.
TEST(ThrusterTuckedBodyTest, OnlyTheLegsBelowTheHipAndTheFootPodsMove) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const parts = suitBody(suit);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (double const deg : {5.0, 20.0, 40.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << deg);
            ThrusterTuckedBody const body = thrusterTuckedBody(suit, deg * k_tuck_deg);
            ASSERT_EQ(body.parts.size(), parts.size());
            ASSERT_EQ(body.pods.size(), pods.size());
            for (std::size_t i = 0; i < parts.size(); ++i) {
                SCOPED_TRACE(i);
                EXPECT_EQ(body.parts[i].kind, parts[i].kind);
                EXPECT_EQ(body.parts[i].side, parts[i].side);
                EXPECT_EQ(body.parts[i].shape, parts[i].shape);
                EXPECT_EQ(body.parts[i].radius, parts[i].radius);
                if (isLegBelowTheHip(parts[i].kind)) {
                    if (parts[i].kind != BodyPartKind::k_thigh) {
                        EXPECT_NE(body.parts[i].a, parts[i].a);
                    }
                } else {
                    EXPECT_EQ(body.parts[i], parts[i]);
                }
            }
            for (std::size_t i = 0; i < pods.size(); ++i) {
                SCOPED_TRACE(i);
                EXPECT_EQ(body.pods[i].role, pods[i].role);
                EXPECT_EQ(body.pods[i].side, pods[i].side);
                EXPECT_EQ(body.pods[i].radius, pods[i].radius);
                if (isFootPod(pods[i].role)) {
                    EXPECT_NE(body.pods[i].center, pods[i].center);
                } else {
                    EXPECT_EQ(body.pods[i], pods[i]);
                }
            }
        }
    }
}

// Displacement of `kind`'s `a` on `side` between the rest body and `body`.
FrameOffsetMm partShift(std::span<BodyPart const> rest, ThrusterTuckedBody const& body,
                        BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < rest.size(); ++i) {
        if (rest[i].kind != kind || rest[i].side != side) continue;
        return {body.parts[i].a.right - rest[i].a.right,
                body.parts[i].a.forward - rest[i].a.forward, body.parts[i].a.up - rest[i].a.up};
    }
    ADD_FAILURE() << "no part " << static_cast<int>(kind);
    return {};
}

TEST(ThrusterTuckedBodyTest, BothSidesMoveAlikeMirroredAndTheFeetForwardAndUp) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const parts = suitBody(suit);
        for (double const deg : {10.0, 25.0, 40.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << deg);
            ThrusterTuckedBody const body = thrusterTuckedBody(suit, deg * k_tuck_deg);
            for (BodyPartKind const kind :
                 {BodyPartKind::k_knee_joint, BodyPartKind::k_shin, BodyPartKind::k_foot}) {
                FrameOffsetMm const l = partShift(parts, body, kind, BodySide::k_left);
                FrameOffsetMm const r = partShift(parts, body, kind, BodySide::k_right);
                EXPECT_EQ(l.right, -r.right);
                EXPECT_EQ(l.forward, r.forward);
                EXPECT_EQ(l.up, r.up);
                EXPECT_GT(r.forward, 0 * mm);
                EXPECT_GT(r.up, 0 * mm);
            }
        }
    }
}

// The knee moves by the flight rule's foot step for the same tuck, within the whole-mm rounding.
TEST(ThrusterTuckedBodyTest, TheKneeMovesByTheFlightTuckStep) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const parts = suitBody(suit);
        for (double const deg : {10.0, 25.0, 40.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << deg);
            ThrusterTuckedBody const body = thrusterTuckedBody(suit, deg * k_tuck_deg);
            FootStep const step = flightTuckStep(suit, deg * k_tuck_deg);
            for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
                FrameOffsetMm const s = partShift(parts, body, BodyPartKind::k_knee_joint, side);
                EXPECT_QUANTITY_NEAR(Length{s.forward}, step.forward, 1.0 * mm);
                EXPECT_QUANTITY_NEAR(Length{s.up}, step.lift, 1.0 * mm);
                EXPECT_QUANTITY_EQ(Length{s.right}, 0.0 * mm);
            }
        }
    }
}

void expectSameTable(ThrusterClearance const& a, ThrusterClearance const& b) {
    ASSERT_EQ(a.pods, b.pods);
    for (std::size_t i = 0; i < k_max_thrusters; ++i) EXPECT_EQ(a.clear[i], b.clear[i]) << i;
}

TEST(BuildThrusterClearanceTuckTest, StepZeroIsTheRestTableBitForBit) {
    for (suit::SuitType const suit : k_suits) {
        for (double const length :
             {0.0, 1000.0, static_cast<double>(k_thruster_flame_length.numerical_value_in(mm))}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << length);
            expectSameTable(buildThrusterClearance(suit, 0, length * mm),
                            buildThrusterClearance(suit, length * mm));
        }
    }
}

TEST(BuildThrusterClearanceTuckTest, EveryStepCoversExactlyTheSuitsPods) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            ThrusterClearance const table = buildThrusterClearance(suit, n, length);
            EXPECT_EQ(table.pods, suitThrusters(suit).size());
            for (std::size_t i = table.pods; i < k_max_thrusters; ++i)
                EXPECT_TRUE(table.clear[i].none());
        }
    }
}

TEST(BuildThrusterClearanceTuckTest, EveryMainKeepsItsStraightDownCellClearAtEveryStep) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    std::size_t const down = thrusterClearanceCell(Vec3<double>{0.0, 0.0, -1.0});
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            ThrusterClearance const table = buildThrusterClearance(suit, n, length);
            for (std::size_t i = 0; i < pods.size(); ++i) {
                ThrusterRole const r = pods[i].role;
                if (r != ThrusterRole::k_main_lower && r != ThrusterRole::k_main_upper &&
                    r != ThrusterRole::k_main_lower_outer && r != ThrusterRole::k_main_rear) {
                    continue;
                }
                EXPECT_TRUE(table.clear[i].test(down))
                    << suit::name(suit) << " step " << n << " pod " << i;
            }
        }
    }
}

// The pack is carved for a chest orb's open cells whose flame from the slid centre clears the rest
// body or the body with the legs seated at some tuck step (the role overload, packBodyOutsideMm),
// so those cells clear the pack.
TEST(ExhaustClearsPackTest, EveryOpenRepresentativeAChestOrbClearsAtRestOrTuckedClearsThePack) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterTuckedBody> tucked;
        for (std::size_t n = 1; n < k_thruster_tuck_steps; ++n)
            tucked.push_back(
                thrusterTuckedBody(suit, static_cast<double>(n) * k_thruster_tuck_step));
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (thrusterBone(pods[i]) != Bone::k_chest) continue;
            Vec3<double> const c = centreOf(pods[i]);
            for (std::size_t cell = 0; cell < k_thruster_clearance_cells; ++cell) {
                if (!thrusterCellOpen(suit, pods[i].role, pods[i].side, cell)) continue;
                Vec3<double> const e = thrusterClearanceCellRepresentative(cell);
                Vec3<double> const slid = c + thrusterSlideMm(suit, pods[i].role, pods[i].side, e);
                bool const at_rest = !flameObstaclePart(suitBody(suit), slid, pods[i].radius, e,
                                                        length, pods[i].role)
                                          .has_value();
                bool on_tucked = false;
                for (ThrusterTuckedBody const& body : tucked) {
                    if (!flameObstaclePart(body.parts, slid, pods[i].radius, e, length,
                                           pods[i].role)
                             .has_value()) {
                        on_tucked = true;
                        break;
                    }
                }
                if (!at_rest && !on_tucked) continue;
                EXPECT_TRUE(exhaustClearsPack(suit, i, e, length))
                    << suit::name(suit) << " pod " << i << " cell " << cell
                    << (at_rest ? " rest" : " tucked");
            }
        }
    }
}

bool isMainRole(ThrusterRole r) {
    return r == ThrusterRole::k_main_lower || r == ThrusterRole::k_main_upper ||
           r == ThrusterRole::k_main_lower_outer || r == ThrusterRole::k_main_rear;
}

// The flight claim: at every forward lean up to k_air_lean_max (half degrees and the end), the
// table of the flight tuck's step clears every main's straight-down-in-the-world cell.
TEST(BuildThrusterClearanceTuckTest, EveryMainClearsWorldDownAtEveryFlightLean) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    std::vector<double> leans;
    for (int k = 0; static_cast<double>(k) * 0.5 * k_tuck_deg < k_air_lean_max; ++k)
        leans.push_back(static_cast<double>(k) * 0.5 * k_tuck_deg);
    leans.push_back(k_air_lean_max);
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<ThrusterClearance> tables;
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n)
            tables.push_back(buildThrusterClearance(suit, n, length));
        std::size_t mains = 0;
        for (double const t : leans) {
            ThrusterClearance const& table = tables[thrusterTuckStep(flightTuck(t))];
            std::size_t const cell =
                thrusterClearanceCell(Vec3<double>{0.0, std::sin(t), -std::cos(t)});
            for (std::size_t i = 0; i < pods.size(); ++i) {
                if (!isMainRole(pods[i].role)) continue;
                ++mains;
                EXPECT_TRUE(table.clear[i].test(cell))
                    << suit::name(suit) << " pod " << i << " lean " << t / k_tuck_deg;
            }
        }
        EXPECT_GT(mains, 0U) << suit::name(suit);
    }
}

// --- the heavy's shoulder flame beside the waist orb ---

// The right twin of `role` on `suit`, by its index in `suitThrusters`.
std::size_t rightPodOf(suit::SuitType suit, ThrusterRole role) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role == role && pods[i].side == ThrusterSide::k_right) return i;
    }
    return pods.size();
}

// The exhaust straight down tilted by `degrees` in the forward-up plane (positive: forward).
Vec3<double> tiltedDown(double degrees) {
    double const t = degrees * std::numbers::pi / 180.0;
    return {0.0, std::sin(t), -std::cos(t)};
}

// Every sample of flameObstaclePart's column from the heavy's shoulder pod, straight down tilted
// forward or backward by whole degrees up to 40 (and the air lean), keeps the exhaust radius plus
// the margin from the waist orb's ball.
TEST(HeavyShoulderFlameTest, TheTiltedStraightDownColumnPassesBesideTheWaistOrb) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    std::span<ThrusterGeometry const> const pods = suitThrusters(heavy);
    std::size_t const s = rightPodOf(heavy, ThrusterRole::k_shoulder);
    std::size_t const w = rightPodOf(heavy, ThrusterRole::k_waist);
    ASSERT_LT(s, pods.size());
    ASSERT_LT(w, pods.size());
    Vec3<double> const c = centreOf(pods[s]);
    Vec3<double> const waist = centreOf(pods[w]);
    double const r = static_cast<double>(pods[s].radius.numerical_value_in(mm));
    double const waist_r = static_cast<double>(pods[w].radius.numerical_value_in(mm));
    double const need = waist_r + (k_pod_outlet_radius_share * r) + k_thruster_clearance_margin_mm;
    double const length = static_cast<double>(k_thruster_flame_length.numerical_value_in(mm));
    double const lean_deg = k_air_lean_max / k_body_motion_degree;
    std::vector<double> tilts;
    for (int d = 0; d <= std::max(40, static_cast<int>(std::ceil(lean_deg))); ++d)
        tilts.push_back(d);
    tilts.push_back(lean_deg);
    for (double const deg : tilts) {
        for (double const sign : {1.0, -1.0}) {
            Vec3<double> const e = tiltedDown(sign * deg);
            for (int k = 0;; ++k) {
                double const a = std::min(10.0 * k, length);
                double const along = (k_pod_outlet_depth_share * r) + a;
                Vec3<double> const p{c.x + (e.x * along), c.y + (e.y * along), c.z + (e.z * along)};
                double const dx = p.x - waist.x;
                double const dy = p.y - waist.y;
                double const dz = p.z - waist.z;
                EXPECT_GE(std::sqrt((dx * dx) + (dy * dy) + (dz * dz)), need)
                    << "tilt " << sign * deg << " sample " << k;
                if (a >= length) break;
            }
        }
    }
}

// Smoke: the heavy's clearance table, built as the 3D backend builds it, leaves the right shoulder
// pod's straight-down cell and its cell tilted forward by the air lean clear.
TEST(HeavyShoulderFlameTest, SmokeTheClearanceTableKeepsTheShoulderDownAndLeanedCellsClear) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    ThrusterClearance const table = buildThrusterClearance(heavy, k_thruster_flame_length);
    std::size_t const s = rightPodOf(heavy, ThrusterRole::k_shoulder);
    ASSERT_LT(s, table.pods);
    EXPECT_TRUE(table.clear[s].test(thrusterClearanceCell(tiltedDown(0.0))));
    double const lean_deg = k_air_lean_max / k_body_motion_degree;
    EXPECT_TRUE(table.clear[s].test(thrusterClearanceCell(tiltedDown(lean_deg))));
}

// --- the heel-orb rule in thrusterPodAllows / thrusterFieldViolations ---

Vec3<double> downTiltedForward(double degrees) {
    return {0.0, std::sin(degrees * k_degree), -std::cos(degrees * k_degree)};
}

bool isMainPod(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

bool isHeelPod(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

std::optional<std::size_t> firstPodOf(std::span<ThrusterGeometry const> specs,
                                      bool (*pred)(ThrusterRole), std::size_t skip = SIZE_MAX) {
    for (std::size_t n = 0; n < specs.size(); ++n) {
        if (n != skip && pred(specs[n].role)) return n;
    }
    return std::nullopt;
}

// Straight down and tilted forward up to 30 degrees, every main fires wherever its field and its
// table cell allow: no orb of the suit blocks it there.
TEST(ThrusterPodAllowsHeelRuleTest, EveryMainFiresDownTiltedForwardWhereFieldAndCellAllow) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ThrusterPodInput> const pods = restInputs(suit);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (!isMainPod(specs[i].role)) continue;
            for (int a = 0; a <= 30; ++a) {
                Vec3<double> const v = downTiltedForward(a);
                if (thrusterForbidden(suit, specs[i].role, specs[i].side, v)) continue;
                if (!tableOf(suit).clear[i].test(thrusterClearanceCell(v))) continue;
                EXPECT_TRUE(thrusterPodAllows(suit, tableOf(suit), pods, i, v, k_long))
                    << suit::name(suit) << " pod " << i << " a " << a;
            }
        }
    }
}

/// \brief `pods` at rest with pod `j` moved so that, slid for `v`, it sits `along` mm down pod
///   `i`'s slid column along `v` (identity frames).
std::vector<ThrusterPodInput> withPodInColumn(suit::SuitType suit, std::size_t i, std::size_t j,
                                              Vec3<double> const& v, double along) {
    std::vector<ThrusterPodInput> pods = restInputs(suit);
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    Vec3<double> const slid_i =
        pods[i].center_mm + thrusterSlideMm(suit, specs[i].role, specs[i].side, v);
    pods[j].center_mm =
        slid_i + (v * along) - thrusterSlideMm(suit, specs[j].role, specs[j].side, v);
    return pods;
}

/// \brief The first forward-and-down tilt (1..30 degrees) along which main pod `i` fires at rest.
std::optional<Vec3<double>> allowedForwardDown(suit::SuitType suit, std::size_t i) {
    std::vector<ThrusterPodInput> const pods = restInputs(suit);
    for (int a = 1; a <= 30; ++a) {
        Vec3<double> const v = downTiltedForward(a);
        if (thrusterPodAllows(suit, tableOf(suit), pods, i, v, k_long)) return v;
    }
    return std::nullopt;
}

TEST(ThrusterPodAllowsHeelRuleTest, ANonHeelOrbInAMainsForwardDownColumnStillBlocks) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        std::optional<std::size_t> const i = firstPodOf(specs, isMainPod);
        ASSERT_TRUE(i.has_value()) << suit::name(suit);
        std::optional<std::size_t> const j = firstPodOf(specs, isMainPod, *i);
        ASSERT_TRUE(j.has_value()) << suit::name(suit);
        std::optional<Vec3<double>> const v = allowedForwardDown(suit, *i);
        ASSERT_TRUE(v.has_value()) << suit::name(suit);
        std::vector<ThrusterPodInput> const pods = withPodInColumn(suit, *i, *j, *v, 500.0);
        EXPECT_FALSE(thrusterPodAllows(suit, tableOf(suit), pods, *i, *v, k_long))
            << suit::name(suit);
    }
}

TEST(ThrusterPodAllowsHeelRuleTest, AHeelOrbInAMainsForwardDownColumnDoesNotBlock) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        std::optional<std::size_t> const i = firstPodOf(specs, isMainPod);
        std::optional<std::size_t> const j = firstPodOf(specs, isHeelPod);
        if (!j.has_value()) continue;  // a suit without heel orbs
        ASSERT_TRUE(i.has_value()) << suit::name(suit);
        std::optional<Vec3<double>> const v = allowedForwardDown(suit, *i);
        ASSERT_TRUE(v.has_value()) << suit::name(suit);
        std::vector<ThrusterPodInput> const pods = withPodInColumn(suit, *i, *j, *v, 500.0);
        EXPECT_TRUE(thrusterPodAllows(suit, tableOf(suit), pods, *i, *v, k_long))
            << suit::name(suit);
    }
}

TEST(ThrusterPodAllowsHeelRuleTest, AHeelOrbStraightBelowAMainBlocksItsStraightDownExhaust) {
    Vec3<double> const down{0.0, 0.0, -1.0};
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        std::optional<std::size_t> const j = firstPodOf(specs, isHeelPod);
        if (!j.has_value()) continue;  // a suit without heel orbs
        bool checked = false;
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (!isMainPod(specs[i].role)) continue;
            if (!thrusterPodAllows(suit, tableOf(suit), restInputs(suit), i, down, k_long)) {
                continue;
            }
            checked = true;
            std::vector<ThrusterPodInput> const pods = withPodInColumn(suit, i, *j, down, 500.0);
            EXPECT_FALSE(thrusterPodAllows(suit, tableOf(suit), pods, i, down, k_long))
                << suit::name(suit) << " pod " << i;
        }
        EXPECT_TRUE(checked) << suit::name(suit);
    }
}

ThrusterGeometry podAt(Vec3<double> const& c, ThrusterRole role) {
    return ThrusterGeometry{.center = {.right = static_cast<int>(std::lround(c.x)) * mm,
                                       .forward = static_cast<int>(std::lround(c.y)) * mm,
                                       .up = static_cast<int>(std::lround(c.z)) * mm},
                            .radius = k_orb_r * mm,
                            .side = ThrusterSide::k_right,
                            .role = role};
}

bool hasOrbEntry(std::vector<FieldViolation> const& v, std::size_t pod, std::size_t k,
                 std::size_t obstacle) {
    FieldViolation const want{
        .pod = pod, .direction = k, .kind = FieldObstacleKind::k_orb, .obstacle = obstacle};
    return std::find(v.begin(), v.end(), want) != v.end();
}

// A main's allowed forward-and-down jet with a second orb in its column: a heel orb there is no
// orb violation, a main orb there is.
TEST(ThrusterFieldViolationsTest, AHeelOrbInAMainsForwardDownJetIsNoOrbViolationAMainIs) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    ThrusterRole const main = ThrusterRole::k_main_lower;
    std::optional<std::size_t> jet;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        if (g.forward > 0 && g.up < 0 && !forbiddenBit(suit, main, k)) {
            jet = k;
            break;
        }
    }
    ASSERT_TRUE(jet.has_value());
    Vec3<double> const d = thrusterJetDirection(*jet, ThrusterSide::k_right);
    Vec3<double> const c_main{100.0, 0.0, 1000.0};
    Vec3<double> const target =
        c_main + thrusterJetSlideMm(suit, main, ThrusterSide::k_right, *jet) + (d * 500.0);
    for (ThrusterRole const other : {ThrusterRole::k_heel_outer, ThrusterRole::k_main_upper}) {
        std::array<ThrusterGeometry, 2> const pods{
            podAt(c_main, main),
            podAt(target - thrusterSlideMm(suit, other, ThrusterSide::k_right, d), other)};
        std::vector<FieldViolation> const v = thrusterFieldViolations(suit, {}, pods, k_long);
        EXPECT_EQ(hasOrbEntry(v, 0, *jet, 1), !isHeelPod(other)) << static_cast<int>(other);
    }
}

// Smoke: the medium at rest, lit along straight down tilted 8 degrees forward: both upper mains
// fire.
TEST(ThrusterFiringTest, TheMediumsUpperMainsFireDownTiltedEightDegreesForward) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    std::vector<ThrusterPodInput> const pods = restInputs(suit);
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    auto const fires =
        thrusterFiring(suit, tableOf(suit), pods, k_heading, downTiltedForward(8.0), true, k_long);
    int uppers = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (specs[i].role != ThrusterRole::k_main_upper) continue;
        ++uppers;
        EXPECT_TRUE(fires[i].firing) << "pod " << i;
    }
    EXPECT_EQ(uppers, 2);
}

// --- shoulder pass slide: clearance between level forward and forward-down ---

// Every suit, both shoulder orbs at rest, along `normalized(±o, cos t, -sin t)` with `o` in
// [0, 0.4] (0.01 steps, outward: the sign of the orb's side) and `t` in [0, 45] degrees (0.25
// steps): the exhaust from the slid centre clears the body, the pack and every other orb slid for
// the same direction.
TEST(ShoulderPassClearance, EveryShoulderExhaustBetweenForwardAndForwardDownIsClear) {
    MilliMeterF64 const length = MilliMeterF64{k_thruster_flame_length};
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        auto const centre_mm = [](ThrusterGeometry const& g) {
            return Vec3<double>{static_cast<double>(g.center.right.numerical_value_in(mm)),
                                static_cast<double>(g.center.forward.numerical_value_in(mm)),
                                static_cast<double>(g.center.up.numerical_value_in(mm))};
        };
        auto const slid = [&](ThrusterGeometry const& g, Vec3<double> const& e) {
            Vec3<double> const c = centre_mm(g);
            Vec3<double> const s = thrusterSlideMm(suit, g.role, g.side, e);
            return Vec3<double>{c.x + s.x, c.y + s.y, c.z + s.z};
        };
        int shoulders = 0;
        int failures = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role != ThrusterRole::k_shoulder) continue;
            ++shoulders;
            for (int ti = 0; ti <= 180; ++ti) {
                double const t = ti * 0.25 * std::numbers::pi / 180.0;
                for (int oi = 0; oi <= 40; ++oi) {
                    double const o = (pods[i].side == ThrusterSide::k_left ? -0.01 : 0.01) * oi;
                    double const n = std::sqrt((o * o) + 1.0);
                    Vec3<double> const e{o / n, std::cos(t) / n, -std::sin(t) / n};
                    bool ok = exhaustClearsBody(suit, i, e, length) &&
                              exhaustClearsPack(suit, i, e, length);
                    Vec3<double> const ci = slid(pods[i], e);
                    for (std::size_t j = 0; ok && j < pods.size(); ++j) {
                        if (j == i || !isThrusterOrbObstacle(pods[i].role, pods[j].role, e)) {
                            continue;
                        }
                        ok = flameClearsOrb(ci, pods[i].radius, e, length, slid(pods[j], e),
                                            pods[j].radius);
                    }
                    if (!ok && ++failures <= 10) {
                        ADD_FAILURE() << "pod " << i << " t " << ti * 0.25 << " o " << o;
                    }
                }
            }
        }
        EXPECT_EQ(shoulders, 2);
        EXPECT_EQ(failures, 0);
    }
}

/// \brief A seeded uniform draw in `[lo, hi)` from the raw engine bits (portable across
///   standard libraries, unlike `std::uniform_real_distribution`).
double draw(std::mt19937_64& rng, double lo, double hi) {
    double const u = static_cast<double>(rng() >> 11U) * 0x1.0p-53;
    return lo + ((hi - lo) * u);
}

/// \brief `v` rotated by `angle` about the unit `axis` (Rodrigues).
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return (v * c) + (cross(axis, v) * s) + (axis * (dot(axis, v) * (1.0 - c)));
}

/// \brief A random unit vector, uniform on the sphere.
Vec3<double> randomUnit(std::mt19937_64& rng) {
    double const z = draw(rng, -1.0, 1.0);
    double const a = draw(rng, 0.0, 2.0 * std::numbers::pi);
    double const r = std::sqrt(1.0 - (z * z));
    return {r * std::cos(a), r * std::sin(a), z};
}

/// \brief One posed case of `thrusterFiring`'s inputs.
struct PosedCase {
    std::vector<ThrusterPodInput> pods;
    Vec3<double> heading;
    Vec3<double> exhaust;
    bool lit = true;
};

/// \brief A body yaw and tilt (up to 0.6 rad) applied to the rest pods, a bone tilt (up to
///   0.35 rad) per pod, a small centre offset, an exhaust biased down in half the cases and unlit
///   in about 10 %.
PosedCase posedCase(suit::SuitType suit, std::mt19937_64& rng) {
    double const yaw = draw(rng, -std::numbers::pi, std::numbers::pi);
    double const tilt_dir = draw(rng, -std::numbers::pi, std::numbers::pi);
    Vec3<double> const tilt_axis{std::cos(tilt_dir), std::sin(tilt_dir), 0.0};
    double const tilt = draw(rng, 0.0, 0.6);
    Vec3<double> const z_axis{0.0, 0.0, 1.0};
    auto const body = [&](Vec3<double> const& v) {
        return rotated(rotated(v, z_axis, yaw), tilt_axis, tilt);
    };
    PosedCase out;
    out.heading = rotated(Vec3<double>{0.0, 1.0, 0.0}, z_axis, yaw);
    for (ThrusterGeometry const& g : suitThrusters(suit)) {
        Vec3<double> const bone_axis = randomUnit(rng);
        double const bone = draw(rng, 0.0, 0.35);
        auto const posed = [&](Vec3<double> const& v) { return rotated(body(v), bone_axis, bone); };
        Vec3<double> const offset{draw(rng, -30.0, 30.0), draw(rng, -30.0, 30.0),
                                  draw(rng, -30.0, 30.0)};
        out.pods.push_back({.center_mm = body(centreOf(g)) + offset,
                            .right = posed({1.0, 0.0, 0.0}),
                            .forward = posed({0.0, 1.0, 0.0}),
                            .up = posed({0.0, 0.0, 1.0})});
    }
    Vec3<double> e = randomUnit(rng);
    if (draw(rng, 0.0, 1.0) < 0.5) e.z = -std::abs(e.z) - 1.0;
    out.exhaust = normalized(e);
    out.lit = draw(rng, 0.0, 1.0) >= 0.1;
    return out;
}

/// \brief `thrusterFiring`'s result rebuilt from `thrusterPodAllows` by the header's rules 1-3.
std::array<ThrusterFire, k_max_thrusters> firingByTheRules(suit::SuitType suit,
                                                           ThrusterClearance const& clearance,
                                                           PosedCase const& c,
                                                           MilliMeterF64 length) {
    std::array<ThrusterFire, k_max_thrusters> out{};
    std::span<ThrusterPodInput const> const pods = c.pods;
    std::size_t const n = pods.size();
    auto const ok = [&](std::size_t i, Vec3<double> const& v) {
        return thrusterPodAllows(suit, clearance, pods, i, v, length);
    };
    if (!c.lit) {
        Vec3<double> const a = k_thruster_idle_axis;
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = {(pods[i].right * a.x) + (pods[i].forward * a.y) + (pods[i].up * a.z), false};
        }
        return out;
    }
    std::array<bool, k_max_thrusters> in_e{};
    std::size_t e_count = 0;
    for (std::size_t i = 0; i < n; ++i) {
        in_e[i] = ok(i, c.exhaust);
        e_count += in_e[i] ? 1 : 0;
    }
    for (std::size_t i = 0; i < n; ++i) out[i] = {c.exhaust, in_e[i]};
    if (e_count >= k_thruster_min_firing) return out;
    Vec3<double> const hf = c.heading;
    std::array<Vec3<double>, 3> const h = {Vec3<double>{hf.y, -hf.x, 0.0}, hf,
                                           Vec3<double>{0.0, 0.0, 1.0}};
    struct Member {
        Vec3<double> m;
        double share;
        std::size_t cov;
    };
    std::vector<Member> members;
    for (Vec3<double> const& ha : h) {
        double const ca = dot(c.exhaust, ha);
        if (std::abs(ca) < k_thruster_split_min_share) continue;
        Member mem{ca < 0.0 ? ha * -1.0 : ha, std::abs(ca), 0};
        for (std::size_t j = 0; j < n; ++j) mem.cov += ok(j, mem.m) ? 1 : 0;
        members.push_back(mem);
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (in_e[i]) continue;
        std::optional<std::size_t> best;
        for (std::size_t a = 0; a < members.size(); ++a) {
            if (!ok(i, members[a].m)) continue;
            if (!best || members[a].cov < members[*best].cov ||
                (members[a].cov == members[*best].cov && members[a].share > members[*best].share)) {
                best = a;
            }
        }
        if (best) out[i] = {members[*best].m, true};
    }
    return out;
}

bool bitwiseEqual(Vec3<double> const& a, Vec3<double> const& b) {
    return std::bit_cast<std::uint64_t>(a.x) == std::bit_cast<std::uint64_t>(b.x) &&
           std::bit_cast<std::uint64_t>(a.y) == std::bit_cast<std::uint64_t>(b.y) &&
           std::bit_cast<std::uint64_t>(a.z) == std::bit_cast<std::uint64_t>(b.z);
}

TEST(ThrusterFiringTest, PosedInputsFollowTheRulesOverPodAllowsBitForBit) {
    MilliMeterF64 const length{k_thruster_flame_length};
    constexpr int k_cases = 20000;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ThrusterClearance const clearance = buildThrusterClearance(suit, length);
        std::mt19937_64 rng{0x5eedU + static_cast<std::uint64_t>(suit)};
        int member_path = 0;
        int mismatches = 0;
        for (int n = 0; n < k_cases; ++n) {
            PosedCase const c = posedCase(suit, rng);
            auto const got =
                thrusterFiring(suit, clearance, c.pods, c.heading, c.exhaust, c.lit, length);
            auto const want = firingByTheRules(suit, clearance, c, length);
            bool member = false;
            for (std::size_t i = 0; i < k_max_thrusters; ++i) {
                if (want[i].firing && !bitwiseEqual(want[i].axis, c.exhaust)) member = true;
                if (got[i].firing != want[i].firing || !bitwiseEqual(got[i].axis, want[i].axis)) {
                    if (++mismatches <= 5) ADD_FAILURE() << "case " << n << " orb " << i;
                }
            }
            member_path += member ? 1 : 0;
        }
        EXPECT_EQ(mismatches, 0);
        EXPECT_GT(member_path, 0) << "no case reached the member path (rule 3)";
    }
}

}  // namespace
}  // namespace unbound
