/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/helmet_style_mesh.hpp"

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/helmet_slit_visor.hpp"
#include "src/unbound/render/helmet_twin_domes.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/anatomy.hpp"

namespace unbound::render3d {

double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style, double right,
                            double forward, double up) {
    switch (style) {
        case render::HelmetStyle::k_compound_optics:
            return helmetShellOutsideMm(suit, right, forward, up);
        case render::HelmetStyle::k_twin_domes:
            break;
        case render::HelmetStyle::k_slit_visor:
            return helmet_detail::slitVisorOutsideMm(suit, right, forward, up);
    }
    return helmet_detail::twinDomesOutsideMm(suit, right, forward, up);
}

HelmetMeshes buildHelmetStyleMeshes(suit::SuitType suit, render::HelmetStyle style,
                                    render::MeshQuality quality) {
    switch (style) {
        case render::HelmetStyle::k_compound_optics:
            return {.shell = buildHelmetShellMesh(suit), .optics = {}};
        case render::HelmetStyle::k_twin_domes:
            break;
        case render::HelmetStyle::k_slit_visor:
            return helmet_detail::slitVisorMeshes(suit);
    }
    return helmet_detail::twinDomeMeshes(suit, quality);
}

}  // namespace unbound::render3d
