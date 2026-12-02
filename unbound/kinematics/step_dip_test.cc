/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The step dip (kinematics/step_dip.hpp) and its fold into presentation
// (kinematics/presentation_fold.hpp).

#include "unbound/kinematics/step_dip.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_id = 7;
constexpr std::int64_t k_tick_ns = 16'000'000;
constexpr std::int64_t k_stamp_ns = 1'000'000'000;

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_tick_ns); }

MilliMeterF64 cap() { return k_step_dip_cap_mm * mm; }

AgentPresentation dipped(MilliMeterF64 dip, std::int64_t at_ns) {
    AgentPresentation p;
    p.step_dip = dip;
    p.step_dip_at = tickFromNanos(at_ns);
    return p;
}

PlayerState agent() {
    PlayerState a;
    a.spawn.agent_id = k_id;
    return a;
}

PresentationSample rise(MilliMeterF64 r) {
    PresentationSample s;
    s.agent_id = k_id;
    s.step_rise = r;
    return s;
}

AgentPresentation fold(AgentPresentation const& prev, PresentationSample const* sample,
                       TickPoint now, PlayerState const& after = agent()) {
    return foldPresentation(prev, agent(), after, sample, now);
}

// ---- stepDipAt ----

TEST(StepDipAtTest, NoStampReadsZeroForAnyTimeAndDip) {
    AgentPresentation p;
    p.step_dip = 100.0 * mm;
    for (std::int64_t t :
         {std::int64_t{0}, k_stamp_ns, k_stamp_ns + 1, std::int64_t{5'000'000'000}}) {
        EXPECT_QUANTITY_EQ(0.0 * mm, stepDipAt(p, tickFromNanos(t)));
    }
}

TEST(StepDipAtTest, AtAndBeforeTheStampReadsTheFullDip) {
    AgentPresentation const p = dipped(90.0 * mm, k_stamp_ns);
    EXPECT_QUANTITY_EQ(90.0 * mm, stepDipAt(p, tickFromNanos(k_stamp_ns)));
    EXPECT_QUANTITY_EQ(90.0 * mm, stepDipAt(p, tickFromNanos(k_stamp_ns - 1)));
}

TEST(StepDipAtTest, RecoversExactlyAtTheRecoveryTime) {
    AgentPresentation const p = dipped(90.0 * mm, k_stamp_ns);
    std::int64_t const end = k_stamp_ns + k_step_dip_recover_ns;
    EXPECT_GT(stepDipAt(p, tickFromNanos(end - 1)), 0.0 * mm);
    EXPECT_QUANTITY_EQ(0.0 * mm, stepDipAt(p, tickFromNanos(end)));
    EXPECT_QUANTITY_EQ(0.0 * mm, stepDipAt(p, tickFromNanos(end + 1)));
}

TEST(StepDipAtTest, HalfTheRecoveryReadsHalfTheDip) {
    AgentPresentation const p = dipped(90.0 * mm, k_stamp_ns);
    EXPECT_QUANTITY_NEAR(
        45.0 * mm, stepDipAt(p, tickFromNanos(k_stamp_ns + k_step_dip_recover_ns / 2)), 1e-9 * mm);
}

TEST(StepDipAtTest, NeverIncreasesOverASweep) {
    AgentPresentation const p = dipped(cap(), k_stamp_ns);
    MilliMeterF64 last = stepDipAt(p, tickFromNanos(k_stamp_ns - 1'000'000));
    for (std::int64_t e = -1'000'000; e <= k_step_dip_recover_ns + 1'000'000; e += 997'000) {
        MilliMeterF64 const now = stepDipAt(p, tickFromNanos(k_stamp_ns + e));
        EXPECT_LE(now, last) << e;
        EXPECT_GE(now, 0.0 * mm) << e;
        last = now;
    }
}

TEST(StepDipAtTest, APoseTimeBetweenTicksIsAccepted) {
    AgentPresentation const p = dipped(90.0 * mm, toNanos(tickAt(10)));
    TickPoint const between = tickFromNanos(toNanos(tickAt(10)) + k_tick_ns / 3);
    MilliMeterF64 const d = stepDipAt(p, between);
    EXPECT_GT(d, 0.0 * mm);
    EXPECT_LT(d, 90.0 * mm);
}

// ---- foldPresentation ----

TEST(StepDipFoldTest, NoSampleKeepsTheDip) {
    AgentPresentation const prev = dipped(70.0 * mm, toNanos(tickAt(3)));
    AgentPresentation const out = fold(prev, nullptr, tickAt(4));
    EXPECT_QUANTITY_EQ(prev.step_dip, out.step_dip);
    EXPECT_EQ(prev.step_dip_at, out.step_dip_at);
}

TEST(StepDipFoldTest, AZeroRiseKeepsTheDip) {
    AgentPresentation const prev = dipped(70.0 * mm, toNanos(tickAt(3)));
    PresentationSample const s = rise(0.0 * mm);
    AgentPresentation const out = fold(prev, &s, tickAt(4));
    EXPECT_QUANTITY_EQ(prev.step_dip, out.step_dip);
    EXPECT_EQ(prev.step_dip_at, out.step_dip_at);
}

TEST(StepDipFoldTest, AZeroRiseKeepsAnEmptyDip) {
    PresentationSample const s = rise(0.0 * mm);
    AgentPresentation const out = fold(AgentPresentation{}, &s, tickAt(4));
    EXPECT_QUANTITY_EQ(0.0 * mm, out.step_dip);
    EXPECT_FALSE(out.step_dip_at.has_value());
}

TEST(StepDipFoldTest, AFirstRiseUpToTheCapIsTheDipStampedNow) {
    for (MilliMeterF64 r : {1.0 * mm, 80.0 * mm, cap()}) {
        PresentationSample const s = rise(r);
        AgentPresentation const out = fold(AgentPresentation{}, &s, tickAt(5));
        EXPECT_QUANTITY_EQ(r, out.step_dip);
        EXPECT_EQ(out.step_dip_at, std::optional<TickPoint>{tickAt(5)});
    }
}

TEST(StepDipFoldTest, AFirstRiseAboveTheCapIsTheCap) {
    PresentationSample const s = rise(cap() + 40.0 * mm);
    AgentPresentation const out = fold(AgentPresentation{}, &s, tickAt(5));
    EXPECT_QUANTITY_EQ(cap(), out.step_dip);
}

TEST(StepDipFoldTest, ALaterRiseAddsToTheRemainingDip) {
    PresentationSample const first = rise(60.0 * mm);
    AgentPresentation const one = fold(AgentPresentation{}, &first, tickAt(5));
    PresentationSample const second = rise(30.0 * mm);
    AgentPresentation const two = fold(one, &second, tickAt(8));
    EXPECT_QUANTITY_EQ(std::min(stepDipAt(one, tickAt(8)) + 30.0 * mm, cap()), two.step_dip);
    EXPECT_GT(two.step_dip, 30.0 * mm) << "some of the first dip remains three ticks later";
    EXPECT_EQ(two.step_dip_at, std::optional<TickPoint>{tickAt(8)});
}

TEST(StepDipFoldTest, ALaterRiseAfterFullRecoveryIsTheRiseAlone) {
    PresentationSample const first = rise(60.0 * mm);
    AgentPresentation const one = fold(AgentPresentation{}, &first, tickAt(5));
    TickPoint const late = tickFromNanos(toNanos(tickAt(5)) + 2 * k_step_dip_recover_ns);
    PresentationSample const second = rise(30.0 * mm);
    AgentPresentation const two = fold(one, &second, late);
    EXPECT_QUANTITY_EQ(30.0 * mm, two.step_dip);
}

TEST(StepDipFoldTest, ConsecutiveRisesSummingAboveTheCapAreTheCap) {
    PresentationSample const s = rise(cap() * 0.75);
    AgentPresentation const one = fold(AgentPresentation{}, &s, tickAt(5));
    AgentPresentation const two = fold(one, &s, tickAt(6));
    EXPECT_QUANTITY_EQ(cap(), two.step_dip);
    EXPECT_EQ(two.step_dip_at, std::optional<TickPoint>{tickAt(6)});
}

TEST(StepDipFoldTest, ARiseAtOrBeforeTheStampKeepsTheDip) {
    PresentationSample const first = rise(60.0 * mm);
    AgentPresentation const one = fold(AgentPresentation{}, &first, tickAt(5));
    PresentationSample const again = rise(50.0 * mm);
    for (TickPoint now : {tickAt(5), tickAt(4)}) {
        AgentPresentation const out = fold(one, &again, now);
        EXPECT_QUANTITY_EQ(one.step_dip, out.step_dip);
        EXPECT_EQ(one.step_dip_at, out.step_dip_at);
    }
}

TEST(StepDipFoldTest, ASpawnHoldClearsTheDipWithOrWithoutARise) {
    AgentPresentation const prev = dipped(70.0 * mm, toNanos(tickAt(3)));
    PlayerState held = agent();
    held.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    PresentationSample const s = rise(40.0 * mm);
    PresentationSample const none = rise(0.0 * mm);
    for (PresentationSample const* sample :
         {&s, &none, static_cast<PresentationSample const*>(nullptr)}) {
        AgentPresentation const out = fold(prev, sample, tickAt(4), held);
        EXPECT_QUANTITY_EQ(0.0 * mm, out.step_dip);
        EXPECT_FALSE(out.step_dip_at.has_value());
    }
}

TEST(StepDipFoldTest, ARiseLeavesTheOtherFieldsAsWithout) {
    AgentPresentation prev;
    prev.last_dash_at = tickAt(2);
    prev.previous_slot = 2;
    PresentationSample with = rise(40.0 * mm);
    with.dashed = true;
    PresentationSample without = with;
    without.step_rise = 0.0 * mm;
    AgentPresentation const a = fold(prev, &with, tickAt(4));
    AgentPresentation const b = fold(prev, &without, tickAt(4));
    EXPECT_EQ(a.last_dash_at, b.last_dash_at);
    EXPECT_EQ(a.previous_slot, b.previous_slot);
    EXPECT_EQ(a.slot_paths, b.slot_paths);
    EXPECT_EQ(a.hand_slot, b.hand_slot);
}

// ---- smoke: the world fold the session and replay use ----

WorldState worldAt(TickPoint tick) {
    WorldState w;
    w.tick = tick;
    w.agents.push_back(agent());
    return w;
}

WorldPresentation stepWith(WorldPresentation const& prev, TickPoint before, TickPoint after,
                           MilliMeterF64 r) {
    WorldStepEvents events;
    events.presentation.push_back(rise(r));
    return foldWorldPresentation(prev, worldAt(before), worldAt(after), events);
}

TEST(StepDipSmokeTest, ASequenceOfRisesAndAReplayedTickFoldsAsDocumented) {
    constexpr std::int64_t k_t = 20;
    WorldPresentation p;
    p = stepWith(p, tickAt(k_t - 1), tickAt(k_t), 120.0 * mm);
    AgentPresentation const after_t = presentationOf(p, k_id);
    EXPECT_QUANTITY_EQ(std::min(120.0 * mm, cap()), after_t.step_dip);

    for (std::int64_t i = k_t + 1; i < k_t + 5; ++i) {
        p = stepWith(p, tickAt(i - 1), tickAt(i), 0.0 * mm);
    }
    p = stepWith(p, tickAt(k_t + 4), tickAt(k_t + 5), 80.0 * mm);
    AgentPresentation const after_t5 = presentationOf(p, k_id);
    EXPECT_QUANTITY_EQ(std::min(stepDipAt(after_t, tickAt(k_t + 5)) + 80.0 * mm, cap()),
                       stepDipAt(after_t5, tickAt(k_t + 5)));

    p = stepWith(p, tickAt(k_t + 4), tickAt(k_t + 5), 80.0 * mm);
    AgentPresentation const replayed = presentationOf(p, k_id);
    EXPECT_QUANTITY_EQ(after_t5.step_dip, replayed.step_dip);
    EXPECT_EQ(after_t5.step_dip_at, replayed.step_dip_at);
}

}  // namespace
}  // namespace unbound
