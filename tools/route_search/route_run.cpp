/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_run.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

/// \brief A feet position in world mm, as doubles for the follower's geometry.
struct Feet {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief The feet of `agent`, world mm.
Feet feetOf(PlayerState const& agent) {
    return Feet{static_cast<double>(toMillimeters(agent.live.body.position.x)),
                static_cast<double>(toMillimeters(agent.live.body.position.y)),
                static_cast<double>(toMillimeters(agent.live.body.position.z))};
}

/// \brief The surface height under (x, y), mm (spawnSurfaceHeight).
double surfaceZ(GameMap const& map, double x, double y) {
    return toMillimetersF64(spawnSurfaceHeight(map, x * mm, y * mm));
}

/// \brief The horizontal velocity of `agent`, mm/s.
std::pair<double, double> planVelocity(PlayerState const& agent) {
    return {static_cast<double>(agent.live.body.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(agent.live.body.velocity.y.numerical_value_in(mm / s))};
}

/// \brief Whether `leg` is a final leg (the enemy stand A or the own stand A+R+1).
bool isFinalLeg(Route const& route, std::size_t leg) {
    std::size_t const a = route.approach.size();
    return leg == a || leg == a + route.ret.size() + 1;
}

/// \brief The target of `leg` in world mm (waypoints at z 0).
StandPoint legTarget(Route const& route, RouteStands const& stands, std::size_t leg) {
    std::size_t const a = route.approach.size();
    if (leg < a) return StandPoint{route.approach[leg].x_mm, route.approach[leg].y_mm, 0};
    if (leg == a) return stands.enemy;
    if (leg <= a + route.ret.size()) {
        RouteWaypoint const& w = route.ret[leg - a - 1];
        return StandPoint{w.x_mm, w.y_mm, 0};
    }
    return stands.own;
}

/// \brief The yaw quantum from `f` toward `t` in plan.
std::uint16_t yawToward(Feet const& f, StandPoint const& t) {
    return yawToQuantum(
        std::atan2(static_cast<double>(t.y_mm) - f.y, static_cast<double>(t.x_mm) - f.x));
}

/// \brief The gap from `f` to the touch cylinder of the stand `s`, whole mm (RouteScore).
std::int64_t standGap(Feet const& f, StandPoint const& s) {
    double const horizontal =
        std::hypot(f.x - static_cast<double>(s.x_mm), f.y - static_cast<double>(s.y_mm));
    double const h = std::max(0.0, horizontal - k_flag_grab_radius_mm.numerical_value_in(mm));
    double const v = std::max(0.0, std::abs(f.z - static_cast<double>(s.z_mm)) -
                                       k_flag_grab_half_height_mm.numerical_value_in(mm));
    return std::llround(std::hypot(h, v));
}

/// \brief The ego agent of `world`, or nullptr when its body is gone.
PlayerState const* egoOf(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) return &a;
    }
    return nullptr;
}

/// \brief A trace row holding `agent`'s sample at `tick`, input fields false/0.
RouteTraceRow sampleRow(std::int32_t tick, PlayerState const& agent, FollowerState const& state) {
    RouteTraceRow row;
    row.tick = tick;
    row.x_mm = toMillimeters(agent.live.body.position.x);
    row.y_mm = toMillimeters(agent.live.body.position.y);
    row.z_mm = toMillimeters(agent.live.body.position.z);
    row.vx_mm_s = static_cast<std::int64_t>(agent.live.body.velocity.x.numerical_value_in(mm / s));
    row.vy_mm_s = static_cast<std::int64_t>(agent.live.body.velocity.y.numerical_value_in(mm / s));
    row.vz_mm_s = static_cast<std::int64_t>(agent.live.body.velocity.z.numerical_value_in(mm / s));
    row.energy = agent.live.vitals.energy;
    row.shield = agent.live.vitals.shield;
    row.armor = agent.live.vitals.armor;
    row.grounded = agent.live.body.grounded;
    row.leg = static_cast<std::int32_t>(state.leg);
    row.carrying = state.carrying;
    return row;
}

/// \brief The tier of a finished rollout (RouteScore).
std::int32_t tierOf(RouteScore const& score, std::int32_t armor_budget_pct) {
    bool const lost = score.end == RouteEnd::k_lost_body;
    if (score.capture_tick >= 0) {
        std::int64_t const lost_armor =
            static_cast<std::int64_t>(score.start_armor) - score.end_armor;
        return lost_armor * 100 <= static_cast<std::int64_t>(score.start_armor) * armor_budget_pct
                   ? 5
                   : 4;
    }
    if (score.grab_tick >= 0) return lost ? 2 : 3;
    return lost ? 0 : 1;
}

}  // namespace

std::optional<RouteStands> routeStands(GameMap const& map, std::uint8_t team) {
    std::optional<StandPoint> own;
    std::optional<StandPoint> enemy;
    auto const other = static_cast<std::uint8_t>(3 - team);
    for (FlagState const& flag : initialFlags(map)) {
        StandPoint const p{toMillimeters(flag.spawn.stand.x), toMillimeters(flag.spawn.stand.y),
                           toMillimeters(flag.spawn.stand.z)};
        if (flag.spawn.team_id == team && !own) own = p;
        if (flag.spawn.team_id == other && !enemy) enemy = p;
    }
    if (!own || !enemy) return std::nullopt;
    return RouteStands{*own, *enemy};
}

FollowerState startFollower(Route const& route) {
    FollowerState state;
    state.disc_pending = route.policies[0].disc;
    return state;
}

PlayerInputState followRoute(Route const& route, RouteStands const& stands, GameMap const& map,
                             PlayerState const& agent, std::int32_t max_energy,
                             FollowerState* state) {
    Feet const f = feetOf(agent);
    if (!isFinalLeg(route, state->leg) && state->leg_ticks >= route.limits.min_leg_ticks) {
        StandPoint const w = legTarget(route, stands, state->leg);
        double const plan =
            std::hypot(static_cast<double>(w.x_mm) - f.x, static_cast<double>(w.y_mm) - f.y);
        if (plan < static_cast<double>(k_leg_radius_mm)) {
            ++state->leg;
            state->leg_ticks = 0;
            if (route.policies[state->leg].disc) state->disc_pending = true;
        }
    }
    StandPoint const t = legTarget(route, stands, state->leg);
    LegPolicy const& policy = route.policies[state->leg];
    double const dx_t = static_cast<double>(t.x_mm) - f.x;
    double const dy_t = static_cast<double>(t.y_mm) - f.y;
    double const plan = std::hypot(dx_t, dy_t);

    std::uint16_t const want = yawToward(f, t);
    if (!state->yaw_set) {
        state->yaw = want;
        state->yaw_set = true;
    }
    int diff = static_cast<std::int16_t>(static_cast<std::uint16_t>(want - state->yaw));
    diff = std::clamp(diff, -route.limits.max_yaw_step, route.limits.max_yaw_step);
    state->yaw = static_cast<std::uint16_t>(state->yaw + diff);

    PlayerInputState in;
    in.controls.view_yaw = state->yaw;
    in.controls.view_pitch = 0;
    in.controls.move_forward = true;
    in.controls.ski_held = true;

    std::int64_t const energy = agent.live.vitals.energy;
    std::int64_t const max_e = max_energy;
    if (!state->jetting && energy * 100 > max_e * policy.jet_on_pct) state->jetting = true;
    if (state->jetting && energy * 100 < max_e * policy.jet_off_pct) state->jetting = false;
    bool jet = state->jetting;

    if (isFinalLeg(route, state->leg) && plan < static_cast<double>(k_final_zone_mm)) {
        std::int32_t const arrive_dz = state->leg == route.approach.size()
                                           ? route.enemy_arrive_dz_mm
                                           : route.home_arrive_dz_mm;
        double const tz = static_cast<double>(t.z_mm) + arrive_dz;
        if (f.z < tz && energy > 0) jet = true;
        if (f.z > tz + static_cast<double>(k_arrive_band_mm)) jet = false;
        if (plan > 0.0) {
            double const ux = dx_t / plan;
            double const uy = dy_t / plan;
            auto const [vx, vy] = planVelocity(agent);
            double const cross_left = vx * -uy + vy * ux;
            if (cross_left > static_cast<double>(k_drift_threshold_mm_s))
                in.controls.move_right = true;
            if (cross_left < -static_cast<double>(k_drift_threshold_mm_s))
                in.controls.move_left = true;
        }
    }
    in.controls.jet_held = jet;
    in.controls.thrust_z = jet ? 1 : 0;

    if (state->jump_in == 0) in.intents.jump_pressed = true;
    if (state->jump_in >= 0) --state->jump_in;

    if (state->disc_pending &&
        f.z - surfaceZ(map, f.x, f.y) < static_cast<double>(k_disc_surface_mm) &&
        static_cast<std::int64_t>(agent.live.vitals.shield) * 100 >=
            static_cast<std::int64_t>(k_shield_max_hitpoints) * k_disc_min_shield_pct) {
        double const h = yawFromQuantum(state->yaw);
        double const ax = f.x - std::cos(h) * static_cast<double>(k_disc_aim_behind_mm);
        double const ay = f.y - std::sin(h) * static_cast<double>(k_disc_aim_behind_mm);
        in.intents.fire_pressed = true;
        in.controls.fire_held = true;
        in.controls.aim_target = Vec3Point<ExactLength>{
            exactLengthFromMm(std::llround(ax)), exactLengthFromMm(std::llround(ay)),
            exactLengthFromMm(std::llround(surfaceZ(map, ax, ay)))};
        state->disc_pending = false;
        state->jump_in = k_disc_jump_delay_ticks - 1;
    }
    ++state->leg_ticks;
    return in;
}

void noteFlagEvents(Route const& route, std::span<FlagEvent const> events, std::uint64_t agent_id,
                    FollowerState* state) {
    for (FlagEvent const& event : events) {
        if (event.agent != agent_id || event.kind != FlagEventKind::k_grabbed) continue;
        state->carrying = true;
        state->leg = route.approach.size() + 1;
        state->leg_ticks = 0;
    }
}

RolloutResult rollRoute(GameMap const& map, Route const& route, RolloutOptions const& options) {
    RolloutResult result;
    RouteScore& score = result.score;
    RouteStands const stands = *routeStands(map, route.team);

    PlayerState body = makeSpawnState(map, static_cast<double>(route.spawn_x_mm),
                                      static_cast<double>(route.spawn_y_mm),
                                      Loadout{route.suit, route.weapons}, 0 * ns);
    body.spawn.agent_id = k_ego_agent_id;
    body.spawn.team_id = route.team;
    std::int32_t const max_energy = body.live.vitals.energy;

    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(body);
    world.flags = initialFlags(map);

    PlayerInputState idle;
    idle.controls.view_yaw = yawToward(feetOf(body), legTarget(route, stands, 0));
    for (std::int32_t i = 0; i < k_settle_ticks; ++i) {
        WorldInput input;
        input.agent_inputs.emplace_back(idle);
        world = stepWorld(world, input, map);
        PlayerState const* a = egoOf(world);
        if (a == nullptr || a->live.body.grounded) break;
    }
    if (egoOf(world) == nullptr) {
        score.tier = 0;
        score.end = RouteEnd::k_lost_body;
        score.min_gap_enemy_mm = standGap(feetOf(body), stands.enemy);
        return result;
    }

    score.start_armor = egoOf(world)->live.vitals.armor;
    score.end_armor = score.start_armor;
    score.min_gap_enemy_mm = std::numeric_limits<std::int64_t>::max();
    FollowerState follower = startFollower(route);
    std::vector<std::pair<std::int64_t, std::int64_t>> history;
    history.reserve(static_cast<std::size_t>(k_max_rollout_ticks) + 1);
    bool lost = false;
    bool stalled = false;
    std::int64_t last_home_gap = 0;

    auto score_sample = [&](PlayerState const& a) {
        Feet const f = feetOf(a);
        auto const [vx, vy] = planVelocity(a);
        score.max_hspeed_mm_s = std::max(
            score.max_hspeed_mm_s, static_cast<std::int64_t>(std::llround(std::hypot(vx, vy))));
        last_home_gap = standGap(f, stands.own);
        if (score.grab_tick < 0) {
            score.min_gap_enemy_mm = std::min(score.min_gap_enemy_mm, standGap(f, stands.enemy));
        } else {
            score.min_gap_home_mm = std::min(score.min_gap_home_mm, last_home_gap);
        }
        score.end_armor = a.live.vitals.armor;
    };

    for (std::int32_t t = 0; t < k_max_rollout_ticks; ++t) {
        PlayerState const& a = *egoOf(world);
        score_sample(a);
        history.emplace_back(toMillimeters(a.live.body.position.x),
                             toMillimeters(a.live.body.position.y));
        StandPoint const target = legTarget(route, stands, follower.leg);
        Feet const f = feetOf(a);
        bool const near_stand =
            isFinalLeg(route, follower.leg) && std::hypot(static_cast<double>(target.x_mm) - f.x,
                                                          static_cast<double>(target.y_mm) - f.y) <
                                                   static_cast<double>(k_final_zone_mm);
        if (!near_stand && t >= k_stall_window_ticks) {
            auto const& back = history[static_cast<std::size_t>(t - k_stall_window_ticks)];
            double const moved =
                std::hypot(static_cast<double>(history.back().first - back.first),
                           static_cast<double>(history.back().second - back.second));
            if (moved < static_cast<double>(k_stall_min_motion_mm)) {
                stalled = true;
                break;
            }
        }
        PlayerInputState const in = followRoute(route, stands, map, a, max_energy, &follower);
        if (options.keep_trace) {
            RouteTraceRow row = sampleRow(t, a, follower);
            row.view_yaw = in.controls.view_yaw;
            row.jet_held = in.controls.jet_held;
            row.ski_held = in.controls.ski_held;
            row.fire_pressed = in.intents.fire_pressed;
            row.jump_pressed = in.intents.jump_pressed;
            row.move_left = in.controls.move_left;
            row.move_right = in.controls.move_right;
            result.trace.push_back(row);
        }
        WorldInput input;
        input.agent_inputs.emplace_back(in);
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        score.ticks = t + 1;
        for (FlagEvent const& event : events.flags) {
            if (event.agent != k_ego_agent_id) continue;
            if (event.kind == FlagEventKind::k_grabbed && score.grab_tick < 0) {
                score.grab_tick = t;
                score.min_gap_home_mm = last_home_gap;
            }
            if (event.kind == FlagEventKind::k_captured && score.capture_tick < 0)
                score.capture_tick = t;
        }
        noteFlagEvents(route, events.flags, k_ego_agent_id, &follower);
        if (egoOf(world) == nullptr) {
            lost = true;
            break;
        }
        if (score.capture_tick >= 0) break;
    }

    if (lost) {
        score.end = RouteEnd::k_lost_body;
        score.end_armor = 0;
    } else {
        PlayerState const& a = *egoOf(world);
        if (!stalled) score_sample(a);
        if (options.keep_trace) result.trace.push_back(sampleRow(score.ticks, a, follower));
        if (score.capture_tick >= 0) {
            score.end = RouteEnd::k_captured;
        } else if (stalled) {
            score.end = RouteEnd::k_stalled;
        } else {
            score.end = RouteEnd::k_timeout;
        }
    }
    score.tier = tierOf(score, options.armor_budget_pct);
    return result;
}

bool betterScore(RouteScore const& a, RouteScore const& b) {
    if (a.tier != b.tier) return a.tier > b.tier;
    std::int64_t const ret_a = static_cast<std::int64_t>(a.capture_tick) - a.grab_tick;
    std::int64_t const ret_b = static_cast<std::int64_t>(b.capture_tick) - b.grab_tick;
    std::int64_t const lost_a = static_cast<std::int64_t>(a.start_armor) - a.end_armor;
    std::int64_t const lost_b = static_cast<std::int64_t>(b.start_armor) - b.end_armor;
    if (a.tier == 5) {
        if (ret_a != ret_b) return ret_a < ret_b;
        if (a.capture_tick != b.capture_tick) return a.capture_tick < b.capture_tick;
        return lost_a < lost_b;
    }
    if (a.tier == 4) {
        if (lost_a != lost_b) return lost_a < lost_b;
        if (ret_a != ret_b) return ret_a < ret_b;
        return a.capture_tick < b.capture_tick;
    }
    if (a.tier >= 2) {
        if (a.min_gap_home_mm != b.min_gap_home_mm) return a.min_gap_home_mm < b.min_gap_home_mm;
        return a.grab_tick < b.grab_tick;
    }
    return a.min_gap_enemy_mm < b.min_gap_enemy_mm;
}

GameMap flatFlagCourse() {
    GameMap map = flatGroundMap(500);
    MapObjective own;
    own.kind = ObjectiveKind::k_flag_stand;
    own.team_id = 1;
    own.x_mm = -400000.0;
    MapObjective enemy = own;
    enemy.team_id = 2;
    enemy.x_mm = 400000.0;
    map.objectives = {own, enemy};
    SpawnZone zone1;
    zone1.footprint.shape = RegionShape::k_circle;
    zone1.footprint.center_x_mm = -500000.0;
    zone1.footprint.radius_mm = 50000.0;
    zone1.team_id = 1;
    SpawnZone zone2 = zone1;
    zone2.footprint.center_x_mm = 500000.0;
    zone2.team_id = 2;
    map.spawn_zones = {zone1, zone2};
    map.flag_modes.two_flag = true;
    return map;
}

}  // namespace unbound::route_search
