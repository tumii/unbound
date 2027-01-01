/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/event_log.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// event_log.hpp's own Doxygen: eventLogLineFor's segment shapes per MatchEventKind and detail
// (names, glyphs, fixed words, the bonus figures in front, the end glyph), its tones per viewer
// relation, flagTagSegment's text and tint, killWeaponName's mapping, eventLogAlpha's hold/fade
// shape, and a zone flag's name and tones.
namespace unbound::ui {
namespace {

using render::FeedGlyph;
using render::SpeedUnit;

constexpr std::uint64_t k_victim = 9;
constexpr std::uint64_t k_killer = 4;
constexpr std::uint8_t k_victim_team = 2;
constexpr std::uint8_t k_killer_team = 1;

MatchEventData makeEvent(MatchEventKind kind, std::uint64_t subject_agent,
                         std::uint64_t other_agent, std::uint8_t winner_team,
                         std::uint8_t detail = 0, std::int32_t value = 0,
                         std::int32_t distance_mm = 0) {
    MatchEventData event;
    event.kind = kind;
    event.subject_agent = subject_agent;
    event.other_agent = other_agent;
    event.winner_team = winner_team;
    event.detail = detail;
    event.value = value;
    event.distance_mm = distance_mm;
    return event;
}

EventActors const k_kill_actors{"victim", "killer", k_victim_team, k_killer_team, ""};

EventLogLine lineFor(MatchEventData const& event, EventActors const& actors = k_kill_actors,
                     std::uint64_t viewer_agent = 0, std::uint8_t viewer_team = 0,
                     SpeedUnit unit = SpeedUnit::k_kmh) {
    std::optional<EventLogLine> const line =
        eventLogLineFor(event, viewer_agent, viewer_team, actors, unit);
    EXPECT_TRUE(line.has_value());
    return line.value_or(EventLogLine{});
}

std::string concatText(EventLogLine const& line) {
    std::string text;
    for (TextSegment const& segment : line.segments) text += segment.text;
    return text;
}

// One expected segment: text, agent, tint, tint value, glyph.
struct Seg {
    std::string text;
    std::uint64_t agent = 0;
    SegmentTint tint = SegmentTint::k_none;
    std::uint8_t tint_value = 0;
    FeedGlyph glyph = FeedGlyph::k_none;
};

Seg name(std::string text, std::uint64_t agent) { return Seg{std::move(text), agent}; }
Seg text(std::string t) { return Seg{std::move(t)}; }
Seg glyph(FeedGlyph g, SegmentTint tint = SegmentTint::k_none, std::uint8_t value = 0) {
    return Seg{"", 0, tint, value, g};
}
Seg flagTag(std::uint8_t team) {
    TextSegment const tag = flagTagSegment(team);
    return Seg{tag.text, 0, SegmentTint::k_team, team};
}
Seg flagGlyph(std::uint8_t team) { return glyph(FeedGlyph::k_flag, SegmentTint::k_team, team); }

void expectSegments(EventLogLine const& line, std::vector<Seg> const& expected) {
    ASSERT_EQ(line.segments.size(), expected.size()) << concatText(line);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        TextSegment const& got = line.segments[i];
        Seg const& want = expected[i];
        EXPECT_EQ(got.text, want.text) << "segment " << i;
        EXPECT_EQ(got.agent, want.agent) << "segment " << i;
        EXPECT_EQ(got.glyph, want.glyph) << "segment " << i;
        EXPECT_EQ(got.tint, want.tint) << "segment " << i;
        if (want.tint != SegmentTint::k_none) {
            EXPECT_EQ(got.tint_value, want.tint_value) << "segment " << i;
        }
    }
}

// The weapon kill's body after its bonus: [other] " " shaft " TAG " head " " [subject] skull.
std::vector<Seg> weaponKillBody(std::uint8_t detail, SegmentTint tint) {
    return {name("killer", k_killer),
            text(" "),
            glyph(FeedGlyph::k_arrow_shaft, tint, detail),
            Seg{" " + std::string(killWeaponName(detail)) + " ", 0, tint, detail},
            glyph(FeedGlyph::k_arrow_head, tint, detail),
            text(" "),
            name("victim", k_victim),
            glyph(FeedGlyph::k_skull)};
}

std::vector<Seg> withBonus(std::string bonus, std::vector<Seg> body) {
    body.insert(body.begin(), text(std::move(bonus)));
    return body;
}

std::string speedText(std::int32_t value, SpeedUnit unit) {
    return std::to_string(static_cast<long long>(
               std::llround(render::speedInUnit(static_cast<double>(value), unit)))) +
           " " + std::string(render::speedUnitCaption(unit));
}

// The documented metre count for `distance_mm`.
long long metres(std::int32_t distance_mm) {
    return std::llround(static_cast<double>(distance_mm) / 1000.0);
}

constexpr auto k_disc = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s);

// -- killWeaponName -----------------------------------------------------------------------------

TEST(KillWeaponNameTest, MeleeEnvironmentAndEveryWeapon) {
    EXPECT_EQ(killWeaponName(k_kill_detail_melee), "melee");
    EXPECT_EQ(killWeaponName(k_kill_detail_environment), "the world");
    for (std::uint8_t detail = 0; detail < toUnderlying(weapon::WeaponType::k_count); ++detail) {
        EXPECT_EQ(killWeaponName(detail),
                  weapon::displayName(static_cast<weapon::WeaponType>(detail)));
    }
}

// -- flagTagSegment -------------------------------------------------------------------------------

TEST(FlagTagSegmentTest, IsTheUpperCasedTeamNameInBracketsTintedByTeamWithNoAgentOrGlyph) {
    for (std::uint8_t const team :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}, k_spectator_team}) {
        std::string upper = teamDisplayName(team);
        for (char& c : upper) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        TextSegment const tag = flagTagSegment(team);
        EXPECT_EQ(tag.text, "[" + upper + " FLAG]") << int{team};
        EXPECT_EQ(tag.agent, 0u);
        EXPECT_EQ(tag.tint, SegmentTint::k_team);
        EXPECT_EQ(tag.tint_value, team);
        EXPECT_EQ(tag.glyph, FeedGlyph::k_none);
    }
}

// -- k_kill: weapon, melee and other bytes
// ---------------------------------------------------------

TEST(EventLogLineForTest, EveryWeaponByteTintsItsTagAndBothArrowHalves) {
    for (std::uint8_t detail = 0; detail < toUnderlying(weapon::WeaponType::k_count); ++detail) {
        SCOPED_TRACE(static_cast<int>(detail));
        expectSegments(lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, detail)),
                       weaponKillBody(detail, SegmentTint::k_weapon));
    }
}

TEST(EventLogLineForTest, MeleeDetailReadsMeleeUntinted) {
    EventLogLine const line =
        lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_melee));
    expectSegments(line, weaponKillBody(k_kill_detail_melee, SegmentTint::k_none));
    ASSERT_EQ(line.segments.size(), 8u);
    EXPECT_EQ(line.segments[3].text, " melee ");
}

TEST(EventLogLineForTest, AByteOutsideTheWeaponTableReadsTheWorldUntinted) {
    auto const past = static_cast<std::uint8_t>(toUnderlying(weapon::WeaponType::k_count));
    ASSERT_NE(past, k_kill_detail_melee);
    EventLogLine const line =
        lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, past));
    expectSegments(line, weaponKillBody(past, SegmentTint::k_none));
    ASSERT_EQ(line.segments.size(), 8u);
    EXPECT_EQ(line.segments[3].text, " the world ");
}

// -- k_kill: the midair bonus ---------------------------------------------------------------------

TEST(EventLogLineForTest, NonMidairKillHasNoBonusEvenWithADistance) {
    expectSegments(lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_disc, 0,
                                     /*distance_mm=*/50'000)),
                   weaponKillBody(k_disc, SegmentTint::k_weapon));
}

// The acceptance examples: 83 600 mm is 84 m; 400 mm and 0 mm show no figure; 0.5 m rounds up;
// a distance near the int32 limit still reads its whole metre count.
TEST(EventLogLineForTest, MidairBonusAcceptanceExamples) {
    auto const first = [](std::int32_t d) {
        EventLogLine const line = lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1,
                                                    k_disc, k_kill_value_midair, d));
        return line.segments.empty() ? std::string() : line.segments.front().text;
    };
    EXPECT_EQ(first(83'600), "(midair 84 m) ");
    EXPECT_EQ(first(400), "(midair) ");
    EXPECT_EQ(first(0), "(midair) ");
    EXPECT_EQ(first(499), "(midair) ");
    EXPECT_EQ(first(500), "(midair 1 m) ");
    EXPECT_EQ(first(1'499), "(midair 1 m) ");
    EXPECT_EQ(first(1'500), "(midair 2 m) ");
    EXPECT_EQ(first(2'000'000'000), "(midair 2000000 m) ");
}

TEST(EventLogLineForTest, MidairMeleeKillsCarryTheBonusToo) {
    for (std::uint8_t const detail :
         {static_cast<std::uint8_t>(weapon::WeaponType::k_sword), k_kill_detail_melee}) {
        SCOPED_TRACE(static_cast<int>(detail));
        SegmentTint const tint =
            detail == k_kill_detail_melee ? SegmentTint::k_none : SegmentTint::k_weapon;
        expectSegments(lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, detail,
                                         k_kill_value_midair, 12'000)),
                       withBonus("(midair 12 m) ", weaponKillBody(detail, tint)));
    }
}

// -- k_kill: collision, crater, self-kills ------------------------------------------------------

TEST(EventLogLineForTest, CollisionKillIsAnUntintedRamArrowAndIgnoresMidair) {
    std::vector<Seg> const ram = {name("killer", k_killer),        text(" "),
                                  glyph(FeedGlyph::k_arrow_shaft), text(" ram "),
                                  glyph(FeedGlyph::k_arrow_head),  text(" "),
                                  name("victim", k_victim),        glyph(FeedGlyph::k_skull)};
    expectSegments(
        lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_collision)),
        ram);
    expectSegments(lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1,
                                     k_kill_detail_collision, k_kill_value_midair, 30'000)),
                   ram);
}

TEST(EventLogLineForTest, CraterIsSubjectCrateredSkullForSelfAndDistinctAgents) {
    std::vector<Seg> const crater = {name("victim", k_victim), text(" cratered"),
                                     glyph(FeedGlyph::k_skull)};
    expectSegments(
        lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_kill_detail_crater)),
        crater);
    expectSegments(
        lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_crater)),
        crater);
    expectSegments(lineFor(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1,
                                     k_kill_detail_crater, k_kill_value_midair, 9'000)),
                   crater);
}

TEST(EventLogLineForTest, AnOwnRoundOrBlastReadsBlewThemselvesUp) {
    std::vector<Seg> const blew = {name("victim", k_victim), text(" blew themselves up"),
                                   glyph(FeedGlyph::k_skull)};
    for (MatchEventData const& event :
         {makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_disc),
          makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_disc, k_kill_value_midair,
                    20'000)}) {
        expectSegments(lineFor(event), blew);
    }
}

TEST(EventLogLineForTest, TheSuicideKeyAndOtherSelfKillsReadKedOut) {
    std::vector<Seg> const ked_out = {name("victim", k_victim), text(" k'ed out"),
                                      glyph(FeedGlyph::k_skull)};
    for (MatchEventData const& event :
         {makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_kill_detail_environment),
          makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_kill_detail_collision),
          makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_kill_detail_melee),
          makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_environment),
          makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_environment,
                    k_kill_value_midair, 20'000)}) {
        SCOPED_TRACE(static_cast<int>(event.detail));
        expectSegments(lineFor(event), ked_out);
    }
}

// -- k_kill: tones ------------------------------------------------------------------------------

TEST(EventLogLineForTest, KillToneByViewerRelation) {
    struct Case {
        std::uint64_t viewer_agent;
        std::uint8_t viewer_team;
        AnnouncementTone tone;
    };
    for (std::uint8_t const detail : {k_disc, k_kill_detail_melee, k_kill_detail_collision}) {
        MatchEventData const event =
            makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, detail);
        for (Case const& c :
             {Case{k_killer, 0, AnnouncementTone::k_good},
              Case{77, k_killer_team, AnnouncementTone::k_good},
              Case{77, k_victim_team, AnnouncementTone::k_bad},
              Case{k_victim, k_victim_team, AnnouncementTone::k_bad},
              Case{77, 3, AnnouncementTone::k_neutral}, Case{77, 0, AnnouncementTone::k_neutral}}) {
            EXPECT_EQ(lineFor(event, k_kill_actors, c.viewer_agent, c.viewer_team).tone, c.tone)
                << int{detail} << " " << c.viewer_agent << "/" << int{c.viewer_team};
        }
    }
}

// Team 0 (unnumbered) never matches a team relation, even when both actors are on team 0.
TEST(EventLogLineForTest, KillToneOnTeamZeroIgnoresTeamRelation) {
    EventActors const teamless{"victim", "killer", 0, 0, ""};
    MatchEventData const event = makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 0, k_disc);
    EXPECT_EQ(lineFor(event, teamless, 77, 0).tone, AnnouncementTone::k_neutral);
    EXPECT_EQ(lineFor(event, teamless, k_killer, 0).tone, AnnouncementTone::k_good);
}

TEST(EventLogLineForTest, SelfKillToneIsBadOnlyForTheVictimsNumberedTeam) {
    for (MatchEventData const& event :
         {makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_disc),
          makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, k_kill_detail_crater),
          makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_environment)}) {
        SCOPED_TRACE(static_cast<int>(event.detail));
        EXPECT_EQ(lineFor(event, k_kill_actors, 77, k_victim_team).tone, AnnouncementTone::k_bad);
        EXPECT_EQ(lineFor(event, k_kill_actors, 77, k_killer_team).tone,
                  AnnouncementTone::k_neutral);
        EXPECT_EQ(lineFor(event, k_kill_actors, 77, 3).tone, AnnouncementTone::k_neutral);
        EXPECT_EQ(lineFor(event, k_kill_actors, 77, 0).tone, AnnouncementTone::k_neutral);
    }
}

// A crater with distinct agents tones like any other kill (good for the killer's side).
TEST(EventLogLineForTest, CraterWithDistinctAgentsTonesLikeAKill) {
    MatchEventData const event =
        makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, k_kill_detail_crater);
    EXPECT_EQ(lineFor(event, k_kill_actors, 77, k_killer_team).tone, AnnouncementTone::k_good);
    EXPECT_EQ(lineFor(event, k_kill_actors, k_killer, 0).tone, AnnouncementTone::k_good);
    EXPECT_EQ(lineFor(event, k_kill_actors, 77, k_victim_team).tone, AnnouncementTone::k_bad);
    EXPECT_EQ(lineFor(event, k_kill_actors, 77, 3).tone, AnnouncementTone::k_neutral);
}

// -- k_flag_taken -------------------------------------------------------------------------------

EventActors const k_flag_actors{"carrier", "", 0, 0, ""};
constexpr std::uint8_t k_flag_team = 2;
constexpr std::int32_t k_speed = 22'222;

std::vector<Seg> flagLine(std::string bonus, std::string verb, std::uint64_t subject = 3) {
    std::vector<Seg> segs;
    if (!bonus.empty()) segs.push_back(text(std::move(bonus)));
    segs.push_back(name("carrier", subject));
    segs.push_back(text(std::move(verb)));
    segs.push_back(flagTag(k_flag_team));
    segs.push_back(flagGlyph(k_flag_team));
    return segs;
}

TEST(EventLogLineForTest, FlagTakenVerbByDetailWithTheSpeedBonus) {
    struct Case {
        std::uint8_t detail;
        char const* verb;
    };
    for (Case const& c : {Case{0, " grabbed "}, Case{1, " picked up "}, Case{2, " caught "},
                          Case{7, " grabbed "}}) {
        SCOPED_TRACE(static_cast<int>(c.detail));
        expectSegments(
            lineFor(makeEvent(MatchEventKind::k_flag_taken, 3, 0, k_flag_team, c.detail, k_speed),
                    k_flag_actors),
            flagLine("(" + speedText(k_speed, SpeedUnit::k_kmh) + ") ", c.verb));
    }
}

TEST(EventLogLineForTest, FlagTakenSpeedTextInEveryUnit) {
    for (SpeedUnit const unit : {SpeedUnit::k_kmh, SpeedUnit::k_ms, SpeedUnit::k_mph}) {
        SCOPED_TRACE(static_cast<int>(unit));
        expectSegments(
            lineFor(makeEvent(MatchEventKind::k_flag_taken, 3, 0, k_flag_team, 0, k_speed),
                    k_flag_actors, 0, 0, unit),
            flagLine("(" + speedText(k_speed, unit) + ") ", " grabbed "));
    }
}

TEST(EventLogLineForTest, CatchWithAShownDistanceShowsMetresAndNoSpeed) {
    for (std::int32_t const d : {500, 1'499, 1'500, 40'000}) {
        SCOPED_TRACE(d);
        EventLogLine const line =
            lineFor(makeEvent(MatchEventKind::k_flag_taken, 3, 0, k_flag_team, 2, k_speed, d),
                    k_flag_actors);
        expectSegments(line, flagLine("(" + std::to_string(metres(d)) + " m) ", " caught "));
        EXPECT_EQ(concatText(line).find(std::string(render::speedUnitCaption(SpeedUnit::k_kmh))),
                  std::string::npos);
    }
}

TEST(EventLogLineForTest, CatchWithoutAShownDistanceShowsTheSpeed) {
    for (std::int32_t const d : {0, 499}) {
        SCOPED_TRACE(d);
        expectSegments(
            lineFor(makeEvent(MatchEventKind::k_flag_taken, 3, 0, k_flag_team, 2, k_speed, d),
                    k_flag_actors),
            flagLine("(" + speedText(k_speed, SpeedUnit::k_kmh) + ") ", " caught "));
    }
}

// Only a catch trades its speed for a distance; a grab or pick-up keeps the speed.
TEST(EventLogLineForTest, GrabAndPickUpKeepTheSpeedEvenWithADistance) {
    for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
        SCOPED_TRACE(static_cast<int>(detail));
        EventLogLine const line = lineFor(
            makeEvent(MatchEventKind::k_flag_taken, 3, 0, k_flag_team, detail, k_speed, 40'000),
            k_flag_actors);
        ASSERT_FALSE(line.segments.empty());
        EXPECT_EQ(line.segments.front().text, "(" + speedText(k_speed, SpeedUnit::k_kmh) + ") ");
    }
}

// -- k_flag_returned ------------------------------------------------------------------------------

TEST(EventLogLineForTest, FlagReturnedVerbByDetailForEverySubjectWithAnOptionalDistance) {
    struct Case {
        std::uint8_t detail;
        char const* verb;
    };
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{5}}) {
        for (Case const& c :
             {Case{0, " returned "}, Case{2, " intercepted "}, Case{7, " returned "}}) {
            for (std::int32_t const d : {0, 499, 500, 25'400}) {
                SCOPED_TRACE(std::to_string(subject) + " " + std::to_string(c.detail) + " " +
                             std::to_string(d));
                std::string const bonus =
                    metres(d) >= 1 ? "(" + std::to_string(metres(d)) + " m) " : std::string();
                expectSegments(lineFor(makeEvent(MatchEventKind::k_flag_returned, subject, 0,
                                                 k_flag_team, c.detail, 0, d),
                                       k_flag_actors),
                               flagLine(bonus, c.verb, subject));
            }
        }
    }
}

TEST(EventLogLineForTest, TimerReturnHasNoNameAndNoBonus) {
    for (std::int32_t const d : {0, 25'400}) {
        SCOPED_TRACE(d);
        expectSegments(
            lineFor(makeEvent(MatchEventKind::k_flag_returned, 5, 0, k_flag_team, 1, 0, d),
                    k_flag_actors),
            {flagTag(k_flag_team), text(" returned"), flagGlyph(k_flag_team)});
    }
}

// -- k_flag_captured / k_flag_dropped -------------------------------------------------------------

TEST(EventLogLineForTest, FlagCapturedIsSubjectCapturedFlag) {
    expectSegments(
        lineFor(makeEvent(MatchEventKind::k_flag_captured, 3, 0, k_flag_team), k_flag_actors),
        flagLine("", " captured "));
}

TEST(EventLogLineForTest, FlagDroppedOrThrownByDetailForEverySubject) {
    struct Case {
        std::uint8_t detail;
        char const* verb;
    };
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{3}}) {
        for (Case const& c : {Case{0, " dropped "}, Case{1, " threw "}, Case{7, " dropped "}}) {
            SCOPED_TRACE(std::to_string(subject) + " " + std::to_string(c.detail));
            expectSegments(lineFor(makeEvent(MatchEventKind::k_flag_dropped, subject, 0,
                                             k_flag_team, c.detail),
                                   k_flag_actors),
                           flagLine("", c.verb, subject));
        }
    }
}

// -- flag tones ---------------------------------------------------------------------------------

TEST(EventLogLineForTest, FlagTonesByViewerRelation) {
    constexpr std::uint8_t k_enemy_team = 1;
    struct Case {
        MatchEventKind kind;
        AnnouncementTone own_tone;
        AnnouncementTone enemy_tone;
    };
    for (Case const& c :
         {Case{MatchEventKind::k_flag_taken, AnnouncementTone::k_bad, AnnouncementTone::k_good},
          Case{MatchEventKind::k_flag_returned, AnnouncementTone::k_good, AnnouncementTone::k_bad},
          Case{MatchEventKind::k_flag_captured, AnnouncementTone::k_bad, AnnouncementTone::k_good},
          Case{MatchEventKind::k_flag_dropped, AnnouncementTone::k_good,
               AnnouncementTone::k_bad}}) {
        for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            MatchEventData const event =
                makeEvent(c.kind, 3, 0, k_flag_team, detail, 1'000, 10'000);
            SCOPED_TRACE(std::to_string(static_cast<int>(c.kind)) + " " + std::to_string(detail));
            EXPECT_EQ(lineFor(event, k_flag_actors, 0, k_flag_team).tone, c.own_tone);
            EXPECT_EQ(lineFor(event, k_flag_actors, 0, k_enemy_team).tone, c.enemy_tone);
            EXPECT_EQ(lineFor(event, k_flag_actors, 0, 3).tone, c.enemy_tone);
            EXPECT_EQ(lineFor(event, k_flag_actors, 0, 0).tone, AnnouncementTone::k_neutral);
            EXPECT_EQ(lineFor(event, k_flag_actors, 0, k_spectator_team).tone,
                      AnnouncementTone::k_neutral);
        }
    }
}

// -- joins, leaves, team joins --------------------------------------------------------------------

TEST(EventLogLineForTest, PlayerJoinedAndLeftEndInABlankCell) {
    EventActors const actors{"newbie", "", 0, 0, ""};
    EventLogLine const joined =
        lineFor(makeEvent(MatchEventKind::k_player_joined, 5, 0, 0), actors);
    expectSegments(joined, {name("newbie", 5), text(" connected"), glyph(FeedGlyph::k_blank)});
    EXPECT_EQ(joined.tone, AnnouncementTone::k_neutral);
    EventLogLine const left = lineFor(makeEvent(MatchEventKind::k_player_left, 5, 0, 0), actors);
    expectSegments(left, {name("newbie", 5), text(" left"), glyph(FeedGlyph::k_blank)});
    EXPECT_EQ(left.tone, AnnouncementTone::k_neutral);
}

TEST(EventLogLineForTest, TeamJoinedNamesTheTeamOrSpectating) {
    EventActors const actors{"newbie", "", 0, 0, "blue"};
    EventLogLine const joined =
        lineFor(makeEvent(MatchEventKind::k_team_joined, 5, 0, 2), actors, 0, 1);
    expectSegments(joined, {name("newbie", 5), text(" joined blue"), glyph(FeedGlyph::k_blank)});
    EXPECT_EQ(joined.tone, AnnouncementTone::k_neutral);
    EventActors const spectator{"newbie", "", 0, 0, ""};
    EventLogLine const spectating =
        lineFor(makeEvent(MatchEventKind::k_team_joined, 5, 0, k_spectator_team), spectator, 0, 1);
    expectSegments(spectating, {name("newbie", 5), text(" spectating"), glyph(FeedGlyph::k_blank)});
    EXPECT_EQ(spectating.tone, AnnouncementTone::k_neutral);
}

// -- k_flag_denial --------------------------------------------------------------------------------

constexpr std::uint64_t k_denier = 3;
constexpr std::uint64_t k_denied = 7;
constexpr std::uint8_t k_denier_team = 2;
constexpr std::uint8_t k_denied_team = 1;
EventActors const k_denial_actors{"grabber", "loser", k_denier_team, k_denied_team, ""};

MatchEventData denialEvent(std::uint8_t detail, std::int32_t value = 120) {
    return makeEvent(MatchEventKind::k_flag_denial, k_denier, k_denied, k_flag_team, detail, value);
}

TEST(EventLogLineForTest, FlagDenialDetailZeroIsMarginSubjectDeniedOtherFlag) {
    for (std::int32_t const value : {0, 120, 450}) {
        SCOPED_TRACE(value);
        expectSegments(lineFor(denialEvent(0, value), k_denial_actors),
                       {text("(" + std::to_string(value) + " ms) "), name("grabber", k_denier),
                        text(" denied "), name("loser", k_denied), text(" "), flagTag(k_flag_team),
                        flagGlyph(k_flag_team)});
    }
}

TEST(EventLogLineForTest, FlagDenialDetailOneIsMarginSubjectSavedFlagFromOther) {
    expectSegments(
        lineFor(denialEvent(1, 450), k_denial_actors),
        {text("(450 ms) "), name("grabber", k_denier), text(" saved "), flagTag(k_flag_team),
         text(" from "), name("loser", k_denied), flagGlyph(k_flag_team)});
}

TEST(EventLogLineForTest, FlagDenialUnknownDetailReadsAsADenial) {
    EventLogLine const zero = lineFor(denialEvent(0), k_denial_actors);
    EventLogLine const five = lineFor(denialEvent(5), k_denial_actors);
    EXPECT_EQ(concatText(five), concatText(zero));
    ASSERT_FALSE(five.segments.empty());
    EXPECT_EQ(five.segments.back().glyph, FeedGlyph::k_flag);
}

TEST(EventLogLineForTest, FlagDenialEndsInTheFlagGlyphForBothDetails) {
    for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
        EventLogLine const line = lineFor(denialEvent(detail), k_denial_actors);
        ASSERT_FALSE(line.segments.empty());
        TextSegment const& last = line.segments.back();
        EXPECT_EQ(last.glyph, FeedGlyph::k_flag);
        EXPECT_EQ(last.tint, SegmentTint::k_team);
        EXPECT_EQ(last.tint_value, k_flag_team);
    }
}

TEST(EventLogLineForTest, FlagDenialToneByViewerRelation) {
    for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
        SCOPED_TRACE(int{detail});
        MatchEventData const event = denialEvent(detail);
        // The viewer is the subject or the other, whatever team it reports.
        EXPECT_EQ(lineFor(event, k_denial_actors, k_denier, 0).tone, AnnouncementTone::k_good);
        EXPECT_EQ(lineFor(event, k_denial_actors, k_denier, k_denied_team).tone,
                  AnnouncementTone::k_good);
        EXPECT_EQ(lineFor(event, k_denial_actors, k_denied, 0).tone, AnnouncementTone::k_bad);
        EXPECT_EQ(lineFor(event, k_denial_actors, k_denied, k_denier_team).tone,
                  AnnouncementTone::k_bad);
        // An uninvolved viewer on a numbered team.
        EXPECT_EQ(lineFor(event, k_denial_actors, 99, k_denier_team).tone,
                  AnnouncementTone::k_good);
        EXPECT_EQ(lineFor(event, k_denial_actors, 99, k_denied_team).tone, AnnouncementTone::k_bad);
        EXPECT_EQ(lineFor(event, k_denial_actors, 99, 3).tone, AnnouncementTone::k_neutral);
        // Team 0 and spectators read neutral when uninvolved.
        EXPECT_EQ(lineFor(event, k_denial_actors, 99, 0).tone, AnnouncementTone::k_neutral);
        EXPECT_EQ(lineFor(event, k_denial_actors, 99, k_spectator_team).tone,
                  AnnouncementTone::k_neutral);
    }
}

TEST(EventLogLineForTest, FlagDenialOnTeamZeroIgnoresTeamRelation) {
    EventActors const ffa{"grabber", "loser", 0, 0, ""};
    EXPECT_EQ(lineFor(denialEvent(0), ffa, 99, 0).tone, AnnouncementTone::k_neutral);
    EXPECT_EQ(lineFor(denialEvent(0), ffa, k_denier, 0).tone, AnnouncementTone::k_good);
    EXPECT_EQ(lineFor(denialEvent(0), ffa, k_denied, 0).tone, AnnouncementTone::k_bad);
}

// -- every printing kind -------------------------------------------------------------------------

std::vector<MatchEventData> everyPrintingEvent() {
    std::vector<MatchEventData> events;
    for (std::uint8_t d = 0; d < toUnderlying(weapon::WeaponType::k_count); ++d) {
        events.push_back(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, d));
        events.push_back(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, d,
                                   k_kill_value_midair, 30'000));
    }
    for (std::uint8_t const d : {k_kill_detail_melee, k_kill_detail_collision, k_kill_detail_crater,
                                 k_kill_detail_environment}) {
        events.push_back(makeEvent(MatchEventKind::k_kill, k_victim, k_killer, 1, d));
        events.push_back(makeEvent(MatchEventKind::k_kill, k_victim, k_victim, 1, d));
    }
    for (std::uint8_t d = 0; d <= 2; ++d) {
        for (MatchEventKind const kind :
             {MatchEventKind::k_flag_taken, MatchEventKind::k_flag_returned,
              MatchEventKind::k_flag_captured, MatchEventKind::k_flag_dropped}) {
            events.push_back(makeEvent(kind, 3, 0, k_flag_team, d, k_speed, 0));
            events.push_back(makeEvent(kind, 3, 0, k_flag_team, d, k_speed, 40'000));
        }
    }
    for (std::uint8_t d = 0; d <= 1; ++d) {
        events.push_back(makeEvent(MatchEventKind::k_flag_denial, 3, 7, k_flag_team, d, 450));
    }
    events.push_back(makeEvent(MatchEventKind::k_player_joined, 5, 0, 0));
    events.push_back(makeEvent(MatchEventKind::k_player_left, 5, 0, 0));
    events.push_back(makeEvent(MatchEventKind::k_team_joined, 5, 0, 1));
    events.push_back(makeEvent(MatchEventKind::k_team_joined, 5, 0, k_spectator_team));
    return events;
}

TEST(EventLogLineForTest, EveryLineEndsInAnEqualWidthEndGlyph) {
    for (MatchEventData const& event : everyPrintingEvent()) {
        EventLogLine const line = lineFor(event);
        ASSERT_FALSE(line.segments.empty());
        FeedGlyph const last = line.segments.back().glyph;
        EXPECT_TRUE(last == FeedGlyph::k_skull || last == FeedGlyph::k_flag ||
                    last == FeedGlyph::k_blank)
            << static_cast<int>(event.kind) << "/" << int{event.detail};
        EXPECT_TRUE(line.segments.back().text.empty());
        EXPECT_EQ(line.segments.back().agent, 0u);
    }
    for (float const font : {13.0f, 16.0f}) {
        EXPECT_FLOAT_EQ(render::feedGlyphWidth(FeedGlyph::k_skull, font),
                        render::feedGlyphWidth(FeedGlyph::k_flag, font));
        EXPECT_FLOAT_EQ(render::feedGlyphWidth(FeedGlyph::k_skull, font),
                        render::feedGlyphWidth(FeedGlyph::k_blank, font));
    }
}

// Every glyph segment is textless and agentless; only the end segment is an end-cell glyph.
TEST(EventLogLineForTest, GlyphSegmentsAreTextlessAndOnlyTheLastIsAnEndCell) {
    for (MatchEventData const& event : everyPrintingEvent()) {
        EventLogLine const line = lineFor(event);
        for (std::size_t i = 0; i < line.segments.size(); ++i) {
            TextSegment const& s = line.segments[i];
            if (s.glyph == FeedGlyph::k_none) continue;
            EXPECT_TRUE(s.text.empty());
            EXPECT_EQ(s.agent, 0u);
            bool const end_cell = s.glyph == FeedGlyph::k_skull || s.glyph == FeedGlyph::k_flag ||
                                  s.glyph == FeedGlyph::k_blank;
            EXPECT_EQ(end_cell, i + 1 == line.segments.size())
                << static_cast<int>(event.kind) << "/" << int{event.detail} << " @" << i;
        }
    }
}

// -- non-printing kinds ---------------------------------------------------------------------------

TEST(EventLogLineForTest, BannerKindsReturnNulloptForEveryViewer) {
    EventActors const actors{"a", "b", 0, 0, ""};
    for (MatchEventKind kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_round_end, MatchEventKind::k_match_end,
          MatchEventKind::k_up_next, MatchEventKind::k_elimination, MatchEventKind::k_overtime,
          MatchEventKind::k_map_end, MatchEventKind::k_countdown}) {
        for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            MatchEventData const event = makeEvent(kind, 1, 2, 1, 0, 1);
            EXPECT_FALSE(eventLogLineFor(event, 1, team, actors, SpeedUnit::k_kmh).has_value())
                << static_cast<int>(kind);
        }
    }
}

// -- eventLogAlpha ----------------------------------------------------------------------------

TEST(EventLogAlphaTest, HoldsAtOneThenFadesLinearlyToZeroAndClampsNegativeAgeToOne) {
    EXPECT_DOUBLE_EQ(eventLogAlpha(0.0), 1.0);
    EXPECT_DOUBLE_EQ(eventLogAlpha(k_feed_line_hold_s), 1.0);
    EXPECT_DOUBLE_EQ(eventLogAlpha(k_feed_line_hold_s + k_feed_line_fade_s / 2.0), 0.5);
    EXPECT_DOUBLE_EQ(eventLogAlpha(k_feed_line_hold_s + k_feed_line_fade_s), 0.0);
    EXPECT_DOUBLE_EQ(eventLogAlpha(k_feed_line_hold_s + k_feed_line_fade_s + 1000.0), 0.0);
    EXPECT_DOUBLE_EQ(eventLogAlpha(-1.0), 1.0);
}

// -- flagWordSegment ---------------------------------------------------------------------------

TEST(FlagWordSegmentTest, IsTheWordFlagTintedInTheTeamsColourWithNoAgent) {
    for (std::uint8_t team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2},
                              static_cast<std::uint8_t>(k_spectator_team)}) {
        TextSegment const segment = flagWordSegment(team);
        EXPECT_EQ(segment.text, "flag");
        EXPECT_EQ(segment.agent, 0u);
        EXPECT_EQ(segment.tint, SegmentTint::k_team);
        EXPECT_EQ(segment.tint_value, team);
        EXPECT_EQ(segment.glyph, FeedGlyph::k_none);
    }
}

// -- zone flags: the flag's name ------------------------------------------------------------------

TEST(FlagTagSegmentTest, AZoneNameReplacesTheTeamNameInAsciiUpperCaseWithTheOwnersTint) {
    struct Case {
        char const* zone_name;
        char const* text;
    };
    for (Case const& c :
         {Case{"side base", "[SIDE BASE FLAG]"}, Case{"North Tower 2", "[NORTH TOWER 2 FLAG]"},
          Case{"h\xC3\xB6he", "[H\xC3\xB6HE FLAG]"}}) {
        for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            SCOPED_TRACE(std::string(c.zone_name) + " " + std::to_string(owner));
            TextSegment const tag = flagTagSegment(owner, c.zone_name);
            EXPECT_EQ(tag.text, c.text);
            EXPECT_EQ(tag.agent, 0u);
            EXPECT_EQ(tag.tint, SegmentTint::k_team);
            EXPECT_EQ(tag.tint_value, owner);
            EXPECT_EQ(tag.glyph, FeedGlyph::k_none);
        }
    }
}

TEST(FlagWordSegmentTest, AZoneNameStandsBeforeTheWordInItsOwnCaseWithTheOwnersTint) {
    for (std::string const zone_name : {"side base", "North Tower 2"}) {
        for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            SCOPED_TRACE(zone_name + " " + std::to_string(owner));
            TextSegment const segment = flagWordSegment(owner, zone_name);
            EXPECT_EQ(segment.text, zone_name + " flag");
            EXPECT_EQ(segment.agent, 0u);
            EXPECT_EQ(segment.tint, SegmentTint::k_team);
            EXPECT_EQ(segment.tint_value, owner);
            EXPECT_EQ(segment.glyph, FeedGlyph::k_none);
        }
    }
}

// -- zone flags: tones ----------------------------------------------------------------------------

// zoneFlagTone's documented table for a numbered viewer, one row per flag kind.
struct ZoneToneRow {
    MatchEventKind kind;
    AnnouncementTone own_zone;
    AnnouncementTone enemy_zone_own_actor;
    AnnouncementTone enemy_zone_other_actor;
    AnnouncementTone neutral_zone_own_actor;
    AnnouncementTone neutral_zone_other_actor;
};

constexpr AnnouncementTone k_neutral = AnnouncementTone::k_neutral;
constexpr AnnouncementTone k_good = AnnouncementTone::k_good;
constexpr AnnouncementTone k_bad = AnnouncementTone::k_bad;

constexpr ZoneToneRow k_zone_tones[] = {
    {MatchEventKind::k_flag_taken, k_bad, k_good, k_bad, k_good, k_bad},
    {MatchEventKind::k_flag_captured, k_bad, k_good, k_bad, k_good, k_bad},
    {MatchEventKind::k_flag_dropped, k_good, k_bad, k_good, k_bad, k_good},
    {MatchEventKind::k_flag_returned, k_good, k_bad, k_bad, k_neutral, k_neutral},
};

AnnouncementTone tableTone(ZoneToneRow const& row, std::uint8_t viewer, std::uint8_t owner,
                           std::uint8_t actor) {
    if (owner == viewer) return row.own_zone;
    if (owner == 0) {
        return actor == viewer ? row.neutral_zone_own_actor : row.neutral_zone_other_actor;
    }
    return actor == viewer ? row.enemy_zone_own_actor : row.enemy_zone_other_actor;
}

TEST(ZoneFlagToneTest, NumberedViewersFollowTheTableForEveryOwnerAndActor) {
    for (ZoneToneRow const& row : k_zone_tones) {
        for (std::uint8_t viewer = 1; viewer <= 2; ++viewer) {
            for (std::uint8_t owner = 0; owner <= 2; ++owner) {
                for (std::uint8_t actor = 0; actor <= 2; ++actor) {
                    EXPECT_EQ(zoneFlagTone(row.kind, viewer, owner, actor),
                              tableTone(row, viewer, owner, actor))
                        << "kind " << static_cast<int>(row.kind) << " viewer " << int{viewer}
                        << " owner " << int{owner} << " actor " << int{actor};
                }
            }
        }
    }
}

TEST(ZoneFlagToneTest, AViewerOnNoNumberedTeamIsNeutralEvenWhenOwnerAndActorMatchHim) {
    for (ZoneToneRow const& row : k_zone_tones) {
        for (std::uint8_t const viewer : {std::uint8_t{0}, k_spectator_team}) {
            for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
                for (std::uint8_t const actor :
                     {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, k_spectator_team}) {
                    EXPECT_EQ(zoneFlagTone(row.kind, viewer, owner, actor), k_neutral)
                        << "kind " << static_cast<int>(row.kind) << " viewer " << int{viewer}
                        << " owner " << int{owner} << " actor " << int{actor};
                }
            }
        }
    }
}

// -- zone flags: lines ----------------------------------------------------------------------------

constexpr std::uint64_t k_zone_actor = 3;

MatchEventData zoneEvent(MatchEventKind kind, std::uint8_t owner, std::uint8_t detail = 0,
                         std::int32_t value = 0, std::int32_t distance_mm = 0) {
    MatchEventData event = makeEvent(kind, k_zone_actor, 0, owner, detail, value, distance_mm);
    event.zone_index = 0;
    return event;
}

EventActors zoneActors(std::uint8_t actor_team, std::string_view zone_name = "side base") {
    EventActors actors{"carrier", "", actor_team, 0, ""};
    actors.zone_name = zone_name;
    return actors;
}

TEST(EventLogLineForTest, EveryNamedFlagLineOfAZoneReadsByTheZoneInTheOwnersTint) {
    std::string const speed = "(" + speedText(k_speed, SpeedUnit::k_kmh) + ") ";
    struct Case {
        MatchEventKind kind;
        std::uint8_t detail;
        std::int32_t distance_mm;
        std::string bonus;
        char const* verb;
    };
    std::vector<Case> const cases = {
        {MatchEventKind::k_flag_taken, 0, 0, speed, " grabbed "},
        {MatchEventKind::k_flag_taken, 1, 0, speed, " picked up "},
        {MatchEventKind::k_flag_taken, 2, 0, speed, " caught "},
        {MatchEventKind::k_flag_taken, 2, 40'000, "(40 m) ", " caught "},
        {MatchEventKind::k_flag_taken, 7, 0, speed, " grabbed "},
        {MatchEventKind::k_flag_returned, 0, 0, "", " returned "},
        {MatchEventKind::k_flag_returned, 2, 25'000, "(25 m) ", " intercepted "},
        {MatchEventKind::k_flag_returned, 7, 0, "", " returned "},
        {MatchEventKind::k_flag_captured, 0, 0, "", " captured "},
        {MatchEventKind::k_flag_dropped, 0, 0, "", " dropped "},
        {MatchEventKind::k_flag_dropped, 1, 0, "", " threw "},
        {MatchEventKind::k_flag_dropped, 7, 0, "", " dropped "},
    };
    for (Case const& c : cases) {
        for (std::uint8_t owner = 0; owner <= 2; ++owner) {
            SCOPED_TRACE(std::string(c.verb) + std::to_string(c.detail) + " owner " +
                         std::to_string(owner));
            std::vector<Seg> expected;
            if (!c.bonus.empty()) expected.push_back(text(c.bonus));
            expected.push_back(name("carrier", k_zone_actor));
            expected.push_back(text(c.verb));
            expected.push_back(Seg{"[SIDE BASE FLAG]", 0, SegmentTint::k_team, owner});
            expected.push_back(flagGlyph(owner));
            expectSegments(
                lineFor(zoneEvent(c.kind, owner, c.detail, k_speed, c.distance_mm), zoneActors(1)),
                expected);
        }
    }
}

TEST(EventLogLineForTest, AZoneFlagsTimerReturnIsTheZonesNameWithoutAnActor) {
    for (std::uint8_t owner = 0; owner <= 2; ++owner) {
        SCOPED_TRACE(int{owner});
        expectSegments(lineFor(zoneEvent(MatchEventKind::k_flag_returned, owner, 1), zoneActors(0)),
                       {Seg{"[SIDE BASE FLAG]", 0, SegmentTint::k_team, owner}, text(" returned"),
                        flagGlyph(owner)});
    }
}

TEST(EventLogLineForTest, AZoneFlagsToneFollowsTheTableForEveryDetail) {
    for (ZoneToneRow const& row : k_zone_tones) {
        for (std::uint8_t detail = 0; detail <= 2; ++detail) {
            for (std::uint8_t viewer = 1; viewer <= 2; ++viewer) {
                for (std::uint8_t owner = 0; owner <= 2; ++owner) {
                    for (std::uint8_t actor = 0; actor <= 2; ++actor) {
                        EXPECT_EQ(lineFor(zoneEvent(row.kind, owner, detail), zoneActors(actor), 0,
                                          viewer)
                                      .tone,
                                  tableTone(row, viewer, owner, actor))
                            << "kind " << static_cast<int>(row.kind) << " detail " << int{detail}
                            << " viewer " << int{viewer} << " owner " << int{owner} << " actor "
                            << int{actor};
                    }
                }
            }
        }
    }
}

// An index outside the viewer's map leaves the name empty: the words fall back to the team, the
// tone does not.
TEST(EventLogLineForTest, AZoneEventWithAnEmptyNameReadsByTeamAndKeepsTheZoneTone) {
    for (ZoneToneRow const& row : k_zone_tones) {
        for (std::uint8_t owner = 0; owner <= 2; ++owner) {
            SCOPED_TRACE(std::to_string(static_cast<int>(row.kind)) + " owner " +
                         std::to_string(owner));
            MatchEventData const event = zoneEvent(row.kind, owner);
            MatchEventData team_event = event;
            team_event.zone_index = k_flag_no_zone;
            EventLogLine const line = lineFor(event, zoneActors(2, ""), 0, 1);
            EXPECT_EQ(concatText(line), concatText(lineFor(team_event, zoneActors(2, ""), 0, 1)));
            EXPECT_NE(concatText(line).find(flagTagSegment(owner).text), std::string::npos);
            EXPECT_EQ(line.tone, tableTone(row, 1, owner, 2));
        }
    }
}

// The counterexample: an enemy capturing the MERC flag stays good news by the team rule, the same
// event on a neutral zone flag is bad. Without a zone the actor's team changes nothing.
TEST(EventLogLineForTest, WithoutAZoneTheActorsTeamDoesNotChangeTheTone) {
    MatchEventData const zone = zoneEvent(MatchEventKind::k_flag_captured, 0);
    MatchEventData merc = zone;
    merc.zone_index = k_flag_no_zone;
    EXPECT_EQ(lineFor(zone, zoneActors(2), 0, 1).tone, k_bad);
    for (std::uint8_t actor = 0; actor <= 2; ++actor) {
        EXPECT_EQ(lineFor(merc, zoneActors(actor, ""), 0, 1).tone, k_good) << int{actor};
    }
}

}  // namespace
}  // namespace unbound::ui
