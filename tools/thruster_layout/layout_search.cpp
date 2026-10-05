#include "tools/thruster_layout/layout_search.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <tuple>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::tools {

namespace {

/// \brief One placement in `ThrusterLayout`'s order.
using Twin = ThrusterPlacement;

/// \brief A twin of role `role` at `(right, forward, up)` mm.
constexpr Twin twinAt(ThrusterRole role, I32 right, I32 forward, I32 up) {
    return {.role = role, .center = {.right = right * mm, .forward = forward * mm, .up = up * mm}};
}

/// \brief The first-pass layouts of PLAN-thruster-orbs, indexed by `SuitType`.
constexpr std::array<ThrusterLayout, 3> k_first_pass{{
    {.pod_radius = 35 * mm,
     .right = {{twinAt(ThrusterRole::k_main_lower, 50, -165, 1055),
                twinAt(ThrusterRole::k_shoulder, 215, -190, 1570)}},
     .pair_count = 2},
    {.pod_radius = 40 * mm,
     .right = {{twinAt(ThrusterRole::k_main_lower, 55, -202, 1175),
                twinAt(ThrusterRole::k_main_upper, 130, -237, 1350),
                twinAt(ThrusterRole::k_shoulder, 265, -310, 1740),
                twinAt(ThrusterRole::k_ankle_outer, 240, -135, 115)}},
     .pair_count = 4},
    {.pod_radius = 45 * mm,
     .right = {{twinAt(ThrusterRole::k_main_lower, 60, -260, 1300),
                twinAt(ThrusterRole::k_main_upper, 140, -340, 1495),
                twinAt(ThrusterRole::k_main_lower_outer, 255, -260, 1380),
                twinAt(ThrusterRole::k_main_upper_outer, 335, -340, 1575),
                twinAt(ThrusterRole::k_shoulder, 340, -425, 1910),
                twinAt(ThrusterRole::k_hip, 265, -360, 1355),
                twinAt(ThrusterRole::k_ankle_outer, 300, -160, 140),
                twinAt(ThrusterRole::k_ankle_inner, 70, -160, 140)}},
     .pair_count = 8},
}};

/// \brief `v` in whole millimetres.
constexpr I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief `|v|`.
constexpr I64 absOf(I64 v) { return v < 0 ? -v : v; }

/// \brief The smallest integer `s >= 0` with `s * s >= v` (`v >= 0`).
I64 ceilSqrt(I64 v) {
    I64 s = 0;
    I64 step = I64{1} << 31;
    while (step > 0) {
        if ((s + step) * (s + step) < v) s += step;
        step /= 2;
    }
    return s * s >= v ? s : s + 1;
}

/// \brief Whether `role` is one of the four main roles.
constexpr bool isMain(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_upper_outer;
}

/// \brief Whether a right twin of `role` rides the chest (`thrusterBone`).
constexpr bool isChestBorne(ThrusterRole role) {
    return thrusterBone(ThrusterGeometry{.side = ThrusterSide::k_right, .role = role}) ==
           Bone::k_chest;
}

/// \brief A search state and its objective.
struct State {
    BodyProportions body;
    ThrusterLayout layout;
    std::size_t violations;
    I64 score;
};

/// \brief Whether `a`'s objective is strictly below `b`'s.
bool better(State const& a, State const& b) {
    return std::tie(a.violations, a.score) < std::tie(b.violations, b.score);
}

/// \brief The state of `layout` on `row`'s body, or `nullopt` when it breaks a relation.
std::optional<State> stateOf(suit::SuitType type, BodyProportions const& row,
                             ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (!(layout.right[q].center.right > 0 * mm)) return std::nullopt;
    }
    BodyProportions const body = packFollowingInnerMains(row, layout);
    if (!thrusterPlacementRelationsHold(type, body, layout)) return std::nullopt;
    return State{.body = body,
                 .layout = layout,
                 .violations = layoutViolationCount(body, layout),
                 .score = layoutScore(type, layout)};
}

/// \brief The greedy descent from `start` (Design §The search).
State descend(suit::SuitType type, BodyProportions const& row, State start) {
    constexpr std::array<I32, 4> k_steps{10, 20, 40, 80};
    State current = start;
    while (true) {
        std::optional<State> best;
        for (std::size_t q = 0; q < current.layout.pair_count; ++q) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                for (I32 const step : k_steps) {
                    for (I32 const sign : {-1, 1}) {
                        ThrusterLayout moved = current.layout;
                        FrameOffsetMm& c = moved.right[q].center;
                        MilliMeterI32& component =
                            axis == 0 ? c.right : (axis == 1 ? c.forward : c.up);
                        component += sign * step * mm;
                        std::optional<State> const next = stateOf(type, row, moved);
                        if (!next.has_value()) continue;
                        if (!best.has_value() || better(*next, *best)) best = next;
                    }
                }
            }
        }
        if (!best.has_value() || !better(*best, current)) return current;
        current = *best;
    }
}

}  // namespace

ThrusterLayout firstPassThrusterLayout(suit::SuitType type) {
    return k_first_pass[toUnderlying(type)];
}

I64 layoutScore(suit::SuitType type, ThrusterLayout const& layout) {
    ThrusterLayout const& origin = k_first_pass[toUnderlying(type)];
    I64 const capsule = mmOf(suit::describe(type).radius);
    I64 const r = mmOf(layout.pod_radius);
    I64 score = 0;
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        FrameOffsetMm const& c = layout.right[q].center;
        FrameOffsetMm const& o = origin.right[q].center;
        I64 const forward = mmOf(c.forward) - mmOf(o.forward);
        score += absOf(mmOf(c.right) - mmOf(o.right)) + absOf(mmOf(c.up) - mmOf(o.up)) +
                 ((forward < 0 ? 2 : 1) * absOf(forward));
        I64 const horizontal =
            ceilSqrt((mmOf(c.right) * mmOf(c.right)) + (mmOf(c.forward) * mmOf(c.forward)));
        I64 const poke = horizontal + r - capsule;
        if (poke > 0) score += 4 * poke;
    }
    return score;
}

BodyProportions packFollowingInnerMains(BodyProportions body, ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role != ThrusterRole::k_main_lower) continue;
        body.backpack_bottom_up = layout.right[q].center.up + layout.pod_radius;
        body.backpack_bottom_half_right = layout.right[q].center.right + layout.pod_radius;
    }
    return body;
}

std::size_t layoutViolationCount(BodyProportions const& body, ThrusterLayout const& layout) {
    std::array<BodyPart, k_body_part_max> const parts = buildBody(body);
    std::array<ThrusterGeometry, k_max_thrusters> const pods = derivedThrusters(layout);
    return thrusterFieldViolations(
               parts, std::span<ThrusterGeometry const>(pods.data(), thrusterEntries(layout)),
               render::k_thruster_flame_length_mm * mm)
        .size();
}

SearchResult searchThrusterLayout(suit::SuitType type) {
    BodyProportions const& row = k_suit_geometry_inputs[toUnderlying(type)].body_proportions;
    ThrusterLayout const s1 = k_first_pass[toUnderlying(type)];
    MilliMeterI32 const k = ((16 * s1.pod_radius) / 10) + (5 * mm);
    ThrusterLayout s2 = s1;
    for (std::size_t q = 0; q < s2.pair_count; ++q) {
        if (isChestBorne(s2.right[q].role)) s2.right[q].center.forward -= k;
    }
    auto const spread = [&](ThrusterLayout layout) {
        I32 index = 0;
        for (std::size_t q = 0; q < layout.pair_count; ++q) {
            if (!isMain(layout.right[q].role)) continue;
            layout.right[q].center.right += (index * k) / 2;
            ++index;
        }
        return layout;
    };
    std::array<ThrusterLayout, 4> const starts{s1, s2, spread(s1), spread(s2)};
    std::optional<State> best;
    for (ThrusterLayout const& start : starts) {
        std::optional<State> const initial = stateOf(type, row, start);
        if (!initial.has_value()) continue;
        State const final_state = descend(type, row, *initial);
        if (!best.has_value() || better(final_state, *best)) best = final_state;
    }
    return SearchResult{.body = best->body,
                        .layout = best->layout,
                        .violations = best->violations,
                        .score = best->score};
}

}  // namespace unbound::tools
