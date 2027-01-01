/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"

namespace unbound {

// Server-side spawn placement: the algorithm over the map's authored
// SpawnZone data (world/spawn_zone.hpp), kept apart from it so the data stays
// a leaf. Not sim state -- selection happens between ticks, never inside
// stepWorld.
//
// A fresh spawn's own invulnerability (AgentLive::vitals.spawn_hold_remaining_ns,
// physics/physics_world.hpp) is what protects it from a camper; this module's
// only remaining job is keeping teammates' reservations apart so two players
// don't materialise on top of each other.

/// \brief A reserved spawn column in world millimetres plus the team that holds it; also the shape
///   of selectSpawn's return value (team_id meaningless there).
struct SpawnPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::uint8_t team_id = 0;
};

/// \brief Ring-walk step of selectSpawn's relocation (1 m).
inline constexpr double k_reservation_search_step_mm = 1000.0;

/// \brief Whether `team_id` and `other_team` share a side for the reservation rule: equal teams,
///   or either being 0 (a teamless mode keeps EVERY player apart).
[[nodiscard]] constexpr bool sameSide(std::uint8_t team_id, std::uint8_t other_team) {
    return team_id == 0 || other_team == 0 || team_id == other_team;
}

/// \brief True when a reservation on the same side (sameSide) lies strictly closer than
///   `min_separation_mm` (plan-view Euclidean) to (x, y).
/// \detail `min_separation_mm <= 0` never blocks; an empty span never blocks; reservations on the
///   other side are ignored entirely.
[[nodiscard]] bool reservationBlocks(std::uint8_t team_id, double x_mm, double y_mm,
                                     std::span<SpawnPoint const> reservations,
                                     double min_separation_mm);

/// \brief Where `team_id` actually spawns: the request clamped to effectivePlayBounds(map) --
///   clampToBounds per axis for a rectangle. For a circle, a request whose whole-mm rounding
///   (std::llround per axis) lies outside the circle becomes clampToBoundsWholeMm (whole mm,
///   inside the circle exactly); any other request goes through clampToBounds: kept as given
///   when boundsContain accepts it, else moved onto the circle along its ray from the centre (so
///   a request just outside whose rounding is inside, e.g. (6000.3, 0) on a 6000 mm circle about
///   the origin, becomes (6000, 0)) -- held
///   to a zone the team may use (kept when already inside one, else pulled to the nearest matching
///   zone's anchor), then relocated only if reservationBlocks it.
/// \detail Relocation is a deterministic outward walk, no RNG, returning the FIRST point that is
///   legal (inside the same zone footprint, or effectivePlayBounds(map) when no zone applied) and
///   not blocked. When no visited point is unblocked it returns the legal visited point (candidate
///   included) FARTHEST from the nearest same-side reservation. Same inputs, same answer, bit for
///   bit. Live bodies play no part any more: the spawn orb
///   (AgentLive::vitals.spawn_hold_remaining_ns) is what protects a fresh spawn.
///
///   `clamp_plane` is the session's movement clamp (MovementConstraint::plane): std::nullopt for
///   free heading walks concentric square rings around the candidate
///   (k_reservation_search_step_mm apart, fixed (dy, dx) row-major order) same as always. A
///   present Slice walks ONLY along that plane's direction (fixed step multiples, negative before
///   positive, k_reservation_search_step_mm apart) instead -- a clamped session's step()
///   reprojects every position onto this line every tick (physics_world.cpp projectOntoSlice),
///   discarding whatever a 2D ring step gained perpendicular to it, so only motion along the
///   plane's own direction is guaranteed to survive into the separation the sim actually keeps.
///
///   `zone_owners`: a mode's live zone ownership (one byte per `map.zones` entry, map order,
///   each in [0, k_max_teams] or k_zone_closed) or empty for the authored owners; a linked spawn
///   zone serves world/spawn_zone.hpp's effectiveSpawnZoneTeam (nobody while its zone is
///   closed), an unlinked one its own team as before.
/// \pre `reservations` has no default; pass an explicit empty span for "nobody else".
///   `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                                     std::span<std::uint8_t const> zone_owners,
                                     double requested_x_mm, double requested_y_mm,
                                     std::span<SpawnPoint const> reservations,
                                     double min_separation_mm,
                                     std::optional<Slice> const& clamp_plane);

/// \brief The request a server places for an entrant with no spawn pick on record: the anchor
///   (planShapeAnchorMm) of the first spawn zone in map order that serves `team_id` right now
///   (zoneTeamServes over effectiveSpawnZoneTeam), else the centre of effectivePlayBounds(map)
///   (the circle's centre, the rectangle's midpoint) when no zone serves it.
/// \detail The result is a request, not a placement: selectSpawn still clamps it, holds it to a
///   zone and keeps it off reservations. Pure; team_id of the result is 0.
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] SpawnPoint defaultSpawnRequest(GameMap const& map, std::uint8_t team_id,
                                             std::span<std::uint8_t const> zone_owners);

/// \brief The picker's refusal rule, the client half of selectSpawn: false when the point lies
///   outside effectivePlayBounds(map), outside every zone this team may use (when the map declares
///   any), or when reservationBlocks it. A point this accepts is returned unchanged by selectSpawn.
/// \detail `zone_owners`: a mode's live zone ownership (one byte per `map.zones` entry, map order,
///   each in [0, k_max_teams] or k_zone_closed) or empty for the authored owners; a linked spawn
///   zone serves world/spawn_zone.hpp's effectiveSpawnZoneTeam (nobody while its zone is
///   closed), an unlinked one its own team as before.
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id,
                                    std::span<std::uint8_t const> zone_owners, double x_mm,
                                    double y_mm, std::span<SpawnPoint const> reservations,
                                    double min_separation_mm);

/// \brief The refusal reason for (x, y): bounds first (a point outside effectivePlayBounds(map),
///   edges inclusive, is k_outside_bounds regardless of zones or reservations), then zone (a point
///   outside the zone is refused even if also reserved), then reservation, else k_none.
///   spawnPickAllowed == (this == k_none).
/// \detail `zone_owners`: a mode's live zone ownership (one byte per `map.zones` entry, map order,
///   each in [0, k_max_teams] or k_zone_closed) or empty for the authored owners; a linked spawn
///   zone serves world/spawn_zone.hpp's effectiveSpawnZoneTeam (nobody while its zone is
///   closed), an unlinked one its own team as before.
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] SpawnPickRefusal spawnPickRefusal(GameMap const& map, std::uint8_t team_id,
                                                std::span<std::uint8_t const> zone_owners,
                                                double x_mm, double y_mm,
                                                std::span<SpawnPoint const> reservations,
                                                double min_separation_mm);

/// \brief The server line a player gets when its spawn spot is lost (spawnSpotLost).
inline constexpr std::string_view k_spawn_spot_lost_line =
    "that spawn zone is not your team's: pick a new spot";

/// \brief Whether world point (x, y) is a spawn spot in a flag zone that `team_id` may not use
///   right now: some spawn zone linked to a `k_flag` zone contains the point, and no spawn zone
///   that serves `team_id` (zoneTeamServes over effectiveSpawnZoneTeam) contains it.
/// \detail Containment is pointInPlanShape, as for spawnPickRefusal. False for
///   k_spectator_team, for a point in no flag zone, and on a map without one. MERC is served by
///   every open zone, so for it only a closed flag zone is lost. Where it is true, spawnPickRefusal
///   is k_outside_zone or k_outside_bounds for a team that some zone serves. Pure.
///   `zone_owners`: as for spawnPickRefusal (empty = the authored owners).
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] bool spawnSpotLost(GameMap const& map, std::uint8_t team_id,
                                 std::span<std::uint8_t const> zone_owners, double x_mm,
                                 double y_mm);

}  // namespace unbound
