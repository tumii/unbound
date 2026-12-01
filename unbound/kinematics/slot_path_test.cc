/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/slot_path.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_carry_slot.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The switch-path durations, slotPathAt and foldSlotPaths (kinematics/slot_path.hpp) over loadouts
// validateLoadout accepts.
namespace unbound {
namespace {

using suit::SuitType;
using weapon::WeaponType;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};

constexpr std::uint8_t idx(InventorySlot s) { return static_cast<std::uint8_t>(s); }
constexpr std::uint8_t k_melee = idx(InventorySlot::k_melee);
constexpr std::uint8_t k_side = idx(InventorySlot::k_weapon_1);
constexpr std::uint8_t k_small = idx(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_medium = idx(InventorySlot::k_weapon_3);
constexpr std::uint8_t k_large = idx(InventorySlot::k_weapon_4);
constexpr std::uint8_t k_arm = idx(InventorySlot::k_arm);

constexpr InventorySlot slotOf(std::uint8_t s) { return static_cast<InventorySlot>(s); }

constexpr NanosecondI64 k_1ns = 1 * ns;
TickPoint const k_t1 = tickFromNanos(1'000'000'000);

/// sword, pistol, chaingun_s, plus chaingun_m (medium, heavy) and chaingun_l (heavy), `arm` in
/// the arm slot.
SlotWeapons fullWeapons(SuitType suit, WeaponType arm) {
    SlotWeapons w{};
    w.fill(WeaponType::k_none);
    w[k_melee] = WeaponType::k_sword;
    w[k_side] = WeaponType::k_pistol;
    w[k_small] = WeaponType::k_chaingun_s;
    if (suit != SuitType::k_light) w[k_medium] = WeaponType::k_chaingun_m;
    if (suit == SuitType::k_heavy) w[k_large] = WeaponType::k_chaingun_l;
    w[k_arm] = arm;
    return w;
}

PlayerState stateOf(SuitType suit, WeaponType arm, std::uint8_t current,
                    std::optional<TickPoint> switched_at) {
    PlayerState a;
    a.spawn.suit_type = suit;
    a.spawn.loadout.weapons = fullWeapons(suit, arm);
    a.live.slots.current = current;
    a.live.slots.switched_at = switched_at;
    return a;
}

AgentPresentation presentationOf(std::uint8_t previous, std::optional<std::uint8_t> hand) {
    AgentPresentation p;
    p.previous_slot = previous;
    p.hand_slot = hand;
    return p;
}

NanosecondI64 drawOf(PlayerState const& s, std::uint8_t slot) {
    return slotSwitchDuration(s.spawn.suit_type, s.spawn.loadout.weapons, slotOf(slot));
}

NanosecondI64 stowOf(PlayerState const& s, std::uint8_t slot) {
    return slotStowDuration(s.spawn.suit_type, s.spawn.loadout.weapons, slotOf(slot));
}

std::optional<SlotPathPoint> at(PlayerState const& s, AgentPresentation const& p, std::uint8_t slot,
                                NanosecondI64 e) {
    return slotPathAt(s, p, slotOf(slot), *s.live.slots.switched_at + e);
}

std::optional<SlotPathPoint> point(SlotPathKind kind, NanosecondI64 t, bool reversed) {
    return SlotPathPoint{kind, t, reversed};
}

std::array<SlotPath, k_inventory_slot_count> allNone() { return {}; }

// --- slotStowDuration / slotPathDuration ---------------------------------------------------------

TEST(SlotPathDurationTest, ARobotCarriedSlotStowsInTheRobotArmDraw) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        ASSERT_TRUE(validateLoadout(Loadout{suit, w}));
        ASSERT_TRUE(robotCarried(suit, w, InventorySlot::k_arm));
        EXPECT_QUANTITY_EQ(slotStowDuration(suit, w, InventorySlot::k_arm),
                           k_robot_arm_draw_duration);
    }
    SlotWeapons const heavy = fullWeapons(SuitType::k_heavy, WeaponType::k_none);
    ASSERT_TRUE(robotCarried(SuitType::k_heavy, heavy, InventorySlot::k_weapon_4));
    EXPECT_QUANTITY_EQ(slotStowDuration(SuitType::k_heavy, heavy, InventorySlot::k_weapon_4),
                       k_robot_arm_draw_duration);
}

TEST(SlotPathDurationTest, AnInHandSlotStowsInTheSuitsSwitchDuration) {
    for (SuitType suit : k_suits) {
        SlotWeapons const w = fullWeapons(suit, WeaponType::k_railgun);
        std::vector<std::uint8_t> slots = {k_melee, k_side, k_small};
        if (suit != SuitType::k_light) slots.push_back(k_medium);
        for (std::uint8_t s : slots) {
            ASSERT_FALSE(robotCarried(suit, w, slotOf(s)));
            EXPECT_QUANTITY_EQ(slotStowDuration(suit, w, slotOf(s)),
                               suit::describe(suit).slot_switch_duration)
                << static_cast<int>(suit) << " slot " << int{s};
        }
    }
}

TEST(SlotPathDurationTest, ThePathDurationIsTheDrawOrTheStowDuration) {
    for (SuitType suit : k_suits) {
        for (WeaponType arm : {WeaponType::k_railgun, WeaponType::k_none}) {
            SlotWeapons const w = fullWeapons(suit, arm);
            for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                auto const s = static_cast<InventorySlot>(i);
                EXPECT_QUANTITY_EQ(slotPathDuration(suit, w, s, SlotPathKind::k_draw),
                                   slotSwitchDuration(suit, w, s));
                EXPECT_QUANTITY_EQ(slotPathDuration(suit, w, s, SlotPathKind::k_stow),
                                   slotStowDuration(suit, w, s));
            }
        }
    }
}

TEST(SlotPathRecordTest, ADefaultRecordIsNoneForwardAtZero) {
    EXPECT_EQ(SlotPath{}, (SlotPath{SlotPathKind::k_none, false, 0 * ns}));
    AgentPresentation const p;
    ASSERT_EQ(p.slot_paths.size(), k_inventory_slot_count);
    for (SlotPath const& r : p.slot_paths) EXPECT_EQ(r, SlotPath{});
}

// --- slotPathAt: no switch, empty slot, other slot
// ------------------------------------------------

TEST(SlotPathAtTest, WithoutASwitchStampEverySlotRests) {
    PlayerState const s =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, std::nullopt);
    AgentPresentation const p = presentationOf(k_small, k_small);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_EQ(slotPathAt(s, p, static_cast<InventorySlot>(i), k_t1), std::nullopt) << i;
    }
}

TEST(SlotPathAtTest, AnEmptyPreviousSlotHasNoPath) {
    // the light has no medium position: an empty slot as the previous one
    PlayerState const s = stateOf(SuitType::k_light, WeaponType::k_railgun, k_small, k_t1);
    ASSERT_EQ(s.spawn.loadout.weapons[k_medium], WeaponType::k_none);
    AgentPresentation p = presentationOf(k_medium, k_medium);
    EXPECT_EQ(at(s, p, k_medium, 0 * ns), std::nullopt);
    p.slot_paths[k_medium] = SlotPath{SlotPathKind::k_stow, false, 0 * ns};
    EXPECT_EQ(at(s, p, k_medium, 0 * ns), std::nullopt) << "a record on an empty slot";
}

TEST(SlotPathAtTest, ASlotNeitherCurrentNorPreviousRests) {
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation const p = presentationOf(k_small, k_small);
    for (std::uint8_t other : {k_melee, k_side, k_arm}) {
        EXPECT_EQ(at(s, p, other, 0 * ns), std::nullopt) << int{other};
    }
}

// --- slotPathAt: fresh rule
// ------------------------------------------------------------------------

TEST(SlotPathAtTest, TheCurrentSlotDrawsFreshUntilItsSwitchDuration) {
    for (SuitType suit : k_suits) {
        PlayerState const s = stateOf(suit, WeaponType::k_railgun, k_side, k_t1);
        AgentPresentation const p = presentationOf(k_small, k_small);
        NanosecondI64 const d = drawOf(s, k_side);
        EXPECT_EQ(at(s, p, k_side, 0 * ns), point(SlotPathKind::k_draw, 0 * ns, false));
        EXPECT_EQ(at(s, p, k_side, d - k_1ns), point(SlotPathKind::k_draw, d - k_1ns, false));
        EXPECT_EQ(at(s, p, k_side, d), std::nullopt);
    }
}

TEST(SlotPathAtTest, ACurrentSlotDrawnFromTheCarryHasNoPath) {
    // arm -> small with the hands' record small: the kept gun is raised out of the carry
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, k_t1);
    AgentPresentation const p = presentationOf(k_arm, k_small);
    ASSERT_TRUE(drawnFromCarry(s, p));
    NanosecondI64 const d = drawOf(s, k_small);
    for (NanosecondI64 e : {NanosecondI64{}, d / 2, d - k_1ns, d}) {
        EXPECT_EQ(at(s, p, k_small, e), std::nullopt);
    }
}

TEST(SlotPathAtTest, ThePreviousSlotStowsFreshUntilItsStowDuration) {
    for (SuitType suit : k_suits) {
        // an in-hand previous slot and a robot-carried one
        for (std::uint8_t previous : {k_small, k_arm}) {
            PlayerState const s = stateOf(suit, WeaponType::k_railgun, k_side, k_t1);
            AgentPresentation const p = presentationOf(previous, k_small);
            NanosecondI64 const d = stowOf(s, previous);
            EXPECT_EQ(at(s, p, previous, 0 * ns), point(SlotPathKind::k_stow, 0 * ns, false));
            EXPECT_EQ(at(s, p, previous, d - k_1ns), point(SlotPathKind::k_stow, d - k_1ns, false));
            EXPECT_EQ(at(s, p, previous, d), std::nullopt);
        }
    }
}

TEST(SlotPathAtTest, TheKeptGunAsPreviousSlotHasNoPath) {
    // small -> arm: the small gun stays in the carry
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_arm, k_t1);
    AgentPresentation const p = presentationOf(k_small, k_small);
    ASSERT_EQ(carriedHandSlot(s, p), std::optional<InventorySlot>{InventorySlot::k_weapon_2});
    EXPECT_EQ(at(s, p, k_small, 0 * ns), std::nullopt);
    EXPECT_EQ(at(s, p, k_small, stowOf(s, k_small) / 2), std::nullopt);
}

TEST(SlotPathAtTest, APreviousSlotEqualToTheCurrentOneOnlyDraws) {
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, k_t1);
    AgentPresentation const p = presentationOf(k_small, k_small);
    NanosecondI64 const d = drawOf(s, k_small);
    EXPECT_EQ(at(s, p, k_small, 0 * ns), point(SlotPathKind::k_draw, 0 * ns, false));
    EXPECT_EQ(at(s, p, k_small, d), std::nullopt);
}

// --- slotPathAt: records ------------------------------------------------------------------------

TEST(SlotPathAtTest, AForwardRecordRunsOnUntilItsPathEnds) {
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation p = presentationOf(k_small, k_small);
    for (SlotPathKind kind : {SlotPathKind::k_draw, SlotPathKind::k_stow}) {
        // on a slot the fresh rule leaves at rest
        NanosecondI64 const d = slotPathDuration(s.spawn.suit_type, s.spawn.loadout.weapons,
                                                 InventorySlot::k_weapon_1, kind);
        NanosecondI64 const a = d / 3;
        p.slot_paths[k_side] = SlotPath{kind, false, a};
        EXPECT_EQ(at(s, p, k_side, 0 * ns), point(kind, a, false));
        EXPECT_EQ(at(s, p, k_side, d - a - k_1ns), point(kind, d - k_1ns, false));
        EXPECT_EQ(at(s, p, k_side, d - a), std::nullopt);
    }
}

TEST(SlotPathAtTest, AReversedRecordRunsBackUntilItsPathStarts) {
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation p = presentationOf(k_small, k_small);
    for (SlotPathKind kind : {SlotPathKind::k_draw, SlotPathKind::k_stow}) {
        NanosecondI64 const d = slotPathDuration(s.spawn.suit_type, s.spawn.loadout.weapons,
                                                 InventorySlot::k_weapon_1, kind);
        NanosecondI64 const a = d / 3;
        p.slot_paths[k_side] = SlotPath{kind, true, a};
        EXPECT_EQ(at(s, p, k_side, 0 * ns), point(kind, a, true));
        EXPECT_EQ(at(s, p, k_side, a - k_1ns), point(kind, k_1ns, true));
        EXPECT_EQ(at(s, p, k_side, a), std::nullopt);
    }
}

TEST(SlotPathAtTest, ARecordAtItsDirectionsEndIsOffThePathAtOnce) {
    // on the current slot, where the fresh rule would draw
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation p = presentationOf(k_small, k_small);
    p.slot_paths[k_medium] = SlotPath{SlotPathKind::k_draw, true, 0 * ns};
    EXPECT_EQ(at(s, p, k_medium, 0 * ns), std::nullopt) << "reversed at 0";
    p.slot_paths[k_medium] = SlotPath{SlotPathKind::k_draw, false, drawOf(s, k_medium)};
    EXPECT_EQ(at(s, p, k_medium, 0 * ns), std::nullopt) << "forward at the duration";
}

TEST(SlotPathAtTest, ARecordOutsideItsPathCountsAsNone) {
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation p = presentationOf(k_small, k_small);
    NanosecondI64 const e = drawOf(s, k_medium) / 4;
    for (NanosecondI64 a : {-k_1ns, drawOf(s, k_medium) + k_1ns}) {
        for (bool reversed : {false, true}) {
            p.slot_paths[k_medium] = SlotPath{SlotPathKind::k_draw, reversed, a};
            EXPECT_EQ(at(s, p, k_medium, e), point(SlotPathKind::k_draw, e, false));
        }
    }
    p.slot_paths[k_small] = SlotPath{SlotPathKind::k_stow, true, stowOf(s, k_small) + k_1ns};
    EXPECT_EQ(at(s, p, k_small, e), point(SlotPathKind::k_stow, e, false));
}

TEST(SlotPathAtTest, ARecordWinsOverTheFreshRule) {
    // the previous slot turned back on its draw reports the draw, not a fresh stow
    PlayerState const s = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation p = presentationOf(k_small, k_small);
    NanosecondI64 const a = drawOf(s, k_small) / 2;
    p.slot_paths[k_small] = SlotPath{SlotPathKind::k_draw, true, a};
    NanosecondI64 const e = a / 2;
    EXPECT_EQ(at(s, p, k_small, e), point(SlotPathKind::k_draw, a - e, true));
}

// --- foldSlotPaths ------------------------------------------------------------------------------

/// A presentation with a non-default record on every slot.
AgentPresentation withRecords(std::uint8_t previous, std::optional<std::uint8_t> hand) {
    AgentPresentation p = presentationOf(previous, hand);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        p.slot_paths[i] = SlotPath{i % 2 == 0 ? SlotPathKind::k_draw : SlotPathKind::k_stow,
                                   i % 3 == 0, static_cast<std::int64_t>(i + 1) * 1'000 * ns};
    }
    return p;
}

/// A switch `from -> to` stamped `t`, starting from `before` and `prev`: the state after and the
/// presentation fold's `next` (previous_slot and the hands' record folded) with its records.
struct Folded {
    PlayerState after;
    AgentPresentation next;
};

Folded switchTo(PlayerState const& before, AgentPresentation const& prev, std::uint8_t to,
                TickPoint t) {
    Folded f{before, prev};
    f.after.live.slots.current = to;
    f.after.live.slots.switched_at = t;
    if (to != before.live.slots.current) {
        f.next.previous_slot = before.live.slots.current;
        f.next.hand_slot = heldHandSlot(before, prev);
    }
    f.next.slot_paths = foldSlotPaths(prev, before, f.after, f.next);
    return f;
}

/// The documented bound: under the new records the current slot's gun is off its path the longer
/// of its two durations after the stamp, and its draw duration after it when both are equal.
void expectCurrentArrives(Folded const& f) {
    std::uint8_t const c = f.after.live.slots.current;
    NanosecondI64 const draw = drawOf(f.after, c);
    NanosecondI64 const stow = stowOf(f.after, c);
    TickPoint const t2 = *f.after.live.slots.switched_at;
    EXPECT_EQ(slotPathAt(f.after, f.next, slotOf(c), t2 + std::max(draw, stow)), std::nullopt);
    if (draw == stow) {
        EXPECT_EQ(slotPathAt(f.after, f.next, slotOf(c), t2 + draw), std::nullopt);
    }
}

TEST(FoldSlotPathsTest, AnEmptyStampClearsEveryRecord) {
    PlayerState const before = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, k_t1);
    AgentPresentation const prev = withRecords(k_side, k_side);
    PlayerState after = before;
    after.live.slots.switched_at = std::nullopt;
    EXPECT_EQ(foldSlotPaths(prev, before, after, prev), allNone());
}

TEST(FoldSlotPathsTest, AnUnchangedStampKeepsTheRecordsAsGiven) {
    PlayerState const before = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, k_t1);
    AgentPresentation const prev = withRecords(k_side, k_side);
    EXPECT_EQ(foldSlotPaths(prev, before, before, prev), prev.slot_paths);
    AgentPresentation const plain = presentationOf(k_side, k_side);
    EXPECT_EQ(foldSlotPaths(plain, before, before, plain), allNone());
}

TEST(FoldSlotPathsTest, AFirstStampHasNoRecords) {
    PlayerState const before =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, std::nullopt);
    AgentPresentation const prev = withRecords(k_small, std::nullopt);
    Folded const f = switchTo(before, prev, k_medium, k_t1);
    EXPECT_EQ(f.next.slot_paths, allNone());
}

TEST(FoldSlotPathsTest, AStampEarlierThanBeforesClearsEveryRecord) {
    PlayerState const before = stateOf(SuitType::k_medium, WeaponType::k_railgun, k_medium, k_t1);
    AgentPresentation const prev = withRecords(k_small, k_small);
    Folded const f = switchTo(before, prev, k_side, k_t1 - 20'000'000 * ns);
    EXPECT_EQ(f.next.slot_paths, allNone());
}

/// A -> B at `k_t1`, then B -> C at `k_t1 + e`.
struct Chain {
    SuitType suit;
    std::uint8_t a;
    std::uint8_t b;
    std::uint8_t c;
};

void checkInterruption(Chain const& ch, bool back) {
    std::uint8_t const c = back ? ch.a : ch.c;
    SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(ch.suit) << " " << int{ch.a}
                                      << " -> " << int{ch.b} << " -> " << int{c});
    PlayerState const start = stateOf(ch.suit, WeaponType::k_railgun, ch.a, std::nullopt);
    ASSERT_TRUE(validateLoadout(Loadout{ch.suit, start.spawn.loadout.weapons}));
    Folded const first = switchTo(start, presentationOf(k_melee, std::nullopt), ch.b, k_t1);
    ASSERT_EQ(first.next.slot_paths, allNone());
    NanosecondI64 const e = std::min(drawOf(first.after, ch.b), stowOf(first.after, ch.a)) / 2;
    Folded const second = switchTo(first.after, first.next, c, k_t1 + e);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        SlotPath expected{};
        if (s == ch.b) expected = SlotPath{SlotPathKind::k_draw, true, e};
        if (s == ch.a) expected = SlotPath{SlotPathKind::k_stow, back, e};
        EXPECT_EQ(second.next.slot_paths[s], expected) << "slot " << s;
    }
    expectCurrentArrives(second);
}

std::vector<Chain> chains() {
    std::vector<Chain> out;
    // two tube-carried guns, then the side arm
    out.push_back(Chain{SuitType::k_medium, k_small, k_medium, k_side});
    out.push_back(Chain{SuitType::k_heavy, k_medium, k_small, k_melee});
    for (SuitType suit : k_suits) {
        // through the side arm, and from it
        out.push_back(Chain{suit, k_small, k_side, k_melee});
        out.push_back(Chain{suit, k_side, k_small, k_melee});
    }
    return out;
}

TEST(FoldSlotPathsTest, AnInterruptionByAThirdSlotTurnsTheDrawBackAndCarriesTheStowOn) {
    for (Chain const& ch : chains()) checkInterruption(ch, false);
}

TEST(FoldSlotPathsTest, ASwitchBackTurnsBothGunsBack) {
    for (Chain const& ch : chains()) checkInterruption(ch, true);
}

TEST(FoldSlotPathsTest, ASecondInterruptionRunsAReversedGunForwardFromWhereItIs) {
    PlayerState const start =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, std::nullopt);
    Folded const ab = switchTo(start, presentationOf(k_melee, std::nullopt), k_medium, k_t1);
    NanosecondI64 const e1 = std::min(drawOf(ab.after, k_medium), stowOf(ab.after, k_small)) / 2;
    Folded const ba = switchTo(ab.after, ab.next, k_small, k_t1 + e1);
    ASSERT_EQ(ba.next.slot_paths[k_medium], (SlotPath{SlotPathKind::k_draw, true, e1}));
    ASSERT_EQ(ba.next.slot_paths[k_small], (SlotPath{SlotPathKind::k_stow, true, e1}));
    NanosecondI64 const e2 = e1 / 3;
    Folded const ab2 = switchTo(ba.after, ba.next, k_medium, k_t1 + e1 + e2);
    EXPECT_EQ(ab2.next.slot_paths[k_medium], (SlotPath{SlotPathKind::k_draw, false, e1 - e2}));
    EXPECT_EQ(ab2.next.slot_paths[k_small], (SlotPath{SlotPathKind::k_stow, false, e1 - e2}));
    expectCurrentArrives(ab2);
}

TEST(FoldSlotPathsTest, AStampThatKeepsTheCurrentSlotCarriesBothGunsOn) {
    PlayerState const start =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, std::nullopt);
    Folded const ab = switchTo(start, presentationOf(k_melee, std::nullopt), k_medium, k_t1);
    NanosecondI64 const e = std::min(drawOf(ab.after, k_medium), stowOf(ab.after, k_small)) / 2;
    // away and back within one tick: `current` unchanged, the stamp moved
    Folded const same = switchTo(ab.after, ab.next, k_medium, k_t1 + e);
    ASSERT_EQ(same.next.previous_slot, k_small);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        SlotPath expected{};
        if (s == k_medium) expected = SlotPath{SlotPathKind::k_draw, false, e};
        if (s == k_small) expected = SlotPath{SlotPathKind::k_stow, false, e};
        EXPECT_EQ(same.next.slot_paths[s], expected) << "slot " << s;
    }
    expectCurrentArrives(same);
}

TEST(FoldSlotPathsTest, AnInterruptionAfterThePathsEndedRecordsNothing) {
    PlayerState const start =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, std::nullopt);
    Folded const ab = switchTo(start, presentationOf(k_melee, std::nullopt), k_medium, k_t1);
    NanosecondI64 const ended = std::max(drawOf(ab.after, k_medium), stowOf(ab.after, k_small));
    for (NanosecondI64 e : {ended, ended + 50'000'000 * ns}) {
        Folded const bc = switchTo(ab.after, ab.next, k_side, k_t1 + e);
        EXPECT_EQ(bc.next.slot_paths, allNone());
        expectCurrentArrives(bc);
    }
}

TEST(FoldSlotPathsTest, TheGunKeptInTheCarryHasNoRecordAndTheOtherKeepsItsPath) {
    for (SuitType suit : {SuitType::k_medium, SuitType::k_heavy}) {
        PlayerState const start = stateOf(suit, WeaponType::k_railgun, k_small, std::nullopt);
        Folded const ab = switchTo(start, presentationOf(k_melee, std::nullopt), k_medium, k_t1);
        NanosecondI64 const e = std::min(drawOf(ab.after, k_medium), stowOf(ab.after, k_small)) / 2;
        Folded const into_arm = switchTo(ab.after, ab.next, k_arm, k_t1 + e);
        ASSERT_EQ(carriedHandSlot(into_arm.after, into_arm.next),
                  std::optional<InventorySlot>{InventorySlot::k_weapon_3});
        EXPECT_EQ(into_arm.next.slot_paths[k_medium], SlotPath{}) << "the kept gun";
        EXPECT_EQ(into_arm.next.slot_paths[k_small], (SlotPath{SlotPathKind::k_stow, false, e}));
        expectCurrentArrives(into_arm);
    }
}

TEST(FoldSlotPathsTest, AGunRaisedFromTheCarryHasNoRecordWhenInterrupted) {
    // small -> arm -> small (raised from the carry) -> medium
    PlayerState const start =
        stateOf(SuitType::k_medium, WeaponType::k_railgun, k_small, std::nullopt);
    Folded const to_arm = switchTo(start, presentationOf(k_melee, std::nullopt), k_arm, k_t1);
    TickPoint const t_back = k_t1 + 1'000'000'000 * ns;
    Folded const back = switchTo(to_arm.after, to_arm.next, k_small, t_back);
    ASSERT_TRUE(drawnFromCarry(back.after, back.next));
    NanosecondI64 const e = std::min(drawOf(back.after, k_small), stowOf(back.after, k_arm)) / 2;
    Folded const away = switchTo(back.after, back.next, k_medium, t_back + e);
    EXPECT_EQ(away.next.slot_paths[k_small], SlotPath{}) << "the raised gun";
    EXPECT_EQ(away.next.slot_paths[k_arm], (SlotPath{SlotPathKind::k_stow, false, e}));
    expectCurrentArrives(away);
}

TEST(FoldSlotPathsTest, TheSideArmTurnedBackLateInItsStowArrivesWithinTheLongerDuration) {
    for (SuitType suit : k_suits) {
        // side -> small, then back to the side arm late in its stow
        PlayerState const start = stateOf(suit, WeaponType::k_railgun, k_side, std::nullopt);
        Folded const ab = switchTo(start, presentationOf(k_melee, std::nullopt), k_small, k_t1);
        NanosecondI64 const e = stowOf(ab.after, k_side) - k_1ns;
        Folded const ba = switchTo(ab.after, ab.next, k_side, k_t1 + e);
        expectCurrentArrives(ba);
    }
}

}  // namespace
}  // namespace unbound
