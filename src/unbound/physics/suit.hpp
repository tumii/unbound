#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/slot.hpp"
#include "src/unbound/physics/volume.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {

/// \brief Light/medium/heavy armor classes.
/// \detail Numbers sourced from "csvs/unbound - numbers - armors.csv" where the design doc gives
///   one (mass, height, energy pool/regen, dash energy cost, #thrusters, relative air drag), and
///   otherwise noted per-constant below.
enum class SuitType {
    k_light,
    k_medium,
    k_heavy,
};

/// \brief Number of SuitType values -- the wire-decode range check (sync/serialization) rejects any
///   raw byte at/past this.
inline constexpr std::size_t k_suit_type_count = 3;

/// \brief Per-thruster force: 2 thrusters produce a combined 1950N (1500N * 1.3 thrust bonus).
/// \detail Applied uniformly below since the CSV gives thruster *count*, not force.
inline constexpr double k_thruster_force_newtons_per_unit = 1950.0 / 2.0;

// Movement-feel constants the armors CSV doesn't (yet) differentiate by
// suit -- defined once and shared by every suit via SuitEntity below,
// rather than tripled with the same literal value, so there's exactly one
// place to start differentiating them later instead of three to keep in
// sync. (Stiction is the analogous case one level further out: it isn't a
// suit property at all, so it lives as a true global in constants.hpp
// instead of here -- see k_stiction_speed.)

/// \brief Shared top running speed, every suit.
inline constexpr double k_shared_run_top_speed_mm_per_second = 10000.0;  // 10 m/s
/// \brief Shared running acceleration, every suit.
inline constexpr double k_shared_run_accel_mm_per_second2 = 64000.0;
/// \brief Shared ski friction coefficient, every suit.
inline constexpr double k_shared_ski_friction_coeff = 0.01;
/// \brief Shared minimum speed at which skiing engages, every suit.
inline constexpr Speed k_shared_ski_min_speed = 8000.0 * mm / s;  // 8 m/s
/// \brief Shared ski-steer carve strength while skiing with a movement key held: a lateral accel
///   that turns the ski line toward the held axis without adding speed (see skiSteerAccel).
/// \detail ~Tenth of run accel -- a noticeable but unsnappy carve; hand-tune here.
inline constexpr double k_shared_ski_steer_accel_mm_per_second2 = 6400.0;
/// \brief Shared jump impulse (vertical), every suit.
inline constexpr double k_shared_jump_impulse_mm_per_second = 4500.0;
/// \brief Shared jump directional boost added along the held movement axis, every suit.
inline constexpr double k_shared_jump_directional_boost_mm_per_second = 3000.0;
/// \brief Shared minimum time between two jump triggers, every suit (PLAN-night10-ski-jump-exploit
///   fix round 2, developer decision 2026-09-21: "a rate limit such that speed may be gained, but
///   only gradually").
/// \detail A tick multiple (`k_physics_tick_ns`); one shared value because a jump's ballistic hang
///   time is itself suit-independent (`jumpImpulse()`'s vertical component and gravity are both
///   shared, and the measured hang time is ~940 ms -- 94 ticks -- for all three suits alike).
///   Chosen by measuring the smallest tick multiple at which the UNMODIFIED
///   `StepTest.JumpSpamWhileSkiingNeverOutrunsPlainSkiingByMoreThanOneBoost` passes with a clear
///   margin for every suit: at or below the ~940 ms hang time the cooldown from one jump has
///   always already expired by the time that SAME jump naturally lands, so it never delays a
///   same-cadence re-trigger at all (measured up to 900 ms: still ~14.6 m/s for Light, no closer to
///   the bound than with no cooldown); 1300 ms barely passes (Light 12988 mm/s against a
///   12990 mm/s bound); 1400 ms clears it with room (Light 12300-12310 mm/s across
///   1390/1400/1410 ms, Medium/Heavy well under their own bounds). Because 1400 ms > the ~940 ms
///   hang time, it DOES withhold a normal player's immediate next jump for up to ~460 ms after a
///   normal, isolated hop lands, and can block the second hop of a wall-to-wall corridor chain
///   (csvs/unbound - movement.csv's jump remark) if the crossing is faster than that -- see
///   PLAN-night10-ski-jump-exploit fix round 2's report for the full measurement table; no smaller
///   value closes the exploit given today's uncharged, fixed-height "simple jump". Read only by
///   `PlayerState::jump_cooldown_remaining`'s decay in `physics_world.cpp`'s `step()`.
inline constexpr std::int64_t k_shared_jump_min_interval_ns = 800'000'000;  // 800 ms, 80 ticks
/// \brief Shared energy drain rate while jetting, every suit.
inline constexpr std::int32_t k_shared_energy_drain_per_second = 1000;
/// \brief Fraction of the velocity change jetting the same energy would add that a dash adds
///   (developer decision 2026-09-22, the single tuning knob of the dash balance). Below 1, so a
///   dash is never more energy-efficient than jetting (csvs/unbound - movement.csv: "less
///   energy-efficient but more punch").
inline constexpr double k_dash_jet_efficiency = 0.9;

/// \brief CRTP base for LightSuit/MediumSuit/HeavySuit, on top of PhysicsEntity's generic
///   (mass/airDragCoeff/collisionVolume) contract.
/// \detail Centralizes everything that today would otherwise be hand-copied identically across all
///   three concrete suits: the k_shared_* constants above are genuinely suit-independent today, so
///   they're returned directly here instead of an identical one-line accessor on each suit;
///   collisionVolume(), thrustAccel(), and groundFrictionCoeff() are *formulas* whose inputs vary
///   per suit (radiusMm()/heightMm()/thrusterCount()/mass()/airDragCoeff()) but whose shape
///   doesn't, so they're computed once here from Derived's raw data rather than re-derived
///   identically in every suit.
/// \pre `Derived` supplies the genuinely suit-specific raw values: suitType(), name(), mass(),
///   airDragCoeff(), heightMm(), radiusMm(), thrusterCount(), dashEnergyCost(), energyMax(),
///   energyRegenPerSecond(), armorMax().
template <typename Derived>
class SuitEntity : public PhysicsEntity<Derived> {
   public:
    static constexpr Capsule collisionVolume() {
        return Capsule{Derived::radiusMm(), Derived::heightMm() - 2.0 * Derived::radiusMm()};
    }
    static constexpr Acceleration thrustAccel() {
        // N/kg is exactly m/s^2, so the thruster force over mass gives the
        // acceleration directly -- no unit fudge factor, the quantity type
        // carries it.
        double const mass_value = Derived::mass().numerical_value_in(kg);
        return (Derived::thrusterCount() * k_thruster_force_newtons_per_unit / mass_value) *
               (m / (s * s));
    }
    static constexpr Speed runTopSpeed() { return k_shared_run_top_speed_mm_per_second * mm / s; }
    static constexpr Acceleration runAccel() {
        return k_shared_run_accel_mm_per_second2 * mm / (s * s);
    }
    static constexpr PerSecondF64 groundFrictionCoeff() {
        // Dimensionally honest: accel minus (per-mm drag * speed^2) is
        // an accel; divided by a speed it's a rate (1/s) -- exactly what a
        // friction coefficient that multiplies a speed to give a decel is.
        return (runAccel() - Derived::airDragCoeff() * runTopSpeed() * runTopSpeed()) /
               runTopSpeed();
    }
    static constexpr PerSecondF64 skiFrictionCoeff() { return k_shared_ski_friction_coeff / s; }
    static constexpr Speed skiMinSpeed() { return k_shared_ski_min_speed; }
    static constexpr Acceleration skiSteerAccel() {
        return k_shared_ski_steer_accel_mm_per_second2 * mm / (s * s);
    }
    static constexpr Speed jumpImpulse() { return k_shared_jump_impulse_mm_per_second * mm / s; }
    static constexpr Speed jumpDirectionalBoost() {
        return k_shared_jump_directional_boost_mm_per_second * mm / s;
    }
    /// \brief The minimum time between two jump triggers -- see `k_shared_jump_min_interval_ns`.
    static constexpr NanosecondI64 jumpMinIntervalNs() {
        return k_shared_jump_min_interval_ns * ns;
    }
    /// \brief The dash's instant velocity change: `k_dash_jet_efficiency` times what jetting for
    ///   `dashEnergyCost()` energy would add, i.e. `thrustAccel() * (k_dash_jet_efficiency *
    ///   dashEnergyCost() / energyDrainPerSecond()) s`.
    /// \detail Jetting drains `energyDrainPerSecond()` per second at `thrustAccel()`, so
    ///   `dashEnergyCost() / energyDrainPerSecond()` seconds of jetting cost exactly one dash's
    ///   energy; the dash delivers that velocity change instantly, scaled down by the efficiency.
    ///   Strictly increasing in `dashEnergyCost()` and in `thrustAccel()`.
    static constexpr Speed dashImpulse() {
        return thrustAccel() * (k_dash_jet_efficiency * Derived::dashEnergyCost() /
                                static_cast<double>(energyDrainPerSecond()) * s);
    }
    /// \brief How long a dash overcharges its own agent: the time `energyRegenPerSecond()` needs
    ///   to regenerate `dashEnergyCost()`, `dashEnergyCost() * 1e9 / energyRegenPerSecond()` ns,
    ///   floored to the nanosecond.
    /// \pre `Derived::energyRegenPerSecond() > 0` (static_assert).
    /// \detail Overcharge suspends regen (see `PlayerState::overcharge_remaining_ns`), so a dash's
    ///   full price is its cost plus the regen it forgoes for this long.
    static constexpr NanosecondI64 dashOverchargeNs() {
        static_assert(Derived::energyRegenPerSecond() > 0,
                      "dashOverchargeNs divides by energyRegenPerSecond()");
        return (static_cast<std::int64_t>(Derived::dashEnergyCost()) * 1'000'000'000LL /
                static_cast<std::int64_t>(Derived::energyRegenPerSecond())) *
               ns;
    }
    static constexpr std::int32_t energyDrainPerSecond() {
        return k_shared_energy_drain_per_second;
    }
};

/// \brief Standard CRTP+concept pairing (entity.hpp's PhysicsEntityType): anything that publicly
///   derives from SuitEntity<T> -- as every concrete suit does -- satisfies this automatically.
/// \detail Lets movement.hpp/physics_world.hpp require "a real suit" via
///   `template <SuitEntityType Suit>` instead of an unconstrained `typename Suit`.
template <typename T>
concept SuitEntityType = PhysicsEntityType<T> && std::derived_from<T, SuitEntity<T>>;

/// \brief The Light armor class -- numbers from "csvs/unbound - numbers - armors.csv" (see
///   SuitType); see the per-constant comments below for anything not sourced directly from it.
class LightSuit : public SuitEntity<LightSuit> {
   public:
    static constexpr SuitType suitType() { return SuitType::k_light; }
    static constexpr std::string_view name() { return "Light"; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr MilliMeterF64 heightMm() { return k_height_mm; }
    static constexpr MilliMeterF64 radiusMm() { return k_radius_mm; }
    static constexpr int thrusterCount() { return k_thruster_count; }
    static constexpr std::int32_t dashEnergyCost() { return k_dash_energy_cost; }
    static constexpr std::int32_t energyMax() { return k_energy_max; }
    static constexpr std::int32_t energyRegenPerSecond() { return k_energy_regen_per_second; }
    static constexpr std::int32_t armorMax() { return k_armor_max; }
    // Per "csvs/unbound - loadout.csv": Light carries no additional slot
    // beyond the 3 every armor has.
    static constexpr std::array<weapon::WeaponCategoryType, 3> slots() {
        return {weapon::WeaponCategoryType::k_melee, weapon::WeaponCategoryType::k_side_arm,
                weapon::WeaponCategoryType::k_small};
    }
    // CSV "#grenades": Light carries 3.
    static constexpr std::uint8_t grenadeCount() { return k_grenade_count; }

   private:
    static constexpr KilogramF64 k_mass = 100.0 * kg;
    static constexpr MilliMeterF64 k_height_mm = 1800.0 * mm;
    static constexpr MilliMeterF64 k_radius_mm = 300.0 * mm;
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 2e-6 / mm;  // CSV relative air drag: 1x
    static constexpr int k_thruster_count = 2;
    static constexpr std::int32_t k_dash_energy_cost = 300;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 1000;              // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 500;  // CSV energy-regen
    static constexpr std::int32_t k_armor_max = 500;                // CSV armor [hitpoints]
    static constexpr std::uint8_t k_grenade_count = 3;              // CSV #grenades
};

/// \brief The Medium armor class -- see LightSuit's class comment.
class MediumSuit : public SuitEntity<MediumSuit> {
   public:
    static constexpr SuitType suitType() { return SuitType::k_medium; }
    static constexpr std::string_view name() { return "Medium"; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr MilliMeterF64 heightMm() { return k_height_mm; }
    static constexpr MilliMeterF64 radiusMm() { return k_radius_mm; }
    static constexpr int thrusterCount() { return k_thruster_count; }
    static constexpr std::int32_t dashEnergyCost() { return k_dash_energy_cost; }
    static constexpr std::int32_t energyMax() { return k_energy_max; }
    static constexpr std::int32_t energyRegenPerSecond() { return k_energy_regen_per_second; }
    static constexpr std::int32_t armorMax() { return k_armor_max; }
    // Medium adds the medium slot on top of Light's 3.
    static constexpr std::array<weapon::WeaponCategoryType, 4> slots() {
        return {weapon::WeaponCategoryType::k_melee, weapon::WeaponCategoryType::k_side_arm,
                weapon::WeaponCategoryType::k_small, weapon::WeaponCategoryType::k_medium};
    }
    // CSV "#grenades": Medium carries 4.
    static constexpr std::uint8_t grenadeCount() { return k_grenade_count; }

   private:
    static constexpr KilogramF64 k_mass = 300.0 * kg;
    static constexpr MilliMeterF64 k_height_mm = 2000.0 * mm;
    // Radius isn't in the CSV -- assumed proportional to height at
    // Light's ratio (300/1800), rounded to a clean 10mm.
    static constexpr MilliMeterF64 k_radius_mm = 500.0 * mm;
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 4e-6 / mm;  // CSV relative air drag: 2x
    static constexpr int k_thruster_count = 4;
    static constexpr std::int32_t k_dash_energy_cost = 800;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 2000;              // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 750;  // CSV energy-regen
    static constexpr std::int32_t k_armor_max = 1500;               // CSV armor [hitpoints]
    static constexpr std::uint8_t k_grenade_count = 4;              // CSV #grenades
};

/// \brief The Heavy armor class -- see LightSuit's class comment.
class HeavySuit : public SuitEntity<HeavySuit> {
   public:
    static constexpr SuitType suitType() { return SuitType::k_heavy; }
    static constexpr std::string_view name() { return "Heavy"; }
    static constexpr KilogramF64 mass() { return k_mass; }
    static constexpr PerMilliMeterF64 airDragCoeff() { return k_air_drag_coeff; }
    static constexpr MilliMeterF64 heightMm() { return k_height_mm; }
    static constexpr MilliMeterF64 radiusMm() { return k_radius_mm; }
    static constexpr int thrusterCount() { return k_thruster_count; }
    static constexpr std::int32_t dashEnergyCost() { return k_dash_energy_cost; }
    static constexpr std::int32_t energyMax() { return k_energy_max; }
    static constexpr std::int32_t energyRegenPerSecond() { return k_energy_regen_per_second; }
    static constexpr std::int32_t armorMax() { return k_armor_max; }
    // Heavy adds the large slot on top of Medium's 4.
    static constexpr std::array<weapon::WeaponCategoryType, 5> slots() {
        return {weapon::WeaponCategoryType::k_melee, weapon::WeaponCategoryType::k_side_arm,
                weapon::WeaponCategoryType::k_small, weapon::WeaponCategoryType::k_medium,
                weapon::WeaponCategoryType::k_large};
    }
    // CSV "#grenades": Heavy carries 5.
    static constexpr std::uint8_t grenadeCount() { return k_grenade_count; }

   private:
    static constexpr KilogramF64 k_mass = 700.0 * kg;
    static constexpr MilliMeterF64 k_height_mm = 2200.0 * mm;
    static constexpr MilliMeterF64 k_radius_mm = 700.0 * mm;         // see MediumSuit's comment
    static constexpr PerMilliMeterF64 k_air_drag_coeff = 8e-6 / mm;  // CSV relative air drag: 4x
    static constexpr int k_thruster_count = 8;
    static constexpr std::int32_t k_dash_energy_cost = 3200;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 4000;               // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 1000;  // CSV energy-regen
    static constexpr std::int32_t k_armor_max = 3500;                // CSV armor [hitpoints]
    static constexpr std::uint8_t k_grenade_count = 5;               // CSV #grenades
};

/// \brief The display name of `suit`, read from the concrete suit class's own `name()` -- the one
///   source of truth for suit text (the loadout screen, the map-screen loadout panel and any other
///   runtime `SuitType` dispatch read this rather than duplicating the string).
[[nodiscard]] constexpr std::string_view suitDisplayName(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::name();
        case SuitType::k_medium:
            return MediumSuit::name();
        case SuitType::k_heavy:
            return HeavySuit::name();
    }
    return LightSuit::name();
}

/// \brief `suit`'s own `radiusMm()` -- the one source of truth for a runtime `SuitType`'s capsule
///   radius (physics/weapon_pose.hpp's holstered back offset and the render layer's
///   `capsuleDimsForSuit` both dispatch a runtime suit through here rather than re-switching over
///   the concrete classes themselves).
[[nodiscard]] constexpr MilliMeterF64 suitRadiusMm(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::radiusMm();
        case SuitType::k_medium:
            return MediumSuit::radiusMm();
        case SuitType::k_heavy:
            return HeavySuit::radiusMm();
    }
    return LightSuit::radiusMm();
}

/// \brief `suit`'s own `armorMax()` -- the runtime-SuitType twin of `suitRadiusMm`.
[[nodiscard]] constexpr std::int32_t suitArmorMax(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::armorMax();
        case SuitType::k_medium:
            return MediumSuit::armorMax();
        case SuitType::k_heavy:
            return HeavySuit::armorMax();
    }
    return LightSuit::armorMax();
}

/// \brief `suit`'s own `heightMm()` -- the capsule's total height (cylinder + both caps), the one
///   source of truth `eyeHeightMm` and physics/weapon_pose.hpp's holstered mount height read
///   instead of re-deriving it from `collisionVolume()`.
[[nodiscard]] constexpr MilliMeterF64 suitHeightMm(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::heightMm();
        case SuitType::k_medium:
            return MediumSuit::heightMm();
        case SuitType::k_heavy:
            return HeavySuit::heightMm();
    }
    return LightSuit::heightMm();
}

/// \brief `suit`'s own `grenadeCount()` -- the one source of truth for a runtime `SuitType`'s
///   grenade pouch size (`PlayerState::grenades_ready` spawns at this, and the HUD's grenade row
///   draws this many pips).
[[nodiscard]] constexpr std::uint8_t grenadeCountForSuit(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return LightSuit::grenadeCount();
        case SuitType::k_medium:
            return MediumSuit::grenadeCount();
        case SuitType::k_heavy:
            return HeavySuit::grenadeCount();
    }
    return LightSuit::grenadeCount();
}

/// \brief Eye inset below a suit capsule's own top ("head top"), shared by the first-person
///   camera (`render/view_cameras.hpp`'s `firstPersonEyeHeightMm`) and `eyeHeightMm` below --
///   moved here from `render/view_tuning.hpp` (2026-09 weapon-models plan) so both read the same
///   number instead of two copies.
inline constexpr MilliMeterF64 k_first_eye_offset_mm = 150.0 * mm;

/// \brief First-person eye height above a suit's own feet: `suitHeightMm(suit) -
///   k_first_eye_offset_mm`, so the eye rides just below the head top. The one source both the
///   first-person camera (`render/view_cameras.hpp`) and the held weapon-box pose
///   (`physics/weapon_pose.hpp`) read.
[[nodiscard]] constexpr MilliMeterF64 eyeHeightMm(SuitType suit) {
    return suitHeightMm(suit) - k_first_eye_offset_mm;
}

template <typename Old>
constexpr bool matchesSuitTableRow(suit::SuitType t) {
    suit::SuitDescription const& d = suit::describe(t);
    return Old::mass() == d.mass && Old::heightMm() == d.height && Old::radiusMm() == d.radius &&
           Old::armorMax() == d.armor && Old::energyMax() == d.energy &&
           Old::energyRegenPerSecond() == d.energy_regen_per_second &&
           Old::dashEnergyCost() == d.dash_energy_cost &&
           Old::thrusterCount() == d.thruster_count && Old::airDragCoeff() == d.air_drag &&
           Old::grenadeCount() == d.grenades && Old::name() == d.display_name &&
           suitDisplayName(Old::suitType()) == d.display_name &&
           static_cast<int>(Old::suitType()) == static_cast<int>(toUnderlying(t));
}
static_assert(matchesSuitTableRow<LightSuit>(suit::SuitType::k_light));
static_assert(matchesSuitTableRow<MediumSuit>(suit::SuitType::k_medium));
static_assert(matchesSuitTableRow<HeavySuit>(suit::SuitType::k_heavy));

}  // namespace unbound
