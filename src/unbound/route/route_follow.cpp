/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/route/route_follow.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::route {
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

/// \brief The yaw quantum from `f` toward `t` in plan.
std::uint16_t yawToward(Feet const& f, StandPoint const& t) {
    return yawToQuantum(
        std::atan2(static_cast<double>(t.y_mm) - f.y, static_cast<double>(t.x_mm) - f.x));
}

}  // namespace

bool isFinalLeg(Route const& route, std::size_t leg) {
    std::size_t const a = route.approach.size();
    return leg == a || leg == a + route.ret.size() + 1;
}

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
    state.jump_pending = route.policies[0].jump != LegJump::k_none;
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
        bool const may_advance = route.policies[state->leg].mode != LegMode::k_high ||
                                 agent.live.body.grounded ||
                                 plan < static_cast<double>(k_high_advance_radius_mm);
        if (plan < static_cast<double>(k_leg_radius_mm) && may_advance) {
            ++state->leg;
            state->leg_ticks = 0;
            if (route.policies[state->leg].jump != LegJump::k_none) state->jump_pending = true;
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
    if (state->jetting &&
        (policy.mode == LegMode::k_high ? energy <= 0 : energy * 100 < max_e * policy.jet_off_pct))
        state->jetting = false;
    bool jet = state->jetting;
    std::int8_t thrust_z = 1;

    bool const final_zone =
        isFinalLeg(route, state->leg) && plan < static_cast<double>(k_final_zone_mm);
    if (!final_zone && policy.mode == LegMode::k_low) {
        thrust_z = 0;
        std::size_t const last = route.approach.size() + route.ret.size() + 1;
        if (state->leg < last && route.policies[state->leg + 1].mode == LegMode::k_high) {
            auto const [vx, vy] = planVelocity(agent);
            double const hspeed =
                std::max(std::hypot(vx, vy), static_cast<double>(k_reserve_min_hspeed_mm_s));
            double const regen =
                static_cast<double>(suit::describe(agent.spawn.suit_type).energy_regen_per_second);
            double const reserve =
                std::max(0.0, static_cast<double>(max_e) * k_high_leg_reserve_pct / 100.0 -
                                  regen * plan / hspeed);
            if (static_cast<double>(energy) <= reserve) jet = false;
        }
    }
    if (!final_zone && policy.mode == LegMode::k_high) {
        double const ground =
            isFinalLeg(route, state->leg)
                ? static_cast<double>(t.z_mm)
                : surfaceZ(map, static_cast<double>(t.x_mm), static_cast<double>(t.y_mm));
        auto const [vx, vy] = planVelocity(agent);
        double const hspeed = std::hypot(vx, vy);
        double const vz =
            static_cast<double>(agent.live.body.velocity.z.numerical_value_in(mm / s));
        double const h = f.z - ground;
        double const g = static_cast<double>(k_gravity.numerical_value_in(mm / (s * s)));
        double const d2 = vz * vz + 2.0 * g * h;
        double const t_fall = d2 > 0.0 ? std::max(0.0, (vz + std::sqrt(d2)) / g) : 0.0;
        double const land = hspeed * t_fall;
        if (land >= plan) {
            jet = false;
            in.controls.move_forward = false;
        } else if (land >= plan * k_high_coast_share_pct / 100.0) {
            in.controls.move_forward = false;
        }
    }

    if (final_zone) {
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
    in.controls.thrust_z = jet ? thrust_z : 0;

    if (state->jump_pending && agent.live.body.grounded &&
        f.z - surfaceZ(map, f.x, f.y) < static_cast<double>(k_disc_surface_mm) &&
        static_cast<std::int64_t>(agent.live.vitals.shield) * 100 >=
            static_cast<std::int64_t>(k_shield_max_hitpoints) * k_disc_min_shield_pct) {
        in.intents.jump_pressed = true;
        state->flick_tick = 0;
        state->jump_pending = false;
    }
    if (state->flick_tick >= 0) {
        auto const k = static_cast<std::size_t>(state->flick_tick);
        in.controls.view_yaw = static_cast<std::uint16_t>(state->yaw + k_flick_yaw_offsets[k]);
        in.controls.view_pitch = k_flick_pitches[k];
        in.controls.move_forward = false;
        in.controls.move_left = false;
        in.controls.move_right = false;
        in.controls.jet_held = false;
        in.controls.thrust_z = 0;
        if (state->flick_tick == k_flick_fire_tick) {
            in.intents.fire_pressed = true;
            in.controls.fire_held = true;
        }
        state->flick_tick = state->flick_tick + 1 < k_flick_ticks ? state->flick_tick + 1 : -1;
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

RouteRun startRouteRun(GameMap const& map, Route const& route) {
    RouteRun run;
    run.stands = *routeStands(map, route.team);
    PlayerState body = makeSpawnState(map, static_cast<double>(route.spawn_x_mm),
                                      static_cast<double>(route.spawn_y_mm),
                                      Loadout{route.suit, route.weapons}, 0 * ns);
    body.spawn.agent_id = k_ego_agent_id;
    body.spawn.team_id = route.team;
    run.max_energy = body.live.vitals.energy;
    run.settle_yaw = yawToward(feetOf(body), legTarget(route, run.stands, 0));
    run.world.rules.constraint = freeHeading();
    run.world.agents.push_back(body);
    run.world.flags = initialFlags(map);
    run.follower = startFollower(route);
    return run;
}

PlayerState const* routeRunner(RouteRun const& run) {
    for (PlayerState const& a : run.world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) return &a;
    }
    return nullptr;
}

bool routeSettling(RouteRun const& run) {
    if (run.run_ticks != 0) return false;
    if (run.settle_ticks == 0) return true;
    if (run.settle_ticks >= k_settle_ticks) return false;
    PlayerState const* a = routeRunner(run);
    return a != nullptr && !a->live.body.grounded;
}

RouteStepResult stepRouteRun(GameMap const& map, Route const& route, RouteRun* run) {
    RouteStepResult result;
    WorldInput input;
    if (routeSettling(*run)) {
        result.settle = true;
        result.input.controls.view_yaw = run->settle_yaw;
        result.leg = run->follower.leg;
        result.carrying = run->follower.carrying;
        input.agent_inputs.emplace_back(result.input);
        run->world = stepWorld(run->world, input, map, nullptr, &result.events);
        ++run->settle_ticks;
        return result;
    }
    result.input =
        followRoute(route, run->stands, map, *routeRunner(*run), run->max_energy, &run->follower);
    result.leg = run->follower.leg;
    result.carrying = run->follower.carrying;
    input.agent_inputs.emplace_back(result.input);
    run->world = stepWorld(run->world, input, map, nullptr, &result.events);
    noteFlagEvents(route, result.events.flags, k_ego_agent_id, &run->follower);
    ++run->run_ticks;
    return result;
}

}  // namespace unbound::route
