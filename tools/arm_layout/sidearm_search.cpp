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
enum class Field : U8 { k_pivot_back, k_pivot_below, k_rest_angle };

/// \brief One move: the field and its step (mm, or degrees for the angle).
struct Move {
    Field field;
    I32 step;
};

constexpr std::array<Move, 16> k_moves{{{Field::k_pivot_back, -5},
                                        {Field::k_pivot_back, 5},
                                        {Field::k_pivot_back, -10},
                                        {Field::k_pivot_back, 10},
                                        {Field::k_pivot_back, -20},
                                        {Field::k_pivot_back, 20},
                                        {Field::k_pivot_below, -5},
                                        {Field::k_pivot_below, 5},
                                        {Field::k_pivot_below, -10},
                                        {Field::k_pivot_below, 10},
                                        {Field::k_pivot_below, -20},
                                        {Field::k_pivot_below, 20},
                                        {Field::k_rest_angle, -5},
                                        {Field::k_rest_angle, 5},
                                        {Field::k_rest_angle, -15},
                                        {Field::k_rest_angle, 15}}};

/// \brief `h` with `move` applied.
SidearmHarness moved(SidearmHarness h, Move const& move) {
    switch (move.field) {
        case Field::k_pivot_back:
            h.pivot_back = h.pivot_back + (move.step * mm);
            break;
        case Field::k_pivot_below:
            h.pivot_below = h.pivot_below + (move.step * mm);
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
        std::abs(h.pivot_back.numerical_value_in(mm) - start.pivot_back.numerical_value_in(mm)) +
        std::abs(h.pivot_below.numerical_value_in(mm) - start.pivot_below.numerical_value_in(mm));
    return {sidearmAssertedCount(table, h, type), distance};
}

}  // namespace

SidearmHarness sidearmSearchStart(suit::SuitType type) {
    BodyProportions const& p = suitGeometry(type).body_proportions;
    auto const round5 = [](double v) { return static_cast<I32>(std::lround(v / 5.0) * 5); };
    I32 const back = round5(static_cast<double>(p.forearm_length.numerical_value_in(mm)) / 2.0);
    I32 const below = round5(static_cast<double>(p.forearm_radius.start.numerical_value_in(mm) +
                                                 p.forearm_radius.end.numerical_value_in(mm)) /
                             2.0);
    return SidearmHarness{
        .pivot_back = back * mm, .pivot_below = below * mm, .rest_angle = 180 * deg};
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
