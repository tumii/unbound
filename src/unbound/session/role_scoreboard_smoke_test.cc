/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/world.hpp"

// Smoke: a loopback joiner on a CTF GameHost picks a team with the Capper role the way the client
// thread does, spawns, and the decoded k_stats row, through toPlayerScore and scoreRowsFrom, gives
// a scoreboard player cell tagged with the Capper abbreviation.
namespace unbound {
namespace {

GameMap mapWithStands() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -15000.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 15000.0, 0.0, 0.0});
    return map;
}

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

TEST(RoleScoreboardSmokeTest, AJoinersCapperPickShowsAsTheCapTagInItsScoreboardCell) {
    LoopbackLink link;
    GameHost host(
        mapWithStands(), egoWorld(), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    host.setModeRules(rules);
    ReliableStream stream;
    std::int64_t now_ticks = 0;

    link.client().send(encodeHello());
    stream.send(
        encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1, PlayerRole::k_capper}));
    std::uint64_t joiner = k_unspawned_agent_id;
    std::optional<ScoreEntryData> joiner_row;
    for (int t = 0; t < 400 && !joiner_row; ++t) {
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++now_ticks))
            link.client().send(std::move(dg));
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &datagrams);
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    link.client().send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                } else {
                    joiner = id;
                }
            } else if (messageType(dg) == MessageType::k_stats_batch &&
                       joiner != k_unspawned_agent_id) {
                for (ScoreEntryData const& e : decodeStatsBatch(dg).rows) {
                    if (e.agent_id == joiner) joiner_row = e;
                }
            }
        }
    }
    ASSERT_NE(joiner, k_unspawned_agent_id) << "the joiner never spawned";
    ASSERT_TRUE(joiner_row.has_value()) << "no k_stats row for the joiner";

    std::vector<PlayerScore> const stats = {toPlayerScore(*joiner_row)};
    std::vector<ScoreRow> const rows = ui::scoreRowsFrom(stats, {}, {}, {}, {}, ModeKind::k_ctf);
    ASSERT_EQ(rows.size(), 1u);
    std::string const cell = ui::scoreboardPlayerText(rows[0]);
    std::string const tag{playerRoleAbbreviation(PlayerRole::k_capper)};
    EXPECT_EQ(cell.substr(0, tag.size()), tag) << cell;
    EXPECT_EQ(tag, "CAP");
}

}  // namespace
}  // namespace unbound
