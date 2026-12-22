/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: what a dead team-1 player hears of a GameServer world in which a teammate, a known enemy
// beside it and an enemy far outside every sphere each jet and fire a disc at the ground: every
// tick's sounds and loops through the app's knowledge steps, watcherSounds and the filter. And the
// same three fire a disc at the ground two metres ahead, whose blast is led.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/app/local_round_knowledge.hpp"
#include "src/unbound/app/watcher_sounds.hpp"
#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr std::uint64_t k_mate = 1;
constexpr std::uint64_t k_known = 2;
constexpr std::uint64_t k_unknown = 3;
constexpr std::uint64_t k_dead = 9;

SessionView deathCamView(WorldState const& world) {
    SessionView view;
    view.world_tick = world.tick;
    view.others = std::make_shared<std::vector<PlayerState> const>(world.agents);
    view.projectiles = std::make_shared<std::vector<ProjectileState> const>(world.projectiles);
    view.explosions = std::make_shared<std::vector<Explosion> const>(world.explosions);
    view.deployables = std::make_shared<std::vector<DeployableState> const>(world.deployables);
    view.flags = std::make_shared<std::vector<FlagState> const>(world.flags);
    return view;
}

PlayerState discShooter(double x_mm, std::uint64_t id, std::uint8_t team) {
    PlayerState p = makeAgent(x_mm, 0.0, id);
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_w2] = weapon::WeaponType::k_disc_launcher_s;
    p.live.slots.current = k_w2;
    p.live.slots.magazine_rounds[k_w2] = magazineRounds(weapon::WeaponType::k_disc_launcher_s);
    return p;
}

// Jets for a while, then fires one disc at the ground at `target_x_mm`.
PlayerInputState jetThenFire(int t, double target_x_mm) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(t * k_test_tick_ns);
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(target_x_mm)), 0 * mm, 0 * mm};
    in.controls.jet_held = t >= 5 && t < 25;
    in.controls.fire_held = t == 30;
    in.intents.fire_pressed = t == 30;
    return in;
}

using Heard = std::set<std::pair<SoundKind, std::uint64_t>>;
using Loops = std::set<std::pair<LoopKind, std::uint64_t>>;

TEST(WatcherSoundsSmokeTest, OnlyTheKnownEnemysAndTheTeamMatesSoundsRemain) {
    double const r = k_agent_detection.sparse_range.numerical_value_in(mm);
    double const unknown_x = -4.0 * r;
    double const known_x = 0.5 * r;
    WorldState initial;
    initial.agents = {discShooter(0.0, k_mate, 1), discShooter(known_x, k_known, 2),
                      discShooter(unknown_x, k_unknown, 2)};
    GameServer server(makeFlatMap(), initial, 64);

    KnowledgeSide const side{1, k_dead};
    visibility::KnowledgeTracker tracker;
    LocalRoundKnowledge round_state;
    WatcherSoundState sound_state;
    std::unordered_set<std::uint64_t> scheduled;
    Heard produced;
    Heard heard;
    Loops produced_loops;
    Loops heard_loops;
    for (int t = 1; t <= 200; ++t) {
        // Everyone aims away from the unknown enemy, who aims away from everyone.
        server.setInput(k_mate, jetThenFire(t, 6'000.0));
        server.setInput(k_known, jetThenFire(t, known_x + 6'000.0));
        server.setInput(k_unknown, jetThenFire(t, unknown_x - 6'000.0));
        server.tick();
        WorldState const& world = server.state();

        SessionView const view = deathCamView(world);
        TeamKnowledge const& agents = tracker.update(world, server.map(), side);
        RoundKnowledge const* const rounds = updateLocalRoundKnowledge(&round_state, view, &agents);
        ASSERT_NE(rounds, nullptr);
        SoundKnowledge const knowledge = watcherSounds(&sound_state, view, agents, *rounds);
        ASSERT_FALSE(std::ranges::binary_search(knowledge.agents, k_unknown))
            << "test setup: never found, tick " << t;

        std::int64_t const now_ns = t * k_test_tick_ns;
        for (SoundEvent const& e :
             authoritativeEventSounds(server.events(), world.agents, now_ns, 0, &scheduled)) {
            ASSERT_TRUE(e.source_id.has_value());
            produced.emplace(e.kind, *e.source_id);
            if (soundAudible(knowledge, e)) heard.emplace(e.kind, *e.source_id);
        }
        SoundScene const scene = collectSoundScene(world, TapeState{}, now_ns);
        for (LoopSource const& l : scene.loops) produced_loops.emplace(l.kind, l.owner);
        for (LoopSource const& l : audibleScene(knowledge, scene).loops) {
            heard_loops.emplace(l.kind, l.owner);
        }
    }

    for (std::uint64_t const agent : {k_mate, k_known, k_unknown}) {
        SCOPED_TRACE(agent);
        ASSERT_TRUE(produced.contains({SoundKind::k_fire, agent})) << "test setup";
        ASSERT_TRUE(produced.contains({SoundKind::k_explosion, agent})) << "test setup";
        ASSERT_TRUE(produced_loops.contains({LoopKind::k_jet, agent})) << "test setup";
    }
    auto const of_the_unknown = [](auto const& sound) { return sound.second == k_unknown; };
    std::erase_if(produced, of_the_unknown);
    std::erase_if(produced_loops, of_the_unknown);
    EXPECT_EQ(heard, produced);
    EXPECT_EQ(heard_loops, produced_loops);
}

// A blast led within the tick its round was fired in: the watcher's lists, one tick old, name
// neither the round nor the blast. The spheres are left out, as for a blast just beyond them.
TEST(WatcherSoundsSmokeTest, AKnownEnemysPointBlankBlastIsHeardByItsOwnerAlone) {
    double const r = k_agent_detection.sparse_range.numerical_value_in(mm);
    std::vector<std::pair<std::uint64_t, double>> const shooters = {
        {k_mate, 0.0}, {k_known, 0.5 * r}, {k_unknown, -4.0 * r}};
    WorldState initial;
    for (auto const& [id, x_mm] : shooters) {
        initial.agents.push_back(discShooter(x_mm, id, id == k_mate ? 1 : 2));
    }
    GameServer server(makeFlatMap(), initial, 64);

    KnowledgeSide const side{1, k_dead};
    visibility::KnowledgeTracker tracker;
    LocalRoundKnowledge round_state;
    WatcherSoundState sound_state;
    SoundKnowledge last_tick;
    std::unordered_set<std::uint64_t> scheduled;
    SoundQueue queue;
    std::set<std::uint64_t> led;
    std::set<std::uint64_t> heard;
    for (int t = 1; t <= 60; ++t) {
        for (auto const& [id, x_mm] : shooters) {
            PlayerInputState in = jetThenFire(t, x_mm + 2'000.0);
            in.controls.jet_held = false;
            server.setInput(id, in);
        }
        server.tick();
        WorldState const& world = server.state();
        std::int64_t const now_ns = t * k_test_tick_ns;
        produceAuthoritativeSounds(world, server.events(), PlayerInputState{}, server.map(), now_ns,
                                   0, &scheduled, &queue);
        for (SoundEvent const& e : queue.drain()) {
            if (e.kind != SoundKind::k_explosion || e.play_at_ns <= now_ns) continue;
            ASSERT_TRUE(e.source_id.has_value());
            ASSERT_TRUE(e.object_id.has_value());
            ASSERT_FALSE(std::ranges::binary_search(last_tick.objects, *e.object_id))
                << "test setup: the round is in no list yet";
            led.insert(*e.source_id);
            if (soundAudible(last_tick, e)) heard.insert(*e.source_id);
        }
        SessionView const view = deathCamView(world);
        TeamKnowledge const& agents = tracker.update(world, server.map(), side);
        RoundKnowledge const* const rounds = updateLocalRoundKnowledge(&round_state, view, &agents);
        ASSERT_NE(rounds, nullptr);
        last_tick = watcherSounds(&sound_state, view, agents, *rounds);
        last_tick.spheres.clear();
    }
    ASSERT_EQ(led, (std::set<std::uint64_t>{k_mate, k_known, k_unknown}))
        << "test setup: every blast is led";
    EXPECT_EQ(heard, (std::set<std::uint64_t>{k_mate, k_known}));
}

}  // namespace
}  // namespace unbound::app
