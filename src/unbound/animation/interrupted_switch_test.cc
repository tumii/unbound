/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A switch that interrupts another (animation/tube_switch.hpp, weapon_motion.hpp,
// human_arm_pose.hpp): which tube guns are on a path (`tubeGunPaths`) after real switch stamps
// folded through `foldPresentation`, their boxes, tubes, lift, open fraction and hand holds.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using suit::SuitType;
using weapon::WeaponType;

constexpr SuitType k_suit = SuitType::k_medium;
constexpr TickPoint k_t0 = tickFromNanos(1'000'000'000);
constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;
constexpr NanosecondI64 k_zero = std::int64_t{0} * ns;
constexpr Length k_same = 0.01 * mm;
constexpr Length k_on_point = 1.0 * mm;

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }

// A medium suit with a side arm, a small and a medium tube gun and the railgun on the arm,
// settled (no switch) on `current`; the presentation folded from real switch stamps.
struct Rig {
    PlayerState state;
    AgentPresentation presentation;
    InventorySlot side = InventorySlot::k_melee;
    InventorySlot small = InventorySlot::k_melee;
    InventorySlot medium = InventorySlot::k_melee;
};

Rig settledRig(char which) {
    std::optional<TubeLayoutState> const l =
        tubeLayoutState(k_suit, StowSlot::k_medium, WeaponType::k_chaingun_m);
    EXPECT_TRUE(l.has_value());
    Rig r{l->state, {}};
    r.state.spawn.loadout.weapons[idx(InventorySlot::k_arm)] = WeaponType::k_railgun;
    EXPECT_TRUE(validateLoadout(Loadout{k_suit, r.state.spawn.loadout.weapons}));
    for (auto s = idx(InventorySlot::k_weapon_1); s <= idx(InventorySlot::k_weapon_4); ++s) {
        auto const slot = static_cast<InventorySlot>(s);
        if (r.state.spawn.loadout.weapons[s] == WeaponType::k_none) continue;
        std::optional<StowSlot> const t = tubeSlotOf(r.state, slot);
        if (!t.has_value() && r.side == InventorySlot::k_melee) r.side = slot;
        if (t == StowSlot::k_small && r.small == InventorySlot::k_melee) r.small = slot;
        if (t == StowSlot::k_medium && r.medium == InventorySlot::k_melee) r.medium = slot;
    }
    EXPECT_NE(r.side, InventorySlot::k_melee) << "test setup: a side arm";
    EXPECT_NE(r.small, InventorySlot::k_melee) << "test setup: a small tube gun";
    EXPECT_NE(r.medium, InventorySlot::k_melee) << "test setup: a medium tube gun";
    InventorySlot start = InventorySlot::k_melee;
    if (which == 's') start = r.small;
    if (which == 'm') start = r.medium;
    if (which == 'p') start = r.side;
    r.state.live.slots.current = idx(start);
    return r;
}

void select(Rig& r, InventorySlot to, TickPoint at) {
    PlayerState const before = r.state;
    r.state.live.slots.current = idx(to);
    r.state.live.slots.switched_at = at;
    r.presentation = foldPresentation(r.presentation, before, r.state, nullptr, at);
}

NanosecondI64 dur(Rig const& r, InventorySlot slot, SlotPathKind kind) {
    return slotPathDuration(k_suit, r.state.spawn.loadout.weapons, slot, kind);
}

double frac(NanosecondI64 t, NanosecondI64 d) {
    return static_cast<double>(toNanos(t)) / static_cast<double>(toNanos(d));
}

WeaponType gunOf(Rig const& r, InventorySlot slot) {
    return r.state.spawn.loadout.weapons[idx(slot)];
}

WeaponAim aimOf(PlayerState const& state) {
    Vec3<double> const view = aimDirFromYawPitch(std::numbers::pi / 2.0, 0.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

TubeSwitchKeys keysOf(Rig const& r, InventorySlot slot) {
    std::optional<StowSlot> const stow = tubeSlotOf(r.state, slot);
    std::optional<TubeSwitchKeys> const k =
        tubeSwitchKeys(r.state.spawn.suit_type, *stow, gunOf(r, slot));
    EXPECT_TRUE(k.has_value());
    return *k;
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got, Length tol) {
    expectNear(want.center, got.center, tol);
    expectNear(want.half_extents, got.half_extents, tol);
    for (auto [a, b] : {std::pair{want.forward, got.forward}, std::pair{want.right, got.right},
                        std::pair{want.up, got.up}}) {
        EXPECT_NEAR(a.x, b.x, 1e-9);
        EXPECT_NEAR(a.y, b.y, 1e-9);
        EXPECT_NEAR(a.z, b.z, 1e-9);
    }
}

bool empty(TubeGunPaths const& g) {
    return !g.incoming && !g.outgoing && !g.outgoing_other &&
           std::ranges::none_of(g.returning, [](auto const& x) { return x.has_value(); });
}

bool empty(TubeSwitchPoses const& g) {
    return !g.incoming && !g.outgoing && !g.outgoing_other &&
           std::ranges::none_of(g.returning, [](auto const& x) { return x.has_value(); });
}

std::size_t si(StowSlot s) { return static_cast<std::size_t>(s); }

// Every pose of `g` with its path, by slot.
std::vector<SwitchGunPose> allPoses(TubeSwitchPoses const& g) {
    std::vector<SwitchGunPose> out;
    if (g.incoming) out.push_back(*g.incoming);
    if (g.outgoing) out.push_back(*g.outgoing);
    if (g.outgoing_other) out.push_back(*g.outgoing_other);
    for (auto const& x : g.returning) {
        if (x) out.push_back(*x);
    }
    return out;
}

std::vector<TubeGunPath> allPaths(TubeGunPaths const& g) {
    std::vector<TubeGunPath> out;
    if (g.incoming) out.push_back(*g.incoming);
    if (g.outgoing) out.push_back(*g.outgoing);
    if (g.outgoing_other) out.push_back(*g.outgoing_other);
    for (auto const& x : g.returning) {
        if (x) out.push_back(*x);
    }
    return out;
}

// Scenarios built from real stamps. `e1` the first switch's elapsed time at the second stamp.
// Switch back: small -> medium at k_t0, -> small at k_t0 + e1.
Rig switchBack(NanosecondI64 e1) {
    Rig r = settledRig('s');
    select(r, r.medium, k_t0);
    select(r, r.small, k_t0 + e1);
    return r;
}

// Third slot: small -> medium at k_t0, -> side arm at k_t0 + e1.
Rig thirdSlot(NanosecondI64 e1) {
    Rig r = settledRig('s');
    select(r, r.medium, k_t0);
    select(r, r.side, k_t0 + e1);
    return r;
}

NanosecondI64 switchD() {
    Rig const r = settledRig('s');
    return dur(r, r.small, SlotPathKind::k_draw);
}

NanosecondI64 share(double x) {
    return static_cast<std::int64_t>(x * static_cast<double>(toNanos(switchD()))) * ns;
}

// --- tubeGunPaths ---

TEST(TubeGunPathsTest, WithoutASwitchNoGunIsOnAPath) {
    Rig const r = settledRig('s');
    EXPECT_TRUE(empty(tubeGunPaths(r.state, k_t0, r.presentation)));
    EXPECT_TRUE(empty(tubeSwitchPoses(r.state, aimOf(r.state), k_t0, {}, r.presentation)));
    EXPECT_EQ(tubeLiftWeight(r.state, k_t0, r.presentation), 0.0);
}

TEST(TubeGunPathsTest, AFreshSwitchBetweenTubeGunsRunsBothOnTheProgressClocks) {
    Rig r = settledRig('s');
    select(r, r.medium, k_t0);
    NanosecondI64 const d_in = dur(r, r.medium, SlotPathKind::k_draw);
    NanosecondI64 const d_out = dur(r, r.small, SlotPathKind::k_stow);
    for (NanosecondI64 const e : {k_zero, std::min(d_in, d_out) - k_tick}) {
        TickPoint const now = k_t0 + e;
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        ASSERT_TRUE(g.incoming.has_value());
        ASSERT_TRUE(g.outgoing.has_value());
        EXPECT_EQ(g.incoming->slot, r.medium);
        EXPECT_EQ(g.incoming->stow, StowSlot::k_medium);
        EXPECT_EQ(g.incoming->kind, SlotPathKind::k_draw);
        EXPECT_FALSE(g.incoming->reversed);
        EXPECT_FALSE(g.incoming->from_carry);
        EXPECT_DOUBLE_EQ(g.incoming->p, tubeIncomingProgress(r.state, now));
        EXPECT_EQ(g.outgoing->slot, r.small);
        EXPECT_EQ(g.outgoing->stow, StowSlot::k_small);
        EXPECT_EQ(g.outgoing->kind, SlotPathKind::k_stow);
        EXPECT_FALSE(g.outgoing->reversed);
        EXPECT_FALSE(g.outgoing->from_carry);
        EXPECT_DOUBLE_EQ(g.outgoing->p, tubeOutgoingProgress(r.state, now));
        EXPECT_FALSE(g.returning[0].has_value());
        EXPECT_FALSE(g.returning[1].has_value());
    }
    EXPECT_EQ(tubeGunPaths(r.state, k_t0, r.presentation).incoming->p, 0.0);
    EXPECT_TRUE(empty(tubeGunPaths(r.state, k_t0 + std::max(d_in, d_out), r.presentation)));
}

TEST(TubeGunPathsTest, ATubeGunToTheSideArmAndBackRunsOnlyTheTubeGun) {
    Rig r = settledRig('s');
    select(r, r.side, k_t0);
    TubeGunPaths g = tubeGunPaths(r.state, k_t0 + k_tick, r.presentation);
    EXPECT_FALSE(g.incoming.has_value());
    ASSERT_TRUE(g.outgoing.has_value());
    EXPECT_EQ(g.outgoing->slot, r.small);
    EXPECT_FALSE(g.outgoing->reversed);

    Rig b = settledRig('p');
    select(b, b.small, k_t0);
    g = tubeGunPaths(b.state, k_t0 + k_tick, b.presentation);
    EXPECT_FALSE(g.outgoing.has_value());
    ASSERT_TRUE(g.incoming.has_value());
    EXPECT_EQ(g.incoming->slot, b.small);
    EXPECT_FALSE(g.incoming->reversed);
}

TEST(TubeGunPathsTest, TheKeptGunAndTheGunRaisedOutOfTheCarryHaveNoPath) {
    Rig r = settledRig('s');
    select(r, InventorySlot::k_arm, k_t0);
    for (NanosecondI64 e : {k_zero, k_tick, share(0.5)}) {
        EXPECT_TRUE(empty(tubeGunPaths(r.state, k_t0 + e, r.presentation)));
    }
    TickPoint const t1 = k_t0 + NanosecondI64{std::int64_t{1000000000} * ns};
    select(r, r.small, t1);
    for (NanosecondI64 e : {k_zero, k_tick, share(0.5)}) {
        EXPECT_TRUE(empty(tubeGunPaths(r.state, t1 + e, r.presentation)));
    }
}

TEST(TubeGunPathsTest, TheGunPutAwayFromTheCarryIsOutgoingFromTheCarry) {
    Rig r = settledRig('s');
    select(r, InventorySlot::k_arm, k_t0);
    TickPoint const t1 = k_t0 + NanosecondI64{std::int64_t{1000000000} * ns};
    select(r, r.medium, t1);
    for (NanosecondI64 e : {k_zero, share(0.5)}) {
        TickPoint const now = t1 + e;
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        ASSERT_TRUE(g.outgoing.has_value());
        EXPECT_EQ(g.outgoing->slot, r.small);
        EXPECT_EQ(g.outgoing->kind, SlotPathKind::k_stow);
        EXPECT_FALSE(g.outgoing->reversed);
        EXPECT_TRUE(g.outgoing->from_carry);
        EXPECT_DOUBLE_EQ(g.outgoing->p, handPutAwayProgress(r.state, now));
        ASSERT_TRUE(g.incoming.has_value());
        EXPECT_EQ(g.incoming->slot, r.medium);
    }
}

TEST(TubeGunPathsTest, ASwitchBackReversesTheOutgoingAndReturnsTheOther) {
    NanosecondI64 const e1 = share(0.4);
    Rig const r = switchBack(e1);
    NanosecondI64 const delta = share(0.1);
    TubeGunPaths const g = tubeGunPaths(r.state, k_t0 + e1 + delta, r.presentation);
    EXPECT_FALSE(g.incoming.has_value());
    ASSERT_TRUE(g.outgoing.has_value());
    EXPECT_EQ(g.outgoing->slot, r.small);
    EXPECT_EQ(g.outgoing->kind, SlotPathKind::k_stow);
    EXPECT_TRUE(g.outgoing->reversed);
    EXPECT_DOUBLE_EQ(g.outgoing->p, frac(e1 - delta, dur(r, r.small, SlotPathKind::k_stow)));
    EXPECT_FALSE(g.returning[si(StowSlot::k_small)].has_value());
    ASSERT_TRUE(g.returning[si(StowSlot::k_medium)].has_value());
    TubeGunPath const& m = *g.returning[si(StowSlot::k_medium)];
    EXPECT_EQ(m.slot, r.medium);
    EXPECT_EQ(m.kind, SlotPathKind::k_draw);
    EXPECT_TRUE(m.reversed);
    EXPECT_FALSE(m.from_carry);
    EXPECT_DOUBLE_EQ(m.p, frac(e1 - delta, dur(r, r.medium, SlotPathKind::k_draw)));
}

TEST(TubeGunPathsTest, AThirdSlotKeepsTheOutgoingForwardAndReturnsTheIncoming) {
    NanosecondI64 const e1 = share(0.4);
    Rig const r = thirdSlot(e1);
    NanosecondI64 const delta = share(0.1);
    TubeGunPaths const g = tubeGunPaths(r.state, k_t0 + e1 + delta, r.presentation);
    EXPECT_FALSE(g.incoming.has_value());
    ASSERT_TRUE(g.outgoing.has_value());
    EXPECT_EQ(g.outgoing->slot, r.small);
    EXPECT_FALSE(g.outgoing->reversed);
    EXPECT_DOUBLE_EQ(g.outgoing->p, frac(e1 + delta, dur(r, r.small, SlotPathKind::k_stow)));
    ASSERT_TRUE(g.returning[si(StowSlot::k_medium)].has_value());
    EXPECT_EQ(g.returning[si(StowSlot::k_medium)]->slot, r.medium);
    EXPECT_TRUE(g.returning[si(StowSlot::k_medium)]->reversed);
    EXPECT_DOUBLE_EQ(g.returning[si(StowSlot::k_medium)]->p,
                     frac(e1 - delta, dur(r, r.medium, SlotPathKind::k_draw)));
}

// Side arm -> small at k_t0, -> medium half-way, -> side arm a tenth later.
Rig twoReturning() {
    Rig r = settledRig('p');
    select(r, r.small, k_t0);
    select(r, r.medium, k_t0 + share(0.5));
    select(r, r.side, k_t0 + share(0.6));
    return r;
}

TEST(TubeGunPathsTest, TwoDrawnGunsBothReturnToTheirStows) {
    Rig const r = twoReturning();
    NanosecondI64 const delta = share(0.05);
    TickPoint const now = k_t0 + share(0.6) + delta;
    TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
    EXPECT_FALSE(g.incoming.has_value());
    EXPECT_FALSE(g.outgoing.has_value());
    ASSERT_TRUE(g.returning[si(StowSlot::k_small)].has_value());
    ASSERT_TRUE(g.returning[si(StowSlot::k_medium)].has_value());
    TubeGunPath const& s = *g.returning[si(StowSlot::k_small)];
    TubeGunPath const& m = *g.returning[si(StowSlot::k_medium)];
    EXPECT_EQ(s.slot, r.small);
    EXPECT_EQ(m.slot, r.medium);
    EXPECT_TRUE(s.reversed);
    EXPECT_TRUE(m.reversed);
    // small: drawn for 1/2, back for 1/10 + delta; medium: drawn for 1/10, back for delta.
    EXPECT_DOUBLE_EQ(s.p, frac(share(0.5) - (share(0.6) - share(0.5)) - delta,
                               dur(r, r.small, SlotPathKind::k_draw)));
    EXPECT_DOUBLE_EQ(m.p,
                     frac(share(0.6) - share(0.5) - delta, dur(r, r.medium, SlotPathKind::k_draw)));
}

TEST(TubeGunPathsTest, AGunWhoseReversedPathHasRunOutRests) {
    NanosecondI64 const e1 = share(0.4);
    Rig const r = switchBack(e1);
    TickPoint const t1 = k_t0 + e1;
    EXPECT_FALSE(empty(tubeGunPaths(r.state, t1 + e1 - k_tick, r.presentation)));
    EXPECT_TRUE(empty(tubeGunPaths(r.state, t1 + e1, r.presentation)));
    EXPECT_TRUE(empty(tubeGunPaths(r.state, t1 + e1 + share(0.3), r.presentation)));
}

// --- tubeSwitchPoses ---

void expectRolesArePathFunctions(Rig const& r, TickPoint now) {
    WeaponAim const aim = aimOf(r.state);
    TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
    TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, now, {}, r.presentation);
    auto check = [&](std::optional<TubeGunPath> const& path,
                     std::optional<SwitchGunPose> const& pose, bool draw) {
        ASSERT_EQ(path.has_value(), pose.has_value());
        if (!path) return;
        SwitchGunPose const want =
            draw ? tubeIncomingPoseOn(r.state, aim, path->slot, keysOf(r, path->slot), path->p)
                 : tubeOutgoingPoseOn(r.state, aim, path->slot, keysOf(r, path->slot), path->p, {},
                                      path->from_carry ? std::optional<WeaponBoxPose>{handCarryPose(
                                                             r.state, aim, path->slot)}
                                                       : std::nullopt);
        EXPECT_EQ(pose->slot, path->slot);
        EXPECT_EQ(pose->holder, want.holder);
        EXPECT_DOUBLE_EQ(pose->p, path->p);
        expectSameBox(want.box, pose->box, k_same);
    };
    check(g.incoming, p.incoming, true);
    check(g.outgoing, p.outgoing, false);
    check(g.outgoing_other, p.outgoing_other, false);
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) check(g.returning[s], p.returning[s], true);
}

TEST(TubeSwitchPosesTest, EachRolesBoxIsItsPathFunctionAtItsFraction) {
    std::vector<std::pair<Rig, TickPoint>> cases;
    cases.emplace_back(switchBack(share(0.4)), k_t0 + share(0.5));
    cases.emplace_back(thirdSlot(share(0.4)), k_t0 + share(0.5));
    cases.emplace_back(twoReturning(), k_t0 + share(0.75));
    Rig carry = settledRig('s');
    select(carry, InventorySlot::k_arm, k_t0);
    select(carry, carry.medium, k_t0 + share(4.0));
    cases.emplace_back(carry, k_t0 + share(4.3));
    for (auto const& [r, now] : cases) expectRolesArePathFunctions(r, now);
}

// The box of every gun on a path at the old state's stamp `t1`, by slot.
void expectContinuousAtStamp(Rig const& before, Rig const& after, TickPoint t1) {
    WeaponAim const aim = aimOf(after.state);
    std::vector<SwitchGunPose> const old_poses =
        allPoses(tubeSwitchPoses(before.state, aim, t1, {}, before.presentation));
    std::vector<SwitchGunPose> const new_poses =
        allPoses(tubeSwitchPoses(after.state, aim, t1, {}, after.presentation));
    EXPECT_FALSE(old_poses.empty());
    for (SwitchGunPose const& o : old_poses) {
        SCOPED_TRACE(static_cast<int>(o.slot));
        auto const it = std::ranges::find_if(
            new_poses, [&](SwitchGunPose const& n) { return n.slot == o.slot; });
        ASSERT_NE(it, new_poses.end());
        expectSameBox(o.box, it->box, k_same);
    }
}

TEST(TubeSwitchPosesTest, AGunsBoxIsContinuousAcrossTheInterruptingStamp) {
    for (double const at : {0.1, 0.4, 0.8}) {
        SCOPED_TRACE(at);
        TickPoint const t1 = k_t0 + share(at);
        Rig before = settledRig('s');
        select(before, before.medium, k_t0);
        Rig back = before;
        select(back, back.small, t1);
        expectContinuousAtStamp(before, back, t1);
        Rig third = before;
        select(third, third.side, t1);
        expectContinuousAtStamp(before, third, t1);
    }
    Rig before = settledRig('p');
    select(before, before.small, k_t0);
    select(before, before.medium, k_t0 + share(0.5));
    Rig after = before;
    select(after, after.side, k_t0 + share(0.75));
    expectContinuousAtStamp(before, after, k_t0 + share(0.75));
}

TEST(TubeSwitchPosesTest, AReversedGunsBoxIsTheForwardPathsBoxAtTheSameFraction) {
    NanosecondI64 const e1 = share(0.6);
    Rig const r = switchBack(e1);
    Rig fresh = settledRig('s');
    select(fresh, fresh.medium, k_t0);
    WeaponAim const aim = aimOf(r.state);
    for (double const back : {0.05, 0.3, 0.55}) {
        SCOPED_TRACE(back);
        NanosecondI64 const delta = share(back);
        TubeSwitchPoses const rev =
            tubeSwitchPoses(r.state, aim, k_t0 + e1 + delta, {}, r.presentation);
        TubeSwitchPoses const fwd =
            tubeSwitchPoses(fresh.state, aim, k_t0 + (e1 - delta), {}, fresh.presentation);
        ASSERT_TRUE(rev.outgoing && fwd.outgoing);
        ASSERT_TRUE(rev.returning[si(StowSlot::k_medium)] && fwd.incoming);
        EXPECT_DOUBLE_EQ(rev.outgoing->p, fwd.outgoing->p);
        expectSameBox(fwd.outgoing->box, rev.outgoing->box, k_same);
        EXPECT_EQ(fwd.outgoing->holder, rev.outgoing->holder);
        EXPECT_DOUBLE_EQ(rev.returning[si(StowSlot::k_medium)]->p, fwd.incoming->p);
        expectSameBox(fwd.incoming->box, rev.returning[si(StowSlot::k_medium)]->box, k_same);
    }
}

// --- tubeCurves ---

TubeCurve curveOf(std::vector<TubeCurve> const& curves, StowSlot slot, TubeSide side) {
    for (TubeCurve const& c : curves) {
        if (c.slot == slot && c.side == side) return c;
    }
    ADD_FAILURE() << "no curve";
    return curves.front();
}

TEST(TubeCurvesTest, ATubeIsAttachedExactlyWhileItHoldsTheGunOnReversedPaths) {
    NanosecondI64 const e1 = share(0.8);
    Rig const r = switchBack(e1);
    WeaponAim const aim = aimOf(r.state);
    TickPoint const t1 = k_t0 + e1;
    int returning_on_tube = 0;
    int outgoing_on_tube = 0;
    for (NanosecondI64 e = k_zero; e <= e1 + share(0.1);
         e += NanosecondI64{std::int64_t{1000000} * ns}) {
        TickPoint const now = t1 + e;
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        std::vector<TubeCurve> const c = tubeCurves(r.state, aim, now, {}, r.presentation);
        std::optional<TubeGunPath> const& m = g.returning[si(StowSlot::k_medium)];
        bool const m_right = curveOf(c, StowSlot::k_medium, TubeSide::k_right).attached;
        bool const m_left = curveOf(c, StowSlot::k_medium, TubeSide::k_left).attached;
        if (m) {
            EXPECT_EQ(m_right, m->p < k_tube_in_end) << m->p;
            EXPECT_FALSE(m_left) << m->p;
            if (m->p < k_tube_in_end) ++returning_on_tube;
        } else {
            EXPECT_TRUE(m_right);  // stowed
            EXPECT_TRUE(m_left);
        }
        bool const s_right = curveOf(c, StowSlot::k_small, TubeSide::k_right).attached;
        bool const s_left = curveOf(c, StowSlot::k_small, TubeSide::k_left).attached;
        if (g.outgoing) {
            EXPECT_EQ(s_left, g.outgoing->p >= k_hand_back_end) << g.outgoing->p;
            EXPECT_FALSE(s_right) << g.outgoing->p;
            if (g.outgoing->p >= k_hand_back_end) ++outgoing_on_tube;
        } else {
            EXPECT_FALSE(s_right);  // drawn, in the hands
            EXPECT_FALSE(s_left);
        }
    }
    EXPECT_GT(returning_on_tube, 0);
    EXPECT_GT(outgoing_on_tube, 0);
}

TEST(TubeCurvesTest, TubeEndsAreContinuousAcrossAnInterruption) {
    for (double const at : {0.2, 0.5, 0.8}) {
        SCOPED_TRACE(at);
        TickPoint const t1 = k_t0 + share(at);
        Rig before = settledRig('s');
        select(before, before.medium, k_t0);
        for (InventorySlot const to : {before.small, before.side}) {
            Rig after = before;
            select(after, to, t1);
            WeaponAim const aim = aimOf(after.state);
            std::vector<TubeCurve> const a =
                tubeCurves(before.state, aim, t1, {}, before.presentation);
            std::vector<TubeCurve> const b =
                tubeCurves(after.state, aim, t1, {}, after.presentation);
            ASSERT_EQ(a.size(), b.size());
            for (std::size_t i = 0; i < a.size(); ++i) {
                EXPECT_EQ(a[i].attached, b[i].attached) << i;
                for (std::size_t k = 0; k < 8; ++k) {
                    Vec3<double> const& u =
                        k < 4 ? a[i].shape.leg_mm[k] : a[i].shape.bend_mm[k - 4];
                    Vec3<double> const& v =
                        k < 4 ? b[i].shape.leg_mm[k] : b[i].shape.bend_mm[k - 4];
                    EXPECT_NEAR(u.x, v.x, 0.01) << i << k;
                    EXPECT_NEAR(u.y, v.y, 0.01) << i << k;
                    EXPECT_NEAR(u.z, v.z, 0.01) << i << k;
                }
            }
        }
    }
}

// A switch back at the outgoing share 0.8 (inside the tube leg): the small slot's right tube end
// agrees 1 us either side of the stamp, then runs back toward its rest end (the drawn state's
// free end) and away from its stow grip `R`, as the forward path played backward.
Vec3<Length> toLength(Vec3<double> const& v_mm) {
    return Vec3<Length>{v_mm.x * mm, v_mm.y * mm, v_mm.z * mm};
}

TEST(TubeCurvesTest, ASwitchBackOnTheTubeLegRunsTheRightEndBackToItsRest) {
    ASSERT_GT(0.8, k_hand_back_end);
    TickPoint const t1 = k_t0 + share(0.8);
    Rig before = settledRig('s');
    select(before, before.medium, k_t0);
    Rig after = before;
    select(after, after.small, t1);
    WeaponAim const aim = aimOf(after.state);
    auto const end_of = [&](Rig const& r, TickPoint now) {
        return toLength(curveOf(tubeCurves(r.state, aim, now, {}, r.presentation),
                                StowSlot::k_small, TubeSide::k_right)
                            .shape.bend_mm[3]);
    };
    NanosecondI64 const us = std::int64_t{1000} * ns;
    EXPECT_LE(magnitude(end_of(before, t1 - us) - end_of(after, t1 + us)), 0.5 * mm);

    Rig const drawn = settledRig('s');
    Vec3<Length> const rest = end_of(drawn, t1);
    WeaponType const gun = gunOf(after, after.small);
    MilliMeterI32 const radius = tubeArm(k_suit, StowSlot::k_small, TubeSide::k_right)->radius;
    Vec3<Length> const grip =
        tubeGraspPoint(tubeStowPose(after.state, aim, after.small), gun, TubeSide::k_right, radius,
                       tubeGraspRight(k_suit, StowSlot::k_small, gun, radius));
    Vec3<Length> last = end_of(after, t1);
    int on_leg = 0;
    for (NanosecondI64 e = std::int64_t{1000000} * ns; e <= share(0.8);
         e += NanosecondI64{std::int64_t{1000000} * ns}) {
        TickPoint const now = t1 + e;
        TubeGunPaths const g = tubeGunPaths(after.state, now, after.presentation);
        if (!g.outgoing || g.outgoing->p < k_hand_back_end) break;
        ASSERT_TRUE(g.outgoing->reversed);
        Vec3<Length> const end = end_of(after, now);
        EXPECT_LE(magnitude(end - rest), magnitude(last - rest) + k_same) << g.outgoing->p;
        EXPECT_GE(magnitude(end - grip), magnitude(last - grip) - k_same) << g.outgoing->p;
        last = end;
        ++on_leg;
    }
    EXPECT_GT(on_leg, 0);
    EXPECT_LT(magnitude(last - rest), magnitude(end_of(after, t1) - rest));
}

// --- tubeLiftWeight ---

double liftOf(TubeGunPaths const& g) {
    double w = 0.0;
    for (TubeGunPath const& x : allPaths(g)) {
        w = std::max(w,
                     std::min({1.0, x.p / k_switch_lift_blend, (1.0 - x.p) / k_switch_lift_blend}));
    }
    return w;
}

TEST(TubeLiftWeightTest, RampsAtBothEndsOfAFreshPath) {
    Rig r = settledRig('s');
    select(r, r.medium, k_t0);
    NanosecondI64 const d = switchD();
    EXPECT_EQ(tubeLiftWeight(r.state, k_t0, r.presentation), 0.0);
    double const early =
        tubeLiftWeight(r.state, k_t0 + NanosecondI64{std::int64_t{1000000} * ns}, r.presentation);
    EXPECT_GT(early, 0.0);
    EXPECT_LT(early, 1.0);
    EXPECT_EQ(tubeLiftWeight(r.state, k_t0 + share(0.5), r.presentation), 1.0);
    double const late = tubeLiftWeight(
        r.state, k_t0 + d - NanosecondI64{std::int64_t{1000000} * ns}, r.presentation);
    EXPECT_LT(late, 1.0);
    EXPECT_EQ(tubeLiftWeight(r.state, k_t0 + d, r.presentation), 0.0);
    for (NanosecondI64 e = k_zero; e <= d; e += NanosecondI64{std::int64_t{500000} * ns}) {
        EXPECT_NEAR(tubeLiftWeight(r.state, k_t0 + e, r.presentation),
                    liftOf(tubeGunPaths(r.state, k_t0 + e, r.presentation)), 1e-12);
    }
}

TEST(TubeLiftWeightTest, StaysUpAcrossAnInterruptionMidPath) {
    TickPoint const t1 = k_t0 + share(0.5);
    Rig before = settledRig('s');
    select(before, before.medium, k_t0);
    for (InventorySlot const to : {before.small, before.side}) {
        Rig after = before;
        select(after, to, t1);
        EXPECT_EQ(tubeLiftWeight(before.state, t1, before.presentation), 1.0);
        EXPECT_EQ(tubeLiftWeight(after.state, t1, after.presentation), 1.0);
        EXPECT_EQ(tubeLiftWeight(after.state, t1 + k_tick, after.presentation), 1.0);
    }
}

TEST(TubeLiftWeightTest, FollowsTheLastGunStillOnAPath) {
    Rig const r = twoReturning();
    TickPoint const t2 = k_t0 + share(0.6);
    int rest_of_one = 0;
    for (NanosecondI64 e = k_zero; e <= share(0.5); e += NanosecondI64{std::int64_t{500000} * ns}) {
        TubeGunPaths const g = tubeGunPaths(r.state, t2 + e, r.presentation);
        if (allPaths(g).size() == 1) ++rest_of_one;
        EXPECT_NEAR(tubeLiftWeight(r.state, t2 + e, r.presentation), liftOf(g), 1e-12);
    }
    EXPECT_GT(rest_of_one, 0);
}

// --- weaponBoxPoses, weaponOpenFraction ---

TEST(WeaponBoxPosesInterruptTest, AReturningSlotIsItsReturningPoseNotItsStow) {
    Rig const r = twoReturning();
    WeaponAim const aim = aimOf(r.state);
    Rig const settled = settledRig('p');
    auto const rest = weaponBoxPoses(settled.state, aim, k_t0, {}, settled.presentation);
    TickPoint const now = k_t0 + share(0.65);
    TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, now, {}, r.presentation);
    auto const boxes = weaponBoxPoses(r.state, aim, now, {}, r.presentation);
    for (StowSlot const s : {StowSlot::k_small, StowSlot::k_medium}) {
        ASSERT_TRUE(p.returning[si(s)].has_value());
        InventorySlot const slot = p.returning[si(s)]->slot;
        ASSERT_TRUE(boxes[idx(slot)].has_value());
        expectSameBox(p.returning[si(s)]->box, *boxes[idx(slot)], k_same);
        EXPECT_GT(magnitude(boxes[idx(slot)]->center - rest[idx(slot)]->center), 1.0 * mm);
    }
}

TEST(WeaponBoxPosesInterruptTest, TheCurrentSlotOnAReversedStowIsOutgoingThenHeld) {
    NanosecondI64 const e1 = share(0.4);
    Rig const r = switchBack(e1);
    WeaponAim const aim = aimOf(r.state);
    TickPoint const t1 = k_t0 + e1;
    for (NanosecondI64 e = k_zero; e < e1; e += k_tick) {
        TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, t1 + e, {}, r.presentation);
        ASSERT_TRUE(p.outgoing.has_value());
        auto const boxes = weaponBoxPoses(r.state, aim, t1 + e, {}, r.presentation);
        expectSameBox(p.outgoing->box, *boxes[idx(r.small)], k_same);
    }
    WeaponBoxPose const held = heldWeaponPose(r.state, aim);
    for (NanosecondI64 e : {e1, e1 + k_tick, e1 + share(0.3)}) {
        auto const boxes = weaponBoxPoses(r.state, aim, t1 + e, {}, r.presentation);
        ASSERT_TRUE(boxes[idx(r.small)].has_value());
        expectSameBox(held, *boxes[idx(r.small)], 0.0 * mm);
    }
}

double openOf(TubeGunPath const& g) {
    if (g.kind == SlotPathKind::k_draw) {
        return g.p < k_tube_in_end ? 0.0 : (g.p - k_tube_in_end) / (1.0 - k_tube_in_end);
    }
    return g.p < k_take_over_end ? 1.0 - g.p / k_take_over_end : 0.0;
}

TEST(WeaponOpenFractionTest, FollowsEachGunsFractionOnBothPathsAndDirections) {
    std::vector<std::pair<Rig, TickPoint>> cases;
    cases.emplace_back(switchBack(share(0.8)), k_t0 + share(0.8));
    cases.emplace_back(switchBack(share(0.1)), k_t0 + share(0.1));
    cases.emplace_back(thirdSlot(share(0.6)), k_t0 + share(0.6));
    cases.emplace_back(twoReturning(), k_t0 + share(0.6));
    Rig fresh = settledRig('s');
    select(fresh, fresh.medium, k_t0);
    cases.emplace_back(fresh, k_t0);
    std::array<bool, 4> seen{};  // draw fwd, draw rev, stow fwd, stow rev
    for (auto const& [r, from] : cases) {
        for (NanosecondI64 e = k_zero; e <= share(1.0);
             e += NanosecondI64{std::int64_t{1000000} * ns}) {
            TickPoint const now = from + e;
            for (TubeGunPath const& g : allPaths(tubeGunPaths(r.state, now, r.presentation))) {
                seen[(g.kind == SlotPathKind::k_stow ? 2 : 0) + (g.reversed ? 1 : 0)] = true;
                EXPECT_NEAR(weaponOpenFraction(r.state, r.presentation, now, g.slot), openOf(g),
                            1e-9)
                    << "slot " << static_cast<int>(g.slot) << " p " << g.p;
            }
        }
    }
    for (bool const s : seen) EXPECT_TRUE(s);
}

// --- humanArmPoses: holds ---

bool inReach(HumanArmPose const& arm, Vec3<Length> const& palm, Vec3<double> const& forward) {
    BodyProportions const& body = suitGeometry(k_suit).body_proportions;
    Length const reach = MilliMeterF64{body.upper_arm_length + body.forearm_length};
    return magnitude(palm - forward * detail::wristToPalm(k_suit) - arm.shoulder) <= reach;
}

// Stow paths forward (a fresh switch) and backward (switched back after `e1`), sampled per ms.
void forEachStowSample(auto&& f) {
    Rig fresh = settledRig('s');
    select(fresh, fresh.medium, k_t0);
    for (NanosecondI64 e = k_zero; e < share(1.0); e += NanosecondI64{std::int64_t{1000000} * ns})
        f(fresh, k_t0 + e);
    for (double const at : {0.1, 0.8}) {
        Rig const r = switchBack(share(at));
        TickPoint const t1 = k_t0 + share(at);
        for (NanosecondI64 e = k_zero; e < share(at);
             e += NanosecondI64{std::int64_t{1000000} * ns})
            f(r, t1 + e);
    }
}

TEST(HumanArmPosesInterruptTest, TheLeftHandHoldsTheStowingGunBetweenTakeOverAndHandBack) {
    std::array<int, 2> on{};  // forward, reversed
    forEachStowSample([&](Rig const& r, TickPoint now) {
        WeaponAim const aim = aimOf(r.state);
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        if (!g.outgoing || g.outgoing->p < k_take_over_end || g.outgoing->p >= k_hand_back_end) {
            return;
        }
        TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, now, {}, r.presentation);
        detail::HandTarget const f =
            detail::frontAttachTarget(p.outgoing->box, gunOf(r, g.outgoing->slot), k_suit);
        HumanArmPose const left = humanArmPoses(r.state, aim, now, {}, r.presentation).left;
        EXPECT_EQ(left.hold, HandHold::k_grip) << g.outgoing->p;
        if (!inReach(left, f.palm, f.forward)) return;
        ++on[g.outgoing->reversed ? 1 : 0];
        expectNear(f.palm, palmCenter(k_suit, left), k_on_point);
    });
    EXPECT_GT(on[0], 0);
    EXPECT_GT(on[1], 0);
}

TEST(HumanArmPosesInterruptTest, TheRightHandGripsTheStowingGunBeforeTheTakeOver) {
    std::array<int, 2> on{};
    forEachStowSample([&](Rig const& r, TickPoint now) {
        WeaponAim const aim = aimOf(r.state);
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        if (!g.outgoing || g.outgoing->p >= k_take_over_end) return;
        TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, now, {}, r.presentation);
        Vec3<Length> const grip =
            gripPalmPoint(p.outgoing->box, gunOf(r, g.outgoing->slot), k_suit, BodySide::k_right);
        HumanArmPose const right = humanArmPoses(r.state, aim, now, {}, r.presentation).right;
        EXPECT_EQ(right.hold, HandHold::k_grip) << g.outgoing->p;
        if (!inReach(right, grip, p.outgoing->box.forward)) return;
        ++on[g.outgoing->reversed ? 1 : 0];
        expectNear(grip, palmCenter(k_suit, right), k_on_point);
    });
    EXPECT_GT(on[0], 0);
    EXPECT_GT(on[1], 0);
}

// Melee -> medium, then -> small at 0.6: the medium gun returns past the hand-over while the
// small gun is drawn up its tube.
TEST(HumanArmPosesInterruptTest, TheRightHandHasTheReturningGunUntilTheDrawnGunReachesIt) {
    Rig r = settledRig('-');
    select(r, r.medium, k_t0);
    TickPoint const t1 = k_t0 + share(0.6);
    select(r, r.small, t1);
    WeaponAim const aim = aimOf(r.state);
    int on_returning = 0;
    int on_incoming = 0;
    for (NanosecondI64 e = k_zero; e < share(1.0); e += NanosecondI64{std::int64_t{1000000} * ns}) {
        TickPoint const now = t1 + e;
        TubeSwitchPoses const p = tubeSwitchPoses(r.state, aim, now, {}, r.presentation);
        std::optional<SwitchGunPose> const& m = p.returning[si(StowSlot::k_medium)];
        SwitchGunPose const* holder = nullptr;
        if (p.incoming && p.incoming->p >= k_tube_in_end) {
            holder = &*p.incoming;
        } else if (m && m->p >= k_tube_in_end) {
            holder = &*m;
        }
        if (holder == nullptr) continue;
        HumanArmPose const right = humanArmPoses(r.state, aim, now, {}, r.presentation).right;
        EXPECT_EQ(right.hold, HandHold::k_grip);
        Vec3<Length> const grip =
            gripPalmPoint(holder->box, gunOf(r, holder->slot), k_suit, BodySide::k_right);
        if (!inReach(right, grip, holder->box.forward)) continue;
        ++(holder == &*m ? on_returning : on_incoming);
        expectNear(grip, palmCenter(k_suit, right), k_on_point);
    }
    EXPECT_GT(on_returning, 0);
    EXPECT_GT(on_incoming, 0);
}

TEST(HumanArmPosesInterruptTest, AfterASwitchBackTheRestingGunIsInTheSettledHold) {
    NanosecondI64 const e1 = share(0.3);
    Rig const r = switchBack(e1);
    WeaponAim const aim = aimOf(r.state);
    TickPoint const rest = k_t0 + e1 + e1;
    ASSERT_TRUE(empty(tubeGunPaths(r.state, rest, r.presentation)));
    HumanArmPoses const want =
        settledHoldArms(r.state, aim, firingWeaponPose(r.state, aim, r.small));
    for (TickPoint const now : {rest, rest + k_tick}) {
        HumanArmPoses const got = humanArmPoses(r.state, aim, now, {}, r.presentation);
        for (auto [w, g] : {std::pair{want.left, got.left}, std::pair{want.right, got.right}}) {
            expectNear(w.wrist, g.wrist, k_same);
            expectNear(w.elbow, g.elbow, k_same);
            EXPECT_EQ(w.hold, g.hold);
            EXPECT_NEAR(w.hand_forward.x, g.hand_forward.x, 1e-6);
            EXPECT_NEAR(w.hand_forward.y, g.hand_forward.y, 1e-6);
            EXPECT_NEAR(w.hand_forward.z, g.hand_forward.z, 1e-6);
        }
    }
}

// --- light and heavy: the suit's default loadout plus the railgun on the arm ---

struct SuitRig {
    Rig rig;
    std::optional<InventorySlot> large;  // the heavy's large carrier's slot
};

SuitRig suitRig(SuitType suit) {
    SuitRig s;
    Rig& r = s.rig;
    r.state.spawn.suit_type = suit;
    r.state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    r.state.spawn.loadout.weapons[idx(InventorySlot::k_arm)] = WeaponType::k_railgun;
    EXPECT_TRUE(validateLoadout(Loadout{suit, r.state.spawn.loadout.weapons}));
    SlotWeapons const& w = r.state.spawn.loadout.weapons;
    for (auto i = idx(InventorySlot::k_weapon_1); i <= idx(InventorySlot::k_weapon_4); ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (w[i] == WeaponType::k_none) continue;
        std::optional<StowSlot> const t = tubeSlotOf(r.state, slot);
        if (t == StowSlot::k_small) r.small = slot;
        if (t == StowSlot::k_medium) r.medium = slot;
        if (!t && robotCarried(suit, w, slot)) s.large = slot;
        if (!t && !robotCarried(suit, w, slot) && r.side == InventorySlot::k_melee) r.side = slot;
    }
    EXPECT_NE(r.side, InventorySlot::k_melee) << "test setup: a side arm";
    EXPECT_NE(r.small, InventorySlot::k_melee) << "test setup: a small tube gun";
    r.state.live.slots.current = idx(r.small);
    return s;
}

NanosecondI64 shareOf(SuitType suit, double x) {
    SuitRig const s = suitRig(suit);
    NanosecondI64 const d = slotPathDuration(suit, s.rig.state.spawn.loadout.weapons, s.rig.small,
                                             SlotPathKind::k_draw);
    return static_cast<std::int64_t>(x * static_cast<double>(toNanos(d))) * ns;
}

TEST(TubeGunPathsSuitsTest, LightTubeGunToTheSideArmAndBackTurnsItBack) {
    SuitRig s = suitRig(SuitType::k_light);
    Rig& r = s.rig;
    EXPECT_EQ(r.medium, InventorySlot::k_melee) << "the light has one tube gun";
    NanosecondI64 const e1 = shareOf(SuitType::k_light, 0.4);
    NanosecondI64 const delta = shareOf(SuitType::k_light, 0.1);
    Rig before = r;
    select(before, r.side, k_t0);
    Rig after = before;
    select(after, r.small, k_t0 + e1);
    TubeGunPaths const g = tubeGunPaths(after.state, k_t0 + e1 + delta, after.presentation);
    EXPECT_FALSE(g.incoming.has_value());
    ASSERT_TRUE(g.outgoing.has_value());
    EXPECT_EQ(g.outgoing->slot, r.small);
    EXPECT_TRUE(g.outgoing->reversed);
    NanosecondI64 const d = slotPathDuration(SuitType::k_light, r.state.spawn.loadout.weapons,
                                             r.small, SlotPathKind::k_stow);
    EXPECT_DOUBLE_EQ(g.outgoing->p, frac(e1 - delta, d));
    EXPECT_FALSE(g.returning[si(StowSlot::k_small)].has_value());
    expectContinuousAtStamp(before, after, k_t0 + e1);
    EXPECT_TRUE(empty(tubeGunPaths(after.state, k_t0 + e1 + e1, after.presentation)));
}

TEST(TubeGunPathsSuitsTest, HeavySwitchBackAndThirdSlotRolesAndContinuity) {
    SuitRig s = suitRig(SuitType::k_heavy);
    ASSERT_NE(s.rig.medium, InventorySlot::k_melee);
    NanosecondI64 const e1 = shareOf(SuitType::k_heavy, 0.4);
    Rig before = s.rig;
    select(before, s.rig.medium, k_t0);
    for (InventorySlot const to : {s.rig.small, s.rig.side}) {
        SCOPED_TRACE(static_cast<int>(to));
        Rig after = before;
        select(after, to, k_t0 + e1);
        TubeGunPaths const g = tubeGunPaths(
            after.state, k_t0 + e1 + shareOf(SuitType::k_heavy, 0.1), after.presentation);
        EXPECT_FALSE(g.incoming.has_value());
        ASSERT_TRUE(g.outgoing.has_value());
        EXPECT_EQ(g.outgoing->slot, s.rig.small);
        EXPECT_EQ(g.outgoing->reversed, to == s.rig.small);
        ASSERT_TRUE(g.returning[si(StowSlot::k_medium)].has_value());
        EXPECT_EQ(g.returning[si(StowSlot::k_medium)]->slot, s.rig.medium);
        EXPECT_TRUE(g.returning[si(StowSlot::k_medium)]->reversed);
        expectContinuousAtStamp(before, after, k_t0 + e1);
    }
}

TEST(TubeGunPathsSuitsTest, HeavyLargeSlotKeepsTheGunAndPutsItAwayFromTheCarry) {
    SuitRig s = suitRig(SuitType::k_heavy);
    ASSERT_TRUE(s.large.has_value()) << "test setup: the heavy's large slot";
    Rig r = s.rig;
    select(r, *s.large, k_t0);
    EXPECT_TRUE(
        empty(tubeGunPaths(r.state, k_t0 + shareOf(SuitType::k_heavy, 0.3), r.presentation)));
    TickPoint const t1 = k_t0 + NanosecondI64{std::int64_t{1000000000} * ns};
    Rig carry = r;
    select(carry, s.rig.medium, t1);
    TickPoint const now = t1 + shareOf(SuitType::k_heavy, 0.3);
    TubeGunPaths const g = tubeGunPaths(carry.state, now, carry.presentation);
    ASSERT_TRUE(g.outgoing.has_value());
    EXPECT_EQ(g.outgoing->slot, s.rig.small);
    EXPECT_TRUE(g.outgoing->from_carry);
    EXPECT_FALSE(g.outgoing->reversed);
    EXPECT_DOUBLE_EQ(g.outgoing->p, handPutAwayProgress(carry.state, now));
    ASSERT_TRUE(g.incoming.has_value());
    EXPECT_EQ(g.incoming->slot, s.rig.medium);
    // Raised back out of the carry: no path.
    Rig raised = r;
    select(raised, s.rig.small, t1);
    EXPECT_TRUE(empty(tubeGunPaths(raised.state, now, raised.presentation)));
}

// After a switch that interrupts a put-away from the hand carry the gun is at its stow from the
// interrupting stamp (a jump; tubeSwitchPoses, tubeGunPaths, tubeCurves). The medium gun on its
// tube draw path stays continuous.
TEST(TubeGunPathsSuitsTest, HeavyPutAwayFromTheCarryInterruptedIsAtItsStowFromTheStamp) {
    SuitRig s = suitRig(SuitType::k_heavy);
    ASSERT_TRUE(s.large.has_value()) << "test setup: the heavy's large slot";
    Rig carry = s.rig;
    select(carry, *s.large, k_t0);
    TickPoint const t1 = k_t0 + NanosecondI64{std::int64_t{1000000000} * ns};
    select(carry, s.rig.medium, t1);
    Rig back = carry;
    TickPoint const t2 = t1 + shareOf(SuitType::k_heavy, 0.4);
    ASSERT_TRUE(tubeGunPaths(carry.state, t2, carry.presentation).outgoing.has_value());
    select(back, s.rig.side, t2);
    WeaponAim const aim = aimOf(back.state);
    for (NanosecondI64 const e : {k_zero, k_tick, shareOf(SuitType::k_heavy, 0.3)}) {
        TickPoint const now = t2 + e;
        for (TubeGunPath const& g : allPaths(tubeGunPaths(back.state, now, back.presentation))) {
            EXPECT_NE(g.slot, s.rig.small) << "the put-away gun is on no path";
        }
        auto const boxes = weaponBoxPoses(back.state, aim, now, {}, back.presentation);
        ASSERT_TRUE(boxes[idx(s.rig.small)].has_value());
        expectSameBox(tubeStowPose(back.state, aim, s.rig.small), *boxes[idx(s.rig.small)], k_same);
        std::vector<TubeCurve> const c = tubeCurves(back.state, aim, now, {}, back.presentation);
        EXPECT_TRUE(curveOf(c, StowSlot::k_small, TubeSide::k_right).attached);
        EXPECT_TRUE(curveOf(c, StowSlot::k_small, TubeSide::k_left).attached);
    }
    // The medium gun, on its tube draw path, carries on from its box.
    std::optional<SwitchGunPose> const before =
        tubeSwitchPoses(carry.state, aim, t2, {}, carry.presentation).incoming;
    std::optional<SwitchGunPose> const after =
        tubeSwitchPoses(back.state, aim, t2, {}, back.presentation)
            .returning[si(StowSlot::k_medium)];
    ASSERT_TRUE(before && after);
    expectSameBox(before->box, after->box, k_same);
}

// --- two guns on a stow path at once (TubeGunPaths::outgoing_other) ---

constexpr NanosecondI64 k_ms = std::int64_t{1000000} * ns;

NanosecondI64 durOf(Rig const& r, InventorySlot slot, SlotPathKind kind) {
    return slotPathDuration(r.state.spawn.suit_type, r.state.spawn.loadout.weapons, slot, kind);
}

NanosecondI64 shareFor(Rig const& r, double x) {
    return static_cast<std::int64_t>(
               x * static_cast<double>(toNanos(durOf(r, r.small, SlotPathKind::k_draw)))) *
           ns;
}

// `r` with its small and medium tube guns exchanged between their slots.
Rig swappedTubeSlots(Rig r) {
    SlotWeapons& w = r.state.spawn.loadout.weapons;
    std::swap(w[idx(r.small)], w[idx(r.medium)]);
    EXPECT_TRUE(validateLoadout(Loadout{r.state.spawn.suit_type, w}));
    std::swap(r.small, r.medium);
    EXPECT_EQ(tubeSlotOf(r.state, r.small), StowSlot::k_small);
    EXPECT_EQ(tubeSlotOf(r.state, r.medium), StowSlot::k_medium);
    return r;
}

// The suits with two tube guns, each also with its tube guns in the other slot order.
std::vector<std::pair<std::string, Rig>> twoGunRigs() {
    std::vector<std::pair<std::string, Rig>> out;
    out.emplace_back("medium", settledRig('s'));
    out.emplace_back("heavy", suitRig(SuitType::k_heavy).rig);
    out.emplace_back("medium swapped", swappedTubeSlots(settledRig('s')));
    out.emplace_back("heavy swapped", swappedTubeSlots(suitRig(SuitType::k_heavy).rig));
    return out;
}

// `r` at the switch stamp `k_t0` with both tube guns on their stow paths from `slot_paths`
// records, `p_small` / `p_medium` of the way along, each reversed as given; `current` is the
// current and the previous slot, so neither a fresh-switch rule nor a carry rule applies.
Rig twoStowing(Rig r, InventorySlot current, double p_small, bool small_rev, double p_medium,
               bool medium_rev) {
    r.state.live.slots.current = idx(current);
    r.state.live.slots.switched_at = k_t0;
    r.presentation = {};
    r.presentation.previous_slot = idx(current);
    auto record = [&](InventorySlot slot, double p, bool rev) {
        double const d = static_cast<double>(toNanos(durOf(r, slot, SlotPathKind::k_stow)));
        r.presentation.slot_paths[idx(slot)] =
            SlotPath{SlotPathKind::k_stow, rev, static_cast<std::int64_t>(p * d) * ns};
    };
    record(r.small, p_small, small_rev);
    record(r.medium, p_medium, medium_rev);
    return r;
}

// `r` with the slot_paths record of `slot` cleared.
Rig without(Rig r, InventorySlot slot) {
    r.presentation.slot_paths[idx(slot)] = SlotPath{};
    return r;
}

double pathFraction(Rig const& r, InventorySlot slot, TickPoint now) {
    std::optional<SlotPathPoint> const pt = slotPathAt(r.state, r.presentation, slot, now);
    EXPECT_TRUE(pt.has_value());
    if (!pt) return -1.0;
    return frac(pt->time, durOf(r, slot, pt->kind));
}

// Both stow roles engaged on the two tube guns, nothing else on a path.
void expectTwoStowRoles(Rig const& r, TubeGunPaths const& g, TickPoint now) {
    ASSERT_TRUE(g.outgoing.has_value());
    ASSERT_TRUE(g.outgoing_other.has_value());
    EXPECT_NE(g.outgoing->slot, g.outgoing_other->slot);
    EXPECT_NE(g.outgoing->stow, g.outgoing_other->stow);
    EXPECT_EQ(g.outgoing->kind, SlotPathKind::k_stow);
    EXPECT_EQ(g.outgoing_other->kind, SlotPathKind::k_stow);
    EXPECT_FALSE(g.incoming.has_value());
    EXPECT_FALSE(g.returning[0].has_value());
    EXPECT_FALSE(g.returning[1].has_value());
    for (TubeGunPath const* x : {&*g.outgoing, &*g.outgoing_other}) {
        EXPECT_TRUE(x->slot == r.small || x->slot == r.medium);
        if (!x->from_carry) EXPECT_DOUBLE_EQ(x->p, pathFraction(r, x->slot, now));
    }
}

TEST(TubeGunPathsSecondStowTest, OneGunOnAStowPathLeavesOutgoingOtherEmpty) {
    std::vector<std::pair<Rig, TickPoint>> cases;
    Rig fresh = settledRig('s');
    select(fresh, fresh.medium, k_t0);
    cases.emplace_back(fresh, k_t0);
    Rig side = settledRig('s');
    select(side, side.side, k_t0);
    cases.emplace_back(side, k_t0);
    Rig carry = settledRig('s');
    select(carry, InventorySlot::k_arm, k_t0);
    select(carry, carry.medium, k_t0 + share(4.0));
    cases.emplace_back(carry, k_t0 + share(4.0));
    cases.emplace_back(switchBack(share(0.4)), k_t0 + share(0.4));
    cases.emplace_back(thirdSlot(share(0.4)), k_t0 + share(0.4));
    cases.emplace_back(twoReturning(), k_t0 + share(0.6));
    for (std::size_t c = 0; c < cases.size(); ++c) {
        SCOPED_TRACE(c);
        auto const& [r, from] = cases[c];
        int with_outgoing = 0;
        for (NanosecondI64 e = k_zero; e <= share(1.0); e += k_ms) {
            TubeGunPaths const g = tubeGunPaths(r.state, from + e, r.presentation);
            EXPECT_FALSE(g.outgoing_other.has_value());
            if (g.outgoing) ++with_outgoing;
            EXPECT_FALSE(tubeSwitchPoses(r.state, aimOf(r.state), from + e, {}, r.presentation)
                             .outgoing_other.has_value());
        }
        if (c < 5) EXPECT_GT(with_outgoing, 0) << "the case has a gun on a stow path";
    }
}

TEST(TubeGunPathsSecondStowTest, TheReversedGunIsOutgoingWhateverItsFractionAndSlot) {
    for (auto const& [name, base] : twoGunRigs()) {
        for (bool const small_reversed : {true, false}) {
            SCOPED_TRACE(name + (small_reversed ? " small reversed" : " medium reversed"));
            InventorySlot const rev = small_reversed ? base.small : base.medium;
            InventorySlot const fwd = small_reversed ? base.medium : base.small;
            // The reversed gun further along: the fraction rule alone would pick the other.
            Rig const r = twoStowing(base, rev, small_reversed ? 0.7 : 0.2, small_reversed,
                                     small_reversed ? 0.2 : 0.7, !small_reversed);
            for (NanosecondI64 const e : {k_zero, k_tick, shareFor(r, 0.1)}) {
                TubeGunPaths const g = tubeGunPaths(r.state, k_t0 + e, r.presentation);
                expectTwoStowRoles(r, g, k_t0 + e);
                if (!g.outgoing || !g.outgoing_other) continue;
                EXPECT_EQ(g.outgoing->slot, rev);
                EXPECT_TRUE(g.outgoing->reversed);
                EXPECT_EQ(g.outgoing_other->slot, fwd);
                EXPECT_FALSE(g.outgoing_other->reversed);
                EXPECT_GT(g.outgoing->p, g.outgoing_other->p);
            }
        }
    }
}

TEST(TubeGunPathsSecondStowTest, OfTwoForwardGunsTheOneWithTheSmallerFractionIsOutgoing) {
    for (auto const& [name, base] : twoGunRigs()) {
        for (bool const small_behind : {true, false}) {
            SCOPED_TRACE(name + (small_behind ? " small behind" : " medium behind"));
            Rig const r = twoStowing(base, base.side, small_behind ? 0.2 : 0.6, false,
                                     small_behind ? 0.6 : 0.2, false);
            InventorySlot const behind = small_behind ? r.small : r.medium;
            InventorySlot const ahead = small_behind ? r.medium : r.small;
            for (NanosecondI64 const e : {k_zero, k_tick, shareFor(r, 0.3)}) {
                TubeGunPaths const g = tubeGunPaths(r.state, k_t0 + e, r.presentation);
                expectTwoStowRoles(r, g, k_t0 + e);
                if (!g.outgoing || !g.outgoing_other) continue;
                EXPECT_EQ(g.outgoing->slot, behind);
                EXPECT_EQ(g.outgoing_other->slot, ahead);
                EXPECT_LT(g.outgoing->p, g.outgoing_other->p);
                EXPECT_FALSE(g.outgoing->reversed);
                EXPECT_FALSE(g.outgoing_other->reversed);
            }
            // Once the ahead gun's path ends the other is alone, as `outgoing`.
            NanosecondI64 const ahead_left =
                durOf(r, ahead, SlotPathKind::k_stow) - r.presentation.slot_paths[idx(ahead)].at;
            TubeGunPaths const later = tubeGunPaths(r.state, k_t0 + ahead_left, r.presentation);
            ASSERT_TRUE(later.outgoing.has_value());
            EXPECT_EQ(later.outgoing->slot, behind);
            EXPECT_FALSE(later.outgoing_other.has_value());
        }
    }
}

TEST(TubeGunPathsSecondStowTest, OnEqualFractionsTheGunInTheLaterSlotIsOutgoing) {
    std::array<int, 2> outgoing_stow{};  // how often each stow slot's gun won
    for (auto const& [name, base] : twoGunRigs()) {
        SCOPED_TRACE(name);
        Rig const r = twoStowing(base, base.side, 0.5, false, 0.5, false);
        TubeGunPaths const g = tubeGunPaths(r.state, k_t0, r.presentation);
        expectTwoStowRoles(r, g, k_t0);
        if (!g.outgoing || !g.outgoing_other) continue;
        ASSERT_DOUBLE_EQ(g.outgoing->p, g.outgoing_other->p) << "test setup: equal fractions";
        EXPECT_EQ(g.outgoing->slot, std::max(r.small, r.medium));
        EXPECT_EQ(g.outgoing_other->slot, std::min(r.small, r.medium));
        ++outgoing_stow[si(g.outgoing->stow)];
    }
    EXPECT_GT(outgoing_stow[0], 0);
    EXPECT_GT(outgoing_stow[1], 0);
}

// A loadout that breaks the stow capacity: the side-arm slot also holds the small tube gun, and
// all three tube guns run stow records. The first two in slot order are kept; the third is on no
// path, whichever of them has the smallest fraction.
TEST(TubeGunPathsSecondStowTest, AThirdStowGunOfAnOverfullLoadoutIsOnNoPath) {
    Rig base = settledRig('s');
    base.state.spawn.loadout.weapons[idx(base.side)] = gunOf(base, base.small);
    ASSERT_EQ(tubeSlotOf(base.state, base.side), StowSlot::k_small) << "test setup: a third gun";
    std::array<InventorySlot, 3> slots{base.small, base.medium, base.side};
    std::ranges::sort(slots);
    for (std::size_t smallest = 0; smallest < 3; ++smallest) {
        SCOPED_TRACE(smallest);
        Rig r = base;
        r.state.live.slots.current = idx(InventorySlot::k_melee);
        r.state.live.slots.switched_at = k_t0;
        r.presentation = {};
        r.presentation.previous_slot = idx(InventorySlot::k_melee);
        for (std::size_t i = 0; i < 3; ++i) {
            double const p = i == smallest ? 0.1 : 0.3 + 0.2 * static_cast<double>(i);
            double const d = static_cast<double>(toNanos(durOf(r, slots[i], SlotPathKind::k_stow)));
            r.presentation.slot_paths[idx(slots[i])] =
                SlotPath{SlotPathKind::k_stow, false, static_cast<std::int64_t>(p * d) * ns};
        }
        TickPoint const now = k_t0 + k_tick;
        TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
        ASSERT_TRUE(g.outgoing.has_value());
        ASSERT_TRUE(g.outgoing_other.has_value());
        EXPECT_NE(g.outgoing->slot, g.outgoing_other->slot);
        EXPECT_FALSE(g.incoming.has_value());
        EXPECT_FALSE(g.returning[0].has_value());
        EXPECT_FALSE(g.returning[1].has_value());
        for (InventorySlot const s : {g.outgoing->slot, g.outgoing_other->slot}) {
            EXPECT_TRUE(s == slots[0] || s == slots[1]) << static_cast<int>(s);
        }
        // Of the two kept, the smaller fraction is outgoing.
        EXPECT_LE(g.outgoing->p, g.outgoing_other->p);
        // The readers run on the bounded set.
        TubeSwitchPoses const p = tubeSwitchPoses(r.state, aimOf(r.state), now, {}, r.presentation);
        ASSERT_TRUE(p.outgoing && p.outgoing_other);
        EXPECT_EQ(p.outgoing->slot, g.outgoing->slot);
        EXPECT_EQ(p.outgoing_other->slot, g.outgoing_other->slot);
        EXPECT_NEAR(tubeLiftWeight(r.state, now, r.presentation), liftOf(g), 1e-12);
    }
}

TEST(TubeGunPathsSecondStowTest, TheLightNeverHasASecondGunOnAStowPath) {
    SuitRig const s = suitRig(SuitType::k_light);
    Rig const& r = s.rig;
    ASSERT_EQ(r.medium, InventorySlot::k_melee) << "the light has one tube gun";
    NanosecondI64 const d = shareOf(SuitType::k_light, 1.0);
    std::vector<std::pair<Rig, TickPoint>> cases;
    Rig back = r;
    select(back, r.side, k_t0);
    select(back, r.small, k_t0 + shareOf(SuitType::k_light, 0.4));
    cases.emplace_back(back, k_t0);
    Rig carry = r;
    select(carry, InventorySlot::k_arm, k_t0);
    select(carry, r.side, k_t0 + shareOf(SuitType::k_light, 0.3));
    cases.emplace_back(carry, k_t0);
    for (auto const& [c, from] : cases) {
        for (NanosecondI64 e = k_zero; e <= d + d; e += k_ms) {
            EXPECT_FALSE(
                tubeGunPaths(c.state, from + e, c.presentation).outgoing_other.has_value());
        }
    }
}

// The issue's sequence on `r` (the small gun current): small -> medium at `k_t0`, then the
// robot-carried `carry_slot` (the medium gun kept in the right hand's carry) a quarter switch
// later, then `last` at `t2`, half a switch after the first. `before` is the state up to the last
// stamp, `after` from it.
struct CarrySequence {
    Rig before;
    Rig after;
    TickPoint t2;
};

CarrySequence carrySequence(Rig const& r, InventorySlot carry_slot, InventorySlot last) {
    CarrySequence q{r, r, k_t0 + shareFor(r, 0.5)};
    select(q.before, r.medium, k_t0);
    select(q.before, carry_slot, k_t0 + shareFor(r, 0.25));
    q.after = q.before;
    select(q.after, last, q.t2);
    return q;
}

// The sequences: medium and heavy, through the arm slot and (heavy) the large slot, ending on
// the side arm or back on the small gun.
std::vector<std::pair<std::string, CarrySequence>> carrySequences() {
    std::vector<std::pair<std::string, CarrySequence>> out;
    Rig const medium = settledRig('s');
    SuitRig const heavy = suitRig(SuitType::k_heavy);
    EXPECT_TRUE(heavy.large.has_value()) << "test setup: the heavy's large slot";
    for (InventorySlot const last : {medium.side, medium.small}) {
        std::string const tail = last == medium.small ? " -> small" : " -> side";
        out.emplace_back("medium arm" + tail, carrySequence(medium, InventorySlot::k_arm, last));
    }
    for (InventorySlot const last : {heavy.rig.side, heavy.rig.small}) {
        std::string const tail = last == heavy.rig.small ? " -> small" : " -> side";
        out.emplace_back("heavy arm" + tail, carrySequence(heavy.rig, InventorySlot::k_arm, last));
        if (heavy.large) {
            out.emplace_back("heavy large" + tail, carrySequence(heavy.rig, *heavy.large, last));
        }
    }
    return out;
}

TEST(TubeGunPathsSecondStowTest, TheIssueSequencePutsBothGunsOnTheirStowPaths) {
    for (auto const& [name, q] : carrySequences()) {
        SCOPED_TRACE(name);
        Rig const& r = q.after;
        bool const back_to_small = r.state.live.slots.current == idx(r.small);
        ASSERT_TRUE(tubeGunPaths(q.before.state, q.t2, q.before.presentation).outgoing.has_value())
            << "test setup: the small gun still stows at the last stamp";
        TubeGunPaths const g = tubeGunPaths(r.state, q.t2 + k_tick, r.presentation);
        expectTwoStowRoles(r, g, q.t2 + k_tick);
        if (!g.outgoing || !g.outgoing_other) continue;
        TubeGunPath const& small = g.outgoing->slot == r.small ? *g.outgoing : *g.outgoing_other;
        TubeGunPath const& medium = g.outgoing->slot == r.small ? *g.outgoing_other : *g.outgoing;
        EXPECT_TRUE(medium.from_carry) << "the medium gun is put away from the carry";
        EXPECT_FALSE(medium.reversed);
        EXPECT_DOUBLE_EQ(medium.p, handPutAwayProgress(r.state, q.t2 + k_tick));
        EXPECT_FALSE(small.from_carry);
        EXPECT_EQ(small.reversed, back_to_small);
        // Back to the small gun: it is the reversed one; else the medium, just started, is behind.
        EXPECT_EQ(g.outgoing->slot, back_to_small ? r.small : r.medium);
    }
}

TEST(TubeSwitchPosesTest, TheSecondStowGunsBoxIsItsOutgoingPathAtItsFraction) {
    std::vector<std::pair<Rig, TickPoint>> cases;
    for (auto const& [name, base] : twoGunRigs()) {
        cases.emplace_back(twoStowing(base, base.side, 0.1, false, 0.6, false), k_t0 + k_tick);
        cases.emplace_back(twoStowing(base, base.medium, 0.1, false, 0.6, true), k_t0 + k_tick);
    }
    for (auto const& [name, q] : carrySequences()) {
        for (double const x : {0.0, 0.1, 0.3}) {
            cases.emplace_back(q.after, q.t2 + shareFor(q.after, x));
        }
    }
    for (std::size_t c = 0; c < cases.size(); ++c) {
        SCOPED_TRACE(c);
        auto const& [r, now] = cases[c];
        ASSERT_TRUE(tubeGunPaths(r.state, now, r.presentation).outgoing_other.has_value());
        expectRolesArePathFunctions(r, now);
    }
}

// The small gun, on its tube stow path at the last stamp, carries on from its box. The medium gun
// leaves the hand carry, whose interrupted path restarts (ISSUE 26-10-19-00); not asserted.
TEST(TubeSwitchPosesTest, TheStowingGunIsContinuousAcrossTheStampThatMakesTwoStowGuns) {
    for (auto const& [name, q] : carrySequences()) {
        SCOPED_TRACE(name);
        expectContinuousAtStamp(q.before, q.after, q.t2);
        WeaponAim const aim = aimOf(q.after.state);
        auto const was = weaponBoxPoses(q.before.state, aim, q.t2, {}, q.before.presentation);
        auto const now = weaponBoxPoses(q.after.state, aim, q.t2, {}, q.after.presentation);
        ASSERT_TRUE(was[idx(q.after.small)].has_value() && now[idx(q.after.small)].has_value());
        expectSameBox(*was[idx(q.after.small)], *now[idx(q.after.small)], k_same);
    }
}

// --- per-gun readers: the same result in either stow role ---

void expectSameCurve(TubeCurve const& want, TubeCurve const& got) {
    EXPECT_EQ(want.attached, got.attached);
    for (std::size_t i = 0; i < 8; ++i) {
        Vec3<double> const& w = i < 4 ? want.shape.leg_mm[i] : want.shape.bend_mm[i - 4];
        Vec3<double> const& g = i < 4 ? got.shape.leg_mm[i] : got.shape.bend_mm[i - 4];
        EXPECT_NEAR(w.x, g.x, 1e-6);
        EXPECT_NEAR(w.y, g.y, 1e-6);
        EXPECT_NEAR(w.z, g.z, 1e-6);
    }
}

// Each gun of a two-gun stow state reads as it reads alone on its path (the other record
// cleared), whether it holds the `outgoing` or the `outgoing_other` role.
TEST(TubeSecondStowReadersTest, EachGunReadsAsAloneInEitherRole) {
    for (auto const& [name, base] : twoGunRigs()) {
        std::array<std::array<int, 2>, 2> roles{};  // [small, medium][outgoing, other]
        for (bool const small_behind : {true, false}) {
            SCOPED_TRACE(name + (small_behind ? " small behind" : " medium behind"));
            Rig const two = twoStowing(base, base.side, small_behind ? 0.02 : 0.08, false,
                                       small_behind ? 0.08 : 0.02, false);
            WeaponAim const aim = aimOf(two.state);
            for (NanosecondI64 e = k_zero; e <= shareFor(two, 1.0); e += 2 * k_ms) {
                TickPoint const now = k_t0 + e;
                TubeGunPaths const g = tubeGunPaths(two.state, now, two.presentation);
                auto const boxes = weaponBoxPoses(two.state, aim, now, {}, two.presentation);
                std::vector<TubeCurve> const curves =
                    tubeCurves(two.state, aim, now, {}, two.presentation);
                double lift_alone = 0.0;
                for (InventorySlot const slot : {two.small, two.medium}) {
                    SCOPED_TRACE(static_cast<int>(slot));
                    Rig const alone = without(two, slot == two.small ? two.medium : two.small);
                    lift_alone =
                        std::max(lift_alone, tubeLiftWeight(alone.state, now, alone.presentation));
                    if (g.outgoing_other) {
                        ++roles[slot == two.small ? 0 : 1][g.outgoing->slot == slot ? 0 : 1];
                    }
                    EXPECT_NEAR(weaponOpenFraction(two.state, two.presentation, now, slot),
                                weaponOpenFraction(alone.state, alone.presentation, now, slot),
                                1e-12);
                    auto const box_alone =
                        weaponBoxPoses(alone.state, aim, now, {}, alone.presentation);
                    ASSERT_TRUE(boxes[idx(slot)] && box_alone[idx(slot)]);
                    expectSameBox(*box_alone[idx(slot)], *boxes[idx(slot)], k_same);
                    StowSlot const stow = *tubeSlotOf(two.state, slot);
                    std::vector<TubeCurve> const c_alone =
                        tubeCurves(alone.state, aim, now, {}, alone.presentation);
                    for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                        expectSameCurve(curveOf(c_alone, stow, side), curveOf(curves, stow, side));
                    }
                }
                EXPECT_NEAR(tubeLiftWeight(two.state, now, two.presentation), lift_alone, 1e-12);
            }
        }
        for (auto const& gun : roles) {
            EXPECT_GT(gun[0], 0) << name << ": each gun is sampled as outgoing";
            EXPECT_GT(gun[1], 0) << name << ": each gun is sampled as outgoing_other";
        }
    }
}

TEST(WeaponOpenFractionTest, EachOfTwoStowGunsFoldsOnItsOwnFraction) {
    for (auto const& [name, q] : carrySequences()) {
        SCOPED_TRACE(name);
        Rig const& r = q.after;
        int two = 0;
        for (NanosecondI64 e = k_zero; e <= shareFor(r, 1.0); e += k_ms) {
            TickPoint const now = q.t2 + e;
            TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
            if (!g.outgoing_other) continue;
            ++two;
            for (TubeGunPath const* x : {&*g.outgoing, &*g.outgoing_other}) {
                EXPECT_NEAR(weaponOpenFraction(r.state, r.presentation, now, x->slot), openOf(*x),
                            1e-9)
                    << "slot " << static_cast<int>(x->slot) << " p " << x->p;
            }
        }
        EXPECT_GT(two, 0);
    }
}

TEST(TubeLiftWeightTest, StaysUpWhileEitherOfTwoStowGunsIsMidPath) {
    for (auto const& [name, q] : carrySequences()) {
        SCOPED_TRACE(name);
        Rig const& r = q.after;
        int one_mid = 0;
        for (NanosecondI64 e = k_zero; e <= shareFor(r, 1.0); e += k_ms) {
            TickPoint const now = q.t2 + e;
            TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
            EXPECT_NEAR(tubeLiftWeight(r.state, now, r.presentation), liftOf(g), 1e-12);
            if (!g.outgoing_other) continue;
            auto mid = [](TubeGunPath const& x) {
                return x.p > k_switch_lift_blend && x.p < 1.0 - k_switch_lift_blend;
            };
            if (mid(*g.outgoing) != mid(*g.outgoing_other)) {
                ++one_mid;
                EXPECT_EQ(tubeLiftWeight(r.state, now, r.presentation), 1.0);
            }
        }
        EXPECT_GT(one_mid, 0) << "a sample with exactly one of the two guns mid-path";
    }
}

TEST(HumanArmPosesInterruptTest, NoHandFollowsTheSecondStowGun) {
    for (auto const& [name, q] : carrySequences()) {
        SCOPED_TRACE(name);
        Rig const& r = q.after;
        if (r.state.live.slots.current == idx(r.small)) continue;  // the small gun is `outgoing`
        // The small gun runs on its slot_paths record; cleared, it rests and the medium is alone.
        Rig const alone = without(r, r.small);
        WeaponAim const aim = aimOf(r.state);
        int compared = 0;
        for (NanosecondI64 e = k_zero; e <= shareFor(r, 1.0); e += k_ms) {
            TickPoint const now = q.t2 + e;
            TubeGunPaths const g = tubeGunPaths(r.state, now, r.presentation);
            if (!g.outgoing_other) continue;
            ASSERT_EQ(g.outgoing_other->slot, r.small);
            TubeGunPaths const a = tubeGunPaths(alone.state, now, alone.presentation);
            ASSERT_TRUE(a.outgoing.has_value());
            ASSERT_EQ(a.outgoing->slot, g.outgoing->slot) << "test setup: the same followed gun";
            ASSERT_FALSE(a.outgoing_other.has_value());
            ++compared;
            HumanArmPoses const two = humanArmPoses(r.state, aim, now, {}, r.presentation);
            HumanArmPoses const one = humanArmPoses(alone.state, aim, now, {}, alone.presentation);
            for (auto [w, o] : {std::pair{two.left, one.left}, std::pair{two.right, one.right}}) {
                EXPECT_EQ(w.hold, o.hold);
                expectNear(o.wrist, w.wrist, k_same);
                expectNear(o.elbow, w.elbow, k_same);
                EXPECT_NEAR(w.hand_forward.x, o.hand_forward.x, 1e-9);
                EXPECT_NEAR(w.hand_forward.y, o.hand_forward.y, 1e-9);
                EXPECT_NEAR(w.hand_forward.z, o.hand_forward.z, 1e-9);
            }
        }
        EXPECT_GT(compared, 0);
    }
}
}  // namespace
}  // namespace unbound
