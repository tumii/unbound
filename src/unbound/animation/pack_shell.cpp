#include "src/unbound/animation/pack_shell.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
V pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `v` as an array.
std::array<double, 3> toArray(V const& v) { return {v.x, v.y, v.z}; }

/// \brief `a` as a vector.
V fromArray(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

/// \brief Whether `role` is one of the four main roles.
bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief An axis-aligned box `[low, high]` in the body frame.
struct Box {
    V low;
    V high;
};

/// \brief The exact signed distance from `p` to `box` with its edges rounded by `rounding`.
double roundedBoxOutsideMm(Box const& box, double rounding, V const& p) {
    V const center = (box.low + box.high) * 0.5;
    V const inner = ((box.high - box.low) * 0.5) - V{rounding, rounding, rounding};
    V const q{std::fabs(p.x - center.x) - inner.x, std::fabs(p.y - center.y) - inner.y,
              std::fabs(p.z - center.z) - inner.z};
    V const out{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)};
    double const in = std::min(std::max({q.x, q.y, q.z}), 0.0);
    return std::sqrt(dot(out, out)) + in - rounding;
}

/// \brief The exact signed distance from `p` to the quarter space `{forward >= front, up <= top}`
///   (in front of the plane `forward = front` and below `up = top`).
double reliefOutsideMm(double front, double top, V const& p) {
    double const behind = front - p.y;
    double const above = p.z - top;
    if (behind > 0.0 && above > 0.0) return std::sqrt((behind * behind) + (above * above));
    return std::max(behind, above);
}

/// \brief The polynomial smooth minimum of `a` and `b` of width `k > 0`.
double smoothMin(double a, double b, double k) {
    double const h = std::max(k - std::fabs(a - b), 0.0);
    return std::min(a, b) - ((h * h) / (4.0 * k));
}

/// \brief The distance from `p` to the segment `a`-`b` (to `a` when `a == b`) minus `radius`.
double capsuleOutsideMm(V const& p, V const& a, V const& b, double radius) {
    V const edge = b - a;
    double const length_squared = dot(edge, edge);
    double const along =
        length_squared > 0.0 ? std::clamp(dot(p - a, edge) / length_squared, 0.0, 1.0) : 0.0;
    V const rest = p - (a + (edge * along));
    return std::sqrt(dot(rest, rest)) - radius;
}

/// \brief One cut ray of an orb: the half line from `origin` along unit `direction`, the pack
///   body's cut radius `column_mm` and the brackets' `flame_mm` about it.
struct JetRay {
    V origin;
    V direction;
    double column_mm = 0.0;
    double flame_mm = 0.0;
};

/// \brief The squared distance from `p` to `ray`; with `open_behind` `+infinity` for every `p`
///   behind the plane through the ray's origin normal to it (the cut is a cylinder that starts
///   flat at the outlet).
double rayDistanceSquared(JetRay const& ray, V const& p, bool open_behind) {
    V const w = p - ray.origin;
    if (open_behind && dot(w, ray.direction) < 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    double const along = std::max(dot(w, ray.direction), 0.0);
    V const rest = w - (ray.direction * along);
    return dot(rest, rest);
}

/// \brief `max(floor, max over rays of (radius(ray) - dist(p, ray)))` (`dist` as
///   `rayDistanceSquared` with `open_behind`), skipping the square root for every ray that cannot
///   raise the running maximum.
template <typename Radius>
double carvedMm(double floor, std::span<JetRay const> rays, V const& p, Radius radius,
                bool open_behind) {
    double value = floor;
    for (JetRay const& ray : rays) {
        double const reach = radius(ray) - value;
        if (reach <= 0.0) continue;
        double const squared = rayDistanceSquared(ray, p, open_behind);
        if (squared < reach * reach) value = radius(ray) - std::sqrt(squared);
    }
    return value;
}

/// \brief A chest orb's cavity: its centre and `R + k_pack_orb_gap_mm`.
struct Cavity {
    V center;
    double radius_mm = 0.0;
};

/// \brief The half angles (degrees) of the direction cones `OrbCuts::lists` keeps, widest first.
constexpr std::array<double, 4> k_cut_tier_deg{45.0, 22.5, 11.25, 5.625};

/// \brief The angle (radians) from a grid cell's centre direction to any direction in the cell, at
///   most: the half diagonal of a cell at the face's centre, `atan(sqrt 2 / N)`, where a cell
///   subtends the widest angle.
double cellHalfAngle() {
    return std::atan(std::sqrt(2.0) / static_cast<double>(k_thruster_clearance_cells_per_edge));
}

/// \brief The cut rays of one orb (every ray lies on a line through `center`), all of radius
///   `column_mm`, and per tier `t` and grid cell `c` the indices of the rays whose direction lies
///   within `k_cut_tier_deg[t]` plus `cellHalfAngle` of cell `c`'s centre.
struct OrbCuts {
    V center;
    double column_mm = 0.0;
    std::vector<JetRay> rays;
    std::array<std::vector<std::vector<std::uint16_t>>, k_cut_tier_deg.size()> lists;
};

/// \brief Everything the shell of one suit is evaluated from.
struct PackModel {
    BodyPart spine{};
    double relief_forward = 0.0;
    double relief_up = 0.0;
    std::vector<Box> cowls;
    std::vector<Box> bosses;
    std::vector<Cavity> cavities;
    std::vector<JetRay> jets;
    std::vector<OrbCuts> cuts;
    std::vector<PackBracket> brackets;
    double body_cut_max = 0.0;
    double bracket_cut_max = 0.0;
    PackBounds bounds;
};

/// \brief Fills `orb.lists` from `orb.rays`.
void indexCuts(OrbCuts& orb) {
    double const widen = cellHalfAngle();
    std::array<V, k_thruster_clearance_cells> centers{};
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        centers[c] = thrusterClearanceCellCenter(c);
    }
    for (std::size_t t = 0; t < k_cut_tier_deg.size(); ++t) {
        double const limit = std::cos(
            std::min(std::numbers::pi, (k_cut_tier_deg[t] * std::numbers::pi / 180.0) + widen));
        orb.lists[t].assign(k_thruster_clearance_cells, {});
        for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
            for (std::size_t r = 0; r < orb.rays.size(); ++r) {
                if (dot(orb.rays[r].direction, centers[c]) > limit) {
                    orb.lists[t][c].push_back(static_cast<std::uint16_t>(r));
                }
            }
        }
    }
}

/// \brief `max(value, max over the rays of `orb` of (column_mm - dist(p, ray)))`.
/// \detail Every ray lies on a line through `orb.center`, so with `w = p - center` and `θ` the
///   angle between `w` and a ray's direction the ray is at least `|w| sin θ` away when `θ <= 90`
///   degrees and at least `|w|` otherwise. A ray can raise `value` only when it is closer than
///   `reach = column_mm - value`; when `|w| sin(k_cut_tier_deg[t]) >= reach` only the rays within
///   that angle of `w` can, and those are in `lists[t]` of `w`'s cell. The narrowest such tier is
///   read; with none, every ray. Exact.
double carveOrb(OrbCuts const& orb, V const& p, double value) {
    double const reach = orb.column_mm - value;
    if (reach <= 0.0) return value;
    V const w = p - orb.center;
    double const distance = std::sqrt(dot(w, w));
    std::vector<std::uint16_t> const* list = nullptr;
    for (std::size_t t = k_cut_tier_deg.size(); t-- > 0;) {
        if (distance * std::sin(k_cut_tier_deg[t] * std::numbers::pi / 180.0) >= reach) {
            list = &orb.lists[t][thrusterClearanceCell(w)];
            break;
        }
    }
    auto const carve = [&](JetRay const& ray) {
        double const left = orb.column_mm - value;
        if (left <= 0.0) return;
        double const squared = rayDistanceSquared(ray, p, false);
        if (squared < left * left) value = orb.column_mm - std::sqrt(squared);
    };
    if (list == nullptr) {
        for (JetRay const& ray : orb.rays) carve(ray);
    } else {
        for (std::uint16_t const r : *list) carve(orb.rays[r]);
    }
    return value;
}

/// \brief The index in `parts` of the part `kind` on `side`; 0 when there is none (every suit body
///   has each part this file looks up: the yoke).
std::size_t partIndex(std::span<BodyPart const> parts, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].kind == kind && parts[i].side == side) return i;
    }
    return 0;
}

/// \brief Whether `pod` is a chest main whose cowl's up interval `[c.u + 2t, min(c.u + R + g + t,
///   floor)]` is at least `t` long (`packHasCowl`).
bool hasCowl(ThrusterGeometry const& pod, double floor) {
    if (thrusterBone(pod) != Bone::k_chest || !isMainRole(pod.role)) return false;
    double const t = k_pack_shell_mm;
    double const c = mmOf(pod.center.up);
    double const top = std::min(c + mmOf(pod.radius) + k_pack_orb_gap_mm + t, floor);
    return top - (c + (2.0 * t)) >= t;
}

/// \brief The cowls of `suit` in pod order (see `packBodyOutsideMm`).
std::vector<Box> buildCowls(suit::SuitType suit, BodyPart const& spine) {
    double const t = k_pack_shell_mm;
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const spine_bottom_half = spine.taper_bottom_half_right > 0 * mm
                                         ? mmOf(spine.taper_bottom_half_right)
                                         : mmOf(spine.half_extents.right);
    std::vector<Box> cowls;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (!hasCowl(pod, floor)) continue;
        V const c = pointOf(pod.center);
        double const reach = mmOf(pod.radius) + k_pack_orb_gap_mm + t;
        double const top = std::min(c.z + reach, floor);
        double const sigma = c.x < 0.0 ? -1.0 : 1.0;
        double const inner = std::min(std::fabs(c.x) - reach, spine_bottom_half - t);
        double const outer = std::fabs(c.x) + reach;
        cowls.push_back(Box{.low = {sigma > 0.0 ? inner : -outer, c.y + (2.0 * t), c.z + (2.0 * t)},
                            .high = {sigma > 0.0 ? outer : -inner, mmOf(spine.a.forward), top}});
    }
    return cowls;
}

/// \brief The bosses of `suit` in socket order (see `packBodyOutsideMm`).
std::vector<Box> buildBosses(suit::SuitType suit) {
    double const t = k_pack_shell_mm;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    BodyLandmarks const landmarks = bodyLandmarks(p);
    std::span<BodyPart const> const body = suitBody(suit);
    BodyPart const& yoke = body[partIndex(body, BodyPartKind::k_yoke, BodySide::k_center)];
    BodyPart const pack = integratedPackPart(suit);
    double const yoke_back = mmOf(p.yoke_forward - p.yoke_half.forward -
                                  drawnInflation(BodyPartKind::k_yoke, p.inflation));
    std::vector<Box> bosses;
    for (ArmSocket const& socket : armSockets(suit)) {
        double const j = socket.joint_radius_mm;
        V const root = fromArray(socket.root);
        V const bottom{root.x, root.y + k_socket_sink_mm, root.z - (k_socket_depth_share[0] * j)};
        if (bodyPartOutsideMm(yoke, bottom.x, bottom.y, bottom.z) < 0.0 ||
            bodyPartOutsideMm(pack, bottom.x, bottom.y, bottom.z) < 0.0) {
            continue;
        }
        double const w = (k_socket_radius_share[2] * j) + k_socket_radius_extra_mm[2] + t;
        bosses.push_back(
            Box{.low = {root.x - w, root.y + k_socket_sink_mm - (k_socket_radius_share[0] * j) - t,
                        mmOf(landmarks.backpack_top) - t},
                .high = {root.x + w, yoke_back + t, root.z - (k_socket_depth_share[1] * j)}});
    }
    return bosses;
}

/// \brief The ray of an orb at `center` with ball `radius` (mm) along unit `direction`.
JetRay rayOf(V const& center, double radius, V const& direction) {
    double const flame = k_pod_outlet_radius_share * radius;
    return JetRay{.origin = center + (direction * (k_pod_outlet_depth_share * radius)),
                  .direction = direction,
                  .column_mm = flame + mmOf(k_thruster_exhaust_margin) + k_pack_carve_extra_mm,
                  .flame_mm = flame + k_pack_carve_extra_mm};
}

/// \brief The allowed jets of every chest orb of `suit`, in pod then jet order.
std::vector<JetRay> buildRays(suit::SuitType suit) {
    std::vector<JetRay> rays;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        double const radius = mmOf(pod.radius);
        double const sigma = pod.side == ThrusterSide::k_left ? -1.0 : 1.0;
        V const center = pointOf(pod.center);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            JetDirection const& g = k_jet_directions[k];
            V const direction =
                normalized(V{sigma * static_cast<double>(g.out), static_cast<double>(g.forward),
                             static_cast<double>(g.up)});
            rays.push_back(rayOf(center, radius, direction));
        }
    }
    return rays;
}

/// \brief `bounds` grown to hold `box` grown by `grow`.
void include(PackBounds& bounds, Box const& box, double grow) {
    std::array<double, 3> const low = toArray(box.low);
    std::array<double, 3> const high = toArray(box.high);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], low[axis] - grow);
        bounds.high[axis] = std::max(bounds.high[axis], high[axis] + grow);
    }
}

double bodyOutsideMm(PackModel const& model, V const& p);

/// \brief Every cell representative of pod `index` of `suit` (centre `center`, ball `radius`) that
///   is open for its role (`thrusterCellOpen`), clears the body at `k_thruster_flame_length`
///   (`flameObstaclePart`) and that the pack body of `model` blocks, as cut rays, in cell order;
///   none whose direction is already one of `rays`.
std::vector<JetRay> blockedOpenRays(suit::SuitType suit, std::size_t index, PackModel const& model,
                                    std::span<JetRay const> rays) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    V const center = pointOf(pod.center);
    double const radius = mmOf(pod.radius);
    MilliMeterF64 const length{k_thruster_flame_length};
    auto const body = [&model](V const& q) {
        return bodyOutsideMm(model, V{std::fabs(q.x), q.y, q.z});
    };
    std::vector<JetRay> added;
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        V const direction = thrusterClearanceCellRepresentative(c);
        bool const known = std::ranges::any_of(rays, [&](JetRay const& ray) {
            return ray.direction.x == direction.x && ray.direction.y == direction.y &&
                   ray.direction.z == direction.z;
        });
        if (known || !thrusterCellOpen(suit, pod.role, pod.side, c)) continue;
        if (flameObstaclePart(suitBody(suit), center, pod.radius, direction, length).has_value()) {
            continue;
        }
        if (exhaustClearsSolid(center, pod.radius, direction, length, model.bounds.low,
                               model.bounds.high, body)) {
            continue;
        }
        added.push_back(rayOf(center, radius, direction));
    }
    return added;
}

/// \brief The model of `suit`.
PackModel buildModel(suit::SuitType suit) {
    PackModel model;
    model.spine = packSpinePart(suit);
    BodyProportions const& proportions = suitGeometry(suit).body_proportions;
    model.relief_forward = mmOf(bodyLandmarks(proportions).waist_back);
    model.relief_up = mmOf(proportions.abdomen_joint_up);
    model.cowls = buildCowls(suit, model.spine);
    model.bosses = buildBosses(suit);
    model.jets = buildRays(suit);
    model.brackets = packBrackets(suit);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (ThrusterGeometry const& pod : pods) {
        V const center = pointOf(pod.center);
        double const radius = mmOf(pod.radius);
        OrbCuts orb{.center = center,
                    .column_mm = rayOf(center, radius, V{0.0, 0.0, 1.0}).column_mm};
        if (thrusterBone(pod) == Bone::k_chest) {
            model.cavities.push_back(
                Cavity{.center = center, .radius_mm = radius + k_pack_orb_gap_mm});
            model.body_cut_max = std::max(model.body_cut_max, radius + k_pack_orb_gap_mm);
            U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (U32{1} << k)) != 0) continue;
                orb.rays.push_back(rayOf(center, radius, thrusterJetDirection(k, pod.side)));
            }
        }
        model.cuts.push_back(std::move(orb));
    }
    for (JetRay const& ray : model.jets) {
        model.body_cut_max = std::max(model.body_cut_max, ray.column_mm);
        model.bracket_cut_max = std::max(model.bracket_cut_max, ray.flame_mm);
    }
    double constexpr k_infinity = std::numeric_limits<double>::infinity();
    model.bounds = PackBounds{.low = {k_infinity, k_infinity, k_infinity},
                              .high = {-k_infinity, -k_infinity, -k_infinity}};
    std::size_t const cowl_terms = model.cowls.empty() ? 0 : 1;
    double const fold_reach =
        static_cast<double>(cowl_terms + model.bosses.size()) * k_pack_shell_mm / 4.0;
    V const spine_center = pointOf(model.spine.a);
    V const spine_half{
        std::max(mmOf(model.spine.half_extents.right), mmOf(model.spine.taper_bottom_half_right)),
        std::max(mmOf(model.spine.half_extents.forward),
                 mmOf(model.spine.taper_bottom_half_forward)),
        mmOf(model.spine.half_extents.up)};
    include(model.bounds, Box{.low = spine_center - spine_half, .high = spine_center + spine_half},
            fold_reach);
    for (Box const& cowl : model.cowls) include(model.bounds, cowl, fold_reach);
    for (Box const& boss : model.bosses) include(model.bounds, boss, fold_reach);
    for (PackBracket const& bracket : model.brackets) {
        double const fold = bracket.radius_mm / 2.0;
        for (std::array<double, 3> const& point :
             {bracket.orb, bracket.elbow, bracket.knee, bracket.foot}) {
            include(model.bounds, Box{.low = fromArray(point), .high = fromArray(point)},
                    bracket.radius_mm + fold);
        }
        for (std::array<double, 3> const& point : bracket.web) {
            include(model.bounds, Box{.low = fromArray(point), .high = fromArray(point)},
                    k_wing_web_half_mm + fold);
        }
        double const cup =
            mmOf(pods[bracket.pod].radius) + k_pack_orb_gap_mm + k_pack_shell_mm + fold;
        include(model.bounds, Box{.low = fromArray(bracket.orb), .high = fromArray(bracket.orb)},
                cup);
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        model.bounds.low[axis] -= k_pack_shell_mm / 4.0;
        model.bounds.high[axis] += k_pack_shell_mm / 4.0;
    }
    double const half_right = std::max(std::fabs(model.bounds.low[0]), model.bounds.high[0]);
    model.bounds.low[0] = -half_right;
    model.bounds.high[0] = half_right;
    for (OrbCuts& orb : model.cuts) indexCuts(orb);
    std::vector<std::vector<JetRay>> added(pods.size());
    for (std::size_t i = 0; i < pods.size(); ++i) {
        added[i] = blockedOpenRays(suit, i, model, model.cuts[i].rays);
    }
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (added[i].empty()) continue;
        model.cuts[i].rays.insert(model.cuts[i].rays.end(), added[i].begin(), added[i].end());
        indexCuts(model.cuts[i]);
    }
    return model;
}

/// \brief The model of `suit`, built once per suit.
PackModel const& cachedModel(suit::SuitType suit) {
    static std::array<PackModel, static_cast<std::size_t>(suit::SuitType::k_count)> const k_models{
        buildModel(suit::SuitType::k_light), buildModel(suit::SuitType::k_medium),
        buildModel(suit::SuitType::k_heavy)};
    return k_models[static_cast<std::size_t>(suit)];
}

/// \brief `packBodyOutsideMm` of `model` at `p` (`p.x >= 0`).
double bodyOutsideMm(PackModel const& model, V const& p) {
    double const t = k_pack_shell_mm;
    double united = -smoothMin(-bodyPartOutsideMm(model.spine, p.x, p.y, p.z),
                               reliefOutsideMm(model.relief_forward, model.relief_up, p), t);
    double cowls = std::numeric_limits<double>::infinity();
    for (Box const& cowl : model.cowls) {
        cowls = std::min(cowls, roundedBoxOutsideMm(cowl, t / 2.0, p));
    }
    if (!model.cowls.empty()) united = smoothMin(united, cowls, t);
    for (Box const& boss : model.bosses) {
        united = smoothMin(united, roundedBoxOutsideMm(boss, t / 2.0, p), t);
    }
    if (united >= model.body_cut_max + (2.0 * t)) return united;
    double hollow = -std::numeric_limits<double>::infinity();
    for (Cavity const& cavity : model.cavities) {
        V const offset = p - cavity.center;
        hollow = std::max(hollow, cavity.radius_mm - std::sqrt(dot(offset, offset)));
    }
    double const k = 2.0 * t;
    hollow = std::max({hollow, united - k, -k});
    for (OrbCuts const& orb : model.cuts) hollow = carveOrb(orb, p, hollow);
    return std::max(-smoothMin(-united, -hollow, k), -t);
}

/// \brief The brackets of `model` at `p` before the flame cuts.
double uncutBracketsMm(PackModel const& model, V const& p) {
    double united = std::numeric_limits<double>::infinity();
    for (PackBracket const& bracket : model.brackets) {
        V const orb = fromArray(bracket.orb);
        V const elbow = fromArray(bracket.elbow);
        V const knee = fromArray(bracket.knee);
        V const foot = fromArray(bracket.foot);
        double const r = bracket.radius_mm;
        double tube = capsuleOutsideMm(p, orb, elbow, r);
        if (bracket.knee != bracket.elbow) {
            tube = smoothMin(tube, capsuleOutsideMm(p, elbow, knee, r), r / 2.0);
        }
        united = std::min(united, smoothMin(tube, capsuleOutsideMm(p, knee, foot, r), r / 2.0));
    }
    return united;
}

/// \brief `value` with every allowed jet's flame cut of `model` (the brackets' cuts).
double flameCutMm(PackModel const& model, V const& p, double value) {
    if (value >= model.bracket_cut_max) return value;
    return carvedMm(value, model.jets, p, [](JetRay const& ray) { return ray.flame_mm; }, true);
}

/// \brief `packBracketsOutsideMm` of `model` at `p` (`p.x >= 0`).
double bracketsOutsideMm(PackModel const& model, V const& p) {
    return flameCutMm(model, p, uncutBracketsMm(model, p));
}

}  // namespace

BodyPart packSpinePart(suit::SuitType suit) {
    BodyLandmarks const landmarks = bodyLandmarks(suitGeometry(suit).body_proportions);
    std::optional<MilliMeterI32> bottom;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest || !isMainRole(pod.role)) continue;
        bottom = bottom.has_value() ? std::min(*bottom, pod.center.up) : pod.center.up;
    }
    I32 lowered = (landmarks.backpack_bottom - bottom.value_or(landmarks.backpack_bottom))
                      .numerical_value_in(mm);
    if (lowered % 2 != 0) lowered += 1;
    BodyPart spine = integratedPackPart(suit);
    spine.a.up -= (lowered / 2) * mm;
    spine.half_extents.up += (lowered / 2) * mm;
    return spine;
}

std::vector<PackBracket> packBrackets(suit::SuitType suit) {
    SuitGeometry const& geometry = suitGeometry(suit);
    BodyProportions const& p = geometry.body_proportions;
    BodyLandmarks const landmarks = bodyLandmarks(p);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ArmSocket> const sockets = armSockets(suit);
    std::array<double, 2> const arm_radii{mmOf(geometry.arm.segment_radius),
                                          mmOf(geometry.carriers.large_arm.segment_radius)};
    std::vector<PackBracket> brackets;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_shoulder) continue;
        V const c = pointOf(pods[i].center);
        double const sigma = c.x < 0.0 ? -1.0 : 1.0;
        double const radius = mmOf(pods[i].radius);
        double const r_s = k_thruster_stalk_radius_share * radius;
        double arm_x = 0.0;
        double knee_up = c.z;
        bool arm_side = false;
        for (std::size_t s = 0; s < sockets.size() && s < arm_radii.size(); ++s) {
            double const root_right = sockets[s].root[0];
            if (sigma * root_right <= 0.0) continue;
            double const clear = arm_radii[s] + r_s + k_pack_clear_mm;
            arm_side = true;
            arm_x = std::max(arm_x, std::fabs(root_right) + clear);
            knee_up = std::min(knee_up, sockets[s].root[2] - clear);
        }
        double const elbow_x = std::max(std::fabs(c.x) - (radius + r_s + k_pack_clear_mm), arm_x);
        std::array<double, 3> const elbow{sigma * elbow_x, c.y, c.z};
        std::array<double, 3> const foot{sigma * (mmOf(p.backpack_top_half_right) - r_s),
                                         mmOf(landmarks.backpack_rear) + (2.0 * r_s),
                                         mmOf(landmarks.backpack_top) - r_s};
        std::array<double, 3> const knee =
            arm_side ? std::array<double, 3>{sigma * elbow_x, foot[1], knee_up} : elbow;
        brackets.push_back(PackBracket{.pod = i,
                                       .orb = toArray(c),
                                       .elbow = elbow,
                                       .knee = knee,
                                       .foot = foot,
                                       .radius_mm = r_s,
                                       .web = {toArray(c), elbow, knee != elbow ? knee : foot}});
    }
    return brackets;
}

double packBodyOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return bodyOutsideMm(cachedModel(suit), V{std::fabs(r), f, u});
}

double packBracketsOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return bracketsOutsideMm(cachedModel(suit), V{std::fabs(r), f, u});
}

double packShellOutsideMm(suit::SuitType suit, double r, double f, double u) {
    PackModel const& model = cachedModel(suit);
    V const p{std::fabs(r), f, u};
    double const body = bodyOutsideMm(model, p);
    double const brackets = uncutBracketsMm(model, p);
    if (brackets >= body + k_pack_shell_mm) return body;
    return flameCutMm(model, p, smoothMin(body, brackets, k_pack_shell_mm));
}

bool packHasCowl(suit::SuitType suit, std::size_t pod) {
    return hasCowl(suitThrusters(suit)[pod], mmOf(suitGeometry(suit).stow_floor_up));
}

PackBounds packShellBounds(suit::SuitType suit) { return cachedModel(suit).bounds; }

}  // namespace unbound
