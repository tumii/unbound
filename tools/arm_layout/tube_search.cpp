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

/// \brief The anchors the search moves, in sweep order.
std::vector<FrameOffsetMm*> anchorsOf(TubeSuitRow& row) {
    std::vector<FrameOffsetMm*> anchors{&row.hand_over.anchor, &row.take_over.anchor};
    for (std::optional<TubeSlotRow>& slot : row.slots) {
        if (slot.has_value()) anchors.push_back(&slot->swing.anchor);
    }
    return anchors;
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
        TubeSwitchKeys const keys = tubeSwitchKeysOf(row, slot);
        std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
        double length = 0.0;
        for (weapon::WeaponType const gun : guns) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout.has_value()) continue;
            TubePathMeasure const m = measureTubePaths(*layout, keys, sample_mm);
            double const margin = k_tube_search_margin_mm;
            score +=
                1000.0 * (std::max(0.0, margin - m.body_mm) + std::max(0.0, margin - m.main_mm) +
                          std::max(0.0, m.right_reach_mm) + std::max(0.0, m.left_reach_mm));
            score += 100.0 * std::max(0.0, margin - m.waist_mm);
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
            std::size_t const count = anchorsOf(best).size();
            for (std::size_t a = 0; a < count && elapsed() < budget_s; ++a) {
                for (std::size_t c = 0; c < 3 && elapsed() < budget_s; ++c) {
                    for (int const sign : {1, -1}) {
                        TubeSuitRow candidate = best;
                        coordinate(*anchorsOf(candidate)[a], c) += sign * step * mm;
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
    char buffer[512];
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!row.slots[s].has_value()) continue;
        auto const slot = static_cast<StowSlot>(s);
        TubeSwitchKeys const keys = tubeSwitchKeysOf(row, slot);
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout.has_value()) continue;
            TubePathMeasure const m = measureTubePaths(*layout, keys, k_tube_report_mm);
            std::string_view const name = weapon::describe(gun).name;
            std::snprintf(
                buffer, sizeof(buffer),
                "%s %-20.*s body %7.1f (%-8.*s %s %5.1f ms) main %7.1f (%s %5.1f ms) waist "
                "%7.1f (%s %5.1f ms) reach R %6.1f L %6.1f legs in %4.0f/%4.0f out "
                "%4.0f/%4.0f/%4.0f stretch %.2f",
                slot == StowSlot::k_small ? "small " : "medium", static_cast<int>(name.size()),
                name.data(), m.body_mm, static_cast<int>(partName(suit, m.body_part).size()),
                partName(suit, m.body_part).data(), m.body_incoming ? "in " : "out", m.body_ms,
                m.main_mm, m.main_incoming ? "in " : "out", m.main_ms, m.waist_mm,
                m.waist_incoming ? "in " : "out", m.waist_ms, m.right_reach_mm, m.left_reach_mm,
                m.incoming_length_mm[0], m.incoming_length_mm[1], m.outgoing_length_mm[0],
                m.outgoing_length_mm[1], m.outgoing_length_mm[2], tubeMaxStretch(*layout));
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
        text += "TubeSlotRow{.stow = " + keyText(slot.stow) + ", .swing = " + keyText(slot.swing) +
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
