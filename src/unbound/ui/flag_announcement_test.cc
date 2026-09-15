#include "src/unbound/ui/flag_announcement.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/match_event.hpp"

// flagAnnouncementFor's own Doxygen: the exact feed-line text and tone for each of the three flag
// event kinds, split by whose flag it is (own/enemy/neutral), the agent-0 timed-return special
// case, and nullopt for every other MatchEventKind. announcementAlpha's hold/fade/clamp shape.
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

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy", "red");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "your flag was taken by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy", "red");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "enemy flag was taken by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy", "red");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "red flag was taken by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy", "red");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "red flag was taken by guy");
    EXPECT_EQ(spectator->tone, AnnouncementTone::k_neutral);
}

// -- k_flag_returned -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, ReturnedOwnEnemyNeutralAndSpectatorTexts) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_returned, 7, 2);

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy", "red");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "your flag was returned by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy", "red");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "enemy flag was returned by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy", "red");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "red flag was returned by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy", "red");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "red flag was returned by guy");
}

// subject_agent == 0 (a timed return, no credited agent) drops the " by <name>" suffix, own/
// enemy/neutral alike.
TEST(FlagAnnouncementForTest, ReturnedWithNoSubjectAgentDropsTheBySuffix) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_returned, 0, 2);

    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 2, "guy", "red")), "your flag was returned");
    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 1, "guy", "red")), "enemy flag was returned");
    EXPECT_EQ(concatText(*flagAnnouncementFor(event, 0, "guy", "red")), "red flag was returned");
}

// -- k_flag_captured -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, CapturedOwnEnemyNeutralAndSpectatorTexts) {
    MatchEventData const event = makeEvent(MatchEventKind::k_flag_captured, 7, 2);

    std::optional<FlagAnnouncement> const own = flagAnnouncementFor(event, 2, "guy", "red");
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "your flag was captured by guy");
    EXPECT_EQ(own->tone, AnnouncementTone::k_bad);

    std::optional<FlagAnnouncement> const enemy = flagAnnouncementFor(event, 1, "guy", "red");
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "enemy flag was captured by guy");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_good);

    std::optional<FlagAnnouncement> const neutral = flagAnnouncementFor(event, 0, "guy", "red");
    ASSERT_TRUE(neutral.has_value());
    EXPECT_EQ(concatText(*neutral), "red flag was captured by guy");
    EXPECT_EQ(neutral->tone, AnnouncementTone::k_neutral);

    std::optional<FlagAnnouncement> const spectator =
        flagAnnouncementFor(event, k_spectator_team, "guy", "red");
    ASSERT_TRUE(spectator.has_value());
    EXPECT_EQ(concatText(*spectator), "red flag was captured by guy");
}

// -- name segment agent id ---------------------------------------------------------------------

// PLAN-scoreboard-event-log: the acting player's name is its OWN segment, carrying
// event.subject_agent -- what lets the HUD draw it in that player's own roster colour instead of
// the line's tone colour. True for all three flag kinds, regardless of viewer relation.
TEST(FlagAnnouncementForTest, NameSegmentCarriesTheEventsSubjectAgentId) {
    for (MatchEventKind kind : {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
                                MatchEventKind::k_flag_captured}) {
        MatchEventData const event = makeEvent(kind, /*subject_agent=*/7, /*winner_team=*/2);
        std::optional<FlagAnnouncement> const announcement =
            flagAnnouncementFor(event, 2, "guy", "red");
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

// -- every other kind -------------------------------------------------------------------------

TEST(FlagAnnouncementForTest, EveryNonFlagKindReturnsNullopt) {
    for (MatchEventKind kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_round_end, MatchEventKind::k_match_end,
          MatchEventKind::k_up_next, MatchEventKind::k_elimination}) {
        MatchEventData const event = makeEvent(kind, 7, 2);
        EXPECT_FALSE(flagAnnouncementFor(event, 2, "guy", "red").has_value())
            << static_cast<int>(kind);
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
