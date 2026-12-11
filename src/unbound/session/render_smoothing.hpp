/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>

#include "unbound/common/vec3.hpp"

/// \file
/// \brief Render-only displacements a session applies to the world it publishes: data only,
///   produced by CorrectionSmoother and OwnRoundOffsets, applied by SessionViewBuilder::setWorld.
namespace unbound {

/// \brief A render-only displacement of one published body or round, in whole mm: what
///   SessionViewBuilder::setWorld adds to the published copy's `position` and `prev_position`.
/// \detail Two values because the shell draws a body at lerp(prev_position, position, frac):
///   `prev_position_mm` is the offset the previous drawn frame ended on (after any correction
///   folded in this tick), `position_mm` the offset after this tick's decay. A default
///   RenderOffset displaces nothing.
struct RenderOffset {
    Vec3i position_mm{};
    Vec3i prev_position_mm{};
};

/// \brief Every render-only displacement SessionViewBuilder::setWorld applies to the world it
///   publishes. A default RenderSmoothing publishes the world's positions unchanged.
struct RenderSmoothing {
    /// The local agent's body and what it carries (see SessionViewBuilder::setWorld).
    RenderOffset ego;
    /// Rounds by ProjectileSpawn::id (the local agent's own rounds, OwnRoundOffsets).
    std::map<std::uint64_t, RenderOffset> rounds;
};

}  // namespace unbound
