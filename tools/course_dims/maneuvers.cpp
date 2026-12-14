/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/course_dims/maneuvers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::course_dims {

namespace {

constexpr std::uint32_t k_probe_grid_points = 201;
constexpr double k_probe_cell_mm = 10000.0;
constexpr double k_platform_half_x_mm = 50000.0;
constexpr double k_platform_half_y_mm = 50000.0;
constexpr std::array<std::int32_t, 5> k_search_jump_ticks = {0, 5, 10, 20, 30};
constexpr std::array<std::int32_t, 7> k_search_fire_delays = {5, 10, 15, 20, 25, 30, 40};
constexpr std::array<std::int64_t, 4> k_search_aim_behind_mm = {0, 500, 1000, 1500};

Sample sampleOf(GameServer const& server) {
    for (PlayerState const& agent : server.state().agents) {
        if (agent.spawn.agent_id != k_ego_agent_id) continue;
        Vec3Point<ExactLength> const& p = agent.live.body.position;
        Vec3<ExactSpeed> const& v = agent.live.body.velocity;
        return Sample{toMillimeters(p.x),
                      toMillimeters(p.y),
                      toMillimeters(p.z),
                      agent.live.body.grounded,
                      static_cast<std::int32_t>(agent.live.vitals.energy),
                      v.x.numerical_value_in(mm / s),
                      v.y.numerical_value_in(mm / s),
                      v.z.numerical_value_in(mm / s),
                      agent.live.body.ski_locked,
                      agent.live.grapple.phase == GrapplePhase::k_attached,
                      static_cast<std::int32_t>(agent.live.vitals.armor)};
    }
    return Sample{};
}

bool hasBody(GameServer const& server) {
    return std::ranges::any_of(server.state().agents, [](PlayerState const& agent) {
        return agent.spawn.agent_id == k_ego_agent_id;
    });
}

}  // namespace

GameMap probeMap() {
    GameMap map;
    map.cell_size_m = k_probe_cell_mm / 1000.0;
    map.width_m = static_cast<double>(k_probe_grid_points - 1) * map.cell_size_m;
    map.depth_m = map.width_m;
    MapLayer layer;
    layer.grid_width = k_probe_grid_points;
    layer.grid_height = k_probe_grid_points;
    std::size_t const cells = static_cast<std::size_t>(k_probe_grid_points) * k_probe_grid_points;
    layer.heights_m.assign(cells, 0.0f);
    layer.normals_xyz_m.assign(cells * 3, 0.0f);
    for (std::size_t i = 0; i < cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));

    StructurePrimitive platform;
    platform.kind = StructureKind::k_box;
    platform.center_x_mm = static_cast<double>(k_platform_edge_x_mm) - k_platform_half_x_mm;
    platform.center_y_mm = 0.0;
    platform.half_x_mm = k_platform_half_x_mm;
    platform.half_y_mm = k_platform_half_y_mm;
    platform.half_z_mm = static_cast<double>(k_platform_top_mm) / 2.0;
    platform.center_z_mm = platform.half_z_mm;
    platform.yaw_rad = 0.0;
    map.structures.push_back(platform);
    buildRegionIndex(&map);
    return map;
}

std::vector<Sample> runScripted(GameMap const& map, Maneuver const& m,
                                Controller const& controller) {
    GameServer server{map, Slice{}, 64};
    server.setConstraint(freeHeading());
    Loadout const loadout{m.suit, m.weapons};
    PlayerState body = makeSpawnStateOnSurface(
        static_cast<double>(m.feet_x_mm), static_cast<double>(m.feet_y_mm),
        static_cast<double>(m.feet_z_mm) - k_spawn_height_above_ground_mm, loadout, 0 * ns);
    body.spawn.agent_id = k_ego_agent_id;
    body.spawn.team_id = 0;
    if (m.airborne) {
        body.live.body.position =
            Vec3Point<ExactLength>{exactLengthFromMm(m.feet_x_mm), exactLengthFromMm(m.feet_y_mm),
                                   exactLengthFromMm(m.feet_z_mm)};
        body.live.body.velocity = Vec3<ExactSpeed>{
            m.start_vx_mm_s * (mm / s), m.start_vy_mm_s * (mm / s), m.start_vz_mm_s * (mm / s)};
        body.live.body.grounded = false;
    }
    server.resetAgent(k_ego_agent_id, body);

    if (!m.airborne) {
        PlayerInputState idle;
        idle.controls.view_yaw = m.yaw;
        for (std::int32_t i = 0; i < k_settle_ticks; ++i) {
            server.setInput(k_ego_agent_id, idle);
            server.tick();
            if (!hasBody(server) || sampleOf(server).grounded) break;
        }
    }

    std::vector<Sample> samples;
    if (!hasBody(server)) return samples;
    samples.push_back(sampleOf(server));
    for (std::int32_t t = 0; t < m.max_ticks; ++t) {
        server.setInput(k_ego_agent_id, controller(t, samples.back()));
        server.tick();
        if (!hasBody(server)) break;
        samples.push_back(sampleOf(server));
    }
    return samples;
}

std::vector<Sample> runManeuver(GameMap const& map, Maneuver const& m) {
    double const heading_rad = yawFromQuantum(m.yaw);
    double const behind_mm = static_cast<double>(m.plan.aim_behind_mm);
    std::optional<Vec3Point<ExactLength>> aim_target;
    std::int64_t start_z_mm = 0;
    Controller const controller = [&](std::int32_t t, Sample const& last) {
        if (t == 0) start_z_mm = last.z_mm;
        if (t == m.plan.fire_tick) {
            aim_target = Vec3Point<ExactLength>{
                exactLengthFromMm(last.x_mm - std::llround(behind_mm * std::cos(heading_rad))),
                exactLengthFromMm(last.y_mm - std::llround(behind_mm * std::sin(heading_rad))),
                exactLengthFromMm(start_z_mm)};
        }
        PlayerInputState input;
        input.controls.view_yaw = m.yaw;
        input.controls.view_pitch = 0;
        input.controls.move_forward = m.plan.forward;
        input.intents.jump_pressed = t == m.plan.jump_tick;
        if (t > m.plan.jump_tick &&
            (m.plan.jet_ticks < 0 || t - m.plan.jump_tick <= m.plan.jet_ticks)) {
            input.controls.jet_held = true;
            input.controls.thrust_z = m.plan.thrust_z;
        }
        if (m.plan.disc && t == m.plan.fire_tick) {
            input.intents.fire_pressed = true;
            input.controls.fire_held = true;
            input.controls.aim_target = *aim_target;
        }
        return input;
    };
    return runScripted(map, m, controller);
}

FlightResult flyFromPlatform(GameMap const& map, suit::SuitType suit, FlightPlan const& plan) {
    Maneuver maneuver;
    maneuver.suit = suit;
    maneuver.feet_x_mm = k_platform_edge_x_mm - k_takeoff_setback_mm;
    maneuver.feet_y_mm = 0;
    maneuver.feet_z_mm = k_platform_top_mm;
    maneuver.yaw = 0;
    maneuver.plan = plan;
    maneuver.max_ticks = k_max_flight_ticks;
    std::vector<Sample> const samples = runManeuver(map, maneuver);
    FlightResult result;
    if (samples.empty()) return result;
    auto const first = static_cast<std::size_t>(plan.jump_tick);
    std::size_t end = samples.size() - 1;
    for (std::size_t i = first + 1; i < samples.size(); ++i) {
        Sample const& s = samples[i];
        if (s.z_mm < k_platform_top_mm || (s.grounded && s.x_mm < k_platform_edge_x_mm)) {
            end = i;
            break;
        }
    }
    end = std::max(end, std::min(first, samples.size() - 1));
    std::int64_t apex = k_platform_top_mm;
    std::int64_t reach = 0;
    for (std::size_t i = std::min(first, samples.size() - 1); i < end; ++i) {
        apex = std::max(apex, samples[i].z_mm);
        if (samples[i].z_mm >= k_platform_top_mm)
            reach = std::max<std::int64_t>(reach, samples[i].x_mm);
    }
    apex = std::max(apex, samples[end].z_mm);
    result.reach_mm = reach;
    result.apex_gain_mm = apex - k_platform_top_mm;
    result.flight_ticks = static_cast<std::int32_t>(end) - plan.jump_tick;
    return result;
}

SuitDims measureSuit(GameMap const& map, suit::SuitType suit) {
    SuitDims dims;
    dims.suit = suit;
    bool have_best = false;
    for (std::int32_t jump_tick : k_search_jump_ticks) {
        for (std::int32_t delay : k_search_fire_delays) {
            for (std::int64_t aim_behind : k_search_aim_behind_mm) {
                FlightPlan plan;
                plan.disc = true;
                plan.jump_tick = jump_tick;
                plan.fire_tick = jump_tick + delay;
                plan.aim_behind_mm = aim_behind;
                FlightResult const flight = flyFromPlatform(map, suit, plan);
                if (!have_best || flight.reach_mm > dims.disc_jump.reach_mm) {
                    have_best = true;
                    dims.disc_jump = flight;
                    dims.disc_plan = plan;
                }
            }
        }
    }
    FlightPlan jet_only;
    jet_only.jump_tick = 0;
    dims.jump_jet = flyFromPlatform(map, suit, jet_only);

    Maneuver climb;
    climb.suit = suit;
    climb.feet_x_mm = k_climb_spot_x_mm;
    climb.plan.jump_tick = 0;
    climb.plan.thrust_z = 1;
    climb.plan.forward = false;
    climb.max_ticks = k_max_flight_ticks;
    std::vector<Sample> const samples = runManeuver(map, climb);
    if (!samples.empty()) {
        std::int64_t highest = samples.front().z_mm;
        for (Sample const& s : samples) highest = std::max(highest, s.z_mm);
        dims.jet_climb_mm = highest - samples.front().z_mm;
    }
    return dims;
}

std::vector<SuitDims> measureAll(GameMap const& map) {
    return {measureSuit(map, suit::SuitType::k_light), measureSuit(map, suit::SuitType::k_medium),
            measureSuit(map, suit::SuitType::k_heavy)};
}

std::string dimsJson(std::span<SuitDims const> dims) {
    std::string out = "{\"suits\":[";
    bool first = true;
    for (SuitDims const& d : dims) {
        if (!first) out += ',';
        first = false;
        out += "{\"suit\":\"";
        out += suit::name(d.suit);
        out += "\",\"disc_jump_reach_mm\":" + std::to_string(d.disc_jump.reach_mm);
        out += ",\"disc_jump_apex_mm\":" + std::to_string(d.disc_jump.apex_gain_mm);
        out += ",\"disc_jump_ticks\":" + std::to_string(d.disc_jump.flight_ticks);
        out += ",\"disc_plan\":{\"jump_tick\":" + std::to_string(d.disc_plan.jump_tick);
        out += ",\"fire_tick\":" + std::to_string(d.disc_plan.fire_tick);
        out += ",\"aim_behind_mm\":" + std::to_string(d.disc_plan.aim_behind_mm) + "}";
        out += ",\"jump_jet_reach_mm\":" + std::to_string(d.jump_jet.reach_mm);
        out += ",\"jump_jet_apex_mm\":" + std::to_string(d.jump_jet.apex_gain_mm);
        out += ",\"jet_climb_mm\":" + std::to_string(d.jet_climb_mm) + "}";
    }
    out += "]}";
    return out;
}

}  // namespace unbound::course_dims
