/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/speed_lance.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <optional>

#include "unbound/common/angle.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi_v<double>;
constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};
constexpr double k_yaws[] = {0.0, k_pi / 2.0, 0.7};
// 0, +-60 degrees and both ends of the view-pitch range (the pitch quantum's +-pi/2 clamp).
constexpr double k_pitches[] = {0.0, k_pi / 3.0, -k_pi / 3.0, k_pi / 2.0, -k_pi / 2.0};

PlayerState agent(suit::SuitType suit, Vec3Point<ExactLength> feet, double yaw, double pitch) {
    PlayerState s;
    s.spawn.suit_type = suit;
    s.live.body.position = feet;
    s.live.look.view_yaw = yawToQuantum(yaw);
    s.live.look.view_pitch = pitchToQuantum(pitch);
    return s;
}

PlayerState agentAt(suit::SuitType suit, Vec3Point<ExactLength> feet) {
    return agent(suit, feet, 0.0, 0.0);
}

Vec3Point<ExactLength> origin() { return {0 * mm, 0 * mm, 0 * mm}; }

Vec3<Length> mmVec(double x, double y, double z) {
    return Vec3<Length>{MilliMeterF64{x * mm}, MilliMeterF64{y * mm}, MilliMeterF64{z * mm}};
}

double radiusMm(suit::SuitType suit) { return suitCapsule(suit).radiusMm().numerical_value_in(mm); }

double segmentMm(suit::SuitType suit) {
    return suitCapsule(suit).segmentLengthMm().numerical_value_in(mm);
}

// A horizontal lance along +x at height `z_mm` and lateral offset `y_mm`, tip at `tip_x_mm`.
SpeedLanceAxis levelAxis(double tip_x_mm, double y_mm, double z_mm) {
    double const length = MilliMeterF64{k_speed_lance_length}.numerical_value_in(mm);
    return SpeedLanceAxis{
        mmVec(tip_x_mm - length, y_mm, z_mm), mmVec(tip_x_mm, y_mm, z_mm), {1.0, 0.0, 0.0}};
}

void expectSamePoint(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, 1e-6 * m);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, 1e-6 * m);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, 1e-6 * m);
}

TEST(SpeedLanceAxisTest, TipIsOnTheViewRayAtTheTipDistance) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws) {
            for (double const pitch : k_pitches) {
                PlayerState const s = agent(suit, origin(), yaw, pitch);
                SpeedLanceAxis const axis = speedLanceAxis(s);
                Vec3<Length> const from_eye = axis.tip - eyePoint(s);
                EXPECT_QUANTITY_NEAR(Length{MilliMeterF64{k_speed_lance_tip_distance}},
                                     magnitude(from_eye), 1e-6 * m)
                    << static_cast<int>(suit) << " " << yaw << " " << pitch;
                Vec3<double> const along = normalized(from_eye);
                Vec3<double> const f = aimDirFromViewAngles(s);
                EXPECT_NEAR(dot(along, f), 1.0, 1e-9)
                    << static_cast<int>(suit) << " " << yaw << " " << pitch;
            }
        }
    }
}

TEST(SpeedLanceAxisTest, ButtIsOneLanceLengthBehindTheTip) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws) {
            for (double const pitch : k_pitches) {
                SpeedLanceAxis const axis = speedLanceAxis(agent(suit, origin(), yaw, pitch));
                EXPECT_QUANTITY_NEAR(Length{MilliMeterF64{k_speed_lance_length}},
                                     magnitude(axis.tip - axis.butt), 1e-6 * m)
                    << static_cast<int>(suit) << " " << yaw << " " << pitch;
                Vec3<double> const butt_to_tip = normalized(axis.tip - axis.butt);
                EXPECT_NEAR(dot(butt_to_tip, axis.direction), 1.0, 1e-9);
            }
        }
    }
}

TEST(SpeedLanceAxisTest, DirectionIsUnitAndWithinTwentyDegreesOfTheView) {
    double const cos_bound = std::cos(20.0 * k_pi / 180.0);
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws) {
            for (double const pitch : k_pitches) {
                PlayerState const s = agent(suit, origin(), yaw, pitch);
                SpeedLanceAxis const axis = speedLanceAxis(s);
                EXPECT_NEAR(dot(axis.direction, axis.direction), 1.0, 1e-9);
                EXPECT_GE(dot(axis.direction, aimDirFromViewAngles(s)), cos_bound)
                    << static_cast<int>(suit) << " " << yaw << " " << pitch;
            }
        }
    }
}

TEST(SpeedLanceAxisTest, TranslatingTheBodyTranslatesTheLance) {
    Vec3Point<ExactLength> const moved{1234 * mm, -5678 * mm, 910 * mm};
    Vec3<Length> const shift = mmVec(1234.0, -5678.0, 910.0);
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : k_pitches) {
            SpeedLanceAxis const here = speedLanceAxis(agent(suit, origin(), 0.7, pitch));
            SpeedLanceAxis const there = speedLanceAxis(agent(suit, moved, 0.7, pitch));
            expectSamePoint(here.tip + shift, there.tip);
            expectSamePoint(here.butt + shift, there.butt);
            EXPECT_NEAR(dot(here.direction, there.direction), 1.0, 1e-9);
        }
    }
}

TEST(SpeedLanceAxisTest, TurningTheYawTurnsTheLanceAboutTheVerticalThroughTheFeet) {
    Vec3Point<ExactLength> const feet{2000 * mm, 3000 * mm, 500 * mm};
    Vec3<Length> const feet_v = mmVec(2000.0, 3000.0, 500.0);
    auto const turned = [&](Vec3<Length> const& p, double angle) {
        Vec3<Length> const r = p - feet_v;
        double const c = std::cos(angle);
        double const sn = std::sin(angle);
        return feet_v + Vec3<Length>{r.x * c - r.y * sn, r.x * sn + r.y * c, r.z};
    };
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {0.0, k_pi / 3.0, -k_pi / 3.0}) {
            PlayerState const a = agent(suit, feet, 0.0, pitch);
            for (double const yaw : {k_pi / 2.0, 0.7}) {
                PlayerState const b = agent(suit, feet, yaw, pitch);
                double const angle =
                    yawFromQuantum(b.live.look.view_yaw) - yawFromQuantum(a.live.look.view_yaw);
                SpeedLanceAxis const la = speedLanceAxis(a);
                SpeedLanceAxis const lb = speedLanceAxis(b);
                expectSamePoint(turned(la.tip, angle), lb.tip);
                expectSamePoint(turned(la.butt, angle), lb.butt);
            }
        }
    }
}

// Yaws where world x and the body's left disagree (and the axis-aligned ones).
constexpr double k_near_vertical_yaws[] = {0.0, k_pi / 2.0, k_pi, -k_pi / 2.0, 2.5, -2.0, 0.7};

// How far `p` lies along the heading's right `(sin y, -cos y, 0)` from the feet, in mm.
double alongHeadingRightMm(PlayerState const& s, Vec3<Length> const& p) {
    double const yaw = yawFromQuantum(s.live.look.view_yaw);
    Vec3<Length> const r =
        p - Vec3<Length>{s.live.body.position.x, s.live.body.position.y, s.live.body.position.z};
    return (r.x * std::sin(yaw) - r.y * std::cos(yaw)).numerical_value_in(mm);
}

TEST(SpeedLanceAxisTest, ButtStaysOnTheBodysLeftNearAndAtVertical) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_near_vertical_yaws) {
            for (double const pitch_deg : {0.0, 89.5, -89.5, 90.0, -90.0}) {
                PlayerState const s = agent(suit, origin(), yaw, pitch_deg * k_pi / 180.0);
                EXPECT_LT(alongHeadingRightMm(s, speedLanceAxis(s).butt), 0.0)
                    << "suit " << static_cast<int>(suit) << " yaw " << yaw << " pitch "
                    << pitch_deg;
            }
        }
    }
}

TEST(SpeedLanceAxisTest, AxisIsContinuousAsThePitchApproachesVertical) {
    // 0.05 degree steps move a point ~4 m from the eye by ~3.5 mm; a fallback to a world-fixed
    // side would move the butt by a large share of the tuck offset.
    constexpr double k_max_step_mm = 30.0;
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_near_vertical_yaws) {
            for (double const sign : {1.0, -1.0}) {
                std::optional<SpeedLanceAxis> prev;
                for (int i = 0; i <= 100; ++i) {
                    double const pitch = sign * (85.0 + 0.05 * i) * k_pi / 180.0;
                    SpeedLanceAxis const a = speedLanceAxis(agent(suit, origin(), yaw, pitch));
                    if (prev) {
                        EXPECT_LT(magnitude(a.butt - prev->butt).numerical_value_in(mm),
                                  k_max_step_mm)
                            << "suit " << static_cast<int>(suit) << " yaw " << yaw << " step " << i
                            << " sign " << sign;
                        EXPECT_LT(magnitude(a.tip - prev->tip).numerical_value_in(mm),
                                  k_max_step_mm);
                    }
                    prev = a;
                }
            }
        }
    }
}

// Every touch case below puts the target's feet at the origin, so its core segment runs from
// (0, 0, r) to (0, 0, r + segment).

TEST(SpeedLanceTouchesTest, TrueWhenTheTipIsInsideTheCapsule) {
    for (suit::SuitType const suit : k_suits) {
        double const mid = radiusMm(suit) + segmentMm(suit) / 2.0;
        EXPECT_TRUE(speedLanceTouches(levelAxis(0.0, 0.0, mid), agentAt(suit, origin())));
        EXPECT_TRUE(
            speedLanceTouches(levelAxis(0.5 * radiusMm(suit), 0.0, mid), agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, FalseForATargetJustBeyondTheTip) {
    for (suit::SuitType const suit : k_suits) {
        double const mid = radiusMm(suit) + segmentMm(suit) / 2.0;
        EXPECT_FALSE(speedLanceTouches(levelAxis(-radiusMm(suit) - 10.0, 0.0, mid),
                                       agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, FalseForATargetOnlyTheBackwardExtensionWouldCross) {
    double const length = MilliMeterF64{k_speed_lance_length}.numerical_value_in(mm);
    for (suit::SuitType const suit : k_suits) {
        double const mid = radiusMm(suit) + segmentMm(suit) / 2.0;
        // The butt sits radius + 10 mm in front of the core axis, the shaft points away.
        double const tip_x = radiusMm(suit) + 10.0 + length;
        EXPECT_FALSE(speedLanceTouches(levelAxis(tip_x, 0.0, mid), agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, BesideTheShaftTheRadiusIsTheBound) {
    for (suit::SuitType const suit : k_suits) {
        double const mid = radiusMm(suit) + segmentMm(suit) / 2.0;
        double const r = radiusMm(suit);
        EXPECT_TRUE(speedLanceTouches(levelAxis(1500.0, r - 1.0, mid), agentAt(suit, origin())));
        EXPECT_FALSE(speedLanceTouches(levelAxis(1500.0, r + 1.0, mid), agentAt(suit, origin())));
        EXPECT_TRUE(speedLanceTouches(levelAxis(1500.0, -(r - 1.0), mid), agentAt(suit, origin())));
        EXPECT_FALSE(
            speedLanceTouches(levelAxis(1500.0, -(r + 1.0), mid), agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, ALevelLanceOverTheTopIsBoundedByTheTopSphere) {
    for (suit::SuitType const suit : k_suits) {
        double const top = radiusMm(suit) + segmentMm(suit);
        double const r = radiusMm(suit);
        EXPECT_TRUE(
            speedLanceTouches(levelAxis(1500.0, 0.0, top + r - 1.0), agentAt(suit, origin())));
        EXPECT_FALSE(
            speedLanceTouches(levelAxis(1500.0, 0.0, top + r + 1.0), agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, AVerticalLanceParallelToTheCoreIsBoundedByTheRadius) {
    double const length = MilliMeterF64{k_speed_lance_length}.numerical_value_in(mm);
    for (suit::SuitType const suit : k_suits) {
        double const r = radiusMm(suit);
        double const bottom = r;
        auto const vertical = [&](double x) {
            return SpeedLanceAxis{
                mmVec(x, 0.0, bottom), mmVec(x, 0.0, bottom + length), {0.0, 0.0, 1.0}};
        };
        EXPECT_TRUE(speedLanceTouches(vertical(r - 1.0), agentAt(suit, origin())));
        EXPECT_FALSE(speedLanceTouches(vertical(r + 1.0), agentAt(suit, origin())));
    }
}

TEST(SpeedLanceTouchesTest, FollowsTheTargetsPosition) {
    Vec3Point<ExactLength> const feet{4000 * mm, -2000 * mm, 700 * mm};
    for (suit::SuitType const suit : k_suits) {
        double const mid = 700.0 + radiusMm(suit) + segmentMm(suit) / 2.0;
        SpeedLanceAxis const axis{
            mmVec(1000.0, -2000.0, mid), mmVec(4000.0, -2000.0, mid), {1.0, 0.0, 0.0}};
        EXPECT_TRUE(speedLanceTouches(axis, agentAt(suit, feet)));
        EXPECT_FALSE(speedLanceTouches(axis, agentAt(suit, origin())));
    }
}

Vec3<ExactSpeed> mmps(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{x * mm / s, y * mm / s, z * mm / s};
}

constexpr Vec3<double> k_x{1.0, 0.0, 0.0};

TEST(SpeedLanceClosingSpeedTest, IsTheWieldersSpeedAlongTheLanceForATargetAtRest) {
    EXPECT_QUANTITY_NEAR(
        12.5 * m / s, speedLanceClosingSpeed(mmps(12500, 0, 0), mmps(0, 0, 0), k_x), 1e-9 * m / s);
    Vec3<double> const diagonal = normalized(Vec3<double>{3.0, 4.0, 0.0});
    EXPECT_QUANTITY_NEAR(10.0 * m / s,
                         speedLanceClosingSpeed(mmps(6000, 8000, 0), mmps(0, 0, 0), diagonal),
                         1e-9 * m / s);
}

TEST(SpeedLanceClosingSpeedTest, IsZeroWhenTheTargetMovesAwayFaster) {
    EXPECT_QUANTITY_EQ(0.0 * m / s,
                       speedLanceClosingSpeed(mmps(10000, 0, 0), mmps(15000, 0, 0), k_x));
}

TEST(SpeedLanceClosingSpeedTest, IsZeroAtRelativeRestAndForPerpendicularMotion) {
    EXPECT_QUANTITY_EQ(0.0 * m / s,
                       speedLanceClosingSpeed(mmps(7000, 3000, 0), mmps(7000, 3000, 0), k_x));
    EXPECT_QUANTITY_NEAR(0.0 * m / s,
                         speedLanceClosingSpeed(mmps(0, 9000, -4000), mmps(0, 0, 0), k_x),
                         1e-12 * m / s);
}

TEST(SpeedLanceClosingSpeedTest, HeadOnAddsBothSpeeds) {
    EXPECT_QUANTITY_NEAR(30.0 * m / s,
                         speedLanceClosingSpeed(mmps(20000, 0, 0), mmps(-10000, 0, 0), k_x),
                         1e-9 * m / s);
}

TEST(SpeedLanceClosingSpeedTest, SwappingVelocitiesAndNegatingTheDirectionGivesTheSameValue) {
    Vec3<double> const d = normalized(Vec3<double>{1.0, -2.0, 0.5});
    Vec3<ExactSpeed> const a = mmps(13000, -4000, 2500);
    Vec3<ExactSpeed> const b = mmps(-3000, 6000, -1000);
    EXPECT_QUANTITY_NEAR(speedLanceClosingSpeed(a, b, d), speedLanceClosingSpeed(b, a, -d),
                         1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(speedLanceClosingSpeed(b, a, d), speedLanceClosingSpeed(a, b, -d),
                         1e-9 * m / s);
}

// End to end: the wielder looks level at a target of the same suit standing on the same floor.
TEST(SpeedLanceSmokeTest, ReachesAndOneShotsATargetInFrontButNotOneOutOfReach) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const wielder = agentAt(suit, origin());
        SpeedLanceAxis const axis = speedLanceAxis(wielder);
        EXPECT_TRUE(speedLanceTouches(axis, agentAt(suit, {2500 * mm, 0 * mm, 0 * mm})))
            << static_cast<int>(suit);
        EXPECT_FALSE(speedLanceTouches(axis, agentAt(suit, {4000 * mm, 0 * mm, 0 * mm})))
            << static_cast<int>(suit);

        // Charging along the lance at the one-shot speed, plus 2 mm/s against rounding the
        // velocity to whole mm/s.
        double const v_mmps = speedLanceOneShotSpeed(suit).numerical_value_in(mm / s) + 2.0;
        Vec3<ExactSpeed> const v_w =
            mmps(std::llround(v_mmps * axis.direction.x), std::llround(v_mmps * axis.direction.y),
                 std::llround(v_mmps * axis.direction.z));
        Speed const closing = speedLanceClosingSpeed(v_w, mmps(0, 0, 0), axis.direction);
        suit::SuitDescription const& row = suit::describe(suit);
        EXPECT_GE(reducedArmorDamage(speedLanceHitpoints(closing), row.armor_damage_reduction),
                  row.armor)
            << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound
