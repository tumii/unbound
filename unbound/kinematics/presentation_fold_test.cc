/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/presentation_fold.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_id = 7;

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * 16'000'000); }

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

/// An agent with damage history (so `last_shield_block` is not cleared), on slot 1 with no spin.
PlayerState agent() {
    PlayerState a;
    a.spawn.agent_id = k_id;
    a.live.vitals.last_damage = tickAt(1);
    a.live.slots.current = 1;
    return a;
}

/// A presentation with every field away from its default.
AgentPresentation filled() {
    AgentPresentation p;
    p.ski_axis = Vec3<double>{1.0, 0.0, 0.0};
    p.ski_preparing = true;
    p.ski_lock_assisting = true;
    p.structure_supported = true;
    p.last_dash_at = tickAt(3);
    p.last_shield_block = tickAt(4);
    p.last_damage_yaw = 1234;
    p.previous_slot = 2;
    p.spin_rising = true;
    p.last_buckler_block = tickAt(5);
    p.last_buckler_break = tickAt(6);
    return p;
}

void expectPointEq(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

void expectSame(AgentPresentation const& a, AgentPresentation const& b) {
    EXPECT_EQ(a.ski_axis.x, b.ski_axis.x);
    EXPECT_EQ(a.ski_axis.y, b.ski_axis.y);
    EXPECT_EQ(a.ski_axis.z, b.ski_axis.z);
    EXPECT_EQ(a.ski_preparing, b.ski_preparing);
    EXPECT_EQ(a.ski_lock_assisting, b.ski_lock_assisting);
    EXPECT_EQ(a.structure_supported, b.structure_supported);
    EXPECT_EQ(a.last_dash_at, b.last_dash_at);
    EXPECT_EQ(a.last_shield_block, b.last_shield_block);
    EXPECT_EQ(a.last_damage_yaw, b.last_damage_yaw);
    EXPECT_EQ(a.previous_slot, b.previous_slot);
    EXPECT_EQ(a.spin_rising, b.spin_rising);
    EXPECT_EQ(a.last_buckler_block, b.last_buckler_block);
    EXPECT_EQ(a.last_buckler_break, b.last_buckler_break);
}

PresentationSample sampleOf() {
    PresentationSample s;
    s.agent_id = k_id;
    return s;
}

TEST(FoldPresentationTest, NoSampleAndEqualStatesKeepPrev) {
    AgentPresentation const prev = filled();
    PlayerState const s = agent();
    expectSame(foldPresentation(prev, s, s, nullptr, tickAt(10)), prev);
}

TEST(FoldPresentationTest, SampleOverwritesThePerStepFields) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.ski_axis = Vec3<double>{0.0, 1.0, 0.0};
    AgentPresentation const next = foldPresentation(filled(), s, s, &sample, tickAt(10));
    EXPECT_EQ(next.ski_axis.x, 0.0);
    EXPECT_EQ(next.ski_axis.y, 1.0);
    EXPECT_FALSE(next.ski_preparing);
    EXPECT_FALSE(next.ski_lock_assisting);
    EXPECT_FALSE(next.structure_supported);
}

TEST(FoldPresentationTest, SampleWithoutEventsKeepsTheEventFields) {
    PlayerState const s = agent();
    PresentationSample const sample = sampleOf();
    AgentPresentation const prev = filled();
    AgentPresentation const next = foldPresentation(prev, s, s, &sample, tickAt(10));
    EXPECT_EQ(next.last_dash_at, prev.last_dash_at);
    EXPECT_EQ(next.last_shield_block, prev.last_shield_block);
    EXPECT_EQ(next.last_damage_yaw, prev.last_damage_yaw);
}

TEST(FoldPresentationTest, DashAndShieldBlockStampNow) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.dashed = true;
    sample.shield_blocked = true;
    AgentPresentation const next = foldPresentation(filled(), s, s, &sample, tickAt(10));
    EXPECT_EQ(next.last_dash_at, tickAt(10));
    EXPECT_EQ(next.last_shield_block, tickAt(10));
}

TEST(FoldPresentationTest, DamageYawIsTakenFromTheSample) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.damage_yaw = std::uint16_t{4321};
    EXPECT_EQ(foldPresentation(filled(), s, s, &sample, tickAt(10)).last_damage_yaw, 4321);
}

TEST(FoldPresentationTest, ShieldBlockClearsWhenTheLifeHasNoDamage) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.vitals.last_damage.reset();
    EXPECT_FALSE(foldPresentation(filled(), before, after, nullptr, tickAt(10))
                     .last_shield_block.has_value());
}

TEST(FoldPresentationTest, ASpawnHoldClearsTheDashStampEvenOnADashSample) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    EXPECT_FALSE(
        foldPresentation(filled(), before, after, nullptr, tickAt(10)).last_dash_at.has_value());
    PresentationSample sample = sampleOf();
    sample.dashed = true;
    EXPECT_FALSE(
        foldPresentation(filled(), before, after, &sample, tickAt(10)).last_dash_at.has_value());
}

TEST(FoldPresentationTest, ABodyWithoutASpawnHoldKeepsTheDashStamp) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.body.position = pointMm(50'000, 0, 0);  // moved, not respawned
    EXPECT_EQ(foldPresentation(filled(), before, after, nullptr, tickAt(10)).last_dash_at,
              filled().last_dash_at);
}

TEST(FoldPresentationTest, ABucklerBlockSampleStampsNow) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.buckler_blocked = true;
    EXPECT_EQ(foldPresentation(AgentPresentation{}, s, s, &sample, tickAt(10)).last_buckler_block,
              tickAt(10));
    EXPECT_EQ(foldPresentation(filled(), s, s, &sample, tickAt(10)).last_buckler_block, tickAt(10));
}

TEST(FoldPresentationTest, ALaterSampleWithoutABucklerBlockKeepsTheStamp) {
    PlayerState const s = agent();
    PresentationSample blocked = sampleOf();
    blocked.buckler_blocked = true;
    AgentPresentation const stamped =
        foldPresentation(AgentPresentation{}, s, s, &blocked, tickAt(10));
    PresentationSample const quiet = sampleOf();
    EXPECT_EQ(foldPresentation(stamped, s, s, &quiet, tickAt(11)).last_buckler_block, tickAt(10));
}

TEST(FoldPresentationTest, NoSampleKeepsTheBucklerBlockStamp) {
    PlayerState const s = agent();
    EXPECT_EQ(foldPresentation(filled(), s, s, nullptr, tickAt(10)).last_buckler_block,
              filled().last_buckler_block);
}

TEST(FoldPresentationTest, ASpawnHoldClearsTheBucklerBlockEvenOnABlockSample) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    EXPECT_FALSE(foldPresentation(filled(), before, after, nullptr, tickAt(10))
                     .last_buckler_block.has_value());
    PresentationSample sample = sampleOf();
    sample.buckler_blocked = true;
    EXPECT_FALSE(foldPresentation(filled(), before, after, &sample, tickAt(10))
                     .last_buckler_block.has_value());
}

TEST(FoldPresentationTest, ABucklerBlockLeavesTheOtherFieldsAsWithout) {
    PlayerState const s = agent();
    PresentationSample with = sampleOf();
    with.buckler_blocked = true;
    PresentationSample const without = sampleOf();
    AgentPresentation a = foldPresentation(filled(), s, s, &with, tickAt(10));
    AgentPresentation const b = foldPresentation(filled(), s, s, &without, tickAt(10));
    EXPECT_EQ(a.last_buckler_block, tickAt(10));
    a.last_buckler_block = b.last_buckler_block;
    expectSame(a, b);
}

TEST(FoldPresentationTest, ABucklerBreakSampleStampsBothNow) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.buckler_blocked = true;
    sample.buckler_broke = true;
    for (AgentPresentation const& prev : {AgentPresentation{}, filled()}) {
        AgentPresentation const next = foldPresentation(prev, s, s, &sample, tickAt(10));
        EXPECT_EQ(next.last_buckler_block, tickAt(10));
        EXPECT_EQ(next.last_buckler_break, tickAt(10));
    }
}

TEST(FoldPresentationTest, ALaterBlockWithoutABreakMovesOnlyTheBlockStamp) {
    PlayerState const s = agent();
    PresentationSample broke = sampleOf();
    broke.buckler_blocked = true;
    broke.buckler_broke = true;
    AgentPresentation const stamped =
        foldPresentation(AgentPresentation{}, s, s, &broke, tickAt(10));
    PresentationSample blocked = sampleOf();
    blocked.buckler_blocked = true;
    AgentPresentation const next = foldPresentation(stamped, s, s, &blocked, tickAt(12));
    EXPECT_EQ(next.last_buckler_block, tickAt(12));
    EXPECT_EQ(next.last_buckler_break, tickAt(10));
}

TEST(FoldPresentationTest, NoSampleKeepsBothBucklerStamps) {
    PlayerState const s = agent();
    AgentPresentation const next = foldPresentation(filled(), s, s, nullptr, tickAt(10));
    EXPECT_EQ(next.last_buckler_block, filled().last_buckler_block);
    EXPECT_EQ(next.last_buckler_break, filled().last_buckler_break);
}

TEST(FoldPresentationTest, ASpawnHoldClearsTheBreakStampEvenOnABreakSample) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    EXPECT_FALSE(foldPresentation(filled(), before, after, nullptr, tickAt(10))
                     .last_buckler_break.has_value());
    PresentationSample sample = sampleOf();
    sample.buckler_blocked = true;
    sample.buckler_broke = true;
    AgentPresentation const next = foldPresentation(filled(), before, after, &sample, tickAt(10));
    EXPECT_FALSE(next.last_buckler_break.has_value());
    EXPECT_FALSE(next.last_buckler_block.has_value());
}

TEST(FoldPresentationTest, ABucklerBreakLeavesTheOtherFieldsAsABlockAlone) {
    PlayerState const s = agent();
    PresentationSample with = sampleOf();
    with.buckler_blocked = true;
    with.buckler_broke = true;
    PresentationSample without = sampleOf();
    without.buckler_blocked = true;
    AgentPresentation a = foldPresentation(filled(), s, s, &with, tickAt(10));
    AgentPresentation const b = foldPresentation(filled(), s, s, &without, tickAt(10));
    EXPECT_EQ(a.last_buckler_break, tickAt(10));
    EXPECT_EQ(b.last_buckler_break, filled().last_buckler_break);
    a.last_buckler_break = b.last_buckler_break;
    expectSame(a, b);
}

TEST(FoldPresentationTest, SlotChangeSetsPreviousSlotToTheBeforeSlot) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.slots.current = 3;
    EXPECT_EQ(foldPresentation(filled(), before, after, nullptr, tickAt(10)).previous_slot,
              before.live.slots.current);
}

TEST(FoldPresentationTest, NoSlotChangeKeepsPreviousSlot) {
    PlayerState const s = agent();
    EXPECT_EQ(foldPresentation(filled(), s, s, nullptr, tickAt(10)).previous_slot,
              filled().previous_slot);
}

TEST(FoldPresentationTest, SpinRisingFollowsTheSpinDirectionAndKeepsPrevWhenEqual) {
    PlayerState before = agent();
    before.live.slots.spin_ns = 50'000'000 * ns;
    PlayerState rising = before;
    rising.live.slots.spin_ns = 60'000'000 * ns;
    PlayerState falling = before;
    falling.live.slots.spin_ns = 40'000'000 * ns;
    AgentPresentation down = filled();
    down.spin_rising = false;
    AgentPresentation up = filled();
    up.spin_rising = true;
    EXPECT_TRUE(foldPresentation(down, before, rising, nullptr, tickAt(10)).spin_rising);
    EXPECT_FALSE(foldPresentation(up, before, falling, nullptr, tickAt(10)).spin_rising);
    EXPECT_TRUE(foldPresentation(up, before, before, nullptr, tickAt(10)).spin_rising);
    EXPECT_FALSE(foldPresentation(down, before, before, nullptr, tickAt(10)).spin_rising);
}

TEST(FoldPresentationTest, OnASlotChangeSpinRisingIsWhetherTheNewSpinIsPositive) {
    PlayerState before = agent();
    before.live.slots.spin_ns = 50'000'000 * ns;
    PlayerState spun = before;
    spun.live.slots.current = 2;
    spun.live.slots.spin_ns = 10'000'000 * ns;  // lower than before, yet a switch
    PlayerState still = before;
    still.live.slots.current = 2;
    still.live.slots.spin_ns = 0 * ns;
    AgentPresentation down = filled();
    down.spin_rising = false;
    EXPECT_TRUE(foldPresentation(down, before, spun, nullptr, tickAt(10)).spin_rising);
    EXPECT_FALSE(foldPresentation(filled(), before, still, nullptr, tickAt(10)).spin_rising);
}

TEST(FoldFlagPresentationTest, NoSampleKeepsPrev) {
    FlagPresentation const prev{tickAt(2), pointMm(1, 2, 3)};
    FlagPresentation const next = foldFlagPresentation(prev, nullptr, tickAt(9));
    EXPECT_EQ(next.grabbed_at, prev.grabbed_at);
    expectPointEq(next.grabbed_from, prev.grabbed_from);
}

TEST(FoldFlagPresentationTest, GrabStampsNowAndWhere) {
    FlagPresentationSample const sample{0, pointMm(4, 5, 6)};
    FlagPresentation const next =
        foldFlagPresentation(FlagPresentation{tickAt(2), pointMm(1, 2, 3)}, &sample, tickAt(9));
    EXPECT_EQ(next.grabbed_at, tickAt(9));
    expectPointEq(next.grabbed_from, pointMm(4, 5, 6));
}

TEST(FoldWorldPresentationTest, OneEntryPerAgentAndFlagOfAfterStampedAtItsTick) {
    WorldState before;
    before.agents = {agent()};
    WorldState after = before;
    after.tick = tickAt(20);
    PlayerState newcomer = agent();
    newcomer.spawn.agent_id = 99;
    after.agents.push_back(newcomer);
    after.flags.resize(2);
    WorldPresentation prev;
    prev.agents[k_id] = filled();
    prev.agents[555] = filled();  // absent from `after`: dropped
    WorldStepEvents events;
    PresentationSample dash;
    dash.agent_id = 99;
    dash.dashed = true;
    events.presentation.push_back(dash);
    events.flag_presentation.push_back(FlagPresentationSample{1, pointMm(1, 1, 1)});
    WorldPresentation const next = foldWorldPresentation(prev, before, after, events);
    EXPECT_EQ(next.agents.size(), 2u);
    EXPECT_EQ(next.agents.count(555), 0u);
    expectSame(presentationOf(next, k_id), filled());
    EXPECT_EQ(presentationOf(next, 99).last_dash_at, tickAt(20));
    ASSERT_EQ(next.flags.size(), 2u);
    EXPECT_FALSE(next.flags[0].grabbed_at.has_value());
    EXPECT_EQ(next.flags[1].grabbed_at, tickAt(20));
}

TEST(PresentationOfTest, MissingEntriesAreDefault) {
    WorldPresentation const empty;
    expectSame(presentationOf(empty, 3), AgentPresentation{});
    EXPECT_FALSE(flagPresentationOf(empty, 0).grabbed_at.has_value());
}

// --- hand_slot -----------------------------------------------------------------------------------

/// A light with sword, pistol, chaingun_s and the railgun in the arm slot, on `current`.
PlayerState railLight(std::uint8_t current) {
    PlayerState a = agent();
    a.spawn.suit_type = suit::SuitType::k_light;
    a.spawn.loadout.weapons = {weapon::WeaponType::k_sword,      weapon::WeaponType::k_pistol,
                               weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_none,
                               weapon::WeaponType::k_none,       weapon::WeaponType::k_railgun};
    a.live.slots.current = current;
    return a;
}

constexpr std::uint8_t k_small_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr std::uint8_t k_arm_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);

TEST(FoldPresentationTest, NoSlotChangeKeepsTheHandSlotRecord) {
    for (std::optional<std::uint8_t> const rec :
         {std::optional<std::uint8_t>{}, std::optional<std::uint8_t>{std::uint8_t{1}}}) {
        AgentPresentation prev = filled();
        prev.hand_slot = rec;
        for (std::uint8_t current : {k_small_slot, k_arm_slot}) {
            PlayerState const s = railLight(current);
            EXPECT_EQ(foldPresentation(prev, s, s, nullptr, tickAt(10)).hand_slot, rec);
        }
    }
}

TEST(FoldPresentationTest, ASlotChangeRecordsTheHandSlotOfBefore) {
    PlayerState const gun = railLight(k_small_slot);
    PlayerState const rail = railLight(k_arm_slot);
    AgentPresentation const to_rail =
        foldPresentation(AgentPresentation{}, gun, rail, nullptr, tickAt(10));
    ASSERT_TRUE(to_rail.hand_slot.has_value());
    EXPECT_EQ(*to_rail.hand_slot, handSlotOf(gun.spawn.suit_type, gun.spawn.loadout.weapons,
                                             gun.live.slots.current, std::nullopt));
    EXPECT_EQ(heldHandSlot(rail, to_rail), k_small_slot);
    PlayerState const melee = railLight(0);
    AgentPresentation const back = foldPresentation(to_rail, rail, melee, nullptr, tickAt(11));
    EXPECT_EQ(back.hand_slot, std::optional<std::uint8_t>{k_small_slot});
}

TEST(FoldWorldPresentationTest, ANewAgentKeepsAnEmptyHandSlotRecord) {
    WorldState before;
    WorldState after;
    after.tick = tickAt(5);
    after.agents = {railLight(k_arm_slot)};
    WorldPresentation const next =
        foldWorldPresentation(WorldPresentation{}, before, after, WorldStepEvents{});
    EXPECT_FALSE(presentationOf(next, k_id).hand_slot.has_value());
}

TEST(FoldPresentationTest, AValueInitialisedLoadoutBeforeWithoutASlotChangeKeepsTheRecord) {
    PlayerState after = railLight(k_arm_slot);
    PlayerState before = after;
    before.spawn.loadout = AgentLoadout{};
    AgentPresentation prev = filled();
    prev.hand_slot = k_small_slot;
    AgentPresentation const next = foldPresentation(prev, before, after, nullptr, tickAt(10));
    EXPECT_EQ(next.hand_slot, std::optional<std::uint8_t>{k_small_slot});
    EXPECT_EQ(heldHandSlot(after, next), k_small_slot);
}

// --- slot_paths ----------------------------------------------------------------------------------

constexpr std::uint8_t k_side_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

PlayerState switchedAt(std::uint8_t current, std::optional<TickPoint> at) {
    PlayerState a = railLight(current);
    a.live.slots.switched_at = at;
    return a;
}

TEST(FoldPresentationTest, AnInterruptingSwitchRecordsEachGunsPath) {
    // small -> side at tick 10, side -> melee one millisecond later (below every
    // switch duration, which is a positive multiple of the switch granularity)
    TickPoint const t1 = tickAt(10);
    NanosecondI64 const e = 1'000'000 * ns;
    PlayerState const a = switchedAt(k_small_slot, std::nullopt);
    PlayerState const b = switchedAt(k_side_slot, t1);
    PlayerState const c = switchedAt(0, t1 + e);
    AgentPresentation const first = foldPresentation(AgentPresentation{}, a, b, nullptr, t1);
    AgentPresentation const second = foldPresentation(first, b, c, nullptr, t1 + e);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        SlotPath expected{};
        if (s == k_side_slot) expected = SlotPath{SlotPathKind::k_draw, true, e};
        if (s == k_small_slot) expected = SlotPath{SlotPathKind::k_stow, false, e};
        EXPECT_EQ(second.slot_paths[s], expected) << "slot " << s;
    }
}

TEST(FoldPresentationTest, AnUnchangedStampKeepsTheSlotPaths) {
    AgentPresentation prev = filled();
    prev.slot_paths[k_side_slot] = SlotPath{SlotPathKind::k_draw, true, 5 * ns};
    prev.slot_paths[k_small_slot] = SlotPath{SlotPathKind::k_stow, false, 7 * ns};
    PlayerState const s = switchedAt(k_side_slot, tickAt(3));
    EXPECT_EQ(foldPresentation(prev, s, s, nullptr, tickAt(10)).slot_paths, prev.slot_paths);
}

TEST(FoldPresentationTest, AStateWithoutASwitchStampHasNoSlotPaths) {
    AgentPresentation prev = filled();
    prev.slot_paths[k_side_slot] = SlotPath{SlotPathKind::k_draw, true, 5 * ns};
    PlayerState const before = switchedAt(k_side_slot, tickAt(3));
    PlayerState const after = switchedAt(k_side_slot, std::nullopt);
    AgentPresentation const next = foldPresentation(prev, before, after, nullptr, tickAt(10));
    EXPECT_EQ(next.slot_paths, (std::array<SlotPath, k_inventory_slot_count>{}));
}

}  // namespace
}  // namespace unbound
