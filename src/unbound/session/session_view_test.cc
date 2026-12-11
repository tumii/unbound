/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_view.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/map_load_notice.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// SessionViewBuilder and SessionView: the published view the session threads build.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// Both counters are published at once and survive a later setWorld, which
// otherwise rebuilds `local` from the world alone.
TEST(SessionViewBuilderTest, ForcedTeamMovesAndModeChangesSurviveSetWorld) {
    SessionViewBuilder builder;
    builder.setForcedTeamMoves(3);
    builder.setModeChanges(5);
    EXPECT_EQ(builder.current().local.forced_team_moves, 3u);
    EXPECT_EQ(builder.current().local.mode_changes, 5u);

    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = k_ego_agent_id;
    world.agents = {ego};
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    EXPECT_EQ(builder.current().local.forced_team_moves, 3u);
    EXPECT_EQ(builder.current().local.mode_changes, 5u);

    SnapshotBuffer<SessionView> buffer;
    builder.setModeChanges(6);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().local.mode_changes, 6u);
    EXPECT_EQ(buffer.read().local.forced_team_moves, 3u);
}

// local.agent_id names the local player with or without a body; 0 is a real id.
TEST(SessionViewBuilderSetWorldTest, TheUnspawnedSentinelPublishesNoAgentId) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, k_unspawned_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 1);
    EXPECT_EQ(builder.current().local.agent_id, std::nullopt);
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AnAbsentAgentKeepsItsIdWithoutABody) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, 7, Vec3i{}, ui::BodilessKind::k_owed, 2);
    EXPECT_EQ(builder.current().local.agent_id, std::optional<std::uint64_t>{7});
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AgentZeroPresentIsTheLocalBodyWithIdZero) {
    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = 0;
    world.agents = {ego};
    SessionViewBuilder builder;
    builder.setWorld(world, 0, Vec3i{}, ui::BodilessKind::k_owed, 0);
    EXPECT_EQ(builder.current().local.agent_id, std::optional<std::uint64_t>{0});
    EXPECT_TRUE(builder.current().local.has_body);
}

TEST(SessionViewBuilderTest, SetLocalPlayerCarriesTheAgentId) {
    SessionViewBuilder builder;
    for (std::optional<std::uint64_t> id :
         {std::optional<std::uint64_t>{0}, std::optional<std::uint64_t>{9},
          std::optional<std::uint64_t>{}}) {
        LocalPlayerView local;
        local.agent_id = id;
        builder.setLocalPlayer(local);
        EXPECT_EQ(builder.current().local.agent_id, id);
    }
}

// SessionViewBuilder::setWorld is the one seam that turns "no body in the world" into what the
// render loop sees. A spectator has no body at all, so it must arrive as
// has_body=false AND bodiless_kind=k_watching -- the app keys its death check
// (which would otherwise shove a spectator into the respawn picker forever)
// and its camera fallback on exactly that pair. A funnel step still owed is
// bodiless too, but tagged k_owed instead -- the OTHER case the app must never
// confuse with a deliberate watch (see ui/join_flow.hpp's usesSpectatorCameras).
TEST(SessionViewBuilderSetWorldTest, ASpectatorArrivesBodilessAndFlaggedAsOne) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    PlayerState other =
        makeSpawnState(map, 100.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    other.spawn.agent_id = 7;
    world.agents.push_back(other);

    SessionViewBuilder builder;

    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const spectator = builder.current().local;
    EXPECT_FALSE(spectator.has_body);
    EXPECT_EQ(spectator.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_EQ(spectator.state.live.vitals.armor, 0);
    EXPECT_EQ(builder.current().others->size(), 1u) << "everyone else is still published";

    // The same bodiless view with the default kind is a death/funnel step
    // owed, not a deliberate spectate.
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, k_spectator_team);
    LocalPlayerView const dead = builder.current().local;
    EXPECT_FALSE(dead.has_body);
    EXPECT_EQ(dead.bodiless_kind, ui::BodilessKind::k_owed);

    // And a live ego has a body, whatever kind was passed. world.tick is
    // pushed nonzero here (was 0 above), so the clock check below isn't
    // 0 == 0 by accident.
    world.tick = tickFromNanos(5'000'000'000);
    PlayerState const live =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    world.agents.push_back(live);
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const alive = builder.current().local;
    EXPECT_TRUE(alive.has_body);
    // The world tick is the one clock a published view carries.
    EXPECT_EQ(toNanos(alive.world_tick), toNanos(world.tick));
}

// Before world_tick existed, a spectator's render clock was sourced from
// the agent state's own timestamp (since removed) -- default-constructed at tick 0 forever, since
// setWorld never gives a bodiless view an agent to read a timestamp
// from. That froze projectile trails (updateTrails gates on the tick
// changing) and skipped every explosion (age_ns went negative). world_tick
// reads the world's own tick instead, so it advances with zero agents.
TEST(SessionViewBuilderSetWorldTest, BodilessWorldTickTracksTheWorldNotAFrozenBody) {
    WorldState world;
    world.tick = tickFromNanos(1'000'000'000);
    world.rules.slice = Slice{};

    SessionViewBuilder builder;

    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const first = builder.current().local;
    EXPECT_FALSE(first.has_body);
    EXPECT_EQ(toNanos(first.world_tick), toNanos(world.tick));

    world.tick = tickFromNanos(2'000'000'000);
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const second = builder.current().local;
    EXPECT_FALSE(second.has_body);
    EXPECT_EQ(toNanos(second.world_tick), toNanos(world.tick));
    EXPECT_NE(toNanos(second.world_tick), toNanos(first.world_tick));
}

// setWorld's spawn_hold_left mirrors the body's hold and spawn_release_ready is
// true exactly for a flagged body whose hold is in (0, one tick].
LocalPlayerView localWithHold(std::int64_t hold_ns, bool flag, bool with_body = true) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.rules.slice = Slice{};
    if (with_body) {
        PlayerState ego =
            makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
        ego.spawn.agent_id = k_ego_agent_id;
        ego.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
        ego.spawn.hold_until_release = flag;
        world.agents.push_back(ego);
    }
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 0);
    return builder.current().local;
}

TEST(SessionViewBuilderSetWorldTest, SpawnReleaseReadyOnlyForAFlaggedBodyHeldAtOneTick) {
    EXPECT_TRUE(localWithHold(k_physics_tick_ns, true).spawn_release_ready);
    EXPECT_TRUE(localWithHold(1, true).spawn_release_ready);
    EXPECT_FALSE(localWithHold(k_physics_tick_ns + 1, true).spawn_release_ready)
        << "the hold has not run yet";
    EXPECT_FALSE(localWithHold(0, true).spawn_release_ready) << "already live";
    EXPECT_FALSE(localWithHold(k_physics_tick_ns, false).spawn_release_ready) << "no flag";
    EXPECT_FALSE(localWithHold(k_physics_tick_ns, true, /*with_body=*/false).spawn_release_ready);
}

TEST(SessionViewBuilderSetWorldTest, SpawnHoldLeftIsTheBodysHoldAndZeroWithoutABody) {
    EXPECT_QUANTITY_EQ(localWithHold(2'430'000'000, true).spawn_hold_left,
                       NanosecondI64{2'430'000'000 * ns});
    EXPECT_QUANTITY_EQ(localWithHold(0, false).spawn_hold_left, NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(localWithHold(2'430'000'000, true, /*with_body=*/false).spawn_hold_left,
                       NanosecondI64{0 * ns});
}

// setLocalPlayer replaces the local player but keeps the published world's tick;
// setKillCam replaces the kill-cam view.
TEST(SessionViewBuilderSetLocalPlayerTest, ReplacesTheLocalPlayerButKeepsTheWorldTick) {
    WorldState world;
    world.tick = tickFromNanos(3'000'000'000);
    world.rules.slice = Slice{};
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 0);

    LocalPlayerView live = localWithHold(k_physics_tick_ns, true);
    live.world_tick = tickFromNanos(9'000'000'000);
    builder.setLocalPlayer(live);
    LocalPlayerView const got = builder.current().local;
    EXPECT_TRUE(got.has_body);
    EXPECT_TRUE(got.spawn_release_ready);
    EXPECT_QUANTITY_EQ(got.spawn_hold_left, live.spawn_hold_left);
    EXPECT_EQ(toNanos(got.world_tick), toNanos(world.tick));
}

TEST(SessionViewBuilderSetKillCamTest, ReplacesTheKillCamView) {
    SessionViewBuilder builder;
    EXPECT_FALSE(builder.current().killcam.active);
    KillCamView view;
    view.active = true;
    view.viewer_id = 12;
    view.death_time_ns = 5;
    view.end_ns = 7;
    view.ends = 3;
    view.cause = app::DeathCause::k_crater;
    builder.setKillCam(view);
    KillCamView const got = builder.current().killcam;
    EXPECT_TRUE(got.active);
    EXPECT_EQ(got.viewer_id, 12u);
    EXPECT_EQ(got.death_time_ns, 5);
    EXPECT_EQ(got.end_ns, 7);
    EXPECT_EQ(got.ends, 3u);
    EXPECT_EQ(got.cause, app::DeathCause::k_crater);
    builder.setKillCam(KillCamView{});
    EXPECT_FALSE(builder.current().killcam.active);
}

TEST(SessionViewBuilderSetLocalDeathTest, ReplacesTheLocalDeathView) {
    SessionViewBuilder builder;
    EXPECT_EQ(builder.current().local_death.count, 0u);
    builder.setLocalDeath(LocalDeathView{3, app::DeathCause::k_suicide});
    EXPECT_EQ(builder.current().local_death.count, 3u);
    EXPECT_EQ(builder.current().local_death.cause, app::DeathCause::k_suicide);
    builder.setLocalDeath(LocalDeathView{});
    EXPECT_EQ(builder.current().local_death.count, 0u);
}

// SessionView's own doc contract: every pointer member is non-null (and empty) even before the
// first setWorld/setRoster/etc. call, thanks to its own default member initializers -- a
// default-constructed view must never hand a caller a null vector to dereference.
TEST(SessionViewTest, EveryPointerMemberIsNonNullAndEmptyBeforeAnyBuilderCall) {
    SessionView const view;
    ASSERT_NE(view.others, nullptr);
    EXPECT_TRUE(view.others->empty());
    ASSERT_NE(view.projectiles, nullptr);
    EXPECT_TRUE(view.projectiles->empty());
    ASSERT_NE(view.explosions, nullptr);
    EXPECT_TRUE(view.explosions->empty());
    ASSERT_NE(view.deployables, nullptr);
    EXPECT_TRUE(view.deployables->empty());
    ASSERT_NE(view.flags, nullptr);
    EXPECT_TRUE(view.flags->empty());
    ASSERT_NE(view.roster, nullptr);
    EXPECT_TRUE(view.roster->empty());
    ASSERT_NE(view.stats, nullptr);
    EXPECT_TRUE(view.stats->empty());
    ASSERT_NE(view.spawn_markers, nullptr);
    EXPECT_TRUE(view.spawn_markers->empty());
    ASSERT_NE(view.chat, nullptr);
    EXPECT_TRUE(view.chat->empty());
}

// SessionViewBuilder::setWorld's own doc contract: offset_mm is added to the published LOCAL
// copy's position only (the correction smoother's residual) -- every other agent's own published
// position must be untouched by it.
TEST(SessionViewBuilderSetWorldTest, OffsetIsAddedToTheLocalCopyOnlyNotToOthers) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    PlayerState other =
        makeSpawnState(map, 5000.0, 6000.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    other.spawn.agent_id = k_ego_agent_id + 1;
    PlayerState local =
        makeSpawnState(map, 1000.0, 2000.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    local.spawn.agent_id = k_ego_agent_id;
    // The local agent deliberately sits AFTER the other one, mirroring setWorld's own "never the
    // vector front" rule tested above.
    world.agents.push_back(other);
    world.agents.push_back(local);

    Vec3i const offset{500, -300, 100};
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, offset, ui::BodilessKind::k_watching, 0);

    LocalPlayerView const view = builder.current().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.x) - toMillimeters(local.live.body.position.x),
        offset.x);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.y) - toMillimeters(local.live.body.position.y),
        offset.y);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.z) - toMillimeters(local.live.body.position.z),
        offset.z);

    ASSERT_EQ(builder.current().others->size(), 1u);
    PlayerState const& other_out = builder.current().others->front();
    EXPECT_EQ(other_out.live.body.position.x, other.live.body.position.x)
        << "the offset leaked into an agent OTHER than the local one";
    EXPECT_EQ(other_out.live.body.position.y, other.live.body.position.y);
    EXPECT_EQ(other_out.live.body.position.z, other.live.body.position.z);
}

// SessionViewBuilder's own doc contract: "the rarely-changing vectors keep their previous
// shared_ptr until set again" -- roster/stats/spawn_markers/chat alike. A publish with no setter
// call in between must hand out the SAME shared_ptr each of the four fields already held; calling
// exactly one setter again must swap only that one field's pointer, leaving the other three alone.
TEST(SessionViewBuilderPublishTest, RarelyChangingVectorPointersPersistUntilSetAgain) {
    SnapshotBuffer<SessionView> buffer;
    SessionViewBuilder builder;
    builder.setRoster({AgentIdentity{.agent_id = 1, .name = "a"}});
    builder.setStats({PlayerScore{.agent_id = 1}});
    builder.setSpawnMarkers({SpawnMarkerTag{.agent_id = 1}});
    builder.setChat({ChatLineTag{.from_agent = 1, .text = "hi"}});
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const first = buffer.readShared();

    // No setter touched at all before this second publish.
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const second = buffer.readShared();
    EXPECT_EQ(first->roster, second->roster);
    EXPECT_EQ(first->stats, second->stats);
    EXPECT_EQ(first->spawn_markers, second->spawn_markers);
    EXPECT_EQ(first->chat, second->chat);

    builder.setRoster({AgentIdentity{.agent_id = 2, .name = "b"}});
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const third = buffer.readShared();
    EXPECT_NE(third->roster, second->roster) << "setRoster must mint a fresh shared_ptr";
    EXPECT_EQ(third->stats, second->stats) << "an untouched setter's pointer must not move";
    EXPECT_EQ(third->spawn_markers, second->spawn_markers);
    EXPECT_EQ(third->chat, second->chat);
}

// Publish carries the ledger's ended rounds; resetRounds bumps the epoch by
// exactly one and the next publish carries empty ended_rounds with that new epoch.
TEST(SessionViewBuilderRoundsTest, ResetRoundsBumpsTheEpochAndPublishesNoEndedRounds) {
    ProjectileState p;
    p.spawn.id = 11;
    p.live.prev_position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    p.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    WorldState with_round;
    with_round.tick = tickFromNanos(0);
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(k_physics_tick_ns);

    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    EXPECT_EQ(builder.current().round_epoch, 0u);
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    SessionView const before = buffer.read();
    ASSERT_EQ(before.ended_rounds->size(), 1u);
    EXPECT_EQ(before.ended_rounds->front().id, 11u);
    EXPECT_EQ(before.round_epoch, 0u);

    builder.resetRounds();
    builder.publish(&buffer);
    SessionView const after = buffer.read();
    EXPECT_TRUE(after.ended_rounds->empty());
    EXPECT_EQ(after.round_epoch, before.round_epoch + 1);

    builder.resetRounds();
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().round_epoch, before.round_epoch + 2);
}

// Publish shares the previous ended_rounds while the ledger is unchanged, and carries a fresh
// list once a round ends.
TEST(SessionViewBuilderRoundsTest, PublishKeepsTheEndedListUntilTheLedgerChanges) {
    ProjectileState p;
    p.spawn.id = 21;
    p.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    WorldState with_round;
    with_round.tick = tickFromNanos(0);
    with_round.projectiles = {p};
    WorldState still_flying = with_round;
    still_flying.tick = tickFromNanos(k_physics_tick_ns);
    WorldState without_round;
    without_round.tick = tickFromNanos(2 * k_physics_tick_ns);

    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.observeRounds(with_round);
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const first = buffer.readShared();
    ASSERT_NE(first->ended_rounds, nullptr);
    EXPECT_TRUE(first->ended_rounds->empty());

    builder.observeRounds(still_flying);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.readShared()->ended_rounds, first->ended_rounds);

    builder.observeRounds(without_round);
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const ended = buffer.readShared();
    ASSERT_EQ(ended->ended_rounds->size(), 1u);
    EXPECT_EQ(ended->ended_rounds->front().id, 21u);
    EXPECT_TRUE(first->ended_rounds->empty()) << "an earlier view's list never changes";
}

// observeRounds feeds the ledger: a beam round's ended muzzle is its spawn.origin.
TEST(SessionViewBuilderRoundsTest, ObserveRoundsRecordsTheSpawnOriginAsMuzzle) {
    ProjectileState p;
    p.spawn.id = 12;
    p.spawn.weapon = weapon::WeaponType::k_railgun;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.spawn.origin = Vec3Point<ExactLength>{-7 * mm, 33 * mm, 999 * mm};  // off the line on purpose
    p.live.prev_position = Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 1000 * mm};
    p.live.position = Vec3Point<ExactLength>{100'000 * mm, 0 * mm, 1000 * mm};
    p.live.velocity = Vec3<ExactSpeed>{
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s) *
            mm / s,
        0 * mm / s, 0 * mm / s};
    WorldState with_round;
    with_round.tick = tickFromNanos(3 * k_physics_tick_ns);
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(4 * k_physics_tick_ns);

    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    SessionView const view = buffer.read();
    ASSERT_EQ(view.ended_rounds->size(), 1u);
    EXPECT_EQ(view.ended_rounds->front().muzzle.x, p.spawn.origin.x);
    EXPECT_EQ(view.ended_rounds->front().muzzle.y, p.spawn.origin.y);
    EXPECT_EQ(view.ended_rounds->front().muzzle.z, p.spawn.origin.z);
}

// The published view carries the constraint the world steps under.
TEST(SessionViewBuilderTest, SetWorldPublishesTheWorldsEffectiveConstraint) {
    WorldState world;
    world.rules.slice = Slice{Vec3d{100.0, 200.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    world.rules.constraint = clampedTo(Slice{});
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    ASSERT_TRUE(builder.current().constraint.clamped());
    EXPECT_EQ(builder.current().constraint.slice().origin.x, 100.0);
    EXPECT_EQ(builder.current().constraint.slice().origin.y, 200.0);
    EXPECT_EQ(builder.current().constraint.slice().direction.y, 1.0);

    world.rules.constraint = freeHeading();
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    EXPECT_FALSE(builder.current().constraint.clamped());
}

// setPoll: empty by default, carried by every later publish, replaced (or emptied) by the next set.
TEST(SessionViewBuilderSetPollTest, DefaultsEmptyPersistsAcrossPublishesAndIsReplaced) {
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().poll.state, PollState{});

    PollState vote_state;
    vote_state.vote = VotePoll{.question = "map cave (tdm)",
                               .yes = 1,
                               .eligible = 2,
                               .needed = 2,
                               .own = PollBallot::k_yes,
                               .idle_remaining_ms = 1000};
    builder.setPoll(vote_state, 123);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().poll.state, vote_state);
    EXPECT_EQ(buffer.read().poll.received_at_ns, 123);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().poll.state, vote_state);
    EXPECT_EQ(buffer.read().poll.received_at_ns, 123);

    PollState ready_state;
    ready_state.ready = ReadyPoll{.rows = {ReadyPollRow{.team_id = 1, .humans = 1, .ready = 1}},
                                  .own_ready = true,
                                  .own_counts = true};
    builder.setPoll(ready_state, 456);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().poll.state, ready_state);
    EXPECT_EQ(buffer.read().poll.received_at_ns, 456);

    builder.setPoll({}, 789);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().poll.state, PollState{});
}

TEST(SessionViewBuilderSetMapLoadingTest, DefaultIsEmpty) {
    SessionViewBuilder builder;
    EXPECT_FALSE(builder.current().map_loading.has_value());
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    EXPECT_FALSE(buffer.read().map_loading.has_value());
}

TEST(SessionViewBuilderSetMapLoadingTest, PublishedViewCarriesTheValueAndItsClear) {
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.setMapLoading(shell::SessionMapLoad{"maps/ubd_skatepark.map.ubd", "ctf"});
    builder.publish(&buffer);
    ASSERT_TRUE(buffer.read().map_loading.has_value());
    EXPECT_EQ(buffer.read().map_loading->map_name, "maps/ubd_skatepark.map.ubd");
    EXPECT_EQ(buffer.read().map_loading->mode_name, "ctf");
    builder.setMapLoading(std::nullopt);
    builder.publish(&buffer);
    EXPECT_FALSE(buffer.read().map_loading.has_value());
}

// ---- hit stages: setHit, setConfirmedHit, setPredictedHit --------------------------------

HitConfirmation publishedHitOf(SessionViewBuilder& builder) {
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    return buffer.read().hit;
}

TEST(SessionViewHitStagesTest, NeitherStageIsAvailableBeforeAnyCall) {
    SessionViewBuilder builder;
    HitConfirmation const hit = publishedHitOf(builder);
    EXPECT_FALSE(hit.available);
    EXPECT_FALSE(hit.predicted_available);
}

TEST(SessionViewHitStagesTest, SetPredictedHitKeepsTheConfirmedStage) {
    SessionViewBuilder builder;
    builder.setHit(HitConfirmation{true, 123, true});
    builder.setPredictedHit(777);
    HitConfirmation const hit = publishedHitOf(builder);
    EXPECT_TRUE(hit.predicted_available);
    EXPECT_EQ(hit.predicted_at_ns, 777);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 123);
    EXPECT_TRUE(hit.blocked);
}

TEST(SessionViewHitStagesTest, SetConfirmedHitKeepsThePredictedStage) {
    SessionViewBuilder builder;
    builder.setPredictedHit(50);
    builder.setConfirmedHit(900, false);
    HitConfirmation const hit = publishedHitOf(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 900);
    EXPECT_FALSE(hit.blocked);
    EXPECT_TRUE(hit.predicted_available);
    EXPECT_EQ(hit.predicted_at_ns, 50);
}

TEST(SessionViewHitStagesTest, SetConfirmedHitCarriesBlocked) {
    SessionViewBuilder builder;
    builder.setConfirmedHit(900, true);
    HitConfirmation const hit = publishedHitOf(builder);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 900);
    EXPECT_TRUE(hit.blocked);
    builder.setConfirmedHit(950, false);
    EXPECT_FALSE(publishedHitOf(builder).blocked);
}

TEST(SessionViewHitStagesTest, AnEarlierPredictedTimeReplacesALaterOne) {
    SessionViewBuilder builder;
    builder.setPredictedHit(500);
    builder.setPredictedHit(200);
    EXPECT_EQ(publishedHitOf(builder).predicted_at_ns, 200);
}

TEST(SessionViewHitStagesTest, AnEarlierConfirmedTimeReplacesALaterOne) {
    SessionViewBuilder builder;
    builder.setConfirmedHit(500, false);
    builder.setConfirmedHit(200, false);
    EXPECT_EQ(publishedHitOf(builder).hit_at_ns, 200);
}

TEST(SessionViewHitStagesTest, SetHitWithoutAPredictedStageClearsIt) {
    SessionViewBuilder builder;
    builder.setPredictedHit(50);
    builder.setHit(HitConfirmation{true, 123, false});
    HitConfirmation const hit = publishedHitOf(builder);
    EXPECT_FALSE(hit.predicted_available);
    EXPECT_TRUE(hit.available);
    EXPECT_EQ(hit.hit_at_ns, 123);
}

}  // namespace
}  // namespace unbound
