#pragma once

#include <cstdint>

#include "src/unbound/world/map_data.hpp"

namespace unbound {

// Server-side spawn placement: the algorithm over the map's authored
// SpawnZone data (world/spawn_zone.hpp), kept apart from it so the data stays
// a leaf. Not sim state -- selection happens between ticks, never inside
// stepWorld.

// A resolved spawn column in world millimetres; the caller's spawn factory
// resolves the surface height under it and rounds to the fixed-point grid.
struct SpawnPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
};

// Where `team_id` actually spawns, given the point a client asked for.
//
// The request is first clamped to the map extent (grids are centered on world
// (0, 0)), which is the whole answer for a map that declares no zone this team
// may use -- team 0 ("no team") matches only unbound zones, so today's maps
// behave exactly as before. Otherwise the clamped point stands when it already
// lies inside a matching zone (the player picked a legal spot), and is
// otherwise pulled to the anchor of the matching zone nearest to it.
[[nodiscard]] SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                                     double requested_x_mm, double requested_y_mm);

// Whether (x, y) is a spawn point `team_id` may legally ASK for: true when the
// map declares no zone this team may use (picking anywhere is legal then), else
// only inside a zone zoneServesTeam accepts. The picker's refusal rule, kept in
// the same file as selectSpawn so the client's "I will not send this" and the
// server's "I will place it here" can never drift apart: a point this returns
// true for is exactly a point selectSpawn returns unchanged (up to the extent
// clamp). selectSpawn's relocation stands as the server-side safety net for a
// stale or malformed request.
[[nodiscard]] bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id, double x_mm,
                                    double y_mm);

}  // namespace unbound
