/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/core_beard.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/render/core_muscle.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;
using Knots = std::array<V, k_core_beard_knots>;

static_assert(k_core_beard_first_down_deg == -static_cast<int>(k_look_neck_up_limit_deg));
static_assert(k_core_beard_first_down_deg + (k_core_beard_step_deg * (k_core_beard_entries - 1)) ==
              static_cast<int>(k_look_neck_down_limit_deg));

/// \brief The right-side roots of the light, the medium and the heavy (engineering).
constexpr std::array<CoreBeardRoot, 2> k_roots_light{{{0.16, 0.92, 1.0}, {0.5, 0.7, 0.8}}};
constexpr std::array<CoreBeardRoot, 4> k_roots_medium{
    {{0.14, 0.97, 1.0}, {0.4, 0.9, 0.8}, {0.6, 0.75, 0.92}, {0.76, 0.55, 0.7}}};
constexpr std::array<CoreBeardRoot, 7> k_roots_heavy{{{0.12, 1, 1},
                                                      {0.36, 0.88, 0.84},
                                                      {0.52, 1, 0.96},
                                                      {0.66, 0.84, 0.8},
                                                      {0.8, 0.9, 0.92},
                                                      {0.84, 0.64, 0.76},
                                                      {0.93, 0.44, 0.88}}};

/// \brief The longest strand's length per suit (mm, engineering).
constexpr std::array<double, 3> k_length_mm{70.0, 105.0, 116.0};
/// \brief A strand's root radius per suit (mm, engineering).
constexpr std::array<double, 3> k_root_radius_mm{9.0, 10.0, 10.0};

/// \brief How far below the eyes a root's cast onto the chin starts, and its reach (mm).
constexpr double k_root_cast_reach_mm = 600.0;
/// \brief The longest integration step along the direction field (mm).
constexpr double k_step_max_mm = 2.0;
/// \brief The gap the field keeps between a strand's skin and the torso (mm).
constexpr double k_skin_gap_mm = 1.0;
/// \brief The clearance below which the field starts to turn tangent to the torso (mm).
constexpr double k_tangent_band_mm = 18.0;
/// \brief The forward component of a strand's preferred direction against its unit drop.
constexpr double k_prefer_forward = 0.45;
/// \brief The outward component of the preferred direction per unit of the root's right share.
constexpr double k_prefer_splay = 0.5;
/// \brief The depth inside the torso (mm) at which the push out equals the preferred direction.
constexpr double k_push_depth_mm = 4.0;
/// \brief The largest push out, in units of the preferred direction.
constexpr double k_push_max = 2.0;
/// \brief The half step of the torso's central-difference gradient (mm).
constexpr double k_gradient_half_step_mm = 0.5;
/// \brief A draped entry is frozen when a knot would move further than this from the previous
///   entry (mm).
constexpr double k_freeze_move_mm = 15.0;
/// \brief A draped entry is frozen when two consecutive knot chords would turn more than this
///   (degrees).
constexpr double k_freeze_bend_deg = 60.0;
/// \brief A draped entry is frozen when its chord sum would fall under this share of its length.
constexpr double k_freeze_length_share = 0.9;

/// \brief `value` as plain millimetres.
double plainMm(MilliMeterI32 value) { return value.numerical_value_in(mm); }

/// \brief `offset` as a plain vector `(right, forward, up)` of millimetres.
V plainMm(FrameOffsetMm const& offset) {
    return {plainMm(offset.right), plainMm(offset.forward), plainMm(offset.up)};
}

/// \brief The length of `v`.
double lengthOf(V const& v) { return std::sqrt(dot(v, v)); }

/// \brief `v` scaled to unit length, `fallback` when `v` is shorter than 1e-9.
V unitOr(V const& v, V const& fallback) {
    double const length = lengthOf(v);
    return length > 1e-9 ? v / length : fallback;
}

/// \brief Body-frame `v` turned about the right axis so that forward tilts toward down by
///   `down_rad`.
V pitched(V const& v, double down_rad) {
    double const c = std::cos(down_rad);
    double const s = std::sin(down_rad);
    return {v.x, (v.y * c) + (v.z * s), (-v.y * s) + (v.z * c)};
}

/// \brief Body-frame point `point` turned with the head about `joint` by `down_rad`.
V pitchedAbout(V const& joint, V const& point, double down_rad) {
    return joint + pitched(point - joint, down_rad);
}

/// \brief `deg` degrees in radians.
double radians(double deg) { return deg * std::numbers::pi / 180.0; }

/// \brief The head joint of `suit` in the rest body frame (mm).
V headJointMm(suit::SuitType suit) {
    return plainMm(suitSkeleton(suit).joint[toUnderlying(Bone::k_head)]);
}

/// \brief The unit central-difference gradient of the torso at `q`, forward when it vanishes.
V torsoNormal(suit::SuitType suit, V const& q) {
    double const h = k_gradient_half_step_mm;
    return unitOr({coreBeardTorsoOutsideMm(suit, q.x + h, q.y, q.z) -
                       coreBeardTorsoOutsideMm(suit, q.x - h, q.y, q.z),
                   coreBeardTorsoOutsideMm(suit, q.x, q.y + h, q.z) -
                       coreBeardTorsoOutsideMm(suit, q.x, q.y - h, q.z),
                   coreBeardTorsoOutsideMm(suit, q.x, q.y, q.z + h) -
                       coreBeardTorsoOutsideMm(suit, q.x, q.y, q.z - h)},
                  {0.0, 1.0, 0.0});
}

/// \brief The drape's unit direction at `q` for a tube of `radius_mm` that prefers unit `prefer`.
/// \detail With `c` the torso's distance less the radius and the skin gap: `prefer` at `c >=
///   k_tangent_band_mm`; nearer, the part of `prefer` that runs into the torso is removed by the
///   share `1 - c / k_tangent_band_mm` (all of it at the skin), and inside (`c < 0`) the torso's
///   normal is added, growing with the depth up to `k_push_max`.
V drapeDirection(suit::SuitType suit, V const& q, double radius_mm, V const& prefer) {
    double const clearance =
        coreBeardTorsoOutsideMm(suit, q.x, q.y, q.z) - (radius_mm + k_skin_gap_mm);
    if (clearance >= k_tangent_band_mm) return prefer;
    V const normal = torsoNormal(suit, q);
    double const weight = std::clamp(1.0 - (clearance / k_tangent_band_mm), 0.0, 1.0);
    V direction = prefer - (normal * (weight * std::min(0.0, dot(prefer, normal))));
    if (clearance < 0.0) {
        direction = direction + (normal * std::min(k_push_max, -clearance / k_push_depth_mm));
    }
    return unitOr(direction, normal);
}

/// \brief The knots of a strand of `length_mm` draped from `root` along `prefer`: the path of
///   equal steps of at most `k_step_max_mm` through `drapeDirection`, the tube's radius tapering
///   from `root_radius_mm` to `k_core_beard_tip_share` of it, with a knot after every eighth of the
///   steps.
Knots drapedKnots(suit::SuitType suit, V const& root, double length_mm, double root_radius_mm,
                  V const& prefer) {
    std::size_t const spans = k_core_beard_knots - 1;
    std::size_t const per_span = std::max<std::size_t>(
        1, static_cast<std::size_t>(
               std::ceil(length_mm / static_cast<double>(spans) / k_step_max_mm)));
    std::size_t const steps = per_span * spans;
    double const step_mm = length_mm / static_cast<double>(steps);
    Knots knots{};
    knots[0] = root;
    V point = root;
    for (std::size_t s = 1; s <= steps; ++s) {
        double const share = (static_cast<double>(s) - 0.5) / static_cast<double>(steps);
        double const radius_mm = root_radius_mm * (1.0 + ((k_core_beard_tip_share - 1.0) * share));
        point = point + (drapeDirection(suit, point, radius_mm, prefer) * step_mm);
        if (s % per_span == 0) knots[s / per_span] = point;
    }
    return knots;
}

/// \brief The largest distance between corresponding knots of `a` and `b` (mm).
double largestMove(Knots const& a, Knots const& b) {
    double move = 0.0;
    for (std::size_t k = 0; k < a.size(); ++k) move = std::max(move, lengthOf(a[k] - b[k]));
    return move;
}

/// \brief The largest turn between consecutive knot chords of `knots` (degrees).
double largestBendDeg(Knots const& knots) {
    V const down{0.0, 0.0, -1.0};
    double bend = 0.0;
    for (std::size_t k = 1; k + 1 < knots.size(); ++k) {
        V const before = unitOr(knots[k] - knots[k - 1], down);
        V const after = unitOr(knots[k + 1] - knots[k], down);
        bend = std::max(
            bend, std::acos(std::clamp(dot(before, after), -1.0, 1.0)) * 180.0 / std::numbers::pi);
    }
    return bend;
}

/// \brief The sum of the knot chords of `knots` (mm).
double chordSum(Knots const& knots) {
    double total = 0.0;
    for (std::size_t k = 1; k < knots.size(); ++k) total += lengthOf(knots[k] - knots[k - 1]);
    return total;
}

/// \brief One suit's beard over the head's pitch range: per right-side root its chin point at
///   rest and its knots at every table pitch.
struct BeardTable {
    std::vector<V> chin_mm;
    std::vector<std::array<Knots, k_core_beard_entries>> entries;
};

/// \brief The chin point of `root` on `suit`'s helmet at rest: the cast from below the chin
///   straight up.
/// \detail Throws `std::bad_optional_access` on a miss; every shipped root hits.
V chinPoint(suit::SuitType suit, CoreBeardRoot const& root) {
    BodyProportions const& proportions = suitGeometry(suit).body_proportions;
    auto const outside = [suit](std::array<double, 3> const& q) {
        return render3d::helmetStyleOutsideMm(suit, HelmetStyle::k_twin_domes, q[0], q[1], q[2]);
    };
    std::array<double, 3> const origin{
        root.right_share * plainMm(proportions.helmet_half.right),
        plainMm(bodyLandmarks(proportions).head_center.forward) +
            (root.forward_share * plainMm(proportions.helmet_half.forward)),
        plainMm(proportions.eye_up) - k_root_cast_reach_mm};
    std::array<double, 3> const point =
        render3d::surfaceHit(outside, origin, {0.0, 0.0, 1.0}, k_root_cast_reach_mm).value().point;
    return {point[0], point[1], point[2]};
}

/// \brief `suit`'s table by the drape rule (`coreBeardStrands`).
/// \detail Per root, walking the pitches from looking up to looking down: the draped knots, until
///   an entry would move, bend or fold past the freeze limits against the entry before it; that
///   entry and every later one are the last draped entry turned with the head. The first entry
///   has no entry before it and is always the draped one, whatever its bend and chord sum.
BeardTable buildBeardTable(suit::SuitType suit) {
    std::span<CoreBeardRoot const> const roots = coreBeardRoots(suit);
    V const joint = headJointMm(suit);
    double const root_radius_mm = coreBeardRootRadiusMm(suit);
    BeardTable table;
    table.chin_mm.reserve(roots.size());
    table.entries.resize(roots.size());
    for (std::size_t r = 0; r < roots.size(); ++r) {
        V const chin = chinPoint(suit, roots[r]);
        table.chin_mm.push_back(chin);
        V const prefer = unitOr({k_prefer_splay * roots[r].right_share, k_prefer_forward, -1.0},
                                {0.0, 0.0, -1.0});
        double const length_mm = coreBeardLengthMm(suit) * roots[r].length_share;
        std::array<Knots, k_core_beard_entries>& entries = table.entries[r];
        bool frozen = false;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            double const down_rad = radians(k_core_beard_first_down_deg +
                                            (k_core_beard_step_deg * static_cast<int>(i)));
            if (!frozen) {
                entries[i] = drapedKnots(suit, pitchedAbout(joint, chin, down_rad), length_mm,
                                         root_radius_mm, prefer);
                frozen = i > 0 && (largestMove(entries[i], entries[i - 1]) > k_freeze_move_mm ||
                                   largestBendDeg(entries[i]) > k_freeze_bend_deg ||
                                   chordSum(entries[i]) < k_freeze_length_share * length_mm);
            }
            if (frozen) {
                for (std::size_t k = 0; k < k_core_beard_knots; ++k) {
                    entries[i][k] =
                        pitchedAbout(joint, entries[i - 1][k], radians(k_core_beard_step_deg));
                }
            }
        }
    }
    return table;
}

/// \brief Where a head pitch falls in the table: the entry below it, the share towards the next
///   and the pitch as clamped degrees down.
struct BeardPitch {
    std::size_t lower = 0;
    double share = 0.0;
    double down_deg = 0.0;
};

/// \brief `head_pitch_rad` clamped to the table's range and placed between two entries.
BeardPitch beardPitch(double head_pitch_rad) {
    double const first_deg = k_core_beard_first_down_deg;
    double const last_deg =
        k_core_beard_first_down_deg + (k_core_beard_step_deg * (k_core_beard_entries - 1));
    double const down_deg =
        std::clamp(-head_pitch_rad * 180.0 / std::numbers::pi, first_deg, last_deg);
    double const position = (down_deg - first_deg) / k_core_beard_step_deg;
    std::size_t const lower = std::min(static_cast<std::size_t>(position),
                                       static_cast<std::size_t>(k_core_beard_entries - 2));
    return BeardPitch{
        .lower = lower, .share = position - static_cast<double>(lower), .down_deg = down_deg};
}

/// \brief Knot `k` of right-side root `r` at `pitch`: the two entries' knots interpolated, then
///   shifted by `shift` (`rootShift`).
V strandKnot(BeardTable const& table, std::size_t r, BeardPitch const& pitch, V const& shift,
             std::size_t k) {
    Knots const& a = table.entries[r][pitch.lower];
    Knots const& b = table.entries[r][pitch.lower + 1];
    return a[k] + ((b[k] - a[k]) * pitch.share) + shift;
}

/// \brief The shift that puts right-side root `r`'s interpolated root on its chin point pitched
///   about `joint` by `pitch`.
V rootShift(BeardTable const& table, std::size_t r, BeardPitch const& pitch, V const& joint) {
    Knots const& a = table.entries[r][pitch.lower];
    Knots const& b = table.entries[r][pitch.lower + 1];
    return pitchedAbout(joint, table.chin_mm[r], radians(pitch.down_deg)) -
           (a[0] + ((b[0] - a[0]) * pitch.share));
}

/// \brief The head of a posed skeleton as the beard reads it: its pitch against the chest, its
///   origin (mm) and the chest frame the knots are mapped on.
struct BeardHead {
    double pitch_rad = 0.0;
    V origin{};
    BoneFrame chest{};
};

/// \brief `pose`'s `BeardHead`, as `coreBeardTubes` documents.
BeardHead beardHead(SkeletonPose const& pose) {
    BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
    BoneFrame const& head = pose.bones[toUnderlying(Bone::k_head)];
    return BeardHead{
        .pitch_rad = std::atan2(dot(head.forward, chest.up), dot(head.forward, chest.forward)),
        .origin = {head.origin.x.numerical_value_in(mm), head.origin.y.numerical_value_in(mm),
                   head.origin.z.numerical_value_in(mm)},
        .chest = chest};
}

/// \brief Rest-frame knot `knot` mapped onto `head` about the head joint `joint`.
V onHead(BeardHead const& head, V const& joint, V const& knot) {
    V const local = knot - joint;
    return head.origin + (head.chest.right * local.x) + (head.chest.forward * local.y) +
           (head.chest.up * local.z);
}

/// \brief `suit`'s table, built on the first call for that suit and kept.
BeardTable const& beardTable(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light: {
            static BeardTable const k_light = buildBeardTable(suit::SuitType::k_light);
            return k_light;
        }
        case suit::SuitType::k_medium: {
            static BeardTable const k_medium = buildBeardTable(suit::SuitType::k_medium);
            return k_medium;
        }
        default: {
            static BeardTable const k_heavy = buildBeardTable(suit::SuitType::k_heavy);
            return k_heavy;
        }
    }
}

}  // namespace

std::span<CoreBeardRoot const> coreBeardRoots(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return k_roots_light;
        case suit::SuitType::k_medium:
            return k_roots_medium;
        default:
            return k_roots_heavy;
    }
}

double coreBeardLengthMm(suit::SuitType suit) {
    return k_length_mm[static_cast<std::size_t>(suit)];
}

double coreBeardRootRadiusMm(suit::SuitType suit) {
    return k_root_radius_mm[static_cast<std::size_t>(suit)];
}

double coreBeardTorsoOutsideMm(suit::SuitType suit, double right, double forward, double up) {
    std::span<BodyPart const> const core = suitCoreBody(suit);
    std::span<BodyPart const> const drawn = suitBody(suit);
    double least = 1e30;
    for (std::size_t i = 0; i < core.size(); ++i) {
        BodyPartKind const kind = core[i].kind;
        if (kind != BodyPartKind::k_neck && kind != BodyPartKind::k_yoke &&
            kind != BodyPartKind::k_chest) {
            continue;
        }
        least = std::min(least, hasAnatomy(kind)
                                    ? render3d::coreSkinOutsideMm(suit, i, right, forward, up)
                                    : bodyPartOutsideMm(drawn[i], right, forward, up));
    }
    return least;
}

std::vector<CoreBeardStrand> coreBeardStrands(suit::SuitType suit, double head_pitch_rad) {
    BeardTable const& table = beardTable(suit);
    BeardPitch const pitch = beardPitch(head_pitch_rad);
    V const joint = headJointMm(suit);
    double const root_radius_mm = coreBeardRootRadiusMm(suit);
    std::size_t const count = table.entries.size();
    std::vector<CoreBeardStrand> strands(2 * count);
    for (std::size_t r = 0; r < count; ++r) {
        V const shift = rootShift(table, r, pitch, joint);
        CoreBeardStrand& right_strand = strands[r];
        CoreBeardStrand& left_strand = strands[count + r];
        for (std::size_t k = 0; k < k_core_beard_knots; ++k) {
            V const knot = strandKnot(table, r, pitch, shift, k);
            right_strand.knots_mm[k] = knot;
            left_strand.knots_mm[k] = {-knot.x, knot.y, knot.z};
        }
        right_strand.root_radius_mm = root_radius_mm;
        right_strand.tip_radius_mm = k_core_beard_tip_share * root_radius_mm;
        left_strand.root_radius_mm = right_strand.root_radius_mm;
        left_strand.tip_radius_mm = right_strand.tip_radius_mm;
    }
    return strands;
}

std::vector<TubeSample> coreBeardTube(CoreBeardStrand const& strand) {
    return sampleTube(knotSpline(strand.knots_mm), k_core_beard_samples_per_span,
                      strand.root_radius_mm, strand.tip_radius_mm);
}

std::vector<std::vector<TubeSample>> coreBeardTubes(SkeletonPose const& pose, suit::SuitType suit) {
    BeardHead const head = beardHead(pose);
    V const joint = headJointMm(suit);
    std::vector<CoreBeardStrand> strands = coreBeardStrands(suit, head.pitch_rad);
    std::vector<std::vector<TubeSample>> tubes;
    tubes.reserve(strands.size());
    for (CoreBeardStrand& strand : strands) {
        for (V& knot : strand.knots_mm) knot = onHead(head, joint, knot);
        tubes.push_back(coreBeardTube(strand));
    }
    return tubes;
}

Vec3<double> coreBeardRootMm(SkeletonPose const& pose, suit::SuitType suit) {
    BeardHead const head = beardHead(pose);
    V const joint = headJointMm(suit);
    BeardTable const& table = beardTable(suit);
    BeardPitch const pitch = beardPitch(head.pitch_rad);
    return onHead(head, joint, strandKnot(table, 0, pitch, rootShift(table, 0, pitch, joint), 0));
}

}  // namespace unbound::render
