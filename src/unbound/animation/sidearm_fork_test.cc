/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/sidearm_hand.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The side arm's fork link from sidearm_hand.hpp's Doxygen: sidearmArmourExit, sidearmForkWidths,
// the four-argument sidearmRing's mirror symmetry, sidearmSnapPose's ring, and the link's
// clearance at rest on every suit and side arm. No width, gap or knee value is pinned.
namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr MilliMeterF64 k_tol = 1e-6 * mm;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<weapon::WeaponType, 7> k_side_arms = {
    weapon::WeaponType::k_pistol,        weapon::WeaponType::k_revolver,
    weapon::WeaponType::k_shotgun,       weapon::WeaponType::k_thumper,
    weapon::WeaponType::k_ball_launcher, weapon::WeaponType::k_impaler_xs,
    weapon::WeaponType::k_imploder_xs};
constexpr weapon::WeaponCategoryType k_side_arm_category = weapon::WeaponCategoryType::k_side_arm;

Vec3<double> aimAt(double yaw_deg, double pitch_deg) {
    return aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                              pitch_deg * std::numbers::pi / 180.0);
}

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

weapon::WeaponType firstOfCategory(weapon::WeaponCategoryType category) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == category) return type;
    }
    return weapon::WeaponType::k_none;
}

// `suit` with the sword, then `side_arm`, a small, a medium and a large gun in slots melee, 1..4,
// each only if the suit carries that class.
PlayerState carrierState(suit::SuitType suit, weapon::WeaponType side_arm) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    auto const put = [&](InventorySlot slot, weapon::WeaponType w, int count) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] =
            count > 0 ? w : weapon::WeaponType::k_none;
    };
    put(InventorySlot::k_melee, weapon::WeaponType::k_sword, 1);
    put(InventorySlot::k_weapon_1, side_arm, capacity.sidearm);
    put(InventorySlot::k_weapon_2, firstOfCategory(weapon::WeaponCategoryType::k_small),
        capacity.small);
    put(InventorySlot::k_weapon_3, firstOfCategory(weapon::WeaponCategoryType::k_medium),
        capacity.medium);
    put(InventorySlot::k_weapon_4, firstOfCategory(weapon::WeaponCategoryType::k_large),
        capacity.large);
    return state;
}

struct Posed {
    PlayerState state;
    AgentPresentation presentation;
};

Posed settledOn(suit::SuitType suit, InventorySlot current, weapon::WeaponType side_arm) {
    Posed p{carrierState(suit, side_arm), {}};
    p.state.live.slots.current = static_cast<std::uint8_t>(current);
    p.presentation.previous_slot = p.state.live.slots.current;
    return p;
}

bool occupied(PlayerState const& state, InventorySlot slot) {
    return state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] !=
           weapon::WeaponType::k_none;
}

Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

// A rigid motion of world space: turn by `angle` about `axis` through the origin, then shift.
struct Rigid {
    Vec3<double> axis;
    double angle;
    Vec3<Length> shift;
    Vec3<double> dir(Vec3<double> const& v) const { return turned(v, axis, angle); }
    Vec3<Length> point(Vec3<Length> const& p) const {
        Vec3<double> const q =
            turned(Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                                p.z.numerical_value_in(mm)},
                   axis, angle);
        return Vec3<Length>{q.x * mm, q.y * mm, q.z * mm} + shift;
    }
    BoneFrame bone(BoneFrame const& b) const {
        return BoneFrame{.origin = point(b.origin),
                         .right = dir(b.right),
                         .forward = dir(b.forward),
                         .up = dir(b.up)};
    }
};

constexpr Rigid k_rigid{
    .axis = {0.36, -0.48, 0.8}, .angle = 1.3, .shift = {250.0 * mm, -80.0 * mm, 40.0 * mm}};

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol = k_tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

BoneFrame restBone(ForearmHull const& hull) {
    return BoneFrame{.origin = hull.elbow,
                     .right = Vec3<double>{1.0, 0.0, 0.0},
                     .forward = Vec3<double>{0.0, 1.0, 0.0},
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

// The armour cone of sidearmArmourExit's \detail: its radius at axial distance `t`.
Length armourRadius(ForearmHull const& hull, Length t) {
    return hull.elbow_outer_radius + (hull.front_outer_radius - hull.elbow_outer_radius) *
                                         (t / hull.front_along).numerical_value_in(mp_units::one);
}

// World point `p` in the rest frame of `hull`, the armour carried by `bone` (sidearmArmourExit's
// inverse of forearmMountPoint).
Vec3<Length> restPoint(ForearmHull const& hull, BoneFrame const& bone, Vec3<Length> const& p) {
    Vec3<Length> const d = p - bone.origin;
    return hull.elbow + Vec3<Length>{dot(d, bone.right), dot(d, bone.forward), dot(d, bone.up)};
}

// sidearmArmourExit's \pre on `dir`: not within the cone's half-angle of the hull's axis.
bool exitDirAllowed(ForearmHull const& hull, BoneFrame const& bone, Vec3<double> const& dir) {
    Vec3<double> const v{dot(dir, bone.right), dot(dir, bone.forward), dot(dir, bone.up)};
    double const tv = dot(v, hull.axis);
    double const m = ((hull.front_outer_radius - hull.elbow_outer_radius) / hull.front_along)
                         .numerical_value_in(mp_units::one);
    Vec3<double> const radial = v - hull.axis * tv;
    return dot(radial, radial) > (m * tv) * (m * tv);
}

struct Cone {
    Length t;
    Length radial;
};

// The axial distance and the radial distance of world point `p` about the armour's axis.
Cone coneCoords(ForearmHull const& hull, BoneFrame const& bone, Vec3<Length> const& p) {
    Vec3<Length> const x = restPoint(hull, bone, p) - hull.elbow;
    Length const t = dot(x, hull.axis);
    return {t, magnitude(x - hull.axis * t)};
}

// A game right arm, its forearm bone and the side arm's snap pose, settled on `current`.
struct GamePose {
    Posed p;
    WeaponAim aim;
    HumanArmPose arm;
    BoneFrame forearm;
};

GamePose gamePose(suit::SuitType suit, weapon::WeaponType w, InventorySlot current,
                  double pitch_deg) {
    Posed const p = settledOn(suit, current, w);
    WeaponAim const aim = along(p.state, aimAt(0.0, pitch_deg));
    HumanArmPose const arm = humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
    return {p, aim, arm,
            forearmBone(torsoSkeletonPose(p.state, aim.frame, {}), arm, BodySide::k_right)};
}

struct SnapCase {
    std::string what;
    suit::SuitType suit;
    weapon::WeaponType w;
    BoneFrame forearm;
    HumanArmPose arm;
};

// Rest (settled on the melee slot) and in-hand (settled on the side arm) arms at three pitches.
std::vector<SnapCase> snapCases() {
    std::vector<SnapCase> out;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_side_arms) {
            if (!sidearmSlot(carrierState(suit, w)).has_value()) continue;
            for (double const pitch : {-60.0, 0.0, 60.0}) {
                for (InventorySlot const current :
                     {InventorySlot::k_melee, InventorySlot::k_weapon_1}) {
                    GamePose const g = gamePose(suit, w, current, pitch);
                    out.push_back({std::string(suit::name(suit)) + " " +
                                       std::string(weapon::name(w)) + " slot " +
                                       std::to_string(static_cast<int>(current)) + " pitch " +
                                       std::to_string(pitch),
                                   suit, w, g.forearm, g.arm});
                }
            }
        }
    }
    return out;
}

// --- sidearmArmourExit ---

// From a point on the hull's axis, straight out across it: the cone's radius there, on the rest
// bone and on a posed game bone.
TEST(SidearmArmourExitTest, FromTheAxisPerpendicularToItIsTheConesRadiusThere) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        Vec3<double> const across = normalized(cross(hull.axis, Vec3<double>{0.0, 0.0, 1.0}));
        Vec3<double> const across2 = normalized(cross(hull.axis, across));
        GamePose const g =
            gamePose(suit, weapon::WeaponType::k_pistol, InventorySlot::k_melee, 20.0);
        for (double const share : {0.1, 0.5, 0.9}) {
            Length const t = hull.front_along * share;
            Vec3<Length> const on_axis = hull.elbow + hull.axis * t;
            for (Vec3<double> const& dir :
                 {across, across * -1.0, across2, normalized(across + across2)}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " share " + std::to_string(share));
                EXPECT_QUANTITY_NEAR(sidearmArmourExit(suit, restBone(hull), on_axis, dir),
                                     armourRadius(hull, t), k_tol);
                EXPECT_QUANTITY_NEAR(
                    sidearmArmourExit(suit, g.forearm, forearmMountPoint(g.forearm, hull, on_axis),
                                      boneDirection(g.forearm, dir)),
                    armourRadius(hull, t), k_tol);
            }
        }
    }
}

// From the pin along +q and -q of a snap pose: the exit point lies on the cone, and 0.1 mm before
// it the line is still inside.
TEST(SidearmArmourExitTest, FromThePinAlongTheBarItEndsOnTheConeFromInside) {
    std::vector<SnapCase> const cases = snapCases();
    ASSERT_FALSE(cases.empty());
    for (SnapCase const& c : cases) {
        ForearmHull const hull = forearmHull(c.suit, BodySide::k_right);
        for (double const s : {0.0, 0.5, 1.0}) {
            SCOPED_TRACE(c.what + " s " + std::to_string(s));
            SidearmSnapPose const snap = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            Vec3<double> const q = normalized(snap.ring.points[1] - snap.pivot);
            for (Vec3<double> const& dir : {q, q * -1.0}) {
                ASSERT_TRUE(exitDirAllowed(hull, c.forearm, dir));
                Length const d = sidearmArmourExit(c.suit, c.forearm, snap.pivot, dir);
                EXPECT_GT(d, 0.0 * mm);
                Cone const at = coneCoords(hull, c.forearm, snap.pivot + dir * d);
                EXPECT_QUANTITY_NEAR(at.radial, armourRadius(hull, at.t), k_tol);
                Cone const before = coneCoords(hull, c.forearm, snap.pivot + dir * (d - 0.1 * mm));
                EXPECT_LT(before.radial, armourRadius(hull, before.t));
            }
        }
    }
}

TEST(SidearmArmourExitTest, OneRigidMotionOfBoneFromAndDirLeavesItUnchanged) {
    int checked = 0;
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        ForearmHull const hull = forearmHull(c.suit, BodySide::k_right);
        Vec3<Length> const pin = sidearmPivot(c.suit, c.w, c.forearm);
        for (Vec3<double> const& dir :
             {Vec3<double>{1.0, 0.0, 0.0}, normalized(Vec3<double>{0.2, -0.6, 0.77}),
              normalized(Vec3<double>{-0.5, 0.5, -0.7})}) {
            if (!exitDirAllowed(hull, c.forearm, dir)) continue;
            ++checked;
            EXPECT_QUANTITY_NEAR(sidearmArmourExit(c.suit, c.forearm, pin, dir),
                                 sidearmArmourExit(c.suit, k_rigid.bone(c.forearm),
                                                   k_rigid.point(pin), k_rigid.dir(dir)),
                                 k_tol);
        }
    }
    EXPECT_GT(checked, 0);
}

// --- sidearmForkWidths ---

TEST(SidearmForkWidthsTest, EachIsTheArmourExitPlusBarAndGapButAtLeastTheMinimum) {
    Length const min_width = MilliMeterF64{k_sidearm_fork_half_width_min};
    Length const clearance =
        MilliMeterF64{k_sidearm_ring_bar_radius} + MilliMeterF64{k_sidearm_fork_joint_gap};
    int checked = 0;
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        ForearmHull const hull = forearmHull(c.suit, BodySide::k_right);
        Vec3<Length> const pin = sidearmPivot(c.suit, c.w, c.forearm);
        for (Vec3<double> const& q : {boneDirection(c.forearm, Vec3<double>{0.0, 0.0, 1.0}),
                                      boneDirection(c.forearm, Vec3<double>{1.0, 0.0, 0.0}),
                                      normalized(Vec3<double>{0.3, 0.4, -0.866})}) {
            // The \pre is even in `q`, so it covers `-q` too.
            if (!exitDirAllowed(hull, c.forearm, q)) continue;
            ++checked;
            SidearmForkWidths const widths = sidearmForkWidths(c.suit, c.forearm, pin, q);
            EXPECT_GE(widths.plus, min_width);
            EXPECT_GE(widths.minus, min_width);
            EXPECT_QUANTITY_NEAR(
                widths.plus,
                std::max(Length{sidearmArmourExit(c.suit, c.forearm, pin, q) + clearance},
                         min_width),
                k_tol);
            EXPECT_QUANTITY_NEAR(
                widths.minus,
                std::max(Length{sidearmArmourExit(c.suit, c.forearm, pin, q * -1.0) + clearance},
                         min_width),
                k_tol);
        }
    }
    EXPECT_GT(checked, 0);
}

// --- sidearmRing ---

// Swapping the two widths mirrors the loop across the line through the pin along `u`: the joints,
// the legs' knees and the round end trade sides.
TEST(SidearmRingTest, SwappingTheWidthsMirrorsTheLoopAcrossTheLinkLine) {
    constexpr std::size_t k_n = k_sidearm_ring_arc_segments;
    Vec3<Length> const pivot{-20.0 * mm, 15.0 * mm, 950.0 * mm};
    Vec3<double> const u = normalized(Vec3<double>{0.4, 0.7, -0.3});
    Vec3<double> const axle = normalized(cross(u, Vec3<double>{0.0, 0.0, 1.0}) + u * 0.3);
    Vec3<double> const q = normalized(axle - u * dot(axle, u));
    Vec3<Length> const attach = pivot + u * (80.0 * mm);
    SidearmForkWidths const widths{.plus = 62.0 * mm, .minus = 57.0 * mm};
    SidearmRing const a = sidearmRing(pivot, attach, axle, widths);
    SidearmRing const b =
        sidearmRing(pivot, attach, axle, {.plus = widths.minus, .minus = widths.plus});
    auto const mirror = [&](Vec3<Length> const& p) {
        Vec3<Length> const d = p - pivot;
        return pivot + u * dot(d, u) - q * dot(d, q);
    };
    auto const partner = [&](std::size_t i) -> std::size_t {
        if (i == 0) return 1;
        if (i == 1) return 0;
        if (i == 2) return 4 + k_n;
        if (i == 4 + k_n) return 2;
        return 3 + k_n - (i - 3);
    };
    for (std::size_t i = 0; i < k_sidearm_ring_point_count; ++i) {
        SCOPED_TRACE(i);
        expectNear(mirror(a.points[i]), b.points[partner(i)]);
    }
}

// --- sidearmSnapPose: its ring ---

TEST(SidearmSnapPoseTest, ItsRingIsTheForkWithTheWidthsOfThePinAtRestMidArcAndInTheHand) {
    for (SnapCase const& c : snapCases()) {
        Vec3<Length> const pin = sidearmPivot(c.suit, c.w, c.forearm);
        Vec3<Length> const r0 =
            sidearmAttachPoint(sidearmRestBox(c.suit, c.w, c.forearm), c.w) - pin;
        HandAxes const x = sidearmLinkHandAxes(c.suit, c.forearm);
        HumanArmPose link = c.arm;
        link.hand_forward = x.forward;
        link.hand_up = x.up;
        Vec3<Length> const r1 = sidearmAttachPoint(sidearmInHandBox(c.suit, c.w, link), c.w) - pin;
        Vec3<double> const k = normalized(cross(r0, r1));
        for (double const s : {0.0, 0.5, 1.0}) {
            SCOPED_TRACE(c.what + " s " + std::to_string(s));
            SidearmSnapPose const snap = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            Vec3<Length> const attach = sidearmAttachPoint(snap.gun, c.w);
            Vec3<double> const u = normalized(attach - pin);
            Vec3<double> const q = normalized(k - u * dot(k, u));
            SidearmRing const want =
                sidearmRing(pin, attach, k, sidearmForkWidths(c.suit, c.forearm, pin, q));
            for (std::size_t i = 0; i < want.points.size(); ++i) {
                expectNear(want.points[i], snap.ring.points[i]);
            }
        }
    }
}

// On the game's arms the link's bar direction `q` (and `-q`) meets sidearmArmourExit's \pre:
// outside the armour cone's half-angle of the forearm axis, for every suit, side arm, pitch in
// [-60, 60] and `s` in [0, 1].
TEST(SidearmSnapPoseTest, OnTheGamesArmsItsBarDirectionMeetsTheArmourExitPrecondition) {
    std::size_t checked = 0;
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        for (weapon::WeaponType const w : k_side_arms) {
            if (!sidearmSlot(carrierState(suit, w)).has_value()) continue;
            for (double pitch = -60.0; pitch <= 60.0; pitch += 15.0) {
                for (InventorySlot const current :
                     {InventorySlot::k_melee, InventorySlot::k_weapon_1}) {
                    GamePose const g = gamePose(suit, w, current, pitch);
                    Vec3<Length> const pin = sidearmPivot(suit, w, g.forearm);
                    Vec3<Length> const r0 =
                        sidearmAttachPoint(sidearmRestBox(suit, w, g.forearm), w) - pin;
                    HandAxes const x = sidearmLinkHandAxes(suit, g.forearm);
                    HumanArmPose link = g.arm;
                    link.hand_forward = x.forward;
                    link.hand_up = x.up;
                    Vec3<Length> const r1 =
                        sidearmAttachPoint(sidearmInHandBox(suit, w, link), w) - pin;
                    Vec3<double> const k = normalized(cross(r0, r1));
                    for (int step = 0; step <= 10; ++step) {
                        double const share = step / 10.0;
                        SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                     std::string(weapon::name(w)) + " pitch " +
                                     std::to_string(pitch) + " s " + std::to_string(share));
                        SidearmSnapPose const snap =
                            sidearmSnapPose(suit, w, g.forearm, g.arm, share);
                        Vec3<double> const u = normalized(sidearmAttachPoint(snap.gun, w) - pin);
                        Vec3<double> const q = normalized(k - u * dot(k, u));
                        EXPECT_TRUE(exitDirAllowed(hull, g.forearm, q));
                        EXPECT_TRUE(exitDirAllowed(hull, g.forearm, -q));
                        ++checked;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0u);
}

// --- the link at rest: clearance ---

// Signed distance of `p` outside the box `b` (negative inside), mm.
double boxOutsideMm(WeaponBoxPose const& b, Vec3<Length> const& p) {
    Vec3<Length> const d = p - b.center;
    std::array<double, 3> const q = {
        (abs(dot(d, b.right)) - b.half_extents.x).numerical_value_in(mm),
        (abs(dot(d, b.up)) - b.half_extents.y).numerical_value_in(mm),
        (abs(dot(d, b.forward)) - b.half_extents.z).numerical_value_in(mm)};
    double outside = 0.0;
    for (double const v : q) outside += std::max(v, 0.0) * std::max(v, 0.0);
    return std::sqrt(outside) + std::min(std::max({q[0], q[1], q[2]}), 0.0);
}

// Calls `f(point, on_leg)` every 1 mm (at most) along the legs, turn-ins and round end.
template <typename F>
void forLinkSamples(SidearmRing const& ring, F&& f) {
    constexpr std::size_t k_n = k_sidearm_ring_point_count;
    for (std::size_t i = 1; i < k_n; ++i) {  // segment 0 -> 1 is the back bar
        Vec3<Length> const a = ring.points[i];
        Vec3<Length> const b = ring.points[(i + 1) % k_n];
        bool const leg = i == 1 || i == k_n - 1;
        int const steps =
            std::max(1, static_cast<int>(std::ceil(magnitude(b - a).numerical_value_in(mm))));
        for (int j = 0; j <= steps; ++j) f(a + (b - a) * (static_cast<double>(j) / steps), leg);
    }
}

TEST(SidearmLinkRestClearanceTest, AtRestTheForkClearsTheGunTheHandsTheBodyAndTheArmour) {
    double const bar = MilliMeterF64{k_sidearm_ring_bar_radius}.numerical_value_in(mm);
    int checked = 0;
    int armour_samples = 0;
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        for (weapon::WeaponType const w : k_side_arms) {
            PlayerState const loadout = carrierState(suit, w);
            std::optional<InventorySlot> const side = sidearmSlot(loadout);
            if (!side.has_value()) continue;
            for (InventorySlot const current :
                 {InventorySlot::k_melee, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
                if (current == *side || !occupied(loadout, current)) continue;
                for (double const pitch : {-60.0, -30.0, 0.0, 30.0, 60.0}) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " current " +
                                 std::to_string(static_cast<int>(current)) + " pitch " +
                                 std::to_string(pitch));
                    GamePose const g = gamePose(suit, w, current, pitch);
                    PlayerState const& state = g.p.state;
                    AgentPresentation const& pres = g.p.presentation;
                    std::optional<SidearmSnapPose> const snap =
                        sidearmSnapPoseOf(state, g.aim, k_now, {}, pres);
                    ASSERT_TRUE(snap.has_value());
                    ASSERT_EQ(*sidearmHandShare(state, pres, k_now), 0.0);
                    auto const boxes = weaponBoxPoses(state, g.aim, k_now, {}, pres);
                    ASSERT_TRUE(boxes[static_cast<std::size_t>(*side)].has_value());
                    double const fold = 1.0 - weaponOpenFraction(state, pres, k_now, *side);
                    WeaponPartPoses const gun_parts =
                        weaponPartPoses(*boxes[static_cast<std::size_t>(*side)], w, 0.0, fold, 0.0,
                                        k_side_arm_category);
                    std::optional<WeaponBoxPose> const held =
                        boxes[static_cast<std::size_t>(current)];
                    HumanHandPoses const hands = humanHandPoses(state, g.aim, k_now, {}, pres);
                    BodyPartPoses const body = bodyPartPosesOn(
                        state, posedSkeleton(state, g.aim, k_now, {}, pres), BodyLayer::k_core);
                    Vec3<Length> const attach = sidearmAttachPoint(snap->gun, w);
                    double worst_gun = -1e9;
                    double worst_hand = -1e9;
                    double worst_body = -1e9;
                    double worst_held = -1e9;
                    double worst_armour = -1e9;
                    forLinkSamples(snap->ring, [&](Vec3<Length> const& p, bool leg) {
                        if (magnitude(p - attach) > 20.0 * mm) {
                            for (std::size_t i = 0; i < gun_parts.count; ++i) {
                                worst_gun = std::max(
                                    worst_gun, bar - boxOutsideMm(gun_parts.parts[i].pose, p));
                            }
                        }
                        for (HandPose const* hand : {&hands.left, &hands.right}) {
                            for (WeaponBoxPose const& part : hand->parts) {
                                worst_hand = std::max(worst_hand, bar - boxOutsideMm(part, p));
                            }
                        }
                        for (std::size_t j = 0; j < body.count; ++j) {
                            BodyPartPose const& part = body.parts[j];
                            if (part.kind == BodyPartKind::k_hand) continue;
                            if (part.kind == BodyPartKind::k_forearm &&
                                part.side == BodySide::k_right) {
                                continue;
                            }
                            worst_body = std::max(
                                worst_body,
                                bar - posedBodyPartOutsideMm(state, BodyLayer::k_core, part, p));
                        }
                        if (held.has_value()) {
                            worst_held = std::max(worst_held, bar - boxOutsideMm(*held, p));
                        }
                        Cone const at = coneCoords(hull, g.forearm, p);
                        if (leg && at.t >= 0.0 * mm && at.t <= hull.front_along) {
                            ++armour_samples;
                            worst_armour = std::max(
                                worst_armour,
                                (armourRadius(hull, at.t) - at.radial).numerical_value_in(mm) +
                                    bar);
                        }
                    });
                    EXPECT_LE(worst_gun, 1.0) << "side arm parts";
                    EXPECT_LE(worst_hand, 1.0) << "hands";
                    EXPECT_LE(worst_body, 1.0) << "core body";
                    EXPECT_LE(worst_held, 1.0) << "held gun";
                    EXPECT_LE(worst_armour, 1e-6) << "right forearm armour";
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_GT(armour_samples, 0);
}

}  // namespace
}  // namespace unbound
