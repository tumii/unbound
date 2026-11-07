#include "src/unbound/ui/event_log.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <string>

#include "src/unbound/render/speed_unit.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// event_log.hpp's own Doxygen: eventLogLineFor's exact texts/tones per MatchEventKind and viewer
// relation (own team / enemy / teamless), killWeaponName's melee/environment/projectile mapping,
// and eventLogAlpha's hold/fade shape -- the right-hand event-log feed's whole public contract.
namespace unbound::ui {
namespace {

MatchEventData makeEvent(MatchEventKind kind, std::uint64_t subject_agent,
                         std::uint64_t other_agent, std::uint8_t winner_team,
                         std::uint8_t detail = 0, std::int32_t value = 0) {
    MatchEventData event;
    event.kind = kind;
    event.subject_agent = subject_agent;
    event.other_agent = other_agent;
    event.winner_team = winner_team;
    event.detail = detail;
    event.value = value;
    return event;
}

// Concatenates every segment's own text, exactly what the feed line draws left-to-right --
// EventLogLine's own doc pins this concatenation, not any one segment's text alone.
std::string concatText(EventLogLine const& line) {
    std::string text;
    for (TextSegment const& segment : line.segments) text += segment.text;
    return text;
}

// -- killWeaponName -----------------------------------------------------------------------------

TEST(KillWeaponNameTest, MeleeEnvironmentAndEveryWeapon) {
    EXPECT_EQ(killWeaponName(k_kill_detail_melee), "melee");
    EXPECT_EQ(killWeaponName(k_kill_detail_environment), "the world");
    for (std::uint8_t detail = 0; detail < toUnderlying(weapon::WeaponType::k_count); ++detail) {
        EXPECT_EQ(killWeaponName(detail),
                  weapon::displayName(static_cast<weapon::WeaponType>(detail)));
    }
}

// -- k_kill ---------------------------------------------------------------------------------

TEST(EventLogLineForTest, KillNamesTheWeaponAndTonesByViewerRelation) {
    // Victim (subject) 9 on team 2, killer (other) 4 on team 1, killed with a disc.
    MatchEventData const event =
        makeEvent(MatchEventKind::k_kill, /*subject=*/9, /*other=*/4, /*winner_team=*/1,
                  /*detail=*/static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s));
    EventActors const actors{"victim", "killer", /*subject_team=*/2, /*other_team=*/1, ""};

    std::optional<EventLogLine> const as_killer = eventLogLineFor(
        event, /*viewer_agent=*/4, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(as_killer.has_value());
    EXPECT_EQ(concatText(*as_killer), "killer killed victim with Disc Launcher S");
    EXPECT_EQ(as_killer->tone, AnnouncementTone::k_good);
    ASSERT_EQ(as_killer->segments.size(), 5u);
    EXPECT_EQ(as_killer->segments[0].agent, 4u);  // killer's own name segment
    EXPECT_EQ(as_killer->segments[2].agent, 9u);  // victim's own name segment
    TextSegment const& weapon_segment = as_killer->segments[4];
    EXPECT_EQ(weapon_segment.text, "Disc Launcher S");
    EXPECT_EQ(weapon_segment.agent, 0u);
    EXPECT_EQ(weapon_segment.tint, SegmentTint::k_weapon);
    EXPECT_EQ(weapon_segment.tint_value,
              static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s));

    std::optional<EventLogLine> const as_victims_team = eventLogLineFor(
        event, /*viewer_agent=*/99, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(as_victims_team.has_value());
    EXPECT_EQ(as_victims_team->tone, AnnouncementTone::k_bad);

    std::optional<EventLogLine> const teamless = eventLogLineFor(
        event, /*viewer_agent=*/0, /*viewer_team=*/0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(teamless.has_value());
    EXPECT_EQ(teamless->tone, AnnouncementTone::k_neutral);
}

// A killer watching their own kill is k_good even off their numbered team relation (viewer_agent
// == other_agent), and a viewer on neither side reads neutral.
TEST(EventLogLineForTest, KillerWatchingItsOwnKillReadsGoodByAgentIdAlone) {
    MatchEventData const event = makeEvent(MatchEventKind::k_kill, 9, 4, 0);
    EventActors const actors{"victim", "killer", 0, 0, ""};
    std::optional<EventLogLine> const line = eventLogLineFor(
        event, /*viewer_agent=*/4, /*viewer_team=*/0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(line->tone, AnnouncementTone::k_good);
}

TEST(EventLogLineForTest, SuicideOrEnvironmentDeathReadsKoedOutRegardlessOfWeaponDetail) {
    EventActors const actors{"vic", "", /*subject_team=*/1, 0, ""};

    // A true suicide: subject == other.
    MatchEventData const suicide = makeEvent(MatchEventKind::k_kill, 5, 5, 1);
    std::optional<EventLogLine> const own_team =
        eventLogLineFor(suicide, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(own_team.has_value());
    EXPECT_EQ(concatText(*own_team), "vic k-ed out");
    EXPECT_EQ(own_team->tone, AnnouncementTone::k_bad);
    ASSERT_FALSE(own_team->segments.empty());
    EXPECT_EQ(own_team->segments[0].agent, 5u);

    std::optional<EventLogLine> const other_team =
        eventLogLineFor(suicide, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(other_team.has_value());
    EXPECT_EQ(other_team->tone, AnnouncementTone::k_neutral);

    // An environment death that is NOT a self-kill (other != subject) still reads k-ed out.
    MatchEventData const env =
        makeEvent(MatchEventKind::k_kill, 5, 9, 1, k_kill_detail_environment);
    std::optional<EventLogLine> const env_line =
        eventLogLineFor(env, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(env_line.has_value());
    EXPECT_EQ(concatText(*env_line), "vic k-ed out");
}

// A melee kill's weapon segment carries no tint (only a raw weapon::ProjectileType byte below
// toUnderlying(weapon::ProjectileType::k_count) is tinted).
TEST(EventLogLineForTest, MeleeKillsWeaponSegmentIsUntinted) {
    MatchEventData const event = makeEvent(MatchEventKind::k_kill, /*subject=*/9, /*other=*/4,
                                           /*winner_team=*/1, k_kill_detail_melee);
    EventActors const actors{"victim", "killer", 2, 1, ""};

    std::optional<EventLogLine> const line = eventLogLineFor(
        event, /*viewer_agent=*/4, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(concatText(*line), "killer killed victim with melee");
    ASSERT_EQ(line->segments.size(), 5u);
    EXPECT_EQ(line->segments[4].tint, SegmentTint::k_none);
}

TEST(KillWeaponNameTest, EveryMeleeWeaponByteReadsItsDisplayName) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance, weapon::WeaponType::k_buckler}) {
        EXPECT_EQ(killWeaponName(static_cast<std::uint8_t>(w)), weapon::displayName(w));
        EXPECT_NE(killWeaponName(static_cast<std::uint8_t>(w)), "melee");
    }
}

// A kill naming a melee weapon reads like any weapon kill: killed or midaired, the melee weapon's
// display name last, tinted k_weapon by the weapon byte.
TEST(EventLogLineForTest, MeleeWeaponKillNamesTheWeaponTinted) {
    EventActors const actors{"victim", "killer", 2, 1, ""};
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance}) {
        auto const byte = static_cast<std::uint8_t>(w);
        for (std::int32_t const value : {0, k_kill_value_midair}) {
            MatchEventData const event =
                makeEvent(MatchEventKind::k_kill, /*subject=*/9, /*other=*/4, 1, byte, value);
            std::optional<EventLogLine> const line = eventLogLineFor(
                event, /*viewer_agent=*/4, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
            ASSERT_TRUE(line.has_value());
            ASSERT_EQ(line->segments.size(), 5u);
            EXPECT_EQ(line->segments[0].agent, 4u);
            EXPECT_EQ(line->segments[1].text,
                      value == k_kill_value_midair ? " midaired " : " killed ");
            EXPECT_EQ(line->segments[2].agent, 9u);
            EXPECT_EQ(line->segments[3].text, " with ");
            EXPECT_EQ(line->segments[4].text, weapon::displayName(w));
            EXPECT_EQ(line->segments[4].tint, SegmentTint::k_weapon);
            EXPECT_EQ(line->segments[4].tint_value, byte);
        }
    }
}

// A crash kill reads "[killer] rammed [victim]", no weapon segment, toned
// exactly like the ordinary kill line for every viewer relation.
TEST(EventLogLineForTest, CollisionKillReadsRammedWithIdCarryingNames) {
    MatchEventData const rammed = makeEvent(MatchEventKind::k_kill, /*subject=*/9, /*other=*/4,
                                            /*winner_team=*/1, k_kill_detail_collision);
    MatchEventData const shot = makeEvent(
        MatchEventKind::k_kill, 9, 4, 1, static_cast<std::uint8_t>(weapon::ProjectileType::k_disc));
    EventActors const actors{"victim", "killer", /*subject_team=*/2, /*other_team=*/1, ""};

    std::optional<EventLogLine> const line = eventLogLineFor(
        rammed, /*viewer_agent=*/4, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(concatText(*line), "killer rammed victim");
    ASSERT_EQ(line->segments.size(), 3u);
    EXPECT_EQ(line->segments[0].agent, 4u);
    EXPECT_EQ(line->segments[2].agent, 9u);

    struct Viewer {
        std::uint64_t agent;
        std::uint8_t team;
    };
    for (Viewer v : {Viewer{4, 1}, Viewer{9, 2}, Viewer{77, 2}, Viewer{77, 1}, Viewer{77, 0}}) {
        std::optional<EventLogLine> const r =
            eventLogLineFor(rammed, v.agent, v.team, actors, render::SpeedUnit::k_kmh);
        std::optional<EventLogLine> const k =
            eventLogLineFor(shot, v.agent, v.team, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(r.has_value());
        ASSERT_TRUE(k.has_value());
        EXPECT_EQ(r->tone, k->tone) << v.agent << "/" << int{v.team};
    }
}

// A self-attributed death with the collision detail is still a suicide line.
TEST(EventLogLineForTest, SelfKillWithCollisionDetailStillReadsKedOut) {
    MatchEventData const self = makeEvent(MatchEventKind::k_kill, 5, 5, 1, k_kill_detail_collision);
    EventActors const actors{"vic", "vic", 1, 1, ""};
    std::optional<EventLogLine> const line =
        eventLogLineFor(self, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(concatText(*line), "vic k-ed out");
}

// A k_kill carrying k_kill_value_midair reads "midaired", segment for segment like
// the killed line; any other value reads "killed".
TEST(EventLogLineForTest, MidairKillReadsMidairedSegmentBySegment) {
    auto const disc = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_m);
    MatchEventData const midair = makeEvent(MatchEventKind::k_kill, 9, 4, 1, disc,
                                            /*value=*/k_kill_value_midair);
    MatchEventData const plain = makeEvent(MatchEventKind::k_kill, 9, 4, 1, disc, /*value=*/0);
    EventActors const actors{"victim", "killer", 2, 1, ""};
    std::optional<EventLogLine> const m =
        eventLogLineFor(midair, 4, 1, actors, render::SpeedUnit::k_kmh);
    std::optional<EventLogLine> const k =
        eventLogLineFor(plain, 4, 1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(m.has_value());
    ASSERT_TRUE(k.has_value());
    EXPECT_EQ(concatText(*m), "killer midaired victim with " + std::string(killWeaponName(disc)));
    ASSERT_EQ(m->segments.size(), 5u);
    ASSERT_EQ(k->segments.size(), 5u);
    EXPECT_EQ(m->segments[1].text, " midaired ");
    EXPECT_EQ(k->segments[1].text, " killed ");
    for (std::size_t i : {std::size_t{0}, std::size_t{2}, std::size_t{3}, std::size_t{4}}) {
        EXPECT_EQ(m->segments[i].text, k->segments[i].text) << i;
        EXPECT_EQ(m->segments[i].agent, k->segments[i].agent) << i;
        EXPECT_EQ(m->segments[i].tint, k->segments[i].tint) << i;
        EXPECT_EQ(m->segments[i].tint_value, k->segments[i].tint_value) << i;
    }
    EXPECT_EQ(m->tone, k->tone);
}

TEST(EventLogLineForTest, MidairValueLeavesRammedAndKedOutLinesUnchanged) {
    EventActors const actors{"victim", "killer", 2, 1, ""};
    struct Case {
        MatchEventData event;
        char const* text;
    };
    for (Case const& c :
         {Case{makeEvent(MatchEventKind::k_kill, 9, 4, 1, k_kill_detail_collision,
                         k_kill_value_midair),
               "killer rammed victim"},
          Case{makeEvent(MatchEventKind::k_kill, 9, 4, 1, k_kill_detail_environment,
                         k_kill_value_midair),
               "victim k-ed out"},
          Case{makeEvent(MatchEventKind::k_kill, 9, 9, 2,
                         static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_m),
                         k_kill_value_midair),
               "victim k-ed out"}}) {
        std::optional<EventLogLine> const line =
            eventLogLineFor(c.event, 4, 1, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(line.has_value()) << c.text;
        EXPECT_EQ(concatText(*line), c.text);
    }
}

// -- k_flag_taken -----------------------------------------------------------------------------

TEST(EventLogLineForTest, FlagTakenShowsTheGrabbersSpeedInTheConfiguredUnitAndTintsFlagByTeam) {
    MatchEventData const event =
        makeEvent(MatchEventKind::k_flag_taken, /*subject=*/3, /*other=*/0, /*winner_team=*/2,
                  /*detail=*/0, /*value=*/22222);
    EventActors const actors{"grabber", "", 0, 0, "red"};

    std::optional<EventLogLine> const own =
        eventLogLineFor(event, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "grabber grabbed the flag with 80 km/h");
    EXPECT_EQ(own->tone, AnnouncementTone::k_bad);
    ASSERT_FALSE(own->segments.empty());
    EXPECT_EQ(own->segments[0].agent, 3u);
    TextSegment const* flag_segment = nullptr;
    for (TextSegment const& segment : own->segments) {
        if (segment.text == "flag") flag_segment = &segment;
    }
    ASSERT_NE(flag_segment, nullptr) << "the flag must be its own segment, never folded into text";
    EXPECT_EQ(flag_segment->tint, SegmentTint::k_team);
    EXPECT_EQ(flag_segment->tint_value, 2u);

    std::optional<EventLogLine> const enemy =
        eventLogLineFor(event, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(concatText(*enemy), "grabber grabbed the flag with 80 km/h");
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_good);

    std::optional<EventLogLine> const teamless =
        eventLogLineFor(event, 0, /*viewer_team=*/0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(teamless.has_value());
    EXPECT_EQ(concatText(*teamless), "grabber grabbed the flag with 80 km/h");
    EXPECT_EQ(teamless->tone, AnnouncementTone::k_neutral);

    // The mph text is derived from the same public speedInUnit the doc says the line uses --
    // not a hand-copied conversion -- rounded to the nearest integer exactly like eventLogLineFor
    // documents.
    std::optional<EventLogLine> const mph =
        eventLogLineFor(event, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_mph);
    ASSERT_TRUE(mph.has_value());
    double const expected_mph = render::speedInUnit(22222.0, render::SpeedUnit::k_mph);
    std::string const expected_suffix =
        std::to_string(static_cast<long long>(std::llround(expected_mph))) + " mph";
    EXPECT_EQ(concatText(*mph), "grabber grabbed the flag with " + expected_suffix);
}

// -- k_flag_returned / k_flag_captured --------------------------------------------------------

TEST(EventLogLineForTest, FlagReturnedAndCapturedTextsAndTonesByViewerRelation) {
    EventActors const actors{"agent", "", 0, 0, "red"};

    MatchEventData const returned = makeEvent(MatchEventKind::k_flag_returned, 3, 0, 2);
    std::optional<EventLogLine> const own_return =
        eventLogLineFor(returned, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(own_return.has_value());
    EXPECT_EQ(concatText(*own_return), "agent returned the flag");
    EXPECT_EQ(own_return->tone, AnnouncementTone::k_good);

    std::optional<EventLogLine> const enemy_return =
        eventLogLineFor(returned, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(enemy_return.has_value());
    EXPECT_EQ(concatText(*enemy_return), "agent returned the flag");
    EXPECT_EQ(enemy_return->tone, AnnouncementTone::k_bad);

    MatchEventData const captured = makeEvent(MatchEventKind::k_flag_captured, 3, 0, 2);
    std::optional<EventLogLine> const own_captured =
        eventLogLineFor(captured, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(own_captured.has_value());
    EXPECT_EQ(concatText(*own_captured), "agent captured the flag");
    EXPECT_EQ(own_captured->tone, AnnouncementTone::k_bad);

    std::optional<EventLogLine> const enemy_captured =
        eventLogLineFor(captured, 0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(enemy_captured.has_value());
    EXPECT_EQ(concatText(*enemy_captured), "agent captured the flag");
    EXPECT_EQ(enemy_captured->tone, AnnouncementTone::k_good);

    // Every flag line has exactly one "flag" segment, tinted by the flag's own team -- never a
    // "your"/"enemy"/colour-word text.
    for (EventLogLine const* line : {&*own_return, &*enemy_return}) {
        int flag_segments = 0;
        for (TextSegment const& segment : line->segments) {
            EXPECT_EQ(segment.text.find("your"), std::string::npos);
            EXPECT_EQ(segment.text.find("enemy"), std::string::npos);
            if (segment.text == "flag") {
                ++flag_segments;
                EXPECT_EQ(segment.tint, SegmentTint::k_team);
                EXPECT_EQ(segment.tint_value, 2u);
            }
        }
        EXPECT_EQ(flag_segments, 1);
    }
}

// A timed return (detail == 1) drops the name and its segment entirely.
TEST(EventLogLineForTest, TimedFlagReturnDropsTheNameSegment) {
    MatchEventData const timed = makeEvent(MatchEventKind::k_flag_returned, 0, 0, 2, 1);
    EventActors const actors{"agent", "", 0, 0, "red"};
    std::optional<EventLogLine> const line =
        eventLogLineFor(timed, 0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(concatText(*line), "the flag returned");
    for (TextSegment const& segment : line->segments) EXPECT_EQ(segment.agent, 0u);
}

// -- k_flag_dropped ---------------------------------------------------------------------------

TEST(EventLogLineForTest, FlagDroppedAndThrownTextsToneAndNoSubjectStillReads) {
    EventActors const actors{"carrier", "", 0, 0, ""};

    MatchEventData const dropped =
        makeEvent(MatchEventKind::k_flag_dropped, /*subject=*/3, /*other=*/0, /*winner_team=*/2,
                  /*detail=*/0);
    std::optional<EventLogLine> const own = eventLogLineFor(
        dropped, /*viewer_agent=*/0, /*viewer_team=*/2, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(concatText(*own), "carrier dropped the flag");
    EXPECT_EQ(own->tone, AnnouncementTone::k_good) << "the flag's own team: a drop is good news";
    ASSERT_FALSE(own->segments.empty());
    EXPECT_EQ(own->segments[0].agent, 3u);

    std::optional<EventLogLine> const enemy = eventLogLineFor(
        dropped, /*viewer_agent=*/0, /*viewer_team=*/1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(enemy.has_value());
    EXPECT_EQ(enemy->tone, AnnouncementTone::k_bad) << "a numbered viewer on another team";

    MatchEventData const thrown =
        makeEvent(MatchEventKind::k_flag_dropped, /*subject=*/3, /*other=*/0, /*winner_team=*/2,
                  /*detail=*/1);
    std::optional<EventLogLine> const thrown_line = eventLogLineFor(
        thrown, /*viewer_agent=*/0, /*viewer_team=*/0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(thrown_line.has_value());
    EXPECT_EQ(concatText(*thrown_line), "carrier threw the flag");
    EXPECT_EQ(thrown_line->tone, AnnouncementTone::k_neutral) << "a teamless/spectating viewer";
    TextSegment const* flag_segment = nullptr;
    for (TextSegment const& segment : thrown_line->segments) {
        if (segment.text == "flag") flag_segment = &segment;
    }
    ASSERT_NE(flag_segment, nullptr);
    EXPECT_EQ(flag_segment->tint, SegmentTint::k_team);
    EXPECT_EQ(flag_segment->tint_value, 2u);

    MatchEventData const no_subject =
        makeEvent(MatchEventKind::k_flag_dropped, /*subject=*/0, /*other=*/0, /*winner_team=*/2);
    EXPECT_TRUE(eventLogLineFor(no_subject, 0, 0, actors, render::SpeedUnit::k_kmh).has_value());
}

// -- flag wording by detail -------------------------------------------------------------------

// The name segment carrying `agent`, or nullptr when the line has none.
TextSegment const* nameSegment(EventLogLine const& line, std::uint64_t agent,
                               std::string const& name) {
    for (TextSegment const& segment : line.segments) {
        if (segment.text == name && segment.agent == agent) return &segment;
    }
    return nullptr;
}

// k_flag_taken words the take by detail: 0 grabbed, 1 picked up, 2 caught, anything else as 0;
// the speed suffix is the same for every detail.
TEST(EventLogLineForTest, FlagTakenWordsGrabbedPickedUpCaughtByDetailAndReadsUnknownAsGrabbed) {
    EventActors const actors{"grabber", "", 0, 0, "red"};
    struct Case {
        std::uint8_t detail;
        std::string verb;
    };
    for (Case const& c :
         {Case{0, "grabbed"}, Case{1, "picked up"}, Case{2, "caught"}, Case{7, "grabbed"}}) {
        MatchEventData const event =
            makeEvent(MatchEventKind::k_flag_taken, 3, 0, 2, c.detail, /*value=*/22222);
        std::optional<EventLogLine> const line =
            eventLogLineFor(event, 0, 2, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(line.has_value()) << int{c.detail};
        EXPECT_EQ(concatText(*line), "grabber " + c.verb + " the flag with 80 km/h")
            << int{c.detail};
        EXPECT_NE(nameSegment(*line, 3, "grabber"), nullptr) << int{c.detail};
        EXPECT_EQ(line->tone, AnnouncementTone::k_bad) << int{c.detail};
    }
}

// k_flag_returned: detail 0 (and unknown details) "returned the", detail 2 "intercepted the",
// both with a name segment for every subject id including 0; detail 1 the timer, no name.
TEST(EventLogLineForTest, FlagReturnedWordsReturnedInterceptedOrTimerByDetailForEverySubject) {
    EventActors const actors{"agent", "", 0, 0, "red"};
    struct Case {
        std::uint8_t detail;
        std::string verb;
    };
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{5}}) {
        for (Case const& c : {Case{0, "returned"}, Case{2, "intercepted"}, Case{7, "returned"}}) {
            MatchEventData const event =
                makeEvent(MatchEventKind::k_flag_returned, subject, 0, 2, c.detail);
            std::optional<EventLogLine> const line =
                eventLogLineFor(event, 0, 2, actors, render::SpeedUnit::k_kmh);
            ASSERT_TRUE(line.has_value()) << subject << " " << int{c.detail};
            EXPECT_EQ(concatText(*line), "agent " + c.verb + " the flag")
                << subject << " " << int{c.detail};
            EXPECT_NE(nameSegment(*line, subject, "agent"), nullptr)
                << subject << " " << int{c.detail};
            EXPECT_EQ(line->tone, AnnouncementTone::k_good);
        }
        MatchEventData const timed =
            makeEvent(MatchEventKind::k_flag_returned, subject, 0, 2, /*detail=*/1);
        std::optional<EventLogLine> const line =
            eventLogLineFor(timed, 0, 2, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(line.has_value()) << subject;
        EXPECT_EQ(concatText(*line), "the flag returned") << subject;
        EXPECT_EQ(nameSegment(*line, subject, "agent"), nullptr) << subject;
    }
}

// k_flag_dropped reads for every subject id, 0 included: detail 0 "dropped", detail 1 "threw",
// with the subject's name segment.
TEST(EventLogLineForTest, FlagDroppedAndThrownReadForSubjectZeroAndNonZero) {
    EventActors const actors{"carrier", "", 0, 0, ""};
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{3}}) {
        for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
            MatchEventData const event =
                makeEvent(MatchEventKind::k_flag_dropped, subject, 0, 2, detail);
            std::optional<EventLogLine> const line =
                eventLogLineFor(event, 0, 1, actors, render::SpeedUnit::k_kmh);
            ASSERT_TRUE(line.has_value()) << subject << " " << int{detail};
            EXPECT_EQ(concatText(*line),
                      detail == 0 ? "carrier dropped the flag" : "carrier threw the flag")
                << subject;
            EXPECT_NE(nameSegment(*line, subject, "carrier"), nullptr) << subject;
            EXPECT_EQ(line->tone, AnnouncementTone::k_bad) << subject;
        }
    }
}

// Every real weapon::ProjectileType byte tints the kill weapon segment k_projectile with that exact
// byte (not just k_disc, as KillNamesTheWeaponAndTonesByViewerRelation above already checks); every
// byte at or past toUnderlying(weapon::ProjectileType::k_count) (k_kill_detail_melee,
// k_kill_detail_environment, and the boundary value toUnderlying(weapon::ProjectileType::k_count)
// itself) leaves it untinted.
TEST(EventLogLineForTest, EveryProjectileKindTintsTheKillWeaponUntintedAtAndPastTheKindCount) {
    EventActors const actors{"victim", "killer", 2, 1, ""};

    for (std::uint8_t detail = 0; detail < toUnderlying(weapon::WeaponType::k_count); ++detail) {
        MatchEventData const event = makeEvent(MatchEventKind::k_kill, 9, 4, 1, detail);
        std::optional<EventLogLine> const line =
            eventLogLineFor(event, 4, 1, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(line.has_value()) << "detail " << static_cast<int>(detail);
        TextSegment const& weapon = line->segments.back();
        EXPECT_EQ(weapon.tint, SegmentTint::k_weapon) << "detail " << static_cast<int>(detail);
        EXPECT_EQ(weapon.tint_value, detail) << "detail " << static_cast<int>(detail);
    }

    for (std::uint8_t const detail :
         {k_kill_detail_melee, k_kill_detail_environment,
          static_cast<std::uint8_t>(toUnderlying(weapon::WeaponType::k_count))}) {
        MatchEventData const event = makeEvent(MatchEventKind::k_kill, 9, 4, 1, detail);
        std::optional<EventLogLine> const line =
            eventLogLineFor(event, 4, 1, actors, render::SpeedUnit::k_kmh);
        ASSERT_TRUE(line.has_value()) << "detail " << static_cast<int>(detail);
        if (detail == k_kill_detail_environment) {
            // The k.o.'d-out branch never builds a weapon segment at all.
            EXPECT_EQ(concatText(*line), "victim k-ed out");
            continue;
        }
        TextSegment const& weapon = line->segments.back();
        EXPECT_EQ(weapon.tint, SegmentTint::k_none) << "detail " << static_cast<int>(detail);
    }
}

// Every flag kind's one "flag" segment tints k_team with the flag's own team the same way for
// every viewer class -- a numbered viewer on the flag's own team, a numbered viewer on another
// team, and a spectator (k_spectator_team, distinct from the teamless/0 cases the tests above
// already cover) alike -- only the line's tone differs, per detail::flagTone's own table.
TEST(EventLogLineForTest, EveryFlagKindTintsTheFlagTheSameForEveryViewerClassIncludingASpectator) {
    EventActors const actors{"agent", "", 0, 0, ""};
    constexpr std::uint8_t k_flag_team = 2;
    constexpr std::uint8_t k_enemy_team = 1;
    struct Case {
        MatchEventKind kind;
        AnnouncementTone own_tone;
        AnnouncementTone enemy_tone;
    };
    Case const cases[] = {
        {MatchEventKind::k_flag_taken, AnnouncementTone::k_bad, AnnouncementTone::k_good},
        {MatchEventKind::k_flag_returned, AnnouncementTone::k_good, AnnouncementTone::k_bad},
        {MatchEventKind::k_flag_captured, AnnouncementTone::k_bad, AnnouncementTone::k_good},
        {MatchEventKind::k_flag_dropped, AnnouncementTone::k_good, AnnouncementTone::k_bad},
    };
    for (Case const& c : cases) {
        MatchEventData const event =
            makeEvent(c.kind, /*subject=*/3, /*other=*/0, k_flag_team, /*detail=*/0,
                      /*value=*/1000);
        for (std::uint8_t const viewer_team : {k_flag_team, k_enemy_team, k_spectator_team}) {
            std::optional<EventLogLine> const line =
                eventLogLineFor(event, 0, viewer_team, actors, render::SpeedUnit::k_kmh);
            ASSERT_TRUE(line.has_value())
                << "kind " << static_cast<int>(c.kind) << " viewer " << int{viewer_team};
            TextSegment const* flag_segment = nullptr;
            for (TextSegment const& segment : line->segments) {
                if (segment.text == "flag") flag_segment = &segment;
            }
            ASSERT_NE(flag_segment, nullptr)
                << "kind " << static_cast<int>(c.kind) << " viewer " << int{viewer_team};
            EXPECT_EQ(flag_segment->tint, SegmentTint::k_team);
            EXPECT_EQ(flag_segment->tint_value, k_flag_team);

            AnnouncementTone expected_tone;
            if (viewer_team == k_flag_team) {
                expected_tone = c.own_tone;
            } else if (viewer_team == k_spectator_team) {
                expected_tone = AnnouncementTone::k_neutral;
            } else {
                expected_tone = c.enemy_tone;
            }
            EXPECT_EQ(line->tone, expected_tone)
                << "kind " << static_cast<int>(c.kind) << " viewer " << int{viewer_team};
        }
    }
}

// -- k_player_joined / k_player_left / k_team_joined -------------------------------------------

TEST(EventLogLineForTest, PlayerJoinedLeftAndTeamJoinedTexts) {
    EventActors const actors{"newbie", "", 0, 0, "blue"};

    MatchEventData const joined = makeEvent(MatchEventKind::k_player_joined, 5, 0, 0);
    std::optional<EventLogLine> const joined_line =
        eventLogLineFor(joined, 0, 0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(joined_line.has_value());
    EXPECT_EQ(concatText(*joined_line), "newbie connected");
    EXPECT_EQ(joined_line->tone, AnnouncementTone::k_neutral);
    ASSERT_FALSE(joined_line->segments.empty());
    EXPECT_EQ(joined_line->segments[0].agent, 5u);

    MatchEventData const left = makeEvent(MatchEventKind::k_player_left, 5, 0, 0);
    std::optional<EventLogLine> const left_line =
        eventLogLineFor(left, 0, 0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(left_line.has_value());
    EXPECT_EQ(concatText(*left_line), "newbie disconnected");
    EXPECT_EQ(left_line->tone, AnnouncementTone::k_neutral);

    MatchEventData const team_joined = makeEvent(MatchEventKind::k_team_joined, 5, 0, 2);
    std::optional<EventLogLine> const team_line =
        eventLogLineFor(team_joined, 0, 0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(team_line.has_value());
    EXPECT_EQ(concatText(*team_line), "newbie joined blue");
    EXPECT_EQ(team_line->tone, AnnouncementTone::k_neutral);

    MatchEventData const spectate =
        makeEvent(MatchEventKind::k_team_joined, 5, 0, k_spectator_team);
    std::optional<EventLogLine> const spectate_line =
        eventLogLineFor(spectate, 0, 0, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(spectate_line.has_value());
    EXPECT_EQ(concatText(*spectate_line), "newbie is spectating");
}

// -- round-taxonomy kinds ---------------------------------------------------------------------

TEST(EventLogLineForTest, RoundTaxonomyKindsReturnNullopt) {
    EventActors const actors{"a", "b", 0, 0, ""};
    for (MatchEventKind kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_round_end, MatchEventKind::k_match_end,
          MatchEventKind::k_up_next, MatchEventKind::k_elimination}) {
        MatchEventData const event = makeEvent(kind, 1, 2, 0);
        EXPECT_FALSE(eventLogLineFor(event, 0, 0, actors, render::SpeedUnit::k_kmh).has_value())
            << static_cast<int>(kind);
    }
}

// the banner announces overtime; the feed stays silent for every viewer.
TEST(EventLogLineForTest, OvertimeReturnsNulloptForEveryViewer) {
    EventActors const actors{"", "", 0, 0, ""};
    MatchEventData const event = makeEvent(MatchEventKind::k_overtime, 0, 0, 0);
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_FALSE(eventLogLineFor(event, 5, team, actors, render::SpeedUnit::k_kmh).has_value())
            << static_cast<int>(team);
    }
}

// the banner announces the map end; the feed stays silent for every viewer.
TEST(EventLogLineForTest, MapEndReturnsNulloptForEveryViewer) {
    EventActors const actors{"", "", 0, 0, ""};
    MatchEventData const event = makeEvent(MatchEventKind::k_map_end, 5, 0, 1, 0, 2);
    for (std::uint64_t const viewer : {std::uint64_t{5}, std::uint64_t{6}}) {
        EXPECT_FALSE(
            eventLogLineFor(event, viewer, 1, actors, render::SpeedUnit::k_kmh).has_value());
    }
}

// the banner announces the countdown; the feed stays silent for every viewer and value.
TEST(EventLogLineForTest, CountdownReturnsNulloptForEveryViewer) {
    EventActors const actors{"", "", 0, 0, ""};
    for (std::int32_t const value : {3, 2, 1, 0}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_countdown;
        event.value = value;
        for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            EXPECT_FALSE(
                eventLogLineFor(event, 5, team, actors, render::SpeedUnit::k_kmh).has_value())
                << value;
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
    }
}

}  // namespace
}  // namespace unbound::ui
