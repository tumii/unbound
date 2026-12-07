/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/beam_origin.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/projectile.hpp"

namespace unbound {

namespace {

/// \brief Heading per OverviewAgent's documented rule: unit velocity direction * 1000, or (0, 0)
///   below the horizontal speed floor.
std::pair<std::int16_t, std::int16_t> overviewHeading(Vec3<ExactSpeed> const& velocity) {
    double const vx = static_cast<double>(velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(velocity.y.numerical_value_in(mm / s));
    double const speed = std::sqrt(vx * vx + vy * vy);
    if (speed < k_overview_heading_min_speed_mm_s) return {0, 0};
    return {static_cast<std::int16_t>(std::lround(vx / speed * 1000.0)),
            static_cast<std::int16_t>(std::lround(vy / speed * 1000.0))};
}

/// \brief Whole-millimetre x/y of a world point (the overview's int32 rounding).
std::pair<std::int32_t, std::int32_t> overviewMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<std::int32_t>(toMillimeters(p.x)),
            static_cast<std::int32_t>(toMillimeters(p.y))};
}

/// \brief Appends one OverviewBeam per beam-kind live projectile, then per beam-kind ended round
///   whose id no live projectile emitted, up to k_overview_beam_cap, as buildOverviewFrame
///   documents.
void appendBeams(OverviewSource const& source, std::vector<OverviewBeam>& beams) {
    for (ProjectileState const& p : source.projectiles) {
        if (beams.size() >= k_overview_beam_cap) return;
        if (!isBeamProjectile(projectileBody(p))) continue;
        OverviewBeam out;
        out.round_id = p.spawn.id;
        std::tie(out.start_x_mm, out.start_y_mm) = overviewMm(beamFireOrigin(
            p.live.prev_position, p.live.velocity, p.spawn.spawn_timestamp, source.now));
        std::tie(out.end_x_mm, out.end_y_mm) = overviewMm(p.live.position);
        out.age_ns = toNanos(source.now - p.spawn.spawn_timestamp);
        out.kind = projectileBody(p);
        out.owner = p.spawn.owner;
        out.owner_team = p.spawn.owner_team;
        beams.push_back(out);
    }
    std::size_t const live_count = beams.size();
    for (EndedRound const& r : source.ended_rounds) {
        if (beams.size() >= k_overview_beam_cap) return;
        weapon::ProjectileType const kind = weapon::projectile(r.weapon);
        if (!isBeamProjectile(kind)) continue;
        bool const emitted =
            std::any_of(beams.begin(), beams.begin() + static_cast<std::ptrdiff_t>(live_count),
                        [&](OverviewBeam const& b) { return b.round_id == r.id; });
        if (emitted) continue;
        OverviewBeam out;
        out.round_id = r.id;
        std::tie(out.start_x_mm, out.start_y_mm) = overviewMm(r.muzzle);
        std::tie(out.end_x_mm, out.end_y_mm) = overviewMm(r.end_position);
        out.age_ns = toNanos(source.now) - toNanos(r.spawn_tick);
        out.kind = kind;
        out.owner = r.owner;
        out.owner_team = r.owner_team;
        beams.push_back(out);
    }
}

}  // namespace

OverviewFrame buildOverviewFrame(OverviewSource const& source, GameMap const& map) {
    OverviewFrame frame;
    frame.tick_ns = toNanos(source.now);
    frame.map_width_mm = static_cast<std::int32_t>(std::llround(map.width_m * 1000.0));
    frame.map_depth_mm = static_cast<std::int32_t>(std::llround(map.depth_m * 1000.0));

    frame.agents.reserve(std::min(source.agents.size(), k_overview_agent_cap));
    for (PlayerState const& agent : source.agents) {
        std::optional<AgentInfo> const info =
            source.knowledge != nullptr ? infoFor(*source.knowledge, agent) : std::nullopt;
        if (info.has_value() && info->quarters == 0) continue;
        OverviewAgent out;
        out.sparse = info.has_value() && info->quarters < k_info_quarters;
        out.agent_id = agent.spawn.agent_id;
        out.x_mm = static_cast<std::int32_t>(toMillimeters(agent.live.body.position.x));
        out.y_mm = static_cast<std::int32_t>(toMillimeters(agent.live.body.position.y));
        std::tie(out.heading_milli_x, out.heading_milli_y) =
            overviewHeading(agent.live.body.velocity);
        out.team_id = agent.spawn.team_id;
        out.suit = agent.spawn.suit_type;
        out.is_viewer =
            source.viewer_agent_id.has_value() && agent.spawn.agent_id == *source.viewer_agent_id;
        frame.agents.push_back(out);
        if (frame.agents.size() >= k_overview_agent_cap) break;
    }

    frame.shots.reserve(std::min(source.projectiles.size(), k_overview_shot_cap));
    for (ProjectileState const& shot : source.projectiles) {
        if (projectileBody(shot) == weapon::ProjectileType::k_flag) continue;
        OverviewShot out;
        out.x_mm = static_cast<std::int32_t>(toMillimeters(shot.live.position.x));
        out.y_mm = static_cast<std::int32_t>(toMillimeters(shot.live.position.y));
        out.kind = projectileBody(shot);
        out.owner = shot.spawn.owner;
        out.owner_team = shot.spawn.owner_team;
        frame.shots.push_back(out);
        if (frame.shots.size() >= k_overview_shot_cap) break;
    }

    frame.blasts.reserve(std::min(source.explosions.size(), k_overview_blast_cap));
    for (Explosion const& blast : source.explosions) {
        OverviewBlast out;
        out.x_mm = static_cast<std::int32_t>(toMillimeters(blast.position.x));
        out.y_mm = static_cast<std::int32_t>(toMillimeters(blast.position.y));
        out.radius_mm =
            static_cast<std::int32_t>(std::lround(toMillimetersF64(explosionRadius(blast))));
        out.age_ns = toNanos(source.now - blast.spawn_timestamp);
        out.kind = weapon::projectile(blast.source_weapon);
        frame.blasts.push_back(out);
        if (frame.blasts.size() >= k_overview_blast_cap) break;
    }

    frame.flags.reserve(std::min(source.flags.size(), k_overview_flag_cap));
    for (FlagState const& flag : source.flags) {
        OverviewFlag out;
        out.x_mm = static_cast<std::int32_t>(toMillimeters(flag.live.position.x));
        out.y_mm = static_cast<std::int32_t>(toMillimeters(flag.live.position.y));
        out.stand_x_mm = static_cast<std::int32_t>(toMillimeters(flag.spawn.stand.x));
        out.stand_y_mm = static_cast<std::int32_t>(toMillimeters(flag.spawn.stand.y));
        out.team_id = flag.spawn.team_id;
        out.at_home = flag.live.phase == FlagPhase::k_home;
        frame.flags.push_back(out);
        if (frame.flags.size() >= k_overview_flag_cap) break;
    }

    appendBeams(source, frame.beams);
    return frame;
}

OverviewFrame buildOverviewFrame(WorldState const& world, GameMap const& map,
                                 std::optional<std::uint64_t> viewer_agent_id) {
    OverviewSource source;
    source.agents = world.agents;
    source.projectiles = world.projectiles;
    source.explosions = world.explosions;
    source.flags = world.flags;
    source.now = world.tick;
    source.viewer_agent_id = viewer_agent_id;
    return buildOverviewFrame(source, map);
}

}  // namespace unbound
