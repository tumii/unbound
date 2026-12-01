/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/mesh_stats/mesh_stats.hpp"

#include <array>
#include <span>

#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::mesh_stats {

namespace {

/// \brief `a` plus `b`, field by field.
MeshCount add(MeshCount const& a, MeshCount const& b) {
    return {a.triangles + b.triangles, a.vertices + b.vertices};
}

/// \brief "center", "left" or "right" for `side`.
std::string_view sideName(BodySide side) {
    switch (side) {
        case BodySide::k_left:
            return "left";
        case BodySide::k_right:
            return "right";
        case BodySide::k_center:
            break;
    }
    return "center";
}

/// \brief Appends one tab-separated line of the table to `out`.
void appendLine(std::string& out, std::string_view faction, std::string_view suit,
                std::string_view part, std::string_view side,
                std::array<std::size_t, 5> const& numbers) {
    out += faction;
    out += '\t';
    out += suit;
    out += '\t';
    out += part;
    out += '\t';
    out += side;
    for (std::size_t const number : numbers) {
        out += '\t';
        out += std::to_string(number);
    }
    out += '\n';
}

}  // namespace

MeshCount countMesh(render3d::EntityMeshData const& mesh) {
    return {mesh.indices.size() / 3, mesh.vertices.size()};
}

SuitMeshStats suitMeshStats(suit::SuitType suit, render::Faction faction,
                            render::MeshQuality quality) {
    render::SuitMeshStyle const& style = render::factionStyle(faction).mesh;
    std::array<render3d::SuitPartMeshes, k_body_part_max> const meshes =
        render3d::buildSuitMeshes(suit, style, quality);
    std::span<BodyPart const> const body = suitBody(suit);
    SuitMeshStats stats{.faction = faction, .suit = suit, .parts = {}, .optics = {}, .total = {}};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        PartRow const row{.kind = body[i].kind,
                          .side = body[i].side,
                          .base = countMesh(meshes[i].base),
                          .armor = countMesh(meshes[i].armor),
                          .shell = countMesh(meshes[i].shell)};
        if (row.base.triangles + row.armor.triangles + row.shell.triangles == 0) continue;
        stats.parts.push_back(row);
        stats.total = add(add(add(stats.total, row.base), row.armor), row.shell);
    }
    stats.optics = countMesh(render3d::buildHelmetStyleMeshes(suit, style.helmet, quality).optics);
    stats.total = add(stats.total, stats.optics);
    return stats;
}

std::string_view factionName(render::Faction faction) {
    switch (faction) {
        case render::Faction::k_core:
            return "core";
        case render::Faction::k_deep:
            return "deep";
        case render::Faction::k_merc:
            break;
    }
    return "merc";
}

std::string_view bodyPartKindName(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_head:
            return "head";
        case BodyPartKind::k_jaw:
            return "jaw";
        case BodyPartKind::k_neck:
            return "neck";
        case BodyPartKind::k_yoke:
            return "yoke";
        case BodyPartKind::k_chest:
            return "chest";
        case BodyPartKind::k_abdomen:
            return "abdomen";
        case BodyPartKind::k_pelvis:
            return "pelvis";
        case BodyPartKind::k_backpack:
            return "backpack";
        case BodyPartKind::k_shoulder_joint:
            return "shoulder_joint";
        case BodyPartKind::k_upper_arm:
            return "upper_arm";
        case BodyPartKind::k_elbow_joint:
            return "elbow_joint";
        case BodyPartKind::k_forearm:
            return "forearm";
        case BodyPartKind::k_hand:
            return "hand";
        case BodyPartKind::k_hip_joint:
            return "hip_joint";
        case BodyPartKind::k_thigh:
            return "thigh";
        case BodyPartKind::k_knee_joint:
            return "knee_joint";
        case BodyPartKind::k_shin:
            return "shin";
        case BodyPartKind::k_ankle_joint:
            return "ankle_joint";
        case BodyPartKind::k_foot:
            return "foot";
    }
    return "head";
}

std::string meshStatsTsv(std::span<SuitMeshStats const> stats) {
    std::string out = "faction\tsuit\tpart\tside\tbase_tris\tarmor_tris\tshell_tris\ttris\tverts\n";
    for (SuitMeshStats const& entry : stats) {
        std::string_view const faction = factionName(entry.faction);
        std::string_view const suit_name = suit::describe(entry.suit).name;
        std::array<std::size_t, 5> sums{};
        auto const line = [&](std::string_view part, std::string_view side,
                              std::array<std::size_t, 5> const& numbers) {
            appendLine(out, faction, suit_name, part, side, numbers);
            for (std::size_t column = 0; column < sums.size(); ++column) {
                sums[column] += numbers[column];
            }
        };
        for (PartRow const& row : entry.parts) {
            line(bodyPartKindName(row.kind), sideName(row.side),
                 {row.base.triangles, row.armor.triangles, row.shell.triangles,
                  row.base.triangles + row.armor.triangles + row.shell.triangles,
                  row.base.vertices + row.armor.vertices + row.shell.vertices});
        }
        line("optics", "-",
             {entry.optics.triangles, 0, 0, entry.optics.triangles, entry.optics.vertices});
        appendLine(out, faction, suit_name, "total", "-", sums);
    }
    return out;
}

}  // namespace unbound::mesh_stats
