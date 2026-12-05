/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The side-view aim of kinematics/weapon_pose.hpp: the steep band's blend yaw under a clamp plane
// (`detail::steepBlendYaw`), the steep-band frame (`detail::steepAimFrame`), `weaponAim` and its
// forwards with a clamp, the held gun's horizontal right (`heldGunMuzzleAnchor`) and the heading
// basis' right near vertical (`detail::aimBasis(aim, heading)`).
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

double const k_pi = std::numbers::pi;
double const k_deg = k_pi / 180.0;
// A slice yaw off both axes.
double const k_slice_yaw = 30.0 * k_deg;

double wrapped(double a) {
    double w = std::remainder(a, 2.0 * k_pi);
    if (w <= -k_pi) w += 2.0 * k_pi;
    return w;
}

// The angular distance between two yaws, ignoring whole turns.
double yawGap(double a, double b) { return std::abs(wrapped(a - b)); }

double azimuthOf(Vec3<double> const& v) { return std::atan2(v.y, v.x); }

Slice sliceAt(double yaw) {
    Slice s;
    s.origin = Vec3d{0.0, 0.0, 0.0};
    s.direction = Vec3d{std::cos(yaw), std::sin(yaw), 0.0};
    return s;
}

Vec3<double> offsetAt(double yaw, double elevation, double r = 1000.0) {
    return Vec3<double>{r * std::cos(elevation) * std::cos(yaw),
                        r * std::cos(elevation) * std::sin(yaw), r * std::sin(elevation)};
}

double elevationOf(Vec3<double> const& d) { return std::atan2(d.z, std::hypot(d.x, d.y)); }

// --- detail::steepBlendYaw ---

TEST(SteepBlendYawTest, WithoutAClampItIsTheViewYawForAnyOffset) {
    for (Vec3<double> const d : {Vec3<double>{1.0, 2.0, 3.0}, Vec3<double>{-5.0, 0.0, -9.0},
                                 Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, 0.0}}) {
        for (double const view : {0.0, 1.3, -2.9, k_pi}) {
            EXPECT_EQ(detail::steepBlendYaw(d, view, std::nullopt), view);
        }
    }
}

TEST(SteepBlendYawTest, AlongTheSliceDirectionItIsTheSliceYaw) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    EXPECT_NEAR(detail::steepBlendYaw(offsetAt(k_slice_yaw, 0.2), -1.0, clamp), k_slice_yaw, 1e-12);
}

TEST(SteepBlendYawTest, AgainstTheSliceDirectionItIsTheOppositeEnd) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    double const got = detail::steepBlendYaw(offsetAt(k_slice_yaw + k_pi, 0.2), 0.7, clamp);
    EXPECT_NEAR(got, k_slice_yaw - k_pi, 1e-12);  // a_s + pi wrapped into (-pi, pi]
}

TEST(SteepBlendYawTest, TheOppositeEndIsWrappedIntoTheHalfOpenTurn) {
    for (double const a_s : {179.9 * k_deg, -179.9 * k_deg, 0.0, 90.0 * k_deg, -90.0 * k_deg}) {
        std::optional<Slice> const clamp = sliceAt(a_s);
        double const got = detail::steepBlendYaw(offsetAt(a_s + k_pi, 0.0), 0.0, clamp);
        EXPECT_GT(got, -k_pi) << a_s;
        EXPECT_LE(got, k_pi) << a_s;
        EXPECT_NEAR(yawGap(got, a_s + k_pi), 0.0, 1e-12) << a_s;
    }
    // a_s = 0: the opposite end is +pi, not -pi.
    EXPECT_NEAR(detail::steepBlendYaw(Vec3<double>{-1.0, 0.0, 0.0}, 0.0, sliceAt(0.0)), k_pi,
                1e-15);
}

TEST(SteepBlendYawTest, AnOffPlaneOffsetPicksTheEndOnItsSide) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    // 80 degrees off the slice direction: positive dot.
    EXPECT_NEAR(detail::steepBlendYaw(offsetAt(k_slice_yaw + 80.0 * k_deg, 0.3), 2.0, clamp),
                k_slice_yaw, 1e-12);
    // 100 degrees off: negative dot.
    EXPECT_NEAR(
        yawGap(detail::steepBlendYaw(offsetAt(k_slice_yaw - 100.0 * k_deg, 0.3), 2.0, clamp),
               k_slice_yaw + k_pi),
        0.0, 1e-12);
}

TEST(SteepBlendYawTest, APerpendicularOrVerticalOffsetGivesTheSliceYaw) {
    // Axis-aligned slice so the perpendicular offset's dot product is exactly 0.
    std::optional<Slice> const axis = sliceAt(0.0);
    EXPECT_EQ(detail::steepBlendYaw(Vec3<double>{0.0, 5.0, 2.0}, 1.0, axis), 0.0);
    EXPECT_EQ(detail::steepBlendYaw(Vec3<double>{0.0, -5.0, 2.0}, 1.0, axis), 0.0);
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    EXPECT_NEAR(detail::steepBlendYaw(Vec3<double>{0.0, 0.0, 7.0}, 1.0, clamp), k_slice_yaw, 1e-12);
    EXPECT_NEAR(detail::steepBlendYaw(Vec3<double>{0.0, 0.0, -7.0}, 1.0, clamp), k_slice_yaw,
                1e-12);
}

TEST(SteepBlendYawTest, TheDirectionsLengthAndZDoNotMatter) {
    Slice const unit = sliceAt(k_slice_yaw);
    Slice scaled = unit;
    scaled.direction = Vec3d{3.0 * unit.direction.x, 3.0 * unit.direction.y, 0.0};
    Slice tilted = unit;
    tilted.direction = Vec3d{unit.direction.x, unit.direction.y, 0.6};
    for (double const yaw : {k_slice_yaw + 0.4, k_slice_yaw + 2.5, k_slice_yaw - 3.0}) {
        Vec3<double> const d = offsetAt(yaw, 0.1);
        double const expected = detail::steepBlendYaw(d, 0.0, unit);
        EXPECT_NEAR(detail::steepBlendYaw(d, 0.0, scaled), expected, 1e-15) << yaw;
        EXPECT_NEAR(detail::steepBlendYaw(d, 0.0, tilted), expected, 1e-15) << yaw;
    }
}

TEST(SteepBlendYawTest, TheSliceOriginIsNotRead) {
    Slice const here = sliceAt(k_slice_yaw);
    Slice there = here;
    there.origin = Vec3d{-40'000.0, 9'000.0, 3'000.0};
    for (double const yaw : {k_slice_yaw + 0.4, k_slice_yaw + 2.5}) {
        Vec3<double> const d = offsetAt(yaw, 0.1);
        EXPECT_EQ(detail::steepBlendYaw(d, 0.3, here), detail::steepBlendYaw(d, 0.3, there));
    }
}

// --- detail::steepAimFrame ---

std::vector<double> steepElevations() {
    std::vector<double> out;
    double const lo = k_aim_frame_blend_start;
    for (double e = lo + 1e-6; e < k_pi / 2.0; e += (k_pi / 2.0 - lo) / 37.0) out.push_back(e);
    out.push_back(k_pi / 2.0 - 1e-9);
    return out;
}

TEST(SteepAimFrameTest, IsUnitWithItsElevationCapped) {
    for (double const sign : {1.0, -1.0}) {
        for (double const e : steepElevations()) {
            for (double const toward : {0.0, 1.0, -2.5}) {
                Vec3<double> const d = offsetAt(0.4, sign * e);
                Vec3<double> const f = detail::steepAimFrame(d, elevationOf(d), toward);
                EXPECT_NEAR(magnitude(f), 1.0, 1e-12);
                double const expected = std::clamp(elevationOf(d), -k_aim_frame_max_elevation,
                                                   k_aim_frame_max_elevation);
                EXPECT_NEAR(std::asin(f.z), expected, 1e-9) << sign * e;
            }
        }
    }
}

TEST(SteepAimFrameTest, TowardTheTargetsOwnAzimuthKeepsIt) {
    double const a_t = 0.4;
    for (double const sign : {1.0, -1.0}) {
        for (double const e : steepElevations()) {
            Vec3<double> const d = offsetAt(a_t, sign * e);
            Vec3<double> const f = detail::steepAimFrame(d, elevationOf(d), a_t);
            EXPECT_NEAR(yawGap(azimuthOf(f), a_t), 0.0, 1e-9) << sign * e;
            // The same yaw a whole turn away.
            Vec3<double> const g = detail::steepAimFrame(d, elevationOf(d), a_t + 2.0 * k_pi);
            EXPECT_NEAR(yawGap(azimuthOf(g), a_t), 0.0, 1e-9) << sign * e;
        }
    }
}

TEST(SteepAimFrameTest, AQuarterTurnOffIsHalfwayMidBandAndReachedAtTheBandEnd) {
    double const a_t = 0.4;
    double const toward = a_t + k_pi / 2.0;
    double const mid = (k_aim_frame_blend_start + k_aim_frame_blend_end) / 2.0;
    for (double const sign : {1.0, -1.0}) {
        Vec3<double> const d = offsetAt(a_t, sign * mid);
        Vec3<double> const f = detail::steepAimFrame(d, elevationOf(d), toward);
        EXPECT_NEAR(yawGap(azimuthOf(f), a_t + k_pi / 4.0), 0.0, 1e-9);
        for (double e = k_aim_frame_blend_end; e < k_pi / 2.0; e += 1.0 * k_deg) {
            Vec3<double> const dd = offsetAt(a_t, sign * e);
            Vec3<double> const ff = detail::steepAimFrame(dd, elevationOf(dd), toward);
            EXPECT_NEAR(yawGap(azimuthOf(ff), toward), 0.0, 1e-9) << sign * e;
        }
    }
}

TEST(SteepAimFrameTest, TheBlendTakesTheShorterArc) {
    double const a_t = 0.4;
    double const mid = (k_aim_frame_blend_start + k_aim_frame_blend_end) / 2.0;
    Vec3<double> const d = offsetAt(a_t, mid);
    // Just under half a turn ahead: the arc runs positive.
    Vec3<double> const under = detail::steepAimFrame(d, elevationOf(d), a_t + 179.0 * k_deg);
    EXPECT_NEAR(wrapped(azimuthOf(under) - a_t), 89.5 * k_deg, 1e-9);
    // Just over: it runs negative.
    Vec3<double> const over = detail::steepAimFrame(d, elevationOf(d), a_t + 181.0 * k_deg);
    EXPECT_NEAR(wrapped(azimuthOf(over) - a_t), -89.5 * k_deg, 1e-9);
}

TEST(SteepAimFrameTest, AVerticalOffsetHeadsTowardTheGivenYaw) {
    for (double const toward : {0.0, 1.1, -2.7}) {
        for (Vec3<double> const d : {Vec3<double>{0.0, 0.0, 500.0}, Vec3<double>{0.0, 0.0, -500.0},
                                     Vec3<double>{1e-12, -1e-12, 500.0}}) {
            Vec3<double> const f = detail::steepAimFrame(d, elevationOf(d), toward);
            EXPECT_NEAR(magnitude(f), 1.0, 1e-12);
            EXPECT_NEAR(yawGap(azimuthOf(f), toward), 0.0, 1e-9) << toward;
        }
    }
}

// --- weaponAim and its forwards under a clamp ---

PlayerState bodyAt(Vec3Point<ExactLength> feet, double view_yaw) {
    PlayerState s;
    s.spawn.agent_id = 4;
    s.spawn.suit_type = suit::SuitType::k_medium;
    s.live.body.position = feet;
    s.live.look.view_yaw = yawToQuantum(view_yaw);
    s.live.look.view_pitch = 0;
    return s;
}

Vec3<Length> eyePlus(PlayerState const& s, Vec3<double> const& d_mm) {
    return eyePoint(s) + Vec3<Length>{d_mm.x * mm, d_mm.y * mm, d_mm.z * mm};
}

Vec3<double> offsetFromEye(PlayerState const& s, Vec3<Length> const& target) {
    Vec3<Length> const d = target - eyePoint(s);
    return {d.x.numerical_value_in(mm), d.y.numerical_value_in(mm), d.z.numerical_value_in(mm)};
}

void expectSameDir(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

TEST(WeaponAimClampTest, WithoutAClampEveryClassFollowsTheDocumentedRule) {
    PlayerState const s = bodyAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, 2.0);
    Vec3<double> const view = aimDirFromViewAngles(s);
    // Degenerate: the view direction.
    expectSameDir(weaponAim(s, eyePoint(s), view).frame, view);
    expectSameDir(weaponAim(s, eyePoint(s), view, std::nullopt).frame, view);
    for (double deg = -89.0; deg <= 89.0; deg += 1.0) {
        for (double const yaw : {0.3, -2.4}) {
            Vec3<Length> const target = eyePlus(s, offsetAt(yaw, deg * k_deg, 10'000.0));
            Vec3<double> const d = offsetFromEye(s, target);
            double const e = elevationOf(d);
            Vec3<double> const expected =
                std::abs(e) <= k_aim_frame_blend_start
                    ? normalized(target - eyePoint(s))
                    : detail::steepAimFrame(d, e, yawFromQuantum(s.live.look.view_yaw));
            expectSameDir(weaponAim(s, target, view).frame, expected);
        }
    }
}

std::vector<double> sweepElevations() {
    std::vector<double> out;
    for (int deg = -89; deg <= 89; ++deg) out.push_back(deg * k_deg);
    out.push_back(89.5 * k_deg);
    out.push_back(-89.5 * k_deg);
    return out;
}

TEST(WeaponAimClampTest, AnInPlaneTargetGetsAnInPlaneHeadingAtEveryElevationWhateverTheView) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    for (double const view_yaw : {k_slice_yaw, k_slice_yaw + k_pi, k_slice_yaw + k_pi / 2.0}) {
        PlayerState const s = bodyAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, view_yaw);
        for (double const side : {0.0, k_pi}) {  // ahead of and behind the eye along the slice
            for (double const e : sweepElevations()) {
                Vec3<Length> const target = eyePlus(s, offsetAt(k_slice_yaw + side, e, 10'000.0));
                Vec3<double> const d = offsetFromEye(s, target);
                WeaponAim const aim = weaponAim(s, target, aimDirFromViewAngles(s), clamp);
                std::string const what = "view " + std::to_string(view_yaw) + " side " +
                                         std::to_string(side) + " e " + std::to_string(e);
                EXPECT_NEAR(magnitude(aim.frame), 1.0, 1e-12) << what;
                EXPECT_NEAR(yawGap(azimuthOf(aim.frame), azimuthOf(d)), 0.0, 1e-9) << what;
                EXPECT_NEAR(std::asin(aim.frame.z),
                            std::clamp(elevationOf(d), -k_aim_frame_max_elevation,
                                       k_aim_frame_max_elevation),
                            1e-9)
                    << what;
                if (std::abs(e) <= k_aim_frame_blend_start - 1e-6) {
                    expectSameDir(aim.frame, normalized(target - eyePoint(s)));
                }
            }
        }
    }
}

TEST(WeaponAimClampTest, TheFacingFlipsWhereAnInPlaneTargetCrossesTheVertical) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    PlayerState const s = bodyAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, k_slice_yaw);
    Vec3<double> const dir{clamp->direction.x, clamp->direction.y, 0.0};
    for (double const sign : {1.0, -1.0}) {
        Vec3<double> const ahead =
            weaponAim(s, eyePlus(s, offsetAt(k_slice_yaw, sign * 88.0 * k_deg, 10'000.0)),
                      aimDirFromViewAngles(s), clamp)
                .frame;
        Vec3<double> const behind =
            weaponAim(s, eyePlus(s, offsetAt(k_slice_yaw + k_pi, sign * 88.0 * k_deg, 10'000.0)),
                      aimDirFromViewAngles(s), clamp)
                .frame;
        EXPECT_GT(ahead.x * dir.x + ahead.y * dir.y, 0.0);
        EXPECT_LT(behind.x * dir.x + behind.y * dir.y, 0.0);
        EXPECT_NEAR(yawGap(azimuthOf(ahead), azimuthOf(behind)), k_pi, 1e-9);
    }
}

TEST(WeaponAimClampTest, ShallowTargetsAreTheTargetDirectionClampOrNot) {
    PlayerState const s = bodyAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, 1.0);
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    for (double deg = -74.0; deg <= 74.0; deg += 2.0) {
        for (double const yaw : {k_slice_yaw, 2.0, -1.0}) {
            Vec3<Length> const target = eyePlus(s, offsetAt(yaw, deg * k_deg, 7'000.0));
            Vec3<double> const expected = normalized(target - eyePoint(s));
            expectSameDir(weaponAim(s, target, aimDirFromViewAngles(s), clamp).frame, expected);
            expectSameDir(weaponAim(s, target, aimDirFromViewAngles(s)).frame, expected);
        }
    }
}

TEST(WeaponAimClampTest, TranslatingBodyAndTargetTogetherLeavesTheFrame) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    PlayerState const here = bodyAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, 0.2);
    PlayerState const there =
        bodyAt(Vec3Point<ExactLength>{8'660 * mm, 5'000 * mm, 1'200 * mm}, 0.2);
    Vec3<Length> const shift = eyePoint(there) - eyePoint(here);
    for (double const e : sweepElevations()) {
        for (double const yaw : {k_slice_yaw, k_slice_yaw + k_pi, 1.4}) {
            Vec3<Length> const target = eyePlus(here, offsetAt(yaw, e, 9'000.0));
            Vec3<double> const a = weaponAim(here, target, aimDirFromViewAngles(here), clamp).frame;
            Vec3<double> const b =
                weaponAim(there, target + shift, aimDirFromViewAngles(there), clamp).frame;
            EXPECT_NEAR(a.x, b.x, 1e-9) << e;
            EXPECT_NEAR(a.y, b.y, 1e-9) << e;
            EXPECT_NEAR(a.z, b.z, 1e-9) << e;
        }
    }
}

TEST(WeaponAimClampTest, WeaponAimOfIsWeaponAimOfTheLookWithTheClamp) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    for (double const e : {0.3, 1.45, -1.5, 1.56}) {
        PlayerState s = bodyAt(Vec3Point<ExactLength>{100 * mm, -30 * mm, 0 * mm}, 2.2);
        Vec3<Length> const t = eyePlus(s, offsetAt(k_slice_yaw + k_pi, e, 6'000.0));
        s.live.look.aim_target =
            Vec3Point<ExactLength>{std::llround(t.x.numerical_value_in(mm)) * mm,
                                   std::llround(t.y.numerical_value_in(mm)) * mm,
                                   std::llround(t.z.numerical_value_in(mm)) * mm};
        for (std::optional<Slice> const& c : {clamp, std::optional<Slice>{}}) {
            WeaponAim const got = weaponAimOf(s, c);
            WeaponAim const expected =
                weaponAim(s, toLength(effectiveAimTarget(s, s.live.look.aim_target)),
                          aimDirFromViewAngles(s), c);
            expectSameDir(got.frame, expected.frame);
        }
    }
}

TEST(WeaponAimClampTest, WeaponAimForLookForwardsTheClamp) {
    std::optional<Slice> const clamp = sliceAt(k_slice_yaw);
    PlayerState const s = bodyAt(Vec3Point<ExactLength>{100 * mm, -30 * mm, 0 * mm}, 2.2);
    for (double const e : {0.3, 1.45, -1.5, 1.56}) {
        for (double const heading : {k_slice_yaw, k_slice_yaw + k_pi, -0.9}) {
            double const pitch = 0.4;
            Vec3<Length> const target = eyePlus(s, offsetAt(k_slice_yaw + k_pi, e, 6'000.0));
            PlayerState looked = s;
            looked.live.look.view_yaw = yawToQuantum(heading);
            looked.live.look.view_pitch = pitchToQuantum(pitch);
            WeaponAim const expected =
                weaponAim(looked, target, aimDirFromYawPitch(heading, pitch), clamp);
            expectSameDir(weaponAimForLook(s, target, heading, pitch, clamp).frame, expected.frame);
        }
    }
}

// --- heldGunMuzzleAnchor: a horizontal right at the hold row's angle ---

TEST(HeldGunRightTest, TheGunsRightIsHorizontalAtTheHoldRowsAngleForEverySuitAndClass) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState s = bodyAt(Vec3Point<ExactLength>{300 * mm, 200 * mm, 0 * mm}, 0.0);
        s.spawn.suit_type = suit;
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            auto const cls = static_cast<HoldClass>(c);
            for (double const deg : {-89.0, -85.0, 0.0, 85.0, 89.0}) {
                for (double const yaw : {k_slice_yaw, -2.2}) {
                    Vec3<double> const frame = aimDirFromYawPitch(yaw, deg * k_deg);
                    HeldGun const gun =
                        heldGunMuzzleAnchor(s, frame, weapon::WeaponType::k_pistol, cls);
                    Vec3<double> const r = detail::holdFrame(s, frame).right;
                    Vec3<double> const b = holdAt(suit, cls, detail::aimElevationDeg(frame)).barrel;
                    std::string const what = std::string(suit::name(suit)) + " class " +
                                             std::to_string(c) + " deg " + std::to_string(deg);
                    EXPECT_NEAR(gun.basis.right.z, 0.0, 1e-12) << what;
                    EXPECT_NEAR(dot(gun.basis.right, r), b.y / std::hypot(b.x, b.y), 1e-9) << what;
                }
            }
        }
    }
}

// --- detail::aimBasis(aim, heading): the heading's right for an aim along the heading ---

TEST(AimBasisHeadingTest, AnAimAlongTheHeadingHasTheHeadingsRightAtEveryPitch) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (double const yaw : {k_slice_yaw, k_slice_yaw + k_pi, -2.0}) {
        Vec3<double> const heading{std::cos(yaw), std::sin(yaw), 0.0};
        Vec3<double> const expected = cross(heading, up);
        std::vector<double> pitches;
        for (double deg = -89.999; deg <= 89.999; deg += 0.5) pitches.push_back(deg * k_deg);
        for (double const sign : {1.0, -1.0}) {
            pitches.push_back(sign * 89.999 * k_deg);
            pitches.push_back(sign * (k_pi / 2.0 - 1e-6));
        }
        for (double const p : pitches) {
            detail::AimBasis const b = detail::aimBasis(aimDirFromYawPitch(yaw, p), heading);
            EXPECT_NEAR(b.right.x, expected.x, 1e-9) << yaw << " " << p;
            EXPECT_NEAR(b.right.y, expected.y, 1e-9) << yaw << " " << p;
            EXPECT_NEAR(b.right.z, expected.z, 1e-9) << yaw << " " << p;
        }
        for (double const z : {1.0, -1.0}) {
            detail::AimBasis const b = detail::aimBasis(Vec3<double>{0.0, 0.0, z}, heading);
            EXPECT_NEAR(b.right.x, expected.x, 1e-9) << yaw << " vertical " << z;
            EXPECT_NEAR(b.right.y, expected.y, 1e-9) << yaw << " vertical " << z;
            EXPECT_NEAR(b.right.z, expected.z, 1e-9) << yaw << " vertical " << z;
        }
    }
}

}  // namespace
}  // namespace unbound
