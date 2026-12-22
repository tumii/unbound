/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a dead team-1 player's death cam in a ctf match, stepped through stepShell with the app's
// knowledge and round-knowledge steps over a GameServer world. An unseen enemy fires a disc at the
// ground beside a teammate who stands next to a known enemy. And a delayed viewer of the same
// match, whom nothing filters.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/local_knowledge.hpp"
#include "src/unbound/app/local_round_knowledge.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/delayed_spool.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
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
constexpr KnowledgeSide k_side{1, k_dead};
constexpr int k_death_tick = 40;
constexpr int k_fire_tick = 60;

PlayerInputState aimAt(int t, Vec3Point<ExactLength> target) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(t * k_test_tick_ns);
    in.controls.aim_target = target;
    return in;
}

// The published view of `world` for player k_dead, whose body is the held one of the server's
// answer once `dead`.
std::shared_ptr<SessionView> publishedView(WorldState const& world, bool dead) {
    auto view = std::make_shared<SessionView>();
    view->world_tick = world.tick;
    view->team_count = 2;
    view->match.mode = ModeKind::k_ctf;
    view->match.mode_announced = true;
    view->local.world_tick = world.tick;
    view->local.server_team = k_side.team_id;
    view->local.agent_id = k_dead;
    std::vector<PlayerState> others;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != k_dead) {
            others.push_back(agent);
            continue;
        }
        view->local.has_body = true;
        view->local.state = agent;
    }
    if (dead) {
        view->local_death.count = 1;
        view->local.state.spawn.hold_until_release = true;
        view->local.state.live.vitals.spawn_hold_remaining_ns =
            std::int64_t{1'000'000'000'000} * ns;
        view->local.spawn_hold_left = view->local.state.live.vitals.spawn_hold_remaining_ns;
    }
    view->others = std::make_shared<std::vector<PlayerState> const>(others);
    view->projectiles = std::make_shared<std::vector<ProjectileState> const>(world.projectiles);
    view->explosions = std::make_shared<std::vector<Explosion> const>(world.explosions);
    view->deployables = std::make_shared<std::vector<DeployableState> const>(world.deployables);
    view->flags = std::make_shared<std::vector<FlagState> const>(world.flags);
    return view;
}

bool insideASphere(WorldState const& world, Vec3Point<ExactLength> point) {
    Vec3<double> const at{static_cast<double>(toMillimeters(point.x)),
                          static_cast<double>(toMillimeters(point.y)),
                          static_cast<double>(toMillimeters(point.z))};
    return visibility::segmentMeetsDetection(visibility::detectionSpheres(world, k_side), at, at);
}

bool draws(shell::ShellOutputs const& out, std::uint64_t agent_id) {
    return std::ranges::any_of(out.frame.scene.bots, [agent_id](PlayerState const& a) {
        return a.spawn.agent_id == agent_id;
    });
}

TEST(TeamWatcherSmokeTest, TheDeathCamShowsTheKnownEnemyAndTheDiscOnlyFromTheSphereOn) {
    // Distances in the agent sphere's range; the own flag stand is out of its own sphere's reach.
    double const r = k_agent_detection.sparse_range.numerical_value_in(mm);
    double const stand_x = 900'000.0;
    double const x = stand_x - 3.0 * k_flag_stand_detection.sparse_range.numerical_value_in(mm);
    WorldState initial;
    initial.agents = {makeAgent(x, 0.0, k_mate), makeAgent(x + 0.5 * r, 0.0, k_known),
                      makeAgent(x - 2.0 * r, 0.0, k_unknown), makeAgent(x + 8.0 * r, 0.0, k_dead)};
    initial.agents[0].spawn.team_id = 1;
    initial.agents[1].spawn.team_id = 2;
    initial.agents[3].spawn.team_id = 1;
    PlayerState& shooter = initial.agents[2];
    shooter.spawn.team_id = 2;
    shooter.spawn.loadout.weapons[k_w2] = weapon::WeaponType::k_disc_launcher_s;
    shooter.live.slots.current = k_w2;
    shooter.live.slots.magazine_rounds[k_w2] =
        magazineRounds(weapon::WeaponType::k_disc_launcher_s);
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(stand_x)), 0 * mm, 0 * mm};
    flag.live.position = flag.spawn.stand;
    initial.flags = {flag};
    auto const map = std::make_shared<GameMap const>(makeFlatMap());
    GameServer server(*map, initial, 64);

    GameConfig const config;
    shell::ShellBindings const bindings;
    InputBindings const input_bindings;
    shell::ShellSession session;
    session.net_mode = shell::ShellNetMode::k_local;
    session.config_dir = ::testing::TempDir();
    OverviewLevels const overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels const structures;
    std::vector<MapObjective> const flag_stands;
    shell::ShellState state = shell::makeShellState(session, config);

    KnowledgeWorker worker(profile::ThreadProfileSettings{.thread_name = "knowledge"});
    LocalRoundKnowledge local_round_knowledge;
    std::shared_ptr<SessionView> view;
    shell::KnowledgeFor const knowledge_for = [&](std::optional<std::uint64_t> pov) {
        TeamKnowledge const* agents = updateLocalKnowledge(worker, *view, map, k_dead, pov);
        worker.waitIdle();  // the next frame picks this step up, whatever the thread's timing
        return agents;
    };
    shell::RoundKnowledgeFor const round_knowledge_for = [&](TeamKnowledge const* agents) {
        return updateLocalRoundKnowledge(&local_round_knowledge, *view,
                                         view->replay_playback.active ? nullptr : agents);
    };

    // The teammate and the dead player look away from the shooter, who aims short of the teammate.
    Vec3Point<ExactLength> const away{1'000'000 * mm, 0 * mm, 1500 * mm};
    Vec3Point<ExactLength> const ground{exactLengthFromMm(std::llround(x - 6'000.0)), 0 * mm,
                                        0 * mm};
    bool hidden_in_flight = false;
    bool shown_in_flight = false;
    bool exploded = false;
    for (int t = 1; t <= 600 && !exploded; ++t) {
        server.setInput(k_mate, aimAt(t, away));
        server.setInput(k_dead, aimAt(t, away));
        PlayerInputState fire = aimAt(t, ground);
        fire.controls.fire_held = t == k_fire_tick;
        fire.intents.fire_pressed = t == k_fire_tick;
        server.setInput(k_unknown, fire);
        server.tick();
        WorldState const& world = server.state();

        view = publishedView(world, t >= k_death_tick);
        shell::FrameInputs in;
        in.now_ns = t * k_test_tick_ns;
        in.epoch_now_ns = in.now_ns;
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.view = view;
        in.config = &config;
        in.bindings = &bindings;
        in.input_bindings = &input_bindings;
        in.session = &session;
        in.map = shell::ShellMap{map.get(), &overview_levels, &structures, &flag_stands, 0.0};
        in.knowledge_for = &knowledge_for;
        in.round_knowledge_for = &round_knowledge_for;
        shell::ShellOutputs const out = shell::stepShell(state, in);

        SCOPED_TRACE(t);
        if (t < k_death_tick) {
            ASSERT_FALSE(state.assembly.spectator_hud_active) << "test setup: playing";
            EXPECT_TRUE(draws(out, k_unknown)) << "a player with a body is drawn everything";
            continue;
        }
        ASSERT_TRUE(state.death.death_cam_posed) << "test setup: under the death cam";
        EXPECT_TRUE(out.frame.watcher) << "from the death cam's first frame on";
        // The assembly's frame start reads last frame's death.
        ASSERT_EQ(state.assembly.spectator_hud_active, t > k_death_tick);
        EXPECT_TRUE(draws(out, k_mate));
        EXPECT_TRUE(draws(out, k_known));
        EXPECT_FALSE(draws(out, k_unknown));
        for (ProjectileState const& round : world.projectiles) {
            bool const inside = insideASphere(world, round.live.position);
            EXPECT_EQ(out.frame.scene.projectiles.size(), inside ? 1U : 0U);
            EXPECT_EQ(state.assembly.overview_frame.shots.size(), inside ? 1U : 0U);
            (inside ? shown_in_flight : hidden_in_flight) = true;
        }
        if (!world.explosions.empty()) {
            exploded = true;
            EXPECT_EQ(out.frame.scene.explosions.size(), 1U) << "the known disc's blast";
        }
    }
    EXPECT_TRUE(hidden_in_flight) << "test setup: the disc starts outside every sphere";
    EXPECT_TRUE(shown_in_flight) << "test setup: the disc enters the teammate's sphere";
    EXPECT_TRUE(exploded) << "test setup: the disc explodes";
}

// A joined client's delayed match with one agent per team, published by DelayedSpool over the live
// view of a client that watches or still owes its team pick.
std::shared_ptr<SessionView> delayedView(std::optional<std::uint64_t> agent_id, bool watching,
                                         bool rewound) {
    WorldState world;
    world.tick = tickFromNanos(k_test_tick_ns);
    world.agents = {makeAgent(0.0, 0.0, k_mate), makeAgent(500'000.0, 0.0, k_unknown)};
    world.agents[0].spawn.team_id = 1;
    world.agents[1].spawn.team_id = 2;
    DelayedSpool spool;
    WorldPresentation const presentation;
    SnapshotRecords const records = snapshotRecords(world, k_delay_world_sections, &presentation);
    for (std::uint64_t first_tick : {0, 5, 10}) {
        DelayBatch batch{.first_tick = first_tick, .tick_count = 5, .key = true};
        batch.world_delta =
            encodeRecordDelta(SnapshotRecords{}, records, AgentEntryCoding::k_fields);
        spool.feed(batch);
    }
    SessionViewBuilder live;
    live.setWorld(WorldState{}, agent_id.value_or(k_unspawned_agent_id), {},
                  watching ? ui::BodilessKind::k_watching : ui::BodilessKind::k_owed,
                  watching ? k_spectator_team : std::uint8_t{0});
    live.setSession(SessionInfo{}, 2);
    live.setDelay(DelayView{.delayed = true, .delay_s = 60});
    SnapshotBuffer<SessionView> out;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    auto const publish = [&](std::optional<PlaybackCommand> const& command) {
        spool.publish(live.current(), command, 0, 10 * k_test_tick_ns * ns, 1, &out, &sounds,
                      &scenes);
    };
    publish(std::nullopt);
    if (rewound) publish(PlaybackCommand{1, PlaybackCommandKind::k_jump_by, -k_test_tick_ns});
    return std::make_shared<SessionView>(out.read());
}

TEST(TeamWatcherSmokeTest, ADelayedViewerIsNoTeamsWatcherAndSeesEverything) {
    struct Case {
        char const* name;
        std::optional<std::uint64_t> agent_id;
        bool watching;
        bool rewound;
    };
    for (Case const& c :
         {Case{"without an id", std::nullopt, true, false}, Case{"with an id", k_dead, true, false},
          Case{"rewound", k_dead, true, true},
          Case{"on the team screen", std::nullopt, false, false}}) {
        SCOPED_TRACE(c.name);
        std::shared_ptr<SessionView> const view = delayedView(c.agent_id, c.watching, c.rewound);
        ASSERT_EQ(view->replay_playback.active, c.watching) << "test setup";
        ASSERT_EQ(view->others->size(), 2u) << "test setup";
        if (c.rewound) ASSERT_FALSE(view->replay_playback.at_live) << "test setup";

        auto const map = std::make_shared<GameMap const>(makeFlatMap());
        GameConfig const config;
        shell::ShellBindings const bindings;
        InputBindings const input_bindings;
        shell::ShellSession session;
        session.net_mode = shell::ShellNetMode::k_local;  // it starts on the spawn screen
        session.config_dir = ::testing::TempDir();
        OverviewLevels const overview_levels{.terrains = {OverviewTerrain{}}};
        OverviewStructureLevels const structures;
        std::vector<MapObjective> const flag_stands;
        shell::ShellState state = shell::makeShellState(session, config);
        KnowledgeWorker worker(profile::ThreadProfileSettings{.thread_name = "knowledge"});
        LocalRoundKnowledge local_round_knowledge;
        shell::KnowledgeFor const knowledge_for = [&](std::optional<std::uint64_t> pov) {
            TeamKnowledge const* agents = updateLocalKnowledge(
                worker, *view, map, c.agent_id.value_or(k_unspawned_agent_id), pov);
            worker.waitIdle();
            return agents;
        };
        shell::RoundKnowledgeFor const round_knowledge_for = [&](TeamKnowledge const* agents) {
            return updateLocalRoundKnowledge(&local_round_knowledge, *view,
                                             view->replay_playback.active ? nullptr : agents);
        };
        for (int t = 1; t <= 5; ++t) {
            shell::FrameInputs in;
            in.now_ns = t * k_test_tick_ns;
            in.epoch_now_ns = in.now_ns;
            in.display_width = 1280.0F;
            in.display_height = 720.0F;
            in.window_width = 1280;
            in.window_height = 720;
            in.backend_3d = true;
            in.supports_mouselook = true;
            in.view = view;
            in.config = &config;
            in.bindings = &bindings;
            in.input_bindings = &input_bindings;
            in.session = &session;
            in.map = shell::ShellMap{map.get(), &overview_levels, &structures, &flag_stands, 0.0};
            in.knowledge_for = &knowledge_for;
            in.round_knowledge_for = &round_knowledge_for;
            shell::ShellOutputs const out = shell::stepShell(state, in);
            EXPECT_FALSE(out.frame.watcher);
            EXPECT_TRUE(draws(out, k_mate));
            EXPECT_TRUE(draws(out, k_unknown));
            EXPECT_TRUE(out.frame.scene.withheld_agents.empty());
        }
    }
}

}  // namespace
}  // namespace unbound::app
