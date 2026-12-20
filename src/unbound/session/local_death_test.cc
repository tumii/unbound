/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_death.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// local_death.hpp: the session threads' death count and cause,
// the pending suicide request, and the kill-cam a death starts.
namespace unbound::app {
namespace {

constexpr std::uint64_t k_me = 7;
constexpr std::uint64_t k_other = 9;

MatchEventData kill(std::uint64_t victim, std::uint64_t killer) {
    MatchEventData e;
    e.kind = MatchEventKind::k_kill;
    e.subject_agent = victim;
    e.other_agent = killer;
    return e;
}

NanosecondI64 ms(std::int64_t v) { return NanosecondI64{v * 1'000'000 * ns}; }

// --- LocalDeathTracker::observe -------------------------------------------------------------

TEST(LocalDeathTrackerTest, EachLocalKillCountsOnceWithItsCause) {
    LocalDeathTracker t;
    EXPECT_EQ(t.observe(kill(k_me, k_other), k_me), DeathCause::k_killed);
    EXPECT_EQ(t.view.count, 1u);
    EXPECT_EQ(t.view.cause, DeathCause::k_killed);
    EXPECT_EQ(t.observe(kill(k_me, k_me), k_me), DeathCause::k_crater);
    EXPECT_EQ(t.view.count, 2u);
    EXPECT_EQ(t.view.cause, DeathCause::k_crater);
}

TEST(LocalDeathTrackerTest, OtherEventsChangeNothing) {
    LocalDeathTracker t;
    t.ego_suicide_requested = true;
    MatchEventData round = kill(k_me, k_other);
    round.kind = MatchEventKind::k_round_start;
    EXPECT_FALSE(t.observe(round, k_me).has_value());
    EXPECT_FALSE(t.observe(kill(k_other, k_me), k_me).has_value());
    EXPECT_EQ(t.view.count, 0u);
    EXPECT_TRUE(t.ego_suicide_requested);
}

TEST(LocalDeathTrackerTest, ARequestClassifiesExactlyOneSelfKillAsASuicide) {
    LocalDeathTracker t;
    t.ego_suicide_requested = true;
    EXPECT_EQ(t.observe(kill(k_me, k_me), k_me), DeathCause::k_suicide);
    EXPECT_FALSE(t.ego_suicide_requested);
    EXPECT_EQ(t.observe(kill(k_me, k_me), k_me), DeathCause::k_crater);
    EXPECT_EQ(t.view.count, 2u);
}

TEST(LocalDeathTrackerTest, AKillByAnotherAlsoConsumesTheRequest) {
    LocalDeathTracker t;
    t.ego_suicide_requested = true;
    EXPECT_EQ(t.observe(kill(k_me, k_other), k_me), DeathCause::k_killed);
    EXPECT_FALSE(t.ego_suicide_requested);
}

// --- LocalDeathTracker::observeBody ---------------------------------------------------------

TEST(LocalDeathTrackerBodyTest, AFreshBodyClearsTheRequest) {
    LocalDeathTracker t;
    t.observeBody(false);
    t.ego_suicide_requested = true;
    t.observeBody(true);
    EXPECT_FALSE(t.ego_suicide_requested);
    EXPECT_TRUE(t.had_body);
}

TEST(LocalDeathTrackerBodyTest, TheFirstCallWithABodyIsFresh) {
    LocalDeathTracker t;
    t.ego_suicide_requested = true;
    t.observeBody(true);
    EXPECT_FALSE(t.ego_suicide_requested);
}

TEST(LocalDeathTrackerBodyTest, APersistingOrDisappearingBodyKeepsTheRequest) {
    LocalDeathTracker t;
    t.observeBody(true);
    t.ego_suicide_requested = true;
    t.observeBody(true);
    EXPECT_TRUE(t.ego_suicide_requested);
    t.observeBody(false);
    EXPECT_TRUE(t.ego_suicide_requested);
    EXPECT_FALSE(t.had_body);
}

// A suicide answered by a held body: the held body is not a fresh life, its release is.
TEST(LocalDeathTrackerBodyTest, AHeldBodyKeepsTheRequestUntilItsRelease) {
    LocalDeathTracker t;
    t.observeBody(true);
    t.ego_suicide_requested = true;
    t.observeBody(false);  // dead, answered by a body held until release
    EXPECT_TRUE(t.ego_suicide_requested);
    t.observeBody(true);  // released
    EXPECT_FALSE(t.ego_suicide_requested);
}

TEST(LocalDeathTrackerBodyTest, TheKillBetweenStillConsumesTheRequest) {
    LocalDeathTracker t;
    t.observeBody(true);
    t.ego_suicide_requested = true;
    EXPECT_EQ(t.observe(kill(k_me, k_me), k_me), DeathCause::k_suicide);
    t.observeBody(false);
    EXPECT_FALSE(t.ego_suicide_requested);
    t.observeBody(true);
    EXPECT_FALSE(t.ego_suicide_requested);
}

// --- bodyStartsLife -------------------------------------------------------------------------

PlayerState body(bool hold_until_release, std::int64_t hold_ms) {
    PlayerState a;
    a.spawn.hold_until_release = hold_until_release;
    a.live.vitals.spawn_hold_remaining_ns = ms(hold_ms);
    return a;
}

TEST(BodyStartsLifeTest, ALiveBodyStartsALife) { EXPECT_TRUE(bodyStartsLife(body(false, 0))); }

TEST(BodyStartsLifeTest, ATimedHoldStartsALife) { EXPECT_TRUE(bodyStartsLife(body(false, 500))); }

TEST(BodyStartsLifeTest, ABodyHeldForReleaseDoesNot) {
    EXPECT_FALSE(bodyStartsLife(body(true, 500)));
}

TEST(BodyStartsLifeTest, TheReleaseFlagWithoutAHoldStartsALife) {
    EXPECT_TRUE(bodyStartsLife(body(true, 0)));
}

// --- pendingKillCamFor -----------------------------------------------------------------------

TEST(PendingKillCamForTest, AKillByAnotherFollowsTheKillerWithTheLeadAtTheHead) {
    NanosecondI64 const head = ms(12345);
    std::optional<PendingKillCam> const p =
        pendingKillCamFor(DeathCause::k_killed, kill(k_me, k_other), true, ms(3000), head);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->viewer_id, k_other);
    EXPECT_QUANTITY_EQ(p->death_time, head);
    EXPECT_QUANTITY_EQ(p->lead, killCamLead(ms(3000)));
    EXPECT_EQ(p->cause, DeathCause::k_killed);
}

TEST(PendingKillCamForTest, ACraterFollowsTheVictim) {
    std::optional<PendingKillCam> const p =
        pendingKillCamFor(DeathCause::k_crater, kill(k_me, k_me), true, ms(3000), ms(1));
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->viewer_id, k_me);
    EXPECT_EQ(p->cause, DeathCause::k_crater);
}

TEST(PendingKillCamForTest, CarriesTheKillsDetail) {
    MatchEventData by_other = kill(k_me, k_other);
    by_other.detail = k_kill_detail_melee;
    std::optional<PendingKillCam> const killed =
        pendingKillCamFor(DeathCause::k_killed, by_other, true, ms(3000), ms(1));
    ASSERT_TRUE(killed.has_value());
    EXPECT_EQ(killed->kill_detail, by_other.detail);

    MatchEventData crater = kill(k_me, k_me);
    crater.detail = k_kill_detail_environment;
    std::optional<PendingKillCam> const cratered =
        pendingKillCamFor(DeathCause::k_crater, crater, true, ms(3000), ms(1));
    ASSERT_TRUE(cratered.has_value());
    EXPECT_EQ(cratered->kill_detail, crater.detail);
}

TEST(PendingKillCamForTest, ASuicideStartsNone) {
    EXPECT_FALSE(pendingKillCamFor(DeathCause::k_suicide, kill(k_me, k_me), true, ms(3000), ms(1))
                     .has_value());
}

TEST(PendingKillCamForTest, NoneWithTheSettingOff) {
    for (DeathCause const c : {DeathCause::k_killed, DeathCause::k_crater}) {
        EXPECT_FALSE(pendingKillCamFor(c, kill(k_me, k_other), false, ms(3000), ms(1)).has_value());
    }
}

TEST(PendingKillCamForTest, NoneWithoutALead) {
    for (NanosecondI64 const delay : {ms(0), k_killcam_lead_respawn_margin_ns}) {
        EXPECT_FALSE(
            pendingKillCamFor(DeathCause::k_killed, kill(k_me, k_other), true, delay, ms(1))
                .has_value());
    }
    EXPECT_TRUE(pendingKillCamFor(DeathCause::k_killed, kill(k_me, k_other), true,
                                  k_killcam_lead_respawn_margin_ns + ms(1), ms(1))
                    .has_value());
}

}  // namespace
}  // namespace unbound::app
