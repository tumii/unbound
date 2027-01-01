/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer's flag seeding through seededFlags, from game_server.hpp's Doxygen: no MERC flag at
// construction, only it at home once setModeRules turns flag scoring on, untouched by a same-rule
// call, gone (and its carrier released) when ctf replaces it with the team flags, re-seeded by
// resetWorld, and none at the warmup -> live ResetFlags under non-scoring rules.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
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

// --- setModeRules re-seeds only when flagSeedFor changes ----------------------------------

// makeFlatMap with stands for teams 0, 1 and 2.
GameMap allStandsMap() {
    GameMap map = mercMap();
    MapObjective other;
    other.kind = ObjectiveKind::k_flag_stand;
    other.team_id = 2;
    other.x_mm = 6000.0;
    map.objectives.push_back(other);
    return map;
}

TEST(GameServerFlagPresenceTest, ResetWorldOnTheSameMapMakesACapturedZoneNeutralAgain) {
    GameMap map = allStandsMap();
    MapZone side;
    side.kind = MapZoneKind::k_flag;
    map.zones = {side};
    for (MapObjective& stand : map.objectives) {
        if (stand.team_id == 0) stand.zone_index = 0;
    }
    GameServer server(map, WorldState{}, 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 600;
    server.setModeRules(rules);
    WorldState world;
    world.agents = {makeAgent(-6000.0, 0.0, k_carrier)};  // on team 1's stand
    world.agents[0].spawn.team_id = 1;
    server.resetWorld(map, world);
    ASSERT_TRUE(server.stageFlagCarry(0, k_carrier));
    server.tick();
    using Owners = std::vector<std::uint8_t>;
    ASSERT_EQ(server.zoneOwners(), Owners{1}) << "test setup: the zone was not captured";

    server.resetWorld(map, WorldState{});

    EXPECT_EQ(server.zoneOwners(), Owners{0});
    server.tick();
    EXPECT_EQ(server.zoneOwners(), Owners{0});
    EXPECT_EQ(server.matchStateData().zone_owners, Owners{0});
}

// A world whose flags are `flags` with the team-`team` flag carried by one agent on team 2.
WorldState carriedTeamWorld(std::vector<FlagState> flags, std::uint8_t team) {
    WorldState w;
    w.flags = std::move(flags);
    PlayerState carrier = makeAgent(-1000.0, 0.0, k_carrier);
    carrier.spawn.team_id = 2;
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    for (FlagState& f : w.flags) {
        if (f.spawn.team_id != team) continue;
        f.live.phase = FlagPhase::k_carried;
        f.live.holder = k_carrier;
        f.live.position = carrier.live.body.position;
    }
    w.agents = {carrier};
    return w;
}

TEST(GameServerFlagPresenceTest, RoamToCtfKeepsTheFlagsAndACarriedFlagStaysCarried) {
    GameMap const map = allStandsMap();
    ModeRules const roam = rulesFor(ModeKind::k_roam);
    ModeRules const ctf = rulesFor(ModeKind::k_ctf);
    ASSERT_EQ(flagSeedFor(roam), flagSeedFor(ctf));
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(roam);
    server.resetWorld(map, carriedTeamWorld(seededFlags(map, roam), 1));
    std::size_t const before = server.state().flags.size();

    server.setModeRules(ctf);

    EXPECT_EQ(server.state().flags.size(), before);
    std::optional<FlagState> const own = flagOfTeam(server.state(), 1);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->live.phase, FlagPhase::k_carried);
    EXPECT_EQ(own->live.holder, k_carrier);
    EXPECT_TRUE(anyFlagCarrier(server.state()));
}

TEST(GameServerFlagPresenceTest, CtfToRabbitReseedsTheTeamZeroFlagAndFreesTheCarrier) {
    GameMap const map = allStandsMap();
    ModeRules const ctf = rulesFor(ModeKind::k_ctf);
    ModePreset const* rabbit_preset = findModePreset("rabbit");
    ASSERT_NE(rabbit_preset, nullptr);
    ModeRules const rabbit = presetRules(*rabbit_preset);
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(ctf);
    server.resetWorld(map, carriedTeamWorld(seededFlags(map, ctf), 1));
    ASSERT_TRUE(anyFlagCarrier(server.state()));

    server.setModeRules(rabbit);

    ASSERT_EQ(server.state().flags.size(), 1u);
    EXPECT_EQ(server.state().flags[0].spawn.team_id, 0);
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home);
    EXPECT_FALSE(anyFlagCarrier(server.state()));
}

TEST(GameServerFlagPresenceTest, TdmToDuelTouchesNoFlag) {
    GameMap const map = allStandsMap();
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    ModeRules const duel = rulesFor(ModeKind::k_duel);
    ASSERT_EQ(flagSeedFor(tdm), flagSeedFor(duel));
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(tdm);
    // A hand-built world keeps its flags as given, so an unchanged seed has something to keep.
    server.resetWorld(map, carriedTeamWorld(seededFlags(map, rulesFor(ModeKind::k_ctf)), 1));
    std::size_t const before = server.state().flags.size();
    ASSERT_GT(before, 0u);

    server.setModeRules(duel);

    EXPECT_EQ(server.state().flags.size(), before);
    std::optional<FlagState> const own = flagOfTeam(server.state(), 1);
    ASSERT_TRUE(own.has_value());
    EXPECT_EQ(own->live.phase, FlagPhase::k_carried);
    EXPECT_EQ(own->live.holder, k_carrier);
    EXPECT_TRUE(anyFlagCarrier(server.state()));
}

TEST(GameServerFlagPresenceTest, TdmToRoamSeedsTheNumberedFlagsAtHome) {
    GameMap const map = allStandsMap();
    ModeRules const tdm = rulesFor(ModeKind::k_tdm);
    ModeRules const roam = rulesFor(ModeKind::k_roam);
    ASSERT_NE(flagSeedFor(tdm), flagSeedFor(roam));
    GameServer server(map, WorldState{}, 64);
    server.setModeRules(tdm);
    ASSERT_TRUE(server.state().flags.empty()) << "test setup: tdm seeds no flag";

    server.setModeRules(roam);

    std::vector<FlagState> const expected = seededFlags(map, roam);
    ASSERT_FALSE(expected.empty()) << "test setup: roam seeds the numbered flags";
    ASSERT_EQ(server.state().flags.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(server.state().flags[i].spawn.team_id, expected[i].spawn.team_id) << i;
        EXPECT_NE(server.state().flags[i].spawn.team_id, 0) << "no MERC flag in roam";
        EXPECT_EQ(server.state().flags[i].live.phase, FlagPhase::k_home) << i;
    }
}

}  // namespace
}  // namespace unbound
