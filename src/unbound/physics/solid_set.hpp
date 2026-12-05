/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How far a query's box is grown on every face before it asks the structure grid, in mm.
inline constexpr double k_solid_query_pad_mm = 1.0;

/// \brief The solids one kernel call collides with, as one index space: index i < staticCount() is
///   the i-th static solid (for a set built from a map, map.structures[i]); index
///   staticCount() + k is the k-th extra solid (a deployable's, in deployables order).
/// \detail Holds views, not copies: the viewed storage must outlive the set. A set built from a
///   map carries the map's structure grid when structureGridCovers(map.structure_grid,
///   map.structures.size()); every other set carries none. Without a grid every query visits
///   every solid; with one, forEachSolidCandidate narrows the static solids.
class SolidSet {
   public:
    /// \brief The empty set: size() 0, no grid.
    SolidSet() = default;

    /// \brief Every element of `solids`, in order, as static solids; no extras, no grid. Implicit,
    ///   so a std::vector, std::array or std::span of StructurePrimitive converts where a SolidSet
    ///   is taken.
    template <std::ranges::contiguous_range Range>
        requires std::convertible_to<Range const&, std::span<StructurePrimitive const>>
    SolidSet(Range const& solids)  // NOLINT(google-explicit-constructor)
        : m_statics(solids) {}

    /// \brief map.structures as static solids, then `extras`; grid() is &map.structure_grid when
    ///   structureGridCovers(map.structure_grid, map.structures.size()), else nullptr.
    explicit SolidSet(GameMap const& map, std::span<StructurePrimitive const> extras = {})
        : m_statics(map.structures),
          m_extras(extras),
          m_grid(structureGridCovers(map.structure_grid, map.structures.size())
                     ? &map.structure_grid
                     : nullptr) {}

    /// \brief staticCount() plus the number of extras.
    [[nodiscard]] std::size_t size() const { return m_statics.size() + m_extras.size(); }

    /// \brief size() == 0.
    [[nodiscard]] bool empty() const { return size() == 0; }

    /// \brief The number of static solids.
    [[nodiscard]] std::size_t staticCount() const { return m_statics.size(); }

    /// \brief The solid at index i (the viewed object, not a copy).
    /// \pre i < size().
    [[nodiscard]] StructurePrimitive const& operator[](std::size_t i) const {
        return i < m_statics.size() ? m_statics[i] : m_extras[i - m_statics.size()];
    }

    /// \brief A one-element span over the solid at index i: its data() is &(*this)[i].
    /// \pre i < size().
    [[nodiscard]] std::span<StructurePrimitive const> single(std::size_t i) const {
        return {&(*this)[i], 1};
    }

    /// \brief The structure grid over the static solids, or nullptr when the set carries none.
    [[nodiscard]] StructureGrid const* grid() const { return m_grid; }

   private:
    std::span<StructurePrimitive const> m_statics;
    std::span<StructurePrimitive const> m_extras;
    StructureGrid const* m_grid = nullptr;
};

/// \brief Calls visit(i) once for every index i of `solids` a query confined to `query` must
///   consider, in ascending order.
/// \pre `query` finite with min_mm <= max_mm on each axis.
/// \detail Without a grid: every index 0 .. size() - 1. With one: every static index whose grid
///   box meets `query` (structureGridCandidates, closed faces), then every extra index. Every
///   solid whose bounding sphere meets `query` is visited, since a grid box contains its solid's
///   bounding sphere. `visit` may call other queries (no shared scratch).
template <typename Visit>
void forEachSolidCandidate(SolidSet const& solids, StructureBox const& query, Visit&& visit) {
    StructureGrid const* const grid = solids.grid();
    if (grid == nullptr) {
        for (std::size_t i = 0; i < solids.size(); ++i) visit(i);
        return;
    }
    std::vector<std::uint32_t> candidates;
    structureGridCandidates(*grid, query, &candidates);
    for (std::uint32_t const i : candidates) visit(static_cast<std::size_t>(i));
    for (std::size_t i = solids.staticCount(); i < solids.size(); ++i) visit(i);
}

}  // namespace unbound
