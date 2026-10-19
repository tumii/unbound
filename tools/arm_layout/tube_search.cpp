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

/// \brief How many anchors the search moves in `row`: the hand-over and take-over anchors and one
///   swing anchor per slot the row has.
std::size_t anchorCount(TubeSuitRow const& row) {
    std::size_t count = 2;
    for (std::optional<TubeSlotRow> const& slot : row.slots) count += slot.has_value() ? 1 : 0;
    return count;
}

/// \brief Anchor `index` of `row` in sweep order (see `anchorCount`).
/// \pre `index < anchorCount(row)`.
FrameOffsetMm& anchorAt(TubeSuitRow& row, std::size_t index) {
    if (index == 0) return row.hand_over.anchor;
    if (index == 1) return row.take_over.anchor;
    std::size_t remaining = index - 2;
    for (std::optional<TubeSlotRow>& slot : row.slots) {
        if (!slot.has_value()) continue;
        if (remaining == 0) return slot->swing.anchor;
        --remaining;
    }
    return row.take_over.anchor;
}

/// \brief Coordinate `c` (0 right, 1 forward, 2 up) of `o`.
MilliMeterI32& coordinate(FrameOffsetMm& o, std::size_t c) {
    return c == 0 ? o.right : c == 1 ? o.forward : o.up;
}

}  // namespace

double tubeRowScore(suit::SuitType suit, TubeSuitRow const& row, double sample_mm) {
    double score = 0.0;
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!row.slots[s].has_value()) continue;
        auto const slot = static_cast<StowSlot>(s);
        std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
        double length = 0.0;
        for (weapon::WeaponType const gun : guns) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout.has_value()) continue;
            TubePathMeasure const m =
                measureTubePaths(*layout, tubeSwitchKeysOf(row, suit, slot, gun), sample_mm);
            double const margin = k_tube_search_margin_mm;
            score +=
                1000.0 * (std::max(0.0, margin - m.body_mm) + std::max(0.0, margin - m.main_mm) +
                          std::max(0.0, m.right_reach_mm) + std::max(0.0, m.left_reach_mm));
            score += 100.0 * std::max(0.0, margin - m.waist_mm);
            score += 1000.0 * std::max(0.0, m.held_step_mm - k_tube_search_step_mm);
            for (double const leg : m.incoming_length_mm) length += leg;
            for (double const leg : m.outgoing_length_mm) length += leg;
        }
        if (!guns.empty()) score += length / static_cast<double>(guns.size());
    }
    return score;
}

TubeSearchResult refineTubeRow(suit::SuitType suit, TubeSuitRow const& seed, double budget_s) {
    auto const start = std::chrono::steady_clock::now();
    auto const elapsed = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };
    TubeSuitRow best = seed;
    double best_score = tubeRowScore(suit, best, k_tube_search_sample_mm);
    std::size_t evaluations = 1;
    for (int step = k_tube_step_first_mm; step >= k_tube_step_last_mm; step /= 2) {
        bool improved = true;
        while (improved && elapsed() < budget_s) {
            improved = false;
            std::size_t const count = anchorCount(best);
            for (std::size_t a = 0; a < count && elapsed() < budget_s; ++a) {
                for (std::size_t c = 0; c < 3 && elapsed() < budget_s; ++c) {
                    for (int const sign : {1, -1}) {
                        TubeSuitRow candidate = best;
                        coordinate(anchorAt(candidate, a), c) += sign * step * mm;
                        double const score = tubeRowScore(suit, candidate, k_tube_search_sample_mm);
                        ++evaluations;
                        if (score < best_score) {
                            best = candidate;
                            best_score = score;
                            improved = true;
                            break;
                        }
                    }
                }
            }
        }
        if (elapsed() >= budget_s) break;
        if (step == 1) break;
    }
    return TubeSearchResult{
        .row = best, .score = best_score, .seconds = elapsed(), .evaluations = evaluations};
}

std::vector<std::string> tubeReport(suit::SuitType suit, TubeSuitRow const& row) {
    std::vector<std::string> lines;
    char buffer[768];
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!row.slots[s].has_value()) continue;
        auto const slot = static_cast<StowSlot>(s);
        std::vector<weapon::WeaponType> guns = tubeSlotGuns(suit, slot);
        guns.push_back(weapon::WeaponType::k_ball_launcher);
        for (weapon::WeaponType const gun : guns) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout.has_value()) continue;
            TubePathMeasure const m =
                measureTubePaths(*layout, tubeSwitchKeysOf(row, suit, slot, gun), k_tube_report_mm);
            TubeClearance const t = measureTubeClearance(*layout);
            std::string_view const name = weapon::describe(gun).name;
            std::snprintf(
                buffer, sizeof(buffer),
                "%s %-20.*s body %7.1f (%-8.*s %s %5.1f ms) main %7.1f (%s %5.1f ms) waist "
                "%7.1f (%s %5.1f ms) reach R %6.1f L %6.1f legs in %4.0f/%4.0f out "
                "%4.0f/%4.0f/%4.0f stretch %.2f step %.1f tubes in body %.1f main %.1f gun %.1f "
                "end %.1f out body %.1f main %.1f gun %.1f end %.1f",
                slot == StowSlot::k_small ? "small " : "medium", static_cast<int>(name.size()),
                name.data(), m.body_mm, static_cast<int>(partName(suit, m.body_part).size()),
                partName(suit, m.body_part).data(), m.body_incoming ? "in " : "out", m.body_ms,
                m.main_mm, m.main_incoming ? "in " : "out", m.main_ms, m.waist_mm,
                m.waist_incoming ? "in " : "out", m.waist_ms, m.right_reach_mm, m.left_reach_mm,
                m.incoming_length_mm[0], m.incoming_length_mm[1], m.outgoing_length_mm[0],
                m.outgoing_length_mm[1], m.outgoing_length_mm[2], tubeMaxStretch(*layout),
                m.held_step_mm, t.body_mm[0], t.main_mm[0], t.gun_mm[0], t.end_step_mm[0],
                t.body_mm[1], t.main_mm[1], t.gun_mm[1], t.end_step_mm[1]);
            lines.emplace_back(buffer);
            LiftArmClearance const lift =
                measureLiftArmClearance(*layout, tubeSwitchKeysOf(row, suit, slot, gun));
            std::snprintf(buffer, sizeof(buffer), "%s %-20.*s lift arm %.1f (%.0f ms, lift %.2f)",
                          slot == StowSlot::k_small ? "small " : "medium",
                          static_cast<int>(name.size()), name.data(), lift.mm, lift.ms, lift.lift);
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
