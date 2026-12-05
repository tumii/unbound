/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/flag_announcement.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// flagAnnouncementFor's own Doxygen: the viewer-independent feed-line text and the tone for each
// of the three flag event kinds, split by whose flag it is (own/enemy/neutral), the agent-0
// timed-return special case, and nullopt for every other MatchEventKind. announcementAlpha's
// hold/fade/clamp shape.
namespace unbound::ui {
namespace {

MatchEventData makeEvent(MatchEventKind kind, std::uint64_t subject_agent,
                         std::uint8_t winner_team) {
    MatchEventData event;
    event.kind = kind;
    event.round_index = 4;
    event.subject_agent = subject_agent;
    event.other_agent = 0;
    event.winner_team = winner_team;
    return event;
}

// Concatenates every segment's own text, exactly what the feed line draws left-to-right --
// FlagAnnouncement's own doc pins this concatenation, not any one segment's text alone.
std::string concatText(FlagAnnouncement const& announcement) {
    std::string text;
    for (TextSegment const& segment : announcement.segments) text += segment.text;
    return text;
}

// -- k_flag_taken --------------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, TakenOwnEnemyNeutralAndSpectatorTexts) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_taken, 7, 2);

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "the flag was taken by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "the flag was taken by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "the flag was taken by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "the flag was taken by guy");
    EXPECT_EQ(spectator->tone, AnnouncementTone::k_neutral);
}

// -- k_flag_returned -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, ReturnedOwnEnemyNeutralAndSpectatorTexts) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_returned, 7, 2);

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "the flag was returned by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "the flag was returned by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "the flag was returned by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "the flag was returned by guy");
}

// detail == 1 (the return timer) drops the " by <name>" suffix, own/enemy/neutral alike.
TEST(FlagAnnouncementForTest, TimedReturnDropsTheBySuffix) {
    MatchEventData event = makeEvent(MatchEventKind::k_flag_returned, 0, 2);
    event.detail = 1;

    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 2, "guy")), "the flag was returned");
    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 1, "guy")), "the flag was returned");
    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 0, "guy")), "the flag was returned");
}

// -- wording by detail ------------------------------------------------------------------------

std::optional<FlagAnnouncement> announce(MatchEventKind kind, std::uint64_t subject,
                                         std::uint8_t detail) {
    MatchEventData event = makeEvent(kind, subject, 2);
    event.detail = detail;
    return flagAnnouncementFor(event, 1, "guy");
}

bool hasNameSegment(FlagAnnouncement const& a, std::uint64_t subject) {
    for (TextSegment const& segment : a.segments) {
        if (segment.text == "guy" && segment.agent == subject) return true;
    }
    return false;
}

// taken: detail 0 taken, 1 picked up, 2 caught, anything else as 0; always named.
TEST(FlagAnnouncementForTest, TakenWordsTakenPickedUpCaughtByDetail) {
    struct Case {
        std::uint8_t detail;
        std::string text;
    };
    for (Case const& c :
         {Case{0, "the flag was taken by guy"}, Case{1, "the flag was picked up by guy"},
          Case{2, "the flag was caught by guy"}, Case{7, "the flag was taken by guy"}}) {
        std::optional<FlagAnnouncement> const a =
            announce(MatchEventKind::k_flag_taken, 7, c.detail);
        ASSERT_TRUE(a.has_value()) << int{c.detail};
        EXPECT_EQ(concatText(*a), c.text);
        EXPECT_TRUE(hasNameSegment(*a, 7)) << int{c.detail};
    }
}

// returned: detail 0 (and unknown) returned, 2 intercepted, named for subject 0 and non-0 alike;
// detail 1 the timer, unnamed.
TEST(FlagAnnouncementForTest, ReturnedWordsReturnedInterceptedOrTimerByDetailForEverySubject) {
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{7}}) {
        struct Case {
            std::uint8_t detail;
            std::string text;
        };
        for (Case const& c :
             {Case{0, "the flag was returned by guy"}, Case{2, "the flag was intercepted by guy"},
              Case{7, "the flag was returned by guy"}}) {
            std::optional<FlagAnnouncement> const a =
                announce(MatchEventKind::k_flag_returned, subject, c.detail);
            ASSERT_TRUE(a.has_value()) << subject << " " << int{c.detail};
            EXPECT_EQ(concatText(*a), c.text) << subject;
            EXPECT_TRUE(hasNameSegment(*a, subject)) << subject << " " << int{c.detail};
        }
        std::optional<FlagAnnouncement> const timed =
            announce(MatchEventKind::k_flag_returned, subject, 1);
        ASSERT_TRUE(timed.has_value()) << subject;
        EXPECT_EQ(concatText(*timed), "the flag was returned") << subject;
        EXPECT_FALSE(hasNameSegment(*timed, subject)) << subject;
    }
}

// -- k_flag_captured -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, CapturedOwnEnemyNeutralAndSpectatorTexts) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_captured, 7, 2);

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "the flag was captured by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "the flag was captured by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "the flag was captured by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "the flag was captured by guy");
}

// -- name segment agent id ---------------------------------------------------------------------

// the acting player's name is its OWN segment, carrying
// event.subject_agent -- what lets the HUD draw it in that player's own roster colour instead of
// the line's tone colour. True for all three flag kinds, regardless of viewer relation.
TEST(FlagAnnouncementForTest, NameSegmentCarriesTheEventsSubjectAgentId) {
    for (MatchEventKind kind : {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
                                MatchEventKind::k_flag_captured}) {
        MatchEventData const event = makeEvent(kind, /*subject_agent=*/7, /*winner_team=*/2);
        std::optional<FlagAnnouncement> const announcement = flagAnnouncementFor(event, 2, "guy");
        ASSERT_TRUE(announcement.has_value()) << static_cast<int>(kind);

        bool name_segment_seen = false;
        for (TextSegment const& segment : announcement->segments) {
            if (segment.agent == 0) continue;
            EXPECT_EQ(segment.agent, 7u) << static_cast<int>(kind);
            EXPECT_EQ(segment.text, "guy") << static_cast<int>(kind);
            name_segment_seen = true;
        }
        EXPECT_TRUE(name_segment_seen)
            << "no name segment at all for kind " << static_cast<int>(kind);
    }
}

// -- segment structure -------------------------------------------------------------------------

// The documented segment order: "the ", flagWordSegment(winner_team), the verb run, the name
// segment -- identical for every viewer relation, with the flag word the shared constructor's.
TEST(FlagAnnouncementForTest, SegmentsAreTheFlagWordThenVerbThenNameForEveryViewer) {
    for (MatchEventKind kind : {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
                                MatchEventKind::k_flag_captured}) {
        for (std::uint8_t winner : {std::uint8_t{1}, std::uint8_t{2}}) {
            MatchEventData const event = makeEvent(kind, 7, winner);
            for (std::uint8_t viewer : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{0},
                                        static_cast<std::uint8_t>(k_spectator_team)}) {
                std::optional<FlagAnnouncement> const a = flagAnnouncementFor(event, viewer, "guy");
                ASSERT_TRUE(a.has_value());
                ASSERT_EQ(a->segments.size(), 4u);
                EXPECT_EQ(a->segments[0].text, "the ");
                EXPECT_EQ(a->segments[0].agent, 0u);
                TextSegment const expected = flagWordSegment(winner);
                EXPECT_EQ(a->segments[1].text, expected.text);
                EXPECT_EQ(a->segments[1].agent, expected.agent);
                EXPECT_EQ(a->segments[1].tint, expected.tint);
                EXPECT_EQ(a->segments[1].tint_value, expected.tint_value);
                EXPECT_EQ(a->segments[2].agent, 0u);
                EXPECT_EQ(a->segments[3].text, "guy");
                EXPECT_EQ(a->segments[3].agent, 7u);
            }
        }
    }
}

// A timed return (detail == 1) has no name segment at all, not an empty one.
TEST(FlagAnnouncementForTest, TimedReturnHasNoNameSegment) {
    MatchEventData event = makeEvent(MatchEventKind::k_flag_returned, 0, 2);
    event.detail = 1;
    std::optional<FlagAnnouncement> const a = flagAnnouncementFor(event, 2, "guy");
    ASSERT_TRUE(a.has_value());
    ASSERT_EQ(a->segments.size(), 3u);
    EXPECT_EQ(a->segments[1].tint, SegmentTint::k_team);
    for (TextSegment const& segment : a->segments) {
        EXPECT_EQ(segment.text.find("guy"), std::string::npos);
    }
}

// Taken and captured keep the name segment even with subject_agent == 0 (carrying agent 0).
TEST(FlagAnnouncementForTest, TakenAndCapturedKeepTheNameSegmentForAgentZero) {
    for (MatchEventKind kind : {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_captured}) {
        std::optional<FlagAnnouncement> const a =
            flagAnnouncementFor(makeEvent(kind, 0, 2), 1, "guy");
        ASSERT_TRUE(a.has_value());
        ASSERT_EQ(a->segments.size(), 4u);
        EXPECT_EQ(a->segments.back().text, "guy");
        EXPECT_EQ(a->segments.back().agent, 0u);
    }
}

// Spectator tone for returned/captured (the per-kind tests above assert it for taken only).
TEST(FlagAnnouncementForTest, SpectatorToneIsNeutralForEveryFlagKind) {
    for (MatchEventKind kind : {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
                                MatchEventKind::k_flag_captured}) {
        std::optional<FlagAnnouncement> const a =
            flagAnnouncementFor(makeEvent(kind, 7, 2), k_spectator_team, "guy");
        ASSERT_TRUE(a.has_value());
        EXPECT_EQ(a->tone, AnnouncementTone::k_neutral);
    }
}

// -- every other kind -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, EveryNonFlagKindReturnsNullopt) {
    for (MatchEventKind kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_round_end, MatchEventKind::k_match_end,
          MatchEventKind::k_up_next, MatchEventKind::k_elimination, MatchEventKind::k_kill,
          MatchEventKind::k_flag_dropped, MatchEventKind::k_player_joined,
          MatchEventKind::k_player_left, MatchEventKind::k_team_joined}) {
        MatchEventData const event = makeEvent(kind, 7, 2);
        EXPECT_FALSE(flagAnnouncementFor(event, 2, "guy").has_value()) << static_cast<int>(kind);
    }
}

// -- announcementAlpha -----------------------------------------------------------------------

TEST(AnnouncementAlphaTest, HoldsAtOneThenFadesLinearlyToZeroAndClampsNegativeAgeToOne) {
    EXPECT_DOUBLE_EQ(announcementAlpha(0.0), 1.0);
    EXPECT_DOUBLE_EQ(announcementAlpha(k_announce_hold_s), 1.0);
    EXPECT_DOUBLE_EQ(announcementAlpha(k_announce_hold_s + k_announce_fade_s / 2.0), 0.5);
    EXPECT_DOUBLE_EQ(announcementAlpha(k_announce_hold_s + k_announce_fade_s), 0.0);
    EXPECT_DOUBLE_EQ(announcementAlpha(10.0), 0.0);
    EXPECT_DOUBLE_EQ(announcementAlpha(-1.0), 1.0);
}

}  // namespace
}  // namespace unbound::ui
