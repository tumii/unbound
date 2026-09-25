#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/world/map_data.hpp"

// The flag: the map-side ObjectiveKind::k_flag_stand's runtime state -- data plus the pure
// predicates every consumer (the sim, the server, both renderers) shares. Depends only on core +
// world (GameMap/MapObjective), so it sits beside deployable.hpp on :types; the algorithm that
// steps a flag through a tick lives in flag_step.hpp/.cpp (:sim) instead.

namespace unbound {

/// \brief Where a flag is: `k_home` (at its own stand), `k_carried` (an agent holds it),
///   `k_flying` (thrown, dropped, or unearthed and still falling), `k_dropped` (planted on the
///   ground where it landed, not yet returned or unearthed).
enum class FlagPhase : std::uint8_t { k_home, k_carried, k_flying, k_dropped };

/// \brief Number of `FlagPhase` values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_flag_phase_count = 4;

/// \brief One flag: the element type of `WorldState::flags`, one per `ObjectiveKind::k_flag_stand`
///   objective of the map, in objective order (`initialFlags`).
/// \detail Fixed-point like `PlayerState`. `position` is the pole base: equals `stand` while
///   `k_home`, the holder's capsule centre while `k_carried`, a ballistic point while `k_flying`,
///   the ground point it landed on while `k_dropped` -- PLAN-flag-physics-2: landing sticks, so a
///   `k_dropped` flag's `position` never changes on its own (`physics/flag_step.hpp`'s
///   `advanceFlags`); only an unearthing `ExplosionEvent` (`applyFlagHits`) moves it again, first
///   by making it `k_flying`.
///   `holder` is meaningful only while `k_carried` (0 is a valid id: the host's own ego);
///   `velocity` while `k_flying` (ballistic); a `k_dropped` flag's `velocity` is always zero (set
///   by the landing that planted it) until an unearthing blast makes it `k_flying` again;
///   `return_remaining_ns` only while `k_flying`/`k_dropped`.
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

/// \brief The default unheld-return timer, 60 seconds -- draft ctf-stuff "flag respawn time shall
///   be raised to 60s".
inline constexpr NanosecondI64 k_flag_return_default_ns = 60'000'000'000 * ns;

/// \brief The flag's mass -- draft ctf-stuff "weight (e.g. 10kg)"; replaces the grapple's own
///   20 kg placeholder (PLAN-grapple-physics, developer decision 2026-09-13). Read by the grapple
///   tether (`grapple_step.cpp`) and by `applyFlagHits`' momentum exchange -- the one source.
inline constexpr KilogramF64 k_flag_mass_kg = 10.0 * kg;

/// \brief Height of the flag's centre of mass above the pole base -- draft ctf-stuff "center of
///   mass top heavy": explosions push along blast-centre -> this point, so a blast on the ground
///   under the flag lifts it. Engineering value (the patch and T-bar sit in the top metre of the
///   3 m pole).
inline constexpr MilliMeterF64 k_flag_com_height_mm = 2000.0 * mm;
/// \brief Quadratic air-drag coefficient of a flying flag (`a = -c * |v| * v`) -- draft ctf-stuff
///   "drag (has a 'large' surface)", raised for "work high wind resistance (should not fly as far
///   as a grenade)" (PLAN-flag-physics-2, developer decision 2026-09-19): 10x the grenade's own
///   (`projectile_properties.hpp`), terminal speed ~31 m/s (was ~57 m/s at the old 3x value).
///   Engineering value.
inline constexpr PerMilliMeterF64 k_flag_air_drag_coeff = 1e-5 / mm;
/// \brief Cap on the velocity change a single hit or blast may add to a flag -- engineering value,
///   so a mortar shell cannot launch the flag across the map.
inline constexpr Speed k_flag_hit_max_delta_mm_s = 20000.0 * mm / s;
/// \brief Fraction of a projectile's own `explosion_peak_impulse` a flag receives at the blast
///   centre (falloff-scaled to 0 at the radius) -- see `applyFlagHits`. Engineering value: a disc
///   gives ~40 m/s, a grenade ~8 m/s.
inline constexpr double k_flag_explosion_impulse_scale = 0.1;
/// \brief Fraction of a direct hit's own inelastic-collision share a `k_flying` flag actually
///   receives -- PLAN-flag-physics-2, developer decision 2026-09-19 ("flag should not have any
///   bounce... easy to shoot it very far away with chain gun even"): same factor as
///   `k_flag_explosion_impulse_scale`, so a chaingun round on a flying flag nets roughly 1.2 m/s
///   instead of the un-scaled ~12.3 m/s (PLAN-chaingun-mass-mortar-unique: k_bullet_light is now
///   0.15 kg, was 0.25 kg / roughly 2 m/s scaled, ~20.3 m/s un-scaled). A `k_dropped` (planted)
///   flag ignores direct hits entirely -- see `applyFlagHits`.
inline constexpr double k_flag_direct_hit_scale = 0.1;
/// \brief Minimum magnitude an `ExplosionEvent`'s own contribution (see `applyFlagHits`) must
///   reach to unearth a planted (`k_dropped`) flag -- PLAN-flag-physics-2, developer decision
///   2026-09-19: a disc (~40 m/s at the blast centre) unearths within ~93% of its own explosion
///   radius, a grenade (~8 m/s) within ~60%. Engineering value. Sub-threshold blasts never
///   accumulate across the same tick (each is evaluated alone).
inline constexpr Speed k_flag_unearth_min_delta_mm_s = 3000.0 * mm / s;
/// \brief The minimum upward speed an unearthing blast gives a planted flag (see
///   `applyFlagHits`), so a blast level with the flag's own centre of mass still lifts it clear of
///   the ground instead of `advanceFlags` re-planting it the very next tick. Engineering value,
///   PLAN-flag-physics-2 developer decision 2026-09-19.
inline constexpr Speed k_flag_unearth_min_lift_mm_s = 2000.0 * mm / s;
/// \brief How far straight back (horizontal, against the holder's own yaw) the held pole's foot
///   is pulled at full windup -- draft ctf-stuff "while charging the throw, flag should move
///   back".
inline constexpr MilliMeterF64 k_flag_charge_pullback_mm = 600.0 * mm;

/// \brief Launch speed of a thrown flag: the throwing arm does the same WORK on the flag it always
///   does on a grenade (PLAN-flag-physics-2, developer decision 2026-09-19, "same arm energy" --
///   holding kinetic energy `1/2 m v^2` constant across the two masses), so the flag's own launch
///   speed is `launchSpeedMmPerSecond(an arm throwable) * sqrt(grenade mass / flag
///   mass)` -- roughly 14.4 m/s (well below the grenade's own ~41.7 m/s), a standing 45-degree
///   throw landing ~16 m out. Computed from the weapon table and the projectile-physics table,
///   never a literal, so it tracks either table if either is retuned.
/// \detail Pure.
[[nodiscard]] inline Speed flagThrowSpeed() {
    double const grenade_mass_kg =
        weapon::describe(weapon::ProjectileType::k_grenade).mass.numerical_value_in(kg);
    double const flag_mass_kg = k_flag_mass_kg.numerical_value_in(kg);
    double const arm_launch_speed_mm_per_s = launchSpeedMmPerSecond(weapon::k_default_arm_throw);
    return arm_launch_speed_mm_per_s * std::sqrt(grenade_mass_kg / flag_mass_kg) * mm / s;
}

/// \brief The velocity correction a carried flag adds to its carrier over one tick: the pair
///   moves as one body of `suit_mass + k_flag_mass_kg`, the flag contributing inertia against the
///   suit's own non-gravity velocity change and its own quadratic air drag:
///   `-(k_flag_mass_kg / (suit_mass + k_flag_mass_kg)) * (dv_non_gravity + k_flag_air_drag_coeff *
///   |velocity| * velocity * dt)` (PLAN-flag-carrier-load).
/// \pre `suit_mass > 0`; `dt > 0`.
/// \detail `velocity` is the carrier's velocity at the start of the tick; `dv_non_gravity` is the
///   suit's own velocity change this tick with gravity's own `g * dt` removed whenever the
///   caller's `accel` actually carried gravity at full, uncancelled strength that tick -- the
///   caller passes the full change, unmodified, whenever gravity was instead already cancelled or
///   partly cancelled by a ground/attach reaction or an outright jetting cancel (physics_world.hpp
///   step()'s own doc names exactly which states those are). Zero `velocity` and zero
///   `dv_non_gravity` give zero. The result always opposes `dv_non_gravity` and `velocity`; its
///   magnitude never exceeds `|dv_non_gravity| + c |v|^2 dt`. Pure.
[[nodiscard]] inline Vec3<Speed> flagCarryVelocityCorrection(KilogramF64 suit_mass,
                                                             Vec3<Speed> const& velocity,
                                                             Vec3<Speed> const& dv_non_gravity,
                                                             NanosecondI64 dt) {
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const drag_accel = velocity * (k_flag_air_drag_coeff * speed);
    Vec3<Speed> const drag_dv = drag_accel * dt;
    double const share =
        (k_flag_mass_kg / (suit_mass + k_flag_mass_kg)).numerical_value_in(mp_units::one);
    return (dv_non_gravity + drag_dv) * (-share);
}

/// \brief Speed a kinetic ("conc") direct hit gives a carried flag along the hit direction (plus
///   the carrier's own velocity) -- PLAN-shock-payload-flag-drop, engineering value: 8 m/s, under
///   `k_flag_hit_max_delta_mm_s` (20 m/s), so a conced flag lands a few metres away, "flies away"
///   without being launched across the map. See `physics/flag_step.hpp`'s `applyForcedFlagDrops`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 8000;

/// \brief How far above the pole base the ground probe starts -- engineering choice, sees 1.5 m
///   below the pole base per tick, safe up to 150 m/s of fall.
inline constexpr MilliMeterF64 k_flag_ground_probe_up_mm = 500.0 * mm;
/// \brief How far below the probe's start the ground probe searches -- see
///   `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_range_mm = 2000.0 * mm;
/// \brief The ground probe's march step -- see `k_flag_ground_probe_up_mm`.
inline constexpr MilliMeterF64 k_flag_ground_probe_step_mm = 250.0 * mm;

/// \brief The held pole's own lean direction from `pole_bottom` (unnormalized weights along the
///   YAW-ONLY frame's `forward`/`right`/`up` -- `physics/flag_pose.hpp`'s `heldFlagPose`,
///   independent of the holder's view pitch -- normalized then scaled by `k_flag_pole_height_mm`
///   to place `pole_top`) -- engineering choice (developer finding 2026-09-13: "leaning up and
///   forward"; unchanged by PLAN-flag-physics' re-anchor to the throwing arm's hand, draft
///   ctf-stuff "attach pole and decouple from view port"). PLAN-weapon-presentation retuned all
///   three (measured with a throwaway driver against `flag_pose.hpp`'s `projectedPatchFraction`,
///   the same "no closed form" situation `arm_pose.hpp`'s own pacing constants document) so the
///   patch covers ~5% of a level, 90-degree, 16:9 frame on the medium suit -- more looking up,
///   less looking down.
/// \detail Measured (and only valid) against `heldFlagPose`'s foot at the flag's own dedicated
///   carry hand, i.e. a holder with `arm_item == ArmItem::k_flag`
///   (`arm_pose.hpp`'s `armKeyframes(ArmItem::k_flag)`, "above and behind the right shoulder") --
///   `heldFlagPose`'s own `\pre`. Fed the pole foot of a DIFFERENT `arm_item`'s own hand instead
///   (e.g. the default-constructed `ArmItem::k_grenade` idle fold, well below and behind the
///   root rather than above it), these same weights place the patch two to three times closer to
///   the eye than the Numbers-table figure, since the two hands sit at very different distances
///   from the eye and no single lean direction reconciles both -- there is no shared retuning of
///   these three weights that keeps both bands (verified: a grid search over the weights' own
///   ratios found none). A caller after the plan's own pinned percentage must use the flag's own
///   carry hand, not any other item's.
inline constexpr double k_flag_held_lean_forward_weight = 0.8;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_right_weight = 0.2;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_up_weight = 0.5;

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
