#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/world/map_data.hpp"

// The flag: the map-side ObjectiveKind::k_flag_stand's runtime state -- data plus the pure
// predicates every consumer (the sim, the server, both renderers) shares. Depends only on core +
// world (GameMap/MapObjective), so it sits beside deployable.hpp on :types; the algorithm that
// steps a flag through a tick lives in flag_step.hpp/.cpp (:sim) instead.

namespace unbound {

/// \brief Where a flag is: `k_home` (at its own stand), `k_carried` (an agent holds it),
///   `k_flying` (thrown or dropped and still falling/sliding), `k_dropped` (settled on the ground,
///   not yet returned).
enum class FlagPhase : std::uint8_t { k_home, k_carried, k_flying, k_dropped };

/// \brief Number of `FlagPhase` values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_flag_phase_count = 4;

/// \brief One flag: the element type of `WorldState::flags`, one per `ObjectiveKind::k_flag_stand`
///   objective of the map, in objective order (`initialFlags`).
/// \detail Fixed-point like `PlayerState`. `position` is the pole base: equals `stand` while
///   `k_home`, the holder's capsule centre while `k_carried` (the renderer alone offsets the held
///   pose), a ballistic point while `k_flying`, the settled ground point while `k_dropped`.
///   `holder` is meaningful only while `k_carried` (0 is a valid id: the host's own ego);
///   `velocity` only while `k_flying`; `return_remaining_ns` only while `k_flying`/`k_dropped`.
struct FlagState {
    std::uint8_t team_id = 1;
    FlagPhase phase = FlagPhase::k_home;
    Vec3Point<ExactLength> stand;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::uint64_t holder = 0;
    NanosecondI64 return_remaining_ns = 0 * ns;
};

/// \brief 3m tall pole -- draft "3m tall pole, 1m broad T-bar, 1m x 1m colored patch".
inline constexpr MilliMeterF64 k_flag_pole_height_mm = 3000.0 * mm;
/// \brief The T-bar's width -- see `k_flag_pole_height_mm`.
inline constexpr MilliMeterF64 k_flag_tbar_width_mm = 1000.0 * mm;
/// \brief The team-coloured patch's side -- see `k_flag_pole_height_mm`.
inline constexpr MilliMeterF64 k_flag_patch_mm = 1000.0 * mm;
/// \brief The pole's radius (engineering, visual only).
inline constexpr MilliMeterF64 k_flag_pole_radius_mm = 40.0 * mm;
/// \brief Half the patch's thickness (engineering, visual only).
inline constexpr MilliMeterF64 k_flag_patch_half_thickness_mm = 20.0 * mm;

/// \brief The stand's disc radius -- draft "3m diameter circular plain".
inline constexpr MilliMeterF64 k_flag_stand_radius_mm = 1500.0 * mm;
/// \brief The stand disc's thickness (engineering, visual only -- the stand is NOT a solid).
inline constexpr MilliMeterF64 k_flag_stand_thickness_mm = 50.0 * mm;
/// \brief The socket's radius -- draft "0.3m high cylinder" (the socket's own radius is an
///   engineering choice, visual only).
inline constexpr MilliMeterF64 k_flag_socket_radius_mm = 150.0 * mm;
/// \brief The socket's height -- draft "0.3m high cylinder".
inline constexpr MilliMeterF64 k_flag_socket_height_mm = 300.0 * mm;

/// \brief Horizontal touch radius: an agent whose capsule centre is within this many mm of the
///   pole base (horizontally) touches the flag -- engineering choice, generous enough for a light
///   suit skiing past at 100 km/h to touch it in one 10 ms tick.
inline constexpr MilliMeterF64 k_flag_grab_radius_mm = 1500.0 * mm;
/// \brief Vertical touch half-height, the pole's own height -- see `k_flag_grab_radius_mm`.
inline constexpr MilliMeterF64 k_flag_grab_half_height_mm = 3000.0 * mm;

/// \brief The default unheld-return timer, 30 seconds -- developer decision 2026-09-12.
inline constexpr NanosecondI64 k_flag_return_default_ns = 30'000'000'000 * ns;

/// \brief How far above the pole base the ground probe starts -- engineering choice, sees 1.5 m
///   below the pole base per tick, safe up to 150 m/s of fall.
inline constexpr MilliMeterF64 k_flag_ground_probe_up_mm = 500.0 * mm;
/// \brief How far below the probe's start the ground probe searches -- see
///   `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_range_mm = 2000.0 * mm;
/// \brief The ground probe's march step -- see `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_step_mm = 250.0 * mm;

/// \brief The held pole top's anchor, in the aim frame relative to the holder's own eye point
///   (`eyePoint`): `forward`/`right`/`up` place it ahead of and above the eye, offset to the
///   right -- engineering choices (2026-09-12 art-critic fix round 2) sized so the whole 1 m
///   patch hanging below it lands in the upper-right quadrant of a 90 degree horizontal-FOV
///   first-person view, clear of both the crosshair and the held-weapon list, with the pole tip
///   staying above a light suit's own feet (by 0.05 m; a medium suit clears by 0.25 m, a heavy
///   suit by 0.45 m). Deliberately NOT suit-scaled (unlike `throwOrigin`'s own offsets): the
///   patch itself is a fixed 1 m regardless of suit, so scaling this distance per suit would
///   change its on-screen size instead of just its clearance -- every suit gets the same
///   framing, only the tip-above-feet margin varies with the suit's own eye height.
inline constexpr MilliMeterF64 k_flag_held_forward_mm = 2600.0 * mm;
/// \brief See `k_flag_held_forward_mm`.
inline constexpr MilliMeterF64 k_flag_held_right_mm = 450.0 * mm;
/// \brief See `k_flag_held_forward_mm`.
inline constexpr MilliMeterF64 k_flag_held_up_mm = 1400.0 * mm;

/// \brief One `FlagState` at home per `ObjectiveKind::k_flag_stand` objective of `map`, in the
///   objectives' own order, `team_id` and `stand` copied from the objective (x/y/z rounded to mm).
/// \detail Every other objective kind is skipped. A map with no objectives yields an empty vector.
///   Pure.
[[nodiscard]] inline std::vector<FlagState> initialFlags(GameMap const& map) {
    std::vector<FlagState> flags;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind != ObjectiveKind::k_flag_stand) continue;
        FlagState flag;
        flag.team_id = objective.team_id;
        Vec3Point<ExactLength> const point{
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.x_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.y_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.z_mm)))};
        flag.stand = point;
        flag.position = point;
        flags.push_back(flag);
    }
    return flags;
}

/// \brief Whether an arm holding `item` may grab, return or capture a flag: true for `k_grenade`
///   and `k_protector_turret` (the normal arm, CSV "flag grabbing/retrieval is done with arm"),
///   false for `k_weapon`, `k_grapple` and `k_flag` itself.
[[nodiscard]] constexpr bool armCanHandleFlag(ArmItem item) {
    return item == ArmItem::k_grenade || item == ArmItem::k_protector_turret;
}

/// \brief Whether an agent whose capsule centre is at `agent_position` touches `flag`: the
///   horizontal distance from `flag.position` is `<= k_flag_grab_radius_mm` AND the vertical
///   distance is `<= k_flag_grab_half_height_mm`. Both bounds inclusive. Pure; ignores phase.
[[nodiscard]] inline bool flagTouches(FlagState const& flag,
                                      Vec3Point<ExactLength> const& agent_position) {
    Vec3<Length> const flag_pos{flag.position.x, flag.position.y, flag.position.z};
    Vec3<Length> const agent_pos{agent_position.x, agent_position.y, agent_position.z};
    Length const dx = agent_pos.x - flag_pos.x;
    Length const dy = agent_pos.y - flag_pos.y;
    Length const dz = agent_pos.z - flag_pos.z;
    Length const horizontal = magnitude(Vec3<Length>{dx, dy, 0.0 * mm});
    return horizontal <= k_flag_grab_radius_mm && mp_units::abs(dz) <= k_flag_grab_half_height_mm;
}

/// \brief Index into `flags` of the flag with `phase == k_carried && holder == agent_id`, or
///   `std::nullopt` when `agent_id` carries none.
[[nodiscard]] inline std::optional<std::size_t> flagIndexHeldBy(std::vector<FlagState> const& flags,
                                                                std::uint64_t agent_id) {
    for (std::size_t i = 0; i < flags.size(); ++i) {
        if (flags[i].phase == FlagPhase::k_carried && flags[i].holder == agent_id) return i;
    }
    return std::nullopt;
}

}  // namespace unbound
