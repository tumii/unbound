/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"

// What a side senses of its enemies (detection spheres, carried flags, vision, tracking lasers)
// and the update that turns it into knowledge. Pure functions of the world, the map and the
// previous knowledge; a client runs it for its own side, a server can run the same update once
// per team.
// ISSUE 26-12-22-30 Undetected enemies are hidden only by the client
namespace unbound::visibility {

/// \brief World time between two knowledge updates of `KnowledgeTracker`.
inline constexpr NanosecondI64 k_knowledge_period = std::int64_t{100'000'000} * ns;
/// \brief The most time one update credits or debits (a stalled frame gains at most one quarter).
inline constexpr NanosecondI64 k_knowledge_max_step = std::int64_t{500'000'000} * ns;
/// \brief How far a sensor sees, from its eye.
inline constexpr double k_vision_range_mm = 250'000.0;
/// \brief Half the opening angle of a sensor's view cone about its aim direction.
inline constexpr double k_vision_half_angle_rad = std::numbers::pi / 4.0;
/// \brief Sample spacing (and first probe distance) of a vision ray's solid march.
inline constexpr double k_vision_los_step_mm = 500.0;
/// \brief The most vision rays one `stepKnowledge` call casts.
inline constexpr int k_vision_ray_budget = 32;
/// \brief The most candidate rays one enemy's vision verdict casts; with
///   `k_vision_ray_budget`, 8 enemies get a full set of candidate rays per update.
inline constexpr int k_vision_rays_per_agent = 4;

/// \brief One detection sphere of a side, placed in the world.
struct PlacedSphere {
    DetectionSphere sphere;
    Vec3<double> centre_mm;
};

/// \brief Every detection sphere of `side` in `world`.
/// \pre every agent's `spawn.suit_type` valid.
/// \detail Numbered side: first one sphere at `flag.spawn.stand` per `world.flags` entry with
///   `flagTeam(flag) == side.team_id` (whatever its phase), in `world.flags` order:
///   `k_zone_stand_detection` for a zone flag (`isZoneFlag`), `k_flag_stand_detection` for every
///   other; then, for any side, one `k_agent_detection` at the capsule centre (feet + suit height
///   / 2) of every agent of `world.agents` with `armor > 0` that is not a subject of `side`, in
///   `world.agents` order. A zone flag nobody owns gives no sphere to any side. A teamless side has
///   no stand sphere. Pure.
[[nodiscard]] std::vector<PlacedSphere> detectionSpheres(WorldState const& world,
                                                         KnowledgeSide side);

/// \brief Whether the segment `from_mm` -> `to_mm` comes within `sparse_range` of the centre of
///   any of `spheres` (closest point of the segment, inclusive). `from_mm == to_mm` tests the
///   point. False for empty `spheres`. Pure.
[[nodiscard]] bool segmentMeetsDetection(std::span<PlacedSphere const> spheres,
                                         Vec3<double> const& from_mm, Vec3<double> const& to_mm);

/// \brief The most quarters any sphere of `side` gives `target` in `world`.
/// \pre every agent's `spawn.suit_type` valid.
/// \detail Spheres: (a) for a numbered side, one centred on `flag.spawn.stand` of every
///   `world.flags` entry with `flagTeam(flag) == side.team_id` (whatever the flag's phase):
///   `k_zone_stand_detection` for a zone flag (`isZoneFlag`), `k_flag_stand_detection` for every
///   other, so a zone flag nobody owns gives no sphere to any side; (b) `k_agent_detection`
///   centred on the capsule centre (feet + suit height / 2) of every agent of `world.agents` with
///   `armor > 0` that is not a subject (`!isKnowledgeSubject(side, agent)`). Distance to
///   `target`'s capsule centre, 3D Euclidean, each sphere giving `detectionQuarters(sphere,
///   distance)`. A teamless side (`team_id == 0`) has no stand sphere. 0 when there is no sphere.
///   Pure.
[[nodiscard]] int sphereQuarters(WorldState const& world, KnowledgeSide side,
                                 PlayerState const& target);

/// \brief Whether `sensor` passes the cheap vision gates for point `point_mm`: distance from
///   `eyePoint(sensor)` in `(0, k_vision_range_mm]` and angle to `aimDirFromViewAngles(sensor)`
///   at most `k_vision_half_angle_rad` (boundaries inclusive, the angle within a 1e-9 rad rounding
///   tolerance). Pure, no map.
/// \pre `sensor.spawn.suit_type` valid.
[[nodiscard]] bool visionCandidate(PlayerState const& sensor, Vec3<double> const& point_mm);

/// \brief Whether the straight segment `from_mm` -> `to_mm` meets no solid map sample:
///   `!clearanceAlong(map, from_mm, unit, |to - from|, k_vision_los_step_mm,
///   k_vision_los_step_mm).hit` with `unit = (to - from) / |to - from|`. Deployables and agents
///   never block. Walls thinner than about one step can be missed at grazing angles. Pure.
/// \pre `from_mm != to_mm`.
[[nodiscard]] bool visionRayClear(GameMap const& map, Vec3<double> const& from_mm,
                                  Vec3<double> const& to_mm);

// ISSUE 26-12-14-09 a marked enemy shows only the knowledge tag a remembered enemy also gets
// ISSUE 26-12-14-12 a visible enemy's tag is cut at an occluder edge while a remembered one draws
// through
/// \brief Ids of the enemies a laser of `side` rests on in `world`, ascending, no duplicates.
/// \detail (a) every non-subject agent with `armor > 0`: its `look.laser_mark`; (b) every
///   `k_marker_turret` deployable with `hitpoints > 0`, `marked_agent` set and belonging to the
///   side (numbered side: `spawn.team_id == side.team_id`; teamless side: `spawn.owner ==
///   side.agent_id`): its `marked_agent`. An id counts only when it names an agent of
///   `world.agents` with `armor > 0` that is a subject of `side`. Pure; casts no ray.
[[nodiscard]] std::vector<std::uint64_t> laserTrackedAgents(WorldState const& world,
                                                            KnowledgeSide side);

/// \brief One knowledge update of `prev.side` at `world.tick`.
/// \pre `world.tick >= prev.updated_at`; every agent's `spawn.suit_type` valid and
///   `live.slots.current < k_inventory_slot_count`.
/// \detail `dt = min(world.tick - prev.updated_at, k_knowledge_max_step)`. Result: `side` and
///   `vision_cursor` as below, `updated_at = world.tick`, one entry per subject of `world.agents`
///   with `armor > 0`, ascending id (an absent or dead enemy's entry is dropped; a new one starts
///   from `{gathered 0, no track, seen false}`). Per entry, `floor` is `k_info_gathered_max` when
///   the enemy carries a flag of `world.flags`, of whatever team (`flagIndexHeldBy`), else
///   `sphereQuarters(...) * k_info_quarter_duration`:
///   1. id in `laserTrackedAgents(world, side)` -> `tracked_until = world.tick +
///      k_laser_track_duration`;
///   2. tracked (`tracked_until > world.tick`) -> `gathered = k_info_gathered_max`;
///      else `seen` -> `min(max, gathered + dt)`; else `max(0, gathered - dt)`;
///   3. `gathered = max(gathered, floor)`.
///   Vision (the `seen` verdict) is evaluated first, after step 1 and before step 2, and step 2
///   uses this call's fresh verdict. It is evaluated only for entries that are not tracked after
///   step 1 and whose floor is below `k_info_gathered_max`; the others keep their `seen` unchanged
///   and it does not affect them. Those entries are visited in ascending id starting with the
///   first id greater than `prev.vision_cursor`, wrapping once. For each, the candidate rays are
///   the (sensor, point) pairs with sensor = a non-subject agent with `armor > 0`, point in order
///   (capsule centre, `eyePoint(target)`), `visionCandidate(sensor, point)` true; sensors in
///   ascending eye-to-capsule-centre distance, ties by lower agent id, both points of a sensor
///   before the next sensor. Only the first `k_vision_rays_per_agent` candidates count. Rays
///   (`visionRayClear(map, eyePoint(sensor), point)`) are cast in that order until one is clear
///   (`seen = true`) or the counted candidates run out (`seen = false`; no candidate at all:
///   `seen = false` with no ray). At most `k_vision_ray_budget` rays are cast per call in total:
///   an entry is skipped only when fewer rays remain in the budget than its counted candidates;
///   it and every entry after it keep their previous `seen`, and the next call starts from it.
///   `vision_cursor` = the id of the last entry that got a fresh verdict, else
///   `prev.vision_cursor`. Pure; deterministic for equal inputs.
[[nodiscard]] TeamKnowledge stepKnowledge(TeamKnowledge const& prev, WorldState const& world,
                                          GameMap const& map);

/// \brief Whether a tracker holding `held` (nullptr: none) steps for a world at `tick` and `side`.
/// \detail True when `held` is null, `held->side != side`, `tick < held->updated_at` (each a
///   start-over), or `tick - held->updated_at >= k_knowledge_period`; false otherwise. Pure.
[[nodiscard]] bool knowledgeDue(TeamKnowledge const* held, TickPoint tick, KnowledgeSide side);

/// \brief The frame-side driver: steps a side's knowledge every `k_knowledge_period` of world
///   time.
/// \detail `update(world, map, side)`: starts over (`TeamKnowledge{side, world.tick}` with no
///   entries, stepped once immediately with dt 0) when there is no knowledge yet, after `reset()`,
///   when `side` differs from the held side, or when `world.tick` is earlier than the held
///   `updated_at`; otherwise steps (`stepKnowledge`) exactly when `world.tick - updated_at >=
///   k_knowledge_period`, else returns the held knowledge unchanged. `steps()` counts
///   `stepKnowledge` calls since construction (kept across `reset`).
class KnowledgeTracker {
   public:
    /// \brief The side's knowledge as of the latest step (see the class \detail); valid until the
    ///   next `update` or `reset`.
    /// \pre as `stepKnowledge`'s for `world`.
    TeamKnowledge const& update(WorldState const& world, GameMap const& map, KnowledgeSide side);
    /// \brief Whether `update` with a world at `tick` and `side` would call `stepKnowledge`: true
    ///   when there is no knowledge yet, after `reset()`, when `side` differs from the held side,
    ///   when `tick` is earlier than the held `updated_at` (each a start-over), or when `tick -
    ///   updated_at >= k_knowledge_period`; false otherwise; that is, `knowledgeDue(held(), tick,
    ///   side)`. Changes nothing.
    [[nodiscard]] bool due(TickPoint tick, KnowledgeSide side) const;
    /// \brief The held knowledge (what the last `update` returned), or nullptr when there is none
    ///   (never updated, or after `reset()`); valid until the next `update` or `reset`.
    [[nodiscard]] TeamKnowledge const* held() const;
    /// \brief Forgets the held knowledge; the next `update` starts over. `steps()` is kept.
    void reset();
    /// \brief How many times `stepKnowledge` ran since construction.
    [[nodiscard]] std::uint64_t steps() const { return m_steps; }

   private:
    /// \brief Whether `update` at `tick` for `side` starts over (no knowledge, another side or a
    ///   tick earlier than the held `updated_at`).
    [[nodiscard]] bool startsOver(TickPoint tick, KnowledgeSide side) const;

    std::optional<TeamKnowledge> m_knowledge;
    std::uint64_t m_steps = 0;
};

}  // namespace unbound::visibility
