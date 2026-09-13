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

/// \brief The flag's mass as a free body a grapple can pull (PLAN-grapple-physics, developer
///   decision 2026-09-13; engineering value) -- nothing else reads it yet.
inline constexpr KilogramF64 k_flag_mass_kg = 20.0 * kg;

/// \brief How much of a direct hit's own impact velocity a `k_dropped`/`k_flying` flag inherits
///   when `physics/flag_step.hpp`'s `applyFlagHits` moves it -- engineering choice (developer
///   finding 2026-09-13, "it can be shot and thus moved"): a fraction, not the full velocity,
///   since the flag (a light prop) should visibly scoot rather than match a chaingun round's own
///   muzzle speed exactly.
inline constexpr double k_flag_hit_velocity_scale = 0.5;
/// \brief The upward kick an explosion whose own `yieldPropertiesForProjectile(kind)
///   .explosion_radius_mm` reaches the flag's pole base adds, falloff-scaled by `distance /
///   explosion_radius_mm` (1 at the blast centre, 0 at the radius) -- see `applyFlagHits`. This
///   reach is the SAME one an agent's own splash damage/impulse uses (`applyExplosionForce`), and
///   deliberately wider than `flagTouches` (a grenade 4 m from a dropped flag still moves it).
///   Direct (non-exploding) hits do not receive this: only their own
///   `k_flag_hit_velocity_scale`-scaled velocity, gated by `flagTouches` (a direct hit must
///   actually land on the flag).
inline constexpr Speed k_flag_hit_up_mm_s = 2000.0 * mm / s;

/// \brief How far above the pole base the ground probe starts -- engineering choice, sees 1.5 m
///   below the pole base per tick, safe up to 150 m/s of fall.
inline constexpr MilliMeterF64 k_flag_ground_probe_up_mm = 500.0 * mm;
/// \brief How far below the probe's start the ground probe searches -- see
///   `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_range_mm = 2000.0 * mm;
/// \brief The ground probe's march step -- see `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_step_mm = 250.0 * mm;

/// \brief The held pole's LOWER end (`pole_bottom`), in the aim frame relative to the holder's
///   own eye point (`eyePoint`): `eye - forward * k_flag_held_anchor_behind_mm + right *
///   k_flag_held_anchor_right_mm - up * k_flag_held_anchor_down_mm`, scaled by `suitOffsetScale`
///   -- developer finding 2026-09-13 ("held in front of ego... it should be held there by the arm
///   and held from the back over the right shoulder"). Suit-scaled (unlike the old absolute
///   `k_flag_held_forward_mm` this replaces): the anchor is attached to the carrier's own body
///   (a shoulder strap), so a bigger suit's wider frame pushes it further out, same as
///   `throwOrigin`'s own offsets.
inline constexpr MilliMeterF64 k_flag_held_anchor_behind_mm = 300.0 * mm;
/// \brief See `k_flag_held_anchor_behind_mm`.
inline constexpr MilliMeterF64 k_flag_held_anchor_right_mm = 350.0 * mm;
/// \brief See `k_flag_held_anchor_behind_mm`.
inline constexpr MilliMeterF64 k_flag_held_anchor_down_mm = 100.0 * mm;

/// \brief The held pole's own lean direction from `pole_bottom` (unnormalized weights along the
///   aim frame's `forward`/`right`/`up`, normalized then scaled by `k_flag_pole_height_mm` to
///   place `pole_top`) -- engineering choice (developer finding 2026-09-13: "leaning up and
///   forward so its top and the patch's near edge sit in the first-person frame's top-right
///   corner"). The projection argument that fixed these three numbers together with the anchor
///   offsets above: at a 90 degree horizontal FOV (`fov_deg`'s default) and the aim frame's own
///   basis, the patch's near (lower-left) corner -- `pole_top - up * (k_flag_patch_mm / 2) - right
///   * (k_flag_patch_mm / 2) - up * (k_flag_patch_mm / 2)` -- must land at a horizontal/vertical
///   tangent ratio strictly between 0 and `tan(45 deg) = 1`/`tan(vfov / 2)` respectively (inside
///   the frustum, clear of the crosshair at the frame's center) for EVERY suit (the anchor scales
///   by `suitOffsetScale`, 1/(5/3)/(7/3) for light/medium/heavy, while the lean and the pole's own
///   length do not) -- verified numerically for all three suits: the near corner's horizontal
///   ratio runs light 0.36, medium 0.53, heavy 0.74 (all `< 1`), its vertical ratio a near-suit-
///   invariant ~0.29-0.30 (`< tan(29.36 deg) = 0.5625`, half the vertical FOV `verticalFovRad`
///   derives from 90 degrees at a 16:9 aspect). The small rightward component (`0.29` of the
///   lean, alongside the plan's own "up and forward") is what keeps the corner inside the frame
///   for the medium/heavy suits' own larger anchor offset -- without it only the light suit's
///   near corner clears the crosshair.
inline constexpr double k_flag_held_lean_forward_weight = 0.77;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_right_weight = 0.29;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_up_weight = 0.568;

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
