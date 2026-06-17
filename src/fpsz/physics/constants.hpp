#pragma once

#include <cstdint>

#include "src/fpsz/core/types.hpp"

namespace fpsz {

inline constexpr double kPhysicsTickSeconds = 0.01;  // 100 Hz, n = 10ms

inline constexpr double kGravityMmPerSecond2 = 9810.0;
inline constexpr double kGroundFrictionCoeff = 6.0;     // 1/s, viscous (proportional to speed)
inline constexpr double kSkiFrictionCoeff = 0.05;        // 1/s, near-zero while skiing
inline constexpr double kAirDragCoeff = 0.4;             // 1/s, always applied

inline constexpr double kJetForceMmPerSecond2 = 14000.0;  // must exceed gravity for hover/ascent
inline constexpr double kJumpImpulseMmPerSecond = 4500.0;

inline constexpr std::int32_t kEnergyMaxMilli = 100000;
inline constexpr std::int32_t kEnergyDrainPerSecondMilli = 40000;
inline constexpr std::int32_t kEnergyRegenPerSecondMilli = 80000;

// Half-pipe mock terrain: height(x) = kHalfPipeCurvature * x^2 (1/mm).
// Stands in for a future per-map baked-in ground-height/normal lookup.
inline constexpr double kHalfPipeCurvature = 0.00015;
inline constexpr double kGroundEpsilonMm = 2.0;  // grounded-contact tolerance

}  // namespace fpsz
