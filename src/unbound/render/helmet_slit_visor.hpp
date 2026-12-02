/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/helmet_style_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The `k_slit_visor` (MERC) helmet; private to the target `helmet_style_mesh`.
namespace unbound::render3d::helmet_detail {

/// \brief The `k_slit_visor` case of `buildHelmetStyleMeshes`.
/// \pre `suit` valid.
[[nodiscard]] HelmetMeshes slitVisorMeshes(suit::SuitType suit);

/// \brief The `k_slit_visor` case of `helmetStyleOutsideMm(suit, k_slit_visor, right, forward,
///   up)`.
/// \pre `suit` valid.
[[nodiscard]] double slitVisorOutsideMm(suit::SuitType suit, double right, double forward,
                                        double up);

}  // namespace unbound::render3d::helmet_detail
