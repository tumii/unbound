/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/core_beard.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/render/core_muscle.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::render {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double rad(double deg) { return deg * std::numbers::pi / 180.0; }

double dist(Vec3<double> const& a, Vec3<double> const& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

Vec3<double> headJoint(suit::SuitType suit) {
    auto const& j = suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
    return {static_cast<double>(j.right.numerical_value_in(mm)),
            static_cast<double>(j.forward.numerical_value_in(mm)),
            static_cast<double>(j.up.numerical_value_in(mm))};
}

// `p` turned about the head joint's right axis by `pitch` (positive tilts forward toward up).
Vec3<double> pitchAboutHead(suit::SuitType suit, Vec3<double> const& p, double pitch) {
    Vec3<double> const j = headJoint(suit);
    double const f = p.y - j.y;
    double const u = p.z - j.z;
    return {p.x, j.y + f * std::cos(pitch) - u * std::sin(pitch),
            j.z + f * std::sin(pitch) + u * std::cos(pitch)};
}

double torsoOutside(suit::SuitType suit, Vec3<double> const& p) {
    return coreBeardTorsoOutsideMm(suit, p.x, p.y, p.z);
}

double chordSum(CoreBeardStrand const& s) {
    double sum = 0.0;
    for (std::size_t i = 1; i < s.knots_mm.size(); ++i)
        sum += dist(s.knots_mm[i - 1], s.knots_mm[i]);
    return sum;
}

double turnDeg(Vec3<double> const& a, Vec3<double> const& b, Vec3<double> const& c) {
    Vec3<double> const u{b.x - a.x, b.y - a.y, b.z - a.z};
    Vec3<double> const v{c.x - b.x, c.y - b.y, c.z - b.z};
    double const cosv = (u.x * v.x + u.y * v.y + u.z * v.z) /
                        (std::hypot(u.x, u.y, u.z) * std::hypot(v.x, v.y, v.z));
    return std::acos(std::clamp(cosv, -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

// Every "Held" relation of `coreBeardStrands` that applies at any pitch.
void expectHeld(suit::SuitType suit, double pitch) {
    SCOPED_TRACE(testing::Message() << "suit " << static_cast<int>(suit) << " pitch " << pitch);
    std::span<CoreBeardRoot const> const roots = coreBeardRoots(suit);
    std::vector<CoreBeardStrand> const strands = coreBeardStrands(suit, pitch);
    ASSERT_EQ(strands.size(), 2 * roots.size());
    double const clamped =
        std::clamp(pitch, rad(-k_look_neck_down_limit_deg), rad(k_look_neck_up_limit_deg));
    for (std::size_t k = 0; k < strands.size(); ++k) {
        CoreBeardStrand const& s = strands[k];
        CoreBeardRoot const& root = roots[k % roots.size()];
        // Root: on the chin, un-pitched it lies on the helmet surface.
        Vec3<double> const rest = pitchAboutHead(suit, s.knots_mm[0], -clamped);
        EXPECT_NEAR(
            render3d::helmetStyleOutsideMm(suit, HelmetStyle::k_twin_domes, rest.x, rest.y, rest.z),
            0.0, 0.02)
            << "strand " << k;
        // Radii.
        EXPECT_EQ(s.root_radius_mm, coreBeardRootRadiusMm(suit));
        EXPECT_DOUBLE_EQ(s.tip_radius_mm, k_core_beard_tip_share * s.root_radius_mm);
        // Length.
        double const len = root.length_share * coreBeardLengthMm(suit);
        double const sum = chordSum(s);
        EXPECT_GE(sum, 0.9 * len - 1.0) << "strand " << k;
        EXPECT_LE(sum, len + 1e-6) << "strand " << k;
    }
    // Mirror.
    std::size_t const n = roots.size();
    for (std::size_t k = 0; k < n; ++k) {
        for (std::size_t i = 0; i < k_core_beard_knots; ++i) {
            Vec3<double> const a = strands[k].knots_mm[i];
            Vec3<double> const b = strands[n + k].knots_mm[i];
            EXPECT_EQ(b.x, -a.x);
            EXPECT_EQ(b.y, a.y);
            EXPECT_EQ(b.z, a.z);
        }
    }
}

// The "Clear" relation: where the root is outside the torso by its radius, every tube sample from
// the third on is outside by its radius.
bool rootOutside(suit::SuitType suit, CoreBeardStrand const& s) {
    return torsoOutside(suit, s.knots_mm[0]) >= s.root_radius_mm;
}

void expectClear(suit::SuitType suit, CoreBeardStrand const& s) {
    std::vector<TubeSample> const tube = coreBeardTube(s);
    for (std::size_t i = 2; i < tube.size(); ++i) {
        EXPECT_GE(torsoOutside(suit, tube[i].center_mm), tube[i].radius_mm) << "sample " << i;
    }
}

std::vector<double> tablePitchesDeg() {
    std::vector<double> out;
    for (int i = 0; i < k_core_beard_entries; ++i) {
        out.push_back(
            -static_cast<double>(k_core_beard_first_down_deg + k_core_beard_step_deg * i));
    }
    return out;
}

TEST(CoreBeardRoots, CountsGrowTwoFourSeven) {
    EXPECT_EQ(coreBeardRoots(suit::SuitType::k_light).size(), 2u);
    EXPECT_EQ(coreBeardRoots(suit::SuitType::k_medium).size(), 4u);
    EXPECT_EQ(coreBeardRoots(suit::SuitType::k_heavy).size(), 7u);
}

TEST(CoreBeardRoots, SharesInRangeInnermostFirstFirstLongest) {
    for (suit::SuitType const suit : k_suits) {
        std::span<CoreBeardRoot const> const roots = coreBeardRoots(suit);
        ASSERT_FALSE(roots.empty());
        EXPECT_EQ(roots[0].length_share, 1.0);
        for (std::size_t i = 0; i < roots.size(); ++i) {
            EXPECT_GT(roots[i].right_share, 0.0);
            EXPECT_LT(roots[i].right_share, 1.0);
            EXPECT_GT(roots[i].length_share, 0.0);
            EXPECT_LE(roots[i].length_share, 1.0);
            if (i > 0) EXPECT_GT(roots[i].right_share, roots[i - 1].right_share);
        }
    }
}

TEST(CoreBeardSize, LengthGrowsRadiusPositiveAndNotShrinking) {
    EXPECT_LT(coreBeardLengthMm(suit::SuitType::k_light),
              coreBeardLengthMm(suit::SuitType::k_medium));
    EXPECT_LT(coreBeardLengthMm(suit::SuitType::k_medium),
              coreBeardLengthMm(suit::SuitType::k_heavy));
    EXPECT_GT(coreBeardRootRadiusMm(suit::SuitType::k_light), 0.0);
    EXPECT_LE(coreBeardRootRadiusMm(suit::SuitType::k_light),
              coreBeardRootRadiusMm(suit::SuitType::k_medium));
    EXPECT_LE(coreBeardRootRadiusMm(suit::SuitType::k_medium),
              coreBeardRootRadiusMm(suit::SuitType::k_heavy));
}

Vec3<double> point(FrameOffsetMm const& a) {
    return {static_cast<double>(a.right.numerical_value_in(mm)),
            static_cast<double>(a.forward.numerical_value_in(mm)),
            static_cast<double>(a.up.numerical_value_in(mm))};
}

TEST(CoreBeardTorso, InsideAtChestCentreOutsideFarInFront) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : suitCoreBody(suit)) {
            if (part.kind != BodyPartKind::k_chest) continue;
            // The torso block is centred on the mirror plane at mid height (`torsoBox`).
            Vec3<double> const c = point(part.a);
            EXPECT_LT(torsoOutside(suit, c), 0.0);
            EXPECT_GT(torsoOutside(suit, {c.x, c.y + 500.0, c.z}), 0.0);
        }
    }
}

TEST(CoreBeardTorso, IsTheSmallestOfNeckYokeAndChestSkinsNearTheYoke) {
    for (suit::SuitType const suit : k_suits) {
        std::span<BodyPart const> const body = suitCoreBody(suit);
        std::vector<std::size_t> parts;
        Vec3<double> yoke{};
        for (std::size_t i = 0; i < body.size(); ++i) {
            BodyPartKind const kind = body[i].kind;
            if (kind == BodyPartKind::k_neck || kind == BodyPartKind::k_yoke ||
                kind == BodyPartKind::k_chest) {
                parts.push_back(i);
            }
            if (kind == BodyPartKind::k_yoke) yoke = point(body[i].a);
        }
        ASSERT_EQ(parts.size(), 3u);
        for (double dr : {-80.0, 0.0, 50.0}) {
            for (double df : {-40.0, 0.0, 70.0}) {
                for (double du : {-60.0, 0.0, 60.0}) {
                    Vec3<double> const p{yoke.x + dr, yoke.y + df, yoke.z + du};
                    double want = std::numeric_limits<double>::infinity();
                    for (std::size_t i : parts) {
                        want = std::min(want, render3d::coreSkinOutsideMm(suit, i, p.x, p.y, p.z));
                    }
                    EXPECT_DOUBLE_EQ(torsoOutside(suit, p), want);
                }
            }
        }
    }
}

// The table's pitch entries run from the head's up limit to its down limit.
TEST(CoreBeardTable, EntriesSpanTheHeadsRange) {
    EXPECT_EQ(k_core_beard_first_down_deg, -static_cast<int>(k_look_neck_up_limit_deg));
    EXPECT_EQ(k_core_beard_first_down_deg + k_core_beard_step_deg * (k_core_beard_entries - 1),
              static_cast<int>(k_look_neck_down_limit_deg));
}

TEST(CoreBeardStrands, HeldAtEveryPitchClass) {
    // Up, level, shallow down, deep down, beyond both limits, between two table entries.
    for (suit::SuitType const suit : k_suits) {
        for (double deg :
             {10.0, 40.0, 63.0, 0.0, -1.0, -4.0, -10.0, -30.0, -k_look_neck_down_limit_deg, 80.0,
              -k_look_neck_down_limit_deg - 5.0, 0.7, -20.3, 33.5}) {
            expectHeld(suit, rad(deg));
        }
    }
}

TEST(CoreBeardStrands, ClampedBeyondTheHeadRange) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [beyond, limit] :
             {std::array{k_look_neck_up_limit_deg + 5.0, k_look_neck_up_limit_deg},
              std::array{-k_look_neck_down_limit_deg - 5.0, -k_look_neck_down_limit_deg}}) {
            std::vector<CoreBeardStrand> const a = coreBeardStrands(suit, rad(beyond));
            std::vector<CoreBeardStrand> const b = coreBeardStrands(suit, rad(limit));
            ASSERT_EQ(a.size(), b.size());
            for (std::size_t k = 0; k < a.size(); ++k) {
                for (std::size_t i = 0; i < k_core_beard_knots; ++i) {
                    EXPECT_LT(dist(a[k].knots_mm[i], b[k].knots_mm[i]), 1e-6);
                }
            }
        }
    }
}

TEST(CoreBeardStrands, BendAtMostSixtyDegreesAtTablePitches) {
    for (suit::SuitType const suit : k_suits) {
        for (double deg : tablePitchesDeg()) {
            for (CoreBeardStrand const& s : coreBeardStrands(suit, rad(deg))) {
                for (std::size_t i = 1; i + 1 < k_core_beard_knots; ++i) {
                    EXPECT_LE(turnDeg(s.knots_mm[i - 1], s.knots_mm[i], s.knots_mm[i + 1]),
                              60.0 + 1e-6)
                        << "pitch " << deg << " knot " << i;
                }
            }
        }
    }
}

TEST(CoreBeardStrands, KnotsMoveAtMostEightMmPerDegree) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<CoreBeardStrand> prev =
            coreBeardStrands(suit, rad(-k_look_neck_down_limit_deg - 1.0));
        for (int deg = -static_cast<int>(k_look_neck_down_limit_deg);
             deg <= static_cast<int>(k_look_neck_up_limit_deg) + 1; ++deg) {
            std::vector<CoreBeardStrand> const now = coreBeardStrands(suit, rad(deg));
            ASSERT_EQ(now.size(), prev.size());
            for (std::size_t k = 0; k < now.size(); ++k) {
                for (std::size_t i = 0; i < k_core_beard_knots; ++i) {
                    EXPECT_LE(dist(now[k].knots_mm[i], prev[k].knots_mm[i]), 8.0)
                        << "pitch " << deg << " strand " << k << " knot " << i;
                }
            }
            prev = now;
        }
    }
}

TEST(CoreBeardStrands, RootOutsideTheTorsoAtLevelAndUp) {
    for (suit::SuitType const suit : k_suits) {
        for (int deg = 0; deg <= 63; ++deg) {
            for (CoreBeardStrand const& s : coreBeardStrands(suit, rad(deg))) {
                EXPECT_TRUE(rootOutside(suit, s)) << "pitch " << deg;
            }
        }
    }
}

TEST(CoreBeardStrands, ClearOfTheTorsoWhereverTheRootIsOutside) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<double> pitches;
        for (int deg = -static_cast<int>(k_look_neck_down_limit_deg);
             deg <= static_cast<int>(k_look_neck_up_limit_deg); ++deg)
            pitches.push_back(deg);
        for (double extra : {0.5, -0.5, -1.5, 12.3}) pitches.push_back(extra);
        for (double deg : pitches) {
            SCOPED_TRACE(testing::Message()
                         << "suit " << static_cast<int>(suit) << " pitch " << deg);
            for (CoreBeardStrand const& s : coreBeardStrands(suit, rad(deg))) {
                if (rootOutside(suit, s)) expectClear(suit, s);
            }
        }
    }
}

TEST(CoreBeardStrands, HangsBelowTheRootAtLevelAndUp) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<double> pitches;
        for (int deg = 0; deg <= 63; ++deg) pitches.push_back(deg);
        for (double extra : {0.5, 12.3, 62.5}) pitches.push_back(extra);
        for (double deg : pitches) {
            for (CoreBeardStrand const& s : coreBeardStrands(suit, rad(deg))) {
                std::vector<TubeSample> const tube = coreBeardTube(s);
                for (std::size_t i = 2; i < tube.size(); ++i) {
                    EXPECT_LT(tube[i].center_mm.z, s.knots_mm[0].z)
                        << "pitch " << deg << " sample " << i;
                }
            }
        }
    }
}

TEST(CoreBeardTube, TwentyFiveSamplesFromRootKnotToTipKnot) {
    for (suit::SuitType const suit : k_suits) {
        for (CoreBeardStrand const& s : coreBeardStrands(suit, rad(20.0))) {
            std::vector<TubeSample> const tube = coreBeardTube(s);
            ASSERT_EQ(tube.size(), 25u);
            EXPECT_LT(dist(tube.front().center_mm, s.knots_mm.front()), 1e-9);
            EXPECT_LT(dist(tube.back().center_mm, s.knots_mm.back()), 1e-9);
            EXPECT_DOUBLE_EQ(tube.front().radius_mm, s.root_radius_mm);
            EXPECT_DOUBLE_EQ(tube.back().radius_mm, s.tip_radius_mm);
            for (TubeSample const& t : tube) {
                EXPECT_LE(t.radius_mm, s.root_radius_mm + 1e-12);
                EXPECT_GE(t.radius_mm, s.tip_radius_mm - 1e-12);
            }
        }
    }
}

Vec3<Length> lengthMm(Vec3<double> const& v) {
    return {Length{v.x * mm}, Length{v.y * mm}, Length{v.z * mm}};
}

Vec3<double> inMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

// Chest on the world axes, head pitched by `pitch` about the chest's right, head at the joint.
SkeletonPose pitchedPose(suit::SuitType suit, double pitch) {
    SkeletonPose pose;
    BoneFrame& c = pose.bones[toUnderlying(Bone::k_chest)];
    c.right = {1.0, 0.0, 0.0};
    c.forward = {0.0, 1.0, 0.0};
    c.up = {0.0, 0.0, 1.0};
    BoneFrame& h = pose.bones[toUnderlying(Bone::k_head)];
    h.origin = lengthMm(headJoint(suit));
    h.right = {1.0, 0.0, 0.0};
    h.forward = {0.0, std::cos(pitch), std::sin(pitch)};
    h.up = {0.0, -std::sin(pitch), std::cos(pitch)};
    return pose;
}

void expectSameTubes(std::vector<std::vector<TubeSample>> const& got,
                     std::vector<CoreBeardStrand> const& strands, double tol) {
    ASSERT_EQ(got.size(), strands.size());
    for (std::size_t k = 0; k < got.size(); ++k) {
        std::vector<TubeSample> const want = coreBeardTube(strands[k]);
        ASSERT_EQ(got[k].size(), want.size());
        for (std::size_t i = 0; i < want.size(); ++i) {
            EXPECT_LT(dist(got[k][i].center_mm, want[i].center_mm), tol) << k << " " << i;
            EXPECT_NEAR(got[k][i].radius_mm, want[i].radius_mm, tol);
        }
    }
}

TEST(CoreBeardTubes, RestPoseEqualsBodyFrameTubesAtLevel) {
    for (suit::SuitType const suit : k_suits) {
        expectSameTubes(coreBeardTubes(pitchedPose(suit, 0.0), suit), coreBeardStrands(suit, 0.0),
                        1e-9);
    }
}

TEST(CoreBeardTubes, PitchedHeadGivesTheStrandsOfThatPitch) {
    for (suit::SuitType const suit : k_suits) {
        for (double deg : {25.0, -15.0}) {
            expectSameTubes(coreBeardTubes(pitchedPose(suit, rad(deg)), suit),
                            coreBeardStrands(suit, rad(deg)), 1e-6);
        }
    }
}

TEST(CoreBeardTubes, RigidMotionOfThePoseMovesEverySample) {
    double const yaw = 0.7;
    double const roll = -0.2;
    // R = Rz(yaw) * Rx(roll).
    auto const rot = [&](Vec3<double> const& v) {
        Vec3<double> const a{v.x, v.y * std::cos(roll) - v.z * std::sin(roll),
                             v.y * std::sin(roll) + v.z * std::cos(roll)};
        return Vec3<double>{a.x * std::cos(yaw) - a.y * std::sin(yaw),
                            a.x * std::sin(yaw) + a.y * std::cos(yaw), a.z};
    };
    Vec3<double> const shift{1234.0, -567.0, 89.0};
    auto const move = [&](Vec3<double> const& p) {
        Vec3<double> const r = rot(p);
        return Vec3<double>{r.x + shift.x, r.y + shift.y, r.z + shift.z};
    };
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const pose = pitchedPose(suit, rad(18.0));
        SkeletonPose moved = pose;
        for (Bone const bone : {Bone::k_chest, Bone::k_head}) {
            BoneFrame& f = moved.bones[toUnderlying(bone)];
            f.origin = lengthMm(move(inMm(f.origin)));
            f.right = rot(f.right);
            f.forward = rot(f.forward);
            f.up = rot(f.up);
        }
        std::vector<std::vector<TubeSample>> const a = coreBeardTubes(pose, suit);
        std::vector<std::vector<TubeSample>> const b = coreBeardTubes(moved, suit);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t k = 0; k < a.size(); ++k) {
            ASSERT_EQ(a[k].size(), b[k].size());
            for (std::size_t i = 0; i < a[k].size(); ++i) {
                EXPECT_LT(dist(move(a[k][i].center_mm), b[k][i].center_mm), 1e-6);
            }
        }
    }
}

TEST(CoreBeardRoot, EqualsTheFirstSampleOfTheFirstPathOnVariedPoses) {
    double const yaw = -1.3;
    double const roll = 0.15;
    auto const rot = [&](Vec3<double> const& v) {
        Vec3<double> const a{v.x, v.y * std::cos(roll) - v.z * std::sin(roll),
                             v.y * std::sin(roll) + v.z * std::cos(roll)};
        return Vec3<double>{a.x * std::cos(yaw) - a.y * std::sin(yaw),
                            a.x * std::sin(yaw) + a.y * std::cos(yaw), a.z};
    };
    for (suit::SuitType const suit : k_suits) {
        for (double const deg : {-80.0, -63.0, -20.0, -3.3, 0.0, 7.5, 31.0, 75.0, 90.0}) {
            SkeletonPose pose = pitchedPose(suit, rad(deg));
            for (Bone const bone : {Bone::k_chest, Bone::k_head}) {
                BoneFrame& f = pose.bones[toUnderlying(bone)];
                Vec3<double> const o = rot(inMm(f.origin));
                f.origin = lengthMm({o.x - 4321.0, o.y + 987.0, o.z + 55.5});
                f.right = rot(f.right);
                f.forward = rot(f.forward);
                f.up = rot(f.up);
            }
            TubeSample const first = coreBeardTubes(pose, suit).front().front();
            Vec3<double> const root = coreBeardRootMm(pose, suit);
            EXPECT_EQ(root.x, first.center_mm.x) << deg;
            EXPECT_EQ(root.y, first.center_mm.y) << deg;
            EXPECT_EQ(root.z, first.center_mm.z) << deg;
            EXPECT_EQ(coreBeardRootRadiusMm(suit), first.radius_mm) << deg;
        }
    }
}

TEST(CoreBeardDrawn, ThresholdAndInfinity) {
    EXPECT_FALSE(coreBeardDrawn(0.0));
    EXPECT_FALSE(coreBeardDrawn(std::nextafter(k_core_beard_min_radius_px, 0.0)));
    EXPECT_TRUE(coreBeardDrawn(k_core_beard_min_radius_px));
    EXPECT_TRUE(coreBeardDrawn(
        std::nextafter(k_core_beard_min_radius_px, std::numeric_limits<double>::infinity())));
    EXPECT_TRUE(coreBeardDrawn(std::numeric_limits<double>::infinity()));
}

// Smoke: a standing CORE heavy looking level, posed as the renderer poses it.
TEST(CoreBeardSmoke, StandingHeavyLookingLevelHangsClearBelowTheChin) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    PlayerState state;
    state.spawn.agent_id = 7;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.live.body.position = Vec3Point<ExactLength>{1500 * mm, -700 * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    Vec3<double> const view = aimDirFromYawPitch(1.1, 0.0);
    WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
    SkeletonPose const pose = posedSkeleton(state, aim, tickFromNanos(3'456'789'012));

    std::vector<std::vector<TubeSample>> const tubes = coreBeardTubes(pose, suit);
    ASSERT_EQ(tubes.size(), 14u);
    BoneFrame const& c = pose.bones[toUnderlying(Bone::k_chest)];
    BoneFrame const& h = pose.bones[toUnderlying(Bone::k_head)];
    Vec3<double> const j = headJoint(suit);
    Vec3<double> const o = inMm(h.origin);
    auto const to_rest = [&](Vec3<double> const& w) {
        Vec3<double> const d{w.x - o.x, w.y - o.y, w.z - o.z};
        auto const dot = [&](Vec3<double> const& a) { return a.x * d.x + a.y * d.y + a.z * d.z; };
        return Vec3<double>{j.x + dot(c.right), j.y + dot(c.forward), j.z + dot(c.up)};
    };
    std::vector<CoreBeardStrand> const strands = coreBeardStrands(suit, 0.0);
    for (std::size_t k = 0; k < tubes.size(); ++k) {
        double const chin_up = strands[k].knots_mm[0].z;
        for (std::size_t i = 2; i < tubes[k].size(); ++i) {
            Vec3<double> const p = to_rest(tubes[k][i].center_mm);
            EXPECT_GE(torsoOutside(suit, p), tubes[k][i].radius_mm - 1e-6) << k << " " << i;
            EXPECT_LT(p.z, chin_up) << k << " " << i;
        }
    }
}

}  // namespace
}  // namespace unbound::render
