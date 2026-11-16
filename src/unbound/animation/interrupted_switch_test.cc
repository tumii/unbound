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
    std::optional<TubeSwitchKeys> const k = tubeSwitchKeys(k_suit, *stow, gunOf(r, slot));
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
    return !g.incoming && !g.outgoing &&
           std::ranges::none_of(g.returning, [](auto const& x) { return x.has_value(); });
}

bool empty(TubeSwitchPoses const& g) {
    return !g.incoming && !g.outgoing &&
           std::ranges::none_of(g.returning, [](auto const& x) { return x.has_value(); });
}

std::size_t si(StowSlot s) { return static_cast<std::size_t>(s); }

// Every pose of `g` with its path, by slot.
std::vector<SwitchGunPose> allPoses(TubeSwitchPoses const& g) {
    std::vector<SwitchGunPose> out;
    if (g.incoming) out.push_back(*g.incoming);
    if (g.outgoing) out.push_back(*g.outgoing);
    for (auto const& x : g.returning) {
        if (x) out.push_back(*x);
    }
    return out;
}

std::vector<TubeGunPath> allPaths(TubeGunPaths const& g) {
    std::vector<TubeGunPath> out;
    if (g.incoming) out.push_back(*g.incoming);
    if (g.outgoing) out.push_back(*g.outgoing);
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
                for (std::size_t k = 0; k < 4; ++k) {
                    EXPECT_NEAR(a[i].control_mm[k].x, b[i].control_mm[k].x, 0.01) << i << k;
                    EXPECT_NEAR(a[i].control_mm[k].y, b[i].control_mm[k].y, 0.01) << i << k;
                    EXPECT_NEAR(a[i].control_mm[k].z, b[i].control_mm[k].z, 0.01) << i << k;
                }
            }
        }
    }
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
}  // namespace
}  // namespace unbound
