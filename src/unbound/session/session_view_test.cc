/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_view.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/session/render_smoothing.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/map_load_notice.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/player_name.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"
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
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind{}, 0);
    EXPECT_EQ(builder.current().local.forced_team_moves, 3u);
    EXPECT_EQ(builder.current().local.mode_changes, 5u);

    SnapshotBuffer<SessionView> buffer;
    builder.setModeChanges(6);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().local.mode_changes, 6u);
    EXPECT_EQ(buffer.read().local.forced_team_moves, 3u);
}

TEST(SessionViewBuilderTest, RespawnRefusalsSurviveSetWorldWithAndWithoutABody) {
    SessionViewBuilder builder;
    builder.setRespawnRefusals(2);
    EXPECT_EQ(builder.current().local.respawn_refusals, 2u);

    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = k_ego_agent_id;
    world.agents = {ego};
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind{}, 0);
    EXPECT_TRUE(builder.current().local.has_body);
    EXPECT_EQ(builder.current().local.respawn_refusals, 2u);

    builder.setWorld(WorldState{}, k_ego_agent_id, {}, ui::BodilessKind::k_owed, 1);
    EXPECT_FALSE(builder.current().local.has_body);
    EXPECT_EQ(builder.current().local.respawn_refusals, 2u);

    SnapshotBuffer<SessionView> buffer;
    builder.setRespawnRefusals(3);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().local.respawn_refusals, 3u);
}

TEST(SessionViewBuilderTest, SpectatorsAreEmptyUntilSetAndAPublishedViewKeepsItsOwn) {
    SessionViewBuilder builder;
    ASSERT_NE(builder.current().spectators, nullptr);
    EXPECT_TRUE(*builder.current().spectators == SpectatorList{});

    SpectatorList const list{.total = 3, .names = {"ada", "bob"}};
    SnapshotBuffer<SessionView> buffer;
    builder.setSpectators(list);
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const published = buffer.readShared();
    EXPECT_TRUE(*published->spectators == list);
    builder.setSpectators({});
    EXPECT_TRUE(*builder.current().spectators == SpectatorList{});
    EXPECT_TRUE(*published->spectators == list);
}

// ---- names are published cleaned ---------------------------------------------------------------

// Names as a hostile server may send them, and what each is published as: a line break, a NUL and
// half a character inside, nothing to show, one character too long, a plain one, none.
std::vector<std::string> const k_raw_names = {std::string("a\n\0d\xC3", 5) + "a", "\x01\x02",
                                              std::string(k_max_player_name_bytes + 1, 'x'), "bob",
                                              ""};
std::vector<std::string> const k_shown_names = {"ada", std::string{k_invalid_player_name},
                                                std::string(k_max_player_name_bytes, 'x'), "bob",
                                                ""};

TEST(SessionViewBuilderNamesTest, TheRosterIsCleanInOrderAndAnEmptyNameStaysEmpty) {
    std::vector<AgentIdentity> roster;
    for (std::string const& name : k_raw_names) {
        roster.push_back(AgentIdentity{.agent_id = 10 + roster.size(), .name = name});
    }
    SessionViewBuilder builder;
    builder.setRoster(roster);
    std::vector<AgentIdentity> const& shown = *builder.current().roster;
    ASSERT_EQ(shown.size(), roster.size());
    for (std::size_t i = 0; i < shown.size(); ++i) {
        EXPECT_EQ(shown[i].agent_id, roster[i].agent_id);
        EXPECT_EQ(shown[i].name, k_shown_names[i]);
    }
}

TEST(SessionViewBuilderNamesTest, TheStatsAreCleanInOrderAndAnEmptyNameStaysEmpty) {
    std::vector<PlayerScore> stats;
    for (std::string const& name : k_raw_names) {
        stats.push_back(PlayerScore{.agent_id = 10 + stats.size(), .kills = 3, .name = name});
    }
    SessionViewBuilder builder;
    builder.setStats(stats);
    std::vector<PlayerScore> const& shown = *builder.current().stats;
    ASSERT_EQ(shown.size(), stats.size());
    for (std::size_t i = 0; i < shown.size(); ++i) {
        EXPECT_EQ(shown[i].agent_id, stats[i].agent_id);
        EXPECT_EQ(shown[i].kills, 3);
        EXPECT_EQ(shown[i].name, k_shown_names[i]);
    }
}

TEST(SessionViewBuilderNamesTest, TheSpectatorsAreCleanInOrderAndAnEmptyNameIsTheInvalidOne) {
    std::vector<std::string> expected = k_shown_names;
    expected.back() = k_invalid_player_name;
    SessionViewBuilder builder;
    builder.setSpectators({.total = 40, .names = k_raw_names});
    EXPECT_EQ(builder.current().spectators->names, expected);
    EXPECT_EQ(int{builder.current().spectators->total}, 40);
}

TEST(SessionViewBuilderNamesTest, ASummaryOfEitherKindHasCleanRowsAndNothingElseChanged) {
    for (MatchSummaryKind const kind : {MatchSummaryKind::k_match, MatchSummaryKind::k_map}) {
        SCOPED_TRACE(kind == MatchSummaryKind::k_match ? "k_match" : "k_map");
        MatchSummary summary;
        summary.kind = kind;
        summary.round_index = 4;
        for (std::string const& name : k_raw_names) {
            SummaryRow row;
            row.agent_id = 10 + summary.rows.size();
            row.name = name;
            row.score = 7;
            summary.rows.push_back(row);
        }
        MatchSummary expected = summary;
        for (std::size_t i = 0; i < expected.rows.size(); ++i) {
            expected.rows[i].name = k_shown_names[i];
        }
        SessionViewBuilder builder;
        builder.setMatchSummary(summary, 123);
        SessionView const& view = builder.current();
        auto const& shown =
            kind == MatchSummaryKind::k_match ? view.match_summary : view.map_summary;
        ASSERT_NE(shown, nullptr);
        EXPECT_TRUE(shown->summary == expected);
        EXPECT_EQ(shown->received_at_ns, 123);
    }
}

// The kill-cam spool carries the live local player over with setLocalPlayer.
TEST(SessionViewBuilderTest, SetLocalPlayerCarriesTheRespawnRefusals) {
    SessionViewBuilder builder;
    LocalPlayerView local;
    local.respawn_refusals = 4;
    builder.setLocalPlayer(local);
    EXPECT_EQ(builder.current().local.respawn_refusals, 4u);
}

// local.agent_id names the local player with or without a body; 0 is a real id.
TEST(SessionViewBuilderSetWorldTest, TheUnspawnedSentinelPublishesNoAgentId) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, k_unspawned_agent_id, {}, ui::BodilessKind::k_owed, 1);
    EXPECT_EQ(builder.current().local.agent_id, std::nullopt);
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AnAbsentAgentKeepsItsIdWithoutABody) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, 7, {}, ui::BodilessKind::k_owed, 2);
    EXPECT_EQ(builder.current().local.agent_id, std::optional<std::uint64_t>{7});
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AgentZeroPresentIsTheLocalBodyWithIdZero) {
    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = 0;
    world.agents = {ego};
    SessionViewBuilder builder;
    builder.setWorld(world, 0, {}, ui::BodilessKind::k_owed, 0);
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

    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_watching, k_spectator_team);
    LocalPlayerView const spectator = builder.current().local;
    EXPECT_FALSE(spectator.has_body);
    EXPECT_EQ(spectator.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_EQ(spectator.state.live.vitals.armor, 0);
    EXPECT_EQ(builder.current().others->size(), 1u) << "everyone else is still published";

    // The same bodiless view with the default kind is a death/funnel step
    // owed, not a deliberate spectate.
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_owed, k_spectator_team);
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
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_watching, k_spectator_team);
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

    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_watching, k_spectator_team);
    LocalPlayerView const first = builder.current().local;
    EXPECT_FALSE(first.has_body);
    EXPECT_EQ(toNanos(first.world_tick), toNanos(world.tick));

    world.tick = tickFromNanos(2'000'000'000);
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_watching, k_spectator_team);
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
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_owed, 0);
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
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind::k_owed, 0);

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

// ---- setWorld's RenderSmoothing ----------------------------------------------------------

constexpr std::uint64_t k_remote_id = k_ego_agent_id + 1;
constexpr std::uint64_t k_rope_on_ego_id = k_ego_agent_id + 2;
constexpr std::uint64_t k_rope_on_world_id = k_ego_agent_id + 3;
constexpr std::uint64_t k_remote_flying_hook_id = k_ego_agent_id + 4;

constexpr std::uint64_t k_free_round = 101;
constexpr std::uint64_t k_attached_to_ego_round = 102;
constexpr std::uint64_t k_stuck_round = 103;
constexpr std::uint64_t k_hover_round = 104;
constexpr std::uint64_t k_attached_to_remote_round = 105;
constexpr std::uint64_t k_plain_round = 106;

constexpr std::uint8_t k_carried_by_ego_team = 1;
constexpr std::uint8_t k_dropped_team = 2;
constexpr std::uint8_t k_carried_by_remote_team = 3;

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

ProjectileState roundOf(std::uint64_t id, ProjectileMotion motion, std::int64_t at_x_mm,
                        std::uint64_t attached_agent = 0) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_ego_agent_id;
    p.spawn.origin = pointMm(at_x_mm - 50, 10, 1000);
    p.live.motion = motion;
    p.live.attached_agent = attached_agent;
    p.live.prev_position = pointMm(at_x_mm - 20, 20, 1000);
    p.live.position = pointMm(at_x_mm, 30, 1000);
    return p;
}

FlagState flagOf(std::uint8_t team, FlagPhase phase, std::uint64_t holder, std::int64_t at_x_mm) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    f.live.holder = holder;
    f.live.position = pointMm(at_x_mm, 40, 0);
    return f;
}

PlayerState agentWithRope(GameMap const& map, std::uint64_t id, double x_m, GrapplePhase phase,
                          GrappleTargetKind target, std::uint64_t target_id) {
    PlayerState a =
        makeSpawnState(map, x_m, 3000.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    a.spawn.agent_id = id;
    a.live.grapple.phase = phase;
    a.live.grapple.target = target;
    a.live.grapple.target_id = target_id;
    a.live.grapple.anchor = pointMm(static_cast<std::int64_t>(x_m) + 7, 70, 2000);
    return a;
}

// A world holding the ego (after the others in the vector), remotes with every rope class, one
// round of every motion class and flags carried by the ego, dropped and carried by a remote. The
// ego's prev_position differs from its position so the two offset fields are told apart.
WorldState smoothingWorld(bool with_ego = true) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    world.agents.push_back(agentWithRope(map, k_remote_id, 5000.0, GrapplePhase::k_idle,
                                         GrappleTargetKind::k_none, 0));
    world.agents.push_back(agentWithRope(map, k_rope_on_ego_id, 6000.0, GrapplePhase::k_attached,
                                         GrappleTargetKind::k_agent, k_ego_agent_id));
    world.agents.push_back(agentWithRope(map, k_rope_on_world_id, 7000.0, GrapplePhase::k_attached,
                                         GrappleTargetKind::k_world, k_ego_agent_id));
    world.agents.push_back(agentWithRope(map, k_remote_flying_hook_id, 8000.0,
                                         GrapplePhase::k_flying, GrappleTargetKind::k_none, 0));
    if (with_ego) {
        PlayerState ego = agentWithRope(map, k_ego_agent_id, 1000.0, GrapplePhase::k_flying,
                                        GrappleTargetKind::k_none, 0);
        ego.live.body.prev_position = pointMm(900, 2950, 0);
        ego.live.look.aim_target = pointMm(40'000, 3000, 1500);
        world.agents.push_back(ego);
    }
    world.projectiles = {
        roundOf(k_free_round, ProjectileMotion::k_free, 10'000),
        roundOf(k_attached_to_ego_round, ProjectileMotion::k_attached, 11'000, k_ego_agent_id),
        roundOf(k_stuck_round, ProjectileMotion::k_stuck, 12'000),
        roundOf(k_hover_round, ProjectileMotion::k_hover, 13'000),
        roundOf(k_attached_to_remote_round, ProjectileMotion::k_attached, 14'000, k_remote_id),
        roundOf(k_plain_round, ProjectileMotion::k_free, 15'000),
    };
    world.flags = {
        flagOf(k_carried_by_ego_team, FlagPhase::k_carried, k_ego_agent_id, 20'000),
        flagOf(k_dropped_team, FlagPhase::k_dropped, k_ego_agent_id, 21'000),
        flagOf(k_carried_by_remote_team, FlagPhase::k_carried, k_remote_id, 22'000),
    };
    return world;
}

void expectShifted(Vec3Point<ExactLength> const& got, Vec3Point<ExactLength> const& base,
                   Vec3i const& by) {
    EXPECT_QUANTITY_EQ(got.x, base.x + exactLengthFromMm(by.x));
    EXPECT_QUANTITY_EQ(got.y, base.y + exactLengthFromMm(by.y));
    EXPECT_QUANTITY_EQ(got.z, base.z + exactLengthFromMm(by.z));
}

void expectSame(Vec3Point<ExactLength> const& got, Vec3Point<ExactLength> const& base) {
    expectShifted(got, base, Vec3i{});
}

PlayerState const& agentById(std::vector<PlayerState> const& agents, std::uint64_t id) {
    for (PlayerState const& a : agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return agents.front();
}

ProjectileState const& roundById(std::vector<ProjectileState> const& rounds, std::uint64_t id) {
    for (ProjectileState const& p : rounds) {
        if (p.spawn.id == id) return p;
    }
    ADD_FAILURE() << "no round " << id;
    return rounds.front();
}

FlagState const& flagByTeam(std::vector<FlagState> const& flags, std::uint8_t team) {
    for (FlagState const& f : flags) {
        if (f.spawn.team_id == team) return f;
    }
    ADD_FAILURE() << "no flag of team " << static_cast<int>(team);
    return flags.front();
}

SessionView smoothedView(WorldState const& world, RenderSmoothing const& smoothing) {
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, smoothing, ui::BodilessKind::k_watching, 0);
    return builder.current();
}

Vec3i const k_ego_pos{500, -300, 100};
Vec3i const k_ego_prev{700, -450, 160};
Vec3i const k_round_pos{-40, 25, 9};
Vec3i const k_round_prev{-60, 35, 12};

void expectAllUnmoved(SessionView const& view, WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) {
            ASSERT_TRUE(view.local.has_body);
            expectSame(view.local.state.live.body.position, a.live.body.position);
            expectSame(view.local.state.live.body.prev_position, a.live.body.prev_position);
            expectSame(view.local.state.live.grapple.anchor, a.live.grapple.anchor);
            continue;
        }
        PlayerState const& got = agentById(*view.others, a.spawn.agent_id);
        expectSame(got.live.body.position, a.live.body.position);
        expectSame(got.live.body.prev_position, a.live.body.prev_position);
        expectSame(got.live.grapple.anchor, a.live.grapple.anchor);
    }
    for (ProjectileState const& p : world.projectiles) {
        ProjectileState const& got = roundById(*view.projectiles, p.spawn.id);
        expectSame(got.live.position, p.live.position);
        expectSame(got.live.prev_position, p.live.prev_position);
        expectSame(got.spawn.origin, p.spawn.origin);
    }
    for (FlagState const& f : world.flags) {
        expectSame(flagByTeam(*view.flags, f.spawn.team_id).live.position, f.live.position);
    }
}

TEST(SessionViewBuilderSmoothingTest, ADefaultSmoothingPublishesEveryPositionUnchanged) {
    WorldState const world = smoothingWorld();
    expectAllUnmoved(smoothedView(world, RenderSmoothing{}), world);
}

// The local body takes position_mm on position and prev_position_mm on prev_position; every
// other agent's body stays where the world has it.
TEST(SessionViewBuilderSmoothingTest, TheEgoOffsetMovesTheLocalPositionAndPrevPositionOnly) {
    WorldState const world = smoothingWorld();
    PlayerState const& local = agentById(world.agents, k_ego_agent_id);
    SessionView const view = smoothedView(
        world, RenderSmoothing{.ego = {.position_mm = k_ego_pos, .prev_position_mm = k_ego_prev}});
    ASSERT_TRUE(view.local.has_body);
    expectShifted(view.local.state.live.body.position, local.live.body.position, k_ego_pos);
    expectShifted(view.local.state.live.body.prev_position, local.live.body.prev_position,
                  k_ego_prev);
    ASSERT_TRUE(view.local.state.live.look.aim_target.has_value());
    expectSame(*view.local.state.live.look.aim_target, *local.live.look.aim_target);
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) continue;
        PlayerState const& got = agentById(*view.others, a.spawn.agent_id);
        expectSame(got.live.body.position, a.live.body.position);
        expectSame(got.live.body.prev_position, a.live.body.prev_position);
    }
}

TEST(SessionViewBuilderSmoothingTest, AnEgoOffsetWithoutALocalBodyChangesNothing) {
    WorldState const world = smoothingWorld(/*with_ego=*/false);
    SessionView const view = smoothedView(
        world, RenderSmoothing{.ego = {.position_mm = k_ego_pos, .prev_position_mm = k_ego_prev}});
    EXPECT_FALSE(view.local.has_body);
    expectAllUnmoved(view, world);
}

// What the ego carries moves with it: the round attached to it (both fields), the flag it holds
// and a remote's rope hooked onto it (position_mm).
TEST(SessionViewBuilderSmoothingTest, WhatTheEgoCarriesMovesWithTheEgoOffset) {
    WorldState const world = smoothingWorld();
    SessionView const view = smoothedView(
        world, RenderSmoothing{.ego = {.position_mm = k_ego_pos, .prev_position_mm = k_ego_prev}});

    ProjectileState const& in_round = roundById(world.projectiles, k_attached_to_ego_round);
    ProjectileState const& out_round = roundById(*view.projectiles, k_attached_to_ego_round);
    expectShifted(out_round.live.position, in_round.live.position, k_ego_pos);
    expectShifted(out_round.live.prev_position, in_round.live.prev_position, k_ego_prev);
    expectSame(out_round.spawn.origin, in_round.spawn.origin);

    expectShifted(flagByTeam(*view.flags, k_carried_by_ego_team).live.position,
                  flagByTeam(world.flags, k_carried_by_ego_team).live.position, k_ego_pos);

    expectShifted(agentById(*view.others, k_rope_on_ego_id).live.grapple.anchor,
                  agentById(world.agents, k_rope_on_ego_id).live.grapple.anchor, k_ego_pos);
}

// The twins of each carried class stay: a stuck round, a round on a remote, a dropped flag, a
// flag a remote carries, a rope on the world, a remote's flying hook and the ego's own hook.
TEST(SessionViewBuilderSmoothingTest, WhatTheEgoDoesNotCarryIgnoresTheEgoOffset) {
    WorldState const world = smoothingWorld();
    SessionView const view = smoothedView(
        world, RenderSmoothing{.ego = {.position_mm = k_ego_pos, .prev_position_mm = k_ego_prev}});

    for (std::uint64_t id :
         {k_free_round, k_stuck_round, k_hover_round, k_attached_to_remote_round, k_plain_round}) {
        SCOPED_TRACE(id);
        ProjectileState const& in = roundById(world.projectiles, id);
        ProjectileState const& out = roundById(*view.projectiles, id);
        expectSame(out.live.position, in.live.position);
        expectSame(out.live.prev_position, in.live.prev_position);
        expectSame(out.spawn.origin, in.spawn.origin);
    }
    for (std::uint8_t team : {k_dropped_team, k_carried_by_remote_team}) {
        SCOPED_TRACE(static_cast<int>(team));
        expectSame(flagByTeam(*view.flags, team).live.position,
                   flagByTeam(world.flags, team).live.position);
    }
    for (std::uint64_t id : {k_remote_id, k_rope_on_world_id, k_remote_flying_hook_id}) {
        SCOPED_TRACE(id);
        expectSame(agentById(*view.others, id).live.grapple.anchor,
                   agentById(world.agents, id).live.grapple.anchor);
    }
    expectSame(view.local.state.live.grapple.anchor,
               agentById(world.agents, k_ego_agent_id).live.grapple.anchor);
}

// A rounds entry moves exactly its own free round (both fields), never its spawn.origin.
TEST(SessionViewBuilderSmoothingTest, ARoundsEntryMovesOnlyItsFreeRound) {
    WorldState const world = smoothingWorld();
    RenderSmoothing smoothing;
    smoothing.rounds[k_free_round] = {.position_mm = k_round_pos, .prev_position_mm = k_round_prev};
    SessionView const view = smoothedView(world, smoothing);

    ProjectileState const& in = roundById(world.projectiles, k_free_round);
    ProjectileState const& out = roundById(*view.projectiles, k_free_round);
    expectShifted(out.live.position, in.live.position, k_round_pos);
    expectShifted(out.live.prev_position, in.live.prev_position, k_round_prev);
    expectSame(out.spawn.origin, in.spawn.origin);

    ProjectileState const& plain = roundById(*view.projectiles, k_plain_round);
    expectSame(plain.live.position, roundById(world.projectiles, k_plain_round).live.position);
    ASSERT_TRUE(view.local.has_body);
    expectSame(view.local.state.live.body.position,
               agentById(world.agents, k_ego_agent_id).live.body.position);
}

TEST(SessionViewBuilderSmoothingTest, ARoundsEntryOnARoundThatIsNotFreeIsIgnored) {
    WorldState const world = smoothingWorld();
    RenderSmoothing smoothing;
    for (std::uint64_t id : {k_stuck_round, k_hover_round, k_attached_to_remote_round}) {
        smoothing.rounds[id] = {.position_mm = k_round_pos, .prev_position_mm = k_round_prev};
    }
    SessionView const view = smoothedView(world, smoothing);
    for (std::uint64_t id : {k_stuck_round, k_hover_round, k_attached_to_remote_round}) {
        SCOPED_TRACE(id);
        ProjectileState const& in = roundById(world.projectiles, id);
        ProjectileState const& out = roundById(*view.projectiles, id);
        expectSame(out.live.position, in.live.position);
        expectSame(out.live.prev_position, in.live.prev_position);
    }
}

TEST(SessionViewBuilderSmoothingTest, ARoundsEntryForAnUnknownIdIsIgnored) {
    WorldState const world = smoothingWorld();
    RenderSmoothing smoothing;
    smoothing.rounds[999'999] = {.position_mm = k_round_pos, .prev_position_mm = k_round_prev};
    expectAllUnmoved(smoothedView(world, smoothing), world);
}

// A round attached to the ego takes the ego offset, not its own rounds entry.
TEST(SessionViewBuilderSmoothingTest, ARoundAttachedToTheEgoTakesTheEgoOffsetOverItsEntry) {
    WorldState const world = smoothingWorld();
    RenderSmoothing smoothing{.ego = {.position_mm = k_ego_pos, .prev_position_mm = k_ego_prev}};
    smoothing.rounds[k_attached_to_ego_round] = {.position_mm = k_round_pos,
                                                 .prev_position_mm = k_round_prev};
    SessionView const view = smoothedView(world, smoothing);
    ProjectileState const& in = roundById(world.projectiles, k_attached_to_ego_round);
    ProjectileState const& out = roundById(*view.projectiles, k_attached_to_ego_round);
    expectShifted(out.live.position, in.live.position, k_ego_pos);
    expectShifted(out.live.prev_position, in.live.prev_position, k_ego_prev);
}

// ---- setWorld's remote agents and looks ----------------------------------------------------

constexpr std::uint64_t k_r_id = k_ego_agent_id + 11;          // the smoothed remote R
constexpr std::uint64_t k_rope_on_r_id = k_ego_agent_id + 12;  // a remote hooked onto R
constexpr std::uint64_t k_bystander_id = k_ego_agent_id + 13;  // a remote with no entry
constexpr std::uint64_t k_rope_on_bystander_id = k_ego_agent_id + 14;

constexpr std::uint64_t k_attached_to_r_round = 201;
constexpr std::uint64_t k_own_free_round_near_r = 202;
constexpr std::uint64_t k_attached_to_bystander_round = 203;

constexpr std::uint8_t k_carried_by_r_team = 4;
constexpr std::uint8_t k_dropped_near_r_team = 5;
constexpr std::uint8_t k_carried_by_bystander_team = 6;

Vec3i const k_r_pos{300, -200, 50};
Vec3i const k_r_prev{420, -260, 70};

// A world holding R (its own hook flying, prev_position apart from position), a remote whose
// rope hooks R, a bystander and a remote hooked onto the bystander, and the ego hooked onto R;
// a round attached to R and its twins, a flag R carries and its twins.
WorldState remoteSmoothingWorld() {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    PlayerState r =
        agentWithRope(map, k_r_id, 5000.0, GrapplePhase::k_flying, GrappleTargetKind::k_none, 0);
    r.live.body.prev_position = pointMm(4900, 2950, 10);
    world.agents.push_back(r);
    world.agents.push_back(agentWithRope(map, k_rope_on_r_id, 6000.0, GrapplePhase::k_attached,
                                         GrappleTargetKind::k_agent, k_r_id));
    world.agents.push_back(agentWithRope(map, k_bystander_id, 7000.0, GrapplePhase::k_idle,
                                         GrappleTargetKind::k_none, 0));
    world.agents.push_back(agentWithRope(map, k_rope_on_bystander_id, 8000.0,
                                         GrapplePhase::k_attached, GrappleTargetKind::k_agent,
                                         k_bystander_id));
    world.agents.push_back(agentWithRope(map, k_ego_agent_id, 1000.0, GrapplePhase::k_attached,
                                         GrappleTargetKind::k_agent, k_r_id));
    world.projectiles = {
        roundOf(k_attached_to_r_round, ProjectileMotion::k_attached, 5100, k_r_id),
        roundOf(k_own_free_round_near_r, ProjectileMotion::k_free, 5050),
        roundOf(k_attached_to_bystander_round, ProjectileMotion::k_attached, 7100, k_bystander_id),
    };
    world.flags = {
        flagOf(k_carried_by_r_team, FlagPhase::k_carried, k_r_id, 5000),
        flagOf(k_dropped_near_r_team, FlagPhase::k_dropped, k_r_id, 5020),
        flagOf(k_carried_by_bystander_team, FlagPhase::k_carried, k_bystander_id, 7000),
    };
    return world;
}

RenderSmoothing remoteOffset(std::uint64_t id) {
    RenderSmoothing smoothing;
    smoothing.agents[id] = {.position_mm = k_r_pos, .prev_position_mm = k_r_prev};
    return smoothing;
}

TEST(SessionViewBuilderRemoteSmoothingTest, AnAgentsEntryMovesTheRemoteBodyOnBothFields) {
    WorldState const world = remoteSmoothingWorld();
    SessionView const view = smoothedView(world, remoteOffset(k_r_id));
    PlayerState const& in = agentById(world.agents, k_r_id);
    PlayerState const& out = agentById(*view.others, k_r_id);
    expectShifted(out.live.body.position, in.live.body.position, k_r_pos);
    expectShifted(out.live.body.prev_position, in.live.body.prev_position, k_r_prev);
}

// What R carries moves with R: its attached round (both fields), the flag it holds, and the
// ropes hooked onto it from another remote and from the local agent (position_mm).
TEST(SessionViewBuilderRemoteSmoothingTest, WhatTheRemoteCarriesMovesWithItsOffset) {
    WorldState const world = remoteSmoothingWorld();
    SessionView const view = smoothedView(world, remoteOffset(k_r_id));

    ProjectileState const& in_round = roundById(world.projectiles, k_attached_to_r_round);
    ProjectileState const& out_round = roundById(*view.projectiles, k_attached_to_r_round);
    expectShifted(out_round.live.position, in_round.live.position, k_r_pos);
    expectShifted(out_round.live.prev_position, in_round.live.prev_position, k_r_prev);
    expectSame(out_round.spawn.origin, in_round.spawn.origin);

    expectShifted(flagByTeam(*view.flags, k_carried_by_r_team).live.position,
                  flagByTeam(world.flags, k_carried_by_r_team).live.position, k_r_pos);

    expectShifted(agentById(*view.others, k_rope_on_r_id).live.grapple.anchor,
                  agentById(world.agents, k_rope_on_r_id).live.grapple.anchor, k_r_pos);
    ASSERT_TRUE(view.local.has_body);
    expectShifted(view.local.state.live.grapple.anchor,
                  agentById(world.agents, k_ego_agent_id).live.grapple.anchor, k_r_pos);
}

// The non-carried twins stay: R's own flying hook, an own free round near R without a rounds
// entry, a dropped flag near R, what the bystander carries, the local body and the bystander.
TEST(SessionViewBuilderRemoteSmoothingTest, WhatTheRemoteDoesNotCarryStays) {
    WorldState const world = remoteSmoothingWorld();
    SessionView const view = smoothedView(world, remoteOffset(k_r_id));

    expectSame(agentById(*view.others, k_r_id).live.grapple.anchor,
               agentById(world.agents, k_r_id).live.grapple.anchor);
    expectSame(agentById(*view.others, k_rope_on_bystander_id).live.grapple.anchor,
               agentById(world.agents, k_rope_on_bystander_id).live.grapple.anchor);
    for (std::uint64_t id : {k_own_free_round_near_r, k_attached_to_bystander_round}) {
        SCOPED_TRACE(id);
        ProjectileState const& in = roundById(world.projectiles, id);
        ProjectileState const& out = roundById(*view.projectiles, id);
        expectSame(out.live.position, in.live.position);
        expectSame(out.live.prev_position, in.live.prev_position);
    }
    for (std::uint8_t team : {k_dropped_near_r_team, k_carried_by_bystander_team}) {
        SCOPED_TRACE(static_cast<int>(team));
        expectSame(flagByTeam(*view.flags, team).live.position,
                   flagByTeam(world.flags, team).live.position);
    }
    for (std::uint64_t id : {k_rope_on_r_id, k_bystander_id, k_rope_on_bystander_id}) {
        SCOPED_TRACE(id);
        PlayerState const& in = agentById(world.agents, id);
        PlayerState const& out = agentById(*view.others, id);
        expectSame(out.live.body.position, in.live.body.position);
        expectSame(out.live.body.prev_position, in.live.body.prev_position);
    }
    ASSERT_TRUE(view.local.has_body);
    PlayerState const& ego = agentById(world.agents, k_ego_agent_id);
    expectSame(view.local.state.live.body.position, ego.live.body.position);
    expectSame(view.local.state.live.body.prev_position, ego.live.body.prev_position);
}

// R's own grapple anchor stays in every phase, also when R's rope hooks another agent.
TEST(SessionViewBuilderRemoteSmoothingTest, TheRemotesOwnAnchorNeverMoves) {
    GameMap const map = makeFlatMap();
    for (auto [phase, target] : {std::pair{GrapplePhase::k_idle, GrappleTargetKind::k_none},
                                 std::pair{GrapplePhase::k_flying, GrappleTargetKind::k_none},
                                 std::pair{GrapplePhase::k_attached, GrappleTargetKind::k_world},
                                 std::pair{GrapplePhase::k_attached, GrappleTargetKind::k_agent}}) {
        SCOPED_TRACE(static_cast<int>(phase));
        WorldState world = remoteSmoothingWorld();
        world.agents.front() = agentWithRope(map, k_r_id, 5000.0, phase, target, k_bystander_id);
        SessionView const view = smoothedView(world, remoteOffset(k_r_id));
        expectSame(agentById(*view.others, k_r_id).live.grapple.anchor,
                   agentById(world.agents, k_r_id).live.grapple.anchor);
    }
}

// A round attached to R takes R's offset and ignores its own rounds entry.
TEST(SessionViewBuilderRemoteSmoothingTest, ARoundAttachedToTheRemoteIgnoresItsRoundsEntry) {
    WorldState const world = remoteSmoothingWorld();
    RenderSmoothing smoothing = remoteOffset(k_r_id);
    smoothing.rounds[k_attached_to_r_round] = {.position_mm = k_round_pos,
                                               .prev_position_mm = k_round_prev};
    SessionView const view = smoothedView(world, smoothing);
    ProjectileState const& in = roundById(world.projectiles, k_attached_to_r_round);
    ProjectileState const& out = roundById(*view.projectiles, k_attached_to_r_round);
    expectShifted(out.live.position, in.live.position, k_r_pos);
    expectShifted(out.live.prev_position, in.live.prev_position, k_r_prev);
}

TEST(SessionViewBuilderRemoteSmoothingTest, AnAgentsEntryForTheLocalIdChangesNothing) {
    WorldState const world = remoteSmoothingWorld();
    WorldState hooked_on_ego = world;
    for (PlayerState& a : hooked_on_ego.agents) {
        if (a.spawn.agent_id == k_rope_on_r_id) a.live.grapple.target_id = k_ego_agent_id;
    }
    expectAllUnmoved(smoothedView(hooked_on_ego, remoteOffset(k_ego_agent_id)), hooked_on_ego);
}

TEST(SessionViewBuilderRemoteSmoothingTest, AnAgentsEntryForAnUnknownIdIsIgnored) {
    WorldState const world = remoteSmoothingWorld();
    expectAllUnmoved(smoothedView(world, remoteOffset(999'999)), world);
}

// Two copies of R's id: every copy is displaced.
TEST(SessionViewBuilderRemoteSmoothingTest, EveryCopyOfARepeatedRemoteIdIsDisplaced) {
    GameMap const map = makeFlatMap();
    WorldState world = remoteSmoothingWorld();
    world.agents.push_back(
        agentWithRope(map, k_r_id, 9000.0, GrapplePhase::k_idle, GrappleTargetKind::k_none, 0));
    SessionView const view = smoothedView(world, remoteOffset(k_r_id));
    std::vector<PlayerState const*> in;
    std::vector<PlayerState const*> out;
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_r_id) in.push_back(&a);
    }
    for (PlayerState const& a : *view.others) {
        if (a.spawn.agent_id == k_r_id) out.push_back(&a);
    }
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        SCOPED_TRACE(i);
        expectShifted(out[i]->live.body.position, in[i]->live.body.position, k_r_pos);
        expectShifted(out[i]->live.body.prev_position, in[i]->live.body.prev_position, k_r_prev);
    }
}

// A world whose remote R aims at a point with its laser on, a mark, held controls and guided.
WorldState lookingRemoteWorld() {
    WorldState world = remoteSmoothingWorld();
    for (PlayerState& a : world.agents) {
        a.live.look.view_yaw = 1234;
        a.live.look.view_pitch = -567;
        a.live.look.aim_target = pointMm(40'000, 3000, 1500);
        a.live.look.laser_on = true;
        a.live.look.laser_mark = k_bystander_id;
        a.live.look.guided = true;
        a.live.look.held.jet_held = true;
        a.live.look.held.thrust_z = 1;
    }
    return world;
}

void expectLookUnchanged(AgentLook const& got, AgentLook const& in) {
    EXPECT_EQ(got.view_yaw, in.view_yaw);
    EXPECT_EQ(got.view_pitch, in.view_pitch);
    ASSERT_EQ(got.aim_target.has_value(), in.aim_target.has_value());
    if (in.aim_target) expectSame(*got.aim_target, *in.aim_target);
}

TEST(SessionViewBuilderRemoteLookTest, ALooksEntryWritesTheAnglesAndClearsTheAimTargetOnly) {
    WorldState const world = lookingRemoteWorld();
    RenderSmoothing smoothing;
    smoothing.looks[k_r_id] = LookQuanta{.yaw = 40'000, .pitch = 2'500};
    SessionView const view = smoothedView(world, smoothing);
    AgentLook const& in = agentById(world.agents, k_r_id).live.look;
    AgentLook const& out = agentById(*view.others, k_r_id).live.look;
    EXPECT_EQ(out.view_yaw, 40'000);
    EXPECT_EQ(out.view_pitch, 2'500);
    EXPECT_FALSE(out.aim_target.has_value());
    EXPECT_EQ(out.laser_on, in.laser_on);
    EXPECT_EQ(out.laser_mark, in.laser_mark);
    EXPECT_EQ(out.guided, in.guided);
    EXPECT_TRUE(out.held == in.held);

    for (std::uint64_t id : {k_rope_on_r_id, k_bystander_id}) {
        SCOPED_TRACE(id);
        expectLookUnchanged(agentById(*view.others, id).live.look,
                            agentById(world.agents, id).live.look);
    }
    expectLookUnchanged(view.local.state.live.look,
                        agentById(world.agents, k_ego_agent_id).live.look);
}

TEST(SessionViewBuilderRemoteLookTest, ALooksEntryForTheLocalOrAnUnknownIdChangesNothing) {
    WorldState const world = lookingRemoteWorld();
    RenderSmoothing smoothing;
    smoothing.looks[k_ego_agent_id] = LookQuanta{.yaw = 40'000, .pitch = 2'500};
    smoothing.looks[999'999] = LookQuanta{.yaw = 40'000, .pitch = 2'500};
    SessionView const view = smoothedView(world, smoothing);
    ASSERT_TRUE(view.local.has_body);
    expectLookUnchanged(view.local.state.live.look,
                        agentById(world.agents, k_ego_agent_id).live.look);
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) continue;
        SCOPED_TRACE(a.spawn.agent_id);
        expectLookUnchanged(agentById(*view.others, a.spawn.agent_id).live.look, a.live.look);
    }
}

TEST(SessionViewBuilderRemoteLookTest, ADefaultSmoothingPublishesEveryPositionAndLookUnchanged) {
    WorldState const world = lookingRemoteWorld();
    SessionView const view = smoothedView(world, RenderSmoothing{});
    expectAllUnmoved(view, world);
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) continue;
        SCOPED_TRACE(a.spawn.agent_id);
        expectLookUnchanged(agentById(*view.others, a.spawn.agent_id).live.look, a.live.look);
    }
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

TEST(SessionViewBuilderRoundsTest, OnlyResetWorldChangesTheWorldEpoch) {
    SessionViewBuilder builder;
    builder.resetWorld();
    SessionView const first = builder.current();

    builder.resetRounds();
    SessionView const rounds = builder.current();
    EXPECT_NE(rounds.round_epoch, first.round_epoch);
    EXPECT_EQ(rounds.world_epoch, first.world_epoch);

    builder.resetRoundsAbove(rounds.round_epoch + 5);
    SessionView const above = builder.current();
    EXPECT_NE(above.round_epoch, rounds.round_epoch);
    EXPECT_EQ(above.world_epoch, first.world_epoch);

    builder.resetWorld();
    EXPECT_NE(builder.current().round_epoch, above.round_epoch);
    EXPECT_NE(builder.current().world_epoch, above.world_epoch);
}

TEST(SessionViewBuilderRoundsTest, ResetWorldEmptiesTheEndedRoundsLikeResetRounds) {
    ProjectileState p;
    p.spawn.id = 11;
    WorldState with_round;
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(k_physics_tick_ns);
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    ASSERT_FALSE(buffer.read().ended_rounds->empty());
    builder.resetWorld();
    builder.publish(&buffer);
    EXPECT_TRUE(buffer.read().ended_rounds->empty());
}

TEST(SessionViewBuilderRoundsTest, ResetWorldAbovePutsBothEpochsAboveBothViews) {
    for (auto const& [round, world] : {std::pair<std::uint64_t, std::uint64_t>{0, 0},
                                       std::pair<std::uint64_t, std::uint64_t>{40, 1},
                                       std::pair<std::uint64_t, std::uint64_t>{1, 40},
                                       std::pair<std::uint64_t, std::uint64_t>{40, 50}}) {
        SCOPED_TRACE(std::to_string(round) + " " + std::to_string(world));
        SessionViewBuilder builder;
        for (int i = 0; i < 3; ++i) builder.resetWorld();
        SessionView const before = builder.current();
        SessionView shown;
        shown.round_epoch = round;
        shown.world_epoch = world;
        builder.resetWorldAbove(shown);
        EXPECT_EQ(builder.current().round_epoch, std::max(before.round_epoch, round) + 1);
        EXPECT_EQ(builder.current().world_epoch, std::max(before.world_epoch, world) + 1);
    }
}

TEST(SessionViewBuilderRoundsTest, ResetWorldAboveEmptiesTheEndedRounds) {
    ProjectileState p;
    p.spawn.id = 11;
    WorldState with_round;
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(k_physics_tick_ns);
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    ASSERT_FALSE(buffer.read().ended_rounds->empty());
    builder.resetWorldAbove(SessionView{});
    builder.publish(&buffer);
    EXPECT_TRUE(buffer.read().ended_rounds->empty());
}

TEST(SessionViewBuilderTest, SetDelayStaysOnEveryPublishUntilReplaced) {
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().delay, DelayView{});
    DelayView const delay{.delayed = true, .delay_s = 60, .starts_at_ns = 123};
    builder.setDelay(delay);
    builder.setWorld(WorldState{}, 0, {}, ui::BodilessKind::k_owed, 0);
    builder.resetWorld();
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().delay, delay);
    builder.setDelay({});
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().delay, DelayView{});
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
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind{}, 0);
    ASSERT_TRUE(builder.current().constraint.clamped());
    EXPECT_EQ(builder.current().constraint.slice().origin.x, 100.0);
    EXPECT_EQ(builder.current().constraint.slice().origin.y, 200.0);
    EXPECT_EQ(builder.current().constraint.slice().direction.y, 1.0);

    world.rules.constraint = freeHeading();
    builder.setWorld(world, k_ego_agent_id, {}, ui::BodilessKind{}, 0);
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
