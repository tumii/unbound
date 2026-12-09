/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/session_derivations.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/ui/feed_timing.hpp"
#include "src/unbound/ui/flag_announcement.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

// session_derivations.hpp's own Doxygen: scoreRowsFrom's roster-wins/bot-naming-fallback/
// spectator-drop/ordering rules, chatOverlayLinesFrom's sender colour/scope colour/spectator tag/
// alpha-by-age rules, and eventLogFrom/announcementsFrom's flag-kind filter and visible-line caps.
namespace unbound::ui {
namespace {

// A stand-in for render/visuals.hpp's chatLineColor, injected exactly like the production caller
// does (the render/entity_effects.hpp addWeaponBoxes/color_for_weapon precedent this header's own
// doc cites) -- lets the test see that chatOverlayLinesFrom actually calls through the pointer
// with the arguments it documents, rather than deriving a colour some other way.
SegmentColor stubScopeColor(ChatScope scope, std::uint8_t sender_team, std::uint8_t own_team,
                            ColorPalette const& /*palette*/) {
    return SegmentColor{static_cast<std::uint8_t>(scope == ChatScope::k_all ? 1 : 2), sender_team,
                        own_team};
}

// -- scoreRowsFrom --------------------------------------------------------------------------

TEST(ScoreRowsFromTest, RosterNameWinsOverBotNamingEvenWhenTheAgentIsAlsoInOthers) {
    std::vector<PlayerScore> const stats = {PlayerScore{.agent_id = 1, .score = 10}};
    std::vector<AgentIdentity> const roster = {AgentIdentity{.agent_id = 1, .name = "Alice"}};
    PlayerState bot_shaped;
    bot_shaped.spawn.agent_id = 1;
    bot_shaped.spawn.suit_type = suit::SuitType::k_medium;
    std::vector<PlayerState> const others = {bot_shaped};

    std::vector<ScoreRow> const rows =
        scoreRowsFrom(stats, roster, others, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].name, "Alice");
}

// -- scoreRowsFrom: roles ---------------------------------------------------------------------

// One team-assigned stats row per PlayerRole, each named so a row is found whatever the order.
std::vector<PlayerScore> oneRowPerRole() {
    std::vector<PlayerScore> stats;
    for (std::size_t i = 0; i < k_player_role_count; ++i) {
        auto const n = static_cast<std::int64_t>(i);
        PlayerScore s;
        s.agent_id = 10 + i;
        s.team_id = static_cast<std::uint8_t>(1 + i % 2);
        s.kills = n + 1;
        s.deaths = 2;
        s.damage_dealt = 300 + n;
        s.damage_taken = 40;
        s.top_speed_mm_s = 5000;
        s.captures = n;
        s.returns = 1;
        s.score = 7 * n;
        s.name = "p" + std::to_string(i);
        s.role = static_cast<PlayerRole>(i);
        stats.push_back(s);
    }
    return stats;
}

ScoreRow const* rowNamed(std::vector<ScoreRow> const& rows, std::string const& name) {
    for (ScoreRow const& row : rows) {
        if (row.name == name) return &row;
    }
    return nullptr;
}

TEST(ScoreRowsFromRoleTest, CtfCopiesEachRowsRole) {
    std::vector<PlayerScore> const stats = oneRowPerRole();
    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_ctf);
    ASSERT_EQ(rows.size(), stats.size());
    for (PlayerScore const& s : stats) {
        ScoreRow const* row = rowNamed(rows, s.name);
        ASSERT_NE(row, nullptr) << s.name;
        EXPECT_EQ(row->role, std::optional<PlayerRole>{s.role}) << s.name;
    }
}

TEST(ScoreRowsFromRoleTest, ModesWithoutRolesLeaveTheRoleUnset) {
    std::vector<PlayerScore> const stats = oneRowPerRole();
    for (ModeKind const mode : {ModeKind::k_tdm, ModeKind::k_roam}) {
        ASSERT_FALSE(modeHasRoles(mode));
        std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, mode);
        ASSERT_EQ(rows.size(), stats.size());
        for (ScoreRow const& row : rows) EXPECT_EQ(row.role, std::nullopt) << row.name;
    }
}

TEST(ScoreRowsFromRoleTest, TheModeChangesNoFieldButTheRole) {
    std::vector<PlayerScore> const stats = oneRowPerRole();
    std::vector<ScoreRow> const ctf = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_ctf);
    std::vector<ScoreRow> const tdm = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);
    ASSERT_EQ(ctf.size(), tdm.size());
    for (std::size_t i = 0; i < ctf.size(); ++i) EXPECT_EQ(ctf[i].name, tdm[i].name) << "order";
    for (PlayerScore const& s : stats) {
        ScoreRow const* a = rowNamed(ctf, s.name);
        ScoreRow const* b = rowNamed(tdm, s.name);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        EXPECT_EQ(a->team_id, b->team_id);
        EXPECT_EQ(a->kills, b->kills);
        EXPECT_EQ(a->deaths, b->deaths);
        EXPECT_EQ(a->damage_dealt, b->damage_dealt);
        EXPECT_EQ(a->damage_taken, b->damage_taken);
        EXPECT_EQ(a->top_speed_mm_s, b->top_speed_mm_s);
        EXPECT_EQ(a->captures, b->captures);
        EXPECT_EQ(a->returns, b->returns);
        EXPECT_EQ(a->score, b->score);
        EXPECT_EQ(a->present, b->present);
        EXPECT_EQ(a->line_position, b->line_position);
    }
}

// The fallback order the doc names: a live bot in `others` first, then `bot_suit_memory` for one
// no longer live, else "agent <id>" -- none of the three agents below has a roster entry.
TEST(ScoreRowsFromTest, BotNamingFallsBackFromOthersToMemoryToAgentId) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 2, .score = 1},
        PlayerScore{.agent_id = 3, .score = 1},
        PlayerScore{.agent_id = 4, .score = 1},
    };
    PlayerState live_bot;
    live_bot.spawn.agent_id = 2;
    live_bot.spawn.suit_type = suit::SuitType::k_medium;
    std::vector<PlayerState> const others = {live_bot};
    std::unordered_map<std::uint64_t, suit::SuitType> const memory = {{3, suit::SuitType::k_heavy}};

    std::vector<ScoreRow> const rows =
        scoreRowsFrom(stats, {}, others, memory, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 3u);
    std::vector<std::string> names;
    for (ScoreRow const& row : rows) names.push_back(row.name);
    EXPECT_NE(std::find(names.begin(), names.end(),
                        std::string(botDisplayName(suit::SuitType::k_medium))),
              names.end())
        << "the live bot (in `others`) must be named via botDisplayName";
    EXPECT_NE(
        std::find(names.begin(), names.end(), std::string(botDisplayName(suit::SuitType::k_heavy))),
        names.end())
        << "the remembered-suit bot (in `bot_suit_memory` only) must be named via botDisplayName";
    EXPECT_NE(std::find(names.begin(), names.end(), std::string("agent 4")), names.end())
        << "an agent in neither others nor memory falls back to \"agent <id>\"";
}

TEST(ScoreRowsFromTest, RowsAreOrderedByScoreDescending) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .score = 5},
        PlayerScore{.agent_id = 2, .score = 20},
    };

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].score, 20);
    EXPECT_EQ(rows[1].score, 5);
}

TEST(ScoreRowsFromTest, SpectatorRowsAreDropped) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .score = 100, .team_id = k_spectator_team},
        PlayerScore{.agent_id = 2, .score = 1, .team_id = 1},
    };

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].score, 1);
}

// A non-empty server-owned PlayerScore::name wins over a roster
// entry for the same id (the roster/bot-naming chain is only the fallback for an empty name).
TEST(ScoreRowsFromTest, ServerNameWinsOverARosterNameForTheSameId) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .score = 10, .name = "ServerName"},
    };
    std::vector<AgentIdentity> const roster = {AgentIdentity{.agent_id = 1, .name = "RosterName"}};

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, roster, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].name, "ServerName");
}

TEST(ScoreRowsFromTest, PresentIsCopiedFromPlayerScore) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .score = 10, .present = true},
        PlayerScore{.agent_id = 2, .score = 5, .present = false},
    };

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 2u);
    bool found_present = false;
    bool found_absent = false;
    for (ScoreRow const& row : rows) {
        if (row.name == "agent 1") {
            EXPECT_TRUE(row.present);
            found_present = true;
        } else if (row.name == "agent 2") {
            EXPECT_FALSE(row.present);
            found_absent = true;
        }
    }
    EXPECT_TRUE(found_present);
    EXPECT_TRUE(found_absent);
}

// ScoreRow carries no agent id; rows are told apart by the "agent <id>" fallback name.
std::int64_t linePositionOf(std::vector<ScoreRow> const& rows, std::string const& name) {
    for (ScoreRow const& row : rows) {
        if (row.name == name) return row.line_position;
    }
    ADD_FAILURE() << "no row named " << name;
    return -1;
}

TEST(ScoreRowsFromTest, LinePositionIsEachRowsPlaceInItsTeamsLine) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .team_id = 1},
        PlayerScore{.agent_id = 2, .team_id = 1},
        PlayerScore{.agent_id = 3, .team_id = 2},
    };
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> lines{};
    lines[1] = {1, 2};
    lines[2] = {3};

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, lines, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(linePositionOf(rows, "agent 1"), 1);
    EXPECT_EQ(linePositionOf(rows, "agent 2"), 2);
    EXPECT_EQ(linePositionOf(rows, "agent 3"), 1);
}

TEST(ScoreRowsFromTest, RowNotInItsTeamsLineHasLinePositionZero) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .team_id = 1},
        PlayerScore{.agent_id = 4, .team_id = 1},
        PlayerScore{.agent_id = 5, .team_id = 1},
    };
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> lines{};
    lines[1] = {1};
    lines[2] = {5};  // agent 5 is on team 1, so team 2's line does not place it

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, lines, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(linePositionOf(rows, "agent 1"), 1);
    EXPECT_EQ(linePositionOf(rows, "agent 4"), 0);
    EXPECT_EQ(linePositionOf(rows, "agent 5"), 0);
}

TEST(ScoreRowsFromTest, EmptyLinesGiveEveryRowLinePositionZero) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .team_id = 1},
        PlayerScore{.agent_id = 2, .team_id = 2},
    };

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 2u);
    for (ScoreRow const& row : rows) EXPECT_EQ(row.line_position, 0) << row.name;
}

TEST(ScoreRowsFromTest, SpectatorRowIsDroppedEvenWhenListedInALine) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .team_id = k_spectator_team},
        PlayerScore{.agent_id = 2, .team_id = 1},
    };
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> lines{};
    lines[1] = {1, 2};

    std::vector<ScoreRow> const rows = scoreRowsFrom(stats, {}, {}, {}, lines, ModeKind::k_tdm);

    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].name, "agent 2");
    EXPECT_EQ(rows[0].line_position, 2);
}

TEST(ScoreRowsFromTest, LinesDoNotChangeTheRowOrder) {
    std::vector<PlayerScore> const stats = {
        PlayerScore{.agent_id = 1, .kills = 1, .score = 5, .team_id = 1},
        PlayerScore{.agent_id = 2, .kills = 3, .score = 20, .team_id = 1},
        PlayerScore{.agent_id = 3, .kills = 2, .score = 20, .team_id = 1, .present = false},
    };
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> lines{};
    lines[1] = {1, 3, 2};

    std::vector<ScoreRow> const with_lines =
        scoreRowsFrom(stats, {}, {}, {}, lines, ModeKind::k_tdm);
    std::vector<ScoreRow> const without = scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_tdm);

    ASSERT_EQ(with_lines.size(), without.size());
    for (std::size_t i = 0; i < with_lines.size(); ++i) {
        EXPECT_EQ(with_lines[i].name, without[i].name) << i;
    }
    EXPECT_TRUE(std::is_sorted(with_lines.begin(), with_lines.end(), scoreRowBefore));
}

// -- chatOverlayLinesFrom -------------------------------------------------------------------

TEST(ChatOverlayLinesFromTest, SenderColourComesFromTheRosterAndScopeColourFromTheInjectedFn) {
    std::vector<AgentIdentity> const roster = {
        AgentIdentity{.agent_id = 7, .name = "Bob", .body_color = {10, 20, 30, 255}}};
    std::vector<ChatLineTag> const chat = {
        ChatLineTag{.from_agent = 7, .scope = ChatScope::k_all, .text = "hi", .received_at_ns = 0}};

    std::vector<ChatOverlayLine> const lines = chatOverlayLinesFrom(
        chat, roster, {}, /*viewer_team=*/0, /*now_ns=*/0, stubScopeColor, ColorPalette{});

    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].speaker, "Bob");
    EXPECT_EQ(lines[0].name_color.r, 10);
    EXPECT_EQ(lines[0].name_color.g, 20);
    EXPECT_EQ(lines[0].name_color.b, 30);
    SegmentColor const expected_line_color = stubScopeColor(ChatScope::k_all, 0, 0, ColorPalette{});
    EXPECT_EQ(lines[0].line_color.r, expected_line_color.r);
    EXPECT_EQ(lines[0].line_color.g, expected_line_color.g);
    EXPECT_EQ(lines[0].line_color.b, expected_line_color.b);
}

TEST(ChatOverlayLinesFromTest, UnknownSenderIsNamedAgentIdInLightGrey) {
    std::vector<ChatLineTag> const chat = {
        ChatLineTag{.from_agent = 42, .scope = ChatScope::k_all, .text = "x", .received_at_ns = 0}};

    std::vector<ChatOverlayLine> const lines =
        chatOverlayLinesFrom(chat, {}, {}, 0, 0, stubScopeColor, ColorPalette{});

    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].speaker, "agent 42");
    EXPECT_EQ(lines[0].name_color.r, 200);
    EXPECT_EQ(lines[0].name_color.g, 200);
    EXPECT_EQ(lines[0].name_color.b, 200);
}

TEST(ChatOverlayLinesFromTest, TheServerSentinelAgentIdIsNamedServer) {
    std::vector<ChatLineTag> const chat = {ChatLineTag{.from_agent = k_server_chat_agent_id,
                                                       .scope = ChatScope::k_all,
                                                       .text = "x",
                                                       .received_at_ns = 0}};

    std::vector<ChatOverlayLine> const lines =
        chatOverlayLinesFrom(chat, {}, {}, 0, 0, stubScopeColor, ColorPalette{});

    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].speaker, "server");
}

TEST(ChatOverlayLinesFromTest, AlphaIsOneWithinHoldAndAFullyFadedLineIsDropped) {
    std::int64_t const now_ns = 5'000'000'000;  // t = 5s
    std::vector<ChatLineTag> const chat = {
        ChatLineTag{.from_agent = 1,
                    .scope = ChatScope::k_all,
                    .text = "fresh",
                    .received_at_ns = now_ns},  // age 0
        ChatLineTag{.from_agent = 1,
                    .scope = ChatScope::k_all,
                    .text = "ancient",
                    .received_at_ns = -1'000'000'000'000LL},  // absurdly old: fully faded
    };

    std::vector<ChatOverlayLine> const lines =
        chatOverlayLinesFrom(chat, {}, {}, 0, now_ns, stubScopeColor, ColorPalette{});

    ASSERT_EQ(lines.size(), 1u) << "the fully-faded line must not be drawn at all";
    EXPECT_EQ(lines[0].text, "fresh");
    EXPECT_FLOAT_EQ(lines[0].alpha, 1.0f);
}

TEST(ChatOverlayLinesFromTest, ChatAlphaFollowsTheEventLogsFeedSchedule) {
    std::int64_t const now_ns = 100'000'000'000;  // t = 100 s
    for (double const age_s :
         {0.0, k_feed_line_hold_s, k_feed_line_hold_s + k_feed_line_fade_s / 4.0,
          k_feed_line_hold_s + k_feed_line_fade_s / 2.0}) {
        std::vector<ChatLineTag> const chat = {
            ChatLineTag{.from_agent = 1,
                        .scope = ChatScope::k_all,
                        .text = "line",
                        .received_at_ns = now_ns - static_cast<std::int64_t>(age_s * 1e9)}};
        std::vector<ChatOverlayLine> const lines =
            chatOverlayLinesFrom(chat, {}, {}, 0, now_ns, stubScopeColor, ColorPalette{});
        ASSERT_EQ(lines.size(), 1u) << age_s;
        EXPECT_NEAR(lines[0].alpha, eventLogAlpha(age_s), 1e-6) << age_s;
    }
    std::vector<ChatLineTag> const faded = {ChatLineTag{
        .from_agent = 1,
        .scope = ChatScope::k_all,
        .text = "gone",
        .received_at_ns =
            now_ns - static_cast<std::int64_t>((k_feed_line_hold_s + k_feed_line_fade_s) * 1e9) -
            1}};
    EXPECT_TRUE(
        chatOverlayLinesFrom(faded, {}, {}, 0, now_ns, stubScopeColor, ColorPalette{}).empty());
}

TEST(ChatOverlayLinesFromTest, LinesDrawOldestFirst) {
    std::vector<ChatLineTag> const chat = {
        ChatLineTag{
            .from_agent = 1, .scope = ChatScope::k_all, .text = "older", .received_at_ns = 1000},
        ChatLineTag{
            .from_agent = 1, .scope = ChatScope::k_all, .text = "newer", .received_at_ns = 2000},
    };

    std::vector<ChatOverlayLine> const lines =
        chatOverlayLinesFrom(chat, {}, {}, 0, /*now_ns=*/2000, stubScopeColor, ColorPalette{});

    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0].text, "older");
    EXPECT_EQ(lines[1].text, "newer");
}

// ChatOverlayLine::spectator_tag's own doc: true only for a non-server, ALL-CHAT spectator.
TEST(ChatOverlayLinesFromTest, SpectatorTagOnlyForANonServerAllChatSpectator) {
    std::vector<PlayerScore> const spectating = {
        PlayerScore{.agent_id = 1, .team_id = k_spectator_team}};
    std::vector<PlayerScore> const not_spectating = {PlayerScore{.agent_id = 1, .team_id = 1}};

    std::vector<ChatLineTag> const all_scope = {
        ChatLineTag{.from_agent = 1, .scope = ChatScope::k_all, .text = "x", .received_at_ns = 0}};
    std::vector<ChatLineTag> const team_scope = {
        ChatLineTag{.from_agent = 1, .scope = ChatScope::k_team, .text = "x", .received_at_ns = 0}};

    std::vector<ChatOverlayLine> const spectating_all =
        chatOverlayLinesFrom(all_scope, {}, spectating, 0, 0, stubScopeColor, ColorPalette{});
    ASSERT_EQ(spectating_all.size(), 1u);
    EXPECT_TRUE(spectating_all[0].spectator_tag);

    std::vector<ChatOverlayLine> const spectating_team =
        chatOverlayLinesFrom(team_scope, {}, spectating, 0, 0, stubScopeColor, ColorPalette{});
    ASSERT_EQ(spectating_team.size(), 1u);
    EXPECT_FALSE(spectating_team[0].spectator_tag) << "spectator_tag is documented all-chat only";

    std::vector<ChatOverlayLine> const not_spectating_all =
        chatOverlayLinesFrom(all_scope, {}, not_spectating, 0, 0, stubScopeColor, ColorPalette{});
    ASSERT_EQ(not_spectating_all.size(), 1u);
    EXPECT_FALSE(not_spectating_all[0].spectator_tag);
}

// -- eventLogFrom ---------------------------------------------------------------------------

MatchEventTag makeJoinTag(std::uint64_t subject_agent, std::int64_t received_at_ns) {
    MatchEventData event;
    event.kind = MatchEventKind::k_player_joined;
    event.subject_agent = subject_agent;
    return MatchEventTag{event, received_at_ns};
}

// Concatenates every segment's own text, exactly what the feed line draws left-to-right (mirrors
// ui/event_log_test.cc's own helper, over render::HudAnnouncement's plain HudTextSegment here).
std::string concatText(HudAnnouncement const& line) {
    std::string text;
    for (HudTextSegment const& segment : line.segments) text += segment.text;
    return text;
}

TEST(EventLogFromTest, NewestFirstAndAFullyFadedLineIsDropped) {
    std::int64_t const now_ns = 5'000'000'000;
    std::vector<MatchEventTag> const events = {
        makeJoinTag(1, /*received_at_ns=*/4'000'000'000),         // age 1s: alive
        makeJoinTag(2, /*received_at_ns=*/4'500'000'000),         // age 0.5s: alive, newer
        makeJoinTag(3, /*received_at_ns=*/-1'000'000'000'000LL),  // fully faded
    };

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, /*viewer_agent=*/0, /*viewer_team=*/0,
                     render::SpeedUnit::k_kmh, now_ns, ColorPalette{});

    ASSERT_EQ(log.size(), 2u) << "the fully-faded event must be dropped";
    // No roster entry for either agent -- the "agent <id>" fallback names each line uniquely, so
    // the concatenated text alone tells the two apart and pins the newest-first order.
    EXPECT_EQ(concatText(log[0]), "agent 2 connected") << "the NEWER event must draw first";
    EXPECT_EQ(concatText(log[1]), "agent 1 connected");
}

TEST(EventLogFromTest, CapsAtMaxVisibleLines) {
    std::vector<MatchEventTag> events;
    std::size_t const total = k_event_log_max_visible + 2;
    for (std::size_t i = 0; i < total; ++i) {
        events.push_back(makeJoinTag(i + 1, static_cast<std::int64_t>(i) * 1'000'000'000));
    }
    std::int64_t const now_ns = static_cast<std::int64_t>(total - 1) * 1'000'000'000;

    std::vector<HudAnnouncement> const log = eventLogFrom(
        events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, now_ns, ColorPalette{});

    EXPECT_EQ(log.size(), k_event_log_max_visible);
}

// -- eventLogFrom: a same-arrival run of bot team joins folds into one line -----------------

MatchEventTag makeTeamJoinTag(std::uint64_t subject_agent, std::uint8_t team,
                              std::int64_t received_at_ns) {
    MatchEventData event;
    event.kind = MatchEventKind::k_team_joined;
    event.subject_agent = subject_agent;
    event.winner_team = team;
    return MatchEventTag{event, received_at_ns};
}

// `count` bot joins (agents first_agent..) of `team`, all received at `received_at_ns`.
void appendBotJoins(std::vector<MatchEventTag>* events, std::uint64_t first_agent, int count,
                    std::uint8_t team, std::int64_t received_at_ns) {
    for (int i = 0; i < count; ++i)
        events->push_back(
            makeTeamJoinTag(first_agent + static_cast<std::uint64_t>(i), team, received_at_ns));
}

std::vector<HudAnnouncement> logAt(std::vector<MatchEventTag> const& events,
                                   std::vector<AgentIdentity> const& roster, std::int64_t now_ns) {
    return eventLogFrom(events, roster, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, now_ns,
                        ColorPalette{});
}

std::string foldedText(int count, std::uint8_t team) {
    return std::to_string(count) + " bots joined " + std::string(k_team_names[team]);
}

constexpr std::int64_t k_arrival_ns = 1'000'000'000;

TEST(EventLogFromBotFoldTest, SixteenBotJoinsOfOneTeamAndArrivalAreOneNeutralLine) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 16, 1, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 1u);
    EXPECT_EQ(concatText(log[0]), foldedText(16, 1));
    ASSERT_FALSE(log[0].segments.empty());
    EXPECT_EQ(log[0].segments.back().glyph, render::FeedGlyph::k_blank);
    EXPECT_EQ(log[0].tone, AnnouncementTone::k_neutral);
}

TEST(EventLogFromBotFoldTest, TheFoldedTextSegmentIsUntinted) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 3, 2, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 1u);
    for (HudTextSegment const& s : log[0].segments) {
        if (s.glyph == render::FeedGlyph::k_none) EXPECT_FALSE(s.color.has_value()) << s.text;
    }
}

TEST(EventLogFromBotFoldTest, TeamZeroIsNamedMerc) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 2, 0, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 1u);
    EXPECT_EQ(concatText(log[0]), foldedText(2, 0));
}

TEST(EventLogFromBotFoldTest, TwoBotJoinsFoldAndOneKeepsTheOrdinaryLine) {
    std::vector<MatchEventTag> two;
    appendBotJoins(&two, 10, 2, 1, k_arrival_ns);
    std::vector<HudAnnouncement> const folded = logAt(two, {}, k_arrival_ns);
    ASSERT_EQ(folded.size(), 1u);
    EXPECT_EQ(concatText(folded[0]), foldedText(2, 1));

    std::vector<MatchEventTag> one;
    appendBotJoins(&one, 10, 1, 1, k_arrival_ns);
    std::vector<HudAnnouncement> const single = logAt(one, {}, k_arrival_ns);
    ASSERT_EQ(single.size(), 1u);
    EXPECT_EQ(single[0].segments.size(), logAt({two[0]}, {}, k_arrival_ns)[0].segments.size());
    EXPECT_EQ(concatText(single[0]).find(" bots joined "), std::string::npos);
}

TEST(EventLogFromBotFoldTest, AHumanBetweenTwoBotJoinsKeepsThreeLines) {
    std::uint64_t const human = 50;
    std::vector<AgentIdentity> const roster = {AgentIdentity{.agent_id = human, .name = "Ann"}};
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 1, 1, k_arrival_ns);
    events.push_back(makeTeamJoinTag(human, 1, k_arrival_ns));
    appendBotJoins(&events, 11, 1, 1, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, roster, k_arrival_ns);
    ASSERT_EQ(log.size(), 3u);
    for (HudAnnouncement const& line : log)
        EXPECT_EQ(concatText(line).find(" bots joined "), std::string::npos) << concatText(line);
}

TEST(EventLogFromBotFoldTest, AdjacentRunsOfDifferentTeamsFoldSeparately) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 3, 1, k_arrival_ns);
    appendBotJoins(&events, 20, 2, 2, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 2u);
    std::vector<std::string> texts = {concatText(log[0]), concatText(log[1])};
    std::sort(texts.begin(), texts.end());
    std::vector<std::string> expected = {foldedText(3, 1), foldedText(2, 2)};
    std::sort(expected.begin(), expected.end());
    EXPECT_EQ(texts, expected);
}

TEST(EventLogFromBotFoldTest, SameTeamAtDifferentArrivalsIsNotFolded) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 1, 1, k_arrival_ns);
    appendBotJoins(&events, 11, 1, 1, k_arrival_ns + 1);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns + 1);
    ASSERT_EQ(log.size(), 2u);
    for (HudAnnouncement const& line : log)
        EXPECT_EQ(concatText(line).find(" bots joined "), std::string::npos) << concatText(line);
}

TEST(EventLogFromBotFoldTest, BotJoinsToSpectatorsAreNotFolded) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 3, k_spectator_team, k_arrival_ns);
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 3u);
    for (HudAnnouncement const& line : log)
        EXPECT_EQ(concatText(line).find(" bots joined "), std::string::npos) << concatText(line);
}

TEST(EventLogFromBotFoldTest, TheFoldTakesOneSlotBeforeTheVisibleCap) {
    std::vector<MatchEventTag> events;
    appendBotJoins(&events, 10, 12, 1, k_arrival_ns);
    for (std::uint64_t i = 0; i < 3; ++i) {
        MatchEventData kill;
        kill.kind = MatchEventKind::k_kill;
        kill.subject_agent = 100 + i;
        kill.other_agent = 200 + i;
        events.push_back(MatchEventTag{kill, k_arrival_ns});
    }
    ASSERT_GE(k_event_log_max_visible, 4u) << "test setup: the cap must leave room for 4 lines";
    std::vector<HudAnnouncement> const log = logAt(events, {}, k_arrival_ns);
    ASSERT_EQ(log.size(), 4u);
    EXPECT_EQ(concatText(log.back()), foldedText(12, 1)) << "the fold is the oldest line";
}

// A kill line's weapon segment (ui::TextSegment::tint == k_weapon)
// resolves to weapon::color(tint_value)'s own r, g, b bytes, not the line's own tone colour.
TEST(EventLogFromTest, AKillLinesWeaponSegmentResolvesToTheWeaponsColour) {
    MatchEventData event;
    event.kind = MatchEventKind::k_kill;
    event.subject_agent = 1;
    event.other_agent = 2;
    event.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s);
    std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, /*viewer_agent=*/0, /*viewer_team=*/0,
                     render::SpeedUnit::k_kmh, /*now_ns=*/0, ColorPalette{});

    ASSERT_EQ(log.size(), 1u);
    HudTextSegment const* weapon_segment = nullptr;
    for (HudTextSegment const& segment : log[0].segments) {
        if (segment.text ==
            " " + std::string(weapon::displayName(weapon::WeaponType::k_disc_launcher_s)) + " ") {
            weapon_segment = &segment;
        }
    }
    ASSERT_NE(weapon_segment, nullptr);
    ASSERT_TRUE(weapon_segment->color.has_value());
    Color const expected = weapon::color(weapon::WeaponType::k_disc_launcher_s);
    EXPECT_EQ(weapon_segment->color->r, expected.r);
    EXPECT_EQ(weapon_segment->color->g, expected.g);
    EXPECT_EQ(weapon_segment->color->b, expected.b);
}

// A flag line's "flag" segment (tint == k_team) resolves to the palette's effect colour of
// winner_team; a viewer
// on the roster naming the SAME agent that grabbed carries its own roster colour on the name
// segment regardless (agent wins over tint -- moot for "flag" itself, which never carries an
// agent, but exercised here on the subject's own name segment sitting right beside it).
TEST(EventLogFromTest, AFlagLinesFlagSegmentResolvesToTheTeamPaletteColourAndAgentWinsOverTint) {
    std::vector<AgentIdentity> const roster = {
        AgentIdentity{.agent_id = 5, .name = "Grabber", .body_color = {9, 8, 7, 255}}};
    MatchEventData event;
    event.kind = MatchEventKind::k_flag_taken;
    event.subject_agent = 5;
    event.winner_team = 2;
    std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, roster, {}, {}, {}, /*viewer_agent=*/0, /*viewer_team=*/0,
                     render::SpeedUnit::k_kmh, /*now_ns=*/0, ColorPalette{});

    ASSERT_EQ(log.size(), 1u);
    HudTextSegment const* flag_segment = nullptr;
    HudTextSegment const* name_segment = nullptr;
    for (HudTextSegment const& segment : log[0].segments) {
        if (segment.text == flagTagSegment(2).text) flag_segment = &segment;
        if (segment.text == "Grabber") name_segment = &segment;
    }
    ASSERT_NE(flag_segment, nullptr);
    ASSERT_TRUE(flag_segment->color.has_value());
    Color const expected = paletteTeam(ColorPalette{}, 2).effect;
    EXPECT_EQ(flag_segment->color->r, expected.r);
    EXPECT_EQ(flag_segment->color->g, expected.g);
    EXPECT_EQ(flag_segment->color->b, expected.b);

    ASSERT_NE(name_segment, nullptr);
    ASSERT_TRUE(name_segment->color.has_value());
    EXPECT_EQ(name_segment->color->r, 9);
    EXPECT_EQ(name_segment->color->g, 8);
    EXPECT_EQ(name_segment->color->b, 7);
}

// Every weapon byte resolves to that weapon's own colour, not just the disc launcher's.
TEST(EventLogFromTest, EveryWeaponsKillSegmentResolvesToItsOwnColour) {
    for (std::uint8_t kind = 0; kind < toUnderlying(weapon::WeaponType::k_count); ++kind) {
        MatchEventData event;
        event.kind = MatchEventKind::k_kill;
        event.subject_agent = 1;
        event.other_agent = 2;
        event.detail = kind;
        std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

        std::vector<HudAnnouncement> const log =
            eventLogFrom(events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 0, ColorPalette{});
        ASSERT_EQ(log.size(), 1u) << "kind " << static_cast<int>(kind);
        std::string const tag =
            " " + std::string(weapon::displayName(static_cast<weapon::WeaponType>(kind))) + " ";
        HudTextSegment const* tag_segment = nullptr;
        for (HudTextSegment const& segment : log[0].segments) {
            if (segment.text == tag) tag_segment = &segment;
        }
        ASSERT_NE(tag_segment, nullptr) << "kind " << static_cast<int>(kind);
        HudTextSegment const& tag_run = *tag_segment;
        ASSERT_TRUE(tag_run.color.has_value()) << "kind " << static_cast<int>(kind);
        Color const expected = weapon::color(static_cast<weapon::WeaponType>(kind));
        EXPECT_EQ(tag_run.color->r, expected.r) << "kind " << static_cast<int>(kind);
        EXPECT_EQ(tag_run.color->g, expected.g) << "kind " << static_cast<int>(kind);
        EXPECT_EQ(tag_run.color->b, expected.b) << "kind " << static_cast<int>(kind);
    }
}

// eventLogFrom's doc: eventLogLineFor never emits a k_weapon tint byte >= k_count, so a kill whose
// weapon byte is past the table carries no weapon colour on its last segment.
TEST(EventLogFromTest, AnOutOfRangeWeaponByteCarriesNoWeaponTint) {
    MatchEventData event;
    event.kind = MatchEventKind::k_kill;
    event.subject_agent = 1;
    event.other_agent = 2;
    event.detail = toUnderlying(weapon::WeaponType::k_count);
    ASSERT_NE(event.detail, k_kill_detail_melee);
    std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 0, ColorPalette{});
    ASSERT_EQ(log.size(), 1u);
    HudTextSegment const* tag_segment = nullptr;
    for (HudTextSegment const& segment : log[0].segments) {
        if (segment.text == " " + std::string(killWeaponName(event.detail)) + " ") {
            tag_segment = &segment;
        }
    }
    ASSERT_NE(tag_segment, nullptr);
    EXPECT_FALSE(tag_segment->color.has_value());
}

// Every numbered team [1, k_max_teams] resolves the "flag" segment to that team's own palette
// colour (not just team 2, the case AFlagLinesFlagSegmentResolvesToTheTeamPaletteColourAndAgent
// WinsOverTint above already covers); team 0 (MERC) and the spectator sentinel read MERC's
// effect, paletteTeam(palette, 0).effect, per this header's own doc.
TEST(EventLogFromTest, EveryNumberedTeamResolvesTheFlagColourAndNonNumberedIdsAreMercs) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        MatchEventData event;
        event.kind = MatchEventKind::k_flag_taken;
        event.winner_team = team;
        std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

        std::vector<HudAnnouncement> const log =
            eventLogFrom(events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 0, ColorPalette{});
        ASSERT_EQ(log.size(), 1u) << "team " << static_cast<int>(team);
        HudTextSegment const* flag_segment = nullptr;
        for (HudTextSegment const& segment : log[0].segments) {
            if (segment.text == flagTagSegment(team).text) flag_segment = &segment;
        }
        ASSERT_NE(flag_segment, nullptr) << "team " << static_cast<int>(team);
        ASSERT_TRUE(flag_segment->color.has_value()) << "team " << static_cast<int>(team);
        Color const expected = paletteTeam(ColorPalette{}, team).effect;
        EXPECT_EQ(flag_segment->color->r, expected.r) << "team " << static_cast<int>(team);
        EXPECT_EQ(flag_segment->color->g, expected.g) << "team " << static_cast<int>(team);
        EXPECT_EQ(flag_segment->color->b, expected.b) << "team " << static_cast<int>(team);
    }

    Color const merc = paletteTeam(ColorPalette{}, 0).effect;
    for (std::uint8_t team : {std::uint8_t{0}, k_spectator_team}) {
        MatchEventData merc_event;
        merc_event.kind = MatchEventKind::k_flag_taken;
        merc_event.winner_team = team;
        std::vector<MatchEventTag> const merc_events = {MatchEventTag{merc_event, 0}};
        std::vector<HudAnnouncement> const merc_log = eventLogFrom(
            merc_events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 0, ColorPalette{});
        ASSERT_EQ(merc_log.size(), 1u) << "team " << static_cast<int>(team);
        HudTextSegment const* flag_segment = nullptr;
        for (HudTextSegment const& segment : merc_log[0].segments) {
            if (segment.text == flagTagSegment(team).text) flag_segment = &segment;
        }
        ASSERT_NE(flag_segment, nullptr) << "team " << static_cast<int>(team);
        ASSERT_TRUE(flag_segment->color.has_value()) << "team " << static_cast<int>(team);
        EXPECT_EQ(flag_segment->color->r, merc.r) << "team " << static_cast<int>(team);
        EXPECT_EQ(flag_segment->color->g, merc.g) << "team " << static_cast<int>(team);
        EXPECT_EQ(flag_segment->color->b, merc.b) << "team " << static_cast<int>(team);
    }
}

// A melee kill's untinted weapon segment draws in the line's own tone colour: nullopt.
TEST(EventLogFromTest, AnUntintedSegmentResolvesToNulloptNotAColour) {
    MatchEventData event;
    event.kind = MatchEventKind::k_kill;
    event.subject_agent = 1;
    event.other_agent = 2;
    event.detail = k_kill_detail_melee;
    std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, /*viewer_agent=*/0, /*viewer_team=*/0,
                     render::SpeedUnit::k_kmh, /*now_ns=*/0, ColorPalette{});

    ASSERT_EQ(log.size(), 1u);
    HudTextSegment const* weapon_segment = nullptr;
    for (HudTextSegment const& segment : log[0].segments) {
        if (segment.text == " melee ") weapon_segment = &segment;
    }
    ASSERT_NE(weapon_segment, nullptr);
    EXPECT_FALSE(weapon_segment->color.has_value());
}

// Every glyph eventLogLineFor emits survives into the HUD segment with its colour resolved by its
// tint: a weapon kill's arrow halves in the weapon's colour, its skull untinted (tone colour), a
// flag line's flag in the flag team's effect colour, a join's blank untinted.
TEST(EventLogFromTest, GlyphSegmentsSurviveWithTheirTintColour) {
    MatchEventData kill;
    kill.kind = MatchEventKind::k_kill;
    kill.subject_agent = 1;
    kill.other_agent = 2;
    kill.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s);
    MatchEventData flag;
    flag.kind = MatchEventKind::k_flag_captured;
    flag.subject_agent = 1;
    flag.winner_team = 2;
    std::vector<MatchEventTag> const events = {MatchEventTag{kill, 0}, MatchEventTag{flag, 1},
                                               makeJoinTag(3, 2)};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 2, ColorPalette{});
    ASSERT_EQ(log.size(), 3u);

    auto const glyphs_of = [](HudAnnouncement const& line) {
        std::vector<HudTextSegment> out;
        for (HudTextSegment const& s : line.segments) {
            if (s.glyph != render::FeedGlyph::k_none) {
                EXPECT_TRUE(s.text.empty());
                EXPECT_FALSE(s.outline.has_value());
                out.push_back(s);
            }
        }
        return out;
    };

    std::vector<HudTextSegment> const join_glyphs = glyphs_of(log[0]);
    ASSERT_EQ(join_glyphs.size(), 1u);
    EXPECT_EQ(join_glyphs[0].glyph, render::FeedGlyph::k_blank);
    EXPECT_FALSE(join_glyphs[0].color.has_value());

    std::vector<HudTextSegment> const flag_glyphs = glyphs_of(log[1]);
    ASSERT_EQ(flag_glyphs.size(), 1u);
    EXPECT_EQ(flag_glyphs[0].glyph, render::FeedGlyph::k_flag);
    ASSERT_TRUE(flag_glyphs[0].color.has_value());
    Color const team = paletteTeam(ColorPalette{}, 2).effect;
    EXPECT_EQ(flag_glyphs[0].color->r, team.r);
    EXPECT_EQ(flag_glyphs[0].color->g, team.g);
    EXPECT_EQ(flag_glyphs[0].color->b, team.b);

    std::vector<HudTextSegment> const kill_glyphs = glyphs_of(log[2]);
    ASSERT_EQ(kill_glyphs.size(), 3u);
    EXPECT_EQ(kill_glyphs[0].glyph, render::FeedGlyph::k_arrow_shaft);
    EXPECT_EQ(kill_glyphs[1].glyph, render::FeedGlyph::k_arrow_head);
    EXPECT_EQ(kill_glyphs[2].glyph, render::FeedGlyph::k_skull);
    Color const hue = weapon::color(weapon::WeaponType::k_disc_launcher_s);
    for (std::size_t i : {std::size_t{0}, std::size_t{1}}) {
        ASSERT_TRUE(kill_glyphs[i].color.has_value()) << i;
        EXPECT_EQ(kill_glyphs[i].color->r, hue.r) << i;
        EXPECT_EQ(kill_glyphs[i].color->g, hue.g) << i;
        EXPECT_EQ(kill_glyphs[i].color->b, hue.b) << i;
    }
    EXPECT_FALSE(kill_glyphs[2].color.has_value());
}

// A name segment on a glyph line is still text with the roster colour and a team outline.
TEST(EventLogFromTest, ANameOnAGlyphLineKeepsItsColourAndOutline) {
    std::vector<AgentIdentity> const roster = {
        AgentIdentity{.agent_id = 5, .name = "Killer", .body_color = {9, 8, 7, 255}}};
    MatchEventData event;
    event.kind = MatchEventKind::k_kill;
    event.subject_agent = 1;
    event.other_agent = 5;
    event.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s);
    std::vector<MatchEventTag> const events = {MatchEventTag{event, 0}};
    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, roster, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, 0, ColorPalette{});
    ASSERT_EQ(log.size(), 1u);
    HudTextSegment const* name = nullptr;
    for (HudTextSegment const& s : log[0].segments) {
        if (s.text == "Killer") name = &s;
    }
    ASSERT_NE(name, nullptr);
    EXPECT_EQ(name->glyph, render::FeedGlyph::k_none);
    ASSERT_TRUE(name->color.has_value());
    EXPECT_EQ(name->color->r, 9);
    EXPECT_EQ(name->color->g, 8);
    EXPECT_EQ(name->color->b, 7);
    EXPECT_TRUE(name->outline.has_value());
}

// The plan's smoke: one midair kill, one crater and one catch seen by a viewer on team 1 give
// three lines, newest first, each ending in its glyph.
TEST(EventLogFromTest, SmokeMidairKillCraterAndCatchEndInTheirGlyphsNewestFirst) {
    MatchEventData midair;
    midair.kind = MatchEventKind::k_kill;
    midair.subject_agent = 1;
    midair.other_agent = 2;
    midair.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_disc_launcher_s);
    midair.value = k_kill_value_midair;
    midair.distance_mm = 40'000;
    MatchEventData crater;
    crater.kind = MatchEventKind::k_kill;
    crater.subject_agent = 3;
    crater.other_agent = 3;
    crater.detail = k_kill_detail_crater;
    MatchEventData caught;
    caught.kind = MatchEventKind::k_flag_taken;
    caught.subject_agent = 2;
    caught.winner_team = 2;
    caught.detail = 2;
    caught.distance_mm = 20'000;
    std::vector<MatchEventTag> const events = {MatchEventTag{midair, 0}, MatchEventTag{crater, 1},
                                               MatchEventTag{caught, 2}};

    std::vector<HudAnnouncement> const log =
        eventLogFrom(events, {}, {}, {}, {}, /*viewer_agent=*/7, /*viewer_team=*/1,
                     render::SpeedUnit::k_kmh, /*now_ns=*/2, ColorPalette{});
    ASSERT_EQ(log.size(), 3u);
    for (HudAnnouncement const& line : log) ASSERT_FALSE(line.segments.empty());
    EXPECT_EQ(log[0].segments.back().glyph, render::FeedGlyph::k_flag);
    EXPECT_NE(concatText(log[0]).find(" caught "), std::string::npos) << concatText(log[0]);
    EXPECT_EQ(log[1].segments.back().glyph, render::FeedGlyph::k_skull);
    EXPECT_NE(concatText(log[1]).find(" cratered"), std::string::npos) << concatText(log[1]);
    EXPECT_EQ(log[2].segments.back().glyph, render::FeedGlyph::k_skull);
    EXPECT_EQ(concatText(log[2]).rfind("(midair 40 m) ", 0), 0u) << concatText(log[2]);
}

// -- announcementsFrom -----------------------------------------------------------------------

MatchEventTag makeFlagTag(MatchEventKind kind, std::uint8_t winner_team,
                          std::int64_t received_at_ns) {
    MatchEventData event;
    event.kind = kind;
    event.subject_agent = 1;
    event.winner_team = winner_team;
    return MatchEventTag{event, received_at_ns};
}

TEST(AnnouncementsFromTest, OnlyTheThreeFlagEventKindsProduceLines) {
    std::vector<MatchEventTag> const events = {
        makeFlagTag(MatchEventKind::k_kill, 0, 0),
        makeFlagTag(MatchEventKind::k_flag_taken, 1, 0),
        makeFlagTag(MatchEventKind::k_player_joined, 0, 0),
        makeFlagTag(MatchEventKind::k_flag_returned, 1, 0),
        makeFlagTag(MatchEventKind::k_round_start, 0, 0),
        makeFlagTag(MatchEventKind::k_flag_captured, 1, 0),
    };

    std::vector<HudAnnouncement> const lines =
        announcementsFrom(events, {}, {}, {}, 2, 0, ColorPalette{});

    EXPECT_EQ(lines.size(), 3u);
}

TEST(AnnouncementsFromTest, CapsAtMaxVisibleLines) {
    std::vector<MatchEventTag> events;
    std::size_t const total = k_announce_max_visible + 2;
    for (std::size_t i = 0; i < total; ++i) {
        events.push_back(makeFlagTag(MatchEventKind::k_flag_taken, 1,
                                     static_cast<std::int64_t>(i) * 1'000'000'000));
    }
    std::int64_t const now_ns = static_cast<std::int64_t>(total - 1) * 1'000'000'000;

    std::vector<HudAnnouncement> const lines =
        announcementsFrom(events, {}, {}, {}, 2, now_ns, ColorPalette{});

    EXPECT_EQ(lines.size(), k_announce_max_visible);
}

TEST(AnnouncementsFromTest, AFullyFadedFlagEventIsDropped) {
    std::vector<MatchEventTag> const events = {
        makeFlagTag(MatchEventKind::k_flag_taken, 1, -1'000'000'000'000LL)};

    EXPECT_TRUE(
        announcementsFrom(events, {}, {}, {}, 2, /*now_ns=*/1'000'000'000, ColorPalette{}).empty());
}

}  // namespace
}  // namespace unbound::ui
