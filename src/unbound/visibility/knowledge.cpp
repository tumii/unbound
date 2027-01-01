/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/visibility/knowledge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::visibility {
namespace {

/// \brief The angle tolerance of the view cone's inclusive boundary.
constexpr double k_vision_angle_tolerance_rad = 1e-9;

/// \brief `v` in raw mm.
Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `p` in raw mm.
Vec3<double> toMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

/// \brief `agent`'s capsule centre in mm: its feet plus half its suit capsule's height in z.
Vec3<double> capsuleCentreMm(PlayerState const& agent) {
    Vec3<double> const feet = toMm(agent.live.body.position);
    double const half_height =
        suitCapsule(agent.spawn.suit_type).heightMm().numerical_value_in(mm) * 0.5;
    return feet + Vec3<double>{0.0, 0.0, half_height};
}

/// \brief Whether `agent` senses for `side`: alive and not a subject of it.
bool isSensor(KnowledgeSide side, PlayerState const& agent) {
    return agent.live.vitals.armor > 0 && !isKnowledgeSubject(side, agent);
}

/// \brief Whether `id` names an agent of `world` that is alive and a subject of `side`.
bool isLiveSubjectId(WorldState const& world, KnowledgeSide side, std::uint64_t id) {
    return std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
        return agent.spawn.agent_id == id && agent.live.vitals.armor > 0 &&
               isKnowledgeSubject(side, agent);
    });
}

/// \brief Whether the marker turret `turret` belongs to `side`.
bool turretOfSide(DeployableState const& turret, KnowledgeSide side) {
    if (side.team_id == 0) return turret.spawn.owner == side.agent_id;
    return turret.spawn.team_id == side.team_id;
}

/// \brief One candidate vision ray: from a sensor's eye to a target point.
struct VisionRay {
    Vec3<double> from_mm;
    Vec3<double> to_mm;
};

/// \brief The candidate vision rays on `target`, in `stepKnowledge`'s order.
std::vector<VisionRay> visionRays(WorldState const& world, KnowledgeSide side,
                                  PlayerState const& target) {
    Vec3<double> const centre = capsuleCentreMm(target);
    std::array<Vec3<double>, 2> const points{centre, toMm(eyePoint(target))};
    struct SensorEye {
        double distance_mm;
        std::uint64_t agent_id;
        PlayerState const* agent;
        Vec3<double> eye_mm;
    };
    std::vector<SensorEye> sensors;
    for (PlayerState const& agent : world.agents) {
        if (!isSensor(side, agent)) continue;
        Vec3<double> const eye = toMm(eyePoint(agent));
        sensors.push_back({magnitude(centre - eye), agent.spawn.agent_id, &agent, eye});
    }
    std::ranges::sort(sensors, [](SensorEye const& a, SensorEye const& b) {
        if (a.distance_mm != b.distance_mm) return a.distance_mm < b.distance_mm;
        return a.agent_id < b.agent_id;
    });
    std::vector<VisionRay> rays;
    for (SensorEye const& sensor : sensors) {
        for (Vec3<double> const& point : points) {
            if (visionCandidate(*sensor.agent, point)) rays.push_back({sensor.eye_mm, point});
        }
    }
    return rays;
}

}  // namespace

std::vector<PlacedSphere> detectionSpheres(WorldState const& world, KnowledgeSide side) {
    std::vector<PlacedSphere> spheres;
    if (side.team_id != 0) {
        for (FlagState const& flag : world.flags) {
            if (flagTeam(flag) != side.team_id) continue;
            spheres.push_back({isZoneFlag(flag) ? k_zone_stand_detection : k_flag_stand_detection,
                               toMm(flag.spawn.stand)});
        }
    }
    for (PlayerState const& agent : world.agents) {
        if (isSensor(side, agent)) spheres.push_back({k_agent_detection, capsuleCentreMm(agent)});
    }
    return spheres;
}

bool segmentMeetsDetection(std::span<PlacedSphere const> spheres, Vec3<double> const& from_mm,
                           Vec3<double> const& to_mm) {
    Vec3<double> const delta = to_mm - from_mm;
    double const length_sq = dot(delta, delta);
    return std::ranges::any_of(spheres, [&](PlacedSphere const& placed) {
        double t = 0.0;
        if (length_sq > 0.0) {
            t = std::clamp(dot(placed.centre_mm - from_mm, delta) / length_sq, 0.0, 1.0);
        }
        Vec3<double> const closest = from_mm + delta * t;
        return magnitude(placed.centre_mm - closest) * mm <= placed.sphere.sparse_range;
    });
}

int sphereQuarters(WorldState const& world, KnowledgeSide side, PlayerState const& target) {
    Vec3<double> const target_mm = capsuleCentreMm(target);
    int quarters = 0;
    for (PlacedSphere const& placed : detectionSpheres(world, side)) {
        double const distance_mm = magnitude(target_mm - placed.centre_mm);
        quarters = std::max(quarters, detectionQuarters(placed.sphere, distance_mm * mm));
    }
    return quarters;
}

bool visionCandidate(PlayerState const& sensor, Vec3<double> const& point_mm) {
    Vec3<double> const to_point = point_mm - toMm(eyePoint(sensor));
    double const distance_mm = magnitude(to_point);
    if (distance_mm <= 0.0 || distance_mm > k_vision_range_mm) return false;
    double const cosine =
        std::clamp(dot(aimDirFromViewAngles(sensor), to_point) / distance_mm, -1.0, 1.0);
    return std::acos(cosine) <= k_vision_half_angle_rad + k_vision_angle_tolerance_rad;
}

bool visionRayClear(GameMap const& map, Vec3<double> const& from_mm, Vec3<double> const& to_mm) {
    Vec3<double> const delta = to_mm - from_mm;
    double const distance_mm = magnitude(delta);
    return !clearanceAlong(map, from_mm, delta * (1.0 / distance_mm), distance_mm,
                           k_vision_los_step_mm, k_vision_los_step_mm)
                .hit;
}

std::vector<std::uint64_t> laserTrackedAgents(WorldState const& world, KnowledgeSide side) {
    std::vector<std::uint64_t> ids;
    for (PlayerState const& agent : world.agents) {
        if (!isSensor(side, agent) || !agent.live.look.laser_mark.has_value()) continue;
        ids.push_back(*agent.live.look.laser_mark);
    }
    for (DeployableState const& turret : world.deployables) {
        if (turret.spawn.kind != DeployableKind::k_marker_turret || turret.live.hitpoints <= 0 ||
            !turret.live.marked_agent.has_value() || !turretOfSide(turret, side)) {
            continue;
        }
        ids.push_back(*turret.live.marked_agent);
    }
    std::erase_if(ids, [&](std::uint64_t id) { return !isLiveSubjectId(world, side, id); });
    std::ranges::sort(ids);
    auto const duplicates = std::ranges::unique(ids);
    ids.erase(duplicates.begin(), duplicates.end());
    return ids;
}

TeamKnowledge stepKnowledge(TeamKnowledge const& prev, WorldState const& world,
                            GameMap const& map) {
    KnowledgeSide const side = prev.side;
    NanosecondI64 const dt = std::min(world.tick - prev.updated_at, k_knowledge_max_step);
    std::vector<std::uint64_t> const tracked_ids = laserTrackedAgents(world, side);

    std::vector<PlayerState const*> subjects;
    for (PlayerState const& agent : world.agents) {
        if (agent.live.vitals.armor > 0 && isKnowledgeSubject(side, agent)) {
            subjects.push_back(&agent);
        }
    }
    std::ranges::sort(subjects, {}, [](PlayerState const* agent) { return agent->spawn.agent_id; });

    TeamKnowledge next{side, world.tick, {}, prev.vision_cursor};
    std::vector<NanosecondI64> floors;
    std::vector<bool> vision_eligible;
    for (PlayerState const* subject : subjects) {
        std::uint64_t const id = subject->spawn.agent_id;
        auto const previous = std::ranges::find(prev.agents, id, &AgentKnowledge::agent_id);
        AgentKnowledge entry =
            previous != prev.agents.end() ? *previous : AgentKnowledge{.agent_id = id};
        if (std::ranges::binary_search(tracked_ids, id)) {
            entry.tracked_until = world.tick + k_laser_track_duration;
        }
        NanosecondI64 const floor =
            flagIndexHeldBy(world.flags, id).has_value()
                ? k_info_gathered_max
                : sphereQuarters(world, side, *subject) * k_info_quarter_duration;
        bool const tracked = entry.tracked_until.has_value() && *entry.tracked_until > world.tick;
        floors.push_back(floor);
        vision_eligible.push_back(!tracked && floor < k_info_gathered_max);
        next.agents.push_back(entry);
    }

    std::size_t const count = next.agents.size();
    std::size_t start = count;
    for (std::size_t i = 0; i < count; ++i) {
        if (next.agents[i].agent_id > prev.vision_cursor) {
            start = i;
            break;
        }
    }
    if (start == count) start = 0;
    int rays_left = k_vision_ray_budget;
    for (std::size_t visited = 0; visited < count; ++visited) {
        std::size_t const index = (start + visited) % count;
        if (!vision_eligible[index]) continue;
        std::vector<VisionRay> const rays = visionRays(world, side, *subjects[index]);
        int const cast_count = std::min(static_cast<int>(rays.size()), k_vision_rays_per_agent);
        if (cast_count > rays_left) break;
        bool seen = false;
        for (int r = 0; r < cast_count && !seen; ++r) {
            --rays_left;
            seen = visionRayClear(map, rays[static_cast<std::size_t>(r)].from_mm,
                                  rays[static_cast<std::size_t>(r)].to_mm);
        }
        next.agents[index].seen = seen;
        next.vision_cursor = next.agents[index].agent_id;
    }

    for (std::size_t i = 0; i < count; ++i) {
        AgentKnowledge& entry = next.agents[i];
        bool const tracked = entry.tracked_until.has_value() && *entry.tracked_until > world.tick;
        if (tracked) {
            entry.gathered = k_info_gathered_max;
        } else if (entry.seen) {
            entry.gathered = std::min(k_info_gathered_max, entry.gathered + dt);
        } else {
            entry.gathered = std::max(NanosecondI64{0 * ns}, entry.gathered - dt);
        }
        entry.gathered = std::max(entry.gathered, floors[i]);
    }
    return next;
}

TeamKnowledge const& KnowledgeTracker::update(WorldState const& world, GameMap const& map,
                                              KnowledgeSide side) {
    if (!due(world.tick, side)) return *m_knowledge;
    TeamKnowledge const prev =
        startsOver(world.tick, side) ? TeamKnowledge{side, world.tick, {}, 0} : *m_knowledge;
    m_knowledge = stepKnowledge(prev, world, map);
    ++m_steps;
    return *m_knowledge;
}

bool knowledgeDue(TeamKnowledge const* held, TickPoint tick, KnowledgeSide side) {
    if (held == nullptr || held->side != side || tick < held->updated_at) return true;
    return tick - held->updated_at >= k_knowledge_period;
}

// ISSUE 26-12-22-12 A joiner's respawn may empty the information bars
bool KnowledgeTracker::startsOver(TickPoint tick, KnowledgeSide side) const {
    return !m_knowledge.has_value() || m_knowledge->side != side || tick < m_knowledge->updated_at;
}

bool KnowledgeTracker::due(TickPoint tick, KnowledgeSide side) const {
    return knowledgeDue(held(), tick, side);
}

TeamKnowledge const* KnowledgeTracker::held() const {
    return m_knowledge.has_value() ? &*m_knowledge : nullptr;
}

void KnowledgeTracker::reset() { m_knowledge.reset(); }

}  // namespace unbound::visibility
