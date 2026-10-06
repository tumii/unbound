#include "tools/thruster_layout/layout_search.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::tools {

namespace {

/// \brief The central-difference step (mm) of the nearest part's gradient (start s2).
constexpr double k_gradient_step_mm = 0.5;

/// \brief The descent's step sizes (mm), smallest first.
constexpr std::array<I32, 5> k_steps{5, 10, 20, 40, 80};

/// \brief The final descent's step sizes (mm): the 1 mm step added (developer 2026-10-06, so a
///   twin can reach a relation's boundary off the 5 mm lattice of its start).
constexpr std::array<I32, 6> k_final_steps{1, 5, 10, 20, 40, 80};

/// \brief The flame length every key is evaluated with.
MilliMeterF64 flameLength() { return render::k_thruster_flame_length_mm * mm; }

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief The row body of `type`.
BodyProportions const& rowBody(suit::SuitType type) {
    return k_suit_geometry_inputs[toUnderlying(type)].body_proportions;
}

/// \brief The candidate of `layout` on `type`'s row body with the pack following and `mounts`, or
///   `nullopt` when it breaks a relation or a twin's `right > 0`.
std::optional<ThrusterCandidate> candidateOf(suit::SuitType type, ThrusterLayout const& layout,
                                             ThrusterMountRow const& mounts) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (!(layout.right[q].center.right > 0 * mm)) return std::nullopt;
        MilliMeterI32 const cap = k_main_thruster_up_cap[toUnderlying(type)][q];
        if (cap > 0 * mm && layout.right[q].center.up > cap) return std::nullopt;
    }
    BodyProportions const body = packFollowingInnerMains(rowBody(type), layout);
    if (!thrusterPlacementRelationsHold(type, body, layout)) return std::nullopt;
    return ThrusterCandidate{.body = body, .layout = layout, .mounts = mounts};
}

/// \brief A candidate and its keys.
struct State {
    ThrusterCandidate candidate;
    ThrusterLayoutKeys keys;
};

/// \brief Start s2 of Design §The search.
ThrusterLayout pulledIn(suit::SuitType type, ThrusterLayout layout) {
    double const r = mmOf(layout.pod_radius);
    double const pull_keep = std::floor(r / 2.0);
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role == ThrusterRole::k_main_lower) continue;
        BodyProportions const body = packFollowingInnerMains(rowBody(type), layout);
        std::array<BodyPart, k_body_part_max> const parts = buildBody(body);
        std::array<ThrusterGeometry, k_max_thrusters> const pods = derivedThrusters(layout);
        ThrusterGeometry const& orb = pods[(2 * q) + 1];
        double const gap = thrusterOrbGapMm(parts, orb);
        if (!(gap > r)) continue;
        Vec3<double> const c{mmOf(orb.center.right), mmOf(orb.center.forward), mmOf(orb.center.up)};
        std::optional<std::size_t> nearest;
        double nearest_value = std::numeric_limits<double>::infinity();
        for (std::size_t j = 0; j < parts.size(); ++j) {
            if (!isThrusterObstacle(parts[j].kind)) continue;
            double const value = bodyPartOutsideMm(parts[j], c.x, c.y, c.z);
            if (value < nearest_value) {
                nearest_value = value;
                nearest = j;
            }
        }
        BodyPart const& part = parts[*nearest];
        auto const at = [&](Vec3<double> const& p) {
            return bodyPartOutsideMm(part, p.x, p.y, p.z);
        };
        double const h = k_gradient_step_mm;
        Vec3<double> const n = normalized(
            Vec3<double>{at(c + Vec3<double>{h, 0.0, 0.0}) - at(c - Vec3<double>{h, 0.0, 0.0}),
                         at(c + Vec3<double>{0.0, h, 0.0}) - at(c - Vec3<double>{0.0, h, 0.0}),
                         at(c + Vec3<double>{0.0, 0.0, h}) - at(c - Vec3<double>{0.0, 0.0, h})});
        Vec3<double> const target = c - (n * (gap - pull_keep));
        ThrusterLayout moved = layout;
        moved.right[q].center = {.right = static_cast<I32>(std::lround(target.x)) * mm,
                                 .forward = static_cast<I32>(std::lround(target.y)) * mm,
                                 .up = static_cast<I32>(std::lround(target.z)) * mm};
        if (candidateOf(type, moved, ThrusterMountRow{}).has_value()) layout = moved;
    }
    return layout;
}

/// \brief The scan step (mm) and the backward reach (mm) of start s3's shoulder scan.
constexpr I32 k_shoulder_scan_step_mm = 2;
constexpr I32 k_shoulder_scan_back_mm = 300;

/// \brief Start s3 of Design §The search (orchestrator decision D34): `layout` with its shoulder
///   twin moved to the point of least `thrusterOrbGapMm` that keeps the relations (pack following),
///   scanned on a 2 mm grid over R4's box (`right + r` within `r` of the shoulder edge, `forward`
///   from just behind the back to 300 mm further back) at the shoulder's rest heights (`up` from
///   `ceil(thrusterShoulderRestUpMm)` up to `k_shoulder_rest_margin_mm` above it); ties to the
///   first point in scan order (right, forward, up ascending, forward from the back outward).
ThrusterLayout shoulderSeeded(suit::SuitType type, ThrusterLayout layout) {
    BodyProportions const& p = rowBody(type);
    std::size_t q = 0;
    while (q < layout.pair_count && layout.right[q].role != ThrusterRole::k_shoulder) ++q;
    if (q == layout.pair_count) return layout;
    I32 const r = layout.pod_radius.numerical_value_in(mm);
    I32 const edge =
        (p.shoulder_half_width + p.shoulder_joint_radius + p.inflation).numerical_value_in(mm) - r;
    I32 const back = -(p.chest.half_forward + p.inflation).numerical_value_in(mm) - r - 1;
    auto const rest = static_cast<I32>(std::ceil(thrusterShoulderRestUpMm(p, layout.pod_radius)));
    auto const margin = static_cast<I32>(k_shoulder_rest_margin_mm);
    double best_gap = std::numeric_limits<double>::infinity();
    ThrusterLayout best = layout;
    for (I32 x = edge - r; x <= edge + r; x += k_shoulder_scan_step_mm) {
        for (I32 y = back; y >= back - k_shoulder_scan_back_mm; y -= k_shoulder_scan_step_mm) {
            for (I32 z = rest; z <= rest + margin; z += k_shoulder_scan_step_mm) {
                ThrusterLayout moved = layout;
                moved.right[q].center = {.right = x * mm, .forward = y * mm, .up = z * mm};
                std::optional<ThrusterCandidate> const c =
                    candidateOf(type, moved, ThrusterMountRow{});
                if (!c.has_value()) continue;
                std::array<BodyPart, k_body_part_max> const parts = buildBody(c->body);
                double const gap = thrusterOrbGapMm(parts, derivedThrusters(moved)[(2 * q) + 1]);
                if (gap < best_gap) {
                    best_gap = gap;
                    best = moved;
                }
            }
        }
    }
    return best;
}

/// \brief `c` with its shoulder struts set (`thrusterShoulderStrutRow`).
ThrusterCandidate withStruts(suit::SuitType type, ThrusterCandidate c) {
    c.mounts = thrusterShoulderStrutRow(type, c, flameLength());
    return c;
}

/// \brief The greedy descent from `start` over the step sizes `steps` (Design §The search), pans
///   all zero, shoulder struts set per candidate.
State descend(suit::SuitType type, State start, std::span<I32 const> steps) {
    State current = start;
    while (true) {
        std::optional<State> best;
        for (std::size_t q = 0; q < current.candidate.layout.pair_count; ++q) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                for (I32 const step : steps) {
                    for (I32 const sign : {-1, 1}) {
                        ThrusterLayout moved = current.candidate.layout;
                        FrameOffsetMm& c = moved.right[q].center;
                        MilliMeterI32& component =
                            axis == 0 ? c.right : (axis == 1 ? c.forward : c.up);
                        component += sign * step * mm;
                        std::optional<ThrusterCandidate> admissible =
                            candidateOf(type, moved, ThrusterMountRow{});
                        if (!admissible.has_value()) continue;
                        std::optional<ThrusterCandidate> const next = withStruts(type, *admissible);
                        I64 const bar = best.has_value()
                                            ? std::min(best->keys.excess, current.keys.excess)
                                            : current.keys.excess;
                        if (thrusterLayoutExcess(type, *next, flameLength()) > bar) continue;
                        ThrusterLayoutKeys const keys = searchKeys(type, *next);
                        if (!best.has_value() || keys < best->keys) best = State{*next, keys};
                    }
                }
            }
        }
        if (!best.has_value() || !(best->keys < current.keys)) return current;
        current = *best;
    }
}

/// \brief The pan growth of Design §The search on `state`: each pan-only pair's largest pan that
///   adds no mount hit and no excess (a larger pan only adds hits and samples, so the accepted
///   sizes form a range from `k_pan_min_deg` up and a bisection finds its end).
State growPans(suit::SuitType type, State state) {
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t q = 0; q < state.candidate.layout.pair_count; ++q) {
            if (thrusterMountKind(state.candidate.layout.right[q].role) !=
                ThrusterMountKind::k_pan_only) {
                continue;
            }
            ThrusterCandidate base = state.candidate;
            base.mounts.pan_deg[q] = 0;
            ThrusterLayoutKeys const without = searchKeys(type, base);
            auto const accepted = [&](U8 deg) {
                ThrusterCandidate trial = base;
                trial.mounts.pan_deg[q] = deg;
                ThrusterLayoutKeys const keys = searchKeys(type, trial);
                return keys.mount_hits <= without.mount_hits && keys.excess <= without.excess;
            };
            U8 chosen = 0;
            if (accepted(k_pan_min_deg)) {
                U8 low = k_pan_min_deg;
                U8 high = k_pan_max_deg;
                if (accepted(high)) {
                    low = high;
                } else {
                    while (high - low > 1) {
                        auto const mid = static_cast<U8>((low + high) / 2);
                        if (accepted(mid)) {
                            low = mid;
                        } else {
                            high = mid;
                        }
                    }
                }
                chosen = low;
            }
            if (chosen != state.candidate.mounts.pan_deg[q]) changed = true;
            state.candidate.mounts.pan_deg[q] = chosen;
        }
    }
    state.keys = searchKeys(type, state.candidate);
    return state;
}

}  // namespace

BodyProportions packFollowingInnerMains(BodyProportions body, ThrusterLayout const& layout) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role != ThrusterRole::k_main_lower) continue;
        body.backpack_bottom_up = layout.right[q].center.up + layout.pod_radius;
        body.backpack_bottom_half_right = layout.right[q].center.right + layout.pod_radius;
    }
    return body;
}

ThrusterLayoutKeys searchKeys(suit::SuitType type, ThrusterCandidate const& c) {
    return thrusterLayoutKeys(type, c, flameLength());
}

SearchResult searchThrusterLayout(suit::SuitType type) {
    ThrusterLayout s1 = k_suit_geometry_inputs[toUnderlying(type)].thrusters;
    MilliMeterI32 overshoot = 0 * mm;
    for (std::size_t q = 0; q < s1.pair_count; ++q) {
        MilliMeterI32 const cap = k_main_thruster_up_cap[toUnderlying(type)][q];
        if (cap > 0 * mm) overshoot = std::max(overshoot, s1.right[q].center.up - cap);
    }
    for (std::size_t q = 0; q < s1.pair_count; ++q) {
        if (k_main_thruster_up_cap[toUnderlying(type)][q] > 0 * mm) {
            s1.right[q].center.up -= overshoot;
        }
    }
    std::optional<State> best;
    for (ThrusterLayout const& start : {s1, pulledIn(type, s1), shoulderSeeded(type, s1)}) {
        std::optional<ThrusterCandidate> const admissible =
            candidateOf(type, start, ThrusterMountRow{});
        if (!admissible.has_value()) continue;
        ThrusterCandidate const initial = withStruts(type, *admissible);
        State const coarse = descend(type, State{initial, searchKeys(type, initial)}, k_steps);
        State const final_state = descend(type, coarse, k_final_steps);
        if (!best.has_value() || final_state.keys < best->keys) best = final_state;
    }
    State const grown = growPans(type, *best);
    return SearchResult{.candidate = grown.candidate, .keys = grown.keys};
}

}  // namespace unbound::tools
