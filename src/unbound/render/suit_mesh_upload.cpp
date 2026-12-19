/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_mesh_upload.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/core_beard.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/flag_mesh.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"

namespace unbound::render {

SuitMeshUpload buildSuitMeshUpload(render::MeshQuality quality) {
    SuitMeshUpload upload;
    render::SuitMeshTable& first = upload.tables[0];
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < render::k_faction_count; ++f) {
            render::SuitMeshTable& table = upload.tables[f];
            render::SuitMeshStyle const style =
                render::factionStyle(static_cast<render::Faction>(f)).mesh;
            std::size_t twin = 0;
            while (render::factionStyle(static_cast<render::Faction>(twin)).mesh != style) ++twin;
            if (twin != f) {
                table.base_mesh[s] = upload.tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.tables[twin].shell_mesh[s];
                table.optics_mesh[s] = upload.tables[twin].optics_mesh[s];
                continue;
            }
            std::array<render3d::SuitPartMeshes, k_body_part_max> parts =
                render3d::buildSuitMeshes(suit, style, quality);
            for (std::size_t i = 0; i < parts.size(); ++i) {
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].armor.vertices.empty()) continue;
                table.armor_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].armor));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].shell.vertices.empty()) continue;
                table.shell_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].shell));
            }
            render3d::EntityMeshData optics =
                render3d::buildHelmetStyleMeshes(suit, style.helmet, quality).optics;
            if (!optics.vertices.empty()) {
                table.optics_mesh[s] = upload.meshes.size();
                upload.meshes.push_back(std::move(optics));
            }
            if (style.helmet == render::HelmetStyle::k_twin_domes) {
                static_cast<void>(render::coreBeardStrands(suit, 0.0));
            }
        }
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            first.hand_mesh[s][p] = upload.meshes.size();
            upload.meshes.push_back(render3d::buildHandPartMesh(suit, static_cast<HandPart>(p)));
        }
        render3d::ArmMeshSet arm = render3d::armMeshSet(suit, quality);
        for (render3d::ArmSegmentMesh& segment : arm.segments) {
            first.arm[s].segments.emplace_back(segment.length_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(segment.mesh));
        }
        for (render3d::ArmBallMesh& ball : arm.balls) {
            first.arm[s].balls.emplace_back(ball.radius_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(ball.mesh));
        }
        for (render3d::ArmBlockMesh& block : arm.blocks) {
            first.arm[s].blocks.emplace_back(block.half_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(block.mesh));
        }
        std::array<render3d::EntityMeshData, k_body_part_max> mannequin =
            render3d::buildMannequinMeshes(suit);
        for (std::size_t i = 0; i < mannequin.size(); ++i) {
            first.mannequin_mesh[s][i] = upload.meshes.size();
            upload.meshes.push_back(std::move(mannequin[i]));
        }
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            first.clearance[s][n] =
                buildThrusterClearance(suit, n, render::k_thruster_flame_length_mm * mm);
        }
        first.pod_mesh[s] = upload.meshes.size();
        upload.meshes.push_back(render3d::buildThrusterOrb(
            static_cast<float>(suitThrusters(suit).front().radius.numerical_value_in(mm)),
            quality));
    }
    for (std::size_t f = 0; f < render::k_faction_count; ++f) {
        render::SuitMeshTable& table = upload.tables[f];
        table.hand_mesh = first.hand_mesh;
        table.mannequin_mesh = first.mannequin_mesh;
        table.pod_mesh = first.pod_mesh;
        table.clearance = first.clearance;
        table.arm = first.arm;
        table.faction = static_cast<render::Faction>(f);
    }
    upload.female_tables = upload.tables;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < render::k_faction_count; ++f) {
            render::SuitMeshStyle const style =
                render::factionStyle(static_cast<render::Faction>(f)).mesh;
            std::size_t twin = 0;
            while (render::factionStyle(static_cast<render::Faction>(twin)).mesh != style) ++twin;
            render::SuitMeshTable& table = upload.female_tables[f];
            if (twin != f) {
                table.base_mesh[s] = upload.female_tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.female_tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.female_tables[twin].shell_mesh[s];
                continue;
            }
            std::span<BodyPart const> const body = suitCoreBody(suit);
            std::array<render3d::SuitPartMeshes, k_body_part_max> parts = render3d::buildSuitMeshes(
                suit, Gender::k_female, style, quality, render3d::SuitPackBuild::k_skipped);
            for (std::size_t i = 0; i < body.size() && i < parts.size(); ++i) {
                if (body[i].kind == BodyPartKind::k_backpack) continue;
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
                if (!parts[i].armor.vertices.empty()) {
                    table.armor_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].armor));
                }
                if (!parts[i].shell.vertices.empty()) {
                    table.shell_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].shell));
                }
            }
        }
        std::array<render3d::EntityMeshData, k_body_part_max> mannequin =
            render3d::buildMannequinMeshes(suit, Gender::k_female);
        for (std::size_t i = 0; i < mannequin.size(); ++i) {
            for (render::SuitMeshTable& table : upload.female_tables) {
                table.mannequin_mesh[s][i] = upload.meshes.size();
            }
            upload.meshes.push_back(std::move(mannequin[i]));
        }
    }
    for (std::size_t f = 0; f < render::k_faction_count; ++f) {
        upload.flag_mesh[f] = upload.meshes.size();
        upload.meshes.push_back(render3d::buildFlagMesh(static_cast<render::Faction>(f), quality));
    }
    return upload;
}

}  // namespace unbound::render
