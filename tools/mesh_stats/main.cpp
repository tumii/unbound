/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "tools/mesh_stats/mesh_stats.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"

// mesh_stats [--faction merc|core|deep] [--suit light|medium|heavy] [--quality high|ultra]: prints
// the triangle and vertex table of the generated suit meshes to stdout and the build time of each
// combination to stderr. Without a flag every faction and every suit at quality high.

namespace {

using unbound::render::Faction;
using unbound::render::MeshQuality;
using unbound::suit::SuitType;

/// \brief The faction named `token` ("merc", "core", "deep"), nullopt otherwise.
std::optional<Faction> factionFromToken(std::string_view token) {
    if (token == "merc") return Faction::k_merc;
    if (token == "core") return Faction::k_core;
    if (token == "deep") return Faction::k_deep;
    return std::nullopt;
}

/// \brief The suit whose `suit::describe(suit).name` is `token` ("light", "medium", "heavy"),
///   nullopt otherwise.
std::optional<SuitType> suitFromToken(std::string_view token) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(SuitType::k_count); ++i) {
        auto const suit = static_cast<SuitType>(i);
        if (unbound::suit::describe(suit).name == token) return suit;
    }
    return std::nullopt;
}

}  // namespace

/// \brief Parses the flags, counts every selected combination and prints the table.
/// \detail An unknown flag, a flag without a value or an unknown value prints one line to stderr
///   and returns 2.
int main(int argc, char** argv) {
    std::vector<Faction> factions{Faction::k_merc, Faction::k_core, Faction::k_deep};
    std::vector<SuitType> suits{SuitType::k_light, SuitType::k_medium, SuitType::k_heavy};
    MeshQuality quality = MeshQuality::k_high;
    for (int i = 1; i < argc; i += 2) {
        std::string_view const flag = argv[i];
        if (i + 1 >= argc) {
            std::fprintf(stderr, "mesh_stats: %s needs a value\n", argv[i]);
            return 2;
        }
        std::string_view const value = argv[i + 1];
        if (flag == "--faction") {
            std::optional<Faction> const faction = factionFromToken(value);
            if (!faction) {
                std::fprintf(stderr, "mesh_stats: unknown --faction '%s'\n", argv[i + 1]);
                return 2;
            }
            factions = {*faction};
        } else if (flag == "--suit") {
            std::optional<SuitType> const suit = suitFromToken(value);
            if (!suit) {
                std::fprintf(stderr, "mesh_stats: unknown --suit '%s'\n", argv[i + 1]);
                return 2;
            }
            suits = {*suit};
        } else if (flag == "--quality") {
            std::optional<MeshQuality> const parsed = unbound::render::meshQualityFromToken(value);
            if (!parsed) {
                std::fprintf(stderr, "mesh_stats: unknown --quality '%s'\n", argv[i + 1]);
                return 2;
            }
            quality = *parsed;
        } else {
            std::fprintf(stderr, "mesh_stats: unknown flag '%s'\n", argv[i]);
            return 2;
        }
    }
    std::vector<unbound::mesh_stats::SuitMeshStats> stats;
    for (Faction const faction : factions) {
        for (SuitType const suit : suits) {
            auto const start = std::chrono::steady_clock::now();
            stats.push_back(unbound::mesh_stats::suitMeshStats(suit, faction, quality));
            auto const ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - start)
                                .count();
            std::string_view const faction_name = unbound::mesh_stats::factionName(faction);
            std::string_view const suit_name = unbound::suit::describe(suit).name;
            std::fprintf(stderr, "# %.*s %.*s %lld ms\n", static_cast<int>(faction_name.size()),
                         faction_name.data(), static_cast<int>(suit_name.size()), suit_name.data(),
                         static_cast<long long>(ms));
        }
    }
    std::string const table = unbound::mesh_stats::meshStatsTsv(stats);
    std::fwrite(table.data(), 1, table.size(), stdout);
    return 0;
}
