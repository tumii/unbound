/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The per-frame record buffer of the entity shaders: the record each draw writes, the parameter
// block each instanced draw pushes, the rule that cuts a list of draws into instanced batches, the
// order of the opaque list and the buffer's capacity rule. Pure data and functions, no SDL.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/render/entity_shader_uniforms.hpp"

namespace unbound::render3d {

/// \brief A contiguous index range within the entity renderer's shared vertex and index buffers,
///   drawn with a base vertex offset: indices `[first_index, first_index + num_indices)`, each
///   added to `vertex_offset`.
struct EntityMeshRange {
    std::uint32_t first_index = 0;
    std::uint32_t num_indices = 0;
    std::int32_t vertex_offset = 0;
    friend bool operator==(EntityMeshRange const&, EntityMeshRange const&) = default;
};

/// \brief One entity draw's data as the entity shaders read it from the record buffer: `vert` is
///   what entity.vert reads (mvp, normal matrix, radius range), `frag` what entity.frag reads
///   (palette, glow, tone glow, light, tone specular, view, exposure). Byte layout equals the
///   std430 struct `EntityInstance { mat4 mvp; mat4 normal_matrix; vec4 radius_range;
///   EntityFragBlock frag; }` of the shaders: 304 bytes, `frag` at byte 144.
struct EntityInstance {
    EntityVertUniforms vert;
    EntityFragUniforms frag;
};
static_assert(sizeof(EntityInstance) == 304);
static_assert(offsetof(EntityInstance, frag) == 144);

/// \brief The vertex uniform block pushed once per batch: `first_record` is the record index of
///   the batch's first instance; the shader reads record `first_record + instance index`. 16 bytes
///   (std140 `uvec4`, x used).
struct EntityDrawParams {
    std::uint32_t first_record = 0;
    std::uint32_t unused[3] = {};
};
static_assert(sizeof(EntityDrawParams) == 16);

/// \brief One instanced draw: `record_count` instances of `mesh`, reading records
///   `[first_record, first_record + record_count)`.
struct EntityDrawBatch {
    EntityMeshRange mesh;
    std::uint32_t first_record = 0;
    std::uint32_t record_count = 0;
};

/// \brief The smallest record buffer capacity is this many records.
inline constexpr std::uint32_t k_min_entity_instance_capacity = 1024;

/// \brief The order in which an opaque list's draws are written to the record buffer: a
///   permutation of `[0, meshes.size())` listing draw indices.
/// \detail Draws are ordered by `vertex_offset`, then `first_index`, then `num_indices`, all
///   ascending; draws with equal ranges keep their submission order (stable). So every distinct
///   range forms one contiguous run. Empty input gives an empty result.
[[nodiscard]] std::vector<std::uint32_t> opaqueRecordOrder(std::span<EntityMeshRange const> meshes);

/// \brief A draw's sort key for the back-to-front lists: its view depth and its submission index.
struct DepthOrderKey {
    double view_depth_mm = 0.0;
    std::uint32_t index = 0;
};

/// \brief Sorts `keys` back to front: view depth descending, equal depths keeping their order in
///   `keys` (stable). Filled with indices ascending, the result lists the draws in the order a
///   stable sort of the draws themselves by descending depth gives.
void sortBackToFront(std::span<DepthOrderKey> keys);

/// \brief The batches drawing `meshes_in_record_order`, whose first record sits at
///   `first_record`: one batch per maximal run of consecutive equal ranges, in order.
/// \pre `first_record + meshes_in_record_order.size()` fits in `std::uint32_t`.
/// \detail Batch `k` starts where batch `k - 1` ends; the first starts at `first_record`; the
///   counts sum to `meshes_in_record_order.size()`; no two neighbouring batches have equal ranges.
///   Equal ranges that are not adjacent form separate batches, so the record order, and with it
///   the draw order, is kept exactly. Empty input gives no batch.
[[nodiscard]] std::vector<EntityDrawBatch> runBatches(
    std::span<EntityMeshRange const> meshes_in_record_order, std::uint32_t first_record);

/// \brief The record buffer capacity, in records, after a frame that needs `needed` records with
///   capacity `current`: `current` when `needed <= current`, otherwise the smallest power of two
///   that is at least `max(needed, k_min_entity_instance_capacity)`. Never shrinks.
/// \pre `needed <= 2^31`.
[[nodiscard]] std::uint32_t entityInstanceCapacity(std::uint32_t needed, std::uint32_t current);

}  // namespace unbound::render3d
