/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/hand_follow.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The drawn hands' continuity (hand_follow.hpp) and the offsets humanArmPoses applies
// (human_arm_pose.hpp "Hand follow", body_motion.hpp HandOffsets), from their Doxygen. Rates and
// durations are read through the documented constants, never as literal figures.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using suit::SuitType;
using weapon::WeaponType;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};
constexpr std::uint64_t k_id = 7;
constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_frame_60 = 16'666'667;
constexpr std::int64_t k_frame_240 = 4'166'667;

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }

TickPoint at(std::int64_t pose_ns) { return tickFromNanos(pose_ns); }

// A suit with the layout loadout (side arm, chaingun S on the small and, where there is one, on
// the medium carrier), settled on `current`; the presentation folded from real stamps.
struct Rig {
    PlayerState state;
    AgentPresentation presentation;
    InventorySlot side = InventorySlot::k_melee;
    InventorySlot small = InventorySlot::k_melee;
    std::optional<InventorySlot> medium;
};

Rig layoutRig(SuitType suit, std::uint64_t id = k_id) {
    std::optional<TubeLayoutState> l =
        tubeLayoutState(suit, StowSlot::k_medium, WeaponType::k_chaingun_s);
    if (!l.has_value()) l = tubeLayoutState(suit, StowSlot::k_small, WeaponType::k_chaingun_s);
    EXPECT_TRUE(l.has_value()) << "test setup: a layout loadout";
    Rig r{l->state, {}};
    r.state.spawn.agent_id = id;
    for (auto s = idx(InventorySlot::k_weapon_1); s <= idx(InventorySlot::k_weapon_4); ++s) {
        auto const slot = static_cast<InventorySlot>(s);
        if (r.state.spawn.loadout.weapons[s] == WeaponType::k_none) continue;
        std::optional<StowSlot> const t = tubeSlotOf(r.state, slot);
        if (!t.has_value() && r.side == InventorySlot::k_melee) r.side = slot;
        if (t == StowSlot::k_small && r.small == InventorySlot::k_melee) r.small = slot;
        if (t == StowSlot::k_medium && !r.medium.has_value()) r.medium = slot;
    }
    EXPECT_NE(r.side, InventorySlot::k_melee) << "test setup: a side arm";
    EXPECT_NE(r.small, InventorySlot::k_melee) << "test setup: a small tube gun";
    return r;
}

Rig settledOn(SuitType suit, InventorySlot which) {
    Rig r = layoutRig(suit);
    r.state.live.slots.current = idx(which);
    return r;
}

void select(Rig& r, InventorySlot to, std::int64_t at_ns) {
    PlayerState const before = r.state;
    r.state.live.slots.current = idx(to);
    r.state.live.slots.switched_at = at(at_ns);
    r.presentation = foldPresentation(r.presentation, before, r.state, nullptr, at(at_ns));
}

WeaponAim aimOf(PlayerState const& state, double yaw = std::numbers::pi / 2.0, double pitch = 0.0) {
    Vec3<double> const view = aimDirFromYawPitch(yaw, pitch);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

std::array<ChestHand, 2> authored(Rig const& r, std::int64_t t_ns, WeaponAim const& aim) {
    return authoredChestHands(r.state, aim, at(t_ns), {}, r.presentation);
}

std::optional<HandOffsets> resolve(HandFollowHold& hold, Rig const& r, std::int64_t pose_ns,
                                   WeaponAim const& aim, BodyMotion const& motion = {}) {
    return resolveHandFollow(hold, r.state, aim, at(pose_ns), motion, r.presentation, pose_ns);
}

std::optional<HandOffsets> resolve(HandFollowHold& hold, Rig const& r, std::int64_t pose_ns) {
    return resolve(hold, r, pose_ns, aimOf(r.state));
}

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

BoneFrame chestOf(PlayerState const& state, WeaponAim const& aim, BodyMotion const& motion = {}) {
    BodyMotion m0 = motion;
    m0.hand_follow.reset();
    return torsoSkeletonPose(state, aim.frame, m0).bones[toUnderlying(Bone::k_chest)];
}

Vec3<double> inChest(BoneFrame const& c, Vec3<double> const& v) {
    return {dot(v, c.right), dot(v, c.forward), dot(v, c.up)};
}

Vec3<double> toWorld(BoneFrame const& c, Vec3<double> const& v) {
    return c.right * v.x + c.forward * v.y + c.up * v.z;
}

// `v` turned by the rotation vector `r` (Rodrigues).
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& r) {
    double const a = magnitude(r);
    if (a == 0.0) return v;
    Vec3<double> const k = r / a;
    return v * std::cos(a) + cross(k, v) * std::sin(a) + k * (dot(k, v) * (1.0 - std::cos(a)));
}

// The angle of the turn `M_b M_a^T` between two hands' axes.
double turnAngle(ChestHand const& a, ChestHand const& b) {
    double tr = 0.0;
    for (std::size_t i = 0; i < 3; ++i) tr += dot(b.axes[i], a.axes[i]);
    return std::acos(std::clamp((tr - 1.0) / 2.0, -1.0, 1.0));
}

template <class Q>
bool same(Vec3<Q> const& a, Vec3<Q> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

HandOffset const& handOf(HandOffsets const& o, std::size_t i) { return i == 0 ? o.left : o.right; }

void expectVecNear(Vec3<double> const& want, Vec3<double> const& got, double tol,
                   std::string const& what = {}) {
    EXPECT_NEAR(want.x, got.x, tol) << what;
    EXPECT_NEAR(want.y, got.y, tol) << what;
    EXPECT_NEAR(want.z, got.z, tol) << what;
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b, std::string const& what = {}) {
    EXPECT_TRUE(same(a.shoulder, b.shoulder)) << what;
    EXPECT_TRUE(same(a.elbow, b.elbow)) << what;
    EXPECT_TRUE(same(a.wrist, b.wrist)) << what;
    EXPECT_TRUE(same(a.hand_forward, b.hand_forward)) << what;
    EXPECT_TRUE(same(a.hand_up, b.hand_up)) << what;
    EXPECT_EQ(a.hold, b.hold) << what;
    EXPECT_EQ(a.grip, b.grip) << what;
    EXPECT_EQ(a.open_share, b.open_share) << what;
}

void expectSameEntry(HandFollowHoldEntry const& a, HandFollowHoldEntry const& b) {
    EXPECT_EQ(a.offsets, b.offsets);
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(same(a.authored[i].palm, b.authored[i].palm));
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_TRUE(same(a.authored[i].axes[k], b.authored[i].axes[k]));
        }
    }
    EXPECT_EQ(a.switched_at, b.switched_at);
    EXPECT_EQ(a.last_ns, b.last_ns);
    EXPECT_EQ(a.valid, b.valid);
    EXPECT_EQ(a.seen, b.seen);
}

void expectSameChestHands(std::array<ChestHand, 2> const& a, std::array<ChestHand, 2> const& b,
                          double tol, std::string const& what = {}) {
    for (std::size_t i = 0; i < 2; ++i) {
        expectVecNear(a[i].palm, b[i].palm, tol * 1000.0, what + " palm");
        for (std::size_t k = 0; k < 3; ++k) expectVecNear(a[i].axes[k], b[i].axes[k], tol, what);
    }
}

// The interrupted sequence of the probe: settled on `start`, `first` at k_t0, `second` at
// k_t0 + `gap_ns`, each stamp a separate state with its folded presentation.
struct Sequence {
    std::vector<std::pair<std::int64_t, Rig>> stages;

    Rig const& at(std::int64_t pose_ns) const {
        Rig const* r = &stages.front().second;
        for (auto const& [from, rig] : stages) {
            if (from <= pose_ns) r = &rig;
        }
        return *r;
    }
};

Sequence twoSwitches(SuitType suit, InventorySlot start, InventorySlot first, InventorySlot second,
                     std::int64_t gap_ns) {
    Sequence q;
    Rig r = settledOn(suit, start);
    q.stages.emplace_back(0, r);
    select(r, first, k_t0);
    q.stages.emplace_back(k_t0, r);
    select(r, second, k_t0 + gap_ns);
    q.stages.emplace_back(k_t0 + gap_ns, r);
    return q;
}

// The sub-steps of `resolveHandFollow` from `from_ns` to `to_ns` for hand `i` of `r`: the sum of
// `min(|d|, jump h)` and whether any sub-step's palm or turn is beyond the jump threshold.
struct SubSteps {
    double capped_mm = 0.0;
    double authored_mm = 0.0;
    double capped_rad = 0.0;
    bool palm_jump = false;
    bool turn_jump = false;
};

SubSteps subSteps(Rig const& r, WeaponAim const& aim, std::int64_t from_ns, std::int64_t to_ns,
                  std::size_t i) {
    SubSteps out;
    ChestHand a = authored(r, from_ns, aim)[i];
    for (std::int64_t t = from_ns; t < to_ns;) {
        std::int64_t const end = std::min(t + k_hand_follow_substep_ns, to_ns);
        double const h = static_cast<double>(end - t) * 1e-6;
        ChestHand const b = authored(r, end, aim)[i];
        double const d = magnitude(b.palm - a.palm);
        out.capped_mm += std::min(d, k_hand_follow_jump_mm_per_ms * h);
        out.authored_mm += d;
        if (d > k_hand_follow_jump_mm_per_ms * h) out.palm_jump = true;
        double const w = turnAngle(a, b);
        out.capped_rad += std::min(w, k_hand_follow_jump_rad_per_ms * h);
        if (w > k_hand_follow_jump_rad_per_ms * h) out.turn_jump = true;
        a = b;
        t = end;
    }
    return out;
}

// The drawn hand: the authored axes turned by the offset's rotation (chest frame).
ChestHand drawnHand(ChestHand const& a, HandOffset const& o) {
    ChestHand d{a.palm + o.palm, {}};
    for (std::size_t k = 0; k < 3; ++k) d.axes[k] = rotated(a.axes[k], o.turn);
    return d;
}

std::vector<InventorySlot> slotsOf(Rig const& r) {
    std::vector<InventorySlot> s = {r.side, r.small};
    if (r.medium.has_value()) s.push_back(*r.medium);
    return s;
}

// --- authoredChestHands ---

TEST(AuthoredChestHandsTest, IsHumanArmPosesPalmsAndAxesInTheChestFrame) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Sequence const q = twoSwitches(suit, layoutRig(suit).small, layoutRig(suit).side,
                                       layoutRig(suit).small, 50 * k_ms);
        for (std::int64_t const t :
             {k_t0 - 100 * k_ms, k_t0 + 20 * k_ms, k_t0 + 70 * k_ms, k_t0 + 400 * k_ms}) {
            Rig const& r = q.at(t);
            for (double const pitch : {-0.4, 0.0, 0.5}) {
                WeaponAim const aim = aimOf(r.state, 1.0, pitch);
                HumanArmPoses const arms = humanArmPoses(r.state, aim, at(t), {}, r.presentation);
                BoneFrame const c = chestOf(r.state, aim);
                std::array<ChestHand, 2> const h = authored(r, t, aim);
                std::array<HumanArmPose const*, 2> const arm = {&arms.left, &arms.right};
                for (std::size_t i = 0; i < 2; ++i) {
                    Vec3<Length> const back = c.origin + toWorld(c, h[i].palm) * (1.0 * mm);
                    Vec3<Length> const palm = palmCenter(suit, *arm[i]);
                    EXPECT_QUANTITY_NEAR(palm.x, back.x, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(palm.y, back.y, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(palm.z, back.z, 1e-6 * mm);
                    Vec3<double> const f = arm[i]->hand_forward;
                    Vec3<double> const u = arm[i]->hand_up;
                    expectVecNear(inChest(c, cross(f, u)), h[i].axes[0], 1e-9, "right axis");
                    expectVecNear(inChest(c, f), h[i].axes[1], 1e-9, "forward axis");
                    expectVecNear(inChest(c, u), h[i].axes[2], 1e-9, "up axis");
                }
            }
        }
    }
}

TEST(AuthoredChestHandsTest, DoesNotDependOnTheHandFollowOffsets) {
    Rig const r = settledOn(SuitType::k_medium, layoutRig(SuitType::k_medium).small);
    WeaponAim const aim = aimOf(r.state);
    BodyMotion with;
    with.torso_pitch = 0.1;
    with.hand_follow =
        HandOffsets{{{20.0, -10.0, 5.0}, {0.0, 0.3, 0.0}}, {{-15.0, 30.0, 0.0}, {0.2, 0.0, -0.1}}};
    BodyMotion without = with;
    without.hand_follow.reset();
    std::array<ChestHand, 2> const a = authoredChestHands(r.state, aim, at(k_t0), with, {});
    std::array<ChestHand, 2> const b = authoredChestHands(r.state, aim, at(k_t0), without, {});
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(same(a[i].palm, b[i].palm));
        for (std::size_t k = 0; k < 3; ++k) EXPECT_TRUE(same(a[i].axes[k], b[i].axes[k]));
    }
}

// With the melee slot current and no swing both hands are on the ready pose, which the chest
// carries: turning the heading or leaning the body moves them rigidly with the chest.
TEST(AuthoredChestHandsTest, AYawedOrLeanedBodyWithRigidHandsGivesTheSameChestHands) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const r = settledOn(suit, InventorySlot::k_melee);
        WeaponAim const aim = aimOf(r.state, 0.3, 0.0);
        HumanArmPoses const arms = humanArmPoses(r.state, aim, at(k_t0), {}, r.presentation);
        ASSERT_EQ(arms.left.hold, HandHold::k_ready) << "test setup: rigid hands";
        ASSERT_EQ(arms.right.hold, HandHold::k_ready) << "test setup: rigid hands";
        std::array<ChestHand, 2> const base =
            authoredChestHands(r.state, aim, at(k_t0), {}, r.presentation);
        std::array<ChestHand, 2> const yawed =
            authoredChestHands(r.state, aimOf(r.state, 2.1, 0.0), at(k_t0), {}, r.presentation);
        expectSameChestHands(base, yawed, 1e-9, "yawed");
        BodyMotion lean;
        lean.root_pitch = 0.25;
        lean.root_roll = -0.15;
        expectSameChestHands(base, authoredChestHands(r.state, aim, at(k_t0), lean, r.presentation),
                             1e-9, "leaned");
    }
}

// --- humanArmPoses with hand_follow ---

TEST(HumanArmPosesHandFollowTest, AZeroOffsetIsBitForBitTheResultWithout) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Sequence const q = twoSwitches(suit, layoutRig(suit).small, layoutRig(suit).side,
                                       layoutRig(suit).small, 50 * k_ms);
        BodyMotion zero_motion;
        zero_motion.hand_follow = HandOffsets{};
        for (std::int64_t const t :
             {k_t0 - 100 * k_ms, k_t0 + 20 * k_ms, k_t0 + 70 * k_ms, k_t0 + 400 * k_ms}) {
            Rig const& r = q.at(t);
            WeaponAim const aim = aimOf(r.state);
            HumanArmPoses const a = humanArmPoses(r.state, aim, at(t), {}, r.presentation);
            HumanArmPoses const b = humanArmPoses(r.state, aim, at(t), zero_motion, r.presentation);
            expectSameArm(a.left, b.left, "left");
            expectSameArm(a.right, b.right, "right");
        }
    }
}

// A palm offset on one hand: that palm moves by the offset's chest-frame vector, the other hand
// is untouched; grip and hold stay the authored ones. Covers a gripping hand and a ready hand.
TEST(HumanArmPosesHandFollowTest, APalmOffsetMovesThatPalmByTheChestVectorAndLeavesTheOtherHand) {
    Vec3<double> const o{12.0, -9.0, 15.0};
    for (SuitType const suit : k_suits) {
        for (InventorySlot const current : {layoutRig(suit).small, InventorySlot::k_melee}) {
            Rig const r = settledOn(suit, current);
            WeaponAim const aim = aimOf(r.state);
            BoneFrame const c = chestOf(r.state, aim);
            HumanArmPoses const base = humanArmPoses(r.state, aim, at(k_t0), {}, r.presentation);
            for (std::size_t i = 0; i < 2; ++i) {
                SCOPED_TRACE(std::string(suit::name(suit)) + (i == 0 ? " left" : " right") +
                             " slot " + std::to_string(idx(current)));
                BodyMotion m;
                m.hand_follow = HandOffsets{};
                (i == 0 ? m.hand_follow->left : m.hand_follow->right).palm = o;
                HumanArmPoses const moved =
                    humanArmPoses(r.state, aim, at(k_t0), m, r.presentation);
                HumanArmPose const& a = i == 0 ? base.left : base.right;
                HumanArmPose const& b = i == 0 ? moved.left : moved.right;
                HumanArmPose const& other_a = i == 0 ? base.right : base.left;
                HumanArmPose const& other_b = i == 0 ? moved.right : moved.left;
                expectVecNear(mmOf(palmCenter(suit, a)) + toWorld(c, o), mmOf(palmCenter(suit, b)),
                              1e-3, "palm");
                expectVecNear(a.hand_forward, b.hand_forward, 1e-6, "forward");
                expectVecNear(a.hand_up, b.hand_up, 1e-6, "up");
                EXPECT_EQ(a.hold, b.hold);
                EXPECT_EQ(a.grip, b.grip);
                expectSameArm(other_a, other_b, "other hand");
            }
        }
    }
}

TEST(HumanArmPosesHandFollowTest, ATurnOffsetTurnsTheHandAxesByThatRotationInTheChestFrame) {
    Vec3<double> const turn{0.15, -0.25, 0.1};
    for (SuitType const suit : k_suits) {
        Rig const r = settledOn(suit, layoutRig(suit).small);
        WeaponAim const aim = aimOf(r.state);
        BoneFrame const c = chestOf(r.state, aim);
        HumanArmPoses const base = humanArmPoses(r.state, aim, at(k_t0), {}, r.presentation);
        for (std::size_t i = 0; i < 2; ++i) {
            SCOPED_TRACE(std::string(suit::name(suit)) + (i == 0 ? " left" : " right"));
            BodyMotion m;
            m.hand_follow = HandOffsets{};
            (i == 0 ? m.hand_follow->left : m.hand_follow->right).turn = turn;
            HumanArmPoses const moved = humanArmPoses(r.state, aim, at(k_t0), m, r.presentation);
            HumanArmPose const& a = i == 0 ? base.left : base.right;
            HumanArmPose const& b = i == 0 ? moved.left : moved.right;
            Vec3<double> const axis = toWorld(c, turn);
            expectVecNear(rotated(a.hand_forward, axis), b.hand_forward, 1e-6, "forward");
            expectVecNear(rotated(a.hand_up, axis), b.hand_up, 1e-6, "up");
            expectVecNear(mmOf(palmCenter(suit, a)), mmOf(palmCenter(suit, b)), 1e-3, "palm");
            expectSameArm(i == 0 ? base.right : base.left, i == 0 ? moved.right : moved.left,
                          "other hand");
        }
    }
}

PlayerState lanceOut(PlayerState s) {
    s.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_speed_lance;
    s.live.melee.deployed = true;
    return s;
}

PlayerState bucklerRaised(PlayerState s) {
    s.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_buckler;
    s.live.melee.deployed = true;
    return s;
}

PlayerState swinging(PlayerState s) {
    s.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_sword;
    s.live.melee.swing_yaw = yawToQuantum(std::numbers::pi / 2.0);
    s.live.melee.swing_pitch = pitchToQuantum(0.1);
    s.live.melee.cooldown_remaining =
        meleeCooldown(WeaponType::k_sword) - (meleeOf(WeaponType::k_sword).swing / 2);
    return s;
}

TEST(HumanArmPosesHandFollowTest, TheLanceTheBucklerAndTheMeleeSwingIgnoreTheOffsets) {
    BodyMotion m;
    m.hand_follow =
        HandOffsets{{{20.0, -10.0, 5.0}, {0.0, 0.3, 0.0}}, {{-15.0, 30.0, 0.0}, {0.2, 0.0, -0.1}}};
    for (SuitType const suit : k_suits) {
        Rig const r = settledOn(suit, layoutRig(suit).small);
        for (auto const& [name, s] :
             {std::pair{"lance", lanceOut(r.state)}, std::pair{"buckler", bucklerRaised(r.state)},
              std::pair{"melee", swinging(r.state)}}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + name);
            WeaponAim const aim = aimOf(s);
            HumanArmPoses const a = humanArmPoses(s, aim, at(k_t0), {}, r.presentation);
            HumanArmPoses const b = humanArmPoses(s, aim, at(k_t0), m, r.presentation);
            if (std::string(name) == "melee") ASSERT_EQ(a.left.hold, HandHold::k_melee);
            expectSameArm(a.left, b.left, "left");
            expectSameArm(a.right, b.right, "right");
        }
    }
}

// --- resolveHandFollow: snap, idle ---

TEST(ResolveHandFollowTest, TheFirstCallSnapsToTheAuthoredHands) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Sequence const q = twoSwitches(suit, layoutRig(suit).small, layoutRig(suit).side,
                                       layoutRig(suit).small, 50 * k_ms);
        // Even in the middle of an interrupted switch.
        std::int64_t const t = k_t0 + 55 * k_ms;
        Rig const& r = q.at(t);
        HandFollowHold hold;
        EXPECT_FALSE(resolve(hold, r, t).has_value());
        ASSERT_TRUE(hold.contains(k_id));
        HandFollowHoldEntry const& e = hold.at(k_id);
        EXPECT_EQ(e.offsets, HandOffsets{});
        expectSameChestHands(authored(r, t, aimOf(r.state)), e.authored, 0.0);
        EXPECT_EQ(e.switched_at, r.state.live.slots.switched_at);
        EXPECT_EQ(e.last_ns, t);
        EXPECT_TRUE(e.valid);
        EXPECT_TRUE(e.seen);
    }
}

HandOffsets const k_some_offsets{{{30.0, -40.0, 0.0}, {0.0, 0.5, 0.0}},
                                 {{0.0, 25.0, -60.0}, {0.3, 0.0, 0.4}}};

// An entry of a settled agent at `last_ns` carrying `offsets`, as a resolve would have left it.
HandFollowHoldEntry entryOf(Rig const& r, std::int64_t last_ns, HandOffsets const& offsets) {
    HandFollowHoldEntry e;
    e.offsets = offsets;
    e.authored = authored(r, last_ns, aimOf(r.state));
    e.switched_at = r.state.live.slots.switched_at;
    e.last_ns = last_ns;
    e.valid = true;
    e.seen = true;
    return e;
}

void expectSnapped(HandFollowHold const& hold, Rig const& r, std::int64_t t) {
    HandFollowHoldEntry const& e = hold.at(k_id);
    EXPECT_EQ(e.offsets, HandOffsets{});
    expectSameChestHands(authored(r, t, aimOf(r.state)), e.authored, 0.0);
    EXPECT_EQ(e.switched_at, r.state.live.slots.switched_at);
    EXPECT_EQ(e.last_ns, t);
    EXPECT_TRUE(e.valid);
}

TEST(ResolveHandFollowTest, AnInvalidEntryTimeGoingBackAndAGapAboveTheSnapTimeSnap) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const r = settledOn(suit, layoutRig(suit).small);
        std::int64_t const t = k_t0;

        HandFollowHold invalid;
        invalid[k_id] = entryOf(r, t - k_frame_60, k_some_offsets);
        invalid[k_id].valid = false;
        EXPECT_FALSE(resolve(invalid, r, t).has_value()) << "invalid entry";
        expectSnapped(invalid, r, t);

        HandFollowHold back;
        back[k_id] = entryOf(r, t + 1, k_some_offsets);
        EXPECT_FALSE(resolve(back, r, t).has_value()) << "time going back";
        expectSnapped(back, r, t);

        HandFollowHold gap;
        gap[k_id] = entryOf(r, t - k_hand_follow_snap_ns - 1, k_some_offsets);
        EXPECT_FALSE(resolve(gap, r, t).has_value()) << "gap above the snap time";
        expectSnapped(gap, r, t);
    }
}

TEST(ResolveHandFollowTest, IdleWithAndWithoutAnOldStampIsNulloptAndUpdatesTheAuthoredHands) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const fresh = settledOn(suit, layoutRig(suit).small);
        Rig old = settledOn(suit, layoutRig(suit).side);
        select(old, layoutRig(suit).small, k_t0 - 2 * k_hand_follow_window_ns);
        for (Rig const* r : std::array<Rig const*, 2>{&fresh, &old}) {
            HandFollowHold hold;
            (void)resolve(hold, *r, k_t0, aimOf(r->state, std::numbers::pi / 2.0, 0.0));
            // A different aim pitch moves the held gun and the hands with it.
            WeaponAim const pitched = aimOf(r->state, std::numbers::pi / 2.0, 0.3);
            std::int64_t const t = k_t0 + k_frame_60;
            EXPECT_FALSE(resolve(hold, *r, t, pitched).has_value());
            HandFollowHoldEntry const& e = hold.at(k_id);
            EXPECT_EQ(e.offsets, HandOffsets{});
            expectSameChestHands(authoredChestHands(r->state, pitched, at(t), {}, r->presentation),
                                 e.authored, 0.0);
            EXPECT_EQ(e.last_ns, t);
            EXPECT_TRUE(e.valid);
            EXPECT_TRUE(e.seen);
        }
    }
}

// --- resolveHandFollow: plain switches ---

void expectPlainSwitchesNeverOffset(std::int64_t frame_ns) {
    for (SuitType const suit : k_suits) {
        std::vector<InventorySlot> const slots = slotsOf(layoutRig(suit));
        for (InventorySlot const from : slots) {
            for (InventorySlot const to : slots) {
                if (from == to) continue;
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::to_string(idx(from)) +
                             " -> " + std::to_string(idx(to)));
                Rig settled = settledOn(suit, from);
                Rig switched = settled;
                select(switched, to, k_t0);
                HandFollowHold hold;
                for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + 400 * k_ms; t += frame_ns) {
                    Rig const& r = t < k_t0 ? settled : switched;
                    EXPECT_FALSE(resolve(hold, r, t).has_value()) << "at " << t - k_t0 << " ns";
                }
            }
        }
    }
}

TEST(ResolveHandFollowTest, APlainSwitchOfEachSuitNeverOffsetsTheHandsAt60Hz) {
    expectPlainSwitchesNeverOffset(k_frame_60);
}

TEST(ResolveHandFollowTest, APlainSwitchOfEachSuitNeverOffsetsTheHandsAt240Hz) {
    expectPlainSwitchesNeverOffset(k_frame_240);
}

// --- resolveHandFollow: interrupted switches ---

struct RunStats {
    int frames_beyond_bound = 0;       // authored palm moved further than the drawn bound
    int frames_beyond_turn_bound = 0;  // authored hand turned further than the drawn bound
    int frames_with_offset = 0;
    int jump_frames_without_stamp = 0;  // a right-palm jump inside a path, no new stamp
};

// Resolves `q` at `frame_ns` from 100 ms before the first stamp to `end_ns` and checks on every
// frame the documented bound of the drawn palm and the floor rule wherever nothing jumps.
RunStats runSequence(Sequence const& q, std::int64_t frame_ns, std::int64_t end_ns,
                     std::int64_t start_ns = k_t0 - 100 * k_ms, HandFollowHold* held = nullptr) {
    RunStats stats;
    HandFollowHold local;
    HandFollowHold& hold = held != nullptr ? *held : local;
    std::int64_t t = start_ns;
    (void)resolve(hold, q.at(t), t);
    for (t += frame_ns; t <= end_ns; t += frame_ns) {
        Rig const& r = q.at(t);
        WeaponAim const aim = aimOf(r.state);
        HandFollowHoldEntry const before = hold.at(k_id);
        bool const new_stamp = r.state.live.slots.switched_at.has_value() &&
                               r.state.live.slots.switched_at != before.switched_at;
        std::int64_t const from =
            new_stamp ? toNanos(*r.state.live.slots.switched_at) : t - (t - before.last_ns);
        double const dt = static_cast<double>(t - before.last_ns) * 1e-6;
        std::optional<HandOffsets> const out = resolve(hold, r, t);
        HandFollowHoldEntry const& after = hold.at(k_id);
        EXPECT_EQ(out.has_value(), !(after.offsets == HandOffsets{}));
        if (out.has_value()) {
            EXPECT_EQ(*out, after.offsets);
            ++stats.frames_with_offset;
        }
        for (std::size_t i = 0; i < 2; ++i) {
            SCOPED_TRACE(std::string(i == 0 ? "left" : "right") + " at " +
                         std::to_string(t - k_t0) + " ns");
            SubSteps const s = subSteps(r, aim, from, t, i);
            HandOffset const& o0 = handOf(before.offsets, i);
            HandOffset const& o1 = handOf(after.offsets, i);
            Vec3<double> const drawn_before = before.authored[i].palm + o0.palm;
            Vec3<double> const drawn_after = after.authored[i].palm + o1.palm;
            double const bound = s.capped_mm + k_hand_follow_floor_mm_per_ms * dt;
            EXPECT_LE(magnitude(drawn_after - drawn_before), bound + 1e-6);
            if (magnitude(after.authored[i].palm - before.authored[i].palm) > bound + 1.0) {
                ++stats.frames_beyond_bound;
            }
            // The turn mirrors the palm: the drawn axes turn by at most the capped sub-step turns
            // plus the floor.
            double const turn_bound = s.capped_rad + k_hand_follow_floor_rad_per_ms * dt;
            EXPECT_LE(
                turnAngle(drawnHand(before.authored[i], o0), drawnHand(after.authored[i], o1)),
                turn_bound + 1e-6);
            if (turnAngle(before.authored[i], after.authored[i]) > turn_bound + 0.01) {
                ++stats.frames_beyond_turn_bound;
            }
            if (i == 1 && s.palm_jump && !new_stamp) ++stats.jump_frames_without_stamp;
            if (!new_stamp && !s.palm_jump) {
                // Nothing absorbed: the floor rule alone, direction kept.
                double const want =
                    std::max(0.0, magnitude(o0.palm) - k_hand_follow_floor_mm_per_ms * dt);
                EXPECT_NEAR(magnitude(o1.palm), want, 1e-6);
                if (want > 0.0) {
                    expectVecNear(o0.palm / magnitude(o0.palm), o1.palm / magnitude(o1.palm), 1e-9,
                                  "palm direction");
                }
            }
            if (!new_stamp && !s.turn_jump) {
                double const want =
                    std::max(0.0, magnitude(o0.turn) - k_hand_follow_floor_rad_per_ms * dt);
                EXPECT_NEAR(magnitude(o1.turn), want, 1e-9);
                if (want > 0.0) {
                    expectVecNear(o0.turn / magnitude(o0.turn), o1.turn / magnitude(o1.turn), 1e-9,
                                  "turn axis");
                }
            }
        }
    }
    return stats;
}

TEST(ResolveHandFollowTest, InterruptedSwitchesOfTheMediumKeepTheDrawnPalmWithinTheBound) {
    SuitType const suit = SuitType::k_medium;
    std::vector<InventorySlot> const slots = slotsOf(layoutRig(suit));
    ASSERT_EQ(slots.size(), 3U) << "test setup: side arm, small and medium gun";
    int beyond = 0;
    int beyond_turn = 0;
    for (InventorySlot const start : slots) {
        for (InventorySlot const first : slots) {
            if (first == start) continue;
            for (InventorySlot const second : slots) {
                if (second == first) continue;
                for (std::int64_t const gap : {20, 50, 80, 110, 140}) {
                    SCOPED_TRACE(std::to_string(idx(start)) + " -> " + std::to_string(idx(first)) +
                                 " -> " + std::to_string(idx(second)) + " after " +
                                 std::to_string(gap) + " ms");
                    Sequence const q = twoSwitches(suit, start, first, second, gap * k_ms);
                    std::int64_t const end = k_t0 + gap * k_ms + k_hand_follow_window_ns;
                    HandFollowHold hold;
                    RunStats const st = runSequence(q, k_frame_60, end, k_t0 - 100 * k_ms, &hold);
                    beyond += st.frames_beyond_bound;
                    beyond_turn += st.frames_beyond_turn_bound;
                    // At the end both hands of the advanced hold are on their authored targets.
                    ASSERT_TRUE(hold.contains(k_id));
                    EXPECT_EQ(hold.at(k_id).offsets, HandOffsets{});
                    EXPECT_FALSE(heldHandFollow(hold, k_id).has_value());
                }
            }
        }
    }
    // The follower is not idle on these sequences: somewhere the authored palm jumps further
    // than the drawn one may move.
    EXPECT_GT(beyond, 0);
    EXPECT_GT(beyond_turn, 0);
}

TEST(ResolveHandFollowTest, ResolvedThroughTheEndOfAnInterruptedSwitchTheHandsReturnOnTarget) {
    Rig const base = layoutRig(SuitType::k_medium);
    ASSERT_TRUE(base.medium.has_value());
    Sequence const q =
        twoSwitches(SuitType::k_medium, base.small, *base.medium, base.side, 50 * k_ms);
    HandFollowHold hold;
    std::optional<HandOffsets> last;
    bool offset_seen = false;
    for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + 50 * k_ms + k_hand_follow_window_ns;
         t += k_frame_60) {
        last = resolve(hold, q.at(t), t);
        offset_seen = offset_seen || last.has_value();
    }
    EXPECT_TRUE(offset_seen);
    EXPECT_FALSE(last.has_value());
    EXPECT_FALSE(heldHandFollow(hold, k_id).has_value());
}

// small -> medium -> small, the second stamp 65 ms after the first (the medium gun at its right
// hand-over, `k_tube_in_end` of the 150 ms switch): the right hand's target
// leaves the returning gun inside the path, a jump with no new stamp, which the offset takes. A
// frame lands exactly on the second stamp, so the jump falls into a later frame.
TEST(ResolveHandFollowTest, AJumpInsideAPathIsTakenByTheOffsetWithinTheBound) {
    Rig const base = layoutRig(SuitType::k_medium);
    ASSERT_TRUE(base.medium.has_value());
    Sequence const q =
        twoSwitches(SuitType::k_medium, base.small, *base.medium, base.small, 65 * k_ms);
    std::int64_t const s2 = k_t0 + 65 * k_ms;
    RunStats const s =
        runSequence(q, k_frame_60, s2 + k_hand_follow_window_ns, s2 - 9 * k_frame_60);
    EXPECT_GT(s.jump_frames_without_stamp, 0);
    EXPECT_GT(s.frames_with_offset, 0);
}

// Across the second stamp the drawn palm continues from the palm drawn at the previous resolve,
// although the authored palm moved further.
TEST(ResolveHandFollowTest, AtASecondStampTheDrawnPalmContinuesFromThePreviousResolve) {
    SuitType const suit = SuitType::k_medium;
    Rig const base = layoutRig(suit);
    int stamps_beyond = 0;
    int stamps_turned_beyond = 0;
    for (InventorySlot const first : slotsOf(base)) {
        for (InventorySlot const second : slotsOf(base)) {
            if (first == base.small || second == first) continue;
            for (std::int64_t const gap : {20, 50, 80, 110, 140}) {
                Sequence const q = twoSwitches(suit, base.small, first, second, gap * k_ms);
                std::int64_t const s2 = k_t0 + gap * k_ms;
                HandFollowHold hold;
                std::int64_t t = k_t0 - 100 * k_ms;
                for (; t < s2; t += k_frame_60) (void)resolve(hold, q.at(t), t);
                // `t` is the first frame at or after the second stamp.
                HandFollowHoldEntry const before = hold.at(k_id);
                Rig const& r = q.at(t);
                ASSERT_NE(before.switched_at, r.state.live.slots.switched_at);
                (void)resolve(hold, r, t);
                HandFollowHoldEntry const& after = hold.at(k_id);
                double const dt = static_cast<double>(t - before.last_ns) * 1e-6;
                for (std::size_t i = 0; i < 2; ++i) {
                    SCOPED_TRACE(std::to_string(idx(first)) + " -> " + std::to_string(idx(second)) +
                                 " after " + std::to_string(gap) + " ms, hand " +
                                 std::to_string(i));
                    double const bound = subSteps(r, aimOf(r.state), s2, t, i).capped_mm +
                                         k_hand_follow_floor_mm_per_ms * dt;
                    Vec3<double> const drawn_before =
                        before.authored[i].palm + handOf(before.offsets, i).palm;
                    Vec3<double> const drawn_after =
                        after.authored[i].palm + handOf(after.offsets, i).palm;
                    EXPECT_LE(magnitude(drawn_after - drawn_before), bound + 1e-6);
                    if (magnitude(after.authored[i].palm - before.authored[i].palm) > bound + 1.0) {
                        ++stamps_beyond;
                    }
                    // The drawn axes continue from the previous resolve's likewise.
                    double const turn_bound = subSteps(r, aimOf(r.state), s2, t, i).capped_rad +
                                              k_hand_follow_floor_rad_per_ms * dt;
                    EXPECT_LE(turnAngle(drawnHand(before.authored[i], handOf(before.offsets, i)),
                                        drawnHand(after.authored[i], handOf(after.offsets, i))),
                              turn_bound + 1e-6);
                    if (turnAngle(before.authored[i], after.authored[i]) > turn_bound + 0.01) {
                        ++stamps_turned_beyond;
                    }
                }
            }
        }
    }
    EXPECT_GT(stamps_beyond, 0);
    EXPECT_GT(stamps_turned_beyond, 0);
}

// Acceptance: a view turn and a body lean or yaw between frames inside the window of a stamp (the
// sub-step path runs) leave zero offsets zero.
TEST(ResolveHandFollowTest, TurningTheViewOrMovingTheBodyInsideTheWindowKeepsZeroOffsetsZero) {
    for (SuitType const suit : k_suits) {
        Rig const base = layoutRig(suit);
        for (InventorySlot const to : {base.side, base.small}) {
            InventorySlot const from = to == base.side ? base.small : base.side;
            SCOPED_TRACE(std::string(suit::name(suit)) + " to " + std::to_string(idx(to)));
            Rig const settled = settledOn(suit, from);
            Rig switched = settled;
            select(switched, to, k_t0);
            HandFollowHold hold;
            int frame = 0;
            for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + k_hand_follow_window_ns;
                 t += k_frame_60, ++frame) {
                Rig const& r = t < k_t0 ? settled : switched;
                double const f = static_cast<double>(frame);
                // The view sweeps in yaw and swings in pitch; the body leans, bends and rolls.
                WeaponAim const aim = aimOf(r.state, 0.05 * f, 0.3 * std::sin(0.1 * f));
                BodyMotion motion;
                motion.root_pitch = 0.004 * f;
                motion.root_roll = 0.1 * std::sin(0.05 * f);
                motion.torso_pitch = 0.002 * f;
                EXPECT_FALSE(resolve(hold, r, t, aim, motion).has_value())
                    << "at " << t - k_t0 << " ns";
            }
        }
    }
}

// --- resolveHandFollow: a stale stamp ---

// A stale stamp whose authored hands at `now` are where the last resolve drew them carries a zero
// offset across: no offset, and the entry takes the stamp and the hands of `now`.
TEST(ResolveHandFollowTest, AStaleStampOntoTheSameHandsCarriesNoOffsetAndTakesTheStamp) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const settled = settledOn(suit, layoutRig(suit).small);
        Rig stale = settledOn(suit, layoutRig(suit).side);
        select(stale, layoutRig(suit).small, k_t0 - k_hand_follow_window_ns - 1);
        HandFollowHold hold;
        (void)resolve(hold, settled, k_t0 - k_frame_60);
        ASSERT_NE(hold.at(k_id).switched_at, stale.state.live.slots.switched_at);
        EXPECT_FALSE(resolve(hold, stale, k_t0).has_value());
        HandFollowHoldEntry const& e = hold.at(k_id);
        EXPECT_EQ(e.offsets, HandOffsets{});
        EXPECT_EQ(e.switched_at, stale.state.live.slots.switched_at);
        expectSameChestHands(authored(stale, k_t0, aimOf(stale.state)), e.authored, 0.0);
        EXPECT_EQ(e.last_ns, k_t0);
        EXPECT_TRUE(e.valid);
    }
}

// With offsets, a stale stamp carries the offset across at `now` (P - A(now), no sub-steps) and
// then the floor runs.
TEST(ResolveHandFollowTest, AStaleStampCarriesTheOffsetAcrossAtNowAndThenDecaysIt) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig stale = settledOn(suit, layoutRig(suit).side);
        select(stale, layoutRig(suit).small, k_t0 - k_hand_follow_window_ns - 1);
        HandFollowHoldEntry e = entryOf(stale, k_t0 - k_ms, k_some_offsets);
        e.switched_at.reset();
        for (ChestHand& h : e.authored) h.palm = h.palm + Vec3<double>{200.0, -150.0, 100.0};
        std::array<ChestHand, 2> const now_hands = authored(stale, k_t0, aimOf(stale.state));
        HandFollowHold hold;
        hold[k_id] = e;
        std::optional<HandOffsets> const out = resolve(hold, stale, k_t0);
        ASSERT_TRUE(out.has_value());
        double const dt = static_cast<double>(k_ms) * 1e-6;
        for (std::size_t i = 0; i < 2; ++i) {
            ASSERT_LT(turnAngle(now_hands[i], e.authored[i]), 1e-9) << "test setup: no turn";
            HandOffset const& a = handOf(k_some_offsets, i);
            HandOffset const& b = handOf(*out, i);
            Vec3<double> const carried = a.palm + (e.authored[i].palm - now_hands[i].palm);
            double const palm = magnitude(carried) - k_hand_follow_floor_mm_per_ms * dt;
            double const turn = magnitude(a.turn) - k_hand_follow_floor_rad_per_ms * dt;
            ASSERT_GT(palm, 0.0) << "test setup";
            ASSERT_GT(turn, 0.0) << "test setup";
            expectVecNear(carried * (palm / magnitude(carried)), b.palm, 1e-6, "palm");
            expectVecNear(a.turn * (turn / magnitude(a.turn)), b.turn, 1e-6, "turn");
        }
        expectSameChestHands(now_hands, hold.at(k_id).authored, 0.0);
        EXPECT_EQ(hold.at(k_id).switched_at, stale.state.live.slots.switched_at);
    }
}

// Acceptance: a switch the server refuses, reconciled back to an old stamp mid-reach, does not
// pop the drawn hands: across the stale stamp each drawn palm moves by at most the floor's run.
TEST(ResolveHandFollowTest, AReconciledOldStampKeepsTheDrawnHandsWhereTheyWere) {
    std::int64_t const k_frame = k_frame_60;
    double const dt = static_cast<double>(k_frame) * 1e-6;
    int moved = 0;
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const base = layoutRig(suit);
        Rig predicted = settledOn(suit, base.small);
        select(predicted, base.side, k_t0 - 80 * k_ms);
        Rig reconciled = settledOn(suit, base.side);
        select(reconciled, base.small, k_t0 - k_hand_follow_window_ns - 50 * k_ms);
        HandFollowHold hold;
        (void)resolve(hold, predicted, k_t0 - 80 * k_ms);
        for (std::int64_t t = k_t0 - 80 * k_ms + k_frame; t < k_t0; t += k_frame) {
            (void)resolve(hold, predicted, t);
        }
        HandFollowHoldEntry const before = hold.at(k_id);
        (void)resolve(hold, reconciled, before.last_ns + k_frame);
        HandFollowHoldEntry const& after = hold.at(k_id);
        for (std::size_t i = 0; i < 2; ++i) {
            Vec3<double> const drawn_before =
                before.authored[i].palm + handOf(before.offsets, i).palm;
            Vec3<double> const drawn_after = after.authored[i].palm + handOf(after.offsets, i).palm;
            EXPECT_LE(magnitude(drawn_after - drawn_before),
                      (k_hand_follow_floor_mm_per_ms * dt) + 1e-6)
                << "hand " << i;
            EXPECT_LE(turnAngle(drawnHand(before.authored[i], handOf(before.offsets, i)),
                                drawnHand(after.authored[i], handOf(after.offsets, i))),
                      (k_hand_follow_floor_rad_per_ms * dt) + 1e-6)
                << "hand " << i;
            if (magnitude(after.authored[i].palm - before.authored[i].palm) >
                k_hand_follow_floor_mm_per_ms * dt + 1.0) {
                ++moved;
            }
        }
    }
    EXPECT_GT(moved, 0) << "test setup: the authored hands jump across the reconcile";
}

// --- resolveHandFollow: the snap edge ---

TEST(ResolveHandFollowTest, AGapOfExactlyTheSnapTimeContinuesAndOneNanosecondMoreSnaps) {
    double const snap_ms = static_cast<double>(k_hand_follow_snap_ns) * 1e-6;
    double const reach = k_hand_follow_floor_mm_per_ms * snap_ms;
    Vec3<double> const dir{0.6, -0.8, 0.0};
    HandOffsets big{};
    big.right.palm = dir * (reach + 50.0);
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const r = settledOn(suit, layoutRig(suit).small);

        HandFollowHold at_edge;
        at_edge[k_id] = entryOf(r, k_t0 - k_hand_follow_snap_ns, big);
        std::optional<HandOffsets> const out = resolve(at_edge, r, k_t0);
        ASSERT_TRUE(out.has_value()) << "a gap of exactly the snap time continues";
        expectVecNear(dir * 50.0, out->right.palm, 1e-6, "decayed by floor x snap time");
        EXPECT_EQ(out->left, HandOffset{});

        HandFollowHold past;
        past[k_id] = entryOf(r, k_t0 - k_hand_follow_snap_ns - 1, big);
        EXPECT_FALSE(resolve(past, r, k_t0).has_value()) << "one ns more snaps";
        expectSnapped(past, r, k_t0);
    }
}

// --- resolveHandFollow: decay ---

TEST(ResolveHandFollowTest, WithTheHandsAtRestTheOffsetsRunOutAtTheFloorRateKeepingDirection) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Rig const r = settledOn(suit, layoutRig(suit).small);
        HandFollowHold hold;
        hold[k_id] = entryOf(r, k_t0, k_some_offsets);
        std::int64_t t = k_t0;
        int frames = 0;
        for (; frames < 200; ++frames) {
            HandOffsets const before = hold.at(k_id).offsets;
            t += k_ms;
            std::optional<HandOffsets> const out = resolve(hold, r, t);
            HandOffsets const now = hold.at(k_id).offsets;
            for (std::size_t i = 0; i < 2; ++i) {
                HandOffset const& a = handOf(before, i);
                HandOffset const& b = handOf(now, i);
                double const palm =
                    std::max(0.0, magnitude(a.palm) - k_hand_follow_floor_mm_per_ms);
                double const turn =
                    std::max(0.0, magnitude(a.turn) - k_hand_follow_floor_rad_per_ms);
                EXPECT_NEAR(magnitude(b.palm), palm, 1e-9);
                EXPECT_NEAR(magnitude(b.turn), turn, 1e-12);
                if (palm > 0.0) {
                    expectVecNear(a.palm / magnitude(a.palm), b.palm / magnitude(b.palm), 1e-12);
                }
                if (turn > 0.0) {
                    expectVecNear(a.turn / magnitude(a.turn), b.turn / magnitude(b.turn), 1e-12);
                }
            }
            if (!out.has_value()) break;
        }
        EXPECT_EQ(hold.at(k_id).offsets, HandOffsets{});
        // Gone after at most the largest |offset| / floor ms.
        double const most =
            std::max({magnitude(k_some_offsets.left.palm) / k_hand_follow_floor_mm_per_ms,
                      magnitude(k_some_offsets.right.palm) / k_hand_follow_floor_mm_per_ms,
                      magnitude(k_some_offsets.left.turn) / k_hand_follow_floor_rad_per_ms,
                      magnitude(k_some_offsets.right.turn) / k_hand_follow_floor_rad_per_ms});
        EXPECT_LE(frames + 1, static_cast<int>(std::ceil(most)));
    }
}

// --- resolveHandFollow: idempotence, independence ---

TEST(ResolveHandFollowTest, ASecondCallAtTheSamePoseTimeChangesNothing) {
    Rig const base = layoutRig(SuitType::k_medium);
    ASSERT_TRUE(base.medium.has_value());
    Sequence const q =
        twoSwitches(SuitType::k_medium, base.small, *base.medium, base.side, 50 * k_ms);
    HandFollowHold hold;
    int with_offset = 0;
    for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + 300 * k_ms; t += k_frame_60) {
        std::optional<HandOffsets> const a = resolve(hold, q.at(t), t);
        HandFollowHoldEntry const e = hold.at(k_id);
        std::optional<HandOffsets> const b = resolve(hold, q.at(t), t);
        EXPECT_EQ(a, b) << t - k_t0;
        expectSameEntry(e, hold.at(k_id));
        with_offset += a.has_value() ? 1 : 0;
    }
    EXPECT_GT(with_offset, 0) << "test setup: offsets on some frame";
}

TEST(ResolveHandFollowTest, EntriesOfDifferentAgentsAreIndependent) {
    Rig const base = layoutRig(SuitType::k_medium);
    ASSERT_TRUE(base.medium.has_value());
    Sequence const q =
        twoSwitches(SuitType::k_medium, base.small, *base.medium, base.side, 50 * k_ms);
    Sequence other =
        twoSwitches(SuitType::k_medium, base.side, base.small, *base.medium, 80 * k_ms);
    for (auto& [from, rig] : other.stages) rig.state.spawn.agent_id = 8;

    HandFollowHold alone;
    HandFollowHold shared;
    for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + 300 * k_ms; t += k_frame_60) {
        std::optional<HandOffsets> const a = resolve(alone, q.at(t), t);
        (void)resolve(shared, other.at(t), t);
        std::optional<HandOffsets> const b = resolve(shared, q.at(t), t);
        EXPECT_EQ(a, b) << t - k_t0;
        expectSameEntry(alone.at(k_id), shared.at(k_id));
    }
}

// --- resolveHandFollow: not followed ---

TEST(ResolveHandFollowTest, LanceBucklerAndMeleeAreNotFollowedAndTheNextFollowedResolveSnaps) {
    for (SuitType const suit : k_suits) {
        Rig const r = settledOn(suit, layoutRig(suit).small);
        for (auto const& [name, s] :
             {std::pair{"lance", lanceOut(r.state)}, std::pair{"buckler", bucklerRaised(r.state)},
              std::pair{"melee", swinging(r.state)}}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + name);
            Rig off = r;
            off.state = s;
            HandFollowHold hold;
            hold[k_id] = entryOf(r, k_t0, k_some_offsets);
            hold[k_id].seen = false;
            std::int64_t const t = k_t0 + k_frame_60;
            EXPECT_FALSE(resolve(hold, off, t).has_value());
            EXPECT_FALSE(hold.at(k_id).valid);
            EXPECT_TRUE(hold.at(k_id).seen);
            EXPECT_EQ(hold.at(k_id).last_ns, t);
            EXPECT_FALSE(heldHandFollow(hold, k_id).has_value());
            // Followed again: a snap, whatever the entry held.
            hold[k_id].offsets = k_some_offsets;
            std::int64_t const t2 = t + k_frame_60;
            EXPECT_FALSE(resolve(hold, r, t2).has_value());
            expectSnapped(hold, r, t2);
        }
    }
}

// --- heldHandFollow, pruneHandFollowHold ---

TEST(HeldHandFollowTest, NoEntryZeroOffsetsNonZeroOffsetsAndInvalid) {
    Rig const r = settledOn(SuitType::k_medium, layoutRig(SuitType::k_medium).small);
    HandFollowHold hold;
    EXPECT_FALSE(heldHandFollow(hold, k_id).has_value()) << "no entry";
    (void)resolve(hold, r, k_t0);
    EXPECT_FALSE(heldHandFollow(hold, k_id).has_value()) << "zero offsets";
    hold[k_id].offsets = k_some_offsets;
    std::optional<HandOffsets> const held = heldHandFollow(hold, k_id);
    ASSERT_TRUE(held.has_value()) << "non-zero offsets";
    EXPECT_EQ(*held, k_some_offsets);
    EXPECT_FALSE(heldHandFollow(hold, k_id + 1).has_value()) << "another agent";
    hold[k_id].valid = false;
    EXPECT_FALSE(heldHandFollow(hold, k_id).has_value()) << "invalid";
}

TEST(HeldHandFollowTest, ReturnsWhatTheLastResolveReturned) {
    Rig const base = layoutRig(SuitType::k_medium);
    ASSERT_TRUE(base.medium.has_value());
    Sequence const q =
        twoSwitches(SuitType::k_medium, base.small, *base.medium, base.side, 50 * k_ms);
    HandFollowHold hold;
    for (std::int64_t t = k_t0 - 100 * k_ms; t <= k_t0 + 300 * k_ms; t += k_frame_60) {
        std::optional<HandOffsets> const out = resolve(hold, q.at(t), t);
        EXPECT_EQ(heldHandFollow(hold, k_id), out) << t - k_t0;
    }
}

TEST(PruneHandFollowHoldTest, DropsEntriesNotResolvedSinceThePreviousPruneAndClearsTheMark) {
    Rig const a = settledOn(SuitType::k_medium, layoutRig(SuitType::k_medium).small);
    Rig b = a;
    b.state.spawn.agent_id = k_id + 1;
    HandFollowHold hold;
    (void)resolve(hold, a, k_t0);
    (void)resolve(hold, b, k_t0);
    pruneHandFollowHold(hold);
    ASSERT_TRUE(hold.contains(k_id));
    ASSERT_TRUE(hold.contains(k_id + 1));
    EXPECT_FALSE(hold.at(k_id).seen);
    EXPECT_FALSE(hold.at(k_id + 1).seen);
    (void)resolve(hold, a, k_t0 + k_frame_60);
    pruneHandFollowHold(hold);
    EXPECT_TRUE(hold.contains(k_id));
    EXPECT_FALSE(hold.contains(k_id + 1));
    EXPECT_FALSE(hold.at(k_id).seen);
    pruneHandFollowHold(hold);
    EXPECT_TRUE(hold.empty());
}

}  // namespace
}  // namespace unbound
