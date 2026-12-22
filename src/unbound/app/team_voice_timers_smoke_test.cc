/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/voice_timers.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_s = 1'000'000'000;

VoiceCall route(std::uint8_t step) {
    return VoiceCall{VoiceLineId::k_grab_route, VoiceAudience::k_team,  VoicePlacement::k_radio,
                     VoiceDirection::k_front,   VoiceDirection::k_back, step};
}

VoiceCall capper(std::uint8_t step) {
    return VoiceCall{VoiceLineId::k_capper_incoming, VoiceAudience::k_team,
                     VoicePlacement::k_radio,        VoiceDirection::k_none,
                     VoiceDirection::k_none,         step};
}

ChatLineTag tag(std::uint64_t from, std::int64_t at_ns, VoiceCall const& call) {
    ChatLineTag line;
    line.from_agent = from;
    line.scope = ChatScope::k_team;
    line.received_at_ns = at_ns;
    line.voice_call = call;
    return line;
}

PlayerScore scoreRow(std::uint64_t id, std::uint8_t team) {
    PlayerScore row;
    row.agent_id = id;
    row.team_id = team;
    return row;
}

std::string nameOf(std::uint64_t id) { return "agent" + std::to_string(id); }

VoiceTimerMark markOf(std::uint64_t) { return {}; }

std::vector<std::uint64_t> rowSpeakers(std::vector<HudVoiceTimer> const& rows) {
    std::vector<std::uint64_t> out;
    for (HudVoiceTimer const& row : rows) out.push_back(row.speaker);
    return out;
}

// Both teams' calls as a caster receives them: folded by stats team, filled into the HUD state per
// team, and drawn by a team's box while flying free.
TEST(TeamVoiceTimersSmokeTest, ACasterGetsEachTeamsTimersInItsOwnBox) {
    std::vector<PlayerScore> const stats{scoreRow(1, 1), scoreRow(2, 1), scoreRow(3, 2),
                                         scoreRow(4, 2)};
    VoiceTimerState state;
    foldVoiceTimers(&state,
                    {tag(1, k_s, route(9)), tag(3, 2 * k_s, route(4)), tag(2, 3 * k_s, route(2)),
                     tag(4, 4 * k_s, capper(5)), tag(2, 5 * k_s, capper(3))},
                    [&stats](std::uint64_t id) { return voiceSpeakerTeam(stats, {}, id); });

    HudState hud;
    std::int64_t const now = 6 * k_s;
    for (std::uint8_t team = 1; team <= render::k_hud_max_team; ++team) {
        hud.team_offense_timers[team - 1] =
            voiceTimerRows(state, VoiceTimerSide::k_offense, now, nameOf, markOf, team);
        hud.team_defense_timers[team - 1] =
            voiceTimerRows(state, VoiceTimerSide::k_defense, now, nameOf, markOf, team);
    }
    EXPECT_EQ(rowSpeakers(hud.team_offense_timers[0]), (std::vector<std::uint64_t>{2, 1}));
    EXPECT_EQ(rowSpeakers(hud.team_offense_timers[1]), (std::vector<std::uint64_t>{3}));
    EXPECT_EQ(rowSpeakers(hud.team_defense_timers[0]), (std::vector<std::uint64_t>{2}));
    EXPECT_EQ(rowSpeakers(hud.team_defense_timers[1]), (std::vector<std::uint64_t>{4}));
    for (std::size_t i = 2; i < render::k_hud_max_team; ++i) {
        EXPECT_TRUE(hud.team_offense_timers[i].empty()) << i;
        EXPECT_TRUE(hud.team_defense_timers[i].empty()) << i;
    }

    auto const parsed = render::parseHudElement(
        "type=voice_timers name=t2o anchor=top pivot=top offset=0,80 size=220,40 timers=offense "
        "team=2",
        0);
    ASSERT_TRUE(std::holds_alternative<render::HudElement>(parsed));
    auto const& element = std::get<render::HudElement>(parsed);
    EXPECT_EQ(element.team, 2u);
    hud.gameplay_hud = false;
    hud.world_hud = true;
    hud.spectator_layout = true;
    EXPECT_TRUE(hudElementSceneGateOk(hud, element));
}

}  // namespace
}  // namespace unbound::shell
