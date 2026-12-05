/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/arm_layout/tube_search.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/render/thruster_trunk.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::tools {
namespace {

/// \brief The name of the core body part `index` of `suit`.
std::string_view partName(suit::SuitType suit, std::size_t index) {
    static constexpr std::array<std::string_view, 19> k_names{
        "head",  "jaw",      "neck",      "yoke",  "chest",   "abdomen", "pelvis",
        "pack",  "shoulder", "upper_arm", "elbow", "forearm", "hand",    "hip",
        "thigh", "knee",     "shin",      "ankle", "foot"};
    std::span<BodyPart const> const body = suitCoreBody(suit);
    if (index >= body.size()) return "?";
    auto const kind = static_cast<std::size_t>(body[index].kind);
    return kind < k_names.size() ? k_names[kind] : "?";
}

}  // namespace

std::vector<std::string> tubeReport(suit::SuitType suit, TubeSuitRow const& row) {
    std::vector<std::string> lines;
    char buffer[1024];
    std::vector<render::RestTrunk> const trunks = render::restThrusterTrunks(suit);
    std::vector<TubeObstacleSphere> const spheres = render::trunkObstacles(trunks);
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!row.slots[s].has_value()) continue;
        auto const slot = static_cast<StowSlot>(s);
        std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
        for (weapon::WeaponType const gun : guns) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout.has_value()) continue;
            TubePathMeasure const m = measureTubePaths(
                *layout, tubeSwitchKeysOf(row, suit, slot, gun), k_tube_report_mm, spheres);
            TubeClearance const t = measureTubeClearance(*layout, spheres);
            std::string_view const name = weapon::describe(gun).name;
            std::snprintf(
                buffer, sizeof(buffer),
                "%s %-20.*s body %7.1f (%-8.*s %s %5.1f ms) main %7.1f (%s %5.1f ms) waist "
                "%7.1f (%s %5.1f ms) trunk %7.1f (%s %5.1f ms) stowed %7.1f (%s %5.1f ms) shares "
                "%zu "
                "reach R %6.1f L %6.1f legs in %4.0f/%4.0f out "
                "%4.0f/%4.0f/%4.0f stretch %.2f step %.1f tubes in body %.1f main %.1f gun %.1f "
                "trunk %.1f end %.1f out body %.1f main %.1f gun %.1f trunk %.1f end %.1f stow "
                "trunk %.1f rest trunk %.1f",
                slot == StowSlot::k_small ? "small " : "medium", static_cast<int>(name.size()),
                name.data(), m.body_mm, static_cast<int>(partName(suit, m.body_part).size()),
                partName(suit, m.body_part).data(), m.body_incoming ? "in " : "out", m.body_ms,
                m.main_mm, m.main_incoming ? "in " : "out", m.main_ms, m.waist_mm,
                m.waist_incoming ? "in " : "out", m.waist_ms, m.extra_mm,
                m.extra_incoming ? "in " : "out", m.extra_ms, m.stowed_gun_mm,
                m.stowed_gun_incoming ? "in " : "out", m.stowed_gun_ms, m.share_count,
                m.right_reach_mm, m.left_reach_mm, m.incoming_length_mm[0], m.incoming_length_mm[1],
                m.outgoing_length_mm[0], m.outgoing_length_mm[1], m.outgoing_length_mm[2],
                tubeMaxStretch(*layout), m.held_step_mm, t.body_mm[0], t.main_mm[0], t.gun_mm[0],
                t.extra_mm[0], t.end_step_mm[0], t.body_mm[1], t.main_mm[1], t.gun_mm[1],
                t.extra_mm[1], t.end_step_mm[1], t.stow_extra_mm, t.rest_extra_mm);
            lines.emplace_back(buffer);
            LiftArmClearance const lift =
                measureLiftArmClearance(*layout, tubeSwitchKeysOf(row, suit, slot, gun));
            TubeRightArmClearance const arm = measureTubeRightArm(
                *layout, tubeSwitchKeysOf(row, suit, slot, gun), k_tube_report_mm);
            std::snprintf(
                buffer, sizeof(buffer),
                "%s %-20.*s lift arm inside %.0f ms, return %.1f mm, right arm upper %.1f (%s "
                "%5.1f ms) forearm %.1f (%s %5.1f ms)",
                slot == StowSlot::k_small ? "small " : "medium", static_cast<int>(name.size()),
                name.data(), lift.inside_ms, lift.return_mm, arm.upper_arm_mm,
                arm.upper_arm_incoming ? "in " : "out", arm.upper_arm_ms, arm.forearm_mm,
                arm.forearm_incoming ? "in " : "out", arm.forearm_ms);
            lines.emplace_back(buffer);
        }
    }
    return lines;
}

}  // namespace unbound::tools
