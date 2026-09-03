#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/world/map_data.hpp"

namespace unbound {

// Server-side spawn placement: the algorithm over the map's authored
// SpawnZone data (world/spawn_zone.hpp), kept apart from it so the data stays
// a leaf. Not sim state -- selection happens between ticks, never inside
// stepWorld.

/// \brief A resolved spawn column in world millimetres; the caller's spawn factory resolves the
///   surface height under it and rounds to the fixed-point grid.
/// \detail Also the shape of an OCCUPIED point passed into selectSpawn -- a body already standing
///   in the world, or one this same batch just placed. `team_id` is that body's team (0 = no
///   team); it is what tells selectSpawn a teammate from an enemy, and is meaningless/ignored on
///   selectSpawn's own return value.
struct SpawnPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::uint8_t team_id = 0;
};

/// \brief No body is EVER placed within this plan-view distance of another, teammate or enemy
///   alike -- pure physical-overlap avoidance, sized off body/capsule radius, not off any weapon.
/// \detail The one constant callers and tests share for "how close is too close, structurally",
///   so it never drifts between them.
inline constexpr double k_min_body_overlap_mm = 2000.0;

/// \brief The larger distance an ENEMY body (SpawnPoint::team_id different from the team being
///   placed -- or, in a teamless mode, EVERY body) is never placed within instead of
///   k_min_body_overlap_mm.
/// \detail A fairness rule, not an overlap one, so it does not apply between teammates at all
///   (standing near a friendly body is not a threat). Derived from the weapon table
///   (physics/projectile.hpp) rather than restated as a number here, so a weapon's splash radius
///   retune can never leave this silently stale.
///
///   This is MITIGATION, not a guarantee. A camper who simply walks to wherever you appear beats
///   any fixed distance -- clearance only helps against a shooter who stays where they are (see
///   docs/ISSUES.md's duel spawn/despawn loop entry, where that was exactly the failure).
///   selectSpawn's exhaustion fallback (see its own doc below) picks the legal point farthest from
///   any live enemy when a zone cannot fully satisfy this distance, but that is still a last
///   resort, not a first choice: the ordinary success path takes the FIRST point that clears every
///   requirement, not the best one available. A durable fix still needs either spawn protection (a
///   brief invulnerability/no-damage window on arrival) or always preferring the farthest legal
///   point over the first far-enough one; neither is built.
[[nodiscard]] double minEnemyClearanceMm();

/// \brief Where `team_id` actually spawns, given the point a client asked for and the plan-view
///   positions of every body already occupying the map (live agents, plus anything the caller
///   already placed earlier in this same batch -- selectSpawn has no notion of "batch" itself, it
///   only ever sees the points it is told about).
/// \detail The request is first clamped to the map extent (grids are centered on world (0, 0)),
///   which is the whole answer for a map that declares no zone this team may use -- team 0 ("no
///   team") matches only unbound zones, so today's maps behave exactly as before. Otherwise the
///   clamped point stands when it already lies inside a matching zone (the player picked a legal
///   spot), and is otherwise pulled to the anchor of the matching zone nearest to it.
///
///   That candidate is then checked against `occupied`: each entry demands k_min_body_overlap_mm
///   if it shares `team_id` (0 spawning team means "teamless mode", where nobody counts as a
///   teammate -- every occupied point is treated as an enemy instead), else
///   minEnemyClearanceMm(). If the candidate already clears every entry at its own required
///   distance, it stands unchanged. Otherwise a deterministic outward search -- concentric square
///   rings around the candidate, k_min_body_overlap_mm apart (the SMALL step even when an enemy is
///   present: reaching minEnemyClearanceMm() just takes a few more rings, and the fine step is
///   what gives the exhaustion fallback below real candidates inside a zone too small for the full
///   clearance), each ring visited in a fixed (dy, dx) row-major order, no RNG -- returns the
///   FIRST point in that order which is still LEGAL (inside the same zone footprint the candidate
///   resolved to, or inside the map extent when no zone applied) and clears every occupied point
///   at ITS required distance. Not necessarily the closest legal point (a ring's corners are
///   visited before its edge midpoints, and a corner is farther from the candidate than a
///   midpoint) -- only that the same (map, team, request, occupied) always yields the same answer.
///
///   A zone too small for its team's headcount -- or too small to ever reach minEnemyClearanceMm()
///   from an enemy at all -- exhausts the search. It does NOT fall back to the original candidate
///   then: that would spawn the entrant exactly where the crowding body (often the very camper
///   this rule exists to route around) is standing. Instead it returns whichever LEGAL point the
///   walk visited (the original candidate included) sits FARTHEST from the nearest enemy -- "as
///   far as this zone honestly allows", not "in his lap". Teammates never enter that distance --
///   they are not the threat -- so a zone crowded only by teammates still exhausts toward nothing
///   worse than the ordinary overlap fallback.
/// \pre `occupied` has no default: a caller that forgets it silently gets "nobody else is
///   spawning" rather than a compile error, exactly the bug this function exists to prevent. Pass
///   an explicit empty span to mean that.
[[nodiscard]] SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                                     double requested_x_mm, double requested_y_mm,
                                     std::span<SpawnPoint const> occupied);

/// \brief Whether (x, y) is a spawn point `team_id` may legally ASK for: true when the map
///   declares no zone this team may use (picking anywhere is legal then), else only inside a zone
///   zoneServesTeam accepts.
/// \detail The picker's refusal rule, kept in the same file as selectSpawn so the client's "I will
///   not send this" and the server's "I will place it here" can never drift apart: with no other
///   body close enough to trigger selectSpawn's overlap/enemy-clearance rules, a point this
///   returns true for is exactly a point selectSpawn returns unchanged (up to the extent clamp) --
///   crowding is the one case selectSpawn may still relocate a legal pick, and this picker-side
///   check has no occupancy to know about that. selectSpawn's relocation stands as the
///   server-side safety net for a stale/malformed request AND for that crowded case.
[[nodiscard]] bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id, double x_mm,
                                    double y_mm);

}  // namespace unbound
