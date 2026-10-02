#pragma once

#include <array>
#include <cstdint>
#include <vector>

// The vertex every entity-shader draw reads (shaders/entity.vert, locations 0..2) and the
// standalone mesh built from it (PLAN-suit-mesh-pipeline). Data leaf, no deps: the suit mesh
// builders produce it, `EntityRenderer` and `SpawnZoneRenderer` upload it.
namespace unbound::render3d {

/// \brief Which palette entry a mesh vertex takes its colour from.
enum class MeshTone : std::uint32_t {
    k_primary = 0,
    k_secondary = 1,
    k_undersuit = 2,
    k_emissive = 3
};

/// \brief One entity mesh vertex: position (mm, model space), unit normal, tone (a `MeshTone`
///   value). 28 bytes, no padding (static_asserted).
struct EntityVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::uint32_t tone = 0;
};
static_assert(sizeof(EntityVertex) == 28);

/// \brief A standalone entity mesh: triangle-list indices (3 per triangle, into `vertices`),
///   counter-clockwise seen from outside.
struct EntityMeshData {
    std::vector<EntityVertex> vertices;
    std::vector<std::uint32_t> indices;
};

}  // namespace unbound::render3d
