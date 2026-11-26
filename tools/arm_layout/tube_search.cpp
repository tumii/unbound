#include "tools/arm_layout/tube_search.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/render/thruster_trunk.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::tools {
namespace {

/// \brief `v` in whole mm.
int mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief `d` as `{r, f, u}` text.
std::string directionText(DirectionMilli d) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "{%d, %d, %d}", d.right, d.forward, d.up);
    return buffer;
}

/// \brief `o` as a designated `FrameOffsetMm` initialiser.
std::string offsetText(FrameOffsetMm o) {
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "{.right = %d * mm, .forward = %d * mm, .up = %d * mm}",
                  mmOf(o.right), mmOf(o.forward), mmOf(o.up));
    return buffer;
}

/// \brief `key` as a designated `GunKey` initialiser.
std::string keyText(GunKey const& key) {
    return "{.anchor = " + offsetText(key.anchor) + ", .forward = " + directionText(key.forward) +
           ", .up = " + directionText(key.up) + "}";
}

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

/// \brief Coordinate `c` (0 right, 1 forward, 2 up) of `o`.
MilliMeterI32& coordinate(FrameOffsetMm& o, std::size_t c) {
    return c == 0 ? o.right : c == 1 ? o.forward : o.up;
}

/// \brief The rest trunks of `suit` as sphere obstacles.
std::vector<TubeObstacleSphere> restTrunkSpheres(suit::SuitType suit) {
    return render::trunkObstacles(render::restThrusterTrunks(suit));
}

}  // namespace

double TubeSlotScore::total() const {
    return k_tube_hard_weight * hard + k_tube_soft_weight * soft + k_tube_comfort_weight * comfort +
           length;
}

TubeSlotScore tubeSlotScore(suit::SuitType suit, StowSlot slot, TubeSuitRow const& row,
                            double sample_mm, std::span<TubeObstacleSphere const> trunks) {
    TubeSlotScore score{.hard = 0.0, .soft = 0.0, .comfort = 0.0, .length = 0.0};
    std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
    double const margin = k_tube_search_margin_mm;
    for (weapon::WeaponType const gun : guns) {
        std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
        if (!layout.has_value()) continue;
        TubeSwitchKeys const keys = tubeSwitchKeysOf(row, suit, slot, gun);
        TubePathMeasure const m = measureTubePaths(*layout, keys, sample_mm, trunks);
        TubeRightArmClearance const arm = measureTubeRightArm(*layout, keys, sample_mm);
        LiftArmClearance const lift = measureLiftArmClearance(*layout, keys);
        double const swing_excess =
            static_cast<double>(
                (keys.stow.anchor.right - keys.swing.anchor.right).numerical_value_in(mm)) +
            1.0;
        score.hard +=
            std::max(0.0, -m.body_mm) + std::max(0.0, m.right_reach_mm) +
            std::max(0.0, m.left_reach_mm) + std::max(0.0, m.held_step_mm - k_tube_search_step_mm) +
            std::max(0.0, margin - arm.upper_arm_mm) + std::max(0.0, margin - arm.forearm_mm) +
            std::max(0.0, lift.inside_ms - k_switch_lift_inside_max_ms) +
            std::max(0.0, -lift.return_mm) + std::max(0.0, swing_excess);
        for (double const c : {m.main_mm, m.waist_mm, m.extra_mm, m.stowed_gun_mm}) {
            score.soft += std::max(0.0, margin - c);
            score.comfort += std::max(0.0, k_tube_comfort_mm - c);
        }
        for (double const leg : m.incoming_length_mm) score.length += leg;
        for (double const leg : m.outgoing_length_mm) score.length += leg;
    }
    if (!guns.empty()) score.length /= static_cast<double>(guns.size());
    return score;
}

double tubeRowScore(suit::SuitType suit, TubeSuitRow const& row, double sample_mm) {
    std::vector<TubeObstacleSphere> const trunks = restTrunkSpheres(suit);
    double score = 0.0;
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!row.slots[s].has_value()) continue;
        score += tubeSlotScore(suit, static_cast<StowSlot>(s), row, sample_mm, trunks).total();
    }
    return score;
}

TubeSearchResult refineTubeSlot(suit::SuitType suit, StowSlot slot, TubeSuitRow const& seed,
                                double budget_s) {
    auto const start = std::chrono::steady_clock::now();
    auto const elapsed = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };
    std::vector<TubeObstacleSphere> const trunks = restTrunkSpheres(suit);
    auto const index = static_cast<std::size_t>(slot);
    TubeSuitRow best = seed;
    double best_score = tubeSlotScore(suit, slot, best, k_tube_search_sample_mm, trunks).total();
    std::size_t evaluations = 1;
    bool budget_hit = false;
    auto const try_candidate = [&](TubeSuitRow const& candidate) {
        if (budget_hit || elapsed() >= budget_s) {
            budget_hit = true;
            return false;
        }
        double const score =
            tubeSlotScore(suit, slot, candidate, k_tube_search_sample_mm, trunks).total();
        ++evaluations;
        if (score < best_score) {
            best = candidate;
            best_score = score;
            return true;
        }
        return false;
    };
    FrameOffsetMm const origin = seed.slots[index]->swing.anchor;
    for (int dr = -k_tube_grid_reach_mm; dr <= k_tube_grid_reach_mm; dr += k_tube_grid_step_mm) {
        for (int df = -k_tube_grid_reach_mm; df <= k_tube_grid_reach_mm;
             df += k_tube_grid_step_mm) {
            for (int du = -k_tube_grid_reach_mm; du <= k_tube_grid_reach_mm;
                 du += k_tube_grid_step_mm) {
                if (dr == 0 && df == 0 && du == 0) continue;
                TubeSuitRow candidate = seed;
                FrameOffsetMm& anchor = candidate.slots[index]->swing.anchor;
                anchor.right = origin.right + dr * mm;
                anchor.forward = origin.forward + df * mm;
                anchor.up = origin.up + du * mm;
                try_candidate(candidate);
            }
        }
    }
    for (int const step : k_tube_descent_steps_mm) {
        bool improved = true;
        while (improved && !budget_hit) {
            improved = false;
            for (std::size_t c = 0; c < 3 && !budget_hit; ++c) {
                for (int const sign : {1, -1}) {
                    TubeSuitRow candidate = best;
                    coordinate(candidate.slots[index]->swing.anchor, c) += sign * step * mm;
                    if (try_candidate(candidate)) {
                        improved = true;
                        break;
                    }
                }
            }
        }
    }
    return TubeSearchResult{.row = best,
                            .score = best_score,
                            .seconds = elapsed(),
                            .evaluations = evaluations,
                            .budget_hit = budget_hit};
}

TubeSearchResult refineTubeRow(suit::SuitType suit, TubeSuitRow const& seed, double budget_s) {
    TubeSuitRow merged = seed;
    double seconds = 0.0;
    std::size_t evaluations = 0;
    bool budget_hit = false;
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!seed.slots[s].has_value()) continue;
        TubeSearchResult const result =
            refineTubeSlot(suit, static_cast<StowSlot>(s), seed, budget_s);
        merged.slots[s]->swing.anchor = result.row.slots[s]->swing.anchor;
        seconds += result.seconds;
        evaluations += result.evaluations;
        budget_hit = budget_hit || result.budget_hit;
    }
    return TubeSearchResult{.row = merged,
                            .score = tubeRowScore(suit, merged, k_tube_search_sample_mm),
                            .seconds = seconds,
                            .evaluations = evaluations,
                            .budget_hit = budget_hit};
}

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

std::string tubeRowText(TubeSuitRow const& row) {
    std::string text = "{.slots = {{";
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (s > 0) text += ", ";
        if (!row.slots[s].has_value()) {
            text += "std::nullopt";
            continue;
        }
        TubeSlotRow const& slot = *row.slots[s];
        TubeArmGeometry const& tube = slot.right_tube;
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%d * mm", mmOf(tube.radius));
        char stow_right[64];
        std::snprintf(stow_right, sizeof(stow_right), "%d * mm", mmOf(slot.stow_right));
        text += "TubeSlotRow{.swing = " + keyText(slot.swing) + ", .stow_right = " + stow_right +
                ", .right_tube = {.base = " + offsetText(tube.base) +
                ", .base_tangent = " + directionText(tube.base_tangent) + ", .radius = " + buffer +
                ", .base_flatten = " + std::to_string(tube.base_flatten) +
                ", .rest_end = " + offsetText(tube.rest_end) + "}}";
    }
    text += "}}, .hand_over = " + keyText(row.hand_over) +
            ", .take_over = " + keyText(row.take_over) + "},";
    return text;
}

}  // namespace unbound::tools
