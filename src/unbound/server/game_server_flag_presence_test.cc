// GameServer's flag seeding through seededFlags, from game_server.hpp's Doxygen: no MERC flag at
// construction, only it at home once setModeRules turns flag scoring on, untouched by a same-rule
// call, gone (and its carrier released) when ctf replaces it with the team flags, re-seeded by
// resetWorld, and none at the warmup -> live ResetFlags under non-scoring rules.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_carrier = 1;
constexpr int k_tick_budget = 2'000;

// makeFlatMap with a MERC (team 0) stand at the origin and a team-1 stand beside it.
GameMap mercMap() {
    GameMap map = makeFlatMap();
    MapObjective merc;
    merc.kind = ObjectiveKind::k_flag_stand;
    merc.team_id = 0;
    MapObjective own;
    own.kind = ObjectiveKind::k_flag_stand;
    own.team_id = 1;
    own.x_mm = -6000.0;
    map.objectives = {merc, own};
    return map;
}

ModeRules presetRules(ModePreset const& preset) {
    return withModePreset(rulesFor(preset.kind), preset);
}

std::optional<FlagState> flagOfTeam(WorldState const& w, std::uint8_t team) {
    for (FlagState const& f : w.flags) {
        if (f.spawn.team_id == team) return f;
    }
    return std::nullopt;
}

bool anyFlagCarrier(WorldState const& w) {
    return std::ranges::any_of(
        w.agents, [](PlayerState const& a) { return a.live.arm.item == ArmItem::k_flag; });
}

// A world holding one agent that carries the MERC flag seeded under `rules`.
WorldState carriedMercWorld(GameMap const& map, ModeRules const& rules) {
    WorldState w;
    w.flags = seededFlags(map, rules);
    PlayerState carrier = makeAgent(-1000.0, 0.0, k_carrier);
    carrier.spawn.team_id = 0;
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    for (FlagState& f : w.flags) {
        if (f.spawn.team_id != 0) continue;
        f.live.phase = FlagPhase::k_carried;
        f.live.holder = k_carrier;
        f.live.position = carrier.live.body.position;
    }
    w.agents = {carrier};
    return w;
}

TEST(GameServerFlagPresenceTest, ConstructionSeedsNoMercFlag) {
    GameServer const server(mercMap(), WorldState{}, 64);
    EXPECT_FALSE(flagOfTeam(server.state(), 0).has_value());
    EXPECT_TRUE(flagOfTeam(server.state(), 1).has_value());
}

TEST(GameServerFlagPresenceTest, ScoringOnPresetSeedsOneHomeMercFlag) {
    for (ModePreset const& preset : k_mode_presets) {
        SCOPED_TRACE(preset.name);
        GameServer server(mercMap(), WorldState{}, 64);
        server.setModeRules(presetRules(preset));
        long const mercs = std::ranges::count_if(
            server.state().flags, [](FlagState const& f) { return f.spawn.team_id == 0; });
        EXPECT_EQ(mercs, 1);
        std::optional<FlagState> const merc = flagOfTeam(server.state(), 0);
        ASSERT_TRUE(merc.has_value());
        EXPECT_EQ(merc->live.phase, FlagPhase::k_home);
        EXPECT_FALSE(flagOfTeam(server.state(), 1).has_value());
    }
}

TEST(GameServerFlagPresenceTest, SameRuleRepeatLeavesACarriedFlagCarried) {
    GameMap const map = mercMap();
    ModeRules const rabbit = presetRules(k_mode_presets[0]);
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(rabbit);
    server.resetWorld(map, carriedMercWorld(map, rabbit));
    ASSERT_EQ(flagOfTeam(server.state(), 0)->live.phase, FlagPhase::k_carried);

    server.setModeRules(rabbit);

    std::optional<FlagState> const merc = flagOfTeam(server.state(), 0);
    ASSERT_TRUE(merc.has_value());
    EXPECT_EQ(merc->live.phase, FlagPhase::k_carried);
    EXPECT_EQ(merc->live.holder, k_carrier);
    EXPECT_TRUE(anyFlagCarrier(server.state()));
}

TEST(GameServerFlagPresenceTest, FlippingOffRemovesTheCarriedMercFlagAndReleasesItsCarrier) {
    GameMap const map = mercMap();
    for (ModePreset const& preset : k_mode_presets) {
        SCOPED_TRACE(preset.name);
        GameServer server(map, WorldState{}, 64);
        server.setModeRules(presetRules(preset));
        server.resetWorld(map, carriedMercWorld(map, presetRules(preset)));
        ASSERT_TRUE(anyFlagCarrier(server.state()));

        server.setModeRules(rulesFor(ModeKind::k_ctf));

        EXPECT_FALSE(flagOfTeam(server.state(), 0).has_value());
        EXPECT_TRUE(flagOfTeam(server.state(), 1).has_value());
        EXPECT_FALSE(anyFlagCarrier(server.state()));
    }
}

TEST(GameServerFlagPresenceTest, ResetWorldUnderScoringRulesSeedsTheMercFlag) {
    GameMap const map = mercMap();
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(presetRules(k_mode_presets[0]));

    server.resetWorld(map, WorldState{});

    std::optional<FlagState> const merc = flagOfTeam(server.state(), 0);
    ASSERT_TRUE(merc.has_value());
    EXPECT_EQ(merc->live.phase, FlagPhase::k_home);
}

TEST(GameServerFlagPresenceTest, GoingLiveUnderNonScoringRulesSeedsNoMercFlag) {
    GameServer server(mercMap(), WorldState{}, 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 1;
    ASSERT_FALSE(flagScoringOn(rules));
    server.setModeRules(rules);
    ASSERT_EQ(server.match().phase, MatchPhase::k_warmup);
    (void)server.addAgent(makeAgent(-2000.0, 0.0));
    (void)server.addAgent(makeAgent(2000.0, 0.0));

    bool live = false;
    for (int t = 0; t < k_tick_budget && !live; ++t) {
        if (!server.match().ready_forced) ASSERT_TRUE(server.forceReady());
        server.tick();
        live = server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live);
    EXPECT_FALSE(flagOfTeam(server.state(), 0).has_value());
    EXPECT_TRUE(flagOfTeam(server.state(), 1).has_value());
}

// The ResetFlags at going live re-seeds under the current rules: a team flag carried through
// warmup is home again and its carrier released, and still no MERC flag appears.
TEST(GameServerFlagPresenceTest, GoingLiveUnderNonScoringRulesSendsACarriedTeamFlagHome) {
    GameMap const map = mercMap();
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 1;
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(rules);

    WorldState initial;
    initial.flags = seededFlags(map, rules);
    PlayerState carrier = makeAgent(-1000.0, 0.0, k_carrier);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    for (FlagState& f : initial.flags) {
        if (f.spawn.team_id != 1) continue;
        f.live.phase = FlagPhase::k_carried;
        f.live.holder = k_carrier;
        f.live.position = carrier.live.body.position;
    }
    initial.agents = {carrier, makeAgent(2000.0, 0.0, 2)};
    server.resetWorld(map, initial);
    ASSERT_EQ(server.match().phase, MatchPhase::k_warmup);
    ASSERT_EQ(flagOfTeam(server.state(), 1)->live.phase, FlagPhase::k_carried);

    bool live = false;
    for (int t = 0; t < k_tick_budget && !live; ++t) {
        ASSERT_EQ(flagOfTeam(server.state(), 1)->live.phase, FlagPhase::k_carried) << t;
        if (!server.match().ready_forced) ASSERT_TRUE(server.forceReady());
        server.tick();
        live = server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live);
    std::optional<FlagState> const own = flagOfTeam(server.state(), 1);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->live.phase, FlagPhase::k_home);
    EXPECT_FALSE(anyFlagCarrier(server.state()));
    EXPECT_FALSE(flagOfTeam(server.state(), 0).has_value());
}

}  // namespace
}  // namespace unbound
