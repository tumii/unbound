#pragma once

#include <cstdint>

#include "src/fpsz/physics/entity.hpp"

namespace fpsz {

// Light/medium/heavy armor classes -- numbers sourced from
// "csvs/unbound - numbers - armors.csv" where the design doc gives one
// (mass, height, energy pool/regen, dash energy cost, #thrusters,
// relative air drag), and otherwise noted per-constant below. Light's
// numbers are exactly this prototype's original (pre-refactor) ego.
enum class SuitType {
    k_light,
    k_medium,
    k_heavy,
};

// Per-thruster force, derived once from the original ego: 2 thrusters
// produced a combined 1950N (1500N * 1.3 thrust bonus). Applied
// uniformly below since the CSV gives thruster *count*, not force.
inline constexpr double k_thruster_force_newtons_per_unit = 1950.0 / 2.0;

// Movement-feel constants the armors CSV doesn't (yet) differentiate by
// suit -- defined once and shared by every suit's accessor below, rather
// than tripled with the same literal value, so there's exactly one place
// to start differentiating them later instead of three to keep in sync.
// (Stiction is the analogous case one level further out: it isn't a
// suit property at all, so it lives as a true global in constants.hpp
// instead of here -- see k_stiction_speed_mm_per_second.)
inline constexpr double k_shared_run_top_speed_mm_per_second = 10000.0;  // 10 m/s
inline constexpr double k_shared_run_accel_mm_per_second2 = 64000.0;
inline constexpr double k_shared_ski_friction_coeff = 0.01;
inline constexpr double k_shared_ski_min_speed_mm_per_second = 8000.0;  // 8 m/s
inline constexpr double k_shared_jump_impulse_mm_per_second = 4500.0;
inline constexpr double k_shared_jump_directional_boost_mm_per_second = 3000.0;
inline constexpr std::int64_t k_shared_dash_double_tap_window_ns = 300'000'000;  // 0.3s
inline constexpr double k_shared_dash_impulse_mm_per_second = 4500.0;
inline constexpr std::int32_t k_shared_energy_drain_per_second = 1000;

class LightSuit : public PhysicsEntity<LightSuit> {
   public:
    static SuitType suitType() { return SuitType::k_light; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const {
        return {k_radius_mm, k_height_mm - 2.0 * k_radius_mm};
    }

    double heightMm() const { return k_height_mm; }
    double radiusMm() const { return k_radius_mm; }
    double thrustAccelMmPerSecond2() const {
        return (k_thruster_count * k_thruster_force_newtons_per_unit / k_mass_kg) * 1000.0;
    }
    double runTopSpeedMmPerSecond() const { return k_shared_run_top_speed_mm_per_second; }
    double runAccelMmPerSecond2() const { return k_shared_run_accel_mm_per_second2; }
    double groundFrictionCoeff() const {
        return (k_shared_run_accel_mm_per_second2 - airDragCoeff() *
                                                        k_shared_run_top_speed_mm_per_second *
                                                        k_shared_run_top_speed_mm_per_second) /
               k_shared_run_top_speed_mm_per_second;
    }
    double skiFrictionCoeff() const { return k_shared_ski_friction_coeff; }
    double skiMinSpeedMmPerSecond() const { return k_shared_ski_min_speed_mm_per_second; }
    double jumpImpulseMmPerSecond() const { return k_shared_jump_impulse_mm_per_second; }
    double jumpDirectionalBoostMmPerSecond() const {
        return k_shared_jump_directional_boost_mm_per_second;
    }
    std::int64_t dashDoubleTapWindowNs() const { return k_shared_dash_double_tap_window_ns; }
    double dashImpulseMmPerSecond() const { return k_shared_dash_impulse_mm_per_second; }
    std::int32_t dashEnergyCost() const { return k_dash_energy_cost; }
    std::int32_t energyMax() const { return k_energy_max; }
    std::int32_t energyDrainPerSecond() const { return k_shared_energy_drain_per_second; }
    std::int32_t energyRegenPerSecond() const { return k_energy_regen_per_second; }

   private:
    static constexpr double k_mass_kg = 100.0;
    static constexpr double k_height_mm = 1800.0;
    static constexpr double k_radius_mm = 300.0;
    static constexpr double k_air_drag_coeff = 2e-6;  // CSV relative air drag: 1x
    static constexpr int k_thruster_count = 2;
    static constexpr std::int32_t k_dash_energy_cost = 300;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 1000;              // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 500;  // CSV energy-regen
};

class MediumSuit : public PhysicsEntity<MediumSuit> {
   public:
    static SuitType suitType() { return SuitType::k_medium; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const {
        return {k_radius_mm, k_height_mm - 2.0 * k_radius_mm};
    }

    double heightMm() const { return k_height_mm; }
    double radiusMm() const { return k_radius_mm; }
    double thrustAccelMmPerSecond2() const {
        return (k_thruster_count * k_thruster_force_newtons_per_unit / k_mass_kg) * 1000.0;
    }
    double runTopSpeedMmPerSecond() const { return k_shared_run_top_speed_mm_per_second; }
    double runAccelMmPerSecond2() const { return k_shared_run_accel_mm_per_second2; }
    double groundFrictionCoeff() const {
        return (k_shared_run_accel_mm_per_second2 - airDragCoeff() *
                                                        k_shared_run_top_speed_mm_per_second *
                                                        k_shared_run_top_speed_mm_per_second) /
               k_shared_run_top_speed_mm_per_second;
    }
    double skiFrictionCoeff() const { return k_shared_ski_friction_coeff; }
    double skiMinSpeedMmPerSecond() const { return k_shared_ski_min_speed_mm_per_second; }
    double jumpImpulseMmPerSecond() const { return k_shared_jump_impulse_mm_per_second; }
    double jumpDirectionalBoostMmPerSecond() const {
        return k_shared_jump_directional_boost_mm_per_second;
    }
    std::int64_t dashDoubleTapWindowNs() const { return k_shared_dash_double_tap_window_ns; }
    double dashImpulseMmPerSecond() const { return k_shared_dash_impulse_mm_per_second; }
    std::int32_t dashEnergyCost() const { return k_dash_energy_cost; }
    std::int32_t energyMax() const { return k_energy_max; }
    std::int32_t energyDrainPerSecond() const { return k_shared_energy_drain_per_second; }
    std::int32_t energyRegenPerSecond() const { return k_energy_regen_per_second; }

   private:
    static constexpr double k_mass_kg = 300.0;
    static constexpr double k_height_mm = 2000.0;
    // Radius isn't in the CSV -- assumed proportional to height at
    // Light's ratio (300/1800), rounded to a clean 10mm.
    static constexpr double k_radius_mm = 330.0;
    static constexpr double k_air_drag_coeff = 4e-6;  // CSV relative air drag: 2x
    static constexpr int k_thruster_count = 4;
    static constexpr std::int32_t k_dash_energy_cost = 800;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 2000;              // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 750;  // CSV energy-regen
};

class HeavySuit : public PhysicsEntity<HeavySuit> {
   public:
    static SuitType suitType() { return SuitType::k_heavy; }
    double massKg() const { return k_mass_kg; }
    double airDragCoeff() const { return k_air_drag_coeff; }
    CollisionVolume collisionVolume() const {
        return {k_radius_mm, k_height_mm - 2.0 * k_radius_mm};
    }

    double heightMm() const { return k_height_mm; }
    double radiusMm() const { return k_radius_mm; }
    double thrustAccelMmPerSecond2() const {
        return (k_thruster_count * k_thruster_force_newtons_per_unit / k_mass_kg) * 1000.0;
    }
    double runTopSpeedMmPerSecond() const { return k_shared_run_top_speed_mm_per_second; }
    double runAccelMmPerSecond2() const { return k_shared_run_accel_mm_per_second2; }
    double groundFrictionCoeff() const {
        return (k_shared_run_accel_mm_per_second2 - airDragCoeff() *
                                                        k_shared_run_top_speed_mm_per_second *
                                                        k_shared_run_top_speed_mm_per_second) /
               k_shared_run_top_speed_mm_per_second;
    }
    double skiFrictionCoeff() const { return k_shared_ski_friction_coeff; }
    double skiMinSpeedMmPerSecond() const { return k_shared_ski_min_speed_mm_per_second; }
    double jumpImpulseMmPerSecond() const { return k_shared_jump_impulse_mm_per_second; }
    double jumpDirectionalBoostMmPerSecond() const {
        return k_shared_jump_directional_boost_mm_per_second;
    }
    std::int64_t dashDoubleTapWindowNs() const { return k_shared_dash_double_tap_window_ns; }
    double dashImpulseMmPerSecond() const { return k_shared_dash_impulse_mm_per_second; }
    std::int32_t dashEnergyCost() const { return k_dash_energy_cost; }
    std::int32_t energyMax() const { return k_energy_max; }
    std::int32_t energyDrainPerSecond() const { return k_shared_energy_drain_per_second; }
    std::int32_t energyRegenPerSecond() const { return k_energy_regen_per_second; }

   private:
    static constexpr double k_mass_kg = 700.0;
    static constexpr double k_height_mm = 2200.0;
    static constexpr double k_radius_mm = 370.0;      // see MediumSuit's comment
    static constexpr double k_air_drag_coeff = 8e-6;  // CSV relative air drag: 4x
    static constexpr int k_thruster_count = 8;
    static constexpr std::int32_t k_dash_energy_cost = 3200;         // CSV energy/dash
    static constexpr std::int32_t k_energy_max = 4000;               // CSV energy
    static constexpr std::int32_t k_energy_regen_per_second = 1000;  // CSV energy-regen
};

// Shape lookup for call sites that have a runtime SuitType but don't
// need the full templated entity (e.g. aiming/spawn-position math that
// only needs "how big is this capsule").
inline CollisionVolume collisionVolumeForSuit(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit{}.collisionVolume();
        case SuitType::k_medium:
            return MediumSuit{}.collisionVolume();
        case SuitType::k_heavy:
            return HeavySuit{}.collisionVolume();
    }
    return LightSuit{}.collisionVolume();
}

// Same lookup pattern as collisionVolumeForSuit, for a fresh spawn's
// starting energy pool.
inline std::int32_t energyMaxForSuit(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit{}.energyMax();
        case SuitType::k_medium:
            return MediumSuit{}.energyMax();
        case SuitType::k_heavy:
            return HeavySuit{}.energyMax();
    }
    return LightSuit{}.energyMax();
}

inline char const* suitName(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return "Light";
        case SuitType::k_medium:
            return "Medium";
        case SuitType::k_heavy:
            return "Heavy";
    }
    return "Light";
}

}  // namespace fpsz
