#include "src/unbound/app/match_hud_view.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/ui/shootout_line.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

namespace unbound::app {
namespace {

std::string nameOf(std::uint64_t id) { return "agent#" + std::to_string(id); }

AgentNameFn const k_names = nameOf;

std::int64_t secondsNs(double seconds) {
    return static_cast<std::int64_t>(seconds * 1'000'000'000.0);
}

MatchViewState continuousTwoTeams() {
    MatchViewState match;
    match.mode = ModeKind::k_tdm;
    match.team_count = 2;
    return match;
}

MatchViewState shootoutWithLines(MatchPhase phase) {
    MatchViewState match;
    match.mode = ModeKind::k_shootout;
    match.round_based = true;
    match.team_count = 2;
    match.phase = phase;
    match.shootout_lines[1] = {0, 3};
    match.shootout_lines[2] = {7, 2, 9};
    return match;
}

std::string lineRow(std::uint8_t team, std::vector<std::uint64_t> const& ids) {
    std::vector<std::string> names;
    for (std::uint64_t const id : ids) names.push_back(nameOf(id));
    return ui::shootoutLineText(teamDisplayName(team), names);
}

PlayerState body(std::uint64_t id, std::uint8_t team) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    return agent;
}

FlagState flagOf(std::uint8_t team, FlagPhase phase) {
    FlagState flag;
    flag.spawn.team_id = team;
    flag.live.phase = phase;
    return flag;
}

MatchEventTag tagOf(MatchEventData event, std::int64_t received_at_ns) {
    return MatchEventTag{.event = event, .received_at_ns = received_at_ns};
}

// A round end the local viewer (id 0, team 1) reads as won.
MatchEventData roundWon() {
    return MatchEventData{.kind = MatchEventKind::k_round_end, .winner_team = 1};
}

MatchViewState withEvents(std::vector<MatchEventTag> events) {
    MatchViewState match = continuousTwoTeams();
    match.local_agent_id = 0;
    match.local_team = 1;
    match.events = std::move(events);
    return match;
}

MatchHudView at(MatchViewState const& match, std::int64_t now_ns) {
    return matchHudViewFrom(match, MatchHudContext{.now_ns = now_ns}, k_names);
}

// --- show and the copied fields ------------------------------------------------------------

TEST(MatchHudViewShowTest, RoundBasedWithoutTeamsShows) {
    MatchViewState match;
    match.round_based = true;
    match.team_count = 0;
    EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).show);
}

TEST(MatchHudViewShowTest, ContinuousWithTeamsShows) {
    EXPECT_TRUE(matchHudViewFrom(continuousTwoTeams(), {}, k_names).show);
}

TEST(MatchHudViewShowTest, ContinuousWithoutTeamsHides) {
    MatchViewState match;
    match.mode = ModeKind::k_roam;
    EXPECT_FALSE(matchHudViewFrom(match, {}, k_names).show);
}

TEST(MatchHudViewShowTest, NotAllowedHidesEveryShape) {
    MatchViewState round_based;
    round_based.round_based = true;
    for (MatchViewState const& match : {round_based, continuousTwoTeams()}) {
        EXPECT_FALSE(matchHudViewFrom(match, {.allowed = false}, k_names).show);
    }
}

TEST(MatchHudViewShowTest, HiddenViewStillFillsTheOtherFields) {
    MatchViewState match = shootoutWithLines(MatchPhase::k_intermission);
    match.round_index = 4;
    match.phase_remaining_ns = secondsNs(12.5);
    match.team_scores[1] = 3;
    match.team_scores[2] = 5;
    FlagState const flags[] = {flagOf(2, FlagPhase::k_home)};
    MatchHudView const view =
        matchHudViewFrom(match, {.allowed = false, .spectating = true, .flags = flags}, k_names);
    EXPECT_FALSE(view.show);
    EXPECT_EQ(view.mode, ModeKind::k_shootout);
    EXPECT_EQ(view.round_index, 4u);
    EXPECT_TRUE(view.round_based);
    EXPECT_EQ(view.phase_name, "intermission");
    EXPECT_DOUBLE_EQ(view.phase_remaining_s, 12.5);
    EXPECT_EQ(view.team_scores, (std::vector<std::int64_t>{3, 5}));
    EXPECT_TRUE(view.spectating);
    EXPECT_EQ(view.shootout_line_rows.size(), 2u);
    EXPECT_EQ(view.flags.size(), 1u);
}

TEST(MatchHudViewFieldsTest, ModeRoundIndexAndRoundBasedAreCopied) {
    MatchViewState match;
    match.mode = ModeKind::k_duel;
    match.round_index = 7;
    match.round_based = true;
    MatchHudView const view = matchHudViewFrom(match, {}, k_names);
    EXPECT_EQ(view.mode, ModeKind::k_duel);
    EXPECT_EQ(view.round_index, 7u);
    EXPECT_TRUE(view.round_based);
}

TEST(MatchHudViewFieldsTest, SpectatingComesFromTheContext) {
    EXPECT_TRUE(matchHudViewFrom(continuousTwoTeams(), {.spectating = true}, k_names).spectating);
    EXPECT_FALSE(matchHudViewFrom(continuousTwoTeams(), {.spectating = false}, k_names).spectating);
}

// --- phase and overtime --------------------------------------------------------------------

TEST(MatchHudViewPhaseTest, PhaseNameForEachPhase) {
    MatchViewState match = continuousTwoTeams();
    match.phase = MatchPhase::k_warmup;
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).phase_name, "warmup");
    match.phase = MatchPhase::k_live;
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).phase_name, "live");
    match.phase = MatchPhase::k_intermission;
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).phase_name, "intermission");
}

TEST(MatchHudViewPhaseTest, OvertimeOnlyForANonNoneKindInLive) {
    MatchViewState match = continuousTwoTeams();
    match.phase = MatchPhase::k_live;
    match.overtime = OvertimeKind::k_none;
    EXPECT_FALSE(matchHudViewFrom(match, {}, k_names).overtime);
    for (OvertimeKind const kind : {OvertimeKind::k_sudden_death, OvertimeKind::k_flag_held}) {
        match.overtime = kind;
        match.phase = MatchPhase::k_live;
        EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).overtime);
        match.phase = MatchPhase::k_warmup;
        EXPECT_FALSE(matchHudViewFrom(match, {}, k_names).overtime);
        match.phase = MatchPhase::k_intermission;
        EXPECT_FALSE(matchHudViewFrom(match, {}, k_names).overtime);
    }
}

// --- team scores ---------------------------------------------------------------------------

TEST(MatchHudViewScoresTest, OneScorePerTeamTeamOneFirst) {
    MatchViewState match = continuousTwoTeams();
    match.team_count = 3;
    match.team_scores = {99, 4, 8, 15, 16};
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).team_scores,
              (std::vector<std::int64_t>{4, 8, 15}));
}

TEST(MatchHudViewScoresTest, NoTeamsGiveNoScores) {
    MatchViewState match;
    match.team_scores = {5, 6, 7, 8, 9};
    EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).team_scores.empty());
}

// --- queue and up next ---------------------------------------------------------------------

TEST(MatchHudViewQueueTest, LocalIdFirstIsPlaceOne) {
    MatchViewState match = continuousTwoTeams();
    match.local_agent_id = 5;
    match.queue = {5, 6, 7};
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).queue_position, 1);
}

TEST(MatchHudViewQueueTest, LocalIdLaterIsItsOneBasedPlace) {
    MatchViewState match = continuousTwoTeams();
    match.local_agent_id = 5;
    match.queue = {6, 7, 8, 5};
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).queue_position, 4);
}

TEST(MatchHudViewQueueTest, LocalIdAbsentIsZero) {
    MatchViewState match = continuousTwoTeams();
    match.local_agent_id = 5;
    match.queue = {6, 7, 8};
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).queue_position, 0);
}

TEST(MatchHudViewQueueTest, UpNextEmptyWhenTheQueueIsNoLongerThanTheTeamCount) {
    MatchViewState match = continuousTwoTeams();
    match.queue = {6, 7};
    EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).up_next_name.empty());
}

TEST(MatchHudViewQueueTest, UpNextNamesTheEntryAfterTheDuelists) {
    MatchViewState match = continuousTwoTeams();
    match.queue = {6, 7, 8};
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).up_next_name, nameOf(8));
}

// --- front label ---------------------------------------------------------------------------

TEST(MatchHudViewFrontTest, SliceWarsWithAFrontReadsTheDocumentedFormat) {
    MatchViewState match;
    match.mode = ModeKind::k_slice_wars;
    match.round_based = true;
    match.team_count = 2;
    match.zone_owners = sliceWarsZoneOwners(5, 2);
    auto const front = sliceWarsFrontOf(match.zone_owners);
    ASSERT_TRUE(front.has_value());
    EXPECT_EQ(matchHudViewFrom(match, {}, k_names).front_label,
              "front: slice " + std::to_string(*front + 1) + "/" +
                  std::to_string(match.zone_owners.size()));
}

TEST(MatchHudViewFrontTest, SliceWarsWithEmptyOwnersHasNoLabel) {
    MatchViewState match;
    match.mode = ModeKind::k_slice_wars;
    match.round_based = true;
    match.team_count = 2;
    EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).front_label.empty());
}

TEST(MatchHudViewFrontTest, AnotherModeWithOwnersHasNoLabel) {
    MatchViewState match = continuousTwoTeams();
    match.zone_owners = sliceWarsZoneOwners(5, 2);
    EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).front_label.empty());
}

// --- shootout strip rows -------------------------------------------------------------------

TEST(MatchHudViewStripTest, ShootoutIntermissionGivesOneRowPerTeamAscending) {
    MatchViewState const match = shootoutWithLines(MatchPhase::k_intermission);
    MatchHudView const view = matchHudViewFrom(match, {}, k_names);
    ASSERT_EQ(view.shootout_line_rows.size(), 2u);
    EXPECT_EQ(view.shootout_line_rows[0], lineRow(1, match.shootout_lines[1]));
    EXPECT_EQ(view.shootout_line_rows[1], lineRow(2, match.shootout_lines[2]));
}

TEST(MatchHudViewStripTest, AnEmptyLineGivesNoRowForThatTeam) {
    MatchViewState match = shootoutWithLines(MatchPhase::k_intermission);
    match.shootout_lines[1].clear();
    MatchHudView const view = matchHudViewFrom(match, {}, k_names);
    ASSERT_EQ(view.shootout_line_rows.size(), 1u);
    EXPECT_EQ(view.shootout_line_rows[0], lineRow(2, match.shootout_lines[2]));
}

TEST(MatchHudViewStripTest, ShootoutLiveAndWarmupGiveNoRows) {
    for (MatchPhase const phase : {MatchPhase::k_live, MatchPhase::k_warmup}) {
        EXPECT_TRUE(
            matchHudViewFrom(shootoutWithLines(phase), {}, k_names).shootout_line_rows.empty());
    }
}

TEST(MatchHudViewStripTest, AnotherModeInIntermissionGivesNoRows) {
    for (ModeKind const mode : k_all_mode_kinds) {
        if (mode == ModeKind::k_shootout) continue;
        MatchViewState match = shootoutWithLines(MatchPhase::k_intermission);
        match.mode = mode;
        EXPECT_TRUE(matchHudViewFrom(match, {}, k_names).shootout_line_rows.empty())
            << modeName(mode);
    }
}

// --- banner --------------------------------------------------------------------------------

TEST(MatchHudViewBannerTest, NoEventsNoBanner) {
    MatchHudView const view = at(withEvents({}), 0);
    EXPECT_TRUE(view.banner_text.empty());
    EXPECT_FLOAT_EQ(view.banner_alpha, 0.0f);
}

TEST(MatchHudViewBannerTest, AnEventAtAgeZeroIsOpaqueWithItsBannerText) {
    MatchEventData const event = roundWon();
    std::int64_t const t0 = secondsNs(100.0);
    MatchHudView const view = at(withEvents({tagOf(event, t0)}), t0);
    MatchBanner const banner = matchBannerFor(event, {0, 1});
    ASSERT_NE(banner.kind, MatchBannerKind::k_none);
    ASSERT_FALSE(banner.shows_round);
    EXPECT_EQ(view.banner_text, std::string(banner.text));
    EXPECT_FLOAT_EQ(view.banner_alpha, 1.0f);
    EXPECT_FLOAT_EQ(view.banner_color.r, banner.color.r);
    EXPECT_FLOAT_EQ(view.banner_color.g, banner.color.g);
    EXPECT_FLOAT_EQ(view.banner_color.b, banner.color.b);
    EXPECT_FLOAT_EQ(view.banner_color.a, 1.0f);
}

TEST(MatchHudViewBannerTest, ARoundStartAppendsItsRoundIndexPlusOne) {
    MatchEventData const event{.kind = MatchEventKind::k_round_start,
                               .round_index = 6,
                               .subject_agent = 0,
                               .other_agent = 1};
    MatchBanner const banner = matchBannerFor(event, {0, 1});
    ASSERT_TRUE(banner.shows_round);
    MatchHudView const view = at(withEvents({tagOf(event, 0)}), 0);
    EXPECT_EQ(view.banner_text, std::string(banner.text) + " 7");
}

TEST(MatchHudViewBannerTest, AtExactlyTheHoldItIsStillOpaque) {
    MatchHudView const view =
        at(withEvents({tagOf(roundWon(), 0)}), secondsNs(k_match_banner_hold_s));
    EXPECT_FALSE(view.banner_text.empty());
    EXPECT_FLOAT_EQ(view.banner_alpha, 1.0f);
}

// `banner_alpha` is a float: 1 ns of fade is below its resolution near 1, so the fade is checked
// to have begun one millisecond past the hold.
TEST(MatchHudViewBannerTest, PastTheHoldItFades) {
    std::int64_t const hold = secondsNs(k_match_banner_hold_s);
    MatchHudView const just_past = at(withEvents({tagOf(roundWon(), 0)}), hold + 1);
    EXPECT_FALSE(just_past.banner_text.empty());
    EXPECT_LE(just_past.banner_alpha, 1.0f);
    EXPECT_GT(just_past.banner_alpha, 0.0f);

    MatchHudView const fading = at(withEvents({tagOf(roundWon(), 0)}), hold + 1'000'000);
    EXPECT_FALSE(fading.banner_text.empty());
    EXPECT_LT(fading.banner_alpha, 1.0f);
    EXPECT_GT(fading.banner_alpha, 0.0f);
}

TEST(MatchHudViewBannerTest, OneNanosecondBeforeHoldPlusFadeItStillCounts) {
    std::int64_t const end = secondsNs(k_match_banner_hold_s + k_match_banner_fade_s);
    MatchHudView const view = at(withEvents({tagOf(roundWon(), 0)}), end - 1);
    EXPECT_FALSE(view.banner_text.empty());
    EXPECT_GT(view.banner_alpha, 0.0f);
}

TEST(MatchHudViewBannerTest, AtExactlyHoldPlusFadeThereIsNoBanner) {
    std::int64_t const end = secondsNs(k_match_banner_hold_s + k_match_banner_fade_s);
    MatchHudView const view = at(withEvents({tagOf(roundWon(), 0)}), end);
    EXPECT_TRUE(view.banner_text.empty());
    EXPECT_FLOAT_EQ(view.banner_alpha, 0.0f);
}

TEST(MatchHudViewBannerTest, AnEventThatIsNotThisViewersBusinessIsSkipped) {
    MatchEventData const elsewhere{
        .kind = MatchEventKind::k_elimination, .subject_agent = 8, .other_agent = 9};
    ASSERT_EQ(matchBannerFor(elsewhere, {0, 1}).kind, MatchBannerKind::k_none);
    MatchHudView const alone = at(withEvents({tagOf(elsewhere, 0)}), 0);
    EXPECT_TRUE(alone.banner_text.empty());
    EXPECT_FLOAT_EQ(alone.banner_alpha, 0.0f);

    MatchHudView const after = at(withEvents({tagOf(roundWon(), 0), tagOf(elsewhere, 0)}), 0);
    EXPECT_EQ(after.banner_text, std::string(matchBannerFor(roundWon(), {0, 1}).text));
}

TEST(MatchHudViewBannerTest, OfTwoCountingEventsTheLaterInTheListWins) {
    MatchEventData const overtime{.kind = MatchEventKind::k_overtime};
    std::string const won = matchBannerFor(roundWon(), {0, 1}).text;
    std::string const over = matchBannerFor(overtime, {0, 1}).text;
    ASSERT_NE(won, over);
    EXPECT_EQ(at(withEvents({tagOf(roundWon(), 0), tagOf(overtime, 0)}), 0).banner_text, over);
    EXPECT_EQ(at(withEvents({tagOf(overtime, 0), tagOf(roundWon(), 0)}), 0).banner_text, won);
}

TEST(MatchHudViewBannerTest, AnExpiredLaterEventLeavesTheEarlierCountingOne) {
    MatchEventData const overtime{.kind = MatchEventKind::k_overtime};
    std::int64_t const window = secondsNs(k_match_banner_hold_s + k_match_banner_fade_s);
    std::int64_t const now = window + secondsNs(1.0);
    // The later list entry was stamped long ago and has expired; the earlier one is fresh.
    MatchHudView const view = at(withEvents({tagOf(roundWon(), now), tagOf(overtime, 0)}), now);
    EXPECT_EQ(view.banner_text, std::string(matchBannerFor(roundWon(), {0, 1}).text));
    EXPECT_FLOAT_EQ(view.banner_alpha, 1.0f);
}

// --- flags ---------------------------------------------------------------------------------

TEST(MatchHudViewFlagsTest, OneEntryPerFlagInOrder) {
    FlagState flags[] = {flagOf(2, FlagPhase::k_home), flagOf(1, FlagPhase::k_carried),
                         flagOf(1, FlagPhase::k_dropped)};
    flags[1].live.holder = 4;
    flags[2].live.return_remaining_ns = 42'000'000'000 * ns;
    PlayerState const ego = body(4, 2);
    MatchHudView const view =
        matchHudViewFrom(continuousTwoTeams(), {.flags = flags, .ego = &ego}, k_names);
    ASSERT_EQ(view.flags.size(), 3u);
    EXPECT_EQ(view.flags[0].team_id, 2);
    EXPECT_EQ(view.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(view.flags[1].team_id, 1);
    EXPECT_EQ(view.flags[1].phase, FlagPhase::k_carried);
    EXPECT_EQ(view.flags[2].team_id, 1);
    EXPECT_EQ(view.flags[2].phase, FlagPhase::k_dropped);
}

TEST(MatchHudViewFlagsTest, HomeFlagKeepsEveryOtherFieldDefault) {
    FlagState const flags[] = {flagOf(2, FlagPhase::k_home)};
    MatchHudView const view = matchHudViewFrom(continuousTwoTeams(), {.flags = flags}, k_names);
    ASSERT_EQ(view.flags.size(), 1u);
    EXPECT_TRUE(view.flags[0].carrier_name.empty());
    EXPECT_EQ(view.flags[0].carrier_team, 0);
    EXPECT_DOUBLE_EQ(view.flags[0].return_remaining_s, 0.0);
}

TEST(MatchHudViewFlagsTest, CarriedByTheEgoTakesTheEgosTeam) {
    FlagState flags[] = {flagOf(2, FlagPhase::k_carried)};
    flags[0].live.holder = 0;  // agent id 0 is an ordinary holder
    PlayerState const ego = body(0, 1);
    PlayerState const others[] = {body(0, 3)};
    MatchHudView const view = matchHudViewFrom(
        continuousTwoTeams(), {.flags = flags, .ego = &ego, .others = others}, k_names);
    ASSERT_EQ(view.flags.size(), 1u);
    EXPECT_EQ(view.flags[0].carrier_name, nameOf(0));
    EXPECT_EQ(view.flags[0].carrier_team, 1);
}

TEST(MatchHudViewFlagsTest, CarriedByAnotherBodyTakesTheFirstMatchingBodysTeam) {
    FlagState flags[] = {flagOf(1, FlagPhase::k_carried)};
    flags[0].live.holder = 6;
    PlayerState const ego = body(1, 1);
    PlayerState const others[] = {body(5, 1), body(6, 2), body(6, 3)};
    MatchHudView const view = matchHudViewFrom(
        continuousTwoTeams(), {.flags = flags, .ego = &ego, .others = others}, k_names);
    ASSERT_EQ(view.flags.size(), 1u);
    EXPECT_EQ(view.flags[0].carrier_name, nameOf(6));
    EXPECT_EQ(view.flags[0].carrier_team, 2);
}

TEST(MatchHudViewFlagsTest, CarriedByAnUnknownIdHasTeamZeroButItsName) {
    FlagState flags[] = {flagOf(1, FlagPhase::k_carried)};
    flags[0].live.holder = 77;
    PlayerState const others[] = {body(5, 2)};
    MatchHudView const view = matchHudViewFrom(
        continuousTwoTeams(), {.flags = flags, .ego = nullptr, .others = others}, k_names);
    ASSERT_EQ(view.flags.size(), 1u);
    EXPECT_EQ(view.flags[0].carrier_name, nameOf(77));
    EXPECT_EQ(view.flags[0].carrier_team, 0);
}

TEST(MatchHudViewFlagsTest, DroppedAndFlyingFlagsReportTheirReturnSeconds) {
    FlagState flags[] = {flagOf(1, FlagPhase::k_dropped), flagOf(2, FlagPhase::k_flying)};
    flags[0].live.return_remaining_ns = 42'000'000'000 * ns;
    flags[1].live.return_remaining_ns = 1'500'000'000 * ns;
    MatchHudView const view = matchHudViewFrom(continuousTwoTeams(), {.flags = flags}, k_names);
    ASSERT_EQ(view.flags.size(), 2u);
    EXPECT_DOUBLE_EQ(view.flags[0].return_remaining_s, 42.0);
    EXPECT_TRUE(view.flags[0].carrier_name.empty());
    EXPECT_DOUBLE_EQ(view.flags[1].return_remaining_s, 1.5);
}

}  // namespace
}  // namespace unbound::app
