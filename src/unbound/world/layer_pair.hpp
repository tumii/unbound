/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {

/// \brief The ceiling layer of the bounded pair that `layer` belongs to, or nothing.
/// \detail A bounded pair is an odd layer i with `pair_bounded` set and a layer i + 1 above it,
///   together with that layer i + 1. Returns i for both; nothing for layer 0, for a layer of an
///   unflagged pair, for a flagged even layer, for a flagged top layer and for an index that is
///   not a layer. Pure.
[[nodiscard]] std::optional<std::size_t> boundedPairCeiling(GameMap const& map, std::size_t layer);

/// \brief Whether `region` is a footprint region of a bounded pair: sign k_solid, extent
///   k_layer_gap, and `boundedPairCeiling(map, region.base_layer) == region.base_layer`.
/// \detail The regions MapLayer::pair_bounded names. Shape and style do not matter. Pure.
[[nodiscard]] bool isBoundedPairFootprint(GameMap const& map, Region const& region);

/// \brief Whether grid sample (`ix`, `iy`) is in use by the bounded pair whose ceiling layer is
///   `ceiling_layer`: the samples of the pair's two layers that carry meaning.
/// \detail True when a lattice vertex in the sample's 3x3 neighbourhood (itself and its up to
///   eight neighbours on layer 0's grid) lists a footprint region of that pair in the map's
///   region index. Consequences a caller may rely on:
///   - every corner sample of a grid cell that a footprint's plan shape touches is in use;
///   - a sample more than two cells away, in x or in y, from the bounding box of every footprint
///     of the pair is not in use;
///   - between those, either.
///   False for every sample when `ceiling_layer` is not the ceiling of a bounded pair, when the
///   pair has no footprint region, or when the map has no layers. Pure.
/// \pre `buildRegionIndex` has run since the regions last changed; `ix` and `iy` are below layer
///   0's `grid_width` and `grid_height`.
[[nodiscard]] bool pairSampleInUse(GameMap const& map, std::size_t ceiling_layer, std::uint32_t ix,
                                   std::uint32_t iy);

}  // namespace unbound
