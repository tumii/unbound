/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief The surface family a renderer draws an unstructured feature as.
/// \detail Serialized as one byte in the feature record.
enum class FeatureLook : std::uint8_t {
    k_rock = 0,     ///< Rocks and standing stones.
    k_cliff = 1,    ///< Cliffs.
    k_crystal = 2,  ///< Crystals.
};

/// \brief One piece of unstructured terrain (a rock, a cliff, a standing stone, a crystal): a run
///   of GameMap::structures drawn as one shape.
/// \detail The run is structures [first_structure, first_structure + structure_count). Its
///   primitives are the piece's solid and the shape its drawn surface follows; `seed` varies that
///   surface between pieces. `look` and `seed` are render data. A loaded map's features satisfy
///   mapFeaturesError (world/map_data.hpp). Equality compares every field.
struct MapFeature {
    FeatureLook look = FeatureLook::k_rock;
    std::uint32_t first_structure = 0;
    std::uint32_t structure_count = 0;
    std::uint32_t seed = 0;

    /// \brief Field-wise equality.
    friend bool operator==(MapFeature const&, MapFeature const&) = default;
};

}  // namespace unbound
