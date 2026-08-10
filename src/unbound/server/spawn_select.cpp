#include "src/unbound/server/spawn_select.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

double minEnemyClearanceMm() {
    double max_radius_mm = 0.0;
    for (std::size_t i = 0; i < k_projectile_kind_count; ++i) {
        ProjectileYieldProperties const yield =
            yieldPropertiesForProjectile(static_cast<ProjectileKind>(i));
        max_radius_mm = std::max(max_radius_mm, yield.explosion_radius_mm.numerical_value_in(mm));
    }
    return max_radius_mm;
}

namespace {

// Whether `other` counts as an enemy of `placing_team`: a different team, or
// -- since a teamless mode has no such thing as a teammate -- ANY body at all
// when `placing_team` is 0 itself. Shared by clearOfAll (what an occupied
// point demands) and nearestEnemyDistanceSq (searchOutward's fallback score).
bool isEnemy(std::uint8_t placing_team, SpawnPoint const& other) {
    return placing_team == 0 || other.team_id != placing_team;
}

// `placing_team` is the team about to spawn; each `occupied` entry demands
// k_min_body_overlap_mm of it when they share a team (0 spawning team means
// teamless -- nobody is a teammate there, see the header), else the larger
// minEnemyClearanceMm().
bool clearOfAll(std::uint8_t placing_team, std::span<SpawnPoint const> occupied, double x_mm,
                double y_mm) {
    double const enemy_clearance_mm = minEnemyClearanceMm();
    for (SpawnPoint const& other : occupied) {
        double const min_mm =
            isEnemy(placing_team, other) ? enemy_clearance_mm : k_min_body_overlap_mm;
        double const dx = other.x_mm - x_mm;
        double const dy = other.y_mm - y_mm;
        if (dx * dx + dy * dy < min_mm * min_mm) return false;
    }
    return true;
}

// Squared distance to the nearest ENEMY of `placing_team` in `occupied`
// (teammates never enter it -- they are not the threat this score is about),
// or +infinity when `occupied` holds no enemy at all. searchOutward's
// exhaustion fallback picks the legal point that maximises this.
double nearestEnemyDistanceSq(std::uint8_t placing_team, std::span<SpawnPoint const> occupied,
                              double x_mm, double y_mm) {
    double best_sq = std::numeric_limits<double>::infinity();
    for (SpawnPoint const& other : occupied) {
        if (!isEnemy(placing_team, other)) continue;
        double const dx = other.x_mm - x_mm;
        double const dy = other.y_mm - y_mm;
        best_sq = std::min(best_sq, dx * dx + dy * dy);
    }
    return best_sq;
}

// Concentric square rings around `candidate`, k_min_body_overlap_mm apart --
// deliberately the SMALL granularity even when an enemy is present (reaching
// minEnemyClearanceMm() just takes a few more rings, still trivial against
// k_max_search_rings), because the fine step is what gives the exhaustion
// fallback below real candidates to choose from inside a zone too small for
// the full clearance -- a coarse enemy-sized step would skip straight past a
// small zone's entire interior and find nothing to fall back to at all.
constexpr int k_max_search_rings = 50;

// Returns the FIRST point, in a fixed (dy, dx) row-major walk of each ring,
// that is `legal` (which also gates the map extent clamp when no zone
// applies) and clears every occupied point at ITS required distance -- NOT
// the closest such point (a ring's corners are walked before its edge
// midpoints). Only that the same (map, team, request, occupied) always
// yields the same answer.
//
// If the search exhausts without ever finding one (a zone too small for its
// team's headcount, or too small for minEnemyClearanceMm() at all -- see the
// header), it does NOT fall back to the original crowded candidate: that
// would spawn a body right where the camper the clearance rule exists to
// avoid is standing, reproducing the very bug this file exists to prevent
// (docs/ISSUES.md's duel spawn/despawn loop). Instead it returns whichever
// LEGAL point visited during the walk (candidate included) is farthest from
// the nearest enemy -- "as far as this zone honestly allows" rather than
// "on top of him". Ties keep the same (dy, dx) row-major precedence as the
// success path (the first point visited wins a tie), so this stays
// deterministic too.
template <typename Legal>
SpawnPoint searchOutward(std::uint8_t placing_team, SpawnPoint const& candidate,
                         std::span<SpawnPoint const> occupied, Legal&& legal) {
    SpawnPoint best_effort = candidate;
    double best_effort_score =
        legal(candidate.x_mm, candidate.y_mm)
            ? nearestEnemyDistanceSq(placing_team, occupied, candidate.x_mm, candidate.y_mm)
            : -std::numeric_limits<double>::infinity();
    for (int ring = 1; ring <= k_max_search_rings; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
                double const x_mm = candidate.x_mm + dx * k_min_body_overlap_mm;
                double const y_mm = candidate.y_mm + dy * k_min_body_overlap_mm;
                if (!legal(x_mm, y_mm)) continue;
                if (clearOfAll(placing_team, occupied, x_mm, y_mm)) return SpawnPoint{x_mm, y_mm};
                double const score = nearestEnemyDistanceSq(placing_team, occupied, x_mm, y_mm);
                if (score > best_effort_score) {
                    best_effort_score = score;
                    best_effort = SpawnPoint{x_mm, y_mm};
                }
            }
        }
    }
    return best_effort;
}

}  // namespace

SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id, double requested_x_mm,
                       double requested_y_mm, std::span<SpawnPoint const> occupied) {
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    SpawnPoint const clamped{std::clamp(requested_x_mm, -half_width_mm, half_width_mm),
                             std::clamp(requested_y_mm, -half_depth_mm, half_depth_mm)};

    double best_distance_sq = std::numeric_limits<double>::infinity();
    SpawnPoint best = clamped;
    SpawnZone const* best_zone = nullptr;
    SpawnZone const* contained_zone = nullptr;
    bool matched = false;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (!zoneServesTeam(zone, team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, clamped.x_mm, clamped.y_mm)) {
            contained_zone = &zone;
            break;
        }
        RegionPoint const anchor = planShapeAnchorMm(zone.footprint, map.region_points);
        double const dx = anchor.x_mm - clamped.x_mm;
        double const dy = anchor.y_mm - clamped.y_mm;
        double const distance_sq = dx * dx + dy * dy;
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best = SpawnPoint{anchor.x_mm, anchor.y_mm};
            best_zone = &zone;
        }
    }

    SpawnPoint const candidate = contained_zone != nullptr ? clamped : (matched ? best : clamped);
    SpawnZone const* candidate_zone = contained_zone != nullptr ? contained_zone : best_zone;

    if (clearOfAll(team_id, occupied, candidate.x_mm, candidate.y_mm)) return candidate;

    if (candidate_zone != nullptr) {
        return searchOutward(team_id, candidate, occupied, [&](double x_mm, double y_mm) {
            return pointInPlanShape(map, candidate_zone->footprint, x_mm, y_mm);
        });
    }
    return searchOutward(team_id, candidate, occupied, [&](double x_mm, double y_mm) {
        return x_mm >= -half_width_mm && x_mm <= half_width_mm && y_mm >= -half_depth_mm &&
               y_mm <= half_depth_mm;
    });
}

bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id, double x_mm, double y_mm) {
    bool matched = false;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (!zoneServesTeam(zone, team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, x_mm, y_mm)) return true;
    }
    return !matched;
}

}  // namespace unbound
