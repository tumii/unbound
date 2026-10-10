#include "src/unbound/animation/arm_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;
using P = Vec3<double>;

/// \brief Samples per segment axis, ends included.
constexpr int k_segment_samples = 41;

/// \brief Grid points per edge of a box face.
constexpr int k_face_grid = 5;

/// \brief Mantle samples of a round part: around and along.
constexpr int k_mantle_around = 16;
constexpr int k_mantle_along = 9;

/// \brief The head and jaw margin of the hang's arm (`ArmGeometry` clause (c)'s 20 mm).
constexpr double k_head_margin_mm = 20.0;

/// \brief The idle tilt rule's two 10 mm margins together.
constexpr double k_idle_margin_mm = 20.0;

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The body-frame offset `o` as a model-frame point.
Vec3<Length> pointOf(FrameOffsetMm o) {
    return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
}

/// \brief `|v|`.
double lengthOf(P const& v) { return std::sqrt(dot(v, v)); }

/// \brief The identity chest: the model frame's axes.
BoneFrame identityChest() {
    return BoneFrame{
        .origin = {}, .right = {1.0, 0.0, 0.0}, .forward = {0.0, 1.0, 0.0}, .up = {0.0, 0.0, 1.0}};
}

/// \brief One posed gun part in untyped mm: centre, axes, half extents (x right, y up, z forward)
///   and a bounding radius.
struct Part {
    WeaponPartShape shape;
    P center;
    P forward;
    P right;
    P up;
    P half;
    double bound;
};

/// \brief `pose` as a `Part` in untyped mm, with its bounding radius.
Part partOf(WeaponPartPose const& pose) {
    P const h = mmOf(pose.pose.half_extents);
    double const radial =
        pose.shape == WeaponPartShape::k_box ? std::hypot(h.x, h.y) : std::max(h.x, h.y);
    return Part{
        pose.shape, mmOf(pose.pose.center), pose.pose.forward, pose.pose.right, pose.pose.up,
        h,          std::hypot(radial, h.z)};
}

/// \brief The signed distance (mm, negative inside) of `p` to `part`: a box's exact distance, a
///   cylinder's exact distance, a frustum as the cylinder of its larger radius.
double partDistanceMm(Part const& part, P const& p) {
    P const d = p - part.center;
    double const z = dot(d, part.forward);
    double qx = 0.0;
    double qy = 0.0;
    if (part.shape == WeaponPartShape::k_box) {
        qx = std::abs(dot(d, part.right)) - part.half.x;
        qy = std::abs(dot(d, part.up)) - part.half.y;
    } else {
        double const radius = std::max(part.half.x, part.half.y);
        P const radial = d - part.forward * z;
        qx = lengthOf(radial) - radius;
        qy = qx;
    }
    double const qz = std::abs(z) - part.half.z;
    double const ox = std::max(qx, 0.0);
    double const oy = part.shape == WeaponPartShape::k_box ? std::max(qy, 0.0) : 0.0;
    double const oz = std::max(qz, 0.0);
    double const outside = std::sqrt((ox * ox) + (oy * oy) + (oz * oz));
    double const inside = std::min(std::max({qx, qy, qz}), 0.0);
    return outside + inside;
}

/// \brief The surface samples of `part`: a box on a 5 x 5 grid per face (edges included); a
///   cylinder or frustum 16 around x 9 along its mantle plus each cap's centre.
std::vector<P> partSamples(Part const& part) {
    std::vector<P> points;
    if (part.shape == WeaponPartShape::k_box) {
        points.reserve(6 * k_face_grid * k_face_grid);
        std::array<P, 3> const axes = {part.right, part.up, part.forward};
        std::array<double, 3> const half = {part.half.x, part.half.y, part.half.z};
        for (std::size_t normal = 0; normal < 3; ++normal) {
            std::size_t const a = (normal + 1) % 3;
            std::size_t const b = (normal + 2) % 3;
            for (double const sign : {-1.0, 1.0}) {
                for (int i = 0; i < k_face_grid; ++i) {
                    for (int j = 0; j < k_face_grid; ++j) {
                        double const sa = -half[a] + (2.0 * half[a] * i / (k_face_grid - 1));
                        double const sb = -half[b] + (2.0 * half[b] * j / (k_face_grid - 1));
                        points.push_back(part.center + axes[normal] * (sign * half[normal]) +
                                         axes[a] * sa + axes[b] * sb);
                    }
                }
            }
        }
        return points;
    }
    points.reserve((k_mantle_around * k_mantle_along) + 2);
    double const front = part.half.x;
    double const rear = part.shape == WeaponPartShape::k_frustum ? part.half.y : part.half.x;
    for (int k = 0; k < k_mantle_along; ++k) {
        double const share = static_cast<double>(k) / (k_mantle_along - 1);
        double const z = -part.half.z + (2.0 * part.half.z * share);
        double const radius = rear + ((front - rear) * share);
        for (int i = 0; i < k_mantle_around; ++i) {
            double const angle = 2.0 * std::numbers::pi * i / k_mantle_around;
            points.push_back(part.center + part.forward * z +
                             part.right * (radius * std::cos(angle)) +
                             part.up * (radius * std::sin(angle)));
        }
    }
    points.push_back(part.center + part.forward * part.half.z);
    points.push_back(part.center - part.forward * part.half.z);
    return points;
}

/// \brief The posed parts of a gun and their samples.
struct Gun {
    std::vector<Part> parts;
    std::vector<std::vector<P>> samples;
};

/// \brief The parts of `poses` and their surface samples.
Gun gunOf(WeaponPartPoses const& poses) {
    Gun gun;
    for (std::size_t i = 0; i < poses.count; ++i) {
        gun.parts.push_back(partOf(poses.parts[i]));
        gun.samples.push_back(partSamples(gun.parts.back()));
    }
    return gun;
}

/// \brief Whether any sample of `gun` lies strictly inside a part of `other`.
bool gunInsideGun(Gun const& gun, Gun const& other) {
    for (std::size_t i = 0; i < gun.parts.size(); ++i) {
        for (Part const& part : other.parts) {
            if (lengthOf(gun.parts[i].center - part.center) >= gun.parts[i].bound + part.bound)
                continue;
            for (P const& p : gun.samples[i]) {
                if (partDistanceMm(part, p) < 0.0) return true;
            }
        }
    }
    return false;
}

/// \brief Whether any of `points` lies within `margin` of a part of `gun`, ignoring points within
///   `ignore_radius` of `ignore_center`.
bool nearGun(std::span<P const> points, Gun const& gun, double margin, P const& ignore_center,
             double ignore_radius) {
    for (P const& p : points) {
        if (lengthOf(p - ignore_center) < ignore_radius) continue;
        for (Part const& part : gun.parts) {
            if (lengthOf(p - part.center) >= part.bound + margin) continue;
            if (partDistanceMm(part, p) < margin) return true;
        }
    }
    return false;
}

/// \brief One body part with its bounding sphere and its index in `buildBody` order.
struct BodySolid {
    BodyPart part;
    P center;
    double bound;
    std::size_t index;
};

/// \brief The body-frame offset `o` as an untyped mm point.
P pointMm(FrameOffsetMm o) {
    return P{static_cast<double>(o.right.numerical_value_in(mm)),
             static_cast<double>(o.forward.numerical_value_in(mm)),
             static_cast<double>(o.up.numerical_value_in(mm))};
}

/// \brief `part` (index `index`) with a bounding sphere: a sphere's own, a capsule's around its
///   axis' midpoint, an ellipsoid's or box's around its centre.
BodySolid solidOf(BodyPart const& part, std::size_t index) {
    double const radius = static_cast<double>(part.radius.numerical_value_in(mm));
    P const a = pointMm(part.a);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return {part, a, radius, index};
        case BodyPartShape::k_capsule: {
            P const b = pointMm(part.b);
            double const reach =
                std::max(radius, static_cast<double>(part.end_radius.numerical_value_in(mm)));
            return {part, (a + b) * 0.5, (lengthOf(b - a) * 0.5) + reach, index};
        }
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            P h = pointMm(part.half_extents);
            h.x = std::max(
                h.x, static_cast<double>(part.taper_bottom_half_right.numerical_value_in(mm)));
            h.y = std::max(
                h.y, static_cast<double>(part.taper_bottom_half_forward.numerical_value_in(mm)));
            return {part, a, lengthOf(h), index};
        }
    }
    return {part, a, radius, index};
}

/// \brief Whether `kind` is a human arm part (`k_upper_arm`, `k_elbow_joint`, `k_forearm`,
///   `k_hand`), left out of the layout's body.
bool isHumanArmKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief The parts of `layer` without the human arm kinds, in order, with their indices.
std::vector<BodySolid> bodySolids(std::array<BodyPart, k_body_part_max> const& layer) {
    std::vector<BodySolid> solids;
    for (std::size_t i = 0; i < layer.size(); ++i) {
        if (isHumanArmKind(layer[i].kind)) continue;
        solids.push_back(solidOf(layer[i], i));
    }
    return solids;
}

/// \brief `bodyPartOutsideMm` of `solid` at `p`.
double outsideMm(BodySolid const& solid, P const& p) {
    return bodyPartOutsideMm(solid.part, p.x, p.y, p.z);
}

/// \brief The arm's mount region: samples within `radius` of `root` do not count against the parts
///   listed in `parts` (the body parts the root itself lies within the segment radius of).
struct MountRegion {
    P root;
    double radius;
    std::vector<std::size_t> parts;
};

/// \brief The mount region of an arm rooted at `root` with segment radius `r`: radius `2 r`, the
///   parts of `body` other than `k_backpack` whose `bodyPartOutsideMm` at `root` is below `r`.
MountRegion mountRegionOf(std::vector<BodySolid> const& body, P const& root, double r) {
    MountRegion region{.root = root, .radius = 2.0 * r, .parts = {}};
    for (BodySolid const& solid : body) {
        if (solid.part.kind == BodyPartKind::k_backpack) continue;
        if (outsideMm(solid, root) < r) region.parts.push_back(solid.index);
    }
    return region;
}

/// \brief Whether `p` is a sample `region` exempts from `solid`.
bool exempt(MountRegion const& region, BodySolid const& solid, P const& p) {
    return lengthOf(p - region.root) < region.radius &&
           std::find(region.parts.begin(), region.parts.end(), solid.index) != region.parts.end();
}

/// \brief The first solid of `body` (in order, `k_backpack` excepted) that any of `points` lies
///   within `margin` of (`bodyPartOutsideMm < margin`), samples `region` exempts excepted, as its
///   index.
std::optional<std::size_t> firstBodyNear(std::vector<BodySolid> const& body,
                                         std::span<P const> points, double margin,
                                         MountRegion const& region) {
    for (BodySolid const& solid : body) {
        if (solid.part.kind == BodyPartKind::k_backpack) continue;
        for (P const& p : points) {
            if (exempt(region, solid, p)) continue;
            if (lengthOf(p - solid.center) >= solid.bound + margin) continue;
            if (outsideMm(solid, p) < margin) return solid.index;
        }
    }
    return std::nullopt;
}

/// \brief The indices of every solid of `body` (`k_backpack` excepted) that any of `points` lies
///   within `margin` of, samples `region` exempts excepted; `head_margin` applies instead to
///   `k_head` and `k_jaw` when larger.
std::vector<std::size_t> bodiesNear(std::vector<BodySolid> const& body, std::span<P const> points,
                                    double margin, double head_margin, MountRegion const& region) {
    std::vector<std::size_t> hits;
    for (BodySolid const& solid : body) {
        if (solid.part.kind == BodyPartKind::k_backpack) continue;
        bool const head =
            solid.part.kind == BodyPartKind::k_head || solid.part.kind == BodyPartKind::k_jaw;
        double const reach = head ? std::max(margin, head_margin) : margin;
        for (P const& p : points) {
            if (exempt(region, solid, p)) continue;
            if (lengthOf(p - solid.center) >= solid.bound + reach) continue;
            if (outsideMm(solid, p) < reach) {
                hits.push_back(solid.index);
                break;
            }
        }
    }
    return hits;
}

/// \brief The indices of every solid of `body` a sample of `gun` lies strictly inside.
std::vector<std::size_t> bodiesHitByGun(std::vector<BodySolid> const& body, Gun const& gun,
                                        bool first_only) {
    std::vector<std::size_t> hits;
    for (BodySolid const& solid : body) {
        bool hit = false;
        for (std::size_t i = 0; i < gun.parts.size() && !hit; ++i) {
            if (lengthOf(gun.parts[i].center - solid.center) >= gun.parts[i].bound + solid.bound) {
                continue;
            }
            for (P const& p : gun.samples[i]) {
                if (lengthOf(p - solid.center) >= solid.bound) continue;
                if (outsideMm(solid, p) < 0.0) {
                    hit = true;
                    break;
                }
            }
        }
        if (!hit) continue;
        hits.push_back(solid.index);
        if (first_only) break;
    }
    return hits;
}

/// \brief One thruster orb: centre and radius, mm.
struct Orb {
    P center;
    double radius;
};

/// \brief The orbs of `suitThrusters(suit)` in order.
std::vector<Orb> orbsOf(suit::SuitType suit) {
    std::vector<Orb> orbs;
    for (ThrusterGeometry const& orb : suitThrusters(suit)) {
        orbs.push_back(
            {pointMm(orb.center), static_cast<double>(orb.radius.numerical_value_in(mm))});
    }
    return orbs;
}

/// \brief The indices of every orb any of `points` lies within `margin + radius` of.
std::vector<std::size_t> orbsNear(std::vector<Orb> const& orbs, std::span<P const> points,
                                  double margin, bool first_only) {
    std::vector<std::size_t> hits;
    for (std::size_t k = 0; k < orbs.size(); ++k) {
        for (P const& p : points) {
            if (lengthOf(p - orbs[k].center) < orbs[k].radius + margin) {
                hits.push_back(k);
                break;
            }
        }
        if (first_only && !hits.empty()) break;
    }
    return hits;
}

/// \brief The indices of every orb a sample of `gun` lies strictly inside (only the first when
///   `first_only`).
std::vector<std::size_t> orbsHitByGun(std::vector<Orb> const& orbs, Gun const& gun,
                                      bool first_only) {
    std::vector<std::size_t> hits;
    for (std::size_t k = 0; k < orbs.size(); ++k) {
        bool hit = false;
        for (std::size_t i = 0; i < gun.parts.size() && !hit; ++i) {
            if (lengthOf(gun.parts[i].center - orbs[k].center) >=
                gun.parts[i].bound + orbs[k].radius) {
                continue;
            }
            for (P const& p : gun.samples[i]) {
                if (lengthOf(p - orbs[k].center) < orbs[k].radius) {
                    hit = true;
                    break;
                }
            }
        }
        if (!hit) continue;
        hits.push_back(k);
        if (first_only) break;
    }
    return hits;
}

/// \brief 41 samples along each segment of `joints` (consecutive pairs), mm.
std::vector<P> segmentSamples(std::span<Vec3<Length> const> joints) {
    std::vector<P> points;
    for (std::size_t s = 0; s + 1 < joints.size(); ++s) {
        P const a = mmOf(joints[s]);
        P const b = mmOf(joints[s + 1]);
        for (int k = 0; k < k_segment_samples; ++k) {
            points.push_back(a + (b - a) * (static_cast<double>(k) / (k_segment_samples - 1)));
        }
    }
    return points;
}

/// \brief The stow solids of `stows` as gun parts (boxes), per stow.
std::vector<Gun> stowGuns(std::vector<ArmLayoutStow> const& stows) {
    std::vector<Gun> guns;
    for (ArmLayoutStow const& stow : stows) {
        Gun gun;
        for (std::size_t i = 0; i < stow.solid_count; ++i) {
            gun.parts.push_back(partOf(WeaponPartPose{WeaponPartShape::k_box, stow.solids[i]}));
            gun.samples.push_back(partSamples(gun.parts.back()));
        }
        guns.push_back(gun);
    }
    return guns;
}

/// \brief The carrier of the weapon arm on `side`: `k_arm` (+1) or `k_large` (-1).
Category carrierFor(double side) { return side > 0.0 ? Category::k_arm : Category::k_large; }

/// \brief `o` on `side`: itself for +1, `mirroredAcrossRight(o)` for -1.
FrameOffsetMm sided(FrameOffsetMm o, double side) {
    return side > 0.0 ? o : mirroredAcrossRight(o);
}

/// \brief The hanging half extents of `w`: the launcher's for `k_grapple`, else the folded
///   envelope.
Vec3<Length> hangHalfExtents(weapon::WeaponType w) {
    return weaponFrameVec(w == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                             : weaponFoldedHalfExtents(w));
}

/// \brief The arm-gun sets of every suit and side, built once.
struct GunSets {
    std::array<
        std::array<weapon::WeaponType, static_cast<std::size_t>(weapon::WeaponType::k_count)>, 6>
        types{};
    std::array<std::size_t, 6> counts{};
};

/// \brief The arm-gun set of every suit and side as `armGunSet` documents, index `2 suit + (side
///   < 0)`.
constexpr GunSets buildGunSets() {
    GunSets sets{};
    for (std::size_t s = 0; s < 3; ++s) {
        auto const suit = static_cast<suit::SuitType>(s);
        bool const large = suit::describe(suit).capacity.large > 0;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            Category const c = weapon::category(w);
            bool const plus = w == weapon::WeaponType::k_railgun ||
                              w == weapon::WeaponType::k_grapple ||
                              (c == Category::k_small && w != weapon::WeaponType::k_ball_launcher);
            if (plus) sets.types[2 * s][sets.counts[2 * s]++] = w;
            bool const minus = large && (c == Category::k_large || c == Category::k_medium);
            if (minus) sets.types[(2 * s) + 1][sets.counts[(2 * s) + 1]++] = w;
        }
    }
    return sets;
}

/// \brief The arm-gun sets, built at compile time.
constexpr GunSets k_gun_sets = buildGunSets();

/// \brief `violations` sorted, duplicates removed.
void sortUnique(std::vector<ArmViolation>& violations) {
    std::sort(violations.begin(), violations.end());
    violations.erase(std::unique(violations.begin(), violations.end()), violations.end());
}

/// \brief `side` as +1 or -1.
I32 sideOf(double side) { return side > 0.0 ? 1 : -1; }

/// \brief The distance (mm) from `p` to the segment `a`-`b`.
double segmentDistanceMm(P const& p, P const& a, P const& b) {
    P const ab = b - a;
    double const length_sq = dot(ab, ab);
    double const t = length_sq > 0.0 ? std::clamp(dot(p - a, ab) / length_sq, 0.0, 1.0) : 0.0;
    return lengthOf(p - (a + ab * t));
}

/// \brief Whether any of `points` lies within `margin` of a segment of the chain `joints`.
bool nearChain(std::span<P const> points, std::span<Vec3<Length> const> joints, double margin) {
    for (std::size_t j = 0; j + 1 < joints.size(); ++j) {
        P const a = mmOf(joints[j]);
        P const b = mmOf(joints[j + 1]);
        for (P const& p : points) {
            if (segmentDistanceMm(p, a, b) < margin) return true;
        }
    }
    return false;
}

/// \brief Whether any surface sample of `gun` lies within `margin` of a segment of `joints`.
bool gunNearChain(Gun const& gun, std::span<Vec3<Length> const> joints, double margin) {
    for (std::vector<P> const& samples : gun.samples) {
        if (nearChain(samples, joints, margin)) return true;
    }
    return false;
}

/// \brief The angle in degrees between the unit vectors `a` and `b`.
double angleDeg(P const& a, P const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

/// \brief The fixed inputs of one ready path of the model (`armLayoutReady`).
struct ReadyInputs {
    ArmLayoutHang hang;
    ArmLayoutDrawn drawn;
    WeaponPart rail;
    Vec3<Length> root;
    Length l;
    Length hang_slide;
    Length drawn_slide;
    Vec3<Length> via;
    Vec3<double> via_hint;
};

/// \brief The inputs of `armLayoutReady` for gun `w` on `side` at `pitch_deg`.
ReadyInputs readyInputs(ArmLayout const& layout, suit::SuitType suit, weapon::WeaponType w,
                        double side, double pitch_deg) {
    ArmLayoutDrawn const drawn = armLayoutDrawn(layout, suit, w, side, pitch_deg);
    WeaponPart const rail = *weaponRail(w, carrierFor(side));
    Vec3<Length> const root = pointOf(sided(layout.root, side));
    Length const l = MilliMeterF64{layout.segment_length};
    Length const comfort = (l + l) * (1.0 - k_rail_arm_soft_reach_band);
    Vec3<Length> const half = hangHalfExtents(w);
    WeaponAim const aim = armLayoutAim(suit, pitch_deg);
    double const elevation_deg =
        std::asin(std::clamp(aim.frame.z, -1.0, 1.0)) * 180.0 / std::numbers::pi;
    FrameOffsetMm const via = detail::armReadyViaOffset(layout.ready, elevation_deg, side);
    return ReadyInputs{.hang = armLayoutHang(layout, suit, w, side),
                       .drawn = drawn,
                       .rail = rail,
                       .root = root,
                       .l = l,
                       .hang_slide = railHangSlide(rail, half, layout.hang.rear_drop),
                       .drawn_slide = railReachSlide(root, comfort, drawn.held, rail),
                       .via = pointOf(via),
                       .via_hint = railArmFireHint(
                           identityChest(),
                           side > 0.0 ? layout.ready.via_hint : layout.ready.large_via_hint, side)};
}

/// \brief The ready pose of `in` at `tau`.
ArmReadyPose readyAt(ReadyInputs const& in, double tau) {
    return armReadySolve(identityChest(), in.root, in.l, in.hang.joint, in.hang.gun, in.hang_slide,
                         in.drawn.held, in.drawn_slide, in.rail, in.via, in.via_hint, in.drawn.hint,
                         tau);
}

/// \brief The clip samples of a ready path: `tau = k / k_ready_clip_steps`, `k = 1 ..
///   k_ready_clip_steps - 1`.
constexpr int k_ready_clip_steps = 40;

/// \brief The evenness samples of a ready path: `tau = k / k_ready_even_steps`, `k = 0 ..
///   k_ready_even_steps`.
constexpr int k_ready_even_steps = 100;

/// \brief The pitches of the lockstep switch check (`k_gun_gun_moving`).
constexpr std::array<I32, 3> k_lockstep_pitches{-89, 0, 89};

/// \brief One posed ready sample of the model: the gun's parts and the arm's segment samples and
///   joints.
struct ReadySample {
    Gun gun;
    std::vector<P> arm;
    std::array<Vec3<Length>, 3> joint;
};

/// \brief The posed sample of `pose` for gun `w` on `side` at progress `tau` (parts open by `tau`).
ReadySample sampleOf(ArmReadyPose const& pose, weapon::WeaponType w, double side, double tau) {
    return ReadySample{
        .gun = gunOf(weaponPartPoses(pose.gun, w, 0.0, 1.0 - tau, 0.0, carrierFor(side))),
        .arm = segmentSamples(pose.joint),
        .joint = pose.joint};
}

/// \brief Whether two posed samples clash (`k_gun_gun_moving`): a gun sample of one
///   strictly inside the other gun, or an arm sample of one within `r` of the other gun or of the
///   other arm's segments.
bool samplesClash(ReadySample const& a, ReadySample const& b, double r) {
    if (gunInsideGun(a.gun, b.gun) || gunInsideGun(b.gun, a.gun)) return true;
    if (nearGun(a.arm, b.gun, r, P{}, -1.0) || nearGun(b.arm, a.gun, r, P{}, -1.0)) return true;
    return nearChain(a.arm, b.joint, r);
}

/// \brief The ready violations of `layout` (`armReadyViolations`), stopping once more than `limit`
///   are recorded.
std::vector<ArmViolation> collectReady(ArmLayout const& layout, suit::SuitType suit,
                                       std::size_t limit) {
    std::vector<BodySolid> const body = bodySolids(suitGeometry(suit).body);
    std::vector<Orb> const orbs = orbsOf(suit);
    std::vector<Gun> const stows = stowGuns(armLayoutStows(suit));
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    Length const l = MilliMeterF64{layout.segment_length};
    double const comfort_mm = 2.0 * l.numerical_value_in(mm) * (1.0 - k_rail_arm_soft_reach_band);
    bool const both = !armGunSet(suit, 1.0).empty() && !armGunSet(suit, -1.0).empty();
    std::array<std::vector<Gun>, 2> resting_guns;
    std::array<std::array<Vec3<Length>, 3>, 2> resting_arms{};
    for (std::size_t s = 0; s < 2; ++s) {
        double const side = s == 0 ? 1.0 : -1.0;
        for (weapon::WeaponType const w : armGunSet(suit, side)) {
            ArmLayoutHang const hang = armLayoutHang(layout, suit, w, side);
            resting_guns[s].push_back(
                gunOf(weaponPartPoses(hang.gun, w, 0.0, 1.0, 0.0, carrierFor(side))));
            resting_arms[s] = hang.joint;
        }
    }
    std::vector<ArmViolation> violations;
    for (std::size_t s = 0; s < 2; ++s) {
        double const side = s == 0 ? 1.0 : -1.0;
        std::size_t const other = 1 - s;
        for (weapon::WeaponType const w : armGunSet(suit, side)) {
            for (I32 const pitch : k_arm_ready_pitches) {
                ReadyInputs const in = readyInputs(layout, suit, w, side, pitch);
                MountRegion const mount = mountRegionOf(body, mmOf(in.root), r);
                std::array<bool, 16> seen{};
                auto const add = [&](ArmViolationKind kind, std::size_t obstacle) {
                    std::size_t const k = toUnderlying(kind);
                    if (seen[k]) return;
                    seen[k] = true;
                    violations.push_back({sideOf(side), w, pitch, kind, obstacle});
                };
                auto const pending = [&](ArmViolationKind kind) {
                    return !seen[toUnderlying(kind)];
                };
                for (int k = 1; k < k_ready_clip_steps; ++k) {
                    double const tau = static_cast<double>(k) / k_ready_clip_steps;
                    ArmReadyPose const pose = readyAt(in, tau);
                    P const reach = mmOf(railClawAnchor(pose.gun, in.rail, pose.slide) - in.root);
                    double const reach_mm = lengthOf(reach);
                    if (reach_mm > comfort_mm) add(ArmViolationKind::k_unreached, 0);
                    if (reach_mm > 0.0 &&
                        angleDeg(pose.hint, reach * (1.0 / reach_mm)) < k_arm_hint_chord_min_deg) {
                        add(ArmViolationKind::k_hint_chord, 0);
                    }
                    ReadySample const sample = sampleOf(pose, w, side, tau);
                    if (pending(ArmViolationKind::k_arm_body)) {
                        if (std::optional<std::size_t> const hit =
                                firstBodyNear(body, sample.arm, r, mount)) {
                            add(ArmViolationKind::k_arm_body, *hit);
                        }
                    }
                    if (pending(ArmViolationKind::k_arm_orb)) {
                        std::vector<std::size_t> const hits = orbsNear(orbs, sample.arm, r, true);
                        if (!hits.empty()) add(ArmViolationKind::k_arm_orb, hits.front());
                    }
                    if (pending(ArmViolationKind::k_arm_stow)) {
                        for (std::size_t k_stow = 0; k_stow < stows.size(); ++k_stow) {
                            if (nearGun(sample.arm, stows[k_stow], r, P{}, -1.0)) {
                                add(ArmViolationKind::k_arm_stow, k_stow);
                                break;
                            }
                        }
                    }
                    if (pending(ArmViolationKind::k_arm_gun) &&
                        nearGun(sample.arm, sample.gun, r, mmOf(pose.joint[2]), 2.0 * r)) {
                        add(ArmViolationKind::k_arm_gun, 0);
                    }
                    if (pending(ArmViolationKind::k_gun_body)) {
                        std::vector<std::size_t> const hits =
                            bodiesHitByGun(body, sample.gun, true);
                        if (!hits.empty()) add(ArmViolationKind::k_gun_body, hits.front());
                    }
                    if (pending(ArmViolationKind::k_gun_orb)) {
                        std::vector<std::size_t> const hits = orbsHitByGun(orbs, sample.gun, true);
                        if (!hits.empty()) add(ArmViolationKind::k_gun_orb, hits.front());
                    }
                    if (pending(ArmViolationKind::k_gun_stow)) {
                        for (std::size_t k_stow = 0; k_stow < stows.size(); ++k_stow) {
                            if (gunInsideGun(sample.gun, stows[k_stow])) {
                                add(ArmViolationKind::k_gun_stow, k_stow);
                                break;
                            }
                        }
                    }
                    if (!both) continue;
                    if (pending(ArmViolationKind::k_gun_gun)) {
                        bool const near_arm = gunNearChain(sample.gun, resting_arms[other], r);
                        for (std::size_t g = 0; g < resting_guns[other].size(); ++g) {
                            if (near_arm || gunInsideGun(sample.gun, resting_guns[other][g])) {
                                add(ArmViolationKind::k_gun_gun, g);
                                break;
                            }
                        }
                    }
                    if (pending(ArmViolationKind::k_arm_other)) {
                        bool const near_arm = nearChain(sample.arm, resting_arms[other], 2.0 * r);
                        for (std::size_t g = 0; g < resting_guns[other].size(); ++g) {
                            if (near_arm ||
                                nearGun(sample.arm, resting_guns[other][g], r, P{}, -1.0)) {
                                add(ArmViolationKind::k_arm_other, g);
                                break;
                            }
                        }
                    }
                }

                std::array<ArmReadyPose, k_ready_even_steps + 1> path{};
                for (int k = 0; k <= k_ready_even_steps; ++k) {
                    path[static_cast<std::size_t>(k)] =
                        readyAt(in, static_cast<double>(k) / k_ready_even_steps);
                }
                std::array<std::array<double, k_ready_even_steps>, 6> steps{};
                for (std::size_t k = 0; k < k_ready_even_steps; ++k) {
                    ArmReadyPose const& a = path[k];
                    ArmReadyPose const& b = path[k + 1];
                    steps[0][k] = angleDeg(normalized(a.joint[1] - a.joint[0]),
                                           normalized(b.joint[1] - b.joint[0]));
                    steps[1][k] = angleDeg(normalized(a.joint[2] - a.joint[1]),
                                           normalized(b.joint[2] - b.joint[1]));
                    steps[2][k] = angleDeg(a.gun.forward, b.gun.forward);
                    steps[3][k] = angleDeg(a.gun.up, b.gun.up);
                    steps[4][k] = lengthOf(mmOf(b.gun.center - a.gun.center));
                    steps[5][k] = lengthOf(mmOf(b.joint[2] - a.joint[2]));
                }
                std::array<double, 6> totals{};
                for (std::size_t q = 0; q < steps.size(); ++q) {
                    for (double const step : steps[q]) totals[q] += step;
                    double const floor = q < 4 ? 0.5 : 1.0;
                    double const bound = (2.0 * totals[q] / k_ready_even_steps) + floor;
                    if (std::any_of(steps[q].begin(), steps[q].end(),
                                    [&](double step) { return step > bound; })) {
                        add(ArmViolationKind::k_uneven, q);
                    }
                }
                double const gun_straight =
                    lengthOf(mmOf(in.drawn.held.center - in.hang.gun.center));
                double const effector_straight = lengthOf(mmOf(
                    railClawAnchor(in.drawn.held, in.rail, in.drawn_slide) - in.hang.joint[2]));
                if (totals[4] > (2.0 * gun_straight) + 200.0) {
                    add(ArmViolationKind::k_long, 0);
                } else if (totals[5] > (2.0 * effector_straight) + 200.0) {
                    add(ArmViolationKind::k_long, 1);
                }
                if (violations.size() > limit) return violations;
            }
        }
    }
    if (!both) return violations;
    std::span<weapon::WeaponType const> const right = armGunSet(suit, 1.0);
    std::span<weapon::WeaponType const> const left = armGunSet(suit, -1.0);
    for (I32 const pitch : k_lockstep_pitches) {
        std::array<std::vector<std::vector<ReadySample>>, 2> samples;
        for (std::size_t s = 0; s < 2; ++s) {
            double const side = s == 0 ? 1.0 : -1.0;
            for (weapon::WeaponType const w : s == 0 ? right : left) {
                ReadyInputs const in = readyInputs(layout, suit, w, side, pitch);
                std::vector<ReadySample> along;
                for (int k = 1; k < k_ready_clip_steps; ++k) {
                    double const tau = static_cast<double>(k) / k_ready_clip_steps;
                    along.push_back(sampleOf(readyAt(in, tau), w, side, tau));
                }
                samples[s].push_back(std::move(along));
            }
        }
        for (std::size_t a = 0; a < right.size(); ++a) {
            for (std::size_t b = 0; b < left.size(); ++b) {
                bool clash = false;
                for (int k = 1; k < k_ready_clip_steps && !clash; ++k) {
                    std::size_t const drawn = static_cast<std::size_t>(k - 1);
                    std::size_t const stowed = static_cast<std::size_t>(k_ready_clip_steps - k - 1);
                    clash = samplesClash(samples[0][a][drawn], samples[1][b][stowed], r);
                }
                if (!clash) continue;
                violations.push_back({1, right[a], pitch, ArmViolationKind::k_gun_gun_moving, b});
                violations.push_back({-1, left[b], pitch, ArmViolationKind::k_gun_gun_moving, a});
            }
        }
    }
    return violations;
}

}  // namespace

ArmLayout suitArmLayout(suit::SuitType suit) {
    SuitGeometry const& g = suitGeometry(suit);
    return ArmLayout{.root = g.arm.root,
                     .segment_length = g.arm.segment_lengths[0],
                     .fire_hint = g.arm.fire_hint,
                     .hang = g.arm.hang,
                     .idle_tilt_back = g.arm.idle_tilt_back,
                     .right_shoulder = firingOffset(suit, FiringMount::k_right_shoulder),
                     .ready = g.arm.ready};
}

PlayerState armLayoutState(suit::SuitType suit, double pitch_deg) {
    PlayerState state;
    state.suit_type = suit;
    state.look.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
    state.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return state;
}

WeaponAim armLayoutAim(suit::SuitType suit, double pitch_deg) {
    double const p = pitch_deg * std::numbers::pi / 180.0;
    Vec3<double> const view{0.0, std::cos(p), std::sin(p)};
    Vec3<Length> const eye{0.0 * mm, 0.0 * mm, MilliMeterF64{suitGeometry(suit).eye_height}};
    return WeaponAim{view, eye + view * k_arm_layout_target_mm};
}

std::span<weapon::WeaponType const> armGunSet(suit::SuitType suit, double side) {
    std::size_t const index = (2 * toUnderlying(suit)) + (side > 0.0 ? 0 : 1);
    return {k_gun_sets.types[index].data(), k_gun_sets.counts[index]};
}

std::vector<ArmLayoutStow> armLayoutStows(suit::SuitType suit) {
    PlayerState const state = armLayoutState(suit, 0.0);
    WeaponAim const aim = armLayoutAim(suit, 0.0);
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, BodyMotion{});
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    std::vector<ArmLayoutStow> stows;
    auto const add_carrier = [&](Category carrier, std::initializer_list<Category> classes) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (w == weapon::WeaponType::k_ball_launcher) continue;
            Category const c = weapon::category(w);
            if (std::find(classes.begin(), classes.end(), c) == classes.end()) continue;
            WeaponBoxPose const box =
                detail::swingKeyframeFor(state, torso, w, carrier, SwingKey::k_stow);
            ArmLayoutStow stow{
                .weapon = w, .carrier = carrier, .solids = {box, box}, .solid_count = 1};
            if (std::optional<WeaponPart> const trigger = weaponTriggerBox(w, carrier)) {
                Vec3<Length> const o = weaponFrameVec(trigger->offset);
                stow.solids[1] = WeaponBoxPose{
                    box.center + box.right * o.x + box.up * o.y + box.forward * o.z, box.forward,
                    box.right, box.up, weaponFrameVec(trigger->half_extents)};
                stow.solid_count = 2;
            }
            stows.push_back(stow);
        }
    };
    if (capacity.small > 0)
        add_carrier(Category::k_small, {Category::k_side_arm, Category::k_small});
    if (capacity.medium > 0) {
        add_carrier(Category::k_medium,
                    {Category::k_side_arm, Category::k_small, Category::k_medium});
    }
    return stows;
}

std::vector<ArmLayoutStow> armLayoutStowsAt(suit::SuitType suit, MilliMeterI32 stow_floor_up) {
    std::vector<ArmLayoutStow> stows = armLayoutStows(suit);
    Length const lift = MilliMeterF64{stow_floor_up - suitGeometry(suit).stow_floor_up};
    for (ArmLayoutStow& stow : stows) {
        if (stow.carrier != Category::k_small) continue;
        for (WeaponBoxPose& solid : stow.solids) solid.center.z += lift;
    }
    return stows;
}

ArmLayoutDrawn armLayoutDrawn(ArmLayout const& layout, suit::SuitType suit, weapon::WeaponType w,
                              double side, double pitch_deg) {
    WeaponAim const aim = armLayoutAim(suit, pitch_deg);
    Vec3<Length> const firing = detail::mountPoint(
        Vec3<Length>{}, aim.frame, sided(layout.right_shoulder, side),
        MilliMeterF64{suitGeometry(suit).body_proportions.eye_up},
        MilliMeterF64{suitGeometry(suit).body_proportions.shoulder_up}, SteepStandoff{});
    WeaponBoxPose const held = w == weapon::WeaponType::k_grapple
                                   ? detail::grappleBoxAt(firing, aim)
                                   : detail::weaponPoseAt(firing, aim, w);
    WeaponPart const rail = *weaponRail(w, carrierFor(side));
    Vec3<Length> const root = pointOf(sided(layout.root, side));
    Length const l = MilliMeterF64{layout.segment_length};
    Length const comfort = (l + l) * (1.0 - k_rail_arm_soft_reach_band);
    Length const slide = railReachSlide(root, comfort, held, rail);
    Vec3<double> const hint = railArmFireHint(identityChest(), layout.fire_hint, side);
    return ArmLayoutDrawn{
        .held = held, .arm = railArmSolve(root, l, l, hint, held, rail, slide), .hint = hint};
}

ArmLayoutHang armLayoutHang(ArmLayout const& layout, [[maybe_unused]] suit::SuitType suit,
                            weapon::WeaponType w, double side) {
    Vec3<Length> const root = pointOf(sided(layout.root, side));
    Length const l = MilliMeterF64{layout.segment_length};
    auto const along = [](DegreeI32 back_deg) {
        double const a =
            static_cast<double>(back_deg.numerical_value_in(deg)) * std::numbers::pi / 180.0;
        return Vec3<double>{0.0, -std::sin(a), std::cos(a)};
    };
    Vec3<Length> const elbow = root + along(layout.hang.segment1_back) * l;
    Vec3<Length> const effector = elbow + along(layout.hang.segment2_back) * l;
    Vec3<Length> const half = hangHalfExtents(w);
    WeaponPart const rail = *weaponRail(w, carrierFor(side));
    return ArmLayoutHang{.joint = {root, elbow, effector},
                         .gun = hangingWeaponBox(effector, identityChest(), half, rail,
                                                 railHangSlide(rail, half, layout.hang.rear_drop))};
}

ArmReadyPose armLayoutReady(ArmLayout const& layout, suit::SuitType suit, weapon::WeaponType w,
                            double side, double pitch_deg, double tau) {
    return readyAt(readyInputs(layout, suit, w, side, pitch_deg), tau);
}

std::vector<ArmViolation> armReadyViolations(ArmLayout const& layout, suit::SuitType suit) {
    std::vector<ArmViolation> violations =
        collectReady(layout, suit, std::numeric_limits<std::size_t>::max());
    sortUnique(violations);
    return violations;
}

std::size_t armReadyViolationCount(ArmLayout const& layout, suit::SuitType suit,
                                   std::size_t limit) {
    std::size_t const limit_count =
        limit == std::numeric_limits<std::size_t>::max() ? limit : limit + 1;
    std::vector<ArmViolation> violations = collectReady(layout, suit, limit);
    sortUnique(violations);
    return std::min(violations.size(), limit_count);
}

std::vector<ArmViolation> armFiringViolations(ArmLayout const& layout, suit::SuitType suit) {
    std::vector<BodySolid> const body = bodySolids(suitGeometry(suit).body);
    std::vector<Orb> const orbs = orbsOf(suit);
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    Length const l = MilliMeterF64{layout.segment_length};
    Length const comfort = (l + l) * (1.0 - k_rail_arm_soft_reach_band);
    std::vector<ArmViolation> violations;
    for (double const side : {1.0, -1.0}) {
        Vec3<Length> const root = pointOf(sided(layout.root, side));
        for (weapon::WeaponType const w : armGunSet(suit, side)) {
            WeaponPart const rail = *weaponRail(w, carrierFor(side));
            for (I32 const pitch : k_arm_layout_pitches) {
                ArmLayoutDrawn const drawn = armLayoutDrawn(layout, suit, w, side, pitch);
                auto const add = [&](ArmViolationKind kind, std::size_t obstacle) {
                    violations.push_back({sideOf(side), w, pitch, kind, obstacle});
                };
                if (!railReachInterval(root, comfort, drawn.held, rail).has_value()) {
                    add(ArmViolationKind::k_unreached, 0);
                }
                Vec3<Length> const target = railClawAnchor(drawn.held, rail, drawn.arm.slide);
                P const chord = mmOf(target - root);
                double const chord_length = lengthOf(chord);
                if (chord_length > 0.0) {
                    double const cosine =
                        std::clamp(dot(drawn.hint, chord) / chord_length, -1.0, 1.0);
                    if (std::acos(cosine) * 180.0 / std::numbers::pi < k_arm_hint_chord_min_deg) {
                        add(ArmViolationKind::k_hint_chord, 0);
                    }
                }
                std::array<Vec3<Length>, 3> const joints = {
                    drawn.arm.chain.joint[0], drawn.arm.chain.joint[1], drawn.arm.chain.joint[2]};
                std::vector<P> const arm = segmentSamples(joints);
                if (std::optional<std::size_t> const hit =
                        firstBodyNear(body, arm, r, mountRegionOf(body, mmOf(root), r))) {
                    add(ArmViolationKind::k_arm_body, *hit);
                }
                std::vector<std::size_t> const orb_hits = orbsNear(orbs, arm, r, true);
                if (!orb_hits.empty()) add(ArmViolationKind::k_arm_orb, orb_hits.front());
                Gun const gun =
                    gunOf(weaponPartPoses(drawn.held, w, 0.0, 0.0, 0.0, carrierFor(side)));
                if (nearGun(arm, gun, r, mmOf(joints[2]), 2.0 * r)) {
                    add(ArmViolationKind::k_arm_gun, 0);
                }
                std::vector<std::size_t> const gun_body = bodiesHitByGun(body, gun, true);
                if (!gun_body.empty()) add(ArmViolationKind::k_gun_body, gun_body.front());
                std::vector<std::size_t> const gun_orbs = orbsHitByGun(orbs, gun, true);
                if (!gun_orbs.empty()) add(ArmViolationKind::k_gun_orb, gun_orbs.front());
            }
        }
    }
    sortUnique(violations);
    return violations;
}

std::vector<ArmViolation> armHangViolations(ArmLayout const& layout, suit::SuitType suit) {
    std::vector<BodySolid> const body = bodySolids(suitGeometry(suit).body);
    std::vector<Orb> const orbs = orbsOf(suit);
    std::vector<Gun> const stows = stowGuns(armLayoutStows(suit));
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    std::array<std::vector<ArmLayoutHang>, 2> hangs;
    std::array<std::vector<Gun>, 2> guns;
    std::array<std::vector<P>, 2> arms;
    for (std::size_t s = 0; s < 2; ++s) {
        double const side = s == 0 ? 1.0 : -1.0;
        for (weapon::WeaponType const w : armGunSet(suit, side)) {
            hangs[s].push_back(armLayoutHang(layout, suit, w, side));
            guns[s].push_back(
                gunOf(weaponPartPoses(hangs[s].back().gun, w, 0.0, 1.0, 0.0, carrierFor(side))));
        }
        if (!hangs[s].empty()) arms[s] = segmentSamples(hangs[s].front().joint);
    }
    std::vector<ArmViolation> violations;
    for (std::size_t s = 0; s < 2; ++s) {
        double const side = s == 0 ? 1.0 : -1.0;
        std::span<weapon::WeaponType const> const set = armGunSet(suit, side);
        if (set.empty()) continue;
        std::vector<std::size_t> const arm_body =
            bodiesNear(body, arms[s], r, r + k_head_margin_mm,
                       mountRegionOf(body, mmOf(hangs[s].front().joint[0]), r));
        std::vector<std::size_t> const arm_orbs = orbsNear(orbs, arms[s], r, false);
        std::vector<std::size_t> arm_stows;
        for (std::size_t k = 0; k < stows.size(); ++k) {
            if (nearGun(arms[s], stows[k], r, P{}, -1.0)) arm_stows.push_back(k);
        }
        std::size_t const other = 1 - s;
        std::vector<std::size_t> arm_other;
        for (std::size_t k = 0; k < guns[other].size(); ++k) {
            if (nearGun(arms[s], guns[other][k], r, P{}, -1.0)) arm_other.push_back(k);
        }
        for (std::size_t g = 0; g < set.size(); ++g) {
            weapon::WeaponType const w = set[g];
            auto const add = [&](ArmViolationKind kind, std::size_t obstacle,
                                 weapon::WeaponType weapon) {
                violations.push_back({sideOf(side), weapon, 0, kind, obstacle});
            };
            for (std::size_t const k : arm_body) add(ArmViolationKind::k_arm_body, k, w);
            for (std::size_t const k : arm_orbs) add(ArmViolationKind::k_arm_orb, k, w);
            for (std::size_t const k : arm_stows) add(ArmViolationKind::k_arm_stow, k, w);
            for (std::size_t const k : arm_other) {
                add(ArmViolationKind::k_arm_other, k, armGunSet(suit, -side)[k]);
            }
            Gun const& gun = guns[s][g];
            if (nearGun(arms[s], gun, r, mmOf(hangs[s][g].joint[2]), 2.0 * r)) {
                add(ArmViolationKind::k_arm_gun, 0, w);
            }
            for (std::size_t const k : bodiesHitByGun(body, gun, false)) {
                add(ArmViolationKind::k_gun_body, k, w);
            }
            for (std::size_t const k : orbsHitByGun(orbs, gun, false)) {
                add(ArmViolationKind::k_gun_orb, k, w);
            }
            for (std::size_t k = 0; k < stows.size(); ++k) {
                if (gunInsideGun(gun, stows[k])) add(ArmViolationKind::k_gun_stow, k, w);
            }
            if (s == 0) {
                for (std::size_t k = 0; k < guns[1].size(); ++k) {
                    if (gunInsideGun(gun, guns[1][k])) add(ArmViolationKind::k_gun_gun, k, w);
                }
            }
        }
    }
    sortUnique(violations);
    return violations;
}

std::vector<ArmViolation> idleTiltViolations(ArmLayout const& layout, suit::SuitType suit) {
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    double const tilt = static_cast<double>(layout.idle_tilt_back.numerical_value_in(deg)) *
                        std::numbers::pi / 180.0;
    Length const l = MilliMeterF64{layout.segment_length};
    Vec3<Length> const root = pointOf(layout.root);
    std::array<Vec3<Length>, 4> const joints = [&] {
        std::array<Vec3<Length>, 4> j{};
        j[0] = root;
        j[1] = j[0] + Vec3<double>{0.0, -std::sin(tilt), std::cos(tilt)} * l;
        j[2] = j[1] + Vec3<double>{0.0, -1.0, 0.0} * l;
        j[3] =
            j[2] + Vec3<double>{0.0, 0.0, -1.0} * MilliMeterF64{k_utility_arm_hand_segment_length};
        return j;
    }();
    std::vector<P> const arm = segmentSamples(joints);
    std::vector<ArmViolation> violations;
    std::vector<ArmLayoutStow> const stow_list = armLayoutStows(suit);
    std::vector<Gun> const stows = stowGuns(stow_list);
    for (std::size_t k = 0; k < stows.size(); ++k) {
        if (nearGun(arm, stows[k], r + k_idle_margin_mm, P{}, -1.0)) {
            violations.push_back({1, stow_list[k].weapon, 0, ArmViolationKind::k_idle, k});
        }
    }
    std::span<weapon::WeaponType const> const left = armGunSet(suit, -1.0);
    for (std::size_t k = 0; k < left.size(); ++k) {
        ArmLayoutHang const hang = armLayoutHang(layout, suit, left[k], -1.0);
        Gun const gun = gunOf(weaponPartPoses(hang.gun, left[k], 0.0, 1.0, 0.0, Category::k_large));
        if (nearGun(arm, gun, r + k_idle_margin_mm, P{}, -1.0)) {
            violations.push_back({-1, left[k], 0, ArmViolationKind::k_idle, k});
        }
    }
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    P const head = pointMm(land.head_center);
    double const keep =
        static_cast<double>(land.head_reach.numerical_value_in(mm)) + r + k_head_margin_mm;
    std::vector<P> const upper = segmentSamples(std::span<Vec3<Length> const>(joints.data(), 3));
    for (P const& p : upper) {
        if (lengthOf(p - head) < keep) {
            violations.push_back({1, weapon::WeaponType::k_none, 0, ArmViolationKind::k_idle, 0});
            break;
        }
    }
    sortUnique(violations);
    return violations;
}

std::vector<HandMountViolation> handMountViolations(suit::SuitType suit,
                                                    BodyProportions const& body, FrameOffsetMm hand,
                                                    FrameOffsetMm sidearm) {
    std::vector<BodySolid> const core = bodySolids(buildCoreBody(body));
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing =
        suitGeometry(suit).firing;
    firing[toUnderlying(FiringMount::k_hand)] = hand;
    firing[toUnderlying(FiringMount::k_sidearm)] = sidearm;
    std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)> const steep =
        derivedSteepStandoffs(body, body.eye_up, firing, capacity);
    std::vector<HandMountViolation> violations;
    for (Category const carrier : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
        U8 const count = carrier == Category::k_side_arm ? capacity.sidearm
                         : carrier == Category::k_small  ? capacity.small
                                                         : capacity.medium;
        if (count == 0) continue;
        FiringMount const mount = firingMount(carrier);
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(w);
            if (own != Category::k_side_arm && own != Category::k_small &&
                own != Category::k_medium) {
                continue;
            }
            if (static_cast<int>(own) > static_cast<int>(carrier)) continue;
            int spinning = 0;
            for (WeaponPart const& part : weaponParts(w)) spinning += part.spins ? 1 : 0;
            std::vector<double> spins = {0.0};
            if (spinning > 0) spins.push_back(std::numbers::pi / spinning);
            bool const trigger = weaponTriggerBox(w, carrier).has_value();
            for (I32 const pitch : k_arm_layout_pitches) {
                WeaponAim const aim = armLayoutAim(suit, pitch);
                Vec3<Length> const point =
                    detail::mountPoint(Vec3<Length>{}, aim.frame, firing[toUnderlying(mount)],
                                       MilliMeterF64{body.eye_up}, MilliMeterF64{body.shoulder_up},
                                       steep[toUnderlying(mount)]);
                WeaponBoxPose const box = detail::weaponPoseAt(point, aim, w);
                bool clash = false;
                for (double const spin : spins) {
                    WeaponPartPoses poses = weaponPartPoses(box, w, spin, 0.0, 0.0, carrier);
                    if (trigger) --poses.count;
                    if (!bodiesHitByGun(core, gunOf(poses), true).empty()) {
                        clash = true;
                        break;
                    }
                }
                if (clash) violations.push_back({carrier, w, pitch});
            }
        }
    }
    std::sort(violations.begin(), violations.end());
    return violations;
}

}  // namespace unbound
