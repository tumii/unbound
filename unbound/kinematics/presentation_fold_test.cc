#include "unbound/kinematics/presentation_fold.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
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

/// An agent with damage history (so `last_shield_block` is not cleared) and a live grapple timer
/// (so `grapple_miss` is not cleared), on slot 1 with no spin.
PlayerState agent() {
    PlayerState a;
    a.spawn.agent_id = k_id;
    a.live.vitals.last_damage = tickAt(1);
    a.live.grapple.remaining_ns = 100'000'000 * ns;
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
    p.grapple_miss = GrappleMissKind::k_flying_off;
    p.grapple_cast_origin = pointMm(10, 20, 30);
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
    EXPECT_EQ(a.grapple_miss, b.grapple_miss);
    expectPointEq(a.grapple_cast_origin, b.grapple_cast_origin);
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
    EXPECT_EQ(next.grapple_miss, prev.grapple_miss);
    expectPointEq(next.grapple_cast_origin, prev.grapple_cast_origin);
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

TEST(FoldPresentationTest, MissedCastSetsKindAndOrigin) {
    PlayerState const s = agent();
    PresentationSample sample = sampleOf();
    sample.grapple_miss = GrappleMissKind::k_retracting;
    sample.grapple_cast_origin = pointMm(-5, 6, 7);
    AgentPresentation const next = foldPresentation(filled(), s, s, &sample, tickAt(10));
    EXPECT_EQ(next.grapple_miss, GrappleMissKind::k_retracting);
    expectPointEq(next.grapple_cast_origin, pointMm(-5, 6, 7));
}

TEST(FoldPresentationTest, MissClearsWhenTheCordTimerIsZeroButKeepsTheOrigin) {
    PlayerState const before = agent();
    PlayerState after = agent();
    after.live.grapple.remaining_ns = 0 * ns;
    AgentPresentation const prev = filled();
    AgentPresentation const next = foldPresentation(prev, before, after, nullptr, tickAt(10));
    EXPECT_EQ(next.grapple_miss, GrappleMissKind::k_none);
    expectPointEq(next.grapple_cast_origin, prev.grapple_cast_origin);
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

}  // namespace
}  // namespace unbound
