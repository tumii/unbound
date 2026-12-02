/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/pack_wings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `v` in millimetres.
double mmOf(Length v) { return v.numerical_value_in(mm); }

/// \brief `a` as a vector.
V fromArray(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

/// \brief `v` as an array.
std::array<double, 3> toArray(V const& v) { return {v.x, v.y, v.z}; }

/// \brief Whether `role` is one of the four main roles.
bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief The polynomial smooth minimum of `a` and `b` of width `k > 0`; `min(a, b)` when either is
///   infinite.
double smoothMin(double a, double b, double k) {
    if (std::isinf(a) || std::isinf(b)) return std::min(a, b);
    double const h = std::max(k - std::fabs(a - b), 0.0);
    return std::min(a, b) - ((h * h) / (4.0 * k));
}

/// \brief The polynomial smooth maximum `-smoothMin(-a, -b, k)`.
double smoothMax(double a, double b, double k) { return -smoothMin(-a, -b, k); }

/// \brief The distance from `p` to the segment `a`-`b` (to `a` when `a == b`) minus `radius`.
double capsuleOutsideMm(V const& p, V const& a, V const& b, double radius) {
    V const edge = b - a;
    double const length_squared = dot(edge, edge);
    double const along =
        length_squared > 0.0 ? std::clamp(dot(p - a, edge) / length_squared, 0.0, 1.0) : 0.0;
    V const rest = p - (a + (edge * along));
    return std::sqrt(dot(rest, rest)) - radius;
}

/// \brief The exact distance from `p` to the filled triangle `abc` (to its edges when it is
///   degenerate).
double triangleDistance(V const& p, V const& a, V const& b, V const& c) {
    V const ab = b - a;
    V const ac = c - a;
    V const normal = cross(ab, ac);
    double const area = dot(normal, normal);
    if (area > 0.0) {
        V const ap = p - a;
        bool const inside = dot(cross(ab, ap), normal) >= 0.0 &&
                            dot(cross(c - b, p - b), normal) >= 0.0 &&
                            dot(cross(a - c, p - c), normal) >= 0.0;
        if (inside) return std::fabs(dot(ap, normal)) / std::sqrt(area);
    }
    return std::min({capsuleOutsideMm(p, a, b, 0.0), capsuleOutsideMm(p, b, c, 0.0),
                     capsuleOutsideMm(p, c, a, 0.0)});
}

/// \brief The distance from `p` to the axis-aligned box `[low, high]` (0 inside).
double boxDistance(V const& p, std::array<double, 3> const& low,
                   std::array<double, 3> const& high) {
    std::array<double, 3> const q = toArray(p);
    double squared = 0.0;
    for (std::size_t a = 0; a < 3; ++a) {
        double const out = std::max({low[a] - q[a], q[a] - high[a], 0.0});
        squared += out * out;
    }
    return std::sqrt(squared);
}

/// \brief The half angles (degrees) of the direction cones `PodColumns::lists` keeps, widest
///   first.
constexpr std::array<double, 4> k_tier_deg{45.0, 22.5, 11.25, 5.625};

/// \brief The margin (mm) of the pods' column broad phase (engineering: beyond the two cells a
///   mesh grid adds to `packShellBounds`, and deeper than any point of the shell lies inside).
constexpr double k_column_box_margin_mm = 64.0;

/// \brief The reach (mm) of the stow grid: a stow is listed in every cell its body-frame box grown
///   by this meets (engineering).
constexpr double k_stow_reach_mm = 64.0;

/// \brief The cell edge (mm) of the stow grid (engineering).
constexpr double k_stow_cell_mm = 32.0;

/// \brief The angle (radians) from a grid cell's centre direction to any direction in the cell, at
///   most: the half diagonal of a cell at the face's centre, `atan(sqrt 2 / N)`.
double cellHalfAngle() {
    return std::atan(std::sqrt(2.0) / static_cast<double>(k_thruster_clearance_cells_per_edge));
}

/// \brief `sin(k_tier_deg[t])` per tier.
std::array<double, k_tier_deg.size()> tierSines() {
    std::array<double, k_tier_deg.size()> sines{};
    for (std::size_t t = 0; t < k_tier_deg.size(); ++t) {
        sines[t] = std::sin(k_tier_deg[t] * std::numbers::pi / 180.0);
    }
    return sines;
}

/// \brief The rest columns of one orb (every column's axis is a line through `center` shifted by
///   at most `slide_max_mm`, the largest slide of its columns, 0 when none slides), all of radius
///   `radius_mm`; `near_bounds` whether one of them meets `packShellBounds` grown by twice
///   `k_column_box_margin_mm`; and, when `indexed`, per grid cell `c`: `clear_sin[c]`, the sine
///   of a lower bound of the angle any direction of the cell makes with any column's direction
///   (`+infinity` when that bound is at least 90 degrees), and per tier `t` the indices of the
///   columns whose direction lies within `k_tier_deg[t]` plus `cellHalfAngle` of cell `c`'s
///   centre.
struct PodColumns {
    V center;
    double radius_mm = 0.0;
    double slide_max_mm = 0.0;
    std::vector<ExhaustRay> rays;
    bool near_bounds = false;
    bool indexed = false;
    std::vector<double> clear_sin;
    std::array<std::vector<std::vector<std::uint16_t>>, k_tier_deg.size()> lists;
};

/// \brief Fills `pod.clear_sin` and `pod.lists` from `pod.rays`.
void indexColumns(PodColumns& pod) {
    double const widen = cellHalfAngle();
    pod.clear_sin.assign(k_thruster_clearance_cells, 0.0);
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        V const center = thrusterClearanceCellCenter(c);
        double nearest = -1.0;
        for (ExhaustRay const& ray : pod.rays) {
            nearest = std::max(nearest, dot(ray.direction, center));
        }
        double const angle = std::max(std::acos(std::clamp(nearest, -1.0, 1.0)) - widen, 0.0);
        pod.clear_sin[c] = angle >= std::numbers::pi / 2.0 ? std::numeric_limits<double>::infinity()
                                                           : std::sin(angle);
    }
    for (std::size_t t = 0; t < k_tier_deg.size(); ++t) {
        double const limit = std::cos((k_tier_deg[t] * std::numbers::pi / 180.0) + widen);
        pod.lists[t].assign(k_thruster_clearance_cells, {});
        for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
            V const center = thrusterClearanceCellCenter(c);
            for (std::size_t r = 0; r < pod.rays.size(); ++r) {
                if (dot(pod.rays[r].direction, center) > limit) {
                    pod.lists[t][c].push_back(static_cast<std::uint16_t>(r));
                }
            }
        }
    }
    pod.indexed = true;
}

/// \brief `max(value, max over the columns of `pod` of (radius_mm - cyl(p, column)))`, `cyl` as
///   `exhaustCarveMm`'s; `in_bounds` whether `p` lies in `packShellBounds` grown by
///   `k_column_box_margin_mm`.
/// \detail A column can raise `value` only where `cyl < reach = radius_mm - value`, so not at an
///   `in_bounds` point of a pod that is not `near_bounds` while `reach <= radius_mm +
///   k_column_box_margin_mm`. Every column's axis passes through `pod.center` shifted by at most
///   `s = pod.slide_max_mm` and starts `k_pod_outlet_depth_share R > 0` in front of it, so with
///   `w = p - center` and `θ` the angle between `w` and its direction, `cyl` is at least `|w| sin
///   θ - s` for `θ <= 90` degrees and at least `|w| - s` otherwise (`+infinity` when `s == 0`;
///   moving a line by `s` changes a point's distance by at most `s`). No column comes closer than
///   `|w| clear_sin[c] - s` to a point of cell `c` (`clear_sin` read as at most 1 when `s > 0`),
///   so none can raise `value` when that is at least `reach`. When `|w| sin(k_tier_deg[t]) >=
///   reach + s` only the columns within that angle of `w` can raise `value`, and those are in
///   `lists[t]` of `w`'s cell. The narrowest such tier is read; with none, or for an unindexed
///   pod, every column. Exact.
double carvePod(PodColumns const& pod, V const& p, bool in_bounds, double value) {
    double const reach = pod.radius_mm - value;
    if (reach <= 0.0) return value;
    if (in_bounds && !pod.near_bounds && reach <= pod.radius_mm + k_column_box_margin_mm) {
        return value;
    }
    auto const carve = [&](ExhaustRay const& ray) {
        V const rel = p - ray.origin;
        double const along = dot(rel, ray.direction);
        if (along < 0.0 || along > ray.length) return;
        double const radial = std::sqrt(std::max(dot(rel, rel) - (along * along), 0.0));
        value = std::max(value, ray.radius_mm - radial);
    };
    static std::array<double, k_tier_deg.size()> const k_sines = tierSines();
    V const w = p - pod.center;
    double const distance = std::sqrt(dot(w, w));
    if (pod.indexed && distance > 0.0) {
        std::size_t const cell = thrusterClearanceCell(w);
        double const clear =
            pod.slide_max_mm > 0.0 ? std::min(pod.clear_sin[cell], 1.0) : pod.clear_sin[cell];
        if (distance * clear >= reach + pod.slide_max_mm) return value;
        for (std::size_t t = k_tier_deg.size(); t-- > 0;) {
            if (distance * k_sines[t] >= reach + pod.slide_max_mm) {
                for (std::uint16_t const r : pod.lists[t][cell]) carve(pod.rays[r]);
                return value;
            }
        }
    }
    for (ExhaustRay const& ray : pod.rays) carve(ray);
    return value;
}

/// \brief One wing's ingredients: its bracket and its cup's housing (no bridge), and a ball
///   (`center`, `radius_mm`) holding every point where one of them is negative.
struct Wing {
    PackBracket bracket;
    ThrusterHousing cup;
    V center;
    double radius_mm = 0.0;
};

/// \brief A shoulder orb's cavity: its centre and `R + k_pack_orb_gap_mm`.
struct Cavity {
    V center;
    double radius_mm = 0.0;
};

/// \brief The stow solids (each once, mirror images included) and a grid over their body-frame
///   boxes grown by `k_stow_reach_mm`: cell `(i, j, k)` at `low + k_stow_cell_mm (i, j, k)` lists
///   every solid whose grown box meets it.
struct StowGrid {
    std::vector<WeaponBoxPose> solids;
    std::array<double, 3> low{};
    std::array<int, 3> cells{};
    std::vector<std::vector<std::uint16_t>> lists;
};

/// \brief Everything the wings and the shell of one suit are evaluated from.
struct WingsModel {
    std::vector<Wing> wings;
    std::vector<Cavity> cavities;
    StowGrid stows;
    std::vector<PodColumns> columns;
    PackBounds column_bounds;
};

/// \brief Whether the column of `ray` meets the box `[low, high]` grown by the ray's radius (slab
///   clipping).
bool rayReachesBox(ExhaustRay const& ray, std::array<double, 3> const& low,
                   std::array<double, 3> const& high) {
    std::array<double, 3> const origin = toArray(ray.origin);
    std::array<double, 3> const direction = toArray(ray.direction);
    double enter = 0.0;
    double leave = ray.length;
    for (std::size_t a = 0; a < 3; ++a) {
        double const min = low[a] - ray.radius_mm;
        double const max = high[a] + ray.radius_mm;
        if (direction[a] == 0.0) {
            if (origin[a] < min || origin[a] > max) return false;
            continue;
        }
        double t0 = (min - origin[a]) / direction[a];
        double t1 = (max - origin[a]) / direction[a];
        if (t0 > t1) std::swap(t0, t1);
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
        if (enter > leave) return false;
    }
    return true;
}

/// \brief Whether `a` and `b` are the same solid: equal centres and half extents, each axis equal
///   up to its sign (`weaponBoxOutsideMm` reads the axes only through `|dot|`).
bool sameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    auto const axis = [](V const& u, V const& v) {
        return (u.x == v.x && u.y == v.y && u.z == v.z) ||
               (u.x == -v.x && u.y == -v.y && u.z == -v.z);
    };
    return a.center.x == b.center.x && a.center.y == b.center.y && a.center.z == b.center.z &&
           a.half_extents.x == b.half_extents.x && a.half_extents.y == b.half_extents.y &&
           a.half_extents.z == b.half_extents.z && axis(a.right, b.right) && axis(a.up, b.up) &&
           axis(a.forward, b.forward);
}

/// \brief The body-frame axis-aligned box `[low, high]` of `box`.
std::pair<std::array<double, 3>, std::array<double, 3>> boxBounds(WeaponBoxPose const& box) {
    std::array<double, 3> const center{mmOf(box.center.x), mmOf(box.center.y), mmOf(box.center.z)};
    std::array<V, 3> const axes{box.right * mmOf(box.half_extents.x),
                                box.up * mmOf(box.half_extents.y),
                                box.forward * mmOf(box.half_extents.z)};
    std::pair<std::array<double, 3>, std::array<double, 3>> bounds{center, center};
    for (V const& axis : axes) {
        std::array<double, 3> const a = toArray(axis);
        for (std::size_t k = 0; k < 3; ++k) {
            bounds.first[k] -= std::fabs(a[k]);
            bounds.second[k] += std::fabs(a[k]);
        }
    }
    return bounds;
}

/// \brief The stow grid of `suit`.
StowGrid buildStowGrid(suit::SuitType suit) {
    StowGrid grid;
    for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
        for (std::size_t s = 0; s < stow.solid_count; ++s) {
            WeaponBoxPose mirrored = stow.solids[s];
            mirrored.center.x = -mirrored.center.x;
            mirrored.right.x = -mirrored.right.x;
            mirrored.up.x = -mirrored.up.x;
            mirrored.forward.x = -mirrored.forward.x;
            for (WeaponBoxPose const& solid : {stow.solids[s], mirrored}) {
                if (std::ranges::none_of(grid.solids, [&](WeaponBoxPose const& known) {
                        return sameBox(known, solid);
                    })) {
                    grid.solids.push_back(solid);
                }
            }
        }
    }
    if (grid.solids.empty()) return grid;
    std::vector<std::pair<std::array<double, 3>, std::array<double, 3>>> boxes;
    std::array<double, 3> high{};
    grid.low.fill(std::numeric_limits<double>::infinity());
    high.fill(-std::numeric_limits<double>::infinity());
    for (WeaponBoxPose const& solid : grid.solids) {
        boxes.push_back(boxBounds(solid));
        for (std::size_t k = 0; k < 3; ++k) {
            boxes.back().first[k] -= k_stow_reach_mm;
            boxes.back().second[k] += k_stow_reach_mm;
            grid.low[k] = std::min(grid.low[k], boxes.back().first[k]);
            high[k] = std::max(high[k], boxes.back().second[k]);
        }
    }
    for (std::size_t k = 0; k < 3; ++k) {
        grid.cells[k] =
            std::max(1, static_cast<int>(std::ceil((high[k] - grid.low[k]) / k_stow_cell_mm)));
    }
    grid.lists.assign(static_cast<std::size_t>(grid.cells[0] * grid.cells[1] * grid.cells[2]), {});
    for (std::size_t s = 0; s < boxes.size(); ++s) {
        std::array<int, 3> first{};
        std::array<int, 3> last{};
        for (std::size_t k = 0; k < 3; ++k) {
            first[k] = std::clamp(
                static_cast<int>(std::floor((boxes[s].first[k] - grid.low[k]) / k_stow_cell_mm)), 0,
                grid.cells[k] - 1);
            last[k] = std::clamp(
                static_cast<int>(std::floor((boxes[s].second[k] - grid.low[k]) / k_stow_cell_mm)),
                0, grid.cells[k] - 1);
        }
        for (int i = first[0]; i <= last[0]; ++i) {
            for (int j = first[1]; j <= last[1]; ++j) {
                for (int k = first[2]; k <= last[2]; ++k) {
                    grid.lists[static_cast<std::size_t>(
                                   (((i * grid.cells[1]) + j) * grid.cells[2]) + k)]
                        .push_back(static_cast<std::uint16_t>(s));
                }
            }
        }
    }
    return grid;
}

/// \brief `max(value, (k_stow_gap - 1 mm) - stow(p))` over `grid`.
/// \detail A solid can raise `value` only where its distance is below `reach = gap - value`. When
///   `reach <= k_stow_reach_mm` every such solid's body-frame box grown by `k_stow_reach_mm` holds
///   `p`, so only the list of `p`'s cell is read (none outside the grid); otherwise every solid.
///   Exact.
double carveStows(StowGrid const& grid, V const& p, double value) {
    double const gap = mmOf(k_stow_gap) - 1.0;
    auto const carve = [&](WeaponBoxPose const& solid) {
        value = std::max(value, gap - weaponBoxOutsideMm(solid, p));
    };
    if (gap - value > k_stow_reach_mm) {
        for (WeaponBoxPose const& solid : grid.solids) carve(solid);
        return value;
    }
    std::array<double, 3> const q = toArray(p);
    std::array<int, 3> at{};
    for (std::size_t k = 0; k < 3; ++k) {
        double const cell = std::floor((q[k] - grid.low[k]) / k_stow_cell_mm);
        if (cell < 0.0 || cell >= static_cast<double>(grid.cells[k])) return value;
        at[k] = static_cast<int>(cell);
    }
    for (std::uint16_t const s : grid.lists[static_cast<std::size_t>(
             (((at[0] * grid.cells[1]) + at[1]) * grid.cells[2]) + at[2])]) {
        carve(grid.solids[s]);
    }
    return value;
}

/// \brief The model of `suit`.
WingsModel buildModel(suit::SuitType suit) {
    WingsModel model;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (PackBracket const& bracket : packBrackets(suit)) {
        ThrusterHousing cup = thrusterHousing(suit, bracket.pod);
        cup.bridge_radius_mm = 0.0;
        V const orb = fromArray(bracket.orb);
        V const center =
            (orb + fromArray(bracket.elbow) + fromArray(bracket.knee) + fromArray(bracket.foot)) *
            0.25;
        double reach =
            magnitude(orb - center) + cup.ball_radius_mm + k_pack_orb_gap_mm + k_pack_shell_mm;
        for (std::array<double, 3> const& point :
             {bracket.orb, bracket.elbow, bracket.knee, bracket.foot}) {
            reach = std::max(reach, magnitude(fromArray(point) - center) +
                                        std::max(bracket.radius_mm, k_wing_web_half_mm));
        }
        model.wings.push_back(
            Wing{.bracket = bracket, .cup = cup, .center = center, .radius_mm = reach});
    }
    for (ThrusterGeometry const& pod : pods) {
        if (pod.role != ThrusterRole::k_shoulder) continue;
        model.cavities.push_back(Cavity{
            .center = {mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)},
            .radius_mm = mmOf(pod.radius) + k_pack_orb_gap_mm});
    }
    model.stows = buildStowGrid(suit);
    model.columns.resize(pods.size());
    for (std::size_t i = 0; i < pods.size(); ++i) {
        model.columns[i].center = {mmOf(pods[i].center.right), mmOf(pods[i].center.forward),
                                   mmOf(pods[i].center.up)};
    }
    for (ExhaustRay const& ray : suitExhaustRays(suit)) {
        PodColumns& pod = model.columns[ray.pod];
        pod.radius_mm = ray.radius_mm;
        pod.rays.push_back(ray);
        V const slide = ray.origin - pod.center -
                        (ray.direction * (k_pod_outlet_depth_share * mmOf(pods[ray.pod].radius)));
        pod.slide_max_mm = std::max(pod.slide_max_mm, std::sqrt(dot(slide, slide)));
    }
    model.column_bounds = packShellBounds(suit);
    for (std::size_t k = 0; k < 3; ++k) {
        model.column_bounds.low[k] -= k_column_box_margin_mm;
        model.column_bounds.high[k] += k_column_box_margin_mm;
    }
    PackBounds near = model.column_bounds;
    for (std::size_t k = 0; k < 3; ++k) {
        near.low[k] -= k_column_box_margin_mm;
        near.high[k] += k_column_box_margin_mm;
    }
    for (PodColumns& pod : model.columns) {
        pod.near_bounds = std::ranges::any_of(pod.rays, [&](ExhaustRay const& ray) {
            return rayReachesBox(ray, near.low, near.high);
        });
        if (pod.near_bounds) indexColumns(pod);
    }
    return model;
}

/// \brief The model of `suit`, built once per suit.
WingsModel const& cachedModel(suit::SuitType suit) {
    static std::array<WingsModel, static_cast<std::size_t>(suit::SuitType::k_count)> const k_models{
        buildModel(suit::SuitType::k_light), buildModel(suit::SuitType::k_medium),
        buildModel(suit::SuitType::k_heavy)};
    return k_models[static_cast<std::size_t>(suit)];
}

/// \brief `W` of `model` at `p`; with `floor` finite, any value `>= floor` where `W >= floor`.
/// \detail Every fold `smin_{r_s / 2}` lowers its minimum by at most `r_s / 8` and a wing folds at
///   most five terms, so a wing whose ball lies at least `floor + r_s / 2` from `p` is at least
///   `floor` there and is skipped.
double wingsMm(WingsModel const& model, V const& p, double floor) {
    double united = std::numeric_limits<double>::infinity();
    for (Wing const& wing : model.wings) {
        PackBracket const& b = wing.bracket;
        double const k = b.radius_mm / 2.0;
        if (magnitude(p - wing.center) - wing.radius_mm - k >= floor) {
            united = std::min(united, floor);
            continue;
        }
        V const orb = fromArray(b.orb);
        V const elbow = fromArray(b.elbow);
        V const knee = fromArray(b.knee);
        V const foot = fromArray(b.foot);
        double tubes = capsuleOutsideMm(p, orb, elbow, b.radius_mm);
        if (b.knee != b.elbow) {
            tubes = smoothMin(tubes, capsuleOutsideMm(p, elbow, knee, b.radius_mm), k);
        }
        tubes = smoothMin(tubes, capsuleOutsideMm(p, knee, foot, b.radius_mm), k);
        double const web =
            triangleDistance(p, fromArray(b.web[0]), fromArray(b.web[1]), fromArray(b.web[2])) -
            k_wing_web_half_mm;
        double const cup = thrusterHousingOutsideMm(wing.cup, {}, p);
        united = std::min(united, smoothMin(smoothMin(tubes, web, k), cup, k));
    }
    return united;
}

/// \brief `max(value, Carve(p))` of `model`. Called with `value` at most the floor below which
///   `Carve` no longer changes the caller's result, so every term that cannot rise above it is
///   skipped.
double carvedMm(WingsModel const& model, V const& p, double value) {
    value = carveStows(model.stows, p, value);
    for (Cavity const& cavity : model.cavities) {
        V const offset = p - cavity.center;
        value = std::max(value, cavity.radius_mm - std::sqrt(dot(offset, offset)));
    }
    bool const in_bounds = boxDistance(p, model.column_bounds.low, model.column_bounds.high) == 0.0;
    for (PodColumns const& pod : model.columns) value = carvePod(pod, p, in_bounds, value);
    return value;
}

}  // namespace

double packWingsOutsideMm(suit::SuitType suit, double r, double f, double u) {
    WingsModel const& model = cachedModel(suit);
    V const p{std::fabs(r), f, u};
    double const e = k_wing_carve_round_mm;
    double const wings = wingsMm(model, p, std::numeric_limits<double>::infinity());
    return smoothMax(wings, carvedMm(model, p, wings - e), e);
}

double packShellOutsideMm(suit::SuitType suit, double r, double f, double u) {
    WingsModel const& model = cachedModel(suit);
    V const p{std::fabs(r), f, u};
    double const e = k_wing_carve_round_mm;
    double const t = k_pack_shell_mm;
    double const body = packBodyOutsideMm(suit, p.x, p.y, p.z);
    double const fillet = body + t;
    double const wings = wingsMm(model, p, fillet);
    double const carve = carvedMm(model, p, std::min(wings - e, std::min(body, wings) - (t / 4.0)));
    if (wings >= fillet) return std::max(body, carve);
    double const carved_wings = smoothMax(wings, std::max(wings - e, carve), e);
    return std::max(smoothMin(body, carved_wings, t), carve);
}

std::vector<std::size_t> packChestHousings(suit::SuitType suit) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<std::size_t> housings;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (thrusterBone(pods[i]) != Bone::k_chest) continue;
        if (pods[i].role == ThrusterRole::k_waist ||
            (isMainRole(pods[i].role) && !packHasCowl(suit, i))) {
            housings.push_back(i);
        }
    }
    return housings;
}

}  // namespace unbound
