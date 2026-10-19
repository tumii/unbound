#include "tools/arm_layout/sidearm_search.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <utility>

#include "src/unbound/animation/sidearm_model.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

/// \brief Which field of the harness a move changes.
enum class Field : U8 { k_pivot_forward, k_pivot_up, k_rest_angle };

/// \brief One move: the field and its step (mm, or degrees for the angle).
struct Move {
    Field field;
    I32 step;
};

constexpr std::array<Move, 16> k_moves{{{Field::k_pivot_forward, -5},
                                        {Field::k_pivot_forward, 5},
                                        {Field::k_pivot_forward, -10},
                                        {Field::k_pivot_forward, 10},
                                        {Field::k_pivot_forward, -20},
                                        {Field::k_pivot_forward, 20},
                                        {Field::k_pivot_up, -5},
                                        {Field::k_pivot_up, 5},
                                        {Field::k_pivot_up, -10},
                                        {Field::k_pivot_up, 10},
                                        {Field::k_pivot_up, -20},
                                        {Field::k_pivot_up, 20},
                                        {Field::k_rest_angle, -5},
                                        {Field::k_rest_angle, 5},
                                        {Field::k_rest_angle, -15},
                                        {Field::k_rest_angle, 15}}};

/// \brief `h` with `move` applied.
SidearmHarness moved(SidearmHarness h, Move const& move) {
    switch (move.field) {
        case Field::k_pivot_forward:
            h.pivot_forward = h.pivot_forward + (move.step * mm);
            break;
        case Field::k_pivot_up:
            h.pivot_up = h.pivot_up + (move.step * mm);
            break;
        case Field::k_rest_angle:
            h.rest_angle = h.rest_angle + (move.step * deg);
            break;
    }
    return h;
}

/// \brief The objective of `h`: its asserted count and its distance from the start.
std::pair<std::size_t, I32> score(JointLimitTable const& table, SidearmHarness const& h,
                                  SidearmHarness const& start, suit::SuitType type) {
    I32 const distance =
        std::abs(h.rest_angle.numerical_value_in(deg) - 180) +
        std::abs(h.pivot_forward.numerical_value_in(mm) + 20) +
        std::abs(h.pivot_up.numerical_value_in(mm) - start.pivot_up.numerical_value_in(mm));
    return {sidearmAssertedCount(table, h, type), distance};
}

}  // namespace

SidearmHarness sidearmSearchStart(suit::SuitType type) {
    I32 const end = suitGeometry(type).body_proportions.forearm_radius.end.numerical_value_in(mm);
    auto const up = static_cast<I32>(std::lround(static_cast<double>(end + 10) / 5.0) * 5);
    return SidearmHarness{.pivot_forward = -20 * mm, .pivot_up = up * mm, .rest_angle = 180 * deg};
}

std::size_t sidearmAssertedCount(JointLimitTable const& table, SidearmHarness const& harness,
                                 suit::SuitType type) {
    std::size_t count = 0;
    for (SidearmViolation const& v : sidearmViolations(table, harness, type)) {
        if (sidearmViolationAsserted(v)) ++count;
    }
    return count;
}

SidearmSearchResult searchSidearmHarness(suit::SuitType type, JointLimitTable const& table) {
    SidearmHarness const start = sidearmSearchStart(type);
    SidearmHarness current = start;
    std::pair<std::size_t, I32> current_score = score(table, current, start, type);
    while (true) {
        bool found = false;
        SidearmHarness best = current;
        std::pair<std::size_t, I32> best_score = current_score;
        for (Move const& move : k_moves) {
            SidearmHarness const candidate = moved(current, move);
            if (!sidearmHarnessAdmissible(candidate)) continue;
            std::pair<std::size_t, I32> const candidate_score =
                score(table, candidate, start, type);
            if (candidate_score < best_score) {
                best = candidate;
                best_score = candidate_score;
                found = true;
            }
        }
        if (!found) break;
        current = best;
        current_score = best_score;
    }
    return SidearmSearchResult{.harness = current, .violations = current_score.first};
}

}  // namespace unbound::tools
