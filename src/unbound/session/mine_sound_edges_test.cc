/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/mine_sound_edges.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// MineSoundEdges: a rising-edge detector over mine deployables' own
// mine_armed/mine_alert flags. Every case below is drawn from the class's own doc comment
// (session/mine_sound_edges.hpp), never from how it happens to be implemented.
namespace unbound {
namespace {

DeployableState makeMineDeployable(std::uint64_t id, double x_mm) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.kind = DeployableKind::k_mine;
    d.live.center = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 0 * mm};
    return d;
}

TEST(MineSoundEdgesTest, FirstSightUnarmedAndNotAlertYieldsNothing) {
    MineSoundEdges edges;
    DeployableState const mine = makeMineDeployable(1, 0.0);
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(0));
    EXPECT_TRUE(cues.empty());
}

TEST(MineSoundEdgesTest, ArmedRiseYieldsOneArmedCueNamingTheMinesIdAndPosition) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(5, 1000.0);
    (void)edges.update({mine}, tickFromNanos(0));  // first sight, unarmed: establishes the baseline

    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(3'000'000'000);
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(3'000'000'000));

    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].id, 5u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_armed);
    EXPECT_QUANTITY_EQ(mine.live.center.x, cues[0].position.x);
    EXPECT_QUANTITY_EQ(mine.live.center.y, cues[0].position.y);
    EXPECT_QUANTITY_EQ(mine.live.center.z, cues[0].position.z);
}

TEST(MineSoundEdgesTest, AlertRiseYieldsOneAlertCue) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(5, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(0);
    (void)edges.update({mine}, tickFromNanos(0));  // first sight, already armed at `now`:
                                                   // consumes the arm cue, not under test here

    mine.live.mine_alert = true;
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(500'000'000));

    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].id, 5u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_alert);
}

// A held state -- both flags already true from a call whose OWN first sight raised neither cue --
// yields nothing on a later call that changes nothing.
TEST(MineSoundEdgesTest, HeldStateAcrossCallsYieldsNothing) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(5, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(1'000'000'000);  // long before the first `now` below
    mine.live.mine_alert = true;
    (void)edges.update({mine},
                       tickFromNanos(2'000'000'000));  // first sight: armed_at != now (no armed
                                                       // cue); alert cue fires here, ignored

    std::vector<MineSoundCueOut> const cues =
        edges.update({mine}, tickFromNanos(2'100'000'000));  // nothing changed
    EXPECT_TRUE(cues.empty());
}

// First sight of a mine already armed well before this detector started watching yields no armed
// cue -- what keeps a client that joins mid-match from replaying every already-armed mine's beep.
TEST(MineSoundEdgesTest, FirstSightAlreadyArmedLongAgoYieldsNoArmedCue) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(9, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(1'000'000'000);
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(9'000'000'000));
    EXPECT_TRUE(cues.empty());
}

// The other edge of the same rule: first sight of a mine that armed on the EXACT tick this
// detector first observed it still beeps once.
TEST(MineSoundEdgesTest, FirstSightArmedExactlyAtNowYieldsOneArmedCue) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(9, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(4'000'000'000);
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(4'000'000'000));
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_armed);
}

// Unlike the armed rule, a first-sight alert always beeps, regardless of how long ago the mine
// itself armed -- "a joined client that first sees a mine already mid-alert still gets the double
// beep".
TEST(MineSoundEdgesTest, FirstSightAlertYieldsOneAlertCueUnconditionally) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(9, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(1'000'000'000);  // long ago: no armed cue
    mine.live.mine_alert = true;
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(9'000'000'000));
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_alert);
}

// An id absent from one call and present again later is treated as never seen before, not as a
// held state -- even though nothing about the mine's own fields changed across the gap.
TEST(MineSoundEdgesTest, DisappearanceThenReappearanceIsTreatedAsFirstSightNotHeldState) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(3, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(1'000'000'000);
    mine.live.mine_alert = true;
    (void)edges.update({mine},
                       tickFromNanos(5'000'000'000));  // establishes "seen" (armed_at != now, so
                                                       // no armed cue; the alert cue here is
                                                       // ignored)
    (void)edges.update({}, tickFromNanos(6'000'000'000));  // the mine vanishes: forgotten

    // Reappears with the SAME unchanged fields: a genuine held state would yield nothing, but a
    // forgotten id is first sight again, so the unconditional first-sight alert cue fires once
    // more.
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(7'000'000'000));
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_alert);
}

TEST(MineSoundEdgesTest, NonMineDeployablesAreIgnoredEvenWithBothFlagsSet) {
    MineSoundEdges edges;
    DeployableState box;
    box.spawn.id = 1;
    box.spawn.kind = DeployableKind::k_box;
    box.live.mine_armed = true;
    box.live.mine_armed_at = tickFromNanos(0);
    box.live.mine_alert = true;
    std::vector<MineSoundCueOut> const cues = edges.update({box}, tickFromNanos(0));
    EXPECT_TRUE(cues.empty());
}

TEST(MineSoundEdgesTest, TwoMinesAreTrackedIndependently) {
    MineSoundEdges edges;
    DeployableState mine_a = makeMineDeployable(1, 0.0);
    DeployableState mine_b = makeMineDeployable(2, 1000.0);
    (void)edges.update({mine_a, mine_b}, tickFromNanos(0));  // both first sight, unarmed

    mine_a.live.mine_armed = true;
    mine_a.live.mine_armed_at = tickFromNanos(1'000'000'000);
    // mine_b stays unarmed.
    std::vector<MineSoundCueOut> const cues =
        edges.update({mine_a, mine_b}, tickFromNanos(1'000'000'000));
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].id, 1u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_armed);
}

TEST(MineSoundEdgesTest, ResetForgetsTrackedMinesSoTheNextUpdateIsFirstSightAgain) {
    MineSoundEdges edges;
    DeployableState mine = makeMineDeployable(2, 0.0);
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(1'000'000'000);
    mine.live.mine_alert = true;
    (void)edges.update({mine}, tickFromNanos(5'000'000'000));  // establishes "seen"

    edges.reset();

    // Immediately after reset, the SAME unchanged mine is first sight again: the unconditional
    // first-sight alert cue fires even though nothing about the mine changed.
    std::vector<MineSoundCueOut> const cues = edges.update({mine}, tickFromNanos(5'000'000'000));
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].cue, MineSoundCue::k_alert);
}

}  // namespace
}  // namespace unbound
