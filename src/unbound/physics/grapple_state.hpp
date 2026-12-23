/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief How a `grappleCast` ended: `k_attached` -- a structure, deployable, agent or flag;
///   `GrappleHit` (physics/grapple.hpp) says which kind each is reported as. `k_ground` -- terrain
///   or a region wall stopped the cast first (`clearanceAlong`); the anchor is the ground hit
///   point, `GrappleHit::kind` stays `k_none`. `k_miss` -- nothing at all within range; the anchor
///   is the range end, `kind` stays `k_none`.
enum class GrappleCastOutcome : std::uint8_t { k_attached, k_ground, k_miss };

}  // namespace unbound
