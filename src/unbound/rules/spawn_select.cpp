/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_select.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/world/plan_shape.hpp"

namespace unbound {

bool reservationBlocks(std::uint8_t team_id, double x_mm, double y_mm,
                       std::span<SpawnPoint const> reservations, double min_separation_mm) {
    if (min_separation_mm <= 0.0) return false;
    for (SpawnPoint const& reservation : reservations) {
        if (!sameSide(team_id, reservation.team_id)) continue;
        double const dx = reservation.x_mm - x_mm;
        double const dy = reservation.y_mm - y_mm;
        if (dx * dx + dy * dy < min_separation_mm * min_separation_mm) return true;
    }
    return false;
}

namespace {

// Squared distance to the nearest SAME-SIDE reservation of `team_id`, or
// +infinity when `reservations` holds none -- searchOutward's exhaustion
// fallback picks the legal point that maximises this.
double nearestReservationDistanceSq(std::uint8_t team_id, std::span<SpawnPoint const> reservations,
                                    double x_mm, double y_mm) {
    double best_sq = std::numeric_limits<double>::infinity();
    for (SpawnPoint const& reservation : reservations) {
        if (!sameSide(team_id, reservation.team_id)) continue;
        double const dx = reservation.x_mm - x_mm;
        double const dy = reservation.y_mm - y_mm;
        best_sq = std::min(best_sq, dx * dx + dy * dy);
    }
    return best_sq;
}

// Concentric square rings around `candidate`, k_reservation_search_step_mm apart -- fine enough
// that a min_separation_mm-sized ring is only a handful of steps out, well inside
// k_max_search_rings, even for a testbed-sized zone.
constexpr int k_max_search_rings = 50;

// Returns the FIRST point, in a fixed walk order, that is `legal` (which also gates the map
// extent clamp when no zone applies) and is not reservationBlocks'd at `min_separation_mm` --
// NOT the closest such point. Only that the same (map, team, request, reservations, clamp_plane)
// always yields the same answer.
//
// UNCLAMPED (clamp_plane absent): concentric square rings (k_reservation_search_step_mm apart,
// fixed (dy, dx) row-major order -- a ring's corners are walked before its edge midpoints).
//
// CLAMPED (clamp_plane present): fixed multiples of k_reservation_search_step_mm ALONG
// clamp_plane's own direction only (negative before positive at each multiple) -- see
// selectSpawn's Doxygen for why a 2D step is the wrong shape once a clamped session's step()
// reprojects the result onto that same line every tick.
//
// If the search exhausts without ever finding one (a zone too small for the configured
// separation), it does NOT fall back to the original crowded candidate: instead it returns
// whichever LEGAL point visited during the walk (candidate included) is farthest from the nearest
// same-side reservation. Ties keep the same walk-order precedence as the success path.
template <typename Legal>
SpawnPoint searchOutward(std::uint8_t team_id, SpawnPoint const& candidate,
                         std::span<SpawnPoint const> reservations, double min_separation_mm,
                         std::optional<Slice> const& clamp_plane, Legal&& legal) {
    SpawnPoint best_effort = candidate;
    double best_effort_score =
        legal(candidate.x_mm, candidate.y_mm)
            ? nearestReservationDistanceSq(team_id, reservations, candidate.x_mm, candidate.y_mm)
            : -std::numeric_limits<double>::infinity();

    // Tries one point: returns it when legal and unblocked, else folds it into the exhaustion
    // fallback (best_effort/best_effort_score) and returns std::nullopt.
    auto const try_point = [&](double x_mm, double y_mm) -> std::optional<SpawnPoint> {
        if (!legal(x_mm, y_mm)) return std::nullopt;
        if (!reservationBlocks(team_id, x_mm, y_mm, reservations, min_separation_mm)) {
            return SpawnPoint{x_mm, y_mm};
        }
        double const score = nearestReservationDistanceSq(team_id, reservations, x_mm, y_mm);
        if (score > best_effort_score) {
            best_effort_score = score;
            best_effort = SpawnPoint{x_mm, y_mm};
        }
        return std::nullopt;
    };

    if (clamp_plane.has_value()) {
        Vec3d const direction = normalized(clamp_plane->direction);
        for (int ring = 1; ring <= k_max_search_rings; ++ring) {
            for (int sign : {-1, 1}) {
                double const offset_mm =
                    static_cast<double>(sign * ring) * k_reservation_search_step_mm;
                if (std::optional<SpawnPoint> const found =
                        try_point(candidate.x_mm + direction.x * offset_mm,
                                  candidate.y_mm + direction.y * offset_mm)) {
                    return *found;
                }
            }
        }
        return best_effort;
    }

    for (int ring = 1; ring <= k_max_search_rings; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
                double const x_mm = candidate.x_mm + dx * k_reservation_search_step_mm;
                double const y_mm = candidate.y_mm + dy * k_reservation_search_step_mm;
                if (std::optional<SpawnPoint> const found = try_point(x_mm, y_mm)) return *found;
            }
        }
    }
    return best_effort;
}

// The zone/extent placement shared by selectSpawn and spawnPickRefusal's zone check: the clamped
// request, held to the nearest matching zone (kept when already inside one), and the zone that
// bound it (nullptr when no zone applied, matched when at least one zone serves this team but the
// request landed outside all of them, so the extent is the legal region instead).
struct ZonePlacement {
    SpawnPoint candidate;
    SpawnZone const* zone = nullptr;
    bool any_zone_for_team = false;
};

ZonePlacement placeInZone(GameMap const& map, std::uint8_t team_id,
                          std::span<std::uint8_t const> zone_owners, double clamped_x_mm,
                          double clamped_y_mm) {
    double best_distance_sq = std::numeric_limits<double>::infinity();
    SpawnPoint best{clamped_x_mm, clamped_y_mm};
    SpawnZone const* best_zone = nullptr;
    SpawnZone const* contained_zone = nullptr;
    bool matched = false;
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        SpawnZone const& zone = map.spawn_zones[i];
        if (!zoneTeamServes(effectiveSpawnZoneTeam(map, zone_owners, i), team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, clamped_x_mm, clamped_y_mm)) {
            contained_zone = &zone;
            break;
        }
        RegionPoint const anchor = planShapeAnchorMm(zone.footprint, map.region_points);
        double const dx = anchor.x_mm - clamped_x_mm;
        double const dy = anchor.y_mm - clamped_y_mm;
        double const distance_sq = dx * dx + dy * dy;
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best = SpawnPoint{anchor.x_mm, anchor.y_mm};
            best_zone = &zone;
        }
    }
    if (contained_zone != nullptr) return {{clamped_x_mm, clamped_y_mm}, contained_zone, matched};
    if (matched) return {best, best_zone, matched};
    return {{clamped_x_mm, clamped_y_mm}, nullptr, matched};
}

}  // namespace

SpawnPoint defaultSpawnRequest(GameMap const& map, std::uint8_t team_id,
                               std::span<std::uint8_t const> zone_owners) {
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        if (!zoneTeamServes(effectiveSpawnZoneTeam(map, zone_owners, i), team_id)) continue;
        RegionPoint const anchor =
            planShapeAnchorMm(map.spawn_zones[i].footprint, map.region_points);
        return SpawnPoint{anchor.x_mm, anchor.y_mm};
    }
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    if (bounds.shape == PlayBoundsShape::k_circle) {
        return SpawnPoint{bounds.center_x_mm, bounds.center_y_mm};
    }
    return SpawnPoint{(bounds.min_x_mm + bounds.max_x_mm) / 2.0,
                      (bounds.min_y_mm + bounds.max_y_mm) / 2.0};
}

SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                       std::span<std::uint8_t const> zone_owners, double requested_x_mm,
                       double requested_y_mm, std::span<SpawnPoint const> reservations,
                       double min_separation_mm, std::optional<Slice> const& clamp_plane) {
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    bool const rounds_outside_circle =
        bounds.shape == PlayBoundsShape::k_circle &&
        !boundsContain(bounds, static_cast<double>(std::llround(requested_x_mm)),
                       static_cast<double>(std::llround(requested_y_mm)));
    BoundsPointMm const clamped = rounds_outside_circle
                                      ? clampToBoundsWholeMm(bounds, requested_x_mm, requested_y_mm)
                                      : clampToBounds(bounds, requested_x_mm, requested_y_mm);

    ZonePlacement const placement =
        placeInZone(map, team_id, zone_owners, clamped.x_mm, clamped.y_mm);
    SpawnPoint const candidate = placement.candidate;

    if (!reservationBlocks(team_id, candidate.x_mm, candidate.y_mm, reservations,
                           min_separation_mm)) {
        return candidate;
    }

    if (placement.zone != nullptr) {
        return searchOutward(team_id, candidate, reservations, min_separation_mm, clamp_plane,
                             [&](double x_mm, double y_mm) {
                                 return pointInPlanShape(map, placement.zone->footprint, x_mm,
                                                         y_mm);
                             });
    }
    return searchOutward(
        team_id, candidate, reservations, min_separation_mm, clamp_plane,
        [&](double x_mm, double y_mm) { return boundsContain(bounds, x_mm, y_mm); });
}

bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id,
                      std::span<std::uint8_t const> zone_owners, double x_mm, double y_mm,
                      std::span<SpawnPoint const> reservations, double min_separation_mm) {
    return spawnPickRefusal(map, team_id, zone_owners, x_mm, y_mm, reservations,
                            min_separation_mm) == SpawnPickRefusal::k_none;
}

SpawnPickRefusal spawnPickRefusal(GameMap const& map, std::uint8_t team_id,
                                  std::span<std::uint8_t const> zone_owners, double x_mm,
                                  double y_mm, std::span<SpawnPoint const> reservations,
                                  double min_separation_mm) {
    if (!boundsContain(effectivePlayBounds(map), x_mm, y_mm)) {
        return SpawnPickRefusal::k_outside_bounds;
    }
    bool matched = false;
    bool inside_a_matching_zone = false;
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        SpawnZone const& zone = map.spawn_zones[i];
        if (!zoneTeamServes(effectiveSpawnZoneTeam(map, zone_owners, i), team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, x_mm, y_mm)) {
            inside_a_matching_zone = true;
            break;
        }
    }
    if (matched && !inside_a_matching_zone) return SpawnPickRefusal::k_outside_zone;
    if (reservationBlocks(team_id, x_mm, y_mm, reservations, min_separation_mm)) {
        return SpawnPickRefusal::k_reserved_nearby;
    }
    return SpawnPickRefusal::k_none;
}

bool spawnSpotLost(GameMap const& map, std::uint8_t team_id,
                   std::span<std::uint8_t const> zone_owners, double x_mm, double y_mm) {
    if (team_id == k_spectator_team) return false;
    bool in_flag_zone = false;
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        SpawnZone const& zone = map.spawn_zones[i];
        if (!pointInPlanShape(map, zone.footprint, x_mm, y_mm)) continue;
        if (zoneTeamServes(effectiveSpawnZoneTeam(map, zone_owners, i), team_id)) return false;
        if (zone.zone_index != k_spawn_zone_unlinked &&
            map.zones[static_cast<std::size_t>(zone.zone_index)].kind == MapZoneKind::k_flag) {
            in_flag_zone = true;
        }
    }
    return in_flag_zone;
}

}  // namespace unbound
