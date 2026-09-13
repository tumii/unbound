#include "src/unbound/overview/overview_structures.hpp"

#include "src/unbound/core/units.hpp"

namespace unbound {

namespace {

constexpr float k_overview_structure_rim_darken = 0.6f;

LayerRgba rimFor(LayerRgba const& fill, LayerRgba const& outline) {
    if (outline.a > 0.0f) return outline;
    return {fill.r * k_overview_structure_rim_darken, fill.g * k_overview_structure_rim_darken,
            fill.b * k_overview_structure_rim_darken, 1.0f};
}

}  // namespace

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
        out.rim = rimFor(structure.style.fill_color, structure.style.outline_color);
        result.push_back(out);
    }
    return result;
}

}  // namespace unbound
