/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/match.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/event_distances.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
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
#include "unbound/state/stats.hpp"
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
    auto same_xyz = [](auto const& p, auto const& q) {
        return p.x == q.x && p.y == q.y && p.z == q.z;
    };
    DeployableSpawn const& sa = a.spawn;
    DeployableSpawn const& sb = b.spawn;
    bool const same_spawn = sa.id == sb.id && sa.owner == sb.owner && sa.team_id == sb.team_id &&
                            same_xyz(sa.half_extents, sb.half_extents) && sa.yaw == sb.yaw &&
                            sa.hitpoints_max == sb.hitpoints_max &&
                            sa.shield_max == sb.shield_max && sa.kind == sb.kind &&
                            sa.payload == sb.payload && sa.mine_hovers == sb.mine_hovers;
    DeployableLive const& la = a.live;
    DeployableLive const& lb = b.live;
    bool const same_live =
        same_xyz(la.center, lb.center) && la.hitpoints == lb.hitpoints && la.shield == lb.shield &&
        la.last_damage == lb.last_damage && la.mine_armed == lb.mine_armed &&
        la.mine_nearest_mm == lb.mine_nearest_mm &&
        la.mine_arm_remaining_ns == lb.mine_arm_remaining_ns &&
        la.mine_armed_at == lb.mine_armed_at && la.mine_alert == lb.mine_alert &&
        la.aim_yaw == lb.aim_yaw && la.aim_pitch == lb.aim_pitch &&
        la.aim_yaw_rate == lb.aim_yaw_rate &&
        la.fire_cooldown_remaining_ns == lb.fire_cooldown_remaining_ns &&
        la.rounds_fired == lb.rounds_fired && la.burst_remaining == lb.burst_remaining &&
        la.marked_agent == lb.marked_agent && la.tracked_agent == lb.tracked_agent &&
        la.falling == lb.falling && same_xyz(la.fall_velocity, lb.fall_velocity);
    return same_spawn && same_live;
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

// The tick a warmup that started at t = 0 and was forced ready at once goes live:
// max(warmup_s, k_ready_countdown_s).
TickPoint readyLiveTick(ModeRules const& rules) {
    return atSeconds(std::max<std::int64_t>(rules.warmup_s, k_ready_countdown_s));
}

// Forces `m` (a warmup that started at t = 0) ready, steps it at the tick its ready countdown can
// start, then returns the step at readyLiveTick.
MatchStep readyThroughCountdown(MatchState const& m, GameMap const& map,
                                std::vector<PlayerState> const& bodies) {
    TickPoint const live = readyLiveTick(m.rules);
    TickPoint const start = atNs(toNanos(live) - k_ready_countdown_s * k_second_ns);
    MatchState const ready = act(m, ForceReady{}, map, worldAt(start, bodies)).next;
    MatchState const counting = step(ready, {}, map, worldAt(start, bodies)).next;
    return step(counting, {}, map, worldAt(live, bodies));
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
    EXPECT_EQ(m.match_winner, std::nullopt);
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
        << "a self-kill without a damage event reads environment whatever the cause";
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

TEST(StepMatchTest, AMeleeKillNamesItsMeleeWeapon) {
    AnnounceFixture f;
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance}) {
        MatchStep const out =
            step(f.match,
                 deaths({DeathEvent{
                     .killer = 1, .victim = 2, .cause = DamageSource::k_melee, .weapon = w}}),
                 f.map, f.world);
        std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
        ASSERT_TRUE(kill.has_value());
        EXPECT_EQ(kill->detail, static_cast<std::uint8_t>(w)) << static_cast<int>(w);
    }
}

TEST(StepMatchTest, AMeleeKillWithoutAWeaponFallsBackToTheMeleeSentinel) {
    AnnounceFixture f;
    MatchStep const out = step(f.match,
                               deaths({DeathEvent{.killer = 1,
                                                  .victim = 2,
                                                  .cause = DamageSource::k_melee,
                                                  .weapon = weapon::WeaponType::k_none}}),
                               f.map, f.world);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    ASSERT_TRUE(kill.has_value());
    EXPECT_EQ(kill->detail, k_kill_detail_melee);
}

TEST(StepMatchTest, AMeleeSelfKillStillReadsEnvironment) {
    AnnounceFixture f;
    MatchStep const out = step(f.match,
                               deaths({DeathEvent{.killer = 2,
                                                  .victim = 2,
                                                  .cause = DamageSource::k_melee,
                                                  .weapon = weapon::WeaponType::k_sword}}),
                               f.map, f.world);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    ASSERT_TRUE(kill.has_value());
    EXPECT_EQ(kill->detail, k_kill_detail_environment);
}

TEST(StepMatchTest, AMidairMeleeKillKeepsTheMidairValue) {
    AnnounceFixture f;
    MatchStep const out = step(f.match,
                               deaths({DeathEvent{.killer = 1,
                                                  .victim = 2,
                                                  .cause = DamageSource::k_melee,
                                                  .weapon = weapon::WeaponType::k_shock_baton,
                                                  .midair = true}}),
                               f.map, f.world);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    ASSERT_TRUE(kill.has_value());
    EXPECT_EQ(kill->value, k_kill_value_midair);
    EXPECT_EQ(kill->detail, static_cast<std::uint8_t>(weapon::WeaponType::k_shock_baton));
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

TEST(StepMatchTest, ADropOrThrowByAgentZeroIsAnnounced) {
    AnnounceFixture f;
    MatchStep const out =
        step(f.match,
             flagEvents({FlagEvent{.kind = FlagEventKind::k_dropped, .agent = 0, .flag_team = 1},
                         FlagEvent{.kind = FlagEventKind::k_thrown, .agent = 0, .flag_team = 2}}),
             f.map, f.world);
    ASSERT_EQ(out.events.size(), 2u);
    EXPECT_EQ(out.events[0].kind, MatchEventKind::k_flag_dropped);
    EXPECT_EQ(out.events[0].subject_agent, 0u);
    EXPECT_EQ(out.events[0].detail, 0) << "dropped";
    EXPECT_EQ(out.events[1].kind, MatchEventKind::k_flag_dropped);
    EXPECT_EQ(out.events[1].subject_agent, 0u);
    EXPECT_EQ(out.events[1].detail, 1) << "thrown";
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

TEST(StepMatchTest, FlagTakenDetailNamesTheGrabOriginAndKeepsTheSpeed) {
    AnnounceFixture f;
    f.world.agents[0].live.body.velocity =
        Vec3<ExactSpeed>{3000 * mm / s, 4000 * mm / s, 0 * mm / s};
    MatchStep const reference =
        step(f.match,
             flagEvents({FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 1, .flag_team = 2}}),
             f.map, f.world);
    std::optional<MatchEventData> const ref_taken =
        firstOf(reference.events, MatchEventKind::k_flag_taken);
    ASSERT_TRUE(ref_taken.has_value());
    struct Case {
        FlagEventOrigin origin;
        std::uint8_t detail;
    };
    for (Case const c : {Case{FlagEventOrigin::k_stand, 0}, Case{FlagEventOrigin::k_ground, 1},
                         Case{FlagEventOrigin::k_air, 2}}) {
        MatchStep const out = step(
            f.match,
            flagEvents({FlagEvent{
                .kind = FlagEventKind::k_grabbed, .agent = 1, .flag_team = 2, .origin = c.origin}}),
            f.map, f.world);
        std::optional<MatchEventData> const taken =
            firstOf(out.events, MatchEventKind::k_flag_taken);
        ASSERT_TRUE(taken.has_value());
        EXPECT_EQ(taken->detail, c.detail);
        EXPECT_EQ(taken->subject_agent, 1u);
        EXPECT_EQ(taken->value, ref_taken->value) << "the origin never changes the speed";
    }
}

TEST(StepMatchTest, FlagReturnedDetailAndSubjectFollowTheReturnOrigin) {
    AnnounceFixture f;
    struct Case {
        std::uint64_t agent;
        FlagEventOrigin origin;
        std::uint8_t detail;
        std::uint64_t subject;
    };
    for (Case const c :
         {Case{0, FlagEventOrigin::k_timer, 1, 0}, Case{0, FlagEventOrigin::k_ground, 0, 0},
          Case{5, FlagEventOrigin::k_ground, 0, 5}, Case{5, FlagEventOrigin::k_air, 2, 5}}) {
        MatchStep const out = step(f.match,
                                   flagEvents({FlagEvent{.kind = FlagEventKind::k_returned,
                                                         .agent = c.agent,
                                                         .flag_team = 1,
                                                         .origin = c.origin}}),
                                   f.map, f.world);
        std::optional<MatchEventData> const returned =
            firstOf(out.events, MatchEventKind::k_flag_returned);
        ASSERT_TRUE(returned.has_value());
        EXPECT_EQ(returned->detail, c.detail) << static_cast<int>(c.origin) << " by " << c.agent;
        EXPECT_EQ(returned->subject_agent, c.subject)
            << static_cast<int>(c.origin) << " by " << c.agent;
        EXPECT_EQ(returned->winner_team, 1);
    }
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

TEST(StepMatchTest, RoundBasedWarmupGoesLiveExactlyWhenTheReadyCountdownElapses) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const forced =
        act(roundBasedWithLadder(duelRules(), {1, 2}, map, worldAt(atSeconds(0), bodies)),
            ForceReady{}, map, worldAt(atSeconds(0), bodies))
            .next;
    MatchState const start = step(forced, {}, map, worldAt(atSeconds(0), bodies)).next;
    TickPoint const end = readyLiveTick(duelRules());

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

// Three-team CTF: two captures in one sudden-death tick leave the top two teams tied at the score
// limit. The tie alone would keep the sudden death running; the score limit ends the match, as a
// draw.
TEST(StepMatchTest, TheScoreLimitEndsAThreeTeamSuddenDeathThatStaysTied) {
    GameMap const map = flatFloor();
    ModeRules rules = timedCaptureRules(1);
    rules.team_count = 3;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2), body(3, 3)});
    MatchState m = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}, {3, 3}}, map, world);
    m = step(m, {}, map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_live);
    std::int64_t const below_limit = static_cast<std::int64_t>(rules.score_limit) - 1;
    for (std::uint8_t team = 1; team <= 3; ++team) m.team_scores[team] = below_limit;

    world.tick = atSeconds(1);
    MatchStep const sudden = step(m, {}, map, world);
    ASSERT_EQ(sudden.next.phase, MatchPhase::k_live);
    ASSERT_EQ(sudden.next.overtime, OvertimeKind::k_sudden_death);

    world.tick = oneTickAfter(world.tick);
    MatchStep const out = step(
        sudden.next,
        flagEvents(
            {FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 1, .flag_team = 3, .agent_team = 1},
             FlagEvent{
                 .kind = FlagEventKind::k_captured, .agent = 2, .flag_team = 3, .agent_team = 2}}),
        map, world);
    ASSERT_EQ(out.next.team_scores[1], static_cast<std::int64_t>(rules.score_limit));
    ASSERT_EQ(out.next.team_scores[2], static_cast<std::int64_t>(rules.score_limit));
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.overtime, OvertimeKind::k_none);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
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

// A round-based match forced ready and gone live at readyLiveTick with the ladder's front
// `team_count` duelists on teams 1..n, every entrant with a body.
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
        now = readyLiveTick(rules);
        match = readyThroughCountdown(match, map, bodies).next;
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
    EXPECT_EQ(out.next.match_winner, std::nullopt);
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

// ============================================================================
// stepMatch: teamless kills and lives
// ============================================================================

// The FFA preset with the clocks the test needs: no warmup, no time limit, a long
// intermission, and the score limit of the test's own.
ModeRules teamlessKillsRules(std::uint32_t score_limit) {
    ModeRules r = rulesFor(ModeKind::k_ffa);
    r.score_limit = score_limit;
    r.time_limit_s = 0;
    r.warmup_s = 0;
    r.intermission_s = 1000;
    return r;
}

// Teamless rules gone live at t = 0 with agents 1, 2, 3 on team 0.
struct Teamless {
    GameMap map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 0), body(2, 0), body(3, 0)});
    MatchState match;
    explicit Teamless(ModeRules const& rules) {
        match = step(withRules(rules, map, world), {}, map, world).next;
        EXPECT_EQ(match.phase, MatchPhase::k_live);
    }
    MatchStep kills(std::vector<DeathEvent> list) {
        world.tick = oneTickAfter(world.tick);
        MatchStep out = step(match, deaths(std::move(list)), map, world);
        match = out.next;
        return out;
    }
};

std::int64_t killsOf(MatchState const& m, std::uint64_t id) {
    auto const it = m.agent_kills.find(id);
    return it == m.agent_kills.end() ? 0 : it->second;
}

TEST(StepMatchTeamlessKillsTest, EachNonSelfKillAddsOneToTheKillersTally) {
    Teamless f(teamlessKillsRules(100));
    f.kills({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 1, .victim = 3}});
    f.kills({DeathEvent{.killer = 2, .victim = 1}});
    EXPECT_EQ(killsOf(f.match, 1), 2);
    EXPECT_EQ(killsOf(f.match, 2), 1);
    EXPECT_EQ(killsOf(f.match, 3), 0);
}

TEST(StepMatchTeamlessKillsTest, TalliesWhoseSumReachesTheLimitKeepTheMatchLive) {
    Teamless f(teamlessKillsRules(3));
    f.kills({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 1, .victim = 3}});
    MatchStep const out = f.kills({DeathEvent{.killer = 2, .victim = 1}});
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_match_end).has_value());
}

TEST(StepMatchTeamlessKillsTest, OneAgentReachingTheLimitEndsTheMatchNamingThatAgent) {
    Teamless f(teamlessKillsRules(2));
    f.kills({DeathEvent{.killer = 2, .victim = 1}});
    MatchStep const below = f.kills({DeathEvent{.killer = 3, .victim = 1}});
    ASSERT_EQ(below.next.phase, MatchPhase::k_live);
    MatchStep const out = f.kills({DeathEvent{.killer = 3, .victim = 2}});
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 3u);
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchTeamlessKillsTest, TwoAgentsPassingTheLimitInOneStepNameTheHigherTally) {
    Teamless f(teamlessKillsRules(2));
    f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    MatchStep const out =
        f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3},
                 DeathEvent{.killer = 2, .victim = 1}});
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 2u);
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchTeamlessKillsTest, TwoAgentsReachingTheLimitWithEqualTalliesNameNobody) {
    Teamless f(teamlessKillsRules(2));
    f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    MatchStep const out =
        f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchTeamlessKillsTest, AZeroScoreLimitNeverEndsTheMatchByKills) {
    Teamless f(teamlessKillsRules(0));
    for (int i = 0; i < 20; ++i) {
        MatchStep const out = f.kills({DeathEvent{.killer = 1, .victim = 2}});
        ASSERT_EQ(out.next.phase, MatchPhase::k_live);
        EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_match_end).has_value());
    }
}

TEST(StepMatchTeamlessKillsTest, ASelfKillDoesNotChangeTheTally) {
    Teamless f(teamlessKillsRules(100));
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    std::map<std::uint64_t, std::int64_t> const before = f.match.agent_kills;
    f.kills({DeathEvent{.killer = 1, .victim = 1}, DeathEvent{.killer = 2, .victim = 2}});
    EXPECT_EQ(f.match.agent_kills, before);
}

TEST(StepMatchTeamlessKillsTest, WarmupKillsBankAndGoingLiveEmptiesTheTally) {
    GameMap const map = flatFloor();
    ModeRules rules = teamlessKillsRules(100);
    rules.warmup_s = 1;
    std::vector<PlayerState> const bodies = {body(1, 0), body(2, 0)};
    MatchState const warm = withRules(rules, map, worldAt(atSeconds(0), bodies));
    ASSERT_EQ(warm.phase, MatchPhase::k_warmup);
    MatchStep const banked = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map,
                                  worldAt(atSeconds(0), bodies));
    ASSERT_EQ(banked.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(killsOf(banked.next, 1), 1);
    MatchStep const live = step(banked.next, {}, map, worldAt(atSeconds(1), bodies));
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_TRUE(live.next.agent_kills.empty());
}

TEST(StepMatchTeamlessKillsTest, IntermissionKillsBankAndTheNextWarmupEmptiesTheTally) {
    ModeRules rules = teamlessKillsRules(1);
    rules.intermission_s = 1;
    Teamless f(rules);
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    ASSERT_EQ(f.match.phase, MatchPhase::k_intermission);
    TickPoint const ended = f.world.tick;
    MatchStep const banked = f.kills({DeathEvent{.killer = 2, .victim = 1}});
    ASSERT_EQ(banked.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(killsOf(banked.next, 2), 1);
    f.world.tick = atNs(toNanos(ended) + k_second_ns);
    MatchStep const warm = step(f.match, {}, f.map, f.world);
    ASSERT_EQ(warm.next.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(warm.next.agent_kills.empty());
}

TEST(StepMatchTeamlessKillsTest, SetModeRulesEmptiesTheTally) {
    Teamless f(teamlessKillsRules(100));
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    ASSERT_FALSE(f.match.agent_kills.empty());
    MatchState const reset =
        act(f.match, SetModeRules{teamlessKillsRules(100)}, f.map, f.world).next;
    EXPECT_TRUE(reset.agent_kills.empty());
}

TEST(StepMatchTeamlessKillsTest, TeamKillsLeaveTheTallyEmptyAndTheTeamLimitStillEnds) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 2;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(rules, map, world);
    world.tick = atSeconds(1);
    MatchStep const one = step(live, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_TRUE(one.next.agent_kills.empty());
    ASSERT_EQ(one.next.phase, MatchPhase::k_live);
    world.tick = atSeconds(2);
    MatchStep const two =
        step(one.next, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_TRUE(two.next.agent_kills.empty());
    EXPECT_EQ(two.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(two.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 1);
}

TEST(StepMatchTeamlessLivesTest, LivesNeverEndTheMatchAndTheTimeLimitDoesWithNoWinner) {
    GameMap const map = flatFloor();
    ModeRules rules = teamlessKillsRules(3);
    rules.scoring = ScoringKind::k_lives;
    rules.time_limit_s = 2;
    MatchState m = step(withRules(rules, map, worldAt(atSeconds(0), {body(1, 0)})), {}, map,
                        worldAt(atSeconds(0), {body(1, 0)}))
                       .next;
    ASSERT_EQ(m.phase, MatchPhase::k_live);
    m = step(m, deaths({DeathEvent{.killer = 1, .victim = 1}}), map,
             worldAt(atNs(k_physics_tick_ns)))
            .next;
    for (TickPoint t : {atNs(2 * k_physics_tick_ns), atSeconds(1), oneTickBefore(atSeconds(2))}) {
        MatchStep const out = step(m, {}, map, worldAt(t));
        ASSERT_EQ(out.next.phase, MatchPhase::k_live);
        EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_match_end).has_value());
        m = out.next;
    }
    MatchStep const out = step(m, {}, map, worldAt(atSeconds(2)));
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
}

// ============================================================================
// bankedLeader
// ============================================================================

MatchState ffaWithKills(std::uint32_t score_limit, std::map<std::uint64_t, std::int64_t> kills) {
    MatchState m = withRules(teamlessKillsRules(score_limit), flatFloor(), worldAt(atSeconds(0)));
    m.agent_kills = std::move(kills);
    return m;
}

TEST(BankedLeaderTest, TheUniqueTopTallyLeads) {
    EXPECT_EQ(bankedLeader(ffaWithKills(3, {{4, 3}, {5, 1}})), std::optional<std::uint64_t>{4});
    EXPECT_EQ(bankedLeader(ffaWithKills(3, {{4, 5}, {5, 3}})), std::optional<std::uint64_t>{4});
    EXPECT_EQ(bankedLeader(ffaWithKills(3, {{4, 1}, {5, 0}})), std::optional<std::uint64_t>{4});
}

TEST(BankedLeaderTest, TheEgoAgentZeroIsAValidLeader) {
    EXPECT_EQ(bankedLeader(ffaWithKills(2, {{k_ego_agent_id, 2}, {5, 1}})),
              std::optional<std::uint64_t>{k_ego_agent_id});
    EXPECT_EQ(bankedLeader(ffaWithKills(3, {{k_ego_agent_id, 1}, {5, 0}})),
              std::optional<std::uint64_t>{k_ego_agent_id});
}

TEST(BankedLeaderTest, TheScoreLimitIsNotRead) {
    EXPECT_EQ(bankedLeader(ffaWithKills(3, {{4, 2}, {5, 1}})), std::optional<std::uint64_t>{4});
    EXPECT_EQ(bankedLeader(ffaWithKills(0, {{4, 50}})), std::optional<std::uint64_t>{4});
}

TEST(BankedLeaderTest, NobodyOnASharedTopEmptyOrNonPositiveTally) {
    EXPECT_FALSE(bankedLeader(ffaWithKills(3, {{4, 2}, {5, 2}})).has_value());
    EXPECT_FALSE(bankedLeader(ffaWithKills(3, {{k_ego_agent_id, 2}, {5, 2}})).has_value());
    EXPECT_FALSE(bankedLeader(ffaWithKills(3, {})).has_value());
    EXPECT_FALSE(bankedLeader(ffaWithKills(3, {{4, 0}, {5, -1}})).has_value());
}

TEST(BankedLeaderTest, NobodyInAnotherMode) {
    GameMap const map = flatFloor();
    ModeRules team = teamKillsRules();
    team.score_limit = 1;
    MatchState t = withRules(team, map, worldAt(atSeconds(0)));
    t.agent_kills = {{4, 5}};
    EXPECT_FALSE(bankedLeader(t).has_value());
    ModeRules lives = teamlessKillsRules(1);
    lives.scoring = ScoringKind::k_lives;
    MatchState l = withRules(lives, map, worldAt(atSeconds(0)));
    l.agent_kills = {{4, 5}};
    EXPECT_FALSE(bankedLeader(l).has_value());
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
    EXPECT_EQ(out.next.match_winner, std::nullopt);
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
    EXPECT_LT(at(RemoveBody{1}), at(RemoveBody{2})) << "duelists in ladder order";
    EXPECT_LT(at(RemoveBody{2}), at(ResetFlags{}));
    EXPECT_LT(at(ResetFlags{}), at(ClearDeployables{}));
    EXPECT_LT(at(ClearDeployables{}), at(RefillPouches{}));
}

// Ladder {2, 1} with the world listing 1 first and agent 2 on team 1: only the ladder order puts
// agent 2's RemoveBody first.
TEST(StepMatchTest, ASliceWarsResetRemovesTheDuelistsInLadderOrder) {
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> bodies = {body(1, 2, 1500.0, 0.0), body(2, 1, -1500.0, 0.0)};
    LiveRound r(sliceWarsRules(), {2, 1}, map, bodies);
    ASSERT_EQ(teamOf(r.match, 2), 1);
    ASSERT_EQ(teamOf(r.match, 1), 2);

    FlagState carried;
    carried.spawn.team_id = 1;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 1;  // team 2, inside its own open spawn zone at the front
    r.now = oneTickAfter(r.now);
    WorldState world = r.world();
    world.flags = {carried};
    MatchStep const out = step(r.match, {}, map, world);
    ASSERT_EQ(out.next.phase, MatchPhase::k_intermission);

    std::vector<WorldEdit> const& edits = out.edits;
    auto const at = [&](WorldEdit const& e) { return findEdit(edits, e); };
    ASSERT_NE(at(RemoveBody{1}), edits.end());
    ASSERT_NE(at(RemoveBody{2}), edits.end());
    EXPECT_LT(at(RemoveBody{2}), at(RemoveBody{1})) << "duelists in ladder order";
    EXPECT_LT(at(RemoveBody{1}), at(ResetFlags{}));
}

// A won round moves the front; a duelist leaving in the intermission abandons the match, and the
// warmup it falls back to resets the slice: owners at the initial front, then ResetFlags,
// ClearDeployables and RefillPouches.
TEST(StepMatchTest, AnAbandonedSliceWarsMatchResetsTheSliceToTheInitialFront) {
    GameMap const map = sliceWarsMap();
    LiveRound r(sliceWarsRules(), {1, 2}, map);
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 2, .victim = 1}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(ended.next.match_over);
    std::uint8_t const initial = sliceWarsInitialFront(map.zones.size());
    ASSERT_NE(sliceWarsFront(ended.next), std::optional<std::uint8_t>{initial})
        << "setup: the won round moved the front";

    MatchState const left = act(ended.next, LeaveQueue{1}, map, r.world()).next;
    TickPoint const due = atNs(toNanos(r.now) + sliceWarsRules().intermission_s * k_second_ns);
    MatchStep const out = step(left, {}, map, worldAt(due, {body(2, 2)}));
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
    EXPECT_EQ(out.next.zone_owners, sliceWarsZoneOwners(map.zones.size(), initial));

    std::vector<WorldEdit> const& edits = out.edits;
    auto const at = [&](WorldEdit const& e) { return findEdit(edits, e); };
    ASSERT_NE(at(ResetFlags{}), edits.end());
    ASSERT_NE(at(ClearDeployables{}), edits.end());
    ASSERT_NE(at(RefillPouches{}), edits.end());
    EXPECT_LT(at(ResetFlags{}), at(ClearDeployables{}));
    EXPECT_LT(at(ClearDeployables{}), at(RefillPouches{}));
}

TEST(StepMatchTest, ARoundStartAtTheMiddleFrontAddsNoProtector) {
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const start =
        roundBasedWithLadder(sliceWarsRules(), {1, 2}, map, worldAt(atSeconds(0), bodies));
    ASSERT_FALSE(sliceWarsDefendingTeam(*sliceWarsFront(start), map.zones.size()).has_value());
    MatchStep const out = readyThroughCountdown(start, map, bodies);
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

// ============================================================================
// startingScores, livesStandings
// ============================================================================

ModeRules teamLivesRules() {
    ModeRules r = teamKillsRules();
    r.scoring = ScoringKind::k_lives;
    r.score_limit = 3;
    return r;
}

TEST(StartingScoresTest, LivesStartAtTheScoreLimitOnEveryNumberedTeamOnly) {
    for (std::uint8_t const team_count : {std::uint8_t{2}, std::uint8_t{3}}) {
        ModeRules rules = teamLivesRules();
        rules.team_count = team_count;
        rules.score_limit = 4;
        auto const scores = startingScores(rules);
        EXPECT_EQ(scores[0], 0);
        for (std::size_t t = 1; t < scores.size(); ++t) {
            EXPECT_EQ(scores[t], t <= team_count ? rules.score_limit : 0)
                << "team " << t << " of " << int{team_count};
        }
    }
}

TEST(StartingScoresTest, EveryOtherScoringKindStartsAtZero) {
    for (ScoringKind const kind : {ScoringKind::k_none, ScoringKind::k_kills, ScoringKind::k_rounds,
                                   ScoringKind::k_captures}) {
        ModeRules rules = teamKillsRules();
        rules.scoring = kind;
        EXPECT_EQ(startingScores(rules), (std::array<std::int64_t, k_max_teams + 1>{}))
            << static_cast<int>(kind);
    }
}

TEST(LivesStandingsTest, LivesPlusBodiesForPopulatedTeamsAndZeroElsewhere) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.team_count = 3;
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(3, 1)});
    MatchState m = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}, {3, 1}}, map, world);
    // Agent 2 is recorded on team 2 without a body and not on the ladder: team 2 is empty.
    auto standings = livesStandings(m, world);
    EXPECT_EQ(standings[0], 0);
    EXPECT_EQ(standings[1], m.team_scores[1] + 2);
    EXPECT_EQ(standings[2], 0) << "a team with population 0 reads 0 whatever its lives";
    EXPECT_EQ(standings[3], 0);

    // On the ladder without a body, agent 2 populates team 2: its lives count, no bodies.
    m = act(m, JoinQueue{2}, map, world).next;
    ASSERT_GT(teamPopulation(m, world, 2), 0u);
    standings = livesStandings(m, world);
    EXPECT_EQ(standings[2], m.team_scores[2]);
}

// ============================================================================
// stepMatch: going live resets scores
// ============================================================================

TEST(StepMatchTest, GoingLiveStartsAKLivesMatchAtStartingScoresAndEmitsResetFlags) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.warmup_s = 1;
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    WorldState const world0 = worldAt(atSeconds(0), bodies);
    MatchState warm = recordTeams(withRules(rules, map, world0), {{1, 1}, {2, 2}}, map, world0);
    warm = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world0).next;
    MatchStep const live = step(warm, {}, map, worldAt(atSeconds(1), bodies));
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_EQ(live.next.team_scores, startingScores(rules));
    EXPECT_TRUE(hasEdit(live.edits, ResetFlags{}));
}

TEST(StepMatchTest, ARoundBasedFirstRoundStartsFromStartingScoresAndStillBanksRounds) {
    LiveRound r(duelRules(), {1, 2});
    EXPECT_EQ(r.match.team_scores, startingScores(duelRules()));
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    EXPECT_EQ(out.next.team_scores[1], r.match.team_scores[1] + 1);
}

// ============================================================================
// stepMatch: k_lives
// ============================================================================

TEST(StepMatchTest, TheScoreLimitNeverEndsAKLivesMatchAtGoLive) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(teamLivesRules(), map, world);
    world.tick = oneTickAfter(world.tick);
    MatchStep const out = step(live, {}, map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_match_end).has_value());
}

TEST(StepMatchTest, ALiveDeathCostsTheVictimsTeamOneLife) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(teamLivesRules(), map, world);
    MatchStep const out = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_EQ(out.next.team_scores[2], prev.team_scores[2] - 1);
    EXPECT_EQ(out.next.team_scores[1], prev.team_scores[1]);
}

TEST(StepMatchTest, LivesNeverDropBelowZero) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.score_limit = 1;
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(rules, map, world);
    MatchStep const first = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    ASSERT_EQ(first.next.team_scores[2], 0);
    ASSERT_EQ(first.next.phase, MatchPhase::k_live) << "team 2 still has a body";
    MatchStep const second =
        step(first.next, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    EXPECT_EQ(second.next.team_scores[2], 0);
}

TEST(StepMatchTest, AWarmupDeathCostsNoLife) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.warmup_s = 100;
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const warm = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    MatchStep const out = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.team_scores, warm.team_scores);
}

TEST(StepMatchTest, ATeamlessOrSpectatorVictimCostsNoLife) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2), body(8, 0)});
    MatchState prev = liveContinuous(teamLivesRules(), map, world);
    prev = recordTeams(prev, {{9, k_spectator_team}}, map, world);
    MatchStep const out = step(
        prev, deaths({DeathEvent{.killer = 1, .victim = 8}, DeathEvent{.killer = 1, .victim = 9}}),
        map, world);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
}

TEST(StepMatchTest, ATeamOutOfLivesAndBodiesLosesTheKLivesMatch) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.score_limit = 1;
    MatchState const prev =
        liveContinuous(rules, map, worldAt(atSeconds(0), {body(1, 1), body(2, 2)}));
    MatchStep const out = step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map,
                               worldAt(atSeconds(1), {body(1, 1)}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 1);
}

TEST(StepMatchTest, BothTeamsOutAtOnceIsADraw) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.score_limit = 1;
    MatchState const prev =
        liveContinuous(rules, map, worldAt(atSeconds(0), {body(1, 1), body(2, 2)}));
    MatchStep const out = step(
        prev, deaths({DeathEvent{.killer = 2, .victim = 1}, DeathEvent{.killer = 1, .victim = 2}}),
        map, worldAt(atSeconds(1)));
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchTest, AKLivesTimeLimitGoesToTheHigherStanding) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.time_limit_s = 1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState live = liveContinuous(rules, map, world);
    live = step(live, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    world.tick = atSeconds(1);
    MatchStep const out = step(live, {}, map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 1);
}

TEST(StepMatchTest, AnEqualKLivesTimeLimitWithoutOvertimeIsADraw) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.time_limit_s = 1;
    rules.overtime_min = 0;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(rules, map, world);
    world.tick = atSeconds(1);
    MatchStep const out = step(live, {}, map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchTest, AnEqualKLivesTimeLimitGoesToSuddenDeathAndTheNextDeathDecidesIt) {
    GameMap const map = flatFloor();
    ModeRules rules = teamLivesRules();
    rules.time_limit_s = 1;
    rules.overtime_min = -1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(rules, map, world);
    world.tick = atSeconds(1);
    MatchStep const tied = step(live, {}, map, world);
    ASSERT_EQ(tied.next.phase, MatchPhase::k_live);
    EXPECT_EQ(tied.next.overtime, OvertimeKind::k_sudden_death);
    EXPECT_TRUE(firstOf(tied.events, MatchEventKind::k_overtime).has_value());

    world.tick = oneTickAfter(world.tick);
    MatchStep const out =
        step(tied.next, deaths({DeathEvent{.killer = 2, .victim = 1}}), map, world);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 2);
}

// ============================================================================
// stepMatch: the duel map level
// ============================================================================

ModeRules duelMapRules(std::uint32_t match_limit, std::uint32_t map_time_limit_s) {
    ModeRules r = duelRules();
    r.score_limit = 1;  // one round per set
    r.match_limit = match_limit;
    r.map_time_limit_s = map_time_limit_s;
    return r;
}

// Ends the current live round with `killer` killing `victim`; the result becomes r.match.
MatchStep winRound(LiveRound& r, std::uint64_t killer, std::uint64_t victim) {
    MatchStep out = r.advance(deaths({DeathEvent{.killer = killer, .victim = victim}}));
    r.match = out.next;
    return out;
}

// From the intermission after a set: to warmup (the ladder rotated and re-slotted, every entrant
// re-bodied on its recorded team), then live again.
void playToNextSet(LiveRound& r) {
    r.now = atNs(toNanos(r.now) + r.match.rules.intermission_s * k_second_ns);
    r.match = step(r.match, {}, r.map, r.world()).next;
    ASSERT_EQ(r.match.phase, MatchPhase::k_warmup);
    r.match = step(r.match, {}, r.map, r.world()).next;  // the warmup promotion
    r.bodies.clear();
    for (std::uint64_t const id : r.match.queue) r.bodies.push_back(body(id, teamOf(r.match, id)));
    std::int64_t const wait_s = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(r.match.rules.warmup_s) - k_ready_countdown_s);
    r.match = act(r.match, ForceReady{}, r.map, r.world()).next;
    r.now = atNs(toNanos(r.now) + wait_s * k_second_ns);
    r.match = step(r.match, {}, r.map, r.world()).next;  // the ready countdown starts
    r.now = atNs(toNanos(r.now) + k_ready_countdown_s * k_second_ns);
    r.match = step(r.match, {}, r.map, r.world()).next;
    ASSERT_EQ(r.match.phase, MatchPhase::k_live);
}

TEST(StepMatchTest, TheSetCountEndsTheMapForTheSoleLeader) {
    LiveRound r(duelMapRules(1, 0), {1, 2});
    MatchStep const out = winRound(r, 1, 2);
    EXPECT_TRUE(out.next.map_over);
    EXPECT_EQ(out.next.map_winner, 1u);
    EXPECT_EQ(out.next.matches_played, 1u);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::vector<MatchEventKind> const k = kinds(out.events);
    auto const match_end = std::find(k.begin(), k.end(), MatchEventKind::k_match_end);
    auto const map_end = std::find(k.begin(), k.end(), MatchEventKind::k_map_end);
    ASSERT_NE(match_end, k.end());
    ASSERT_NE(map_end, k.end());
    EXPECT_LT(match_end, map_end);
    MatchEventData const e = *firstOf(out.events, MatchEventKind::k_map_end);
    EXPECT_EQ(e.subject_agent, 1u);
    EXPECT_EQ(e.winner_team, teamOf(out.next, 1));
    EXPECT_EQ(e.value, 1);
}

TEST(StepMatchTest, TiedDuelistsPlayASetOutAndItDecidesTheMap) {
    LiveRound r(duelMapRules(2, 0), {1, 2});
    EXPECT_FALSE(winRound(r, 1, 2).next.map_over);
    playToNextSet(r);
    MatchStep const second = winRound(r, 2, 1);
    EXPECT_FALSE(second.next.map_over) << "1:1 between the two duelists is played out";
    EXPECT_TRUE(second.next.map_deciding);
    EXPECT_FALSE(firstOf(second.events, MatchEventKind::k_map_end).has_value());
    playToNextSet(r);
    MatchStep const third = winRound(r, 2, 1);
    EXPECT_TRUE(third.next.map_over);
    EXPECT_FALSE(third.next.map_deciding);
    EXPECT_EQ(third.next.map_winner, 2u);
    std::optional<MatchEventData> const e = firstOf(third.events, MatchEventKind::k_map_end);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->subject_agent, 2u);
    EXPECT_EQ(e->value, 2);
}

TEST(StepMatchTest, TheMapClockDuringLiveEndsTheRoundAsADrawThenTheMap) {
    LiveRound r(duelMapRules(0, 10), {1, 2});
    winRound(r, 1, 2);
    playToNextSet(r);
    MatchState const prev = r.match;
    r.now = oneTickBefore(atSeconds(10));
    MatchStep const out = r.advance();
    std::vector<MatchEventKind> const k = kinds(out.events);
    auto const round_end = std::find(k.begin(), k.end(), MatchEventKind::k_round_end);
    auto const map_end = std::find(k.begin(), k.end(), MatchEventKind::k_map_end);
    ASSERT_NE(round_end, k.end());
    ASSERT_NE(map_end, k.end());
    EXPECT_LT(round_end, map_end);
    EXPECT_EQ(std::count(k.begin(), k.end(), MatchEventKind::k_match_end), 0);
    MatchEventData const re = *firstOf(out.events, MatchEventKind::k_round_end);
    EXPECT_EQ(re.subject_agent, 0u);
    EXPECT_EQ(re.winner_team, 0);
    EXPECT_EQ(out.next.team_scores, prev.team_scores);
    EXPECT_EQ(out.next.round_index, prev.round_index + 1);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_TRUE(out.next.map_over);
    EXPECT_EQ(out.next.map_winner, 1u);
    EXPECT_EQ(firstOf(out.events, MatchEventKind::k_map_end)->subject_agent, 1u);
}

TEST(StepMatchTest, TheMapClockDoesNotEndTheMapEarly) {
    LiveRound r(duelMapRules(0, 10), {1, 2});
    winRound(r, 1, 2);
    playToNextSet(r);
    r.now = oneTickBefore(oneTickBefore(atSeconds(10)));
    MatchStep const out = r.advance();
    EXPECT_FALSE(out.next.map_over);
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
}

TEST(StepMatchTest, TheMapClockDuringWarmupEndsTheMapIntoIntermission) {
    ModeRules rules = duelMapRules(0, 10);
    rules.warmup_s = 3;
    LiveRound r(rules, {1, 2});
    winRound(r, 1, 2);
    r.now = atNs(toNanos(r.now) + rules.intermission_s * k_second_ns);
    r.match = step(r.match, {}, r.map, r.world()).next;
    ASSERT_EQ(r.match.phase, MatchPhase::k_warmup);
    r.now = atSeconds(10);
    MatchStep const out = step(r.match, {}, r.map, r.world());
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.phase_start_tick, r.now);
    EXPECT_TRUE(out.next.map_over);
    EXPECT_EQ(out.next.map_winner, 1u);
    EXPECT_TRUE(firstOf(out.events, MatchEventKind::k_map_end).has_value());
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_round_start).has_value());
}

TEST(StepMatchTest, TheMapClockDuringIntermissionEndsTheMapAndRestartsTheIntermission) {
    ModeRules rules = duelMapRules(0, 6);
    rules.intermission_s = 100;
    LiveRound r(rules, {1, 2});
    winRound(r, 1, 2);
    ASSERT_EQ(r.match.phase, MatchPhase::k_intermission);
    r.now = atSeconds(6);
    MatchStep const out = step(r.match, {}, r.map, r.world());
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(out.next.phase_start_tick, r.now);
    EXPECT_TRUE(out.next.map_over);
    EXPECT_EQ(out.next.map_winner, 1u);
    EXPECT_TRUE(firstOf(out.events, MatchEventKind::k_map_end).has_value());
}

TEST(StepMatchTest, TheMapClockOnAPlayOutSetsMapDecidingAndPlaysOn) {
    LiveRound r(duelMapRules(0, 6), {1, 2});
    r.now = oneTickBefore(atSeconds(6));
    MatchStep const out = r.advance();  // nobody has a set: both duelists lead
    EXPECT_TRUE(out.next.map_deciding);
    EXPECT_FALSE(out.next.map_over);
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    r.match = out.next;
    MatchStep const decided = winRound(r, 2, 1);
    EXPECT_TRUE(decided.next.map_over);
    EXPECT_EQ(decided.next.map_winner, 2u);
}

TEST(StepMatchTest, TheIntermissionAfterAMapEndResetsTheMap) {
    LiveRound r(duelMapRules(1, 0), {1, 2});
    winRound(r, 1, 2);
    ASSERT_TRUE(r.match.map_over);
    r.now = atNs(toNanos(r.now) + r.match.rules.intermission_s * k_second_ns);
    MatchStep const out = step(r.match, {}, r.map, r.world());
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.map_start_tick, r.now);
    EXPECT_EQ(out.next.matches_played, 0u);
    EXPECT_TRUE(out.next.match_wins.empty());
    EXPECT_FALSE(out.next.map_over);
    EXPECT_FALSE(out.next.map_deciding);
    EXPECT_EQ(out.next.map_winner, std::nullopt);
}

TEST(StepMatchTest, ZeroMatchLimitAndZeroMapClockRunNoMapLevel) {
    LiveRound r(duelMapRules(0, 0), {1, 2});
    for (int set = 0; set < 3; ++set) {
        MatchStep const out = winRound(r, 1, 2);
        EXPECT_FALSE(out.next.map_over);
        EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_map_end).has_value());
        playToNextSet(r);
    }
    EXPECT_EQ(r.match.matches_played, 0u) << "with both 0 nothing of the map level happens";
}

TEST(StepMatchTest, AZeroMatchLimitLeavesOnlyTheMapClock) {
    LiveRound r(duelMapRules(0, 1000), {1, 2});
    for (int set = 0; set < 3; ++set) {
        EXPECT_FALSE(winRound(r, 1, 2).next.map_over);
        playToNextSet(r);
    }
    EXPECT_EQ(r.match.matches_played, 3u);
    EXPECT_EQ(r.match.match_wins.at(1), 3u);
}

TEST(StepMatchTest, AZeroMapClockNeverEndsTheMap) {
    LiveRound r(duelMapRules(5, 0), {1, 2});
    winRound(r, 1, 2);
    playToNextSet(r);
    r.now = atSeconds(100000);
    MatchStep const out = r.advance();
    EXPECT_FALSE(out.next.map_over);
    EXPECT_FALSE(out.next.map_deciding);
}

// ============================================================================
// mapVerdict
// ============================================================================

MatchState ladderWithWins(std::vector<std::uint64_t> const& ladder,
                          std::map<std::uint64_t, std::uint32_t> wins) {
    GameMap const map = flatFloor();
    MatchState m = roundBasedWithLadder(duelRules(), ladder, map, worldAt(atSeconds(0)));
    m.match_wins = std::move(wins);
    return m;
}

TEST(MapVerdictTest, ASoleLeaderWins) {
    MapVerdict const v = mapVerdict(ladderWithWins({1, 2, 3}, {{3, 2}, {1, 1}}));
    EXPECT_FALSE(v.play_out);
    EXPECT_EQ(v.winner, 3u);
}

TEST(MapVerdictTest, TwoLeadingDuelistsPlayOut) {
    EXPECT_TRUE(mapVerdict(ladderWithWins({1, 2, 3}, {{1, 2}, {2, 2}, {3, 1}})).play_out);
}

TEST(MapVerdictTest, ALeaderWaitingOnTheLadderLosesToTheHigherLadderPlace) {
    MapVerdict const v = mapVerdict(ladderWithWins({1, 2, 3}, {{3, 2}, {2, 2}}));
    EXPECT_FALSE(v.play_out);
    EXPECT_EQ(v.winner, 2u);
}

TEST(MapVerdictTest, ALeaderWhoLeftTheLadderRanksAfterEveryEntrant) {
    MapVerdict const v = mapVerdict(ladderWithWins({1, 2, 3}, {{3, 1}, {7, 1}, {4, 1}}));
    EXPECT_FALSE(v.play_out);
    EXPECT_EQ(v.winner, 3u);
    MapVerdict const gone = mapVerdict(ladderWithWins({1, 2}, {{9, 1}, {7, 1}}));
    EXPECT_FALSE(gone.play_out);
    EXPECT_EQ(gone.winner, 7u) << "among absent leaders the lower agent id ranks first";
}

TEST(MapVerdictTest, NoWinsGoesToTheLadderFrontOrPlaysOutBetweenTheTwoDuelists) {
    MapVerdict const three = mapVerdict(ladderWithWins({4, 2, 3}, {}));
    EXPECT_FALSE(three.play_out);
    EXPECT_EQ(three.winner, 4u);
    EXPECT_TRUE(mapVerdict(ladderWithWins({4, 2}, {})).play_out);
}

TEST(MapVerdictTest, NoCandidatesHasNoWinner) {
    MapVerdict const v = mapVerdict(ladderWithWins({}, {}));
    EXPECT_FALSE(v.play_out);
    EXPECT_EQ(v.winner, std::nullopt);
}

// ============================================================================
// applyMatchAction: Forfeit
// ============================================================================

MatchState duelWarmup(std::vector<std::uint64_t> const& ladder) {
    ModeRules rules = duelRules();
    rules.warmup_s = 100;
    return roundBasedWithLadder(rules, ladder, flatFloor(), worldAt(atSeconds(0)));
}

void expectRefused(MatchStep const& out, MatchState const& prev) {
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, prev);
    EXPECT_TRUE(out.edits.empty());
}

TEST(ApplyMatchActionTest, EitherDuelistMayForfeitInWarmupAndGoesToTheBack) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    for (std::uint64_t const forfeiter : {1, 2}) {
        MatchState const warm = duelWarmup({1, 2, 3});
        MatchStep const out = act(warm, Forfeit{forfeiter}, map, world);
        EXPECT_TRUE(out.accepted);
        ASSERT_EQ(out.next.queue.size(), warm.queue.size());
        EXPECT_EQ(out.next.queue.back(), forfeiter);
    }
}

TEST(ApplyMatchActionTest, TheNextWarmupStepSpectatesTheForfeiterAndAnnouncesTheNewcomer) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState const forfeited = act(duelWarmup({1, 2, 3}), Forfeit{1}, map, world).next;
    MatchStep const out = step(forfeited, {}, map, world);
    EXPECT_EQ(teamOf(out.next, 1), k_spectator_team);
    EXPECT_NE(teamOf(out.next, 3), k_spectator_team);
    EXPECT_NE(teamOf(out.next, 3), 0);
    bool newcomer_announced = false;
    for (MatchEventData const& e : out.events) {
        if (e.kind == MatchEventKind::k_up_next && e.subject_agent == 3) newcomer_announced = true;
    }
    EXPECT_TRUE(newcomer_announced);
}

TEST(ApplyMatchActionTest, ADuelistWithNobodyWaitingCannotForfeit) {
    MatchState const warm = duelWarmup({1, 2});
    expectRefused(act(warm, Forfeit{1}, flatFloor(), worldAt(atSeconds(0))), warm);
}

TEST(ApplyMatchActionTest, AWaitingEntrantCannotForfeit) {
    MatchState const warm = duelWarmup({1, 2, 3});
    expectRefused(act(warm, Forfeit{3}, flatFloor(), worldAt(atSeconds(0))), warm);
}

TEST(ApplyMatchActionTest, ForfeitIsRefusedInLiveAndInIntermission) {
    LiveRound r(duelRules(), {1, 2, 3});
    expectRefused(act(r.match, Forfeit{1}, r.map, r.world()), r.match);
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    expectRefused(act(ended.next, Forfeit{1}, r.map, r.world()), ended.next);
}

TEST(ApplyMatchActionTest, ForfeitIsRefusedInAContinuousMode) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    ModeRules rules = teamLivesRules();
    rules.warmup_s = 100;
    MatchState m = withRules(rules, map, world);
    m = act(m, JoinQueue{1}, map, world).next;
    m = act(m, JoinQueue{2}, map, world).next;
    expectRefused(act(m, Forfeit{1}, map, world), m);
}

// ============================================================================
// phaseEndsNs: the map clock
// ============================================================================

TEST(PhaseEndsNsTest, ADuelLiveRoundWithoutARoundClockShowsTheMapClock) {
    LiveRound r(duelMapRules(0, 10), {1, 2});
    EXPECT_EQ(phaseEndsNs(r.match, atSeconds(2)), toNanos(atSeconds(10)));
    EXPECT_EQ(phaseEndsNs(r.match, atSeconds(20)), toNanos(atSeconds(20)));
}

TEST(PhaseEndsNsTest, APlayOutMapShowsNoClock) {
    LiveRound r(duelMapRules(0, 3), {1, 2});
    r.now = oneTickBefore(atSeconds(3));
    MatchState const deciding = r.advance().next;
    ASSERT_TRUE(deciding.map_deciding);
    EXPECT_EQ(phaseEndsNs(deciding, atSeconds(4)), 0);
}

TEST(PhaseEndsNsTest, ARoundClockWinsOverTheMapClock) {
    ModeRules rules = duelMapRules(0, 100);
    rules.time_limit_s = 3;
    LiveRound r(rules, {1, 2});
    EXPECT_EQ(phaseEndsNs(r.match, r.now), toNanos(r.match.phase_start_tick) + 3 * k_second_ns);
}

// ============================================================================
// Ready state: readyCounts, SetReady, ForceReady, readyTally, readyPassed
// ============================================================================

ModeRules readyTeamRules() {
    ModeRules r = teamKillsRules();
    r.warmup_s = 100;  // the warmup does not end inside these tests
    return r;
}

// `rules` in warmup with each (id, team) recorded (team 0 records nothing) and joined to the
// ladder in order.
MatchState readyWarmup(ModeRules const& rules,
                       std::vector<std::pair<std::uint64_t, std::uint8_t>> const& entrants) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0));
    MatchState m = recordTeams(withRules(rules, map, world), entrants, map, world);
    for (auto const& [id, team] : entrants) m = act(m, JoinQueue{id}, map, world).next;
    return m;
}

MatchStep actReady(MatchState const& m, MatchAction const& action) {
    return act(m, action, flatFloor(), worldAt(atSeconds(0)));
}

MatchState readyAll(MatchState m, std::vector<std::uint64_t> const& ids) {
    for (std::uint64_t const id : ids) m = actReady(m, SetReady{id, true}).next;
    return m;
}

TEST(ReadyCountsTest, ALadderEntrantOnANumberedTeamCounts) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 1}, {2, 2}});
    EXPECT_TRUE(readyCounts(m, 1));
    EXPECT_TRUE(readyCounts(m, 2));
}

TEST(ReadyCountsTest, ALadderEntrantInATeamlessModeCountsOnTeamZero) {
    ModeRules rules = readyTeamRules();
    rules.team_count = 0;
    MatchState const m = readyWarmup(rules, {{1, 0}});
    EXPECT_TRUE(readyCounts(m, 1));
}

TEST(ReadyCountsTest, ASpectatingLadderEntrantDoesNotCount) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, k_spectator_team}});
    EXPECT_FALSE(readyCounts(m, 1));
}

TEST(ReadyCountsTest, AnEntrantWithoutATeamRecordInATeamModeDoesNotCount) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 0}});
    ASSERT_EQ(teamOf(m, 1), 0);
    EXPECT_FALSE(readyCounts(m, 1));
}

TEST(ReadyCountsTest, ABotOnATeamButNotOnTheLadderDoesNotCount) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(7, 1)});
    MatchState const m = recordTeams(withRules(readyTeamRules(), map, world), {{7, 1}}, map, world);
    EXPECT_FALSE(readyCounts(m, 7));
}

TEST(SetReadyTest, AcceptedInWarmupForACountingHumanAndRoundTripsThroughIsReady) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 1}});
    EXPECT_FALSE(isReady(m, 1));
    MatchStep const out = actReady(m, SetReady{1, true});
    EXPECT_TRUE(out.accepted);
    EXPECT_TRUE(isReady(out.next, 1));
    EXPECT_TRUE(out.events.empty());
    EXPECT_TRUE(out.edits.empty());
    MatchStep const back = actReady(out.next, SetReady{1, false});
    EXPECT_TRUE(back.accepted);
    EXPECT_FALSE(isReady(back.next, 1));
}

TEST(SetReadyTest, ReadyTwiceGivesOneEntry) {
    MatchState const once = readyAll(readyWarmup(readyTeamRules(), {{1, 1}}), {1});
    MatchStep const twice = actReady(once, SetReady{1, true});
    EXPECT_TRUE(twice.accepted);
    EXPECT_EQ(std::count(twice.next.ready.begin(), twice.next.ready.end(), 1u), 1);
}

TEST(SetReadyTest, NotReadyOfAnAgentThatIsNotReadyIsAcceptedAndChangesNothing) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 1}});
    MatchStep const out = actReady(m, SetReady{1, false});
    EXPECT_TRUE(out.accepted);
    EXPECT_EQ(out.next, m);
}

TEST(SetReadyTest, RefusedForANonCountingAgent) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 1}, {2, k_spectator_team}, {3, 0}});
    for (std::uint64_t const id : {2u, 3u, 99u}) {
        MatchStep const out = actReady(m, SetReady{id, true});
        EXPECT_FALSE(out.accepted) << id;
        EXPECT_EQ(out.next, m) << id;
    }
}

TEST(SetReadyTest, RefusedInLiveAndInIntermission) {
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState live = liveContinuous(rules, map, world);
    live = act(live, JoinQueue{1}, map, world).next;
    ASSERT_TRUE(readyCounts(live, 1));
    MatchStep const in_live = act(live, SetReady{1, true}, map, world);
    EXPECT_FALSE(in_live.accepted);
    EXPECT_EQ(in_live.next, live);
    MatchState const ended =
        step(live, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    ASSERT_EQ(ended.phase, MatchPhase::k_intermission);
    MatchStep const in_intermission = act(ended, SetReady{1, true}, map, world);
    EXPECT_FALSE(in_intermission.accepted);
    EXPECT_EQ(in_intermission.next, ended);
}

TEST(ForceReadyTest, AcceptedInWarmupAndRefusedInLive) {
    MatchState const warm = readyWarmup(readyTeamRules(), {{1, 1}});
    MatchStep const forced = actReady(warm, ForceReady{});
    EXPECT_TRUE(forced.accepted);
    EXPECT_TRUE(forced.next.ready_forced);

    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const live = liveContinuous(teamKillsRules(), map, world);
    MatchStep const refused = act(live, ForceReady{}, map, world);
    EXPECT_FALSE(refused.accepted);
    EXPECT_EQ(refused.next, live);
}

// One team of `humans` counting humans of whom the first `ready` declared ready.
MatchState oneReadyTeam(std::uint32_t humans, std::uint32_t ready) {
    std::vector<std::pair<std::uint64_t, std::uint8_t>> entrants;
    std::vector<std::uint64_t> ready_ids;
    for (std::uint64_t id = 1; id <= humans; ++id) {
        entrants.emplace_back(id, 1);
        if (id <= ready) ready_ids.push_back(id);
    }
    return readyAll(readyWarmup(readyTeamRules(), entrants), ready_ids);
}

TEST(ReadyTallyTest, ATeamPassesOnAStrictMajority) {
    struct Case {
        std::uint32_t humans, ready;
        bool passed;
    };
    for (Case const c : {Case{1, 0, false}, Case{1, 1, true}, Case{2, 1, false}, Case{2, 2, true},
                         Case{3, 2, true}, Case{4, 2, false}}) {
        MatchState const m = oneReadyTeam(c.humans, c.ready);
        EXPECT_EQ(readyTally(m), (std::vector<ReadyTally>{{1, c.humans, c.ready}}))
            << c.humans << "/" << c.ready;
        EXPECT_EQ(readyPassed(m), c.passed) << c.humans << "/" << c.ready;
    }
}

TEST(ReadyTallyTest, OneTeamShortFailsTheWholeWarmup) {
    MatchState const m = readyAll(readyWarmup(readyTeamRules(), {{1, 1}, {2, 2}, {3, 2}}), {1, 2});
    EXPECT_EQ(readyTally(m), (std::vector<ReadyTally>{{1, 1, 1}, {2, 2, 1}}));
    EXPECT_FALSE(readyPassed(m));
    EXPECT_TRUE(readyPassed(readyAll(m, {3})));
}

TEST(ReadyTallyTest, FourTeamsEachNeedTheirOwnMajority) {
    ModeRules rules = readyTeamRules();
    rules.team_count = 4;
    MatchState const m =
        readyAll(readyWarmup(rules, {{1, 4}, {2, 3}, {3, 2}, {4, 1}, {5, 4}}), {1, 2, 3, 4});
    EXPECT_EQ(readyTally(m), (std::vector<ReadyTally>{{1, 1, 1}, {2, 1, 1}, {3, 1, 1}, {4, 2, 1}}));
    EXPECT_FALSE(readyPassed(m));
    EXPECT_TRUE(readyPassed(readyAll(m, {5})));
}

TEST(ReadyTallyTest, RowsAscendByTeamId) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 2}, {2, 1}});
    std::vector<ReadyTally> const rows = readyTally(m);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].team_id, 1);
    EXPECT_EQ(rows[1].team_id, 2);
}

TEST(ReadyTallyTest, ATeamOfOnlyBotsHasNoRow) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), {body(7, 2)});
    MatchState m = readyWarmup(readyTeamRules(), {{1, 1}});
    m = act(m, RecordTeam{7, 2}, map, world).next;
    EXPECT_EQ(readyTally(m), (std::vector<ReadyTally>{{1, 1, 0}}));
}

TEST(ReadyTallyTest, NoHumansGivesAnEmptyTallyThatPasses) {
    MatchState const m = readyWarmup(readyTeamRules(), {});
    EXPECT_TRUE(readyTally(m).empty());
    EXPECT_TRUE(readyPassed(m));
}

TEST(ReadyTallyTest, ATeamlessModeTalliesTeamZeroOnly) {
    ModeRules rules = readyTeamRules();
    rules.team_count = 0;
    MatchState const m = readyAll(readyWarmup(rules, {{1, 0}, {2, 0}}), {1});
    EXPECT_EQ(readyTally(m), (std::vector<ReadyTally>{{0, 2, 1}}));
}

TEST(ReadyTallyTest, ForcedPassesWhateverTheTally) {
    MatchState const m = readyWarmup(readyTeamRules(), {{1, 1}, {2, 2}});
    ASSERT_FALSE(readyPassed(m));
    EXPECT_TRUE(readyPassed(actReady(m, ForceReady{}).next));
}

TEST(ReadyClearingTest, SetModeRulesInWarmupClearsTheReadySet) {
    MatchState m = readyAll(readyWarmup(readyTeamRules(), {{1, 1}}), {1});
    m = actReady(m, ForceReady{}).next;
    MatchState const out = actReady(m, SetModeRules{readyTeamRules()}).next;
    EXPECT_TRUE(out.ready.empty());
    EXPECT_FALSE(out.ready_forced);
}

TEST(ReadyClearingTest, AFullMatchEndsBackInWarmupWithNothingReady) {
    ModeRules rules = teamKillsRules();
    rules.score_limit = 1;
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState m = readyWarmup(rules, {{1, 1}, {2, 2}});
    m = act(m, SetReady{1, true}, map, world).next;
    m = act(m, ForceReady{}, map, world).next;
    ASSERT_TRUE(isReady(m, 1));
    m = step(m, {}, map, world).next;
    world.tick = readyLiveTick(rules);
    m = step(m, {}, map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_live);
    m = step(m, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_intermission);
    world.tick = atNs(toNanos(world.tick) + rules.intermission_s * k_second_ns);
    m = step(m, {}, map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(m.ready.empty());
    EXPECT_FALSE(m.ready_forced);
}

TEST(ReadyClearingTest, LeaveQueueAndAssignSpectatorEraseTheEntry) {
    MatchState const m = readyAll(readyWarmup(readyTeamRules(), {{1, 1}, {2, 2}}), {1, 2});
    EXPECT_FALSE(isReady(actReady(m, LeaveQueue{1}).next, 1));
    EXPECT_FALSE(isReady(actReady(m, AssignSpectator{2}).next, 2));
}

TEST(ReadyClearingTest, ATeamChangeKeepsTheEntryWhichCountsOnTheNewTeam) {
    MatchState const m = readyAll(readyWarmup(readyTeamRules(), {{1, 1}, {2, 2}}), {1});
    MatchStep const moved = actReady(m, AssignTeam{1, 2});
    ASSERT_TRUE(moved.accepted);
    EXPECT_TRUE(isReady(moved.next, 1));
    EXPECT_EQ(readyTally(moved.next), (std::vector<ReadyTally>{{2, 2, 1}}));
}

// ============================================================================
// stepMatch: the warmup's ready countdown
// ============================================================================

std::vector<PlayerState> twoBodies() { return {body(1, 1), body(2, 2)}; }

// `rules` in warmup at t = 0 with humans 1 (team 1) and 2 (team 2) on the ladder, both counting.
// Round-based rules slot them as the duelists, so the warmup promotion changes nothing.
MatchState humansWarmup(ModeRules const& rules) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), twoBodies());
    if (rules.life == LifeKind::k_round_based)
        return roundBasedWithLadder(rules, {1, 2}, map, world);
    MatchState m = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    for (std::uint64_t const id : {1u, 2u}) m = act(m, JoinQueue{id}, map, world).next;
    return m;
}

ModeRules tdmWarmup(std::int32_t warmup_s) {
    ModeRules r = teamKillsRules();
    r.warmup_s = warmup_s;
    return r;
}

ModeRules duelWarmup(std::int32_t warmup_s) {
    ModeRules r = duelRules();
    r.warmup_s = warmup_s;
    return r;
}

struct CountdownCall {
    std::int64_t at_ns;
    MatchEventData event;
};

// What stepping every physics tick in [from, until] showed: each k_countdown with its tick, the
// first live tick and that step's events, and the last state.
struct Timeline {
    std::vector<CountdownCall> countdowns;
    std::optional<std::int64_t> live_ns;
    std::vector<MatchEventData> live_events;
    MatchState last;
};

Timeline runTicks(MatchState m, GameMap const& map, std::vector<PlayerState> const& bodies,
                  TickPoint from, TickPoint until) {
    Timeline out;
    for (std::int64_t ns = toNanos(from); ns <= toNanos(until); ns += k_physics_tick_ns) {
        MatchStep const s = step(m, {}, map, worldAt(atNs(ns), bodies));
        for (MatchEventData const& e : s.events) {
            if (e.kind == MatchEventKind::k_countdown) out.countdowns.push_back({ns, e});
        }
        m = s.next;
        if (m.phase == MatchPhase::k_live) {
            out.live_ns = ns;
            out.live_events = s.events;
            break;
        }
    }
    out.last = m;
    return out;
}

std::vector<std::int32_t> values(std::vector<CountdownCall> const& calls) {
    std::vector<std::int32_t> out;
    for (CountdownCall const& c : calls) out.push_back(c.event.value);
    return out;
}

std::int64_t secondsNs(std::int64_t s) { return s * k_second_ns; }

// Forces `m` ready at `ready_s` and steps every tick from there; the steps before only advance
// the clock, so the warmup is stepped once at 0 and once a tick before `ready_s`.
Timeline readyAt(MatchState m, std::int64_t ready_s, std::int64_t until_s) {
    GameMap const map = flatFloor();
    m = step(m, {}, map, worldAt(atSeconds(0), twoBodies())).next;
    if (ready_s > 0)
        m = step(m, {}, map, worldAt(oneTickBefore(atSeconds(ready_s)), twoBodies())).next;
    EXPECT_EQ(m.phase, MatchPhase::k_warmup);
    m = act(m, ForceReady{}, map, worldAt(atSeconds(ready_s), twoBodies())).next;
    return runTicks(m, map, twoBodies(), atSeconds(ready_s), atSeconds(until_s));
}

TEST(ReadyCountdownTest, CountingHumansNotReadyKeepTheWarmupPastItsDuration) {
    GameMap const map = flatFloor();
    MatchState m = humansWarmup(tdmWarmup(5));
    ASSERT_FALSE(readyPassed(m));
    for (std::int64_t const s : {0, 5, 6, 60, 600}) {
        MatchStep const out = step(m, {}, map, worldAt(atSeconds(s), twoBodies()));
        EXPECT_EQ(out.next.phase, MatchPhase::k_warmup) << s;
        EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_countdown).has_value()) << s;
        EXPECT_EQ(out.next.countdown_left, 0) << s;
        EXPECT_EQ(phaseEndsNs(out.next, atSeconds(s)), 0) << "no clock while waiting, " << s;
        m = out.next;
    }
}

TEST(ReadyCountdownTest, WithoutCountingHumansTheWarmupEndsOnItsClockWithNoCountdown) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bots = {body(7, 1), body(8, 2)};
    WorldState const world = worldAt(atSeconds(0), bots);
    MatchState const m =
        recordTeams(withRules(tdmWarmup(5), map, world), {{7, 1}, {8, 2}}, map, world);
    ASSERT_TRUE(readyTally(m).empty());
    EXPECT_EQ(phaseEndsNs(m, atSeconds(0)), secondsNs(5)) << "the warmup clock runs";
    Timeline const t = runTicks(m, map, bots, atSeconds(0), atSeconds(10));
    EXPECT_TRUE(t.countdowns.empty());
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(5));
}

TEST(ReadyCountdownTest, ReadyByMajorityFromTheStartCountsDownInsideTheWarmup) {
    GameMap const map = flatFloor();
    std::int64_t const warmup = k_ready_countdown_s + 2;
    MatchState m = humansWarmup(tdmWarmup(static_cast<std::int32_t>(warmup)));
    WorldState const world = worldAt(atSeconds(0), twoBodies());
    m = act(m, SetReady{1, true}, map, world).next;
    m = act(m, SetReady{2, true}, map, world).next;
    ASSERT_TRUE(readyPassed(m));
    ASSERT_FALSE(m.ready_forced);

    Timeline const t = runTicks(m, map, twoBodies(), atSeconds(0), atSeconds(warmup + 5));
    std::int64_t const start = secondsNs(warmup - k_ready_countdown_s);
    ASSERT_EQ(t.countdowns.size(), static_cast<std::size_t>(k_ready_countdown_s) + 1);
    for (std::int32_t i = 0; i <= k_ready_countdown_s; ++i) {
        EXPECT_EQ(t.countdowns[i].event.value, k_ready_countdown_s - i) << i;
        EXPECT_EQ(t.countdowns[i].at_ns, start + secondsNs(i)) << i;
    }
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(warmup));
}

TEST(ReadyCountdownTest, EveryCountdownEventCarriesOnlyItsValueAndTheRoundIndex) {
    Timeline const t = readyAt(humansWarmup(tdmWarmup(0)), 2, 10);
    ASSERT_FALSE(t.countdowns.empty());
    for (CountdownCall const& c : t.countdowns) {
        EXPECT_EQ(c.event.round_index, t.last.round_index);
        EXPECT_EQ(c.event.subject_agent, 0u);
        EXPECT_EQ(c.event.other_agent, 0u);
        EXPECT_EQ(c.event.winner_team, 0);
        EXPECT_EQ(c.event.detail, 0);
    }
}

TEST(ReadyCountdownTest, AZeroWarmupForcedReadyLaterCountsDownFromTheReadyTick) {
    std::int64_t const ready = 7;
    Timeline const t = readyAt(humansWarmup(tdmWarmup(0)), ready, 20);
    ASSERT_EQ(t.countdowns.size(), static_cast<std::size_t>(k_ready_countdown_s) + 1);
    for (std::int32_t i = 0; i <= k_ready_countdown_s; ++i) {
        EXPECT_EQ(t.countdowns[i].event.value, k_ready_countdown_s - i) << i;
        EXPECT_EQ(t.countdowns[i].at_ns, secondsNs(ready + i)) << i;
    }
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(ready + k_ready_countdown_s));
}

TEST(ReadyCountdownTest, TheWarmupLastsTheLongerOfItsDurationAndReadyPlusTheCountdown) {
    struct Case {
        std::int64_t warmup_s, ready_s;
    };
    std::int64_t const c = k_ready_countdown_s;
    for (Case const k :
         {Case{0, 0}, Case{0, 4}, Case{c, 0}, Case{c, 1}, Case{c + 2, 0}, Case{c + 2, 1},
          Case{c + 2, 2} /* exactly warmup - countdown */, Case{c + 2, 3}, Case{c + 2, 20}}) {
        Timeline const t = readyAt(humansWarmup(tdmWarmup(static_cast<std::int32_t>(k.warmup_s))),
                                   k.ready_s, k.warmup_s + k.ready_s + c + 5);
        ASSERT_TRUE(t.live_ns.has_value()) << k.warmup_s << "/" << k.ready_s;
        EXPECT_EQ(*t.live_ns, secondsNs(std::max(k.warmup_s, k.ready_s + c)))
            << k.warmup_s << "/" << k.ready_s;
        EXPECT_EQ(values(t.countdowns).front(), k_ready_countdown_s)
            << k.warmup_s << "/" << k.ready_s;
        EXPECT_EQ(t.countdowns.front().at_ns, *t.live_ns - secondsNs(c))
            << "the countdown always runs its full length, " << k.warmup_s << "/" << k.ready_s;
    }
}

TEST(ReadyCountdownTest, EachSecondIsAnnouncedOnceOnItsExactTick) {
    std::int64_t const ready = 4;
    Timeline const t = readyAt(humansWarmup(tdmWarmup(0)), ready, 20);
    std::vector<std::int32_t> expected;
    for (std::int32_t n = k_ready_countdown_s; n >= 0; --n) expected.push_back(n);
    EXPECT_EQ(values(t.countdowns), expected) << "no value twice, none skipped";
    // Stepped every tick: the tick before each whole second announced nothing new.
    for (std::size_t i = 1; i < t.countdowns.size(); ++i) {
        EXPECT_EQ(t.countdowns[i].at_ns - t.countdowns[i - 1].at_ns, k_second_ns) << i;
    }
}

TEST(ReadyCountdownTest, TheCountdownStateRoundTripsThroughTheMatch) {
    GameMap const map = flatFloor();
    MatchState m =
        act(humansWarmup(tdmWarmup(0)), ForceReady{}, map, worldAt(atSeconds(1), twoBodies())).next;
    EXPECT_EQ(m.countdown_left, 0) << "not started before a step";
    MatchStep const started = step(m, {}, map, worldAt(atSeconds(1), twoBodies()));
    EXPECT_EQ(started.next.countdown_left, k_ready_countdown_s);
    EXPECT_EQ(started.next.countdown_start_tick, atSeconds(1));
    MatchStep const two = step(started.next, {}, map, worldAt(atSeconds(2), twoBodies()));
    EXPECT_EQ(two.next.countdown_left, k_ready_countdown_s - 1);
    EXPECT_EQ(two.next.countdown_start_tick, atSeconds(1));
    MatchStep const live =
        step(two.next, {}, map, worldAt(atSeconds(1 + k_ready_countdown_s), twoBodies()));
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_EQ(live.next.countdown_left, 0);
}

TEST(ReadyCountdownTest, PhaseEndsNsShowsTheCountdownsEnd) {
    GameMap const map = flatFloor();
    std::int64_t const warmup = k_ready_countdown_s + 2;
    MatchState m = act(humansWarmup(tdmWarmup(static_cast<std::int32_t>(warmup))), ForceReady{},
                       map, worldAt(atSeconds(0), twoBodies()))
                       .next;
    std::int64_t const start_s = warmup - k_ready_countdown_s;
    m = step(m, {}, map, worldAt(atSeconds(start_s), twoBodies())).next;
    ASSERT_GT(m.countdown_left, 0);
    std::int64_t const end = secondsNs(warmup);
    EXPECT_EQ(phaseEndsNs(m, atSeconds(start_s)), end);
    m = step(m, {}, map, worldAt(atSeconds(start_s + 1), twoBodies())).next;
    EXPECT_EQ(phaseEndsNs(m, atSeconds(start_s + 1)), end);
    EXPECT_GE(phaseEndsNs(m, atSeconds(warmup + 2)), secondsNs(warmup + 2)) << "never before now";
}

TEST(ReadyCountdownTest, ContinuousModesAnnounceZeroOnTheLiveStep) {
    for (ModeRules rules : {tdmWarmup(0), captureRules()}) {
        rules.warmup_s = 0;
        Timeline const t = readyAt(humansWarmup(rules), 1, 10);
        ASSERT_TRUE(t.live_ns.has_value()) << static_cast<int>(rules.kind);
        std::optional<MatchEventData> const zero =
            firstOf(t.live_events, MatchEventKind::k_countdown);
        ASSERT_TRUE(zero.has_value()) << static_cast<int>(rules.kind);
        EXPECT_EQ(zero->value, 0);
        EXPECT_FALSE(firstOf(t.live_events, MatchEventKind::k_round_start).has_value());
    }
}

TEST(ReadyCountdownTest, RoundBasedModesStartTheRoundInsteadOfAnnouncingZero) {
    Timeline const t = readyAt(humansWarmup(duelWarmup(0)), 1, 10);
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(1 + k_ready_countdown_s));
    EXPECT_TRUE(firstOf(t.live_events, MatchEventKind::k_round_start).has_value());
    EXPECT_FALSE(firstOf(t.live_events, MatchEventKind::k_countdown).has_value());
    std::vector<std::int32_t> expected;
    for (std::int32_t n = k_ready_countdown_s; n >= 1; --n) expected.push_back(n);
    EXPECT_EQ(values(t.countdowns), expected);
}

TEST(ReadyCountdownTest, UnreadyingDuringTheCountdownDoesNotStopIt) {
    GameMap const map = flatFloor();
    WorldState const world = worldAt(atSeconds(0), twoBodies());
    MatchState m = humansWarmup(tdmWarmup(0));
    m = act(m, SetReady{1, true}, map, world).next;
    m = act(m, SetReady{2, true}, map, world).next;
    m = step(m, {}, map, world).next;
    ASSERT_EQ(m.countdown_left, k_ready_countdown_s);
    WorldState const later = worldAt(atSeconds(1), twoBodies());
    m = act(m, SetReady{1, false}, map, later).next;
    m = act(m, SetReady{2, false}, map, later).next;
    ASSERT_FALSE(readyPassed(m));
    Timeline const t = runTicks(m, map, twoBodies(), atSeconds(1), atSeconds(10));
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(k_ready_countdown_s));
    EXPECT_EQ(values(t.countdowns).back(), 0);
}

TEST(ReadyCountdownTest, SetModeRulesDuringTheCountdownClearsItAndRestartsTheWarmup) {
    GameMap const map = flatFloor();
    MatchState m =
        act(humansWarmup(tdmWarmup(0)), ForceReady{}, map, worldAt(atSeconds(0), twoBodies())).next;
    m = step(m, {}, map, worldAt(atSeconds(0), twoBodies())).next;
    ASSERT_GT(m.countdown_left, 0);
    MatchStep const reset =
        act(m, SetModeRules{tdmWarmup(0)}, map, worldAt(atSeconds(1), twoBodies()));
    EXPECT_EQ(reset.next.countdown_left, 0);
    EXPECT_EQ(reset.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(reset.next.phase_start_tick, atSeconds(1));
    Timeline const t = runTicks(reset.next, map, twoBodies(), atSeconds(1), atSeconds(20));
    EXPECT_TRUE(t.countdowns.empty()) << "no further k_countdown";
    EXPECT_FALSE(t.live_ns.has_value()) << "nobody is ready in the restarted warmup";
}

TEST(ReadyCountdownTest, ADuelistWithoutABodyHoldsTheCountdownUntilItHasOne) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const one = {body(1, 1)};
    MatchState m =
        act(humansWarmup(duelWarmup(0)), ForceReady{}, map, worldAt(atSeconds(0), one)).next;
    Timeline const held = runTicks(m, map, one, atSeconds(0), atSeconds(8));
    EXPECT_TRUE(held.countdowns.empty());
    EXPECT_FALSE(held.live_ns.has_value());
    Timeline const t = runTicks(held.last, map, twoBodies(), atSeconds(10), atSeconds(20));
    ASSERT_FALSE(t.countdowns.empty());
    EXPECT_EQ(t.countdowns.front().at_ns, secondsNs(10));
    EXPECT_EQ(t.countdowns.front().event.value, k_ready_countdown_s);
    ASSERT_TRUE(t.live_ns.has_value());
    EXPECT_EQ(*t.live_ns, secondsNs(10 + k_ready_countdown_s));
}

TEST(ReadyCountdownTest, GatesFailingAtTheCountdownsEndDelayLiveWithoutFurtherEvents) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const one = {body(1, 1)};
    MatchState m =
        act(humansWarmup(duelWarmup(0)), ForceReady{}, map, worldAt(atSeconds(0), twoBodies()))
            .next;
    m = step(m, {}, map, worldAt(atSeconds(0), twoBodies())).next;
    ASSERT_EQ(m.countdown_left, k_ready_countdown_s);
    // Duelist 2 loses its body before the countdown ends and gets it back at 9 s.
    std::int64_t const end = secondsNs(k_ready_countdown_s);
    MatchState mid =
        runTicks(m, map, twoBodies(), oneTickAfter(atSeconds(0)), atNs(end - secondsNs(1) / 2))
            .last;
    for (std::int64_t ns = end - secondsNs(1) / 2 + k_physics_tick_ns; ns < secondsNs(9);
         ns += k_physics_tick_ns) {
        MatchStep const s = step(mid, {}, map, worldAt(atNs(ns), one));
        ASSERT_EQ(s.next.phase, MatchPhase::k_warmup) << ns;
        if (ns >= end) EXPECT_TRUE(s.events.empty()) << ns;
        mid = s.next;
    }
    MatchStep const live = step(mid, {}, map, worldAt(atSeconds(9), twoBodies()));
    EXPECT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_TRUE(firstOf(live.events, MatchEventKind::k_round_start).has_value());
    EXPECT_FALSE(firstOf(live.events, MatchEventKind::k_countdown).has_value());
}

TEST(ReadyCountdownTest, AFinishedMatchReturnsToAWarmupWithoutACountdown) {
    ModeRules rules = tdmWarmup(0);
    rules.score_limit = 1;
    GameMap const map = flatFloor();
    Timeline const t = readyAt(humansWarmup(rules), 0, 10);
    ASSERT_TRUE(t.live_ns.has_value());
    WorldState world = worldAt(atNs(*t.live_ns), twoBodies());
    MatchState m = step(t.last, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_intermission);
    world.tick = atNs(*t.live_ns + rules.intermission_s * k_second_ns);
    m = step(m, {}, map, world).next;
    ASSERT_EQ(m.phase, MatchPhase::k_warmup);
    EXPECT_EQ(m.countdown_left, 0);
    MatchStep const next =
        step(m, {}, map, worldAt(atNs(toNanos(world.tick) + k_second_ns), twoBodies()));
    EXPECT_EQ(next.next.phase, MatchPhase::k_warmup) << "a new ready is needed";
    EXPECT_FALSE(firstOf(next.events, MatchEventKind::k_countdown).has_value());
}

// ============================================================================
// stepMatch: going live resets the flags in every mode
// ============================================================================

TEST(StepMatchTest, ALaterRoundGoingLiveFromIntermissionDoesNotResetFlags) {
    LiveRound r(duelRules(), {1, 2});
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(ended.next.match_over);
    TickPoint const due = atNs(toNanos(r.now) + duelRules().intermission_s * k_second_ns);
    MatchStep const out = step(ended.next, {}, r.map, worldAt(due, {body(1, 1), body(2, 2)}));
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_FALSE(hasEdit(out.edits, ResetFlags{}));
}

// ============================================================================
// stepMatch: going live from warmup clears the deployables before resetting the flags
// ============================================================================

// Going live from warmup clears the deployables directly before ResetFlags and refills pouches
// after both.
void expectGoLiveClearsThenResetsThenRefills(std::vector<WorldEdit> const& edits) {
    auto const clear = findEdit(edits, ClearDeployables{});
    auto const reset = findEdit(edits, ResetFlags{});
    auto const refill = findEdit(edits, RefillPouches{});
    ASSERT_NE(clear, edits.end()) << "going live from warmup clears the deployables";
    ASSERT_NE(reset, edits.end());
    ASSERT_NE(refill, edits.end());
    EXPECT_EQ(clear + 1, reset) << "ClearDeployables directly before ResetFlags";
    EXPECT_LT(reset, refill);
    EXPECT_EQ(countEdits<ClearDeployables>(edits), 1u);
}

TEST(StepMatchGoLiveTest, ContinuousTeamModesGoingLiveClearDeployablesDirectlyBeforeResetFlags) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    for (ModeRules rules : {teamKillsRules(), captureRules()}) {
        SCOPED_TRACE(static_cast<int>(rules.scoring));
        rules.warmup_s = 1;
        MatchState const warm = recordTeams(withRules(rules, map, worldAt(atSeconds(0), bodies)),
                                            {{1, 1}, {2, 2}}, map, worldAt(atSeconds(0), bodies));
        MatchStep const live = readyThroughCountdown(warm, map, bodies);
        ASSERT_EQ(live.next.phase, MatchPhase::k_live);
        expectGoLiveClearsThenResetsThenRefills(live.edits);
    }
}

TEST(StepMatchGoLiveTest, FfaGoingLiveClearsDeployablesDirectlyBeforeResetFlags) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 0), body(2, 0), body(3, 0)};
    ModeRules rules = teamlessKillsRules(5);
    rules.warmup_s = 1;
    MatchState const warm = withRules(rules, map, worldAt(atSeconds(0), bodies));
    MatchStep const live = readyThroughCountdown(warm, map, bodies);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    expectGoLiveClearsThenResetsThenRefills(live.edits);
}

TEST(StepMatchGoLiveTest, RoundBasedDuelGoingLiveClearsDeployablesDirectlyBeforeResetFlags) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState const warm =
        roundBasedWithLadder(duelRules(), {1, 2}, map, worldAt(atSeconds(0), bodies));
    MatchStep const live = readyThroughCountdown(warm, map, bodies);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    expectGoLiveClearsThenResetsThenRefills(live.edits);
}

TEST(StepMatchGoLiveTest, SliceWarsGoingLiveWithADefendedFrontClearsBeforeAddingTheProtector) {
    // A valid layout's warmup always sits at the undefended initial front, so the warmup is
    // composed at team 1's end zone directly.
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    MatchState warm =
        roundBasedWithLadder(sliceWarsRules(), {1, 2}, map, worldAt(atSeconds(0), bodies));
    warm.zone_owners = sliceWarsZoneOwners(map.zones.size(), 0);
    ASSERT_TRUE(sliceWarsFront(warm).has_value());
    std::uint8_t const front = *sliceWarsFront(warm);
    ASSERT_TRUE(sliceWarsDefendingTeam(front, map.zones.size()).has_value())
        << "setup: the initial front is defended";
    MatchStep const live = readyThroughCountdown(warm, map, bodies);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    expectGoLiveClearsThenResetsThenRefills(live.edits);
    auto const clear = findEdit(live.edits, ClearDeployables{});
    auto const protector = findEdit(live.edits, AddDeployable{sliceWarsProtector(map, front)});
    ASSERT_NE(protector, live.edits.end()) << "the defended front gets its protector";
    EXPECT_LT(clear, protector) << "the go-live clear never removes the round's protector";
}

TEST(StepMatchGoLiveTest, ADuelRoundGoingLiveFromIntermissionClearsNoDeployables) {
    LiveRound r(duelRules(), {1, 2});
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 1, .victim = 2}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(ended.next.match_over);
    TickPoint const due = atNs(toNanos(r.now) + duelRules().intermission_s * k_second_ns);
    MatchStep const out = step(ended.next, {}, r.map, worldAt(due, {body(1, 1), body(2, 2)}));
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(countEdits<ClearDeployables>(out.edits), 0u);
}

TEST(StepMatchGoLiveTest, ASliceWarsRoundResetStillClearsItsOwnDeployables) {
    GameMap const map = sliceWarsMap();
    LiveRound r(sliceWarsRules(), {1, 2}, map);
    MatchStep const ended = r.advance(deaths({DeathEvent{.killer = 2, .victim = 1}}));
    ASSERT_EQ(ended.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(countEdits<ClearDeployables>(ended.edits), 1u);
}

TEST(StepMatchGoLiveTest, AWarmupStepThatDoesNotGoLiveClearsNoDeployables) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    ModeRules rules = teamKillsRules();
    rules.warmup_s = 100;
    MatchState const warm = recordTeams(withRules(rules, map, worldAt(atSeconds(0), bodies)),
                                        {{1, 1}, {2, 2}}, map, worldAt(atSeconds(0), bodies));
    MatchStep const out = step(warm, {}, map, worldAt(atSeconds(1), bodies));
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(countEdits<ClearDeployables>(out.edits), 0u);
    EXPECT_FALSE(hasEdit(out.edits, ResetFlags{}));
}

// ============================================================================
// stepMatch and mapVerdict: agent 0 (the ego) is an agent like any other
// ============================================================================

TEST(StepMatchEgoTest, AnAgentZeroSurvivorWinsTheRoundLikeANonZeroSurvivor) {
    LiveRound ego(duelRules(), {k_ego_agent_id, 1});
    LiveRound other(duelRules(), {5, 1});
    MatchStep const a = ego.advance(deaths({DeathEvent{.killer = k_ego_agent_id, .victim = 1}}));
    MatchStep const b = other.advance(deaths({DeathEvent{.killer = 5, .victim = 1}}));
    std::optional<MatchEventData> const ea = firstOf(a.events, MatchEventKind::k_round_end);
    std::optional<MatchEventData> const eb = firstOf(b.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(ea.has_value());
    ASSERT_TRUE(eb.has_value());
    std::uint8_t const team = teamOf(ego.match, k_ego_agent_id);
    EXPECT_NE(team, 0);
    EXPECT_EQ(ea->winner_team, team);
    EXPECT_EQ(a.next.team_scores[team], ego.match.team_scores[team] + 1);
    EXPECT_EQ(eb->winner_team, teamOf(other.match, 5));
    EXPECT_EQ(ea->winner_team, eb->winner_team) << "same ladder slot, same team";
    EXPECT_EQ(a.next.team_scores, b.next.team_scores);
}

TEST(StepMatchEgoTest, ARoundEndNamesItsWinnerWithTheWinnerDetailAgentZeroIncluded) {
    LiveRound ego(duelRules(), {k_ego_agent_id, 1});
    MatchStep const out = ego.advance(deaths({DeathEvent{.killer = k_ego_agent_id, .victim = 1}}));
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, k_ego_agent_id);
    EXPECT_EQ(end->detail, k_verdict_detail_winner);
}

TEST(StepMatchEgoTest, ADrawnRoundEndCarriesNoWinnerDetail) {
    LiveRound r(duelRules(), {k_ego_agent_id, 1});
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = k_ego_agent_id},
                                            DeathEvent{.killer = k_ego_agent_id, .victim = 1}}));
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_NE(end->detail, k_verdict_detail_winner);
    EXPECT_EQ(end->subject_agent, 0u);
}

TEST(StepMatchEgoTest, ANonZeroSurvivorOverAnEliminatedAgentZeroWinsTheRound) {
    LiveRound r(duelRules(), {k_ego_agent_id, 1});
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = k_ego_agent_id}}));
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    std::uint8_t const team = teamOf(r.match, 1);
    EXPECT_EQ(end->winner_team, team);
    EXPECT_EQ(out.next.team_scores[team], r.match.team_scores[team] + 1);
    EXPECT_EQ(out.next.team_scores[teamOf(r.match, k_ego_agent_id)],
              r.match.team_scores[teamOf(r.match, k_ego_agent_id)]);
}

TEST(StepMatchEgoTest, BothDuelistsEliminatedInOneStepIsADrawWithNoWinner) {
    LiveRound r(duelRules(), {k_ego_agent_id, 1});
    MatchStep const out = r.advance(deaths({DeathEvent{.killer = 1, .victim = k_ego_agent_id},
                                            DeathEvent{.killer = k_ego_agent_id, .victim = 1}}));
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
    EXPECT_EQ(out.next.team_scores, r.match.team_scores);
    EXPECT_FALSE(out.next.match_over);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
}

TEST(StepMatchEgoTest, ARoundTimeLimitWithAgentZeroAndAnotherAliveIsADraw) {
    ModeRules rules = duelRules();
    rules.time_limit_s = 1;
    LiveRound r(rules, {k_ego_agent_id, 1});
    r.now = atNs(toNanos(r.match.round_start_tick) + k_second_ns - k_physics_tick_ns);
    MatchStep const out = r.advance();
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
    EXPECT_EQ(out.next.team_scores, r.match.team_scores);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
}

TEST(StepMatchEgoTest, AgentZeroReachingTheScoreLimitWinsTheSetOnlyAtTheLimit) {
    ModeRules rules = duelRules();
    rules.score_limit = 2;
    LiveRound r(rules, {k_ego_agent_id, 1});
    std::uint8_t const team = teamOf(r.match, k_ego_agent_id);
    MatchStep const below = winRound(r, k_ego_agent_id, 1);
    ASSERT_EQ(below.next.team_scores[team], 1);
    EXPECT_FALSE(below.next.match_over) << "one below the limit";
    EXPECT_EQ(below.next.match_winner, std::nullopt);
    EXPECT_FALSE(firstOf(below.events, MatchEventKind::k_match_end).has_value());

    TickPoint const due = atNs(toNanos(r.now) + rules.intermission_s * k_second_ns);
    r.now = due;
    r.match = step(r.match, {}, r.map, r.world()).next;
    ASSERT_EQ(r.match.phase, MatchPhase::k_live);
    MatchStep const at = winRound(r, k_ego_agent_id, 1);
    EXPECT_EQ(at.next.team_scores[team], 2);
    EXPECT_TRUE(at.next.match_over);
    ASSERT_TRUE(at.next.match_winner.has_value());
    EXPECT_EQ(*at.next.match_winner, k_ego_agent_id);
    std::optional<MatchEventData> const end = firstOf(at.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, team);
}

TEST(StepMatchEgoTest, AgentZeroWinningTheSetStaysAtTheLadderFront) {
    ModeRules rules = duelRules();
    rules.score_limit = 1;
    LiveRound r(rules, {k_ego_agent_id, 1, 2});
    winRound(r, k_ego_agent_id, 1);
    ASSERT_TRUE(r.match.match_over);
    r.now = atNs(toNanos(r.now) + rules.intermission_s * k_second_ns);
    MatchStep const out = step(r.match, {}, r.map, r.world());
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    ASSERT_EQ(out.next.queue.size(), 3u);
    EXPECT_EQ(out.next.queue.front(), k_ego_agent_id);
    EXPECT_EQ(out.next.queue.back(), 1u) << "the beaten duelist goes behind every other entrant";
}

TEST(StepMatchEgoTest, AnAbandonedMatchHasNoWinnerAndKeepsTheLadder) {
    ModeRules rules = duelRules();
    rules.team_count = 3;
    LiveRound r(rules, {k_ego_agent_id, 1, 2});
    MatchStep const ended = winRound(r, k_ego_agent_id, 1);  // two of three left: the round goes on
    ASSERT_EQ(ended.next.phase, MatchPhase::k_live);
    MatchStep const round_end = winRound(r, k_ego_agent_id, 2);
    ASSERT_EQ(round_end.next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(round_end.next.match_over);
    MatchState const left = act(r.match, LeaveQueue{2}, r.map, r.world()).next;
    TickPoint const due = atNs(toNanos(r.now) + rules.intermission_s * k_second_ns);
    MatchStep const out = step(left, {}, r.map, worldAt(due, r.bodies));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_FALSE(out.next.match_over);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
    EXPECT_EQ(out.next.queue, (std::vector<std::uint64_t>{k_ego_agent_id, 1}))
        << "the ladder is unchanged";
}

TEST(StepMatchEgoTest, AgentZeroWinningTheMapIsAnEngagedWinnerWithItsTeam) {
    LiveRound r(duelMapRules(1, 0), {k_ego_agent_id, 1});
    std::uint8_t const team = teamOf(r.match, k_ego_agent_id);
    MatchStep const out = winRound(r, k_ego_agent_id, 1);
    EXPECT_EQ(out.next.match_wins.count(k_ego_agent_id), 1u);
    EXPECT_EQ(out.next.match_wins.at(k_ego_agent_id), 1u);
    EXPECT_TRUE(out.next.map_over);
    ASSERT_TRUE(out.next.map_winner.has_value());
    EXPECT_EQ(*out.next.map_winner, k_ego_agent_id);
    ASSERT_TRUE(out.next.match_winner.has_value());
    EXPECT_EQ(*out.next.match_winner, k_ego_agent_id);
    std::optional<MatchEventData> const e = firstOf(out.events, MatchEventKind::k_map_end);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->winner_team, team);
    EXPECT_EQ(e->value, 1);
}

TEST(StepMatchEgoTest, AgentZeroSetWinsCountTowardTheMapBeforeItEnds) {
    LiveRound r(duelMapRules(3, 0), {k_ego_agent_id, 1});
    MatchStep const out = winRound(r, k_ego_agent_id, 1);
    EXPECT_FALSE(out.next.map_over);
    EXPECT_EQ(out.next.matches_played, 1u);
    EXPECT_EQ(out.next.match_wins.at(k_ego_agent_id), 1u);
}

TEST(StepMatchEgoTest, ADecidedMapClockWithNoCandidatesEndsTheMapWithoutAWinner) {
    GameMap const map = flatFloor();
    MatchState const empty =
        roundBasedWithLadder(duelMapRules(0, 6), {}, map, worldAt(atSeconds(0)));
    MatchStep const out = step(empty, {}, map, worldAt(atSeconds(6)));
    EXPECT_TRUE(out.next.map_over);
    EXPECT_EQ(out.next.map_winner, std::nullopt);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
    std::optional<MatchEventData> const e = firstOf(out.events, MatchEventKind::k_map_end);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->winner_team, 0);
}

TEST(MapVerdictTest, AgentZeroAsTheSoleLeaderWins) {
    MapVerdict const v = mapVerdict(ladderWithWins({1, 2, k_ego_agent_id}, {{0, 2}, {1, 1}}));
    EXPECT_FALSE(v.play_out);
    ASSERT_TRUE(v.winner.has_value());
    EXPECT_EQ(*v.winner, k_ego_agent_id);
}

TEST(MapVerdictTest, AgentZeroAtTheLadderFrontWinsATieWithAWaitingEntrant) {
    MapVerdict const v = mapVerdict(ladderWithWins({k_ego_agent_id, 1, 2}, {}));
    EXPECT_FALSE(v.play_out);
    ASSERT_TRUE(v.winner.has_value());
    EXPECT_EQ(*v.winner, k_ego_agent_id);
}

TEST(MapVerdictTest, TiedDuelistsIncludingAgentZeroPlayOutWithNoWinner) {
    MapVerdict const v = mapVerdict(ladderWithWins({k_ego_agent_id, 1}, {{0, 1}, {1, 1}}));
    EXPECT_TRUE(v.play_out);
    EXPECT_EQ(v.winner, std::nullopt);
}

// ============================================================================
// Shootout (k_shootout): two lines, one fighter per team
// ============================================================================

constexpr std::uint64_t k_sa1 = 11;
constexpr std::uint64_t k_sa2 = 12;
constexpr std::uint64_t k_sb1 = 21;
constexpr std::uint64_t k_sb2 = 22;

std::int64_t ticksPerSecond() { return k_second_ns / k_physics_tick_ns; }
TickPoint ticksAfter(TickPoint t, std::int64_t ticks) {
    return atNs(toNanos(t) + ticks * k_physics_tick_ns);
}
TickPoint secondsAfter(TickPoint t, std::int64_t seconds) {
    return atNs(toNanos(t) + seconds * k_second_ns);
}

std::uint8_t shootoutTeamOfId(std::uint64_t id) { return id < 20 ? 1 : 2; }

PlayerState suitedBody(std::uint64_t id, suit::SuitType s = suit::SuitType::k_light) {
    PlayerState p = body(id, shootoutTeamOfId(id));
    p.spawn.suit_type = s;
    return p;
}

std::vector<PlayerState> shootoutBodies(std::vector<std::uint64_t> const& ids) {
    std::vector<PlayerState> out;
    for (std::uint64_t id : ids) out.push_back(suitedBody(id));
    return out;
}

DeathEvent killedBy(std::uint64_t victim, std::uint64_t killer) {
    DeathEvent d;
    d.killer = killer;
    d.victim = victim;
    d.cause = DamageSource::k_projectile;
    return d;
}

// Shootout warmup that started at t = 0: 11 and 12 on team 1, 21 and 22 on team 2, each joined
// (JoinQueue) and assigned (AssignTeam).
MatchState shootoutWarmup(ModeRules const& rules, GameMap const& map) {
    WorldState const w = worldAt(atSeconds(0), shootoutBodies({k_sa1, k_sa2, k_sb1, k_sb2}));
    MatchState m = withRules(rules, map, w);
    for (std::uint64_t id : {k_sa1, k_sa2, k_sb1, k_sb2}) {
        m = act(m, JoinQueue{id}, map, w).next;
        m = act(m, AssignTeam{id, shootoutTeamOfId(id)}, map, w).next;
    }
    return m;
}

std::vector<MatchEventData> onlyKinds(std::vector<MatchEventData> const& events,
                                      std::vector<MatchEventKind> const& keep) {
    std::vector<MatchEventData> out;
    for (MatchEventData const& e : events) {
        if (std::find(keep.begin(), keep.end(), e.kind) != keep.end()) out.push_back(e);
    }
    return out;
}

std::vector<std::uint64_t> removedIds(std::vector<WorldEdit> const& edits) {
    std::vector<std::uint64_t> out;
    for (WorldEdit const& e : edits) {
        if (auto const* r = std::get_if<RemoveBody>(&e)) out.push_back(r->agent_id);
    }
    return out;
}

std::vector<DrainArmor> drains(std::vector<WorldEdit> const& edits) {
    std::vector<DrainArmor> out;
    for (WorldEdit const& e : edits) {
        if (auto const* d = std::get_if<DrainArmor>(&e)) out.push_back(*d);
    }
    return out;
}

bool mentionsAgent(std::vector<WorldEdit> const& edits, std::uint64_t id) {
    for (WorldEdit const& e : edits) {
        if (auto const* r = std::get_if<RemoveBody>(&e); r && r->agent_id == id) return true;
        if (auto const* t = std::get_if<SetBodyTeam>(&e); t && t->agent_id == id) return true;
        if (auto const* d = std::get_if<DrainArmor>(&e); d && d->agent_id == id) return true;
    }
    return false;
}

MatchEventData upNext(std::uint64_t id, std::uint8_t team, std::uint32_t round) {
    MatchEventData e;
    e.kind = MatchEventKind::k_up_next;
    e.round_index = round;
    e.subject_agent = id;
    e.winner_team = team;
    return e;
}

// A shootout match taken live through the ready countdown with all four bodies in the world.
// a1/b1 are the round's first fighters, a2/b2 their teammates (the draw decides who is who).
struct ShootoutRound {
    GameMap map = flatFloor();
    MatchStep go_live;
    MatchState m;
    TickPoint now;
    std::uint64_t a1 = 0, a2 = 0, b1 = 0, b2 = 0;

    explicit ShootoutRound(ModeRules const& rules,
                           std::vector<PlayerState> const& extra_bodies = {}) {
        std::vector<PlayerState> bodies = shootoutBodies({k_sa1, k_sa2, k_sb1, k_sb2});
        bodies.insert(bodies.end(), extra_bodies.begin(), extra_bodies.end());
        go_live = readyThroughCountdown(shootoutWarmup(rules, map), map, bodies);
        m = go_live.next;
        now = readyLiveTick(rules);
        a1 = shootoutFighter(m, 1).value_or(0);
        b1 = shootoutFighter(m, 2).value_or(0);
        a2 = a1 == k_sa1 ? k_sa2 : k_sa1;
        b2 = b1 == k_sb1 ? k_sb2 : k_sb1;
    }

    // Steps the match at `t` with `events` and bodies `bodied`, and keeps the result.
    MatchStep stepAt(TickPoint t, WorldStepEvents const& events,
                     std::vector<PlayerState> const& bodied, StatsTable const* stats = nullptr) {
        MatchStep out = stepMatch(m, events, MatchContext{map, worldAt(t, bodied), stats});
        m = out.next;
        now = t;
        return out;
    }
    MatchStep next(WorldStepEvents const& events, std::vector<std::uint64_t> const& bodied) {
        return stepAt(oneTickAfter(now), events, shootoutBodies(bodied));
    }
    MatchStep apply(MatchAction const& action, std::vector<std::uint64_t> const& bodied) {
        MatchStep out = act(m, action, map, worldAt(now, shootoutBodies(bodied)));
        m = out.next;
        return out;
    }
};

ModeRules shootoutRules() { return rulesFor(ModeKind::k_shootout); }

ModeRules shootoutRules(std::uint32_t time_limit_s, std::uint32_t score_limit) {
    ModeRules r = rulesFor(ModeKind::k_shootout);
    r.time_limit_s = time_limit_s;
    r.score_limit = score_limit;
    return r;
}

// Team 1's fighters both die to b1; team 2 wins the round.
MatchStep team2WinsRound(ShootoutRound& r) {
    std::uint64_t const first = *shootoutFighter(r.m, 1);
    r.next(deaths({killedBy(first, r.b1)}), {r.b1});
    std::uint64_t const second = *shootoutFighter(r.m, 1);
    return r.next(deaths({killedBy(second, r.b1)}), {second, r.b1});
}

TickPoint afterIntermission(ShootoutRound const& r) {
    return oneTickAfter(secondsAfter(r.now, r.m.rules.intermission_s));
}

TEST(LadderRoundsTest, OnlyDuelAndSliceWarsRunTheLadder) {
    for (ModeKind const kind : k_all_mode_kinds) {
        MatchState m;
        m.rules = rulesFor(kind);
        EXPECT_EQ(ladderRounds(m), kind == ModeKind::k_duel || kind == ModeKind::k_slice_wars)
            << "mode " << static_cast<int>(kind);
    }
}

TEST(ShootoutActionTest, JoinQueueKeepsTheAssignedTeam) {
    GameMap const map = flatFloor();
    WorldState const w = worldAt(atSeconds(0), shootoutBodies({k_sa1}));
    MatchState m = withRules(shootoutRules(), map, w);
    m = act(m, AssignTeam{k_sa1, 1}, map, w).next;
    MatchStep const out = act(m, JoinQueue{k_sa1}, map, w);
    EXPECT_EQ(teamOf(out.next, k_sa1), 1);
    EXPECT_EQ(countEdits<RemoveBody>(out.edits), 0u);
}

TEST(ShootoutActionTest, SetModeRulesForcesTwoTeams) {
    GameMap const map = flatFloor();
    ModeRules rules = shootoutRules();
    rules.team_count = 4;
    EXPECT_EQ(withRules(rules, map, worldAt(atSeconds(0))).rules.team_count, 2);
}

TEST(ShootoutActionTest, ForfeitInWarmupIsRefused) {
    GameMap const map = flatFloor();
    MatchState const m = shootoutWarmup(shootoutRules(), map);
    MatchStep const out = act(m, Forfeit{k_sa1}, map, worldAt(atSeconds(1)));
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, m);
}

TEST(ShootoutStepTest, ATeamWithoutBodiesKeepsTheWarmupWithEveryoneReady) {
    GameMap const map = flatFloor();
    ModeRules const rules = shootoutRules();
    MatchState m = shootoutWarmup(rules, map);
    for (std::uint64_t id : {k_sa1, k_sa2, k_sb1, k_sb2}) {
        m = act(m, SetReady{id, true}, map, worldAt(atSeconds(0))).next;
    }
    std::vector<PlayerState> const team1_only = shootoutBodies({k_sa1, k_sa2});
    std::int64_t const past = static_cast<std::int64_t>(rules.warmup_s) + k_ready_countdown_s + 5;
    for (std::int64_t s = 1; s <= past; ++s) {
        m = step(m, {}, map, worldAt(atSeconds(s), team1_only)).next;
    }
    EXPECT_EQ(m.phase, MatchPhase::k_warmup);

    std::vector<PlayerState> const all = shootoutBodies({k_sa1, k_sa2, k_sb1, k_sb2});
    for (std::int64_t s = past + 1; s <= past + k_ready_countdown_s + 1; ++s) {
        m = step(m, {}, map, worldAt(atSeconds(s), all)).next;
    }
    EXPECT_EQ(m.phase, MatchPhase::k_live);
}

TEST(ShootoutStepTest, GoingLiveRemovesExactlyTheNonFightersAndATeamZeroBody) {
    ShootoutRound const r(shootoutRules(), {body(99, 0)});
    ASSERT_EQ(r.go_live.next.phase, MatchPhase::k_live);
    std::vector<std::uint64_t> removed = removedIds(r.go_live.edits);
    std::sort(removed.begin(), removed.end());
    std::vector<std::uint64_t> expected{r.a2, r.b2, 99};
    std::sort(expected.begin(), expected.end());
    EXPECT_EQ(removed, expected);
}

TEST(ShootoutStepTest, GoingLiveAnnouncesTheRoundStartThenEachTeamsFighter) {
    ShootoutRound const r(shootoutRules());
    std::vector<MatchEventData> const ev =
        onlyKinds(r.go_live.events, {MatchEventKind::k_round_start, MatchEventKind::k_up_next});
    ASSERT_EQ(ev.size(), 3u);
    EXPECT_EQ(ev[0].kind, MatchEventKind::k_round_start);
    EXPECT_EQ(ev[0].subject_agent, r.a1);
    EXPECT_EQ(ev[0].other_agent, r.b1);
    EXPECT_EQ(ev[1], upNext(r.a1, 1, 0));
    EXPECT_EQ(ev[2], upNext(r.b1, 2, 0));
}

TEST(ShootoutStepTest, TheFirstFightersAreTheFirstDrawnOfTheirTeams) {
    ShootoutRound const r(shootoutRules());
    std::vector<std::uint64_t> const draw = r.m.shootout_draw;
    std::vector<std::uint64_t> sorted_draw = draw;
    std::sort(sorted_draw.begin(), sorted_draw.end());
    EXPECT_EQ(sorted_draw, (std::vector<std::uint64_t>{k_sa1, k_sa2, k_sb1, k_sb2}));
    for (std::uint8_t t : {std::uint8_t{1}, std::uint8_t{2}}) {
        auto first = std::find_if(draw.begin(), draw.end(),
                                  [&](std::uint64_t id) { return teamOf(r.m, id) == t; });
        ASSERT_NE(first, draw.end());
        EXPECT_EQ(shootoutFighter(r.m, t), std::optional<std::uint64_t>{*first});
    }
}

TEST(ShootoutStepTest, AFighterDeathEliminatesItAndCallsTheNextTeammate) {
    ShootoutRound r(shootoutRules());
    MatchStep const out = r.next(deaths({killedBy(r.a1, r.b1)}), {r.b1});
    std::vector<MatchEventData> const ev =
        onlyKinds(out.events, {MatchEventKind::k_elimination, MatchEventKind::k_up_next});
    ASSERT_EQ(ev.size(), 2u);
    EXPECT_EQ(ev[0].kind, MatchEventKind::k_elimination);
    EXPECT_EQ(ev[0].subject_agent, r.a1);
    EXPECT_EQ(ev[0].other_agent, r.b1);
    EXPECT_EQ(ev[1], upNext(r.a2, 1, 0));
    EXPECT_FALSE(mentionsAgent(out.edits, r.b1));
    EXPECT_EQ(out.next.bout_start_tick, r.now);
    EXPECT_EQ(shootoutFighter(out.next, 1), std::optional<std::uint64_t>{r.a2});
    EXPECT_EQ(shootoutFighter(out.next, 2), std::optional<std::uint64_t>{r.b1});
    EXPECT_TRUE(isEliminated(out.next, r.a1));
}

TEST(ShootoutStepTest, ANonFighterDeathEliminatesNobody) {
    ShootoutRound r(shootoutRules());
    MatchStep const out = r.next(deaths({killedBy(r.a2, r.b1)}), {r.a1, r.b1});
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_elimination).has_value());
    EXPECT_FALSE(isEliminated(out.next, r.a2));
    EXPECT_EQ(shootoutLine(out.next, 1), (std::vector<std::uint64_t>{r.a1, r.a2}));
}

TEST(ShootoutStepTest, TheLastFighterDeathEndsTheRoundForTheOtherTeam) {
    ShootoutRound r(shootoutRules());
    r.next(deaths({killedBy(r.a1, r.b1)}), {r.b1});
    std::int64_t const before = r.m.team_scores[2];
    MatchStep const out = r.next(deaths({killedBy(r.a2, r.b1)}), {r.a2, r.b1});
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 2);
    EXPECT_EQ(out.next.team_scores[2], before + 1);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_up_next).has_value());
    EXPECT_EQ(shootoutFighter(out.next, 2), std::optional<std::uint64_t>{r.b1});
}

TEST(ShootoutStepTest, SimultaneousFighterDeathsCallBothReplacementsInTeamOrder) {
    ShootoutRound r(shootoutRules());
    MatchStep const out = r.next(deaths({killedBy(r.b1, r.a1), killedBy(r.a1, r.b1)}), {});
    std::vector<MatchEventData> const ups = onlyKinds(out.events, {MatchEventKind::k_up_next});
    ASSERT_EQ(ups.size(), 2u);
    EXPECT_EQ(ups[0], upNext(r.a2, 1, 0));
    EXPECT_EQ(ups[1], upNext(r.b2, 2, 0));
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
}

TEST(ShootoutStepTest, SimultaneousLastFighterDeathsAreADraw) {
    ShootoutRound r(shootoutRules());
    r.next(deaths({killedBy(r.a1, r.b1), killedBy(r.b1, r.a1)}), {});
    auto const scores = r.m.team_scores;
    MatchStep const out =
        r.next(deaths({killedBy(r.a2, r.b2), killedBy(r.b2, r.a2)}), {r.a2, r.b2});
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->winner_team, 0);
    EXPECT_EQ(out.next.team_scores, scores);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
}

TEST(ShootoutStepTest, TheNextRoundsLineFollowsTheMatchStats) {
    ShootoutRound r(shootoutRules());
    ASSERT_EQ(team2WinsRound(r).next.phase, MatchPhase::k_intermission);
    StatsTable stats;
    stats[r.b1].kills = 3;
    stats[r.b2].deaths = 1;
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}), &stats);
    EXPECT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(out.next.round_index, 1u);
    EXPECT_EQ(shootoutFighter(out.next, 2), std::optional<std::uint64_t>{r.b2});
}

// Each team's k_up_next of `events`, in order, must name that team's fighter in `m` for `round`.
void expectBothFightersAnnounced(std::vector<MatchEventData> const& events, MatchState const& m,
                                 std::uint32_t round) {
    std::vector<MatchEventData> const ups = onlyKinds(events, {MatchEventKind::k_up_next});
    ASSERT_EQ(ups.size(), 2u);
    for (std::uint8_t const t : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::optional<std::uint64_t> const fighter = shootoutFighter(m, t);
        ASSERT_TRUE(fighter.has_value()) << "team " << int{t};
        EXPECT_EQ(ups[t - 1], upNext(*fighter, t, round));
    }
}

TEST(ShootoutStepTest, AfterTeam2WinsOnlyTheSurvivorKeepsAFighterSlotAndABodyPermit) {
    ShootoutRound r(shootoutRules());
    MatchStep const out = team2WinsRound(r);
    ASSERT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(shootoutFighter(out.next, 1), std::nullopt) << "team 1's line ran out";
    EXPECT_EQ(shootoutFighter(out.next, 2), std::optional<std::uint64_t>{r.b1});
    for (std::uint64_t const id : {r.a1, r.a2, r.b2}) {
        EXPECT_FALSE(shootoutBodyAllowed(out.next, id)) << "non-survivor " << id;
    }
    EXPECT_TRUE(shootoutBodyAllowed(out.next, r.b1));
}

TEST(ShootoutStepTest, AfterADrawNeitherTeamHasAFighterOrABodyPermit) {
    ShootoutRound r(shootoutRules());
    r.next(deaths({killedBy(r.a1, r.b1), killedBy(r.b1, r.a1)}), {});
    MatchStep const out =
        r.next(deaths({killedBy(r.a2, r.b2), killedBy(r.b2, r.a2)}), {r.a2, r.b2});
    ASSERT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(shootoutFighter(out.next, 1), std::nullopt);
    EXPECT_EQ(shootoutFighter(out.next, 2), std::nullopt);
    for (std::uint64_t const id : {r.a1, r.a2, r.b1, r.b2}) {
        EXPECT_FALSE(shootoutBodyAllowed(out.next, id)) << id;
    }
}

TEST(ShootoutStepTest, AfterAWonRoundTheNextRoundStartAnnouncesBothFighters) {
    ShootoutRound r(shootoutRules());
    ASSERT_EQ(team2WinsRound(r).next.phase, MatchPhase::k_intermission);
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}));
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(out.next.round_index, 1u);
    expectBothFightersAnnounced(out.events, out.next, 1);
    for (std::uint8_t const t : {std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_TRUE(shootoutBodyAllowed(out.next, *shootoutFighter(out.next, t)));
    }
}

TEST(ShootoutStepTest, AfterADrawTheNextRoundStartAnnouncesBothFighters) {
    ShootoutRound r(shootoutRules());
    r.next(deaths({killedBy(r.a1, r.b1), killedBy(r.b1, r.a1)}), {});
    ASSERT_EQ(r.next(deaths({killedBy(r.a2, r.b2), killedBy(r.b2, r.a2)}), {r.a2, r.b2}).next.phase,
              MatchPhase::k_intermission);
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({}));
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    expectBothFightersAnnounced(out.events, out.next, out.next.round_index);
}

TEST(ShootoutStepTest, IntermissionEndWithATeamGoneAbandonsTheMatch) {
    ShootoutRound r(shootoutRules());
    team2WinsRound(r);
    r.apply(LeaveQueue{r.a1}, {r.b1});
    r.apply(LeaveQueue{r.a2}, {r.b1});
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.match_winner, std::nullopt);
}

TEST(ShootoutStepTest, ReachingTheScoreLimitEndsTheMatchAndClearsTheShootoutFields) {
    ShootoutRound r(shootoutRules(0, 1));
    MatchStep const end = team2WinsRound(r);
    std::optional<MatchEventData> const m_end = firstOf(end.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(m_end.has_value());
    EXPECT_EQ(m_end->subject_agent, 0u);
    EXPECT_EQ(m_end->winner_team, 2);
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}));
    EXPECT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.round_index, 0u);
    EXPECT_TRUE(out.next.shootout_draw.empty());
    EXPECT_TRUE(out.next.shootout_line.empty());
    for (auto const& f : out.next.shootout_fighters) EXPECT_EQ(f, std::nullopt);
}

TEST(ShootoutStepTest, AFighterMovedToTheOtherTeamIsReplacedAndNeverFightsForIt) {
    ShootoutRound r(shootoutRules());
    ASSERT_TRUE(r.apply(AssignTeam{r.a1, 2}, {r.a1, r.b1}).accepted);
    MatchStep const out = r.next({}, {r.b1});
    EXPECT_EQ(onlyKinds(out.events, {MatchEventKind::k_up_next}),
              (std::vector<MatchEventData>{upNext(r.a2, 1, 0)}));
    std::vector<std::uint64_t> const line2 = shootoutLine(out.next, 2);
    EXPECT_EQ(std::count(line2.begin(), line2.end(), r.a1), 0);
    // Team 2's line runs out without a1: b1 then b2 fall and team 1 wins.
    r.next(deaths({killedBy(r.b1, r.a2)}), {r.a2});
    EXPECT_NE(shootoutFighter(r.m, 2), std::optional<std::uint64_t>{r.a1});
    MatchStep const end = r.next(deaths({killedBy(r.b2, r.a2)}), {r.a2, r.b2});
    std::optional<MatchEventData> const round_end =
        firstOf(end.events, MatchEventKind::k_round_end);
    ASSERT_TRUE(round_end.has_value());
    EXPECT_EQ(round_end->winner_team, 1);
}

TEST(ShootoutStepTest, AFighterSentToSpectateIsReplaced) {
    ShootoutRound r(shootoutRules());
    r.apply(AssignSpectator{r.a1}, {r.a1, r.b1});
    MatchStep const out = r.next({}, {r.b1});
    EXPECT_EQ(onlyKinds(out.events, {MatchEventKind::k_up_next}),
              (std::vector<MatchEventData>{upNext(r.a2, 1, 0)}));
    EXPECT_EQ(shootoutFighter(out.next, 1), std::optional<std::uint64_t>{r.a2});
}

TEST(ShootoutStepTest, SkipFighterEliminatesTheFighterOnTheNextStep) {
    ShootoutRound r(shootoutRules());
    MatchStep const skip = r.apply(SkipFighter{r.a1}, {r.b1});
    EXPECT_TRUE(skip.accepted);
    MatchStep const out = r.next({}, {r.b1});
    std::vector<MatchEventData> const ev =
        onlyKinds(out.events, {MatchEventKind::k_elimination, MatchEventKind::k_up_next});
    ASSERT_EQ(ev.size(), 2u);
    EXPECT_EQ(ev[0].kind, MatchEventKind::k_elimination);
    EXPECT_EQ(ev[0].subject_agent, r.a1);
    EXPECT_EQ(ev[0].other_agent, 0u);
    EXPECT_EQ(ev[1], upNext(r.a2, 1, 0));
}

bool removesBodyOf(std::vector<WorldEdit> const& edits, std::uint64_t id) {
    return std::any_of(edits.begin(), edits.end(), [&](WorldEdit const& e) {
        RemoveBody const* rb = std::get_if<RemoveBody>(&e);
        return rb != nullptr && rb->agent_id == id;
    });
}

TEST(ShootoutStepTest, AnAcceptedSkipFighterEmitsOneRemoveBodyForTheFighter) {
    ShootoutRound r(shootoutRules());
    MatchStep const skip = r.apply(SkipFighter{r.a1}, {r.a1, r.b1});
    ASSERT_TRUE(skip.accepted);
    EXPECT_EQ(countEdits<RemoveBody>(skip.edits), 1u);
    EXPECT_TRUE(removesBodyOf(skip.edits, r.a1));
}

TEST(ShootoutStepTest, AnAcceptedSkipFighterOfABodilessFighterStillEmitsItsRemoveBody) {
    ShootoutRound r(shootoutRules());
    MatchStep const skip = r.apply(SkipFighter{r.a1}, {r.b1});
    ASSERT_TRUE(skip.accepted);
    EXPECT_EQ(countEdits<RemoveBody>(skip.edits), 1u);
    EXPECT_TRUE(removesBodyOf(skip.edits, r.a1));
}

TEST(ShootoutStepTest, SkipFighterIsRefusedForANonFighter) {
    ShootoutRound r(shootoutRules());
    MatchState const before = r.m;
    MatchStep const out = r.apply(SkipFighter{r.a2}, {r.a1, r.b1});
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, before);
    EXPECT_TRUE(out.edits.empty());
}

TEST(ShootoutStepTest, SkipFighterIsRefusedInWarmup) {
    GameMap const map = flatFloor();
    MatchState const m = shootoutWarmup(shootoutRules(), map);
    MatchStep const out = act(m, SkipFighter{k_sa1}, map, worldAt(atSeconds(1)));
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, m);
}

TEST(ShootoutStepTest, SkipFighterIsRefusedInDuel) {
    GameMap const map = flatFloor();
    std::vector<PlayerState> const bodies{body(1, 1), body(2, 2)};
    MatchState const warm = roundBasedWithLadder(duelRules(), {1, 2}, map, worldAt(atSeconds(0)));
    MatchState const live = readyThroughCountdown(warm, map, bodies).next;
    ASSERT_EQ(live.phase, MatchPhase::k_live);
    MatchStep const out = act(live, SkipFighter{1}, map, worldAt(atSeconds(20), bodies));
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.next, live);
    EXPECT_TRUE(out.edits.empty());
}

TEST(ShootoutStepTest, TheMapClockDoesNotEndAShootoutMap) {
    ModeRules rules = shootoutRules(0, 0);
    rules.map_time_limit_s = 60;
    ShootoutRound r(rules);
    for (std::int64_t s : {30, 61, 90}) {
        MatchStep const out = r.stepAt(atSeconds(s), {}, shootoutBodies({r.a1, r.b1}));
        EXPECT_FALSE(firstOf(out.events, MatchEventKind::k_map_end).has_value()) << s;
        EXPECT_FALSE(out.next.map_over);
    }
}

// The bout clock: time_limit_s 1, team 1's fighter light, team 2's heavy.
struct DrainingBout {
    ShootoutRound r{shootoutRules(1, 0)};
    std::vector<PlayerState> fighters() const {
        return {suitedBody(r.a1, suit::SuitType::k_light),
                suitedBody(r.b1, suit::SuitType::k_heavy)};
    }
    std::int32_t armorOf(std::uint64_t id) const {
        return suit::describe(id == r.a1 ? suit::SuitType::k_light : suit::SuitType::k_heavy).armor;
    }
};

TEST(ShootoutBoutClockTest, NoDrainWhileTheBoutClockRuns) {
    DrainingBout b;
    TickPoint const start = b.r.m.bout_start_tick;
    for (TickPoint t :
         {oneTickAfter(start), oneTickBefore(secondsAfter(start, 1)), secondsAfter(start, 1)}) {
        MatchStep const out = b.r.stepAt(t, {}, b.fighters());
        EXPECT_TRUE(drains(out.edits).empty()) << toNanos(t);
    }
}

TEST(ShootoutBoutClockTest, TheFirstTickPastTheClockDrainsEachBodiedFighterOnce) {
    DrainingBout b;
    TickPoint const t = oneTickAfter(secondsAfter(b.r.m.bout_start_tick, 1));
    MatchStep const out = b.r.stepAt(t, {}, b.fighters());
    std::vector<DrainArmor> expected;
    for (std::uint64_t id : {b.r.a1, b.r.b1}) {
        std::int32_t const amount = shootoutDrainStep(b.armorOf(id), 1);
        if (amount > 0) expected.push_back(DrainArmor{id, amount});
    }
    EXPECT_EQ(drains(out.edits), expected);
}

TEST(ShootoutBoutClockTest, TheDrainTracksTheCumulativeDrainStep) {
    DrainingBout b;
    TickPoint const clock_end = secondsAfter(b.r.m.bout_start_tick, 1);
    std::int64_t const n = 2 * ticksPerSecond();
    std::map<std::uint64_t, std::int64_t> drained;
    for (std::int64_t e = 1; e <= n; ++e) {
        MatchStep const out = b.r.stepAt(ticksAfter(clock_end, e), {}, b.fighters());
        for (DrainArmor const& d : drains(out.edits)) {
            EXPECT_GT(d.armor, 0);
            drained[d.agent_id] += d.armor;
        }
    }
    for (std::uint64_t id : {b.r.a1, b.r.b1}) {
        std::int64_t expected = 0;
        for (std::int64_t e = 1; e <= n; ++e) expected += shootoutDrainStep(b.armorOf(id), e);
        EXPECT_GT(expected, 0);
        EXPECT_EQ(drained[id], expected) << "agent " << id;
    }
}

TEST(ShootoutBoutClockTest, AFighterChangeRestartsTheClock) {
    DrainingBout b;
    TickPoint const draining = secondsAfter(b.r.m.bout_start_tick, 3);
    ASSERT_FALSE(drains(b.r.stepAt(draining, {}, b.fighters()).edits).empty());
    MatchStep const change = b.r.stepAt(oneTickAfter(draining), deaths({killedBy(b.r.a1, b.r.b1)}),
                                        {suitedBody(b.r.b1, suit::SuitType::k_heavy)});
    ASSERT_EQ(shootoutFighter(change.next, 1), std::optional<std::uint64_t>{b.r.a2});
    EXPECT_TRUE(drains(change.edits).empty());
    MatchStep const after =
        b.r.stepAt(ticksAfter(draining, 2), {},
                   {suitedBody(b.r.a2), suitedBody(b.r.b1, suit::SuitType::k_heavy)});
    EXPECT_TRUE(drains(after.edits).empty());
}

TEST(ShootoutBoutClockTest, NoDrainInTheIntermission) {
    DrainingBout b;
    TickPoint t = secondsAfter(b.r.m.bout_start_tick, 3);
    b.r.stepAt(t, deaths({killedBy(b.r.a1, b.r.b1)}), {suitedBody(b.r.b1)});
    t = secondsAfter(t, 3);
    MatchStep const end = b.r.stepAt(t, deaths({killedBy(b.r.a2, b.r.b1)}), {suitedBody(b.r.b1)});
    ASSERT_EQ(end.next.phase, MatchPhase::k_intermission);
    EXPECT_TRUE(drains(end.edits).empty());
    for (std::int64_t i = 1; i <= 3; ++i) {
        MatchStep const out = b.r.stepAt(ticksAfter(t, i), {}, {suitedBody(b.r.b1)});
        ASSERT_EQ(out.next.phase, MatchPhase::k_intermission);
        EXPECT_TRUE(drains(out.edits).empty());
    }
}

TEST(ShootoutBoutClockTest, AFighterWithoutABodyIsNotDrained) {
    DrainingBout b;
    MatchStep const out = b.r.stepAt(secondsAfter(b.r.m.bout_start_tick, 10), {},
                                     {suitedBody(b.r.b1, suit::SuitType::k_heavy)});
    std::vector<DrainArmor> const d = drains(out.edits);
    ASSERT_EQ(d.size(), 1u);
    EXPECT_EQ(d[0].agent_id, b.r.b1);
}

TEST(ShootoutBoutClockTest, PhaseEndsAtTheBoutEndThenZeroWhileDraining) {
    DrainingBout b;
    TickPoint const start = b.r.m.bout_start_tick;
    EXPECT_EQ(phaseEndsNs(b.r.m, ticksAfter(start, 1)), toNanos(start) + k_second_ns);
    EXPECT_EQ(phaseEndsNs(b.r.m, oneTickAfter(secondsAfter(start, 1))), 0);
}

// Smoke: a whole shootout match to score_limit 2 through stepMatch and applyMatchAction only.
TEST(ShootoutSmokeTest, TwoRoundMatchFromWarmupBackToWarmup) {
    using K = MatchEventKind;
    ShootoutRound r(shootoutRules(0, 2));
    // 1-2. Live through the countdown: one fighter per team, the others' bodies removed.
    EXPECT_EQ(kinds(r.go_live.events),
              (std::vector<K>{K::k_round_start, K::k_up_next, K::k_up_next}));
    EXPECT_EQ(countEdits<ResetFlags>(r.go_live.edits), 1u);
    EXPECT_EQ(countEdits<RefillPouches>(r.go_live.edits), 1u);
    std::vector<std::uint64_t> removed = removedIds(r.go_live.edits);
    std::sort(removed.begin(), removed.end());
    std::vector<std::uint64_t> benched{r.a2, r.b2};
    std::sort(benched.begin(), benched.end());
    EXPECT_EQ(removed, benched);

    // 3. Team 1's fighters fall one by one; team 2 takes round 1.
    MatchStep s = r.next(deaths({killedBy(r.a1, r.b1)}), {r.b1});
    EXPECT_EQ(kinds(s.events), (std::vector<K>{K::k_kill, K::k_elimination, K::k_up_next}));
    EXPECT_TRUE(s.edits.empty());
    s = r.next(deaths({killedBy(r.a2, r.b1)}), {r.a2, r.b1});
    EXPECT_EQ(kinds(s.events), (std::vector<K>{K::k_kill, K::k_elimination, K::k_round_end}));
    EXPECT_EQ(countEdits<RefillPouches>(s.edits), 1u);
    EXPECT_EQ(s.edits.size(), 1u);
    EXPECT_EQ(s.next.team_scores[2], 1);
    EXPECT_FALSE(s.next.match_over);

    // 4. Round 2 lines up from the supplied stats: a1 and b2 are their teams' weakest.
    StatsTable stats;
    stats[r.b1] = PlayerStats{.kills = 2};
    stats[r.a2] = PlayerStats{.kills = 1, .deaths = 1};
    stats[r.a1] = PlayerStats{.deaths = 1};
    stats[r.b2] = PlayerStats{};
    std::vector<std::uint64_t> const draw = r.m.shootout_draw;
    s = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}), &stats);
    EXPECT_EQ(s.next.phase, MatchPhase::k_live);
    EXPECT_EQ(s.next.round_index, 1u);
    std::vector<std::uint64_t> const members{k_sa1, k_sa2, k_sb1, k_sb2};
    EXPECT_EQ(s.next.shootout_line, shootoutLineOrder(members, stats, draw));
    std::uint64_t const f1 = shootoutFighter(s.next, 1).value_or(0);
    std::uint64_t const f2 = shootoutFighter(s.next, 2).value_or(0);
    EXPECT_EQ(f1, r.a1);
    EXPECT_EQ(f2, r.b2);
    EXPECT_EQ(kinds(s.events), (std::vector<K>{K::k_round_start, K::k_up_next, K::k_up_next}));
    EXPECT_EQ(removedIds(s.edits), (std::vector<std::uint64_t>{r.b1}));
    EXPECT_EQ(countEdits<RefillPouches>(s.edits), 1u);

    // 5. Team 2 wins round 2 and the match.
    s = r.next(deaths({killedBy(f1, f2)}), {f2});
    EXPECT_EQ(kinds(s.events), (std::vector<K>{K::k_kill, K::k_elimination, K::k_up_next}));
    std::uint64_t const f1b = shootoutFighter(s.next, 1).value_or(0);
    EXPECT_EQ(f1b, r.a2);
    s = r.next(deaths({killedBy(f1b, f2)}), {f1b, f2});
    EXPECT_EQ(kinds(s.events),
              (std::vector<K>{K::k_kill, K::k_elimination, K::k_round_end, K::k_match_end}));
    std::optional<MatchEventData> const match_end = firstOf(s.events, K::k_match_end);
    ASSERT_TRUE(match_end.has_value());
    EXPECT_EQ(match_end->winner_team, 2);
    EXPECT_TRUE(s.next.match_over);

    // 6. Back to warmup with the shootout fields cleared.
    s = r.stepAt(afterIntermission(r), {}, shootoutBodies({f2}));
    EXPECT_EQ(s.next.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(s.events.empty());
    EXPECT_EQ(countEdits<RefillPouches>(s.edits), 1u);
    EXPECT_EQ(s.edits.size(), 1u);
    EXPECT_TRUE(s.next.shootout_draw.empty());
    EXPECT_TRUE(s.next.shootout_line.empty());
    for (auto const& f : s.next.shootout_fighters) EXPECT_EQ(f, std::nullopt);
    EXPECT_FALSE(s.next.match_over);
    EXPECT_EQ(s.next.round_index, 0u);
}

TEST(ShootoutStepTest, GoingLiveEmitsNoCountdownZero) {
    ShootoutRound const r(shootoutRules());
    for (MatchEventData const& e : r.go_live.events) {
        EXPECT_FALSE(e.kind == MatchEventKind::k_countdown && e.value == 0);
    }
}

TEST(ShootoutStepTest, TheFirstDrawIsShootoutDrawOfTheLadderSeededByTheGoLiveTick) {
    ShootoutRound const r(shootoutRules());
    std::uint64_t const seed =
        static_cast<std::uint64_t>(toNanos(readyLiveTick(r.m.rules)) / k_physics_tick_ns);
    std::vector<std::uint64_t> const members{k_sa1, k_sa2, k_sb1, k_sb2};  // ladder order
    EXPECT_EQ(r.m.shootout_draw, shootoutDraw(members, seed));
    EXPECT_EQ(r.m.shootout_line, r.m.shootout_draw);
}

TEST(ShootoutStepTest, TheIntermissionEndsExactlyAtIntermissionS) {
    ShootoutRound r(shootoutRules());
    team2WinsRound(r);
    TickPoint const end = secondsAfter(r.now, r.m.rules.intermission_s);
    MatchState const in_intermission = r.m;
    MatchStep const early = r.stepAt(oneTickBefore(end), {}, shootoutBodies({r.b1}));
    EXPECT_EQ(early.next.phase, MatchPhase::k_intermission);
    r.m = in_intermission;
    MatchStep const on_time = r.stepAt(end, {}, shootoutBodies({r.b1}));
    EXPECT_EQ(on_time.next.phase, MatchPhase::k_live);
    EXPECT_EQ(on_time.next.round_index, 1u);
}

std::size_t eliminationsOf(std::vector<MatchEventData> const& events, std::uint64_t id) {
    return static_cast<std::size_t>(std::count_if(events.begin(), events.end(), [&](auto const& e) {
        return e.kind == MatchEventKind::k_elimination && e.subject_agent == id;
    }));
}

TEST(ShootoutStepTest, ARepeatedSkipFighterIsAcceptedWithoutChange) {
    ShootoutRound r(shootoutRules());
    ASSERT_TRUE(r.apply(SkipFighter{r.a1}, {r.b1}).accepted);
    MatchState const once = r.m;
    MatchStep const again = r.apply(SkipFighter{r.a1}, {r.b1});
    EXPECT_TRUE(again.accepted);
    EXPECT_EQ(again.next, once);
    EXPECT_TRUE(again.edits.empty());
    MatchStep const out = r.next({}, {r.b1});
    EXPECT_EQ(eliminationsOf(out.events, r.a1), 1u);
    EXPECT_EQ(shootoutFighter(out.next, 1), std::optional<std::uint64_t>{r.a2});
}

TEST(ShootoutStepTest, SkipFighterOfAnAlreadyEliminatedFighterIsAcceptedWithoutChange) {
    ShootoutRound r(shootoutRules());
    r.m.eliminated.push_back(r.a1);  // a fighter a death already eliminated
    MatchState const before = r.m;
    MatchStep const skip = r.apply(SkipFighter{r.a1}, {r.b1});
    EXPECT_TRUE(skip.accepted);
    EXPECT_EQ(skip.next, before);
    EXPECT_TRUE(skip.edits.empty());
    EXPECT_EQ(eliminationsOf(r.next({}, {r.b1}).events, r.a1), 0u);
}

TEST(ShootoutStepTest, ASkippedFighterDyingInTheNextStepIsEliminatedOnce) {
    ShootoutRound r(shootoutRules());
    ASSERT_TRUE(r.apply(SkipFighter{r.a1}, {r.a1, r.b1}).accepted);
    MatchStep const out = r.next(deaths({killedBy(r.a1, r.b1)}), {r.b1});
    EXPECT_EQ(eliminationsOf(out.events, r.a1), 1u);
}

// shootoutShownLine over stepped states

std::vector<std::uint64_t> onTeam(MatchState const& m, std::vector<std::uint64_t> const& ids,
                                  std::uint8_t team) {
    std::vector<std::uint64_t> out;
    for (std::uint64_t id : ids) {
        if (teamOf(m, id) == team) out.push_back(id);
    }
    return out;
}

bool holds(std::vector<std::uint64_t> const& ids, std::uint64_t id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

TEST(ShootoutShownLineTest, LiveIsTheRemainingLineWithTheFighterFirst) {
    ShootoutRound r(shootoutRules());
    r.next(deaths({killedBy(r.a1, r.b1)}), {r.b1});
    StatsTable const stats;
    for (std::uint8_t t : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<std::uint64_t> const shown = shootoutShownLine(r.m, stats, t);
        EXPECT_EQ(shown, shootoutLine(r.m, t)) << "team " << int{t};
        ASSERT_FALSE(shown.empty());
        EXPECT_EQ(std::optional<std::uint64_t>{shown.front()}, shootoutFighter(r.m, t));
    }
    EXPECT_FALSE(holds(shootoutShownLine(r.m, stats, 1), r.a1));
}

TEST(ShootoutShownLineTest, IntermissionIsTheNextLineFilteredToTheTeam) {
    ShootoutRound r(shootoutRules());
    ASSERT_EQ(team2WinsRound(r).next.phase, MatchPhase::k_intermission);
    ASSERT_FALSE(r.m.match_over);
    StatsTable stats;
    stats[r.b1].kills = 2;
    stats[r.a1].deaths = 1;
    std::vector<std::uint64_t> const next = shootoutNextLine(r.m, stats);
    for (std::uint8_t t : {std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_EQ(shootoutShownLine(r.m, stats, t), onTeam(r.m, next, t)) << "team " << int{t};
    }
}

TEST(ShootoutShownLineTest, IntermissionKeepsTheMembersEliminatedInTheRoundJustPlayed) {
    ShootoutRound r(shootoutRules());
    team2WinsRound(r);
    ASSERT_EQ(r.m.phase, MatchPhase::k_intermission);
    std::vector<std::uint64_t> const shown = shootoutShownLine(r.m, StatsTable{}, 1);
    EXPECT_TRUE(holds(shown, r.a1));
    EXPECT_TRUE(holds(shown, r.a2));
}

TEST(ShootoutShownLineTest, AJoinerDuringTheIntermissionAppearsInItsTeamsLine) {
    constexpr std::uint64_t k_late = 13;
    ShootoutRound r(shootoutRules());
    team2WinsRound(r);
    ASSERT_EQ(r.m.phase, MatchPhase::k_intermission);
    ASSERT_TRUE(r.apply(JoinQueue{k_late}, {r.b1, k_late}).accepted);
    ASSERT_TRUE(r.apply(AssignTeam{k_late, 1}, {r.b1, k_late}).accepted);
    EXPECT_TRUE(holds(shootoutShownLine(r.m, StatsTable{}, 1), k_late));
    EXPECT_FALSE(holds(shootoutShownLine(r.m, StatsTable{}, 2), k_late));
}

TEST(ShootoutShownLineTest, EmptyInAnIntermissionThatEndsTheMatch) {
    ShootoutRound r(shootoutRules(0, 1));
    team2WinsRound(r);
    ASSERT_EQ(r.m.phase, MatchPhase::k_intermission);
    ASSERT_TRUE(r.m.match_over);
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 1).empty());
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 2).empty());
}

TEST(ShootoutShownLineTest, EmptyInWarmup) {
    GameMap const map = flatFloor();
    MatchState const m = shootoutWarmup(shootoutRules(), map);
    ASSERT_EQ(m.phase, MatchPhase::k_warmup);
    EXPECT_TRUE(shootoutShownLine(m, StatsTable{}, 1).empty());
    EXPECT_TRUE(shootoutShownLine(m, StatsTable{}, 2).empty());
}

TEST(ShootoutShownLineTest, EmptyInDuel) {
    ShootoutRound r(shootoutRules());
    MatchState m = r.m;
    m.rules = rulesFor(ModeKind::k_duel);
    EXPECT_TRUE(shootoutShownLine(m, StatsTable{}, 1).empty());
    EXPECT_TRUE(shootoutShownLine(m, StatsTable{}, 2).empty());
}

TEST(ShootoutShownLineTest, EmptyForTeamsZeroAndThree) {
    ShootoutRound r(shootoutRules());
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 0).empty());
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 3).empty());
    team2WinsRound(r);
    ASSERT_EQ(r.m.phase, MatchPhase::k_intermission);
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 0).empty());
    EXPECT_TRUE(shootoutShownLine(r.m, StatsTable{}, 3).empty());
}

// What the intermission shows is the line the next round starts with.
TEST(ShootoutShownLineTest, TheIntermissionLineIsTheNextRoundsLine) {
    ShootoutRound r(shootoutRules());
    team2WinsRound(r);
    ASSERT_EQ(r.m.phase, MatchPhase::k_intermission);
    StatsTable stats;
    stats[r.b1].kills = 2;
    stats[r.a2] = PlayerStats{.kills = 1, .deaths = 1};
    stats[r.a1].deaths = 1;
    std::vector<std::uint64_t> const shown1 = shootoutShownLine(r.m, stats, 1);
    std::vector<std::uint64_t> const shown2 = shootoutShownLine(r.m, stats, 2);
    MatchStep const out = r.stepAt(afterIntermission(r), {}, shootoutBodies({r.b1}), &stats);
    ASSERT_EQ(out.next.phase, MatchPhase::k_live);
    EXPECT_EQ(onTeam(out.next, out.next.shootout_line, 1), shown1);
    EXPECT_EQ(onTeam(out.next, out.next.shootout_line, 2), shown2);
}

// ============================================================================
// flagKillMultiplier and the flag score rules in stepMatch
// ============================================================================

ModeRules flagRules(ModeRules r, std::uint32_t holder, std::uint32_t others,
                    std::uint32_t hold = 0) {
    r.flag_kill_holder = holder;
    r.flag_kill_others = others;
    r.flag_hold_score = hold;
    return r;
}

FlagState flagIn(FlagPhase phase, std::uint64_t holder, std::uint8_t team = 1) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    f.live.holder = holder;
    return f;
}

FlagState carriedBy(std::uint64_t holder, std::uint8_t team = 1) {
    return flagIn(FlagPhase::k_carried, holder, team);
}

// One second's ticks, as stepMatch counts them (1e9 / k_physics_tick_ns).
std::uint32_t holdSecondTicks() { return static_cast<std::uint32_t>(ticksPerSecond()); }

std::uint32_t holdTicksOf(MatchState const& m, std::uint64_t id) {
    auto const it = m.flag_hold_ticks.find(id);
    return it == m.flag_hold_ticks.end() ? 0 : it->second;
}

TEST(ModeRulesFlagScoreTest, EveryPresetDefaultsToOneOneZero) {
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules const r = rulesFor(kind);
        EXPECT_EQ(r.flag_kill_holder, 1u) << static_cast<int>(kind);
        EXPECT_EQ(r.flag_kill_others, 1u) << static_cast<int>(kind);
        EXPECT_EQ(r.flag_hold_score, 0u) << static_cast<int>(kind);
    }
}

TEST(FlagKillMultiplierTest, ACarryingKillerGetsTheHolderValue) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    WorldState world = worldAt(atSeconds(0), {body(1, 0), body(2, 0)});
    world.flags = {carriedBy(1)};
    EXPECT_EQ(flagKillMultiplier(rules, world, 1), 7u);
}

TEST(FlagKillMultiplierTest, AKillerWithABodyAndNoFlagGetsTheOthersValue) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    WorldState world = worldAt(atSeconds(0), {body(1, 0), body(2, 0)});
    world.flags = {carriedBy(2)};
    EXPECT_EQ(flagKillMultiplier(rules, world, 1), 3u) << "the flag is carried by someone else";
}

TEST(FlagKillMultiplierTest, AKillerWithNoBodyIsANonHolder) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    WorldState const world = worldAt(atSeconds(0), {body(2, 0)});
    EXPECT_EQ(flagKillMultiplier(rules, world, 1), 3u);
}

TEST(FlagKillMultiplierTest, AWorldWithoutFlagsGivesTheOthersValue) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    WorldState const world = worldAt(atSeconds(0), {body(1, 0)});
    EXPECT_EQ(flagKillMultiplier(rules, world, 1), 3u);
}

TEST(FlagKillMultiplierTest, AgentZeroCarryingIsAHolder) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    WorldState world = worldAt(atSeconds(0), {body(0, 0), body(1, 0)});
    world.flags = {carriedBy(0)};
    EXPECT_EQ(flagKillMultiplier(rules, world, 0), 7u);
    EXPECT_EQ(flagKillMultiplier(rules, world, 1), 3u);
}

TEST(FlagKillMultiplierTest, OnlyACarriedFlagCountsWhateverItsHolderField) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 7, 3);
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_dropped, FlagPhase::k_flying}) {
        WorldState world = worldAt(atSeconds(0), {body(1, 0)});
        world.flags = {flagIn(phase, 1)};
        EXPECT_EQ(flagKillMultiplier(rules, world, 1), 3u) << static_cast<int>(phase);
    }
}

// --- teamless k_kills ------------------------------------------------------

TEST(StepMatchFlagScoreTest, AHolderKillBanksTheHolderValueToTallyAndFfaBucket) {
    Teamless f(flagRules(teamlessKillsRules(100), 10, 0));
    f.world.flags = {carriedBy(1)};
    std::int64_t const bucket = f.match.team_scores[0];
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    EXPECT_EQ(killsOf(f.match, 1), 10);
    EXPECT_EQ(f.match.team_scores[0], bucket + 10);
}

TEST(StepMatchFlagScoreTest, ANonHolderKillBanksTheOthersValue) {
    Teamless f(flagRules(teamlessKillsRules(100), 10, 2));
    f.world.flags = {carriedBy(3)};
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    EXPECT_EQ(killsOf(f.match, 1), 2);
}

TEST(StepMatchFlagScoreTest, AZeroMultiplierBanksNothingAndCreatesNoEntry) {
    Teamless f(flagRules(teamlessKillsRules(100), 10, 0));
    f.world.flags = {carriedBy(3)};
    std::int64_t const bucket = f.match.team_scores[0];
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    EXPECT_EQ(f.match.agent_kills.count(1), 0u);
    EXPECT_EQ(f.match.team_scores[0], bucket);
}

TEST(StepMatchFlagScoreTest, AHolderSelfKillNeverBanks) {
    Teamless f(flagRules(teamlessKillsRules(100), 10, 1));
    f.world.flags = {carriedBy(1)};
    std::int64_t const bucket = f.match.team_scores[0];
    f.kills({DeathEvent{.killer = 1, .victim = 1}});
    EXPECT_EQ(killsOf(f.match, 1), 0);
    EXPECT_EQ(f.match.team_scores[0], bucket);
}

TEST(StepMatchFlagScoreTest, TwoKillsInOneStepByTheCarrierBothBank) {
    Teamless f(flagRules(teamlessKillsRules(100), 4, 1));
    f.world.flags = {carriedBy(1)};
    f.kills({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 1, .victim = 3}});
    EXPECT_EQ(killsOf(f.match, 1), 8);
}

TEST(StepMatchFlagScoreTest, AHolderKillBanksInWarmup) {
    GameMap const map = flatFloor();
    ModeRules rules = flagRules(teamlessKillsRules(100), 4, 1);
    rules.warmup_s = 1000;
    WorldState world = worldAt(atSeconds(0), {body(1, 0), body(2, 0)});
    MatchState const warm = withRules(rules, map, world);
    ASSERT_EQ(warm.phase, MatchPhase::k_warmup);
    world.flags = {carriedBy(1)};
    MatchStep const out = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(killsOf(out.next, 1), 4);
}

TEST(StepMatchFlagScoreTest, AHolderKillBanksInIntermission) {
    Teamless f(flagRules(teamlessKillsRules(1), 4, 1));
    f.kills({DeathEvent{.killer = 2, .victim = 3}});
    ASSERT_EQ(f.match.phase, MatchPhase::k_intermission);
    std::int64_t const before = killsOf(f.match, 1);
    f.world.flags = {carriedBy(1)};
    f.kills({DeathEvent{.killer = 1, .victim = 2}});
    ASSERT_EQ(f.match.phase, MatchPhase::k_intermission);
    EXPECT_EQ(killsOf(f.match, 1), before + 4);
}

TEST(StepMatchFlagScoreTest, ACarrierKillJumpingPastTheLimitEndsTheMatchNamingIt) {
    Teamless f(flagRules(teamlessKillsRules(3), 5, 1));
    f.world.flags = {carriedBy(2)};
    MatchStep const out = f.kills({DeathEvent{.killer = 2, .victim = 1}});
    ASSERT_GT(killsOf(out.next, 2), 3) << "the tally passes the limit without equalling it";
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    EXPECT_EQ(bankedLeader(out.next), std::optional<std::uint64_t>{2});
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 2u);
}

// --- team k_kills ------------------------------------------------------------

TEST(StepMatchFlagScoreTest, TeamKillScoringGrowsByTheMultiplierAndKeepsTheTallyEmpty) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(flagRules(teamKillsRules(), 3, 2), map, world);
    world.flags = {carriedBy(1, 2)};
    MatchStep const out = step(
        prev, deaths({DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 2, .victim = 1}}),
        map, world);
    EXPECT_EQ(out.next.team_scores[1], prev.team_scores[1] + 3);
    EXPECT_EQ(out.next.team_scores[2], prev.team_scores[2] + 2);
    EXPECT_TRUE(out.next.agent_kills.empty());
}

// --- hold score --------------------------------------------------------------

// Steps `f` `n` times with no events.
void idle(Teamless& f, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; ++i) f.kills({});
}

TEST(StepMatchFlagHoldTest, OneTickShortOfASecondScoresNothing) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 2));
    f.world.flags = {carriedBy(1)};
    idle(f, holdSecondTicks() - 1);
    EXPECT_EQ(killsOf(f.match, 1), 0);
}

TEST(StepMatchFlagHoldTest, ExactlyASecondScoresTheHoldValueOnce) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 2));
    std::int64_t const bucket = f.match.team_scores[0];
    f.world.flags = {carriedBy(1)};
    idle(f, holdSecondTicks());
    EXPECT_EQ(killsOf(f.match, 1), 2);
    EXPECT_EQ(f.match.team_scores[0], bucket + 2);
    EXPECT_LT(holdTicksOf(f.match, 1), holdSecondTicks());
}

TEST(StepMatchFlagHoldTest, NSecondsScoreNTimesTheHoldValue) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 2));
    f.world.flags = {carriedBy(1)};
    idle(f, 3 * holdSecondTicks());
    EXPECT_EQ(killsOf(f.match, 1), 6);
}

TEST(StepMatchFlagHoldTest, TicksAddUpAcrossAGapWithoutTheFlag) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 1));
    f.world.flags = {carriedBy(1)};
    idle(f, holdSecondTicks() - 1);
    f.world.flags = {flagIn(FlagPhase::k_dropped, 1)};
    idle(f, 5);
    ASSERT_EQ(killsOf(f.match, 1), 0);
    f.world.flags = {carriedBy(1)};
    idle(f, 1);
    EXPECT_EQ(killsOf(f.match, 1), 1);
}

TEST(StepMatchFlagHoldTest, TwoCarriersEachBankOnTheirOwn) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 1));
    f.world.flags = {carriedBy(1, 1), carriedBy(2, 2)};
    idle(f, holdSecondTicks());
    EXPECT_EQ(killsOf(f.match, 1), 1);
    EXPECT_EQ(killsOf(f.match, 2), 1);
    EXPECT_EQ(killsOf(f.match, 3), 0);
}

TEST(StepMatchFlagHoldTest, AHoldPointReachingTheLimitEndsTheMatch) {
    Teamless f(flagRules(teamlessKillsRules(1), 1, 1, 1));
    f.world.flags = {carriedBy(3)};
    idle(f, holdSecondTicks() - 1);
    ASSERT_EQ(f.match.phase, MatchPhase::k_live);
    MatchStep const out = f.kills({});
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 3u);
}

TEST(StepMatchFlagHoldTest, AZeroHoldScoreKeepsTheHoldTicksEmpty) {
    Teamless f(flagRules(teamlessKillsRules(100), 1, 1, 0));
    f.world.flags = {carriedBy(1)};
    idle(f, holdSecondTicks());
    EXPECT_TRUE(f.match.flag_hold_ticks.empty());
    EXPECT_EQ(killsOf(f.match, 1), 0);
}

TEST(StepMatchFlagHoldTest, ATeamModeIgnoresTheHoldScore) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState m = liveContinuous(flagRules(teamKillsRules(), 1, 1, 5), map, world);
    auto const scores = m.team_scores;
    world.flags = {carriedBy(1, 2)};
    for (std::uint32_t i = 0; i < holdSecondTicks(); ++i) {
        world.tick = oneTickAfter(world.tick);
        m = step(m, {}, map, world).next;
    }
    EXPECT_EQ(m.team_scores, scores);
    EXPECT_TRUE(m.flag_hold_ticks.empty());
    EXPECT_TRUE(m.agent_kills.empty());
}

TEST(StepMatchFlagHoldTest, SetModeRulesEmptiesTheHoldTicks) {
    ModeRules const rules = flagRules(teamlessKillsRules(100), 1, 1, 1);
    Teamless f(rules);
    f.world.flags = {carriedBy(1)};
    idle(f, 1);
    ASSERT_FALSE(f.match.flag_hold_ticks.empty());
    MatchState const reset = act(f.match, SetModeRules{rules}, f.map, f.world).next;
    EXPECT_TRUE(reset.flag_hold_ticks.empty());
    EXPECT_TRUE(reset.agent_kills.empty());
}

TEST(StepMatchFlagHoldTest, GoingLiveEmptiesTheHoldTicksAndTheTally) {
    GameMap const map = flatFloor();
    ModeRules rules = flagRules(teamlessKillsRules(100), 1, 1, 1);
    rules.warmup_s = 1000;
    std::vector<PlayerState> const bodies = {body(1, 0), body(2, 0)};
    WorldState world = worldAt(atSeconds(0), bodies);
    MatchState m = withRules(rules, map, world);
    ASSERT_EQ(m.phase, MatchPhase::k_warmup);
    world.flags = {carriedBy(1)};
    for (std::uint32_t i = 0; i < holdSecondTicks() + 1; ++i) {
        m = step(m, {}, map, world).next;
        world.tick = oneTickAfter(world.tick);
    }
    ASSERT_EQ(m.phase, MatchPhase::k_warmup);
    ASSERT_FALSE(m.flag_hold_ticks.empty());
    ASSERT_FALSE(m.agent_kills.empty()) << "hold points bank in warmup";
    world.flags = {};
    world.tick = atSeconds(1000);
    MatchStep const live = step(m, {}, map, world);
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_TRUE(live.next.flag_hold_ticks.empty());
    EXPECT_TRUE(live.next.agent_kills.empty());
}

// --- k_lives -----------------------------------------------------------------

// Lives rules `holder : others`, live, agents 1 on team 1, 2 and 3 on team 2, 4 on team 0, 5 on
// team 3 (above team_count 2).
struct LivesFixture {
    GameMap map = flatFloor();
    WorldState world =
        worldAt(atSeconds(0), {body(1, 1), body(2, 2), body(3, 2), body(4, 0), body(5, 3)});
    MatchState match;
    LivesFixture(std::uint32_t holder, std::uint32_t others, std::uint32_t lives = 20) {
        ModeRules rules = flagRules(teamLivesRules(), holder, others);
        rules.score_limit = lives;
        match = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}, {3, 2}}, map, world);
        match = step(match, {}, map, world).next;
        EXPECT_EQ(match.phase, MatchPhase::k_live);
    }
    MatchStep death(std::uint64_t killer, std::uint64_t victim) {
        world.tick = oneTickAfter(world.tick);
        return step(match, deaths({DeathEvent{.killer = killer, .victim = victim}}), map, world);
    }
};

TEST(StepMatchFlagLivesTest, AnEnemyCarriersKillCostsTheHolderValue) {
    LivesFixture f(5, 2);
    f.world.flags = {carriedBy(1, 2)};
    MatchStep const out = f.death(1, 2);
    EXPECT_EQ(out.next.team_scores[2], f.match.team_scores[2] - 5);
    EXPECT_EQ(out.next.team_scores[1], f.match.team_scores[1]);
}

TEST(StepMatchFlagLivesTest, AnEnemyNonCarriersKillCostsTheOthersValue) {
    LivesFixture f(5, 2);
    f.world.flags = {carriedBy(3, 1)};
    MatchStep const out = f.death(1, 2);
    EXPECT_EQ(out.next.team_scores[2], f.match.team_scores[2] - 2);
}

TEST(StepMatchFlagLivesTest, ASelfKillCostsOneEvenForACarrier) {
    LivesFixture f(5, 2);
    f.world.flags = {carriedBy(2, 1)};
    MatchStep const out = f.death(2, 2);
    EXPECT_EQ(out.next.team_scores[2], f.match.team_scores[2] - 1);
}

TEST(StepMatchFlagLivesTest, ATeamKillCostsOneWithOrWithoutAFlag) {
    {
        LivesFixture f(5, 2);
        f.world.flags = {carriedBy(3, 1)};
        EXPECT_EQ(f.death(3, 2).next.team_scores[2], f.match.team_scores[2] - 1) << "carrier";
    }
    {
        LivesFixture f(5, 2);
        EXPECT_EQ(f.death(3, 2).next.team_scores[2], f.match.team_scores[2] - 1) << "no flag";
    }
}

TEST(StepMatchFlagLivesTest, AVictimOutsideTheNumberedTeamsChangesNoLives) {
    for (std::uint64_t const victim : {std::uint64_t{4}, std::uint64_t{5}}) {
        LivesFixture f(5, 2);
        f.world.flags = {carriedBy(1, 2)};
        EXPECT_EQ(f.death(1, victim).next.team_scores, f.match.team_scores) << victim;
    }
}

TEST(StepMatchFlagLivesTest, ACostAboveTheLivesLeftLeavesZero) {
    LivesFixture f(5, 1, 3);
    f.world.flags = {carriedBy(1, 2)};
    EXPECT_EQ(f.death(1, 2).next.team_scores[2], 0);
}

TEST(StepMatchFlagLivesTest, AZeroMultiplierLeavesTheLivesUnchanged) {
    LivesFixture f(0, 0);
    f.world.flags = {carriedBy(1, 2)};
    EXPECT_EQ(f.death(1, 2).next.team_scores[2], f.match.team_scores[2]);
    f.world.flags = {};
    EXPECT_EQ(f.death(1, 2).next.team_scores[2], f.match.team_scores[2]);
}

TEST(StepMatchFlagLivesTest, AWarmupCarrierKillCostsNoLife) {
    GameMap const map = flatFloor();
    ModeRules rules = flagRules(teamLivesRules(), 3, 2);
    rules.warmup_s = 100;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const warm = recordTeams(withRules(rules, map, world), {{1, 1}, {2, 2}}, map, world);
    world.flags = {carriedBy(1, 2)};
    MatchStep const out = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world);
    ASSERT_EQ(out.next.phase, MatchPhase::k_warmup);
    EXPECT_EQ(out.next.team_scores, warm.team_scores);
}

// stepMatch step 5 gates k_lives on prev.phase: a death in the step that turns warmup into live
// costs no life, and the new live phase starts from startingScores.
TEST(StepMatchFlagLivesTest, ADeathInTheGoLiveStepCostsNoLife) {
    GameMap const map = flatFloor();
    ModeRules rules = flagRules(teamLivesRules(), 1, 1);
    rules.warmup_s = 1;
    std::vector<PlayerState> const bodies = {body(1, 1), body(2, 2)};
    WorldState const world0 = worldAt(atSeconds(0), bodies);
    MatchState const warm =
        recordTeams(withRules(rules, map, world0), {{1, 1}, {2, 2}}, map, world0);
    ASSERT_EQ(warm.phase, MatchPhase::k_warmup);
    MatchStep const live = step(warm, deaths({DeathEvent{.killer = 1, .victim = 2}}), map,
                                worldAt(atSeconds(1), bodies));
    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    EXPECT_EQ(live.next.team_scores, startingScores(rules));
}

// prev.phase again: a death in the step whose time limit ends the live phase still costs.
TEST(StepMatchFlagLivesTest, ADeathInTheStepTheTimeLimitEndsStillCosts) {
    LivesFixture f(3, 2);
    ModeRules rules = f.match.rules;
    rules.time_limit_s = 1;
    f.match = act(f.match, SetModeRules{rules}, f.map, f.world).next;
    f.match = step(f.match, {}, f.map, f.world).next;
    ASSERT_EQ(f.match.phase, MatchPhase::k_live);
    f.world.flags = {carriedBy(1, 2)};
    f.world.tick = atSeconds(1);
    MatchStep const out =
        step(f.match, deaths({DeathEvent{.killer = 1, .victim = 2}}), f.map, f.world);
    ASSERT_NE(out.next.phase, MatchPhase::k_live) << "the time limit ends the live phase";
    EXPECT_EQ(out.next.team_scores[2], f.match.team_scores[2] - 3);
}

// --- smoke ---------------------------------------------------------------------

TEST(StepMatchFlagScoreSmokeTest, FfaHoldThenKillsReachTheLimitForTheCarrier) {
    // ffa 10 : 0, hold 1: A (1) holds for two seconds, B (2) kills for nothing, A kills for ten.
    Teamless f(flagRules(teamlessKillsRules(12), 10, 0, 1));
    f.world.flags = {carriedBy(1)};
    idle(f, 2 * holdSecondTicks());
    EXPECT_EQ(killsOf(f.match, 1), 2);
    EXPECT_EQ(f.match.phase, MatchPhase::k_live);
    f.world.flags = {flagIn(FlagPhase::k_dropped, 1)};
    MatchStep const b = f.kills({DeathEvent{.killer = 2, .victim = 3}});
    EXPECT_EQ(b.next.agent_kills.count(2), 0u);
    EXPECT_EQ(b.next.phase, MatchPhase::k_live);
    f.world.flags = {carriedBy(1)};
    MatchStep const a = f.kills({DeathEvent{.killer = 1, .victim = 2}});
    EXPECT_GE(killsOf(a.next, 1), 12);
    EXPECT_EQ(a.next.phase, MatchPhase::k_intermission);
    std::optional<MatchEventData> const end = firstOf(a.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 1u);
}

// ---- event distances and the crater detail (stepMatch steps 2 and 3) ----

MatchStep stepWith(AnnounceFixture const& f, WorldStepEvents const& events,
                   StepDistances const* distances) {
    return stepMatch(f.match, events,
                     MatchContext{.map = f.map, .world = f.world, .distances = distances});
}

std::vector<MatchEventData> ofKind(std::vector<MatchEventData> const& events, MatchEventKind kind) {
    std::vector<MatchEventData> out;
    for (MatchEventData const& e : events) {
        if (e.kind == kind) out.push_back(e);
    }
    return out;
}

WorldStepEvents twoDeathsAndTwoFlagEvents() {
    WorldStepEvents e;
    e.deaths = {DeathEvent{.killer = 1, .victim = 2, .midair = true},
                DeathEvent{.killer = 2, .victim = 1, .midair = true}};
    e.flags = {FlagEvent{.kind = FlagEventKind::k_grabbed,
                         .agent = 1,
                         .flag_team = 2,
                         .origin = FlagEventOrigin::k_air},
               FlagEvent{.kind = FlagEventKind::k_returned,
                         .agent = 2,
                         .flag_team = 2,
                         .origin = FlagEventOrigin::k_ground}};
    return e;
}

TEST(StepMatchDistanceTest, WithoutDistancesEveryEventCarriesZero) {
    AnnounceFixture f;
    MatchStep const out = stepWith(f, twoDeathsAndTwoFlagEvents(), nullptr);
    ASSERT_EQ(ofKind(out.events, MatchEventKind::k_kill).size(), 2u);
    for (MatchEventData const& e : out.events) EXPECT_EQ(e.distance_mm, 0);
}

TEST(StepMatchDistanceTest, DistancesAreCopiedInEventOrder) {
    AnnounceFixture f;
    StepDistances const d{.death_mm = {1234, 5}, .flag_mm = {777, 42}};
    MatchStep const out = stepWith(f, twoDeathsAndTwoFlagEvents(), &d);
    std::vector<MatchEventData> const kills = ofKind(out.events, MatchEventKind::k_kill);
    ASSERT_EQ(kills.size(), 2u);
    EXPECT_EQ(kills[0].subject_agent, 2u);
    EXPECT_EQ(kills[0].distance_mm, 1234);
    EXPECT_EQ(kills[1].distance_mm, 5);
    std::optional<MatchEventData> const taken = firstOf(out.events, MatchEventKind::k_flag_taken);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->distance_mm, 777);
    std::optional<MatchEventData> const returned =
        firstOf(out.events, MatchEventKind::k_flag_returned);
    ASSERT_TRUE(returned.has_value());
    EXPECT_EQ(returned->distance_mm, 42);
}

TEST(StepMatchDistanceTest, AShorterListReadsZeroForTheMissingEntries) {
    AnnounceFixture f;
    StepDistances const d{.death_mm = {1234}, .flag_mm = {}};
    MatchStep const out = stepWith(f, twoDeathsAndTwoFlagEvents(), &d);
    std::vector<MatchEventData> const kills = ofKind(out.events, MatchEventKind::k_kill);
    ASSERT_EQ(kills.size(), 2u);
    EXPECT_EQ(kills[0].distance_mm, 1234);
    EXPECT_EQ(kills[1].distance_mm, 0);
    EXPECT_EQ(firstOf(out.events, MatchEventKind::k_flag_taken)->distance_mm, 0);
    EXPECT_EQ(firstOf(out.events, MatchEventKind::k_flag_returned)->distance_mm, 0);
}

std::uint8_t selfKillDetail(AnnounceFixture const& f, std::vector<DamageEvent> damage,
                            DamageSource cause) {
    WorldStepEvents e;
    e.damage = std::move(damage);
    e.deaths = {DeathEvent{.killer = 2, .victim = 2, .cause = cause}};
    MatchStep const out = stepWith(f, e, nullptr);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    return kill.has_value() ? kill->detail : std::uint8_t{0};
}

DamageEvent selfHit(DamageSource source, std::int32_t amount = 50) {
    DamageEvent d;
    d.source_owner = 2;
    d.target_agent = 2;
    d.amount = amount;
    d.source = source;
    if (source == DamageSource::k_explosion) d.weapon = weapon::WeaponType::k_thumper;
    return d;
}

TEST(StepMatchDistanceTest, ASelfKillOnASurfaceReadsCrater) {
    AnnounceFixture f;
    EXPECT_EQ(
        selfKillDetail(f, {selfHit(DamageSource::k_environment)}, DamageSource::k_environment),
        k_kill_detail_crater);
}

TEST(StepMatchDistanceTest, TheSuicideKeyReadsEnvironment) {
    AnnounceFixture f;
    EXPECT_EQ(selfKillDetail(f, {}, DamageSource::k_environment), k_kill_detail_environment);
}

TEST(StepMatchDistanceTest, AnOwnBlastNamesItsWeapon) {
    AnnounceFixture f;
    EXPECT_EQ(selfKillDetail(f, {selfHit(DamageSource::k_explosion)}, DamageSource::k_explosion),
              static_cast<std::uint8_t>(weapon::WeaponType::k_thumper));
}

TEST(StepMatchDistanceTest, AnOwnRoundWithoutAWeaponReadsEnvironment) {
    AnnounceFixture f;
    DamageEvent unnamed = selfHit(DamageSource::k_projectile);
    unnamed.weapon = weapon::WeaponType::k_none;
    EXPECT_EQ(selfKillDetail(f, {unnamed}, DamageSource::k_projectile), k_kill_detail_environment);
}

TEST(StepMatchDistanceTest, OnlyTheLastPositiveDamageDecidesTheCrater) {
    AnnounceFixture f;
    DamageEvent const surface = selfHit(DamageSource::k_environment);
    DamageEvent const blast = selfHit(DamageSource::k_explosion);
    DamageEvent const zero_blast = selfHit(DamageSource::k_explosion, 0);
    EXPECT_EQ(selfKillDetail(f, {blast, surface}, DamageSource::k_environment),
              k_kill_detail_crater);
    EXPECT_EQ(selfKillDetail(f, {surface, blast}, DamageSource::k_explosion),
              static_cast<std::uint8_t>(weapon::WeaponType::k_thumper));
    EXPECT_EQ(selfKillDetail(f, {surface, zero_blast}, DamageSource::k_environment),
              k_kill_detail_crater)
        << "a zero-amount hit does not count";
}

TEST(StepMatchDistanceTest, AnEnemyEnvironmentKillKeepsTheEnvironmentDetail) {
    AnnounceFixture f;
    WorldStepEvents e;
    e.damage = {selfHit(DamageSource::k_environment)};
    e.deaths = {DeathEvent{.killer = 1, .victim = 2, .cause = DamageSource::k_environment}};
    MatchStep const out = stepWith(f, e, nullptr);
    std::optional<MatchEventData> const kill = firstOf(out.events, MatchEventKind::k_kill);
    ASSERT_TRUE(kill.has_value());
    EXPECT_EQ(kill->detail, k_kill_detail_environment);
}

TEST(BankedLeaderTest, NobodyUnderNoneOrCaptureScoring) {
    GameMap const map = flatFloor();
    for (ScoringKind const kind : {ScoringKind::k_none, ScoringKind::k_captures}) {
        ModeRules rules = teamlessKillsRules(1);
        rules.scoring = kind;
        MatchState m = withRules(rules, map, worldAt(atSeconds(0)));
        m.agent_kills = {{4, 5}};
        EXPECT_FALSE(bankedLeader(m).has_value()) << static_cast<int>(kind);
    }
}

// Teamless k_kills rules with a time limit and no overtime, gone live at t = 0.
ModeRules timedTeamlessKillsRules(std::uint32_t score_limit, std::uint32_t time_limit_s) {
    ModeRules r = teamlessKillsRules(score_limit);
    r.time_limit_s = time_limit_s;
    r.overtime_min = 0;
    return r;
}

// Steps `f` to `limit_s` seconds with no events and returns that step.
MatchStep stepToSeconds(Teamless& f, std::int64_t limit_s) {
    f.world.tick = atSeconds(limit_s);
    MatchStep out = step(f.match, {}, f.map, f.world);
    f.match = out.next;
    return out;
}

void expectOneVerdict(MatchStep const& out, std::uint64_t subject, std::uint8_t detail) {
    std::vector<MatchEventKind> const k = kinds(out.events);
    EXPECT_EQ(std::count(k.begin(), k.end(), MatchEventKind::k_match_end), 1);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, subject);
    EXPECT_EQ(end->detail, detail);
    EXPECT_EQ(end->winner_team, 0);
}

TEST(StepMatchVerdictTest, ATeamlessTimeLimitNamesTheUniqueLeaderWithTheMarker) {
    for (std::uint64_t const leader : {std::uint64_t{2}, k_ego_agent_id}) {
        Teamless f(timedTeamlessKillsRules(100, 2));
        f.kills(
            {DeathEvent{.killer = leader, .victim = 3}, DeathEvent{.killer = leader, .victim = 1}});
        f.kills({DeathEvent{.killer = 1, .victim = 3}});
        ASSERT_EQ(f.match.phase, MatchPhase::k_live);
        MatchStep const out = stepToSeconds(f, 2);
        EXPECT_EQ(out.next.phase, MatchPhase::k_intermission) << leader;
        expectOneVerdict(out, leader, k_verdict_detail_winner);
    }
}

TEST(StepMatchVerdictTest, ATeamlessTimeLimitWithASharedTopNamesNobody) {
    Teamless f(timedTeamlessKillsRules(100, 2));
    f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    MatchStep const out = stepToSeconds(f, 2);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    expectOneVerdict(out, 0, 0);
}

TEST(StepMatchVerdictTest, ATeamlessTimeLimitWithoutKillsNamesNobody) {
    Teamless f(timedTeamlessKillsRules(100, 2));
    MatchStep const out = stepToSeconds(f, 2);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission);
    expectOneVerdict(out, 0, 0);
}

TEST(StepMatchVerdictTest, ATeamlessScoreLimitNamesTheUniqueLeaderWithTheMarker) {
    for (std::uint64_t const leader : {std::uint64_t{3}, k_ego_agent_id}) {
        Teamless f(teamlessKillsRules(2));
        f.kills({DeathEvent{.killer = leader, .victim = 1}});
        MatchStep const out = f.kills({DeathEvent{.killer = leader, .victim = 2}});
        EXPECT_EQ(out.next.phase, MatchPhase::k_intermission) << leader;
        expectOneVerdict(out, leader, k_verdict_detail_winner);
    }
}

TEST(StepMatchVerdictTest, ATeamlessScoreLimitReachedOnASharedTopEndsWithoutAWinner) {
    Teamless f(teamlessKillsRules(2));
    f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    MatchStep const out =
        f.kills({DeathEvent{.killer = 1, .victim = 3}, DeathEvent{.killer = 2, .victim = 3}});
    ASSERT_EQ(killsOf(out.next, 1), killsOf(out.next, 2));
    ASSERT_GE(killsOf(out.next, 1), 2);
    EXPECT_EQ(out.next.phase, MatchPhase::k_intermission) << "the match still ends";
    expectOneVerdict(out, 0, 0);
}

TEST(StepMatchVerdictTest, ATeamTimeLimitEndCarriesNoSubjectAndNoMarker) {
    GameMap const map = flatFloor();
    ModeRules rules = teamKillsRules();
    rules.score_limit = 100;
    rules.time_limit_s = 1;
    rules.overtime_min = 0;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(rules, map, world);
    world.tick = atNs(k_physics_tick_ns);
    MatchState const scored =
        step(prev, deaths({DeathEvent{.killer = 1, .victim = 2}}), map, world).next;
    world.tick = atSeconds(1);
    MatchStep const out = step(scored, {}, map, world);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->detail, 0);
    EXPECT_EQ(end->winner_team, 1);
}

TEST(StepMatchVerdictTest, ADuelSetWinCarriesTheWinnerAndTheMarker) {
    for (std::uint64_t const winner : {std::uint64_t{1}, k_ego_agent_id}) {
        ModeRules rules = duelRules();
        rules.score_limit = 1;
        LiveRound r(rules, {winner, 2});
        MatchStep const out = r.advance(deaths({DeathEvent{.killer = winner, .victim = 2}}));
        std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
        ASSERT_TRUE(end.has_value()) << winner;
        EXPECT_EQ(end->subject_agent, winner);
        EXPECT_EQ(end->detail, k_verdict_detail_winner);
    }
}

TEST(StepMatchVerdictTest, ASliceWarsCaptureCarriesTheHolderAndTheMarker) {
    GameMap const map = sliceWarsMap();
    std::vector<PlayerState> bodies = {body(1, 1, -1500.0, 0.0), body(2, 2, 1500.0, 0.0)};
    LiveRound r(sliceWarsRules(), {1, 2}, map, bodies);
    ASSERT_TRUE(r.match.slice_wars_active);
    FlagState carried;
    carried.spawn.team_id = 1;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 2;  // team 2, inside its own open spawn zone at the front
    r.now = oneTickAfter(r.now);
    WorldState world = r.world();
    world.flags = {carried};
    MatchStep const out = step(r.match, {}, map, world);
    std::optional<MatchEventData> const end = firstOf(out.events, MatchEventKind::k_match_end);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 2u);
    EXPECT_EQ(end->detail, k_verdict_detail_winner);
}

TEST(StepMatchVerdictTest, AMapEndWithAWinnerCarriesTheMarker) {
    for (std::uint64_t const winner : {std::uint64_t{1}, k_ego_agent_id}) {
        LiveRound r(duelMapRules(1, 0), {winner, 2});
        MatchStep const out = winRound(r, winner, 2);
        std::optional<MatchEventData> const e = firstOf(out.events, MatchEventKind::k_map_end);
        ASSERT_TRUE(e.has_value()) << winner;
        EXPECT_EQ(e->subject_agent, winner);
        EXPECT_EQ(e->detail, k_verdict_detail_winner);
    }
}

TEST(StepMatchVerdictTest, AMapEndWithoutAWinnerCarriesNoSubjectAndNoMarker) {
    GameMap const map = flatFloor();
    ModeRules rules = duelMapRules(0, 10);
    rules.warmup_s = 100;
    MatchState const warm = roundBasedWithLadder(rules, {}, map, worldAt(atSeconds(0)));
    MatchStep const out = step(warm, {}, map, worldAt(atSeconds(10)));
    ASSERT_TRUE(out.next.map_over);
    ASSERT_FALSE(out.next.map_winner.has_value()) << "setup: no candidate";
    std::optional<MatchEventData> const e = firstOf(out.events, MatchEventKind::k_map_end);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->subject_agent, 0u);
    EXPECT_EQ(e->detail, 0);
}

// ============================================================================
// stepMatch: zone flags
// ============================================================================

constexpr std::size_t k_capture_zone = 0;
constexpr std::size_t k_flag_zone = 1;

// flatFloor with a capture zone authored for team 2 and a flag zone nobody owns.
GameMap ownedZonesMap() {
    GameMap map = flatFloor();
    map.zones.resize(2);
    map.zones[k_capture_zone].kind = MapZoneKind::k_capture;
    map.zones[k_capture_zone].owner_team = 2;
    map.zones[k_flag_zone].kind = MapZoneKind::k_flag;
    return map;
}

FlagState zoneFlagOf(std::size_t zone, std::uint8_t owner) {
    FlagState f;
    f.spawn.team_id = 0;
    f.spawn.zone_index = static_cast<std::int32_t>(zone);
    f.live.owner_team = owner;
    return f;
}

FlagEvent captureBy(std::uint64_t agent, std::uint8_t agent_team, std::uint8_t flag_team,
                    std::int32_t zone_index = k_flag_no_zone) {
    return FlagEvent{.kind = FlagEventKind::k_captured,
                     .agent = agent,
                     .flag_team = flag_team,
                     .agent_team = agent_team,
                     .zone_index = zone_index};
}

// Steps `m` one tick after `*world` per owner and expects the flag's zone to follow it.
void expectZoneFollowsItsFlag(MatchState m, GameMap const& map, WorldState* world) {
    MatchPhase const phase = m.phase;
    for (std::uint8_t const owner : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{0}}) {
        SCOPED_TRACE(int{owner});
        world->tick = oneTickAfter(world->tick);
        world->flags = {zoneFlagOf(k_flag_zone, owner)};
        m = step(m, {}, map, *world).next;
        ASSERT_EQ(m.phase, phase) << "setup";
        ASSERT_EQ(m.zone_owners.size(), map.zones.size());
        EXPECT_EQ(m.zone_owners[k_flag_zone], owner);
        EXPECT_EQ(m.zone_owners[k_capture_zone], 2) << "no flag names this zone";
    }
}

TEST(StepMatchZoneOwnersTest, AZoneFollowsItsFlagsOwnerInWarmupLiveAndIntermission) {
    GameMap const map = ownedZonesMap();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    {
        SCOPED_TRACE("warmup");
        ModeRules rules = captureRules();
        rules.warmup_s = 10;
        MatchState const warmup = withRules(rules, map, world);
        ASSERT_EQ(warmup.phase, MatchPhase::k_warmup);
        expectZoneFollowsItsFlag(warmup, map, &world);
    }
    {
        SCOPED_TRACE("live");
        world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
        expectZoneFollowsItsFlag(liveContinuous(captureRules(), map, world), map, &world);
    }
    {
        SCOPED_TRACE("intermission");
        world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
        MatchState const live = liveContinuous(timedCaptureRules(0), map, world);
        world.tick = atSeconds(1);
        MatchState const over = step(live, {}, map, world).next;
        ASSERT_EQ(over.phase, MatchPhase::k_intermission);
        expectZoneFollowsItsFlag(over, map, &world);
    }
}

TEST(StepMatchZoneOwnersTest, AFlagNamingNoZoneOfTheMapChangesNoOwner) {
    GameMap const map = ownedZonesMap();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState const prev = liveContinuous(captureRules(), map, world);
    FlagState unlinked = zoneFlagOf(0, 1);
    unlinked.spawn.zone_index = k_flag_no_zone;
    world.flags = {zoneFlagOf(prev.zone_owners.size(), 1), unlinked};
    world.tick = oneTickAfter(world.tick);
    EXPECT_EQ(step(prev, {}, map, world).next.zone_owners, prev.zone_owners);
}

TEST(StepMatchZoneOwnersTest, RoamLeavesTheOwnersAlone) {
    GameMap const map = ownedZonesMap();
    WorldState world = worldAt(atSeconds(0), {body(1, 1)});
    MatchState const prev = withRules(roamRules(), map, world);
    world.flags = {zoneFlagOf(k_flag_zone, 1)};
    EXPECT_EQ(step(prev, {}, map, world).next.zone_owners, prev.zone_owners);
}

TEST(StepMatchZoneOwnersTest, GoingLiveMakesTheZoneNeutralAlthoughItsFlagIsStillOwned) {
    GameMap const map = ownedZonesMap();
    ModeRules rules = captureRules();
    rules.warmup_s = 1;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    world.flags = {zoneFlagOf(k_flag_zone, 1)};
    MatchState const warmup = step(withRules(rules, map, world), {}, map, world).next;
    ASSERT_EQ(warmup.phase, MatchPhase::k_warmup);
    ASSERT_EQ(warmup.zone_owners[k_flag_zone], 1);

    world.tick = atSeconds(1);
    MatchStep const live = step(warmup, {}, map, world);

    ASSERT_EQ(live.next.phase, MatchPhase::k_live);
    ASSERT_TRUE(hasEdit(live.edits, ResetFlags{}));
    EXPECT_EQ(live.next.zone_owners[k_flag_zone], 0);
    EXPECT_EQ(live.next.zone_owners[k_capture_zone], 2);
}

TEST(StepMatchZoneOwnersTest, SetModeRulesGivesTheAuthoredOwnerUntilTheNextStepReadsTheFlag) {
    GameMap const map = ownedZonesMap();
    ModeRules rules = captureRules();
    rules.warmup_s = 10;
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    world.flags = {zoneFlagOf(k_flag_zone, 1)};
    MatchState const owned = step(withRules(rules, map, world), {}, map, world).next;
    ASSERT_EQ(owned.zone_owners[k_flag_zone], 1);

    MatchState const again = act(owned, SetModeRules{rules}, map, world).next;
    EXPECT_EQ(again.zone_owners[k_flag_zone], 0);
    world.tick = oneTickAfter(world.tick);
    EXPECT_EQ(step(again, {}, map, world).next.zone_owners[k_flag_zone], 1);
}

TEST(StepMatchZoneFlagTest, AZoneCaptureBanksNothingAndATeamFlagsCaptureInTheSameStepBanksOne) {
    GameMap const map = ownedZonesMap();
    WorldState const world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    FlagEvent const zone = captureBy(1, 1, 0, static_cast<std::int32_t>(k_flag_zone));
    FlagEvent const team = captureBy(1, 1, 2);
    ModeRules warmup_rules = captureRules();
    warmup_rules.warmup_s = 10;
    for (MatchState const& prev :
         {liveContinuous(captureRules(), map, world), withRules(warmup_rules, map, world)}) {
        SCOPED_TRACE(static_cast<int>(prev.phase));
        EXPECT_EQ(step(prev, flagEvents({zone}), map, world).next.team_scores, prev.team_scores);
        auto one_more = prev.team_scores;
        one_more[1] += 1;
        EXPECT_EQ(step(prev, flagEvents({zone, team}), map, world).next.team_scores, one_more);
        EXPECT_EQ(step(prev, flagEvents({team, zone}), map, world).next.team_scores, one_more);
    }
}

TEST(StepMatchZoneFlagTest, TheTimeLimitDecidesWithACarriedZoneFlagAsWithNoFlagCarried) {
    GameMap const map = flatFloor();
    for (std::int64_t const team2_score : {0, 1, 2}) {
        for (std::uint64_t const holder : {std::uint64_t{1}, std::uint64_t{2}}) {
            SCOPED_TRACE(::testing::Message() << "score " << team2_score << " holder " << holder);
            WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
            MatchState m = liveContinuous(timedCaptureRules(1), map, world);
            m.team_scores[1] = 1;
            m.team_scores[2] = team2_score;
            world.tick = atSeconds(1);
            MatchStep const without = step(m, {}, map, world);
            FlagState carried = zoneFlagOf(0, 0);
            carried.live.phase = FlagPhase::k_carried;
            carried.live.holder = holder;
            world.flags = {carried};
            MatchStep const with = step(m, {}, map, world);

            EXPECT_TRUE(sameStep(with, without));
            EXPECT_EQ(with.next.overtime,
                      team2_score == 1 ? OvertimeKind::k_sudden_death : OvertimeKind::k_none);
            EXPECT_EQ(with.next.phase,
                      team2_score == 1 ? MatchPhase::k_live : MatchPhase::k_intermission);
        }
    }
}

TEST(StepMatchZoneFlagTest, FlagHeldWaitsForTheTeamFlagAndNotForAZoneFlag) {
    GameMap const map = flatFloor();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2), body(4, 2)});
    MatchState m =
        recordTeams(liveContinuous(timedCaptureRules(1), map, world), {{4, 2}}, map, world);
    m.team_scores[1] = 1;
    FlagState zone = zoneFlagOf(0, 0);
    zone.live.phase = FlagPhase::k_carried;
    zone.live.holder = 4;
    FlagState team;
    team.spawn.team_id = 1;
    team.live.phase = FlagPhase::k_carried;
    team.live.holder = 2;
    world.flags = {zone, team};
    world.tick = atSeconds(1);
    MatchStep const held = step(m, {}, map, world);
    EXPECT_EQ(held.next.phase, MatchPhase::k_live);
    EXPECT_EQ(held.next.overtime, OvertimeKind::k_flag_held);

    world.flags[1].live.phase = FlagPhase::k_dropped;
    world.tick = oneTickAfter(world.tick);
    EXPECT_EQ(step(held.next, {}, map, world).next.phase, MatchPhase::k_intermission);
}

// A live capture match on ownedZonesMap() whose flag zone `owner` holds.
struct OwnedZone {
    GameMap map = ownedZonesMap();
    WorldState world = worldAt(atSeconds(0), {body(1, 1), body(2, 2)});
    MatchState match;
    explicit OwnedZone(std::uint8_t owner) {
        match = liveContinuous(captureRules(), map, world);
        nextTick(owner);
        match = step(match, {}, map, world).next;
        EXPECT_EQ(match.zone_owners[k_flag_zone], owner) << "test setup";
        nextTick(owner);
    }
    // The world after the next step, in which the zone's flag belongs to `owner`.
    void nextTick(std::uint8_t owner) {
        world.tick = oneTickAfter(world.tick);
        world.flags = {zoneFlagOf(k_flag_zone, owner)};
    }
    MatchStep stepWith(std::vector<FlagEvent> events) const {
        return step(match, flagEvents(std::move(events)), map, world);
    }
};

FlagEvent zoneEvent(FlagEventKind kind, FlagEventOrigin origin, std::uint64_t agent) {
    return FlagEvent{.kind = kind,
                     .agent = agent,
                     .flag_team = 0,
                     .agent_team = static_cast<std::uint8_t>(agent),
                     .origin = origin,
                     .zone_index = static_cast<std::int32_t>(k_flag_zone)};
}

TEST(StepMatchZoneFlagTest, EveryEventOfAZoneFlagNamesItsZoneAndTheZonesOwner) {
    struct Case {
        FlagEventKind kind;
        FlagEventOrigin origin;
        std::uint64_t agent;
        MatchEventKind announced;
    };
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        OwnedZone const z(owner);
        for (Case const c : {Case{FlagEventKind::k_grabbed, FlagEventOrigin::k_stand, 1,
                                  MatchEventKind::k_flag_taken},
                             Case{FlagEventKind::k_grabbed, FlagEventOrigin::k_ground, 1,
                                  MatchEventKind::k_flag_taken},
                             Case{FlagEventKind::k_grabbed, FlagEventOrigin::k_air, 1,
                                  MatchEventKind::k_flag_taken},
                             Case{FlagEventKind::k_dropped, FlagEventOrigin::k_none, 1,
                                  MatchEventKind::k_flag_dropped},
                             Case{FlagEventKind::k_thrown, FlagEventOrigin::k_none, 1,
                                  MatchEventKind::k_flag_dropped},
                             Case{FlagEventKind::k_returned, FlagEventOrigin::k_ground, 2,
                                  MatchEventKind::k_flag_returned},
                             Case{FlagEventKind::k_returned, FlagEventOrigin::k_air, 2,
                                  MatchEventKind::k_flag_returned},
                             Case{FlagEventKind::k_returned, FlagEventOrigin::k_timer, 0,
                                  MatchEventKind::k_flag_returned}}) {
            SCOPED_TRACE(::testing::Message()
                         << "owner " << int{owner} << " kind " << static_cast<int>(c.kind)
                         << " origin " << static_cast<int>(c.origin));
            MatchStep const out = z.stepWith({zoneEvent(c.kind, c.origin, c.agent)});
            ASSERT_EQ(out.events.size(), 1u);
            EXPECT_EQ(out.events[0].kind, c.announced);
            EXPECT_EQ(out.events[0].subject_agent, c.agent);
            EXPECT_EQ(out.events[0].winner_team, owner);
            EXPECT_EQ(out.events[0].zone_index, static_cast<std::int32_t>(k_flag_zone));
        }
    }
}

TEST(StepMatchZoneFlagTest, ACaptureNamesTheTeamThatLosesTheZone) {
    for (std::uint8_t const loser : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{loser});
        std::uint8_t const capturer = loser == 1 ? 2 : 1;
        OwnedZone z(loser);
        z.world.flags = {zoneFlagOf(k_flag_zone, capturer)};  // the step gave it to the capturer
        MatchStep const out =
            z.stepWith({captureBy(capturer, capturer, 0, static_cast<std::int32_t>(k_flag_zone))});
        ASSERT_EQ(out.next.zone_owners[k_flag_zone], capturer);
        ASSERT_EQ(out.events.size(), 1u);
        EXPECT_EQ(out.events[0].kind, MatchEventKind::k_flag_captured);
        EXPECT_EQ(out.events[0].subject_agent, capturer);
        EXPECT_EQ(out.events[0].winner_team, loser);
        EXPECT_EQ(out.events[0].zone_index, static_cast<std::int32_t>(k_flag_zone));
    }
}

TEST(StepMatchZoneFlagTest, AGrabInTheStepOfTheCaptureNamesTheOwnerBeforeItAndTheNextTheNewOne) {
    OwnedZone z(2);
    z.world.flags = {zoneFlagOf(k_flag_zone, 1)};
    FlagEvent const grab = zoneEvent(FlagEventKind::k_grabbed, FlagEventOrigin::k_stand, 2);
    MatchStep const out =
        z.stepWith({captureBy(1, 1, 0, static_cast<std::int32_t>(k_flag_zone)), grab});
    ASSERT_EQ(out.events.size(), 2u);
    EXPECT_EQ(out.events[0].winner_team, 2);
    EXPECT_EQ(out.events[1].winner_team, 2);

    z.match = out.next;
    z.nextTick(1);
    MatchStep const later = z.stepWith({grab});
    ASSERT_EQ(later.events.size(), 1u);
    EXPECT_EQ(later.events[0].winner_team, 1);
}

TEST(StepMatchZoneFlagTest, AnEventNamingNoZoneOfTheMapKeepsItsFlagTeamAndItsZoneIndex) {
    OwnedZone const z(1);
    FlagEvent grab = zoneEvent(FlagEventKind::k_grabbed, FlagEventOrigin::k_stand, 1);
    grab.flag_team = 2;
    grab.zone_index = static_cast<std::int32_t>(z.match.zone_owners.size());
    MatchStep const out = z.stepWith({grab});
    ASSERT_EQ(out.events.size(), 1u);
    EXPECT_EQ(out.events[0].winner_team, 2);
    EXPECT_EQ(out.events[0].zone_index, grab.zone_index);
}

TEST(StepMatchZoneFlagTest, TeamAndMercFlagsBesideAZoneFlagNameTheirOwnTeamAndNoZone) {
    OwnedZone const z(2);
    auto const grab_of = [](std::uint8_t flag_team) {
        return FlagEvent{.kind = FlagEventKind::k_grabbed,
                         .agent = 1,
                         .flag_team = flag_team,
                         .origin = FlagEventOrigin::k_stand};
    };
    MatchStep const out =
        z.stepWith({zoneEvent(FlagEventKind::k_grabbed, FlagEventOrigin::k_stand, 1), grab_of(1),
                    grab_of(2), grab_of(0)});
    ASSERT_EQ(out.events.size(), 4u);
    EXPECT_EQ(out.events[0].winner_team, 2);
    EXPECT_EQ(out.events[0].zone_index, static_cast<std::int32_t>(k_flag_zone));
    std::size_t at = 1;
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{0}}) {
        EXPECT_EQ(out.events[at].winner_team, team);
        EXPECT_EQ(out.events[at].zone_index, k_flag_no_zone) << "flag of team " << int{team};
        ++at;
    }
}

}  // namespace
}  // namespace unbound
