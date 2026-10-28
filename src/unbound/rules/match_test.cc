#include "src/unbound/rules/match.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

// The match rules (rules/match.hpp) over hand-built worlds: every MatchState is built through
// applyMatchAction(SetModeRules{...}) with small ModeRules of the test's own (inputs, not
// tuning), and every world edit is read from the returned list, never applied.
namespace unbound {
namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;

TickPoint atNs(std::int64_t ns_since_origin) { return tickFromNanos(ns_since_origin); }
TickPoint atSeconds(std::int64_t seconds) { return atNs(seconds * k_second_ns); }
TickPoint oneTickAfter(TickPoint t) { return atNs(toNanos(t) + k_physics_tick_ns); }
TickPoint oneTickBefore(TickPoint t) { return atNs(toNanos(t) - k_physics_tick_ns); }

PlayerState body(std::uint64_t id, std::uint8_t team, double x_mm = 0.0, double y_mm = 0.0) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.live.body.position = Vec3Point<ExactLength>{static_cast<std::int64_t>(x_mm) * mm,
                                                  static_cast<std::int64_t>(y_mm) * mm, 0 * mm};
    return p;
}

WorldState worldAt(TickPoint tick, std::vector<PlayerState> agents = {}) {
    WorldState w;
    w.tick = tick;
    w.agents = std::move(agents);
    return w;
}

MatchStep act(MatchState const& prev, MatchAction const& action, GameMap const& map,
              WorldState const& world) {
    return applyMatchAction(prev, action, MatchContext{map, world});
}

MatchStep step(MatchState const& prev, WorldStepEvents const& events, GameMap const& map,
               WorldState const& world) {
    return stepMatch(prev, events, MatchContext{map, world});
}

MatchState withRules(ModeRules const& rules, GameMap const& map, WorldState const& world) {
    return act(MatchState{}, SetModeRules{rules}, map, world).next;
}

template <class Edit>
std::size_t countEdits(std::vector<WorldEdit> const& edits) {
    return static_cast<std::size_t>(
        std::count_if(edits.begin(), edits.end(),
                      [](WorldEdit const& e) { return std::holds_alternative<Edit>(e); }));
}

// DeployableState, AddDeployable and MatchStep have no operator== (Vec3/Vec3Point have none), so
// WorldEdit and MatchStep equality are compared field by field here.
bool sameDeployable(DeployableState const& a, DeployableState const& b) {
    auto same_point = [](auto const& p, auto const& q) {
        return p.x == q.x && p.y == q.y && p.z == q.z;
    };
    return a.spawn.id == b.spawn.id && a.spawn.owner == b.spawn.owner &&
           a.spawn.team_id == b.spawn.team_id && a.spawn.kind == b.spawn.kind &&
           same_point(a.spawn.center, b.spawn.center) &&
           same_point(a.spawn.half_extents, b.spawn.half_extents) && a.spawn.yaw == b.spawn.yaw &&
           a.spawn.hitpoints_max == b.spawn.hitpoints_max &&
           a.spawn.shield_max == b.spawn.shield_max && a.live.hitpoints == b.live.hitpoints &&
           a.live.shield == b.live.shield;
}

bool sameEdit(WorldEdit const& a, WorldEdit const& b) {
    if (a.index() != b.index()) return false;
    return std::visit(
        [&](auto const& x) {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same_v<T, AddDeployable>) {
                return sameDeployable(x.state, std::get<AddDeployable>(b).state);
            } else {
                return x == std::get<T>(b);
            }
        },
        a);
}

bool sameEdits(std::vector<WorldEdit> const& a, std::vector<WorldEdit> const& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), sameEdit);
}

bool sameStep(MatchStep const& a, MatchStep const& b) {
    return a.next == b.next && sameEdits(a.edits, b.edits) && a.events == b.events &&
           a.accepted == b.accepted && a.team_id == b.team_id;
}

std::vector<WorldEdit>::const_iterator findEdit(std::vector<WorldEdit> const& edits,
                                                WorldEdit const& edit) {
    return std::find_if(edits.begin(), edits.end(),
                        [&](WorldEdit const& e) { return sameEdit(e, edit); });
}

bool hasEdit(std::vector<WorldEdit> const& edits, WorldEdit const& edit) {
    return findEdit(edits, edit) != edits.end();
}

std::vector<MatchEventKind> kinds(std::vector<MatchEventData> const& events) {
    std::vector<MatchEventKind> out;
    for (MatchEventData const& e : events) out.push_back(e.kind);
    return out;
}

std::optional<MatchEventData> firstOf(std::vector<MatchEventData> const& events,
                                      MatchEventKind kind) {
    for (MatchEventData const& e : events) {
        if (e.kind == kind) return e;
    }
    return std::nullopt;
}

WorldStepEvents deaths(std::vector<DeathEvent> list) {
    WorldStepEvents e;
    e.deaths = std::move(list);
    return e;
}

WorldStepEvents flagEvents(std::vector<FlagEvent> list) {
    WorldStepEvents e;
    e.flags = std::move(list);
    return e;
}

ModeRules duelRules() {
    ModeRules r;
    r.kind = ModeKind::k_duel;
    r.team_count = 2;
    r.scoring = ScoringKind::k_rounds;
    r.life = LifeKind::k_round_based;
    r.score_limit = 3;
    r.time_limit_s = 0;
    r.warmup_s = 1;
    r.intermission_s = 1;
    return r;
}

ModeRules teamKillsRules() {
    ModeRules r;
    r.kind = ModeKind::k_tdm;
    r.team_count = 2;
    r.scoring = ScoringKind::k_kills;
    r.life = LifeKind::k_continuous;
    r.score_limit = 100;
    r.time_limit_s = 0;
    r.warmup_s = 0;
    r.intermission_s = 1;
    return r;
}

ModeRules captureRules() {
    ModeRules r = teamKillsRules();
    r.kind = ModeKind::k_ctf;
    r.scoring = ScoringKind::k_captures;
    return r;
}

ModeRules roamRules() {
    ModeRules r;
    r.kind = ModeKind::k_roam;
    return r;
}

// Records the given (id, team) pairs.
MatchState recordTeams(MatchState m, std::vector<std::pair<std::uint64_t, std::uint8_t>> teams,
                       GameMap const& map, WorldState const& world) {
    for (auto const& [id, team] : teams) m = act(m, RecordTeam{id, team}, map, world).next;
    return m;
}

// Round-based rules with `ladder` joined in order, each entrant then recorded on the team its
// ladder slot will give it (1..team_count) or the spectator sentinel behind, so the warmup
// promotion changes nothing.
MatchState roundBasedWithLadder(ModeRules const& rules, std::vector<std::uint64_t> const& ladder,
                                GameMap const& map, WorldState const& world) {
    MatchState m = withRules(rules, map, world);
    for (std::size_t i = 0; i < ladder.size(); ++i) {
        m = act(m, JoinQueue{ladder[i]}, map, world).next;
        std::uint8_t const team =
            i < rules.team_count ? static_cast<std::uint8_t>(i + 1) : k_spectator_team;
        m = act(m, RecordTeam{ladder[i], team}, map, world).next;
    }
    return m;
}

// A slice-wars-legal 3-zone map on flatFloor: zones[0..2] at y = -6000/0/6000 mm, team 1's stand
// in zones[0], team 2's in zones[2], each zone with one linked spawn zone per team at x = -1500
// (team 1) / +1500 (team 2) mm.
GameMap sliceWarsMap() {
    GameMap map = flatFloor();
    double const rows_mm[3] = {-6000.0, 0.0, 6000.0};
    for (std::size_t i = 0; i < 3; ++i) {
        MapZone zone;
        zone.kind = MapZoneKind::k_capture;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = 0.0;
        zone.footprint.center_y_mm = rows_mm[i];
        zone.footprint.radius_mm = 2500.0;
        zone.name = "zone" + std::to_string(i);
        map.zones.push_back(zone);

        SpawnZone team1;
        team1.footprint.shape = RegionShape::k_circle;
        team1.footprint.center_x_mm = -1500.0;
        team1.footprint.center_y_mm = rows_mm[i];
        team1.footprint.radius_mm = 400.0;
        team1.team_id = 1;
        team1.zone_index = static_cast<std::int32_t>(i);
        map.spawn_zones.push_back(team1);

        SpawnZone team2 = team1;
        team2.footprint.center_x_mm = 1500.0;
        team2.team_id = 2;
        map.spawn_zones.push_back(team2);
    }
    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.y_mm = rows_mm[0];
    map.objectives.push_back(stand1);
    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.y_mm = rows_mm[2];
    map.objectives.push_back(stand2);
    return map;
}

ModeRules sliceWarsRules() {
    ModeRules r = duelRules();
    r.kind = ModeKind::k_slice_wars;
    r.score_limit = 0;
    return r;
}

// ============================================================================
// applyMatchAction: SetModeRules
// ============================================================================

TEST(ApplyMatchActionTest, SetModeRulesGivesLiveForRoamAndWarmupOtherwise) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(3));
    EXPECT_EQ(withRules(roamRules(), map, world).phase, MatchPhase::k_live);
    EXPECT_EQ(withRules(duelRules(), map, world).phase, MatchPhase::k_warmup);
    EXPECT_EQ(withRules(teamKillsRules(), map, world).phase, MatchPhase::k_warmup);
}

TEST(ApplyMatchActionTest, SetModeRulesStartsThePhaseAndRoundClocksNow) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(7));
    MatchState const m = withRules(duelRules(), map, world);
    EXPECT_EQ(m.rules, duelRules());
    EXPECT_EQ(m.phase_start_tick, world.tick);
    EXPECT_EQ(m.round_start_tick, world.tick);
}

TEST(ApplyMatchActionTest, SetModeRulesClearsProgressButKeepsTeamsLadderAndParity) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(9));
    MatchState prev;
    prev.round_index = 4;
    prev.team_scores[1] = 3;
    prev.team_scores[2] = 1;
    prev.eliminated = {5};
    prev.overtime = OvertimeKind::k_sudden_death;
    prev.sudden_death_spent = true;
    prev.overtime_start_tick = atSeconds(2);
    prev.match_over = true;
    prev.match_winner = 5;
    prev.pending_events = {MatchEventData{.kind = MatchEventKind::k_team_joined}};
    prev.teams = {{5, 1}, {6, k_spectator_team}};
    prev.queue = {6, 5};
    prev.auto_join_parity = 3;

    MatchStep const out = act(prev, SetModeRules{teamKillsRules()}, map, world);
    MatchState const& m = out.next;
    EXPECT_EQ(m.round_index, 0u);
    EXPECT_EQ(m.team_scores, (std::array<std::int64_t, k_max_teams + 1>{}));
    EXPECT_TRUE(m.eliminated.empty());
    EXPECT_EQ(m.overtime, OvertimeKind::k_none);
    EXPECT_FALSE(m.sudden_death_spent);
    EXPECT_EQ(m.overtime_start_tick, MatchState{}.overtime_start_tick);
    EXPECT_FALSE(m.match_over);
    EXPECT_EQ(m.match_winner, 0u);
    EXPECT_TRUE(m.pending_events.empty());
    EXPECT_EQ(m.teams, prev.teams);
    EXPECT_EQ(m.queue, prev.queue);
    EXPECT_EQ(m.auto_join_parity, prev.auto_join_parity);
    EXPECT_TRUE(out.events.empty());
    EXPECT_TRUE(out.accepted);
}

TEST(ApplyMatchActionTest, SetModeRulesEmitsExactlyOneSessionRulesEdit) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(1));
    ModeRules rules = teamKillsRules();
    rules.friendly_fire = true;
    rules.flag_return_s = 7;
    MatchStep const out = act(MatchState{}, SetModeRules{rules}, map, world);
    std::vector<WorldEdit> const expected = {
        SetMatchSessionRules{.friendly_fire = true, .flag_return_ns = (7 * k_second_ns) * ns}};
    EXPECT_TRUE(sameEdits(out.edits, expected));
}

TEST(ApplyMatchActionTest, SetModeRulesSliceWarsOnAValidLayoutOpensOnlyTheInitialFront) {
    GameMap const map = sliceWarsMap();
    ASSERT_FALSE(sliceWarsLayoutError(map).has_value());
    MatchState const m = withRules(sliceWarsRules(), map, worldAt(atSeconds(0)));
    std::uint8_t const front = sliceWarsInitialFront(map.zones.size());
    EXPECT_TRUE(m.slice_wars_active);
    EXPECT_EQ(m.zone_owners, sliceWarsZoneOwners(map.zones.size(), front));
    EXPECT_EQ(sliceWarsFront(m), std::optional<std::uint8_t>{front});
}

TEST(ApplyMatchActionTest, SetModeRulesSliceWarsOnTheBakedSliceValleyMapIsActive) {
    GameMap const map = loadMap("maps/slice_valley.fpsmap");
    MatchState const m = withRules(sliceWarsRules(), map, worldAt(atSeconds(0)));
    EXPECT_TRUE(m.slice_wars_active);
    EXPECT_EQ(m.zone_owners,
              sliceWarsZoneOwners(map.zones.size(), sliceWarsInitialFront(map.zones.size())));
}

TEST(ApplyMatchActionTest, SetModeRulesSliceWarsOnAnInvalidLayoutKeepsTheAuthoredOwners) {
    GameMap map = flatFloor();
    MapZone zone;
    zone.kind = MapZoneKind::k_capture;
    zone.owner_team = 1;
    map.zones.push_back(zone);  // one zone: not a slice-wars layout
    ASSERT_TRUE(sliceWarsLayoutError(map).has_value());
    MatchState const m = withRules(sliceWarsRules(), map, worldAt(atSeconds(0)));
    EXPECT_FALSE(m.slice_wars_active);
    EXPECT_EQ(m.zone_owners, std::vector<std::uint8_t>{1});
    EXPECT_FALSE(sliceWarsFront(m).has_value());
}

// ============================================================================
// applyMatchAction: teams
// ============================================================================

TEST(ApplyMatchActionTest, AssignTeamRefusesATeamAboveTheTeamCount) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 0)});
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const out = act(prev, AssignTeam{1, 3}, map, world);
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, prev);
    EXPECT_TRUE(out.edits.empty());
}

TEST(ApplyMatchActionTest, AssignTeamRefusesTeamZeroInATeamMode) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 0)});
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const out = act(prev, AssignTeam{1, 0}, map, world);
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, prev);
    EXPECT_TRUE(out.edits.empty());
}

TEST(ApplyMatchActionTest, AssignTeamAcceptsTeamZeroInATeamlessMode) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 0)});
    MatchState const prev = withRules(roamRules(), map, world);
    EXPECT_TRUE(act(prev, AssignTeam{1, 0}, map, world).accepted);
}

TEST(ApplyMatchActionTest, AFirstAssignmentSetsTheBodyTeamAndQueuesOneTeamJoined) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 0)});
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const out = act(prev, AssignTeam{1, 2}, map, world);
    EXPECT_TRUE(out.accepted);
    EXPECT_EQ(teamOf(out.next, 1), 2);
    EXPECT_TRUE(hasEdit(out.edits, SetBodyTeam{1, 2}));
    EXPECT_EQ(countEdits<RemoveBody>(out.edits), 0u);
    EXPECT_TRUE(out.events.empty());
    ASSERT_EQ(out.next.pending_events.size(), prev.pending_events.size() + 1);
    MatchEventData const& joined = out.next.pending_events.back();
    EXPECT_EQ(joined.kind, MatchEventKind::k_team_joined);
    EXPECT_EQ(joined.subject_agent, 1u);
    EXPECT_EQ(joined.winner_team, 2);
    EXPECT_EQ(joined.round_index, prev.round_index);
}

TEST(ApplyMatchActionTest, ChangingTeamRemovesTheBodyInsteadOfRetagging) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1)});
    MatchState const prev =
        act(withRules(teamKillsRules(), map, world), AssignTeam{1, 1}, map, world).next;
    MatchStep const out = act(prev, AssignTeam{1, 2}, map, world);
    EXPECT_EQ(teamOf(out.next, 1), 2);
    EXPECT_TRUE(hasEdit(out.edits, RemoveBody{1}));
    EXPECT_EQ(countEdits<SetBodyTeam>(out.edits), 0u);
    EXPECT_TRUE(out.events.empty());
    ASSERT_EQ(out.next.pending_events.size(), prev.pending_events.size() + 1);
    EXPECT_EQ(out.next.pending_events.back().kind, MatchEventKind::k_team_joined);
}

TEST(ApplyMatchActionTest, ReassigningTheSameTeamEmitsNoEditButStillAnnounces) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1)});
    MatchState const prev =
        act(withRules(teamKillsRules(), map, world), AssignTeam{1, 1}, map, world).next;
    MatchStep const out = act(prev, AssignTeam{1, 1}, map, world);
    EXPECT_TRUE(out.accepted);
    EXPECT_TRUE(out.edits.empty());
    EXPECT_TRUE(out.events.empty());
    EXPECT_EQ(out.next.pending_events.size(), prev.pending_events.size() + 1);
}

TEST(ApplyMatchActionTest, AssignSpectatorRemovesTheBodyAndAnnouncesTheSentinel) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1)});
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const out = act(prev, AssignSpectator{1}, map, world);
    EXPECT_EQ(teamOf(out.next, 1), k_spectator_team);
    EXPECT_TRUE(hasEdit(out.edits, RemoveBody{1}));
    EXPECT_TRUE(out.events.empty());
    ASSERT_FALSE(out.next.pending_events.empty());
    EXPECT_EQ(out.next.pending_events.back().kind, MatchEventKind::k_team_joined);
    EXPECT_EQ(out.next.pending_events.back().winner_team, k_spectator_team);
    EXPECT_EQ(out.next.pending_events.back().subject_agent, 1u);
}

// ============================================================================
// applyMatchAction: auto team
// ============================================================================

TEST(ApplyMatchActionTest, ChooseAutoTeamInATeamlessModeIsZeroAndKeepsParity) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState const prev = withRules(roamRules(), map, world);
    MatchStep const out = act(prev, ChooseAutoTeam{}, map, world);
    EXPECT_EQ(out.team_id, 0);
    EXPECT_EQ(out.next.auto_join_parity, prev.auto_join_parity);
}

TEST(ApplyMatchActionTest, ChooseAutoTeamPicksTheSmallerTeamOverAHigherScore) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1)});
    MatchState prev = withRules(teamKillsRules(), map, world);
    prev.team_scores[2] = 10;  // team 2 leads but has fewer players
    MatchStep const out = act(prev, ChooseAutoTeam{}, map, world);
    EXPECT_EQ(out.team_id, 2);
    EXPECT_EQ(out.next.auto_join_parity, prev.auto_join_parity);
}

TEST(ApplyMatchActionTest, ChooseAutoTeamBreaksAPopulationTieByTheLowerScore) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState prev = withRules(teamKillsRules(), map, world);
    prev.team_scores[1] = 2;
    EXPECT_EQ(act(prev, ChooseAutoTeam{}, map, world).team_id, 2);
    prev.team_scores[1] = 0;
    prev.team_scores[2] = 2;
    MatchStep const out = act(prev, ChooseAutoTeam{}, map, world);
    EXPECT_EQ(out.team_id, 1);
    EXPECT_EQ(out.next.auto_join_parity, prev.auto_join_parity);
}

TEST(ApplyMatchActionTest, ChooseAutoTeamAlternatesOnAFullTie) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const first = act(prev, ChooseAutoTeam{}, map, world);
    MatchStep const second = act(first.next, ChooseAutoTeam{}, map, world);
    EXPECT_EQ(first.next.auto_join_parity, prev.auto_join_parity + 1);
    EXPECT_EQ(second.next.auto_join_parity, prev.auto_join_parity + 2);
    EXPECT_NE(first.team_id, second.team_id);
    EXPECT_GE(first.team_id, 1);
    EXPECT_LE(first.team_id, 2);
    EXPECT_GE(second.team_id, 1);
    EXPECT_LE(second.team_id, 2);
}

TEST(ApplyMatchActionTest, ChooseAutoTeamCountsReservationsAsPopulation) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState const prev = withRules(teamKillsRules(), map, world);
    EXPECT_EQ(act(prev, ChooseAutoTeam{{1}}, map, world).team_id, 2);
    EXPECT_EQ(act(prev, ChooseAutoTeam{{2, 2}}, map, world).team_id, 1);
}

TEST(ApplyMatchActionTest, AssignAutoTeamAssignsWhatChooseAutoTeamAnswers) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 0)});
    MatchState const prev =
        act(withRules(teamKillsRules(), map, world), AssignTeam{1, 1}, map, world).next;
    std::uint8_t const chosen = act(prev, ChooseAutoTeam{}, map, world).team_id;
    MatchStep const out = act(prev, AssignAutoTeam{2}, map, world);
    EXPECT_EQ(out.team_id, chosen);
    EXPECT_EQ(teamOf(out.next, 2), chosen);
}

TEST(TeamPopulationTest, CountsBodiesOnTheTeamAndBodilessLadderEntrantsRecordedOnIt) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState m = withRules(teamKillsRules(), map, world);
    m = act(m, JoinQueue{3}, map, world).next;
    m = act(m, RecordTeam{3, 1}, map, world).next;
    m = act(m, RecordTeam{4, 1}, map, world).next;  // recorded, but neither body nor ladder
    EXPECT_EQ(teamPopulation(m, world, 1), 2u);
    EXPECT_EQ(teamPopulation(m, world, 2), 1u);
    EXPECT_EQ(act(m, ChooseAutoTeam{}, map, world).team_id, 2);
}

// ============================================================================
// applyMatchAction: ladder and records
// ============================================================================

TEST(ApplyMatchActionTest, JoinQueueAppendsAtTheBackAndIsIdempotent) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState m = withRules(teamKillsRules(), map, world);
    m = act(m, JoinQueue{5}, map, world).next;
    m = act(m, JoinQueue{6}, map, world).next;
    EXPECT_EQ(m.queue, (std::vector<std::uint64_t>{5, 6}));
    MatchStep const again = act(m, JoinQueue{5}, map, world);
    EXPECT_EQ(again.next, m);
    EXPECT_TRUE(again.edits.empty());
}

TEST(ApplyMatchActionTest, JoinQueueInARoundBasedModeSpectates) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(5, 0)});
    MatchState const prev = withRules(duelRules(), map, world);
    MatchStep const out = act(prev, JoinQueue{5}, map, world);
    EXPECT_EQ(teamOf(out.next, 5), k_spectator_team);
    EXPECT_TRUE(hasEdit(out.edits, RemoveBody{5}));
}

TEST(ApplyMatchActionTest, JoinQueueInAContinuousModeKeepsTheTeam) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(5, 2)});
    MatchState const prev =
        act(withRules(teamKillsRules(), map, world), AssignTeam{5, 2}, map, world).next;
    MatchStep const out = act(prev, JoinQueue{5}, map, world);
    EXPECT_EQ(teamOf(out.next, 5), 2);
    EXPECT_EQ(countEdits<RemoveBody>(out.edits), 0u);
}

TEST(ApplyMatchActionTest, LeaveQueueDropsLadderAndEliminationButKeepsTheTeamRecord) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState m = withRules(teamKillsRules(), map, world);
    m = act(m, JoinQueue{5}, map, world).next;
    m = act(m, RecordTeam{5, 1}, map, world).next;
    m.eliminated = {5};
    MatchStep const out = act(m, LeaveQueue{5}, map, world);
    EXPECT_TRUE(out.next.queue.empty());
    EXPECT_FALSE(isEliminated(out.next, 5));
    EXPECT_EQ(teamOf(out.next, 5), 1);
}

TEST(ApplyMatchActionTest, RecordTeamRecordsSilentlyAndTeamZeroErases) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(5, 1)});
    MatchState const prev = withRules(teamKillsRules(), map, world);
    MatchStep const recorded = act(prev, RecordTeam{5, 1}, map, world);
    EXPECT_EQ(teamOf(recorded.next, 5), 1);
    EXPECT_TRUE(recorded.edits.empty());
    EXPECT_TRUE(recorded.events.empty());
    EXPECT_EQ(recorded.next.pending_events, prev.pending_events);

    MatchStep const erased = act(recorded.next, RecordTeam{5, 0}, map, world);
    EXPECT_FALSE(erased.next.teams.contains(5));
    EXPECT_EQ(teamOf(erased.next, 5), 0);
}

TEST(ApplyMatchActionTest, ForgetAgentErasesTheRecordSilently) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState const prev =
        act(withRules(teamKillsRules(), map, world), RecordTeam{5, 2}, map, world).next;
    MatchStep const out = act(prev, ForgetAgent{5}, map, world);
    EXPECT_FALSE(out.next.teams.contains(5));
    EXPECT_TRUE(out.edits.empty());
    EXPECT_TRUE(out.events.empty());
    EXPECT_EQ(out.next.pending_events, prev.pending_events);
}

// ============================================================================
// stepMatch: announcements
// ============================================================================

// A team mode held in warmup (warmup far away) with agents 1 and 2 recorded on teams 1 and 2.
struct AnnounceFixture {
    GameMap map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState match;
    AnnounceFixture() {
        ModeRules rules = teamKillsRules();
        rules.warmup_s = 1000;
        match = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    }
};

TEST(StepMatchTest, PendingEventsComeFirstAndAreCleared) {
    AnnounceFixture f;
    f.match = act(f.match, AssignTeam{1, 2}, f.map, f.world).next;
    ASSERT_FALSE(f.match.pending_events.empty());
    std::vector<MatchEventData> const pending = f.match.pending_events;
    MatchStep const out =
        step(f.match, deaths({DeathEvent{.killer = 2, .victim = 1}}), f.map, f.world);
    ASSERT_GT(out.events.size(), pending.size());
    EXPECT_TRUE(std::equal(pending.begin(), pending.end(), out.events.begin()));
    EXPECT_EQ(out.events[pending.size()].kind, MatchEventKind::k_kill);
    EXPECT_TRUE(out.next.pending_events.empty());
}

TEST(StepMatchTest, AKillNamesVictimKillerAndTheKillersTeam) {
    AnnounceFixture f;
    MatchStep const out =
        step(f.match, deaths({DeathEvent{.killer = 1, .victim = 2}}), f.map, f.world);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    ASSERT_TRUE(kill.has_value());
    EXPECT_EQ(kill->subject_agent, 2u);
    EXPECT_EQ(kill->other_agent, 1u);
    EXPECT_EQ(kill->winner_team, 1);
    EXPECT_EQ(kill->round_index, f.match.round_index);
}

TEST(StepMatchTest, KillDetailFollowsTheCauseClass) {
    AnnounceFixture f;
    auto detail_of = [&](DeathEvent const& death) {
        MatchStep const out = step(f.match, deaths({death}), f.map, f.world);
        std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
        return kill.has_value() ? kill->detail : std::uint8_t{0};
    };
    auto const pistol = weapon::WeaponType::k_pistol;
    auto const thumper = weapon::WeaponType::k_thumper;
    EXPECT_EQ(
        detail_of(
            {.killer = 2, .victim = 2, .cause = DamageSource::k_projectile, .weapon = pistol}),
        k_kill_detail_environment)
        << "a self-kill reads environment whatever the cause";
    EXPECT_EQ(detail_of({.killer = 1, .victim = 2, .cause = DamageSource::k_melee}),
              k_kill_detail_melee);
    EXPECT_EQ(detail_of({.killer = 1, .victim = 2, .cause = DamageSource::k_environment}),
              k_kill_detail_environment);
    EXPECT_EQ(detail_of({.killer = 1, .victim = 2, .cause = DamageSource::k_collision}),
              k_kill_detail_collision);
    EXPECT_EQ(
        detail_of(
            {.killer = 1, .victim = 2, .cause = DamageSource::k_projectile, .weapon = pistol}),
        static_cast<std::uint8_t>(pistol));
    EXPECT_EQ(
        detail_of(
            {.killer = 1, .victim = 2, .cause = DamageSource::k_explosion, .weapon = thumper}),
        static_cast<std::uint8_t>(thumper));
}

TEST(StepMatchTest, KillValueMarksAMidair) {
    AnnounceFixture f;
    MatchStep const midair = step(
        f.match, deaths({DeathEvent{.killer = 1, .victim = 2, .midair = true}}), f.map, f.world);
    MatchStep const grounded = step(
        f.match, deaths({DeathEvent{.killer = 1, .victim = 2, .midair = false}}), f.map, f.world);
    EXPECT_EQ(firstOf(midair.events, MatchEventKind::k_kill)->value, k_kill_value_midair);
    EXPECT_EQ(firstOf(grounded.events, MatchEventKind::k_kill)->value, 0);
}

TEST(StepMatchTest, KillsAreAnnouncedInEventOrder) {
    AnnounceFixture f;
    MatchStep const out =
        step(f.match,
             deaths({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 2, .victim = 1}}),
             f.map, f.world);
    std::vector<std::uint64_t> victims;
    for (MatchEventData const& e : out.events) {
        if (e.kind == MatchEventKind::k_kill) victims.push_back(e.subject_agent);
    }
    EXPECT_EQ(victims, (std::vector<std::uint64_t>{2, 1}));
}

TEST(StepMatchTest, FlagEventsMapToTheirAnnouncements) {
    AnnounceFixture f;
    MatchStep const out = step(
        f.match,
        flagEvents(
            {FlagEvent{.kind = FlagEventKind::k_returned, .agent = 1, .flag_team = 1},
             FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 1, .agent_team = 2},
             FlagEvent{.kind = FlagEventKind::k_dropped, .agent = 2, .flag_team = 1},
             FlagEvent{.kind = FlagEventKind::k_thrown, .agent = 1, .flag_team = 2}}),
        f.map, f.world);
    ASSERT_EQ(out.events.size(), 4u);
    EXPECT_EQ(kinds(out.events),
              (std::vector<MatchEventKind>{
                  MatchEventKind::k_flag_returned, MatchEventKind::k_flag_captured,
                  MatchEventKind::k_flag_dropped, MatchEventKind::k_flag_dropped}));
    EXPECT_EQ(out.events[0].subject_agent, 1u);
    EXPECT_EQ(out.events[0].winner_team, 1);
    EXPECT_EQ(out.events[1].subject_agent, 2u);
    EXPECT_EQ(out.events[1].winner_team, 1);
    EXPECT_EQ(out.events[2].detail, 0) << "dropped";
    EXPECT_EQ(out.events[3].detail, 1) << "thrown";
    EXPECT_EQ(out.events[3].winner_team, 2);
}

TEST(StepMatchTest, ADropOrThrowWithNoAgentAnnouncesNothing) {
    AnnounceFixture f;
    MatchStep const out =
        step(f.match,
             flagEvents({FlagEvent{.kind = FlagEventKind::k_dropped, .agent = 0, .flag_team = 1},
                         FlagEvent{.kind = FlagEventKind::k_thrown, .agent = 0, .flag_team = 2}}),
             f.map, f.world);
    EXPECT_TRUE(out.events.empty());
}

TEST(StepMatchTest, FlagTakenCarriesTheGrabbersSpeed) {
    AnnounceFixture f;
    f.world.agents[0].live.body.velocity =
        Vec3<ExactSpeed>{3000 * mm / s, 4000 * mm / s, 0 * mm / s};
    MatchStep const out =
        step(f.match,
             flagEvents({FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 1, .flag_team = 2}}),
             f.map, f.world);
    std::optional<MatchEventData> const taken = firstOf(out.events, MatchEventKind::k_flag_taken);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->subject_agent, 1u);
    EXPECT_EQ(taken->winner_team, 2);
    EXPECT_EQ(taken->value, 5000);
}

TEST(StepMatchTest, FlagTakenByABodilessAgentHasSpeedZero) {
    AnnounceFixture f;
    MatchStep const out =
        step(f.match,
             flagEvents({FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 9, .flag_team = 2}}),
             f.map, f.world);
    std::optional<MatchEventData> const taken = firstOf(out.events, MatchEventKind::k_flag_taken);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->value, 0);
}

// ============================================================================
// stepMatch: roam and scoring
// ============================================================================

TEST(StepMatchTest, RoamStaysLiveFollowsNowAndScoresNothing) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 0), body(2, 0)});
    MatchState const prev = withRules(roamRules(), map, world);
    world.tick = atSeconds(5);
    MatchStep const out = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(out.next.phase_start_tick, world.tick);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
    EXPECT_TRUE(firstOf(out.events, MatchEventKind::k_kill).has_value());
}

// Continuous rules gone live at t = 0 (warmup 0) with agents 1, 2 on teams 1, 2.
MatchState liveContinuous(ModeRules const& rules, GameMap const& map, WorldState const& world) {
    MatchState m = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    m = step(m, {}, map, world).next;
    EXPECT_EQ(m.phase, MatchPhase::k_live);
    return m;
}

TEST(StepMatchTest, KillScoringBanksNonSelfKillsIntoTheKillersTeam) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(teamKillsRules(), map, world);
    MatchStep const out = step(
        prev, deaths({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 2, .victim = 2}}),
        map, world);
    EXPECT_EQ(out.next.team_scores[1], prev.team_scores[1] + 1);
    EXPECT_EQ(out.next.team_scores[2], prev.team_scores[2]);
}

TEST(StepMatchTest, KillScoringIgnoresCaptures) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(teamKillsRules(), map, world);
    MatchStep const out =
        step(prev,
             flagEvents({FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 1, .flag_team = 2, .agent_team = 1}}),
             map, world);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
}

TEST(StepMatchTest, CaptureScoringBanksCapturesIntoTheCapturersTeamAndIgnoresKills) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(captureRules(), map, world);
    WorldStepEvents events;
    events.deaths = {DeathEvent{.killer = 1, .victim = 2}};
    events.flags = {
        FlagEvent{.kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 1, .agent_team = 2}};
    MatchStep const out = step(prev, events, map, world);
    EXPECT_EQ(out.next.team_scores[1], prev.team_scores[1]);
    EXPECT_EQ(out.next.team_scores[2], prev.team_scores[2] + 1);
}

TEST(StepMatchTest, RoundScoringBanksNeitherKillsNorCaptures) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    ModeRules rules = teamKillsRules();
    rules.scoring = ScoringKind::k_rounds;
    MatchState const prev = liveContinuous(rules, map, world);
    WorldStepEvents events;
    events.deaths = {DeathEvent{.killer = 1, .victim = 2}};
    events.flags = {
        FlagEvent{.kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 1, .agent_team = 2}};
    MatchStep const out = step(prev, events, map, world);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
}

// ============================================================================
// stepMatch: warmup
// ============================================================================

TEST(StepMatchTest, RoundBasedWarmupGoesLiveExactlyWhenTheWarmupElapses) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const start =
        roundBasedWithLadder(duelRules(), {1, 2}, map, worldAt(atSeconds(0), bodies));
    TickPoint const end = atSeconds(duelRules().warmup_s);

    MatchStep const early = step(start, {}, map, worldAt(oneTickBefore(end), bodies));
    EXPECT_EQ(early.next.phase, MatchPhase::k_warmup);

    MatchStep const out = step(early.next, {}, map, worldAt(end, bodies));
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(out.next.phase_start_tick, end);
    EXPECT_EQ(out.next.round_start_tick, end);
    EXPECT_TRUE(hasEdit(out.edits, RefillPouches{}));
    std::optional<MatchEventData> const start_event =
        firstOf(out.events, MatchEventKind::k_round_start);
    ASSERT_TRUE(start_event.has_value());
    EXPECT_EQ(start_event->subject_agent, 1u);
    EXPECT_EQ(start_event->other_agent, 2u);
}

TEST(StepMatchTest, ContinuousWarmupGoesLiveWithANonEmptyRoster) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.warmup_s = 1;
    std::vector<PlayerState> const bodies = {body(1, 1)};
    MatchState const start = withRules(rules, map, worldAt(atSeconds(0), bodies));
    MatchStep const out = step(start, {}, map, worldAt(atSeconds(1), bodies));
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(out.next.round_start_tick, atSeconds(1));
    EXPECT_TRUE(hasEdit(out.edits, RefillPouches{}));
}

TEST(StepMatchTest, WarmupWaitsForAnyAgent) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.warmup_s = 1;
    MatchState const start = withRules(rules, map, worldAt(atSeconds(0)));
    MatchStep const out = step(start, {}, map, worldAt(atSeconds(2)));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
}

TEST(StepMatchTest, RoundBasedWarmupWaitsForAFullSetOfDuelists) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 0)};
    MatchState const start =
        roundBasedWithLadder(duelRules(), {1}, map, worldAt(atSeconds(0), bodies));
    MatchStep const out = step(start, {}, map, worldAt(atSeconds(2), bodies));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
}

TEST(StepMatchTest, RoundBasedWarmupWaitsForEveryDuelistsBody) {
    GameMap const map = flatFloor();
    MatchState const start = roundBasedWithLadder(duelRules(), {1, 2}, map, worldAt(atSeconds(0)));
    MatchStep const out = step(start, {}, map, worldAt(atSeconds(2), {body(1, 1)}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
}

TEST(StepMatchTest, WarmupPromotesTheLadderFrontIntoTheDuelistTeams) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState m = withRules(duelRules(), map, world);
    for (std::uint64_t id : {1, 2, 3}) m = act(m, JoinQueue{id}, map, world).next;
    MatchStep const out = step(m, {}, map, world);
    EXPECT_EQ(teamOf(out.next, 1), 1);
    EXPECT_EQ(teamOf(out.next, 2), 2);
    EXPECT_EQ(teamOf(out.next, 3), k_spectator_team);
    std::vector<std::uint64_t> up_next;
    for (MatchEventData const& e : out.events) {
        if (e.kind == MatchEventKind::k_up_next) up_next.push_back(e.subject_agent);
    }
    EXPECT_EQ(up_next, (std::vector<std::uint64_t>{1, 2}));
    std::size_t joined = 0;
    for (MatchEventData const& e : out.next.pending_events) {
        if (e.kind == MatchEventKind::k_team_joined) ++joined;
    }
    EXPECT_EQ(joined, 2u);
}

TEST(StepMatchTest, ADuelistWhosePromotionRemovesItsBodyBlocksTheRoundStartInThatCall) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 2), body(2, 1)};
    WorldState const world0 = worldAt(atSeconds(0), bodies);
    MatchState m = withRules(duelRules(), map, world0);
    m = act(m, JoinQueue{1}, map, world0).next;
    m = act(m, JoinQueue{2}, map, world0).next;
    m = recordTeams(m, {{1, 2}, {2, 1}}, map, world0);  // swapped: promotion changes both
    MatchStep const out = step(m, {}, map, worldAt(atSeconds(2), bodies));
    EXPECT_TRUE(hasEdit(out.edits, RemoveBody{1}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_round_start).has_value());
}

// ============================================================================
// stepMatch: continuous live
// ============================================================================

TEST(StepMatchTest, ContinuousScoreLimitEndsTheMatch) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(rules, map, world);
    world.tick = atSeconds(3);
    MatchStep const out = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.round_index, prev.round_index + 1);
    EXPECT_EQ(out.next.phase_start_tick, world.tick);
}

ModeRules timedCaptureRules(std::int32_t overtime_min) {
    ModeRules rules = captureRules();
    rules.score_limit = 5;
    rules.time_limit_s = 1;
    rules.overtime_min = overtime_min;
    return rules;
}

TEST(StepMatchTest, ATiedTimeLimitWithoutOvertimeEndsTheMatch) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(timedCaptureRules(0), map, world);
    world.tick = atSeconds(1);
    MatchStep const out = step(prev, {}, map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.overtime, OvertimeKind::k_none);
}

TEST(StepMatchTest, TheClockDoesNotEndTheMatchEarly) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(timedCaptureRules(0), map, world);
    world.tick = oneTickBefore(atSeconds(1));
    EXPECT_EQ(step(prev, {}, map, world).next.phase, MatchPhase::k_live);
}

TEST(StepMatchTest, ATiedTimeLimitWithOvertimeEntersSuddenDeathUntilTheFirstUntiedScore) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(timedCaptureRules(1), map, world);
    world.tick = atSeconds(1);
    MatchStep const sudden = step(prev, {}, map, world);
    EXPECT_EQ(sudden.next.phase, MatchPhase::k_live);
    EXPECT_EQ(sudden.next.overtime, OvertimeKind::k_sudden_death);
    EXPECT_EQ(sudden.next.overtime_start_tick, world.tick);
    std::optional<MatchEventData> const overtime =
        firstOf(sudden.events, MatchEventKind::k_overtime);
    ASSERT_TRUE(overtime.has_value());
    EXPECT_EQ(overtime->detail, static_cast<std::uint8_t>(OvertimeKind::k_sudden_death));

    world.tick = oneTickAfter(world.tick);
    MatchStep const still = step(sudden.next, {}, map, world);
    EXPECT_EQ(still.next.phase, MatchPhase::k_live);

    world.tick = oneTickAfter(world.tick);
    MatchStep const decided =
        step(still.next,
             flagEvents({FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 1, .flag_team = 2, .agent_team = 1}}),
             map, world);
    EXPECT_EQ(decided.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(decided.next.overtime, OvertimeKind::k_none);
    EXPECT_EQ(decided.next.round_index, prev.round_index + 1);
}

TEST(StepMatchTest, AContinuousScoreLimitAnnouncesTheMatchEndForTheLeadingTeam) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(rules, map, world);
    world.tick = atSeconds(3);
    MatchStep const out = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    std::vector<MatchEventKind> const k = kinds(out.events);
    EXPECT_EQ(std::count(k.begin(), k.end(), MatchEventKind::k_match_end), 1);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 1);
    EXPECT_EQ(end->round_index, out.next.round_index);
}

TEST(StepMatchTest, ATiedTimeLimitWithoutOvertimeAnnouncesADraw) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(timedCaptureRules(0), map, world);
    world.tick = atSeconds(1);
    MatchStep const out = step(prev, {}, map, world);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 0);
    EXPECT_EQ(end->round_index, out.next.round_index);
}

TEST(StepMatchTest, ADecidedSuddenDeathAnnouncesTheMatchEndForTheScorer) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(timedCaptureRules(1), map, world);
    world.tick = atSeconds(1);
    MatchStep const sudden = step(prev, {}, map, world);
    ASSERT_EQ(sudden.next.overtime, OvertimeKind::k_sudden_death);
    EXPECT_FALSE(firstOf(sudden.events, MatchEventKind::k_match_end).has_value());
    world.tick = oneTickAfter(world.tick);
    MatchStep const decided =
        step(sudden.next,
             flagEvents({FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 1, .agent_team = 2}}),
             map, world);
    std::optional<MatchEventData> const end = firstOf(decided.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 2);
    EXPECT_EQ(end->subject_agent, 0u);
}

TEST(StepMatchTest, ADecidingCarriedFlagHoldsTheMatchUntilItIsDropped) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState m = liveContinuous(timedCaptureRules(1), map, world);
    world.tick = atNs(k_second_ns / 2);
    m = step(m,
             flagEvents({FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 1, .flag_team = 2, .agent_team = 1}}),
             map, world)
            .next;
    ASSERT_EQ(m.team_scores[1], 1);

    FlagState carried;
    carried.spawn.team_id = 1;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 2;  // team 2, one behind: its capture would tie
    world.flags = {carried};
    world.tick = atSeconds(1);
    MatchStep const held = step(m, {}, map, world);
    EXPECT_EQ(held.next.phase, MatchPhase::k_live);
    EXPECT_EQ(held.next.overtime, OvertimeKind::k_flag_held);
    std::optional<MatchEventData> const overtime = firstOf(held.events, MatchEventKind::k_overtime);
    ASSERT_TRUE(overtime.has_value());
    EXPECT_EQ(overtime->detail, static_cast<std::uint8_t>(OvertimeKind::k_flag_held));
    EXPECT_EQ(phaseEndsNs(held.next, world.tick), 0);

    world.tick = oneTickAfter(world.tick);
    EXPECT_EQ(step(held.next, {}, map, world).next.overtime, OvertimeKind::k_flag_held);

    world.flags[0].live.phase = FlagPhase::k_dropped;
    world.tick = oneTickAfter(world.tick);
    MatchStep const dropped = step(held.next, {}, map, world);
    EXPECT_EQ(dropped.next.phase, MatchPhase::k_intermission);
}

// ============================================================================
// stepMatch: round-based live
// ============================================================================

// A round-based match gone live at t = 1 s with the ladder's front `team_count` duelists on
// teams 1..n, every entrant with a body.
struct LiveRound {
    GameMap map;
    std::vector<PlayerState> bodies;
    MatchState match;
    TickPoint now;

    LiveRound(ModeRules const& rules, std::vector<std::uint64_t> const& ladder,
              GameMap m = flatFloor(), std::vector<PlayerState> b = {})
        : map(std::move(m)), bodies(std::move(b)) {
        if (bodies.empty()) {
            for (std::size_t i = 0; i < ladder.size(); ++i) {
                bodies.push_back(body(ladder[i], i < rules.team_count
                                                     ? static_cast<std::uint8_t>(i + 1)
                                                     : std::uint8_t{0}));
            }
        }
        match = roundBasedWithLadder(rules, ladder, map, worldAt(atSeconds(0), bodies));
        now = atSeconds(rules.warmup_s);
        match = step(match, {}, map, world()).next;
        EXPECT_EQ(match.phase, MatchPhase::k_live);
    }
    WorldState world() const { return worldAt(now, bodies); }
    MatchStep advance(WorldStepEvents const& events = {}) {
        now = oneTickAfter(now);
        return step(match, events, map, world());
    }
};

TEST(StepMatchTest, TheFirstEliminationOfAOneVersusOneEndsTheRoundForTheSurvivor) {
    LiveRound r(duelRules(), {1, 2});
    MatchState const prev = r.match;
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    std::optional<MatchEventData> const elim = firstOf(out.events, MatchEventKind::k_elimination);
    ASSERT_TRUE(elim.has_value());
    EXPECT_EQ(elim->subject_agent, 2u);
    EXPECT_EQ(elim->other_agent, 1u);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 1u);
    EXPECT_EQ(end->winner_team, teamOf(prev, 1));
    EXPECT_EQ(out.next.team_scores[teamOf(prev, 1)], prev.team_scores[teamOf(prev, 1)] + 1);
    EXPECT_EQ(out.next.round_index, prev.round_index + 1);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_FALSE(out.next.match_over);
    EXPECT_TRUE(out.next.eliminated.empty());
    EXPECT_TRUE(hasEdit(out.edits, RefillPouches{}));
}

TEST(StepMatchTest, OnlyQueuedVictimsInALiveRoundAreEliminated) {
    ModeRules rules = duelRules();
    rules.team_count = 3;  // three duelists, so one elimination leaves the round running
    std::vector<PlayerState> bodies = {body(1, 1), body(2, 2), body(3, 3), body(9, 0)};
    LiveRound r(rules, {1, 2, 3}, flatFloor(), bodies);
    MatchStep const out = r.advance(
        deaths({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 1, .victim = 9}}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_TRUE(isEliminated(out.next, 3));
    EXPECT_FALSE(isEliminated(out.next, 9));
    std::vector<std::uint64_t> eliminated;
    for (MatchEventData const& e : out.events) {
        if (e.kind == MatchEventKind::k_elimination) eliminated.push_back(e.subject_agent);
    }
    EXPECT_EQ(eliminated, (std::vector<std::uint64_t>{3}));
}

TEST(StepMatchTest, NobodyIsEliminatedOutsideALiveRound) {
    GameMap const map = flatFloor();
    ModeRules rules = duelRules();
    rules.warmup_s = 100;
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const warm = roundBasedWithLadder(rules, {1, 2}, map, worldAt(atSeconds(0), bodies));
    MatchStep const out = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map,
                               worldAt(atSeconds(1), bodies));
    EXPECT_FALSE(isEliminated(out.next, 2));
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_elimination).has_value());
}

TEST(StepMatchTest, ARoundTimeLimitWithBothAliveIsADraw) {
    ModeRules rules = duelRules();
    rules.time_limit_s = 1;
    LiveRound r(rules, {1, 2});
    MatchState const prev = r.match;
    r.now = atNs(toNanos(prev.round_start_tick) + k_second_ns - k_physics_tick_ns);
    MatchStep const out = r.advance();
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 0);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
}

TEST(StepMatchTest, ReachingTheScoreLimitEndsTheMatchWithTheWinner) {
    ModeRules rules = duelRules();
    rules.score_limit = 1;
    LiveRound r(rules, {1, 2});
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    std::vector<MatchEventKind> const k = kinds(out.events);
    auto const round_end = std::find(k.begin(), k.end(), MatchEventKind::k_round_end);
    auto const match_end = std::find(k.begin(), k.end(), MatchEventKind::k_match_end);
    ASSERT_NE(round_end, k.end());
    ASSERT_NE(match_end, k.end());
    EXPECT_LT(round_end, match_end);
    EXPECT_EQ(firstOf(out.events, MatchEventKind::k_match_end)->subject_agent, 1u);
    EXPECT_EQ(std::count(k.begin(), k.end(), MatchEventKind::k_match_end), 1)
        << "a round-based match end is announced once";
    EXPECT_TRUE(out.next.match_over);
    EXPECT_EQ(out.next.match_winner, 1u);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
}

// ============================================================================
// stepMatch: intermission
// ============================================================================

TEST(StepMatchTest, IntermissionStartsTheNextRoundOnceEveryDuelistHasABody) {
    LiveRound r(duelRules(), {1, 2});
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    TickPoint const due = atNs(toNanos(r.now) + duelRules().intermission_s * k_second_ns);

    MatchStep const waiting = step(ended.next, {}, r.map, worldAt(due, {body(1, 1)}));
    EXPECT_EQ(waiting.next.phase, MatchPhase::k_intermission);

    TickPoint const later = oneTickAfter(due);
    MatchStep const next_round = step(waiting.next, {}, r.map, worldAt(later, r.bodies));
    EXPECT_EQ(next_round.next.phase, MatchPhase::k_live);
    EXPECT_EQ(next_round.next.round_start_tick, later);
    EXPECT_TRUE(firstOf(next_round.events, MatchEventKind::k_round_start).has_value());
}

TEST(StepMatchTest, AFinishedMatchReturnsToWarmupWithTheLadderRotated) {
    ModeRules rules = duelRules();
    rules.score_limit = 1;
    LiveRound r(rules, {1, 2, 3});
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_TRUE(ended.next.match_over);
    TickPoint const due = atNs(toNanos(r.now) + rules.intermission_s * k_second_ns);
    MatchStep const out = step(ended.next, {}, r.map, worldAt(due, r.bodies));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.queue, (std::vector<std::uint64_t>{1, 3, 2}));
    EXPECT_EQ(out.next.team_scores, (std::array<std::int64_t, k_max_teams + 1>{}));
    EXPECT_FALSE(out.next.match_over);
    EXPECT_EQ(out.next.match_winner, 0u);
    EXPECT_EQ(out.next.round_index, 0u);
    EXPECT_TRUE(hasEdit(out.edits, RefillPouches{}));
}

TEST(StepMatchTest, KillsBankDuringWarmup) {
    AnnounceFixture f;  // tdm held in warmup
    ASSERT_EQ(f.match.phase, MatchPhase::k_warmup);
    MatchStep const out =
        step(f.match, deaths({DeathEvent{.killer = 1, .victim = 2}}), f.map, f.world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.team_scores[1], f.match.team_scores[1] + 1);

    WorldState const due = worldAt(atSeconds(1000), {body(1, 1), body(2, 2)});
    MatchStep const live = step(out.next, {}, f.map, due);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_EQ(live.next.team_scores, startingScores(live.next.rules))
        << "warmup kills do not carry into the live score";
}

TEST(StepMatchTest, CapturesBankDuringWarmup) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    ModeRules rules = captureRules();
    rules.warmup_s = 1000;
    MatchState const warm = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    MatchStep const out =
        step(warm,
             flagEvents({FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 1, .agent_team = 2}}),
             map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.team_scores[2], warm.team_scores[2] + 1);

    WorldState const due = worldAt(atSeconds(1000), {body(1, 1), body(2, 2)});
    MatchStep const live = step(out.next, {}, map, due);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_EQ(live.next.team_scores, startingScores(live.next.rules))
        << "warmup captures do not carry into the live score";
    EXPECT_TRUE(hasEdit(live.edits, ResetFlags{}));
}

TEST(StepMatchTest, KillsBankDuringIntermission) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    rules.intermission_s = 1000;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(rules, map, world);
    world.tick = atSeconds(1);
    MatchState const ended =
        step(live, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    ASSERT_EQ(ended.phase, MatchPhase::k_intermission);
    world.tick = atSeconds(2);
    MatchStep const out = step(ended, deaths({DeathEvent{.killer = 2, .victim = 1}}), map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.team_scores[2], ended.team_scores[2] + 1);
}

TEST(StepMatchTest, AnIntermissionWithTooFewEntrantsAbandonsTheMatchIntoWarmup) {
    LiveRound r(duelRules(), {1, 2});
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(ended.next.match_over);
    ASSERT_GT(ended.next.team_scores[teamOf(ended.next, 1)], 0);
    WorldState const world = r.world();
    MatchState const left = act(ended.next, LeaveQueue{2}, r.map, world).next;
    TickPoint const due = atNs(toNanos(r.now) + duelRules().intermission_s * k_second_ns);
    MatchStep const out = step(left, {}, r.map, worldAt(due, {body(1, 1)}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.match_winner, 0u);
    EXPECT_FALSE(out.next.match_over);
    EXPECT_EQ(out.next.round_index, 0u);
    EXPECT_EQ(out.next.team_scores, (std::array<std::int64_t, k_max_teams + 1>{}));
    EXPECT_EQ(out.next.queue, (std::vector<std::uint64_t>{1}));
    EXPECT_TRUE(hasEdit(out.edits, RefillPouches{}));
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_round_start).has_value());
}

TEST(StepMatchTest, AFinishedContinuousMatchReturnsToWarmupWithScoresZeroed) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(rules, map, world);
    MatchStep const ended = step(live, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    world.tick = atSeconds(rules.intermission_s);
    MatchStep const out = step(ended.next, {}, map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.team_scores, (std::array<std::int64_t, k_max_teams + 1>{}));
    EXPECT_EQ(out.next.phase_start_tick, world.tick);
}

// ============================================================================
// stepMatch: slice wars
// ============================================================================

TEST(StepMatchTest, ASliceWarsCaptureEndsRoundAndMatchAndResetsTheSlice) {
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> bodies = {body(1, 1, -1500.0, 0.0), body(2, 2, 1500.0, 0.0)};
    LiveRound r(sliceWarsRules(), {1, 2}, map, bodies);
    ASSERT_TRUE(r.match.slice_wars_active);
    std::optional<std::uint8_t> const front = sliceWarsFront(r.match);
    ASSERT_TRUE(front.has_value());

    FlagState carried;
    carried.spawn.team_id = 1;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 2;  // team 2, inside its own open spawn zone at the front
    r.now = oneTickAfter(r.now);
    WorldState world = r.world();
    world.flags = {carried};
    MatchState const prev = r.match;
    MatchStep const out = step(prev, {}, map, world);

    std::vector<MatchEventKind> const k = kinds(out.events);
    auto const round_end = std::find(k.begin(), k.end(), MatchEventKind::k_round_end);
    auto const match_end = std::find(k.begin(), k.end(), MatchEventKind::k_match_end);
    ASSERT_NE(round_end, k.end());
    ASSERT_NE(match_end, k.end());
    EXPECT_LT(round_end, match_end);
    EXPECT_EQ(firstOf(out.events, MatchEventKind::k_match_end)->subject_agent, 2u);
    EXPECT_EQ(out.next.team_scores[2], prev.team_scores[2] + 1);
    EXPECT_EQ(out.next.round_index, prev.round_index + 1);
    EXPECT_TRUE(out.next.match_over);
    EXPECT_EQ(out.next.match_winner, 2u);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_TRUE(out.next.eliminated.empty());
    EXPECT_EQ(sliceWarsFront(out.next), front);

    // Edits: RemoveBody for each duelist, then ResetFlags, ClearDeployables, RefillPouches.
    std::vector<WorldEdit> const& edits = out.edits;
    auto const at = [&](WorldEdit const& e) { return findEdit(edits, e); };
    ASSERT_NE(at(RemoveBody{1}), edits.end());
    ASSERT_NE(at(RemoveBody{2}), edits.end());
    ASSERT_NE(at(ResetFlags{}), edits.end());
    ASSERT_NE(at(ClearDeployables{}), edits.end());
    ASSERT_NE(at(RefillPouches{}), edits.end());
    EXPECT_LT(at(RemoveBody{1}), at(ResetFlags{}));
    // ISSUE 26-10-17-07 Leftovers of the rules module move
    EXPECT_LT(at(RemoveBody{1}), at(RemoveBody{2})) << "duelists in ladder order";
    EXPECT_LT(at(RemoveBody{2}), at(ResetFlags{}));
    EXPECT_LT(at(ResetFlags{}), at(ClearDeployables{}));
    EXPECT_LT(at(ClearDeployables{}), at(RefillPouches{}));
}

TEST(StepMatchTest, ARoundStartAtTheMiddleFrontAddsNoProtector) {
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const start =
        roundBasedWithLadder(sliceWarsRules(), {1, 2}, map, worldAt(atSeconds(0), bodies));
    ASSERT_FALSE(sliceWarsDefendingTeam(*sliceWarsFront(start), map.zones.size()).has_value());
    MatchStep const out = step(start, {}, map, worldAt(atSeconds(1), bodies));
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(countEdits<AddDeployable>(out.edits), 0u);
}

TEST(StepMatchTest, AWonSliceWarsRoundMovesTheFrontAndTheNextRoundAddsTheDefendersProtector) {
    GameMap const map = sliceWarsMap();
    LiveRound r(sliceWarsRules(), {1, 2}, map);
    std::uint8_t const front = *sliceWarsFront(r.match);
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 2, .victim = 1}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    std::uint8_t const moved = sliceWarsFrontAfterRound(front, map.zones.size(), 2);
    EXPECT_EQ(sliceWarsFront(ended.next), std::optional<std::uint8_t>{moved});
    ASSERT_TRUE(sliceWarsDefendingTeam(moved, map.zones.size()).has_value());

    TickPoint const due = atNs(toNanos(r.now) + sliceWarsRules().intermission_s * k_second_ns);
    MatchStep const next_round = step(ended.next, {}, map, worldAt(due, r.bodies));
    ASSERT_EQ(next_round.next.phase, MatchPhase::k_live);
    EXPECT_TRUE(hasEdit(next_round.edits, AddDeployable{sliceWarsProtector(map, moved)}));
}

// ============================================================================
// stepMatch: determinism
// ============================================================================

TEST(StepMatchTest, EqualInputsGiveEqualSteps) {
    GameMap const map = sliceWarsMap();
    LiveRound r(sliceWarsRules(), {1, 2, 3}, map);
    WorldStepEvents events = deaths({DeathEvent{.killer = 2, .victim = 1}});
    events.flags = {FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 2, .flag_team = 1}};
    r.now = oneTickAfter(r.now);
    WorldState const world = r.world();
    EXPECT_TRUE(sameStep(step(r.match, events, map, world), step(r.match, events, map, world)));
    EXPECT_TRUE(sameStep(act(r.match, ChooseAutoTeam{{1}}, map, world),
                         act(r.match, ChooseAutoTeam{{1}}, map, world)));
}

// ============================================================================
// phaseEndsNs
// ============================================================================

TEST(PhaseEndsNsTest, AZeroDurationRunsNoClockInAnyPhase) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(4));
    ModeRules rules = teamKillsRules();
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.intermission_s = 0;
    MatchState m = withRules(rules, map, world);
    for (MatchPhase phase :
         {MatchPhase::k_warmup, MatchPhase::k_live, MatchPhase::k_intermission}) {
        m.phase = phase;
        EXPECT_EQ(phaseEndsNs(m, atSeconds(5)), 0);
    }
}

TEST(PhaseEndsNsTest, ARunningClockEndsWhenItsDurationElapsesAndNeverBeforeNow) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.warmup_s = 2;
    MatchState const m = withRules(rules, map, worldAt(atSeconds(10)));
    EXPECT_EQ(phaseEndsNs(m, atSeconds(10)), toNanos(atSeconds(12)));
    EXPECT_EQ(phaseEndsNs(m, atSeconds(11)), toNanos(atSeconds(12)));
    EXPECT_EQ(phaseEndsNs(m, atSeconds(15)), toNanos(atSeconds(15)));
}

TEST(PhaseEndsNsTest, LiveAndIntermissionReadTheirOwnDurations) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.time_limit_s = 3;
    rules.intermission_s = 5;
    MatchState m = withRules(rules, map, worldAt(atSeconds(0)));
    m.phase = MatchPhase::k_live;
    EXPECT_EQ(phaseEndsNs(m, atSeconds(1)), toNanos(atSeconds(3)));
    m.phase = MatchPhase::k_intermission;
    EXPECT_EQ(phaseEndsNs(m, atSeconds(1)), toNanos(atSeconds(5)));
}

TEST(PhaseEndsNsTest, SuddenDeathRunsItsOwnClockOnlyWhenTimed) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(timedCaptureRules(1), map, world);
    world.tick = atSeconds(1);
    MatchState const timed = step(live, {}, map, world).next;
    ASSERT_EQ(timed.overtime, OvertimeKind::k_sudden_death);
    EXPECT_EQ(phaseEndsNs(timed, atSeconds(11)), toNanos(atSeconds(61)));
    EXPECT_EQ(phaseEndsNs(timed, atSeconds(100)), toNanos(atSeconds(100)));

    world.tick = atSeconds(0);
    MatchState const live_untimed = liveContinuous(timedCaptureRules(-1), map, world);
    world.tick = atSeconds(1);
    MatchState const untimed = step(live_untimed, {}, map, world).next;
    ASSERT_EQ(untimed.overtime, OvertimeKind::k_sudden_death);
    EXPECT_EQ(phaseEndsNs(untimed, atSeconds(11)), 0);
}

// ============================================================================
// helpers
// ============================================================================

TEST(MatchHelpersTest, RoundBasedFollowsTheLifeKind) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    EXPECT_TRUE(roundBased(withRules(duelRules(), map, world)));
    EXPECT_FALSE(roundBased(withRules(teamKillsRules(), map, world)));
}

TEST(MatchHelpersTest, ADefaultMatchIsLiveRoamWithNothingRecorded) {
    MatchState const m;
    EXPECT_EQ(m.rules.kind, ModeKind::k_roam);
    EXPECT_EQ(m.phase, MatchPhase::k_live);
    EXPECT_EQ(teamOf(m, 1), 0);
    EXPECT_FALSE(isEliminated(m, 1));
    EXPECT_FALSE(sliceWarsFront(m).has_value());
}

}  // namespace
}  // namespace unbound
