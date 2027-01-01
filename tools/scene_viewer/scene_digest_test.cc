/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_digest.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace {

using unbound::DamageEvent;
using unbound::DamageSource;
using unbound::DeathEvent;
using unbound::FlagEvent;
using unbound::FlagEventKind;
using unbound::PlayerState;
using unbound::WorldState;
using unbound::WorldStepEvents;
using unbound::tools::accumulateDigest;
using unbound::tools::formatDigest;
using unbound::tools::sceneAgentName;
using unbound::tools::SceneDigest;
using unbound::tools::SceneScript;
using unbound::weapon::WeaponType;

// Three scripted agents: "Alpha" and "Bravo" named, agent 2 an unnamed heavy.
SceneScript script3() {
    SceneScript script;
    script.agents.resize(3);
    script.agents[0].name = "Alpha";
    script.agents[1].name = "Bravo";
    script.agents[2].suit = unbound::suit::SuitType::k_heavy;
    return script;
}

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm, std::int32_t armor) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = {unbound::exactLengthFromMm(x_mm), unbound::exactLengthFromMm(y_mm),
                            unbound::exactLengthFromMm(0)};
    p.live.vitals.armor = armor;
    return p;
}

// Agent 0 at the origin, agent 1 12.34 m out along +x, agent 2 3 m along +y.
WorldState before3() {
    WorldState world;
    world.agents = {agentAt(0, 0, 0, 100), agentAt(1, 12340, 0, 80), agentAt(2, 0, 3000, 60)};
    return world;
}

std::vector<std::string> linesOf(std::string const& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

TEST(SceneAgentNameTest, NamedAgentsUseTheirNameOthersTheBotNameAndUnknownIdsAgentId) {
    SceneScript const script = script3();
    EXPECT_EQ(sceneAgentName(script, 0), "Alpha");
    EXPECT_EQ(sceneAgentName(script, 2),
              std::string(unbound::botDisplayName(unbound::suit::SuitType::k_heavy)));
    EXPECT_EQ(sceneAgentName(script, 7), "agent7");
}

TEST(AccumulateDigestTest, OneKillLinePerDeathWithNamesWeaponCauseDistanceAndMidair) {
    SceneScript const script = script3();
    WorldStepEvents events;
    events.deaths.push_back(DeathEvent{.killer = 0,
                                       .victim = 1,
                                       .cause = DamageSource::k_projectile,
                                       .weapon = WeaponType::k_impaler_m,
                                       .midair = true});
    events.deaths.push_back(DeathEvent{.killer = 1,
                                       .victim = 2,
                                       .cause = DamageSource::k_explosion,
                                       .weapon = WeaponType::k_grenade_launcher_l,
                                       .midair = false});
    SceneDigest digest;
    WorldState const before = before3();
    accumulateDigest(&digest, script, 42, before, WorldState{}, events);
    std::string const heavy(unbound::botDisplayName(unbound::suit::SuitType::k_heavy));
    ASSERT_EQ(digest.lines.size(), 2u);
    EXPECT_EQ(digest.lines[0], "kill t_ms=420 killer=\"Alpha\" victim=\"Bravo\" weapon=" +
                                   std::string(unbound::weapon::name(WeaponType::k_impaler_m)) +
                                   " cause=projectile distance_m=12.3 midair=1");
    // |(12340, 0) - (0, 3000)| = 12699.4 mm.
    EXPECT_EQ(digest.lines[1],
              "kill t_ms=420 killer=\"Bravo\" victim=\"" + heavy + "\" weapon=" +
                  std::string(unbound::weapon::name(WeaponType::k_grenade_launcher_l)) +
                  " cause=explosion distance_m=12.7 midair=0");
}

TEST(AccumulateDigestTest, EveryCauseHasItsToken) {
    SceneScript const script = script3();
    std::vector<std::pair<DamageSource, std::string>> const causes = {
        {DamageSource::k_projectile, "projectile"},
        {DamageSource::k_explosion, "explosion"},
        {DamageSource::k_melee, "melee"},
        {DamageSource::k_environment, "environment"},
        {DamageSource::k_collision, "collision"}};
    for (auto const& [cause, token] : causes) {
        WorldStepEvents events;
        events.deaths.push_back(DeathEvent{.killer = 0, .victim = 1, .cause = cause});
        SceneDigest digest;
        accumulateDigest(&digest, script, 0, before3(), WorldState{}, events);
        ASSERT_EQ(digest.lines.size(), 1u);
        EXPECT_NE(digest.lines[0].find(" cause=" + token + " "), std::string::npos)
            << digest.lines[0];
    }
}

TEST(AccumulateDigestTest, ASelfKillOrAnAbsentAgentIsDistanceZero) {
    SceneScript const script = script3();
    WorldStepEvents events;
    events.deaths.push_back(DeathEvent{.killer = 1, .victim = 1});
    events.deaths.push_back(DeathEvent{.killer = 0, .victim = 9});
    SceneDigest digest;
    accumulateDigest(&digest, script, 3, before3(), WorldState{}, events);
    ASSERT_EQ(digest.lines.size(), 2u);
    EXPECT_NE(digest.lines[0].find(" distance_m=0.0 "), std::string::npos) << digest.lines[0];
    EXPECT_NE(digest.lines[1].find(" distance_m=0.0 "), std::string::npos) << digest.lines[1];
    EXPECT_NE(digest.lines[1].find("victim=\"agent9\""), std::string::npos) << digest.lines[1];
}

TEST(AccumulateDigestTest, TimeIsTheTickTimesTen) {
    SceneScript const script = script3();
    for (std::int64_t const tick : {std::int64_t{0}, std::int64_t{1}, std::int64_t{649}}) {
        WorldStepEvents events;
        events.deaths.push_back(DeathEvent{.killer = 0, .victim = 1});
        SceneDigest digest;
        accumulateDigest(&digest, script, tick, before3(), WorldState{}, events);
        ASSERT_EQ(digest.lines.size(), 1u);
        EXPECT_EQ(digest.lines[0].rfind("kill t_ms=" + std::to_string(tick * 10) + " ", 0), 0u)
            << digest.lines[0];
    }
}

TEST(AccumulateDigestTest, FlagLinesFollowTheTicksKillsInEventOrder) {
    SceneScript const script = script3();
    WorldStepEvents events;
    events.flags.push_back(
        FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 1, .flag_team = 2, .agent_team = 1});
    events.flags.push_back(
        FlagEvent{.kind = FlagEventKind::k_captured, .agent = 0, .flag_team = 1, .agent_team = 2});
    events.deaths.push_back(DeathEvent{.killer = 0, .victim = 2});
    SceneDigest digest;
    accumulateDigest(&digest, script, 5, before3(), WorldState{}, events);
    ASSERT_EQ(digest.lines.size(), 3u);
    EXPECT_EQ(digest.lines[0].rfind("kill ", 0), 0u);
    EXPECT_EQ(digest.lines[1],
              "flag t_ms=50 kind=grabbed agent=\"Bravo\" flag_team=2 agent_team=1");
    EXPECT_EQ(digest.lines[2],
              "flag t_ms=50 kind=captured agent=\"Alpha\" flag_team=1 agent_team=2");
}

TEST(AccumulateDigestTest, OnlyAZoneFlagsLineEndsWithItsZone) {
    SceneScript const script = script3();
    WorldStepEvents events;
    for (std::int32_t const zone : {0, 7}) {
        events.flags.push_back(FlagEvent{.kind = FlagEventKind::k_grabbed,
                                         .agent = 1,
                                         .flag_team = 0,
                                         .agent_team = 1,
                                         .zone_index = zone});
    }
    // A MERC flag: team 0 as a zone flag, and no zone.
    events.flags.push_back(
        FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 1, .flag_team = 0, .agent_team = 1});
    SceneDigest digest;
    accumulateDigest(&digest, script, 5, before3(), WorldState{}, events);
    std::string const line = "flag t_ms=50 kind=grabbed agent=\"Bravo\" flag_team=0 agent_team=1";
    EXPECT_EQ(digest.lines, (std::vector<std::string>{line + " zone=0", line + " zone=7", line}));
}

TEST(AccumulateDigestTest, EveryFlagKindHasItsToken) {
    SceneScript const script = script3();
    std::vector<std::pair<FlagEventKind, std::string>> const kinds = {
        {FlagEventKind::k_grabbed, "grabbed"},
        {FlagEventKind::k_dropped, "dropped"},
        {FlagEventKind::k_thrown, "thrown"},
        {FlagEventKind::k_returned, "returned"},
        {FlagEventKind::k_captured, "captured"}};
    for (auto const& [kind, token] : kinds) {
        WorldStepEvents events;
        events.flags.push_back(FlagEvent{.kind = kind, .agent = 0});
        SceneDigest digest;
        accumulateDigest(&digest, script, 0, before3(), WorldState{}, events);
        ASSERT_EQ(digest.lines.size(), 1u);
        EXPECT_NE(digest.lines[0].find(" kind=" + token + " "), std::string::npos)
            << digest.lines[0];
    }
}

TEST(AccumulateDigestTest, HitsSumPositiveDamagePerPairAndSkipZeroAmounts) {
    SceneScript const script = script3();
    WorldStepEvents events;
    events.damage.push_back(DamageEvent{.source_owner = 0, .target_agent = 1, .amount = 30});
    events.damage.push_back(DamageEvent{.source_owner = 0, .target_agent = 1, .amount = 0});
    events.damage.push_back(DamageEvent{.source_owner = 0, .target_agent = 1, .amount = 12});
    events.damage.push_back(DamageEvent{.source_owner = 2, .target_agent = 2, .amount = 5});
    events.damage.push_back(DamageEvent{.source_owner = 1, .target_agent = 0, .amount = 0});
    SceneDigest digest;
    accumulateDigest(&digest, script, 0, before3(), WorldState{}, events);
    accumulateDigest(&digest, script, 1, before3(), WorldState{}, events);
    EXPECT_TRUE(digest.lines.empty());
    ASSERT_EQ(digest.hits.size(), 2u);
    EXPECT_EQ((digest.hits[{0, 1}].count), 4);
    EXPECT_EQ((digest.hits[{0, 1}].damage), 84);
    EXPECT_EQ((digest.hits[{2, 2}].count), 2);
    EXPECT_EQ((digest.hits[{2, 2}].damage), 10);
    EXPECT_EQ(digest.hits.count({1, 0}), 0u);
}

TEST(FormatDigestTest, LinesThenHitsByPairThenOneFinalPerAgentWithAPrunedAgentAtZero) {
    SceneScript const script = script3();
    SceneDigest digest;
    digest.lines = {"kill a", "flag b"};
    digest.hits[{1, 0}] = {.count = 1, .damage = 7};
    digest.hits[{0, 1}] = {.count = 3, .damage = 42};
    WorldState final_world;
    final_world.agents = {agentAt(0, 0, 0, 55), agentAt(2, 0, 0, 0)};
    final_world.agents[1].live.vitals.armor = 9;
    std::string const heavy(unbound::botDisplayName(unbound::suit::SuitType::k_heavy));
    std::string const text = formatDigest(digest, script, final_world);
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text.back(), '\n');
    std::vector<std::string> const expected = {
        "kill a",
        "flag b",
        "hits source=\"Alpha\" target=\"Bravo\" count=3 damage=42",
        "hits source=\"Bravo\" target=\"Alpha\" count=1 damage=7",
        "final agent=\"Alpha\" alive=1 armor=55",
        "final agent=\"Bravo\" alive=0 armor=0",
        "final agent=\"" + heavy + "\" alive=1 armor=9",
    };
    EXPECT_EQ(linesOf(text), expected);
}

}  // namespace
