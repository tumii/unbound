/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/suit_model.hpp"

// Every suit's generated meshes for the 3D entity renderer: the full upload, the cheap start upload
// the mannequin and capsule models draw, a builder that makes the full upload on worker threads,
// and the model a frame draws while it is not loaded yet.
namespace unbound::render {

/// \brief Every suit's generated meshes in one list for the `EntityRenderer`, and per faction the
///   table that finds each part's mesh in it.
struct SuitMeshUpload {
    std::vector<render3d::EntityMeshData> meshes;
    std::array<SuitMeshTable, k_faction_count> tables;
    /// \brief Per faction the table of the female body (`Faction` order).
    std::array<SuitMeshTable, k_faction_count> female_tables;
    /// \brief Each faction's `buildFlagMesh` index in `meshes`, `Faction` order.
    std::array<std::size_t, k_faction_count> flag_mesh{};
};

/// \brief Per suit (light, medium, heavy, in that order) and per faction (`Faction` order), unless
///   an earlier faction has an equal `factionStyle(f).mesh` and its indices are copied: the base
///   layers of `buildSuitMeshes(suit, factionStyle(f).mesh, quality)` in part order, then its
///   non-empty armour layers in part order, then its non-empty shell layers in part order, then the
///   non-empty `buildHelmetStyleMeshes(suit, style.helmet, quality). optics` (`optics_mesh[s]`),
///   then, for a `k_twin_domes` helmet, one call of `coreBeardStrands(suit, 0)` (its result
///   unused), so the suit's beard table is built here and not on the first drawn frame;
///   then, once per suit, its seven `buildHandPartMesh` boxes in `HandPart` order
///   (`hand_mesh[s][p]`), its `armMeshSet(suit, quality)` segments, balls and blocks in order
///   (`arm[s]`, keyed as the set), its `buildMannequinMeshes` part by part, then its
///   `buildThrusterOrb` (the radius of its first pod, at `quality`). `base_mesh[s][i]`,
///   `armor_mesh[s][i]` and `shell_mesh[s][i]` (each empty for a part without that layer),
///   `mannequin_mesh[s][i]` and `pod_mesh[s]` are their indices in `meshes`; `clearance[s][n]` is
///   `buildThrusterClearance(suit, n, k_thruster_flame_length_mm)` for every tuck step `n`. Every
///   member but `base_mesh`, `armor_mesh`, `shell_mesh`, `optics_mesh` and `faction` is equal
///   across `tables`; `tables[i].faction` is `Faction(i)`.
///   After the male suit loop, and before the flags, each `female_tables[f]` starts as a copy of
///   `tables[f]`. Then, per suit `s` and faction `f` that is not a twin of an earlier faction (the
///   twin rule of the male loop), whatever its armour style: one call of
///   `buildSuitMeshes(suit, k_female, style, quality, SuitPackBuild::k_skipped)`; for every part
///   `i` whose kind is not `k_backpack`, in the part order of `suitCoreBody(suit)` (which the
///   female body shares),
///   append its base and set `female_tables[f].base_mesh[s][i]`, then its armour and its shell
///   when non-empty and set `armor_mesh[s][i]` and `shell_mesh[s][i]`. The `k_backpack` indices
///   stay the male table's (the pack is equal for both genders), as does the armour or shell
///   index of a part whose female layer is empty (the female armour and shell are non-empty
///   exactly where the male's are).
///   A twin copies `base_mesh[s]`, `armor_mesh[s]` and `shell_mesh[s]` of the female table of the
///   faction it twins. Then append the 30 meshes of `buildMannequinMeshes(suit, k_female)` and set
///   `mannequin_mesh[s][i]` in every `female_tables[f]`. All other members of a female table
///   (`optics_mesh`, hands, arm, pod, clearance, faction) are the male table's.
///   Last, `buildFlagMesh(Faction(f), quality)` per faction in `Faction` order, `flag_mesh[f]` its
///   index.
[[nodiscard]] SuitMeshUpload buildSuitMeshUpload(MeshQuality quality);

/// \brief The suit model drawn this frame: `k_body` when `configured` is `k_mesh` and the faction
///   meshes are not loaded yet (`!meshes_ready`); `configured` otherwise. Pure.
[[nodiscard]] constexpr SuitModel effectiveSuitModel(SuitModel configured, bool meshes_ready) {
    if (configured == SuitModel::k_mesh && !meshes_ready) return SuitModel::k_body;
    return configured;
}

/// \brief The worker threads a `SuitMeshBuilder` gets on a machine reporting `hardware` threads
///   (`std::thread::hardware_concurrency()`, 0 when unknown): `hardware - 2` when `hardware > 2`,
///   else 1. Pure.
[[nodiscard]] constexpr unsigned suitMeshBuildThreads(unsigned hardware) {
    return hardware > 2 ? hardware - 2 : 1;
}

}  // namespace unbound::render
