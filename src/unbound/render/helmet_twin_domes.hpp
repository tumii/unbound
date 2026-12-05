/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The `k_twin_domes` (CORE) helmet; private to the target `helmet_style_mesh`.
namespace unbound::render3d::helmet_detail {

/// \brief The `k_twin_domes` case of `buildHelmetStyleMeshes(suit, k_twin_domes, quality)`.
/// \pre `suit` valid; `quality` a declared enumerator.
[[nodiscard]] HelmetMeshes twinDomeMeshes(suit::SuitType suit, render::MeshQuality quality);

/// \brief The `k_twin_domes` case of `helmetStyleOutsideMm(suit, k_twin_domes, right, forward,
///   up)`.
/// \pre `suit` valid.
[[nodiscard]] double twinDomesOutsideMm(suit::SuitType suit, double right, double forward,
                                        double up);

}  // namespace unbound::render3d::helmet_detail
