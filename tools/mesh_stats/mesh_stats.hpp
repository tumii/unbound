/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// Triangle and vertex counts of the generated suit meshes per faction, suit and body part, and
// their tab-separated table. Builds the meshes on the CPU; needs no GPU.
namespace unbound::mesh_stats {

/// \brief Triangles and vertices of one mesh.
struct MeshCount {
    std::size_t triangles = 0;
    std::size_t vertices = 0;
    constexpr bool operator==(MeshCount const&) const = default;
};

/// \brief `{mesh.indices.size() / 3, mesh.vertices.size()}`. Pure.
[[nodiscard]] MeshCount countMesh(render3d::EntityMeshData const& mesh);

/// \brief One body part's meshes, counted.
struct PartRow {
    BodyPartKind kind;
    BodySide side;
    MeshCount base;
    MeshCount armor;
    MeshCount shell;
};

/// \brief The counted meshes of one suit drawn as one faction.
struct SuitMeshStats {
    render::Faction faction;
    suit::SuitType suit;
    std::vector<PartRow> parts;
    MeshCount optics;
    MeshCount total;
};

/// \brief Builds both mesh sets of `suit` in `faction`'s style at `quality` and counts them.
/// \pre `suit` valid; `faction` one of the three enumerators; `quality` a declared enumerator.
/// \detail With `style = render::factionStyle(faction).mesh`, `meshes =
///   render3d::buildSuitMeshes(suit, style, quality)` and `body = suitBody(suit)`: `parts` holds,
///   in index order, one row for every `i < body.size()` whose `meshes[i]` has at least one
///   triangle in `base`, `armor` or `shell`, with `kind` and `side` of `body[i]`. `optics` counts
///   `render3d::buildHelmetStyleMeshes(suit, style.helmet, quality).optics`. `total` is the sum of
///   every row's three counts plus `optics`. A left part's row has the same counts as its right
///   twin's (the left meshes are mirrored copies). Deterministic.
[[nodiscard]] SuitMeshStats suitMeshStats(
    suit::SuitType suit, render::Faction faction,
    render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief "merc", "core", "deep" for `k_merc`, `k_core`, `k_deep`.
[[nodiscard]] std::string_view factionName(render::Faction faction);

/// \brief The enumerator of `kind` without its `k_` prefix ("head", "upper_arm", ...).
[[nodiscard]] std::string_view bodyPartKindName(BodyPartKind kind);

/// \brief `stats` as tab-separated text, every line ending in `\n`.
/// \detail First the header
/// `faction\tsuit\tpart\tside\tbase_tris\tarmor_tris\tshell_tris\ttris\tverts`.
///   Then per entry of `stats`, in order: one line per `PartRow` (`factionName`, the suit row's
///   `name` from `suit::describe`, `bodyPartKindName(kind)`, the side as `center`, `left` or
///   `right`, the three triangle counts, their sum, the sum of the three vertex counts); one line
///   with part `optics` and side `-` (`base_tris` the optics' triangles, `armor_tris` and
///   `shell_tris` 0, then its triangles and vertices); one line with part `total` and side `-`
///   (the column sums of that entry's lines above). Numbers are plain decimal. An empty `stats`
///   gives the header alone.
[[nodiscard]] std::string meshStatsTsv(std::span<SuitMeshStats const> stats);

}  // namespace unbound::mesh_stats
