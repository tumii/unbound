/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview_structures.hpp"

#include "unbound/common/units.hpp"

namespace unbound {

namespace {

LayerRgba rimFor(LayerRgba const& fill) {
    return {fill.r * k_overview_structure_rim_darken, fill.g * k_overview_structure_rim_darken,
            fill.b * k_overview_structure_rim_darken, 1.0f};
}

}  // namespace

SliceStructureColors sliceStructureColors(StructureStyle const& style) {
    LayerRgba const outline =
        style.outline_color.a > 0.0f ? style.outline_color : rimFor(style.fill_color);
    return {.fill = style.fill_color, .outline = outline};
}

OverviewStructures buildOverviewStructures(GameMap const& map) {
    OverviewStructures result;
    result.reserve(map.structures.size());
    for (StructurePrimitive const& structure : map.structures) {
        StructureFootprint const footprint = structureFootprint(structure);
        GroundSample const ground =
            sampleGround(map, structure.center_x_mm * mm, structure.center_y_mm * mm);
        if (footprint.top_z_mm < ground.height_mm.numerical_value_in(mm)) continue;

        OverviewStructure out;
        out.corners = footprint.corners;
        out.fill = structure.style.fill_color;
        out.rim = rimFor(structure.style.fill_color);
        result.push_back(out);
    }
    return result;
}

}  // namespace unbound
