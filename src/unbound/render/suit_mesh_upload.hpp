/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <memory>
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
///   Every `k_pelvis` base, armour and shell mesh of `buildSuitMeshes` (male and female, every
///   faction), and the `k_pelvis` mesh of `buildMannequinMeshes(suit)` and
///   `buildMannequinMeshes(suit, k_female)`, is appended after `bakeSeatCarry(mesh, suit,
///   gender)` (render/seat_carry.hpp). Every other mesh is appended as built.
[[nodiscard]] SuitMeshUpload buildSuitMeshUpload(MeshQuality quality);

/// \brief The meshes `SuitModel::k_body` and `k_capsule` draw: per suit, `buildHandPartMesh` per
///   `HandPart`, `armMeshSet(suit, quality)`, `buildMannequinMeshes(suit)`,
///   `buildMannequinMeshes(suit, Gender::k_female)` (each `k_pelvis` mesh baked as in
///   `buildSuitMeshUpload`), the clearance tables and the
///   `buildThrusterOrb`; then the flags. In every table of `tables` and `female_tables`,
///   `hand_mesh`, `arm`, `mannequin_mesh` (the female mannequins in `female_tables`), `pod_mesh`,
///   `clearance` and `faction` are set, and each index names a mesh byte-equal (vertices and
///   indices) to the mesh `buildSuitMeshUpload(quality)` has at that table entry, likewise
///   `flag_mesh`. `base_mesh`, `armor_mesh`, `shell_mesh` and `optics_mesh` are unspecified
///   and must not be read: `effectiveSuitModel` keeps `k_mesh` from drawing while only this
///   upload is loaded. Pure, deterministic.
[[nodiscard]] SuitMeshUpload buildStartSuitMeshUpload(MeshQuality quality);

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

/// \brief Builds `buildSuitMeshUpload(quality)` on `threads` worker threads, started in the
///   constructor.
/// \detail The work is split into items: each `buildSuitMeshes` call of the male loop (with its
///   helmet optics and, for a twin-dome helmet, the beard table warm-up) and each of the female
///   loop is one item; all the rest is one item. Workers take items in a fixed order (male
///   heavy, light, medium; female heavy, light, medium; factions in `Faction` order; the rest
///   last). Once every item has finished, the worker that finished last assembles the parts in
///   `buildSuitMeshUpload`'s order, so `take()` equals `buildSuitMeshUpload(quality)` member for
///   member and mesh for mesh. `ready()`, `wait()` and `take()` may be called from any one
///   thread; the workers touch nothing outside the builder. The destructor skips items not yet
///   started and joins every worker, waiting for the items in flight. Not copyable, not movable.
/// \todo ISSUE 26-12-19-06 Suit mesh build: no process-wide cache, slow heavy builds
class SuitMeshBuilder {
   public:
    /// \brief Starts `threads` workers building the upload for `quality`.
    /// \pre `threads >= 1`; `quality` a declared enumerator.
    SuitMeshBuilder(MeshQuality quality, unsigned threads);
    /// \brief Skips the items not yet started and joins every worker.
    ~SuitMeshBuilder();

    SuitMeshBuilder(SuitMeshBuilder const&) = delete;
    SuitMeshBuilder& operator=(SuitMeshBuilder const&) = delete;
    SuitMeshBuilder(SuitMeshBuilder&&) = delete;
    SuitMeshBuilder& operator=(SuitMeshBuilder&&) = delete;

    /// \brief Whether every item has finished and `take()` has not been called. Never blocks.
    [[nodiscard]] bool ready() const;
    /// \brief Blocks until `ready()` or `take()` was called.
    void wait() const;
    /// \brief The assembled upload, moved out; `ready()` is false afterwards.
    /// \pre `ready()`; at most one call (a second is undefined).
    [[nodiscard]] SuitMeshUpload take();

   private:
    struct State;
    /// \brief One worker's loop over the items.
    static void runWorker(State& state);
    std::unique_ptr<State> m_state;
};

}  // namespace unbound::render
