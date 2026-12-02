/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/state/agent.hpp"

// The no-clip check of a posed mannequin: which non-adjacent parts of one
// suit share interior volume on a world lattice. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief Two non-adjacent posed parts that share interior volume: their indices in the layer
///   (`first < second`) and the deepest shared lattice point's depth (mm).
struct PartOverlap {
    std::size_t first;
    std::size_t second;
    double depth_mm;
};

/// \brief Every pair `first < second` of `bodyPartPosesOn(state, pose, layer)` parts, both not
///   `k_backpack` and not `partsAdjacent`, for which some point of the lattice `{lattice_mm * (i,
///   j, k) : i, j, k integers}` (world mm, anchored at the world origin) lies strictly inside both
///   (`posedBodyPartOutsideMm < 0` for each). `depth_mm` is the largest `min(-outside_first,
///   -outside_second)` over such lattice points. Sorted by `(first, second)`; empty when nothing
///   overlaps. Deterministic.
/// \pre `lattice_mm > 0`; `state.spawn.suit_type` valid; `pose` frames orthonormal.
/// \detail Exhaustive over the lattice points in the overlap of the two parts' world bounds; a
///   region of lattice points is skipped only when `bodyPartOutsideMm`'s lower-bound property
///   proves that no point of it lies inside one of the two parts, so the result is the same as
///   testing every lattice point.
/// \todo ISSUE 26-10-05-05 Mannequin and compact-pod body test/doc nits
[[nodiscard]] std::vector<PartOverlap> bodySelfOverlaps(PlayerState const& state,
                                                        SkeletonPose const& pose, BodyLayer layer,
                                                        double lattice_mm);

}  // namespace unbound
