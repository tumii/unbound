#include "src/unbound/render/feature_mesh.hpp"

namespace unbound::render3d {

double featureBlockDistanceMm(StructurePrimitive const& /*block*/, Vec3d const& /*p_mm*/) {
    return 0.0;
}

double featureCollisionDistanceMm(GameMap const& /*map*/, MapFeature const& /*feature*/,
                                  Vec3d const& /*p_mm*/) {
    return 0.0;
}

void appendFeatureMeshes(GameMap const& /*map*/, StructureMesh* /*mesh*/) {}

std::vector<render::LocalLight> featureLights(GameMap const& /*map*/) { return {}; }

}  // namespace unbound::render3d
