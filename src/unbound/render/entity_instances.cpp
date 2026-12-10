/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_instances.hpp"

#include <algorithm>
#include <bit>
#include <numeric>
#include <tuple>

namespace unbound::render3d {

std::vector<std::uint32_t> opaqueRecordOrder(std::span<EntityMeshRange const> meshes) {
    std::vector<std::uint32_t> order(meshes.size());
    std::iota(order.begin(), order.end(), std::uint32_t{0});
    std::ranges::stable_sort(order, [&](std::uint32_t a, std::uint32_t b) {
        EntityMeshRange const& lhs = meshes[a];
        EntityMeshRange const& rhs = meshes[b];
        return std::tie(lhs.vertex_offset, lhs.first_index, lhs.num_indices) <
               std::tie(rhs.vertex_offset, rhs.first_index, rhs.num_indices);
    });
    return order;
}

void sortBackToFront(std::span<DepthOrderKey> keys) {
    std::ranges::stable_sort(keys, [](DepthOrderKey const& a, DepthOrderKey const& b) {
        return a.view_depth_mm > b.view_depth_mm;
    });
}

std::vector<EntityDrawBatch> runBatches(std::span<EntityMeshRange const> meshes_in_record_order,
                                        std::uint32_t first_record) {
    std::vector<EntityDrawBatch> batches;
    std::uint32_t record = first_record;
    for (EntityMeshRange const& mesh : meshes_in_record_order) {
        if (batches.empty() || !(batches.back().mesh == mesh)) {
            batches.push_back(EntityDrawBatch{mesh, record, 0});
        }
        ++batches.back().record_count;
        ++record;
    }
    return batches;
}

std::uint32_t entityInstanceCapacity(std::uint32_t needed, std::uint32_t current) {
    if (needed <= current) return current;
    return std::bit_ceil(std::max(needed, k_min_entity_instance_capacity));
}

}  // namespace unbound::render3d
