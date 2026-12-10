/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/tube_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_follow.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;
using Category = weapon::WeaponCategoryType;

/// \brief `v` in mm.
V mmOf(Vec3<Length> const& v) {
    return V{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief Whether `kind` is a human arm part.
bool isHumanArmKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief Whether `role` is a main thruster's.
bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief The surface points of `box`, at most `step` mm apart along each face's edges.
std::vector<V> surfacePoints(WeaponBoxPose const& box, double step) {
    V const c = mmOf(box.center);
    std::array<V, 3> const axes{box.right, box.up, box.forward};
    std::array<double, 3> const half{box.half_extents.x.numerical_value_in(mm),
                                     box.half_extents.y.numerical_value_in(mm),
                                     box.half_extents.z.numerical_value_in(mm)};
    std::array<std::size_t, 3> counts{};
    for (std::size_t a = 0; a < 3; ++a) {
        counts[a] = static_cast<std::size_t>(std::ceil((2.0 * half[a]) / step)) + 1;
    }
    auto const at = [&](std::size_t a, std::size_t i) {
        return counts[a] == 1 ? 0.0
                              : -half[a] + ((2.0 * half[a] * static_cast<double>(i)) /
                                            static_cast<double>(counts[a] - 1));
    };
    std::vector<V> points;
    for (std::size_t normal = 0; normal < 3; ++normal) {
        std::size_t const a = (normal + 1) % 3;
        std::size_t const b = (normal + 2) % 3;
        for (double const sign : {-1.0, 1.0}) {
            for (std::size_t i = 0; i < counts[a]; ++i) {
                for (std::size_t j = 0; j < counts[b]; ++j) {
                    points.push_back(c + (axes[normal] * (sign * half[normal])) +
                                     (axes[a] * at(a, i)) + (axes[b] * at(b, j)));
                }
            }
        }
    }
    return points;
}

/// \brief The signed distance (mm) from the sphere at `center` of `radius` to `box`.
double boxSphereMm(WeaponBoxPose const& box, V const& center, double radius) {
    V const d = center - mmOf(box.center);
    std::array<double, 3> const local{dot(d, box.right), dot(d, box.up), dot(d, box.forward)};
    std::array<double, 3> const half{box.half_extents.x.numerical_value_in(mm),
                                     box.half_extents.y.numerical_value_in(mm),
                                     box.half_extents.z.numerical_value_in(mm)};
    double outside_sq = 0.0;
    double inside = -std::numeric_limits<double>::infinity();
    for (std::size_t a = 0; a < 3; ++a) {
        double const q = std::abs(local[a]) - half[a];
        if (q > 0.0) outside_sq += q * q;
        inside = std::max(inside, q);
    }
    double const distance = outside_sq > 0.0 ? std::sqrt(outside_sq) : inside;
    return distance - radius;
}

/// \brief `box` with the folded envelope of `gun` (`weaponFoldedHalfExtents`) about the same rear
///   face centre.
WeaponBoxPose foldedOn(WeaponBoxPose const& box, weapon::WeaponType gun) {
    Vec3<Length> const rear = box.center - box.forward * box.half_extents.z;
    Vec3<Length> const half = weaponFrameVec(weaponFoldedHalfExtents(gun));
    WeaponBoxPose folded = box;
    folded.half_extents = half;
    folded.center = rear + box.forward * half.z;
    return folded;
}

/// \brief The eight corners (mm) of `box`, ordered by their signs along `right`, `up`, `forward`.
std::array<V, 8> boxCorners(WeaponBoxPose const& box) {
    V const c = mmOf(box.center);
    double const hx = box.half_extents.x.numerical_value_in(mm);
    double const hy = box.half_extents.y.numerical_value_in(mm);
    double const hz = box.half_extents.z.numerical_value_in(mm);
    std::array<V, 8> corners{};
    std::size_t i = 0;
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double const sz : {-1.0, 1.0}) {
                corners[i++] =
                    c + (box.right * (sx * hx)) + (box.up * (sy * hy)) + (box.forward * (sz * hz));
            }
        }
    }
    return corners;
}

/// \brief The largest distance (mm) between matching corners of `a` and `b`.
double cornerMoveMm(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    std::array<V, 8> const ca = boxCorners(a);
    std::array<V, 8> const cb = boxCorners(b);
    double move = 0.0;
    for (std::size_t i = 0; i < ca.size(); ++i) move = std::max(move, magnitude(ca[i] - cb[i]));
    return move;
}

/// \brief The folded gun boxes of both switch paths at one share.
struct ShareBoxes {
    double share;
    WeaponBoxPose incoming;
    WeaponBoxPose outgoing;
};

/// \brief Appends to `shares` the shares strictly after `a.share` up to `b.share` (included) that
///   `tubeSampleShares` keeps in the gap `[a, b]`, splitting it while it is wider than 1.5
///   `k_tube_sample_share_min` and a corner of either box moves more than `k_tube_sample_move_mm`.
template <typename At>
void refineShares(ShareBoxes const& a, ShareBoxes const& b, At const& at,
                  std::vector<double>& shares) {
    bool const wide = b.share - a.share > 1.5 * k_tube_sample_share_min;
    if (wide && std::max(cornerMoveMm(a.incoming, b.incoming),
                         cornerMoveMm(a.outgoing, b.outgoing)) > k_tube_sample_move_mm) {
        ShareBoxes const middle = at(0.5 * (a.share + b.share));
        refineShares(a, middle, at, shares);
        refineShares(middle, b, at, shares);
        return;
    }
    shares.push_back(b.share);
}

/// \brief The distance (mm) from `p` to the segment from `a` to `b`.
double segmentDistanceMm(V const& p, V const& a, V const& b) {
    V const ab = b - a;
    double const len_sq = dot(ab, ab);
    double const s = len_sq > 1e-12 ? std::clamp(dot(p - a, ab) / len_sq, 0.0, 1.0) : 0.0;
    return magnitude(p - (a + ab * s));
}

/// \brief How many even parameters a tube is sampled at in `measureTubeClearance`.
inline constexpr std::size_t k_tube_clearance_samples = 33;

/// \brief A tube's centre line at `k_tube_clearance_samples` even parameters.
using TubePolyline = std::array<V, k_tube_clearance_samples>;

/// \brief `curve` sampled by `tubeCurvePoint` at `k_tube_clearance_samples` even parameters.
TubePolyline tubePolyline(TubeCurve const& curve) {
    TubePolyline points{};
    for (std::size_t q = 0; q < k_tube_clearance_samples; ++q) {
        points[q] = tubeCurvePoint(
            curve, static_cast<double>(q) / static_cast<double>(k_tube_clearance_samples - 1));
    }
    return points;
}

/// \brief The symmetric Hausdorff distance (mm) between the polylines `x` and `y`: the largest
///   distance from a vertex of either to the other polyline.
double polylineHausdorffMm(TubePolyline const& x, TubePolyline const& y) {
    auto const to_line = [](V const& p, TubePolyline const& line) {
        double best = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            best = std::min(best, segmentDistanceMm(p, line[i], line[i + 1]));
        }
        return best;
    };
    double h = 0.0;
    for (V const& p : x) h = std::max(h, to_line(p, y));
    for (V const& p : y) h = std::max(h, to_line(p, x));
    return h;
}

/// \brief The least clearance (mm) of `curve` (sampled as `points`) to `box`: `boxSphereMm` of
///   each sample with the tube's radius, samples within `k_tube_root_skip` radii of the root and
///   within 2 radii of the end skipped; `+inf` when every sample is skipped.
double ownGunClearanceMm(TubeCurve const& curve, TubePolyline const& points,
                         WeaponBoxPose const& box) {
    double const r = curve.radius_mm;
    double best = std::numeric_limits<double>::infinity();
    for (V const& p : points) {
        if (magnitude(p - curve.shape.leg_mm[0]) < k_tube_root_skip * r) continue;
        if (magnitude(p - points.back()) < 2.0 * r) continue;
        best = std::min(best, boxSphereMm(box, p, r));
    }
    return best;
}

/// \brief The current box of the gun in `slot`: its pose of `tubeSwitchPoses` while on a path,
///   its stow box (`tubeStowPose`) while stowed, nullopt while drawn.
std::optional<WeaponBoxPose> ownGunBox(PlayerState const& state, WeaponAim const& aim,
                                       TickPoint now, AgentPresentation const& presentation,
                                       InventorySlot slot) {
    TubeSwitchPoses const poses = tubeSwitchPoses(state, aim, now, {}, presentation);
    for (std::optional<SwitchGunPose> const* g :
         {&poses.incoming, &poses.outgoing, &poses.outgoing_other, &poses.returning[0],
          &poses.returning[1]}) {
        if (g->has_value() && (*g)->slot == slot) return (*g)->box;
    }
    if (static_cast<std::uint8_t>(slot) == state.live.slots.current) return std::nullopt;
    return tubeStowPose(state, aim, slot);
}

/// \brief One sampled gun box with its path flag and time.
struct Sample {
    WeaponBoxPose box;
    bool incoming;
    double ms;
};

/// \brief The distance (mm) from `p` (mm) to the box `box`, 0 inside.
double liftBoxDistanceMm(WeaponBoxPose const& box, Vec3<double> const& p) {
    Vec3<double> const c{box.center.x.numerical_value_in(mm), box.center.y.numerical_value_in(mm),
                         box.center.z.numerical_value_in(mm)};
    std::array<Vec3<double>, 3> const axes{box.right, box.up, box.forward};
    std::array<double, 3> const half{box.half_extents.x.numerical_value_in(mm),
                                     box.half_extents.y.numerical_value_in(mm),
                                     box.half_extents.z.numerical_value_in(mm)};
    double sum = 0.0;
    for (std::size_t a = 0; a < 3; ++a) {
        double const out = std::max(0.0, std::abs(dot(p - c, axes[a])) - half[a]);
        sum += out * out;
    }
    return std::sqrt(sum);
}

/// \brief The least signed distance (mm) between the boxes `a` and `b`: over the surface points of
///   either box (`surfacePoints` at `step`), the point's signed distance to the other box.
double boxBoxMm(WeaponBoxPose const& a, WeaponBoxPose const& b, double step) {
    double least = std::numeric_limits<double>::infinity();
    for (V const& p : surfacePoints(a, step)) least = std::min(least, boxSphereMm(b, p, 0.0));
    for (V const& p : surfacePoints(b, step)) least = std::min(least, boxSphereMm(a, p, 0.0));
    return least;
}

/// \brief The least of `|p - c| - radius_mm - r` (mm) over the spheres of `spheres`; `+inf` with
///   none.
double sphereClearanceMm(std::span<TubeObstacleSphere const> spheres, V const& p, double r) {
    double least = std::numeric_limits<double>::infinity();
    for (TubeObstacleSphere const& sphere : spheres) {
        least = std::min(least, magnitude(p - sphere.center_mm) - sphere.radius_mm - r);
    }
    return least;
}

/// \brief `layout`'s state with the stand-in guns of `measureTubeClearance`: in free numbered
///   positions, a chaingun M on the other tube slot (a chaingun S when that is the small slot) and
///   `tubeStandInLargeGun()` on the large carrier, where the suit has them and adding them keeps
///   `layout.slot` on its carrier.
PlayerState extrasState(TubeLayoutState const& layout) {
    PlayerState base = layout.state;
    suit::WeaponCapacity const& capacity = suit::describe(base.spawn.suit_type).capacity;
    std::optional<StowSlot> const own = tubeSlotOf(base, layout.slot);
    std::vector<weapon::WeaponType> extras;
    if (own == StowSlot::k_small && capacity.medium > 0)
        extras.push_back(weapon::WeaponType::k_chaingun_m);
    if (own == StowSlot::k_medium && capacity.small > 0)
        extras.push_back(weapon::WeaponType::k_chaingun_s);
    if (capacity.large > 0) extras.push_back(tubeStandInLargeGun());
    for (weapon::WeaponType const extra : extras) {
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
            if (base.spawn.loadout.weapons[i] != weapon::WeaponType::k_none) continue;
            PlayerState candidate = base;
            candidate.spawn.loadout.weapons[i] = extra;
            if (tubeSlotOf(candidate, layout.slot) == own) base = candidate;
            break;
        }
    }
    return base;
}

/// \brief Whether the gun in `slot` of `state` rides a small, medium or large carrier.
bool onGunCarrier(PlayerState const& state, InventorySlot slot) {
    weapon::WeaponCategoryType const c =
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
    return c == weapon::WeaponCategoryType::k_small || c == weapon::WeaponCategoryType::k_medium ||
           c == weapon::WeaponCategoryType::k_large;
}

/// \brief `max(radius, end_radius)` (mm) of the right `kind` part of `suit`'s core body; 0 when
///   there is none.
double rightPartRadiusMm(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == kind && part.side == BodySide::k_right) {
            return static_cast<double>(
                std::max(part.radius, part.end_radius).numerical_value_in(mm));
        }
    }
    return 0.0;
}

/// \brief The path samples of `measureTubePaths` and `measureTubeArmGun`: for every share `p` of
///   `shares` in order, the incoming and then the outgoing pose of `layout`'s gun on `keys` (pitch
///   0, zero motion), each folded about its rear-face centre, with the time `p` times the suit's
///   switch duration (ms); `visit(in, out)` sees the unfolded poses of each share.
template <typename Visit>
std::vector<Sample> tubePathSamples(TubeLayoutState const& layout, TubeSwitchKeys const& keys,
                                    std::span<double const> shares, Visit const& visit) {
    PlayerState const& state = layout.state;
    weapon::WeaponType const gun =
        state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    double const duration_ms =
        static_cast<double>(toNanos(suit::describe(state.spawn.suit_type).slot_switch_duration)) /
        1e6;
    std::vector<Sample> samples;
    samples.reserve(2 * shares.size());
    for (double const p : shares) {
        SwitchGunPose const in = tubeIncomingPoseOn(state, aim, layout.slot, keys, p);
        SwitchGunPose const out = tubeOutgoingPoseOn(state, aim, layout.slot, keys, p);
        samples.push_back({foldedOn(in.box, gun), true, p * duration_ms});
        samples.push_back({foldedOn(out.box, gun), false, p * duration_ms});
        visit(in, out);
    }
    return samples;
}

}  // namespace

std::vector<weapon::WeaponType> tubeSlotGuns(suit::SuitType suit, StowSlot slot) {
    std::vector<weapon::WeaponType> guns;
    if (!tubeArm(suit, slot, TubeSide::k_right).has_value()) return guns;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        Category const category = weapon::describe(type).category;
        bool const stowable = category == Category::k_small || category == Category::k_medium;
        Category const carrier =
            slot == StowSlot::k_medium ? Category::k_medium : Category::k_small;
        if (stowable && carrierTakes(carrier, category)) guns.push_back(type);
    }
    return guns;
}

std::optional<TubeLayoutState> tubeLayoutState(suit::SuitType suit, StowSlot slot,
                                               weapon::WeaponType gun) {
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    std::vector<weapon::WeaponType> fill(capacity.sidearm, weapon::WeaponType::k_pistol);
    if (slot == StowSlot::k_medium)
        fill.insert(fill.end(), capacity.small, weapon::WeaponType::k_chaingun_s);
    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    if (first + fill.size() > last) return std::nullopt;
    PlayerState state{};
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    for (std::size_t i = 0; i < fill.size(); ++i) state.spawn.loadout.weapons[first + i] = fill[i];
    auto const gun_slot = static_cast<InventorySlot>(first + fill.size());
    state.spawn.loadout.weapons[first + fill.size()] = gun;
    if (tubeSlotOf(state, gun_slot) != slot) return std::nullopt;
    return TubeLayoutState{.state = state, .slot = gun_slot};
}

std::vector<double> tubeSampleShares(TubeLayoutState const& layout, TubeSwitchKeys const& keys) {
    PlayerState const& state = layout.state;
    weapon::WeaponType const gun =
        state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    auto const at = [&](double p) {
        return ShareBoxes{
            .share = p,
            .incoming = foldedOn(tubeIncomingPoseOn(state, aim, layout.slot, keys, p).box, gun),
            .outgoing = foldedOn(tubeOutgoingPoseOn(state, aim, layout.slot, keys, p).box, gun)};
    };
    std::size_t const steps = static_cast<std::size_t>(std::lround(1.0 / k_tube_sample_share));
    std::vector<double> shares{0.0};
    ShareBoxes previous = at(0.0);
    for (std::size_t i = 1; i <= steps; ++i) {
        ShareBoxes const next = at(static_cast<double>(i) / static_cast<double>(steps));
        refineShares(previous, next, at, shares);
        previous = next;
    }
    return shares;
}

TubePathMeasure measureTubePaths(TubeLayoutState const& layout, TubeSwitchKeys const& keys,
                                 double sample_mm, std::span<TubeObstacleSphere const> extra) {
    PlayerState const& state = layout.state;
    suit::SuitType const suit = state.spawn.suit_type;
    weapon::WeaponType const gun =
        state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    double const duration_ms =
        static_cast<double>(toNanos(suit::describe(suit).slot_switch_duration)) / 1e6;
    std::vector<double> const shares = tubeSampleShares(layout, keys);

    std::vector<Sample> samples;
    TubePathMeasure m{.body_mm = std::numeric_limits<double>::infinity(),
                      .body_part = 0,
                      .body_ms = 0.0,
                      .body_incoming = false,
                      .main_mm = std::numeric_limits<double>::infinity(),
                      .main_ms = 0.0,
                      .main_incoming = false,
                      .waist_mm = std::numeric_limits<double>::infinity(),
                      .waist_ms = 0.0,
                      .waist_incoming = false,
                      .incoming_length_mm = {0.0, 0.0},
                      .outgoing_length_mm = {0.0, 0.0, 0.0},
                      .right_reach_mm = 0.0,
                      .left_reach_mm = 0.0,
                      .held_step_mm = 0.0,
                      .stowed_gun_mm = std::numeric_limits<double>::infinity(),
                      .stowed_gun_ms = 0.0,
                      .stowed_gun_incoming = false,
                      .extra_mm = std::numeric_limits<double>::infinity(),
                      .extra_ms = 0.0,
                      .extra_incoming = false,
                      .share_count = shares.size()};
    auto const rear = [](WeaponBoxPose const& box) {
        return mmOf(box.center - box.forward * box.half_extents.z);
    };
    auto const driven = [&](WeaponBoxPose const& box, bool by_muzzle) {
        return by_muzzle ? mmOf(box.center + box.forward * box.half_extents.z) : rear(box);
    };
    std::optional<V> previous_in;
    std::optional<WeaponBoxPose> previous_out;
    samples = tubePathSamples(
        layout, keys, shares, [&](SwitchGunPose const& in, SwitchGunPose const& out) {
            V const a_in = rear(in.box);
            if (previous_in.has_value()) {
                m.incoming_length_mm[in.holder == Holder::k_right_tube ? 0 : 1] +=
                    magnitude(a_in - *previous_in);
                std::size_t const leg = out.holder == Holder::k_right_hand  ? 0
                                        : out.holder == Holder::k_left_hand ? 1
                                                                            : 2;
                bool const by_muzzle =
                    out.holder == Holder::k_left_tube || out.holder == Holder::k_left_hand;
                m.outgoing_length_mm[leg] +=
                    magnitude(driven(out.box, by_muzzle) - driven(*previous_out, by_muzzle));
            }
            previous_in = a_in;
            previous_out = out.box;
        });

    std::vector<WeaponBoxPose> stowed_guns;
    {
        PlayerState stowed = extrasState(layout);
        stowed.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        stowed.live.slots.switched_at.reset();
        TickPoint const start = tickFromNanos(1'000'000'000);
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (slot == layout.slot ||
                stowed.spawn.loadout.weapons[i] == weapon::WeaponType::k_none ||
                !onGunCarrier(stowed, slot)) {
                continue;
            }
            stowed_guns.push_back(idleWeaponPose(stowed, aim, start, slot));
        }
    }

    std::span<BodyPart const> const body = suitCoreBody(suit);
    SuitGeometry const& geometry = suitGeometry(suit);
    for (Sample const& sample : samples) {
        for (WeaponBoxPose const& other : stowed_guns) {
            double const d = boxBoxMm(sample.box, other, sample_mm) - k_tube_gun_inflation_mm;
            if (d < m.stowed_gun_mm) {
                m.stowed_gun_mm = d;
                m.stowed_gun_ms = sample.ms;
                m.stowed_gun_incoming = sample.incoming;
            }
        }
        for (TubeObstacleSphere const& sphere : extra) {
            double const d = boxSphereMm(sample.box, sphere.center_mm, sphere.radius_mm) -
                             k_tube_gun_inflation_mm;
            if (d < m.extra_mm) {
                m.extra_mm = d;
                m.extra_ms = sample.ms;
                m.extra_incoming = sample.incoming;
            }
        }
        for (V const& point : surfacePoints(sample.box, sample_mm)) {
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (isHumanArmKind(body[i].kind)) continue;
                double const d =
                    bodyPartOutsideMm(body[i], point.x, point.y, point.z) - k_tube_gun_inflation_mm;
                if (d < m.body_mm) {
                    m.body_mm = d;
                    m.body_part = i;
                    m.body_ms = sample.ms;
                    m.body_incoming = sample.incoming;
                }
            }
        }
        for (ThrusterGeometry const& orb : suitThrusters(suit)) {
            bool const main = isMainRole(orb.role);
            bool const waist = orb.role == ThrusterRole::k_waist;
            if (!main && !waist) continue;
            V const center{static_cast<double>(orb.center.right.numerical_value_in(mm)),
                           static_cast<double>(orb.center.forward.numerical_value_in(mm)),
                           static_cast<double>(orb.center.up.numerical_value_in(mm))};
            double const d = boxSphereMm(sample.box, center,
                                         static_cast<double>(orb.radius.numerical_value_in(mm))) -
                             k_tube_gun_inflation_mm;
            if (main && d < m.main_mm) {
                m.main_mm = d;
                m.main_ms = sample.ms;
                m.main_incoming = sample.incoming;
            }
            if (waist && d < m.waist_mm) {
                m.waist_mm = d;
                m.waist_ms = sample.ms;
                m.waist_incoming = sample.incoming;
            }
        }
    }

    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, {});
    BodyProportions const& proportions = geometry.body_proportions;
    Length const reach = MilliMeterF64{proportions.upper_arm_length + proportions.forearm_length} *
                         k_hold_reach_fraction;
    auto const excess = [&](detail::HandTarget const& target, BodySide side) {
        Vec3<Length> const wrist = target.palm - target.forward * detail::wristToPalm(suit);
        Vec3<Length> const shoulder = detail::readyArmPose(torso, side).shoulder;
        return (magnitude(wrist - shoulder) - reach).numerical_value_in(mm);
    };
    WeaponBoxPose const hand_over =
        tubeIncomingPoseOn(state, aim, layout.slot, keys, k_tube_in_end).box;
    m.right_reach_mm =
        excess(detail::gripTarget(hand_over, gun, suit, BodySide::k_right), BodySide::k_right);
    WeaponBoxPose const take_over =
        tubeOutgoingPoseOn(state, aim, layout.slot, keys, k_take_over_end).box;
    WeaponBoxPose const hand_back =
        tubeOutgoingPoseOn(state, aim, layout.slot, keys, k_hand_back_end).box;
    m.left_reach_mm =
        std::max(excess(detail::frontAttachTarget(take_over, gun, suit), BodySide::k_left),
                 excess(detail::frontAttachTarget(hand_back, gun, suit), BodySide::k_left));
    std::size_t const ms_steps = static_cast<std::size_t>(std::lround(duration_ms));
    for (double const pitch_deg : {-60.0, 0.0, 60.0}) {
        double const pitch = pitch_deg * std::numbers::pi / 180.0;
        WeaponAim const pitched{.frame = {0.0, std::cos(pitch), std::sin(pitch)}, .target = {}};
        std::optional<WeaponBoxPose> last_in;
        std::optional<SwitchGunPose> last_out;
        for (std::size_t k = 0; k <= ms_steps; ++k) {
            double const p = static_cast<double>(k) / static_cast<double>(ms_steps);
            WeaponBoxPose const in = tubeIncomingPoseOn(state, pitched, layout.slot, keys, p).box;
            SwitchGunPose const out = tubeOutgoingPoseOn(state, pitched, layout.slot, keys, p);
            if (last_in.has_value()) {
                bool const by_muzzle = last_out->holder == Holder::k_left_tube ||
                                       last_out->holder == Holder::k_left_hand;
                m.held_step_mm = std::max(
                    {m.held_step_mm, magnitude(rear(in) - rear(*last_in)),
                     magnitude(driven(out.box, by_muzzle) - driven(last_out->box, by_muzzle))});
            }
            last_in = in;
            last_out = out;
        }
    }
    return m;
}

weapon::WeaponType tubeStandInLargeGun() {
    weapon::WeaponType best = weapon::WeaponType::k_none;
    MilliMeterI32 best_right = 0 * mm;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.category != weapon::WeaponCategoryType::k_large) continue;
        MilliMeterI32 const right = weaponBoxHalfExtents(d.type).right;
        if (best == weapon::WeaponType::k_none || right > best_right) {
            best = d.type;
            best_right = right;
        }
    }
    return best;
}

TubeClearance measureTubeClearance(TubeLayoutState const& layout,
                                   std::span<TubeObstacleSphere const> extra) {
    double const inf = std::numeric_limits<double>::infinity();
    TubeClearance result{.body_mm = {inf, inf},
                         .main_mm = {inf, inf},
                         .gun_mm = {inf, inf},
                         .end_step_mm = {0.0, 0.0},
                         .own_stow_mm = inf,
                         .own_gun_mm = {inf, inf},
                         .shape_step_mm = {0.0, 0.0},
                         .stow_body_mm = inf,
                         .rest_body_mm = inf,
                         .rest_main_mm = inf,
                         .extra_mm = {inf, inf},
                         .stow_extra_mm = inf,
                         .rest_extra_mm = inf};
    PlayerState const base = extrasState(layout);
    suit::SuitType const suit = base.spawn.suit_type;
    std::optional<StowSlot> const own = tubeSlotOf(base, layout.slot);
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    std::span<BodyPart const> const body = suitCoreBody(suit);
    SuitGeometry const& geometry = suitGeometry(suit);
    NanosecondI64 const duration = suit::describe(suit).slot_switch_duration;
    std::size_t const steps = static_cast<std::size_t>(toNanos(duration) / 1'000'000);
    TickPoint const start = tickFromNanos(1'000'000'000);
    weapon::WeaponType const gun =
        base.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    auto const counts = [&](BodyPart const& part) {
        return !isHumanArmKind(part.kind) && part.kind != BodyPartKind::k_backpack;
    };
    auto const body_and_main = [&](TubeCurve const& curve, double& body_least, double& main_least,
                                   double& extra_least) {
        for (std::size_t q = 0; q <= 32; ++q) {
            V const p = tubeCurvePoint(curve, static_cast<double>(q) / 32.0);
            double const r = curve.radius_mm;
            if (magnitude(p - curve.shape.leg_mm[0]) < k_tube_root_skip * r) continue;
            extra_least = std::min(extra_least, sphereClearanceMm(extra, p, r));
            for (BodyPart const& part : body) {
                if (!counts(part)) continue;
                body_least = std::min(body_least, bodyPartOutsideMm(part, p.x, p.y, p.z) - r);
            }
            for (ThrusterGeometry const& orb : suitThrusters(suit)) {
                if (!isMainRole(orb.role)) continue;
                V const c{static_cast<double>(orb.center.right.numerical_value_in(mm)),
                          static_cast<double>(orb.center.forward.numerical_value_in(mm)),
                          static_cast<double>(orb.center.up.numerical_value_in(mm))};
                main_least = std::min(
                    main_least,
                    magnitude(p - c) - static_cast<double>(orb.radius.numerical_value_in(mm)) - r);
            }
        }
    };
    {
        PlayerState drawn = base;
        drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
        drawn.live.slots.switched_at.reset();
        for (TubeCurve const& curve : tubeCurves(drawn, aim, start)) {
            if (curve.slot != own) continue;
            body_and_main(curve, result.rest_body_mm, result.rest_main_mm, result.rest_extra_mm);
        }
    }
    {
        PlayerState stowed = base;
        stowed.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        stowed.live.slots.switched_at.reset();
        WeaponBoxPose const box = foldedOn(tubeStowPose(stowed, aim, layout.slot), gun);
        for (TubeCurve const& curve : tubeCurves(stowed, aim, start)) {
            if (curve.slot != own) continue;
            result.own_stow_mm =
                std::min(result.own_stow_mm, ownGunClearanceMm(curve, tubePolyline(curve), box));
            double ignored_main = inf;
            body_and_main(curve, result.stow_body_mm, ignored_main, result.stow_extra_mm);
        }
    }
    for (std::size_t path = 0; path < 2; ++path) {
        std::vector<V> last_ends;
        std::vector<TubePolyline> last_lines;
        PlayerState state = base;
        AgentPresentation presentation{};
        state.live.slots.switched_at = start;
        auto const melee = static_cast<std::uint8_t>(InventorySlot::k_melee);
        state.live.slots.current = path == 0 ? static_cast<std::uint8_t>(layout.slot) : melee;
        presentation.previous_slot = path == 0 ? melee : static_cast<std::uint8_t>(layout.slot);
        for (std::size_t k = 0; k <= steps; ++k) {
            TickPoint const now = start + (toNanos(duration) * static_cast<std::int64_t>(k) /
                                           static_cast<std::int64_t>(steps)) *
                                              ns;
            std::vector<WeaponBoxPose> guns;
            for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
                 i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
                auto const slot = static_cast<InventorySlot>(i);
                if (slot == layout.slot || i == state.live.slots.current ||
                    state.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) {
                    continue;
                }
                weapon::WeaponCategoryType const c =
                    carrierClass(suit, state.spawn.loadout.weapons, slot);
                if (c != weapon::WeaponCategoryType::k_small &&
                    c != weapon::WeaponCategoryType::k_medium &&
                    c != weapon::WeaponCategoryType::k_large) {
                    continue;
                }
                guns.push_back(idleWeaponPose(state, aim, now, slot, {}, presentation));
            }
            std::vector<TubeCurve> const curves = tubeCurves(state, aim, now, {}, presentation);
            std::optional<WeaponBoxPose> const own_box =
                ownGunBox(state, aim, now, presentation, layout.slot);
            std::vector<TubePolyline> lines;
            for (TubeCurve const& curve : curves) lines.push_back(tubePolyline(curve));
            for (std::size_t c = 0; c < curves.size(); ++c) {
                if (c < last_lines.size()) {
                    result.shape_step_mm[path] = std::max(
                        result.shape_step_mm[path], polylineHausdorffMm(lines[c], last_lines[c]));
                }
                if (curves[c].slot == own && own_box.has_value()) {
                    result.own_gun_mm[path] =
                        std::min(result.own_gun_mm[path],
                                 ownGunClearanceMm(curves[c], lines[c], foldedOn(*own_box, gun)));
                }
            }
            last_lines = lines;
            for (std::size_t c = 0; c < curves.size() && c < last_ends.size(); ++c) {
                result.end_step_mm[path] = std::max(
                    result.end_step_mm[path], magnitude(curves[c].shape.bend_mm[3] - last_ends[c]));
            }
            last_ends.clear();
            for (TubeCurve const& curve : curves) last_ends.push_back(curve.shape.bend_mm[3]);
            for (TubeCurve const& curve : curves) {
                for (std::size_t q = 0; q <= 32; ++q) {
                    V const p = tubeCurvePoint(curve, static_cast<double>(q) / 32.0);
                    double const r = curve.radius_mm;
                    if (magnitude(p - curve.shape.leg_mm[0]) < k_tube_root_skip * r) continue;
                    result.extra_mm[path] =
                        std::min(result.extra_mm[path], sphereClearanceMm(extra, p, r));
                    for (BodyPart const& part : body) {
                        if (!counts(part)) continue;
                        result.body_mm[path] = std::min(result.body_mm[path],
                                                        bodyPartOutsideMm(part, p.x, p.y, p.z) - r);
                    }
                    for (ThrusterGeometry const& orb : suitThrusters(suit)) {
                        if (!isMainRole(orb.role)) continue;
                        V const c{static_cast<double>(orb.center.right.numerical_value_in(mm)),
                                  static_cast<double>(orb.center.forward.numerical_value_in(mm)),
                                  static_cast<double>(orb.center.up.numerical_value_in(mm))};
                        result.main_mm[path] = std::min(
                            result.main_mm[path],
                            magnitude(p - c) -
                                static_cast<double>(orb.radius.numerical_value_in(mm)) - r);
                    }
                    for (WeaponBoxPose const& other : guns) {
                        result.gun_mm[path] =
                            std::min(result.gun_mm[path], boxSphereMm(other, p, r));
                    }
                }
            }
        }
    }
    return result;
}

TubeArmGunClearance measureTubeArmGun(TubeLayoutState const& layout, TubeSwitchKeys const& keys,
                                      double sample_mm, weapon::WeaponType arm_gun) {
    std::vector<double> const shares = tubeSampleShares(layout, keys);
    std::vector<Sample> const samples =
        tubePathSamples(layout, keys, shares, [](SwitchGunPose const&, SwitchGunPose const&) {});
    PlayerState hanging_state = layout.state;
    hanging_state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_gun;
    hanging_state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    hanging_state.live.slots.switched_at.reset();
    WeaponBoxPose const hanging = hangingWeaponPose(hanging_state, {0.0, 1.0, 0.0}, 1.0, arm_gun);
    TubeArmGunClearance c{
        .gun_mm = std::numeric_limits<double>::infinity(), .gun_ms = 0.0, .gun_incoming = false};
    for (Sample const& sample : samples) {
        double const d = boxBoxMm(sample.box, hanging, sample_mm) - k_tube_gun_inflation_mm;
        if (d < c.gun_mm) {
            c.gun_mm = d;
            c.gun_ms = sample.ms;
            c.gun_incoming = sample.incoming;
        }
    }
    return c;
}

TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout, double sample_mm) {
    PlayerState const& base = layout.state;
    weapon::WeaponType const gun =
        base.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    return measureTubeRightArm(
        layout, *tubeSwitchKeys(base.spawn.suit_type, *tubeSlotOf(base, layout.slot), gun),
        sample_mm);
}

TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout, TubeSwitchKeys const& keys,
                                          double sample_mm) {
    PlayerState const& base = layout.state;
    suit::SuitType const suit = base.spawn.suit_type;
    weapon::WeaponType const gun =
        base.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    std::int64_t const duration_ns = toNanos(suit::describe(suit).slot_switch_duration);
    double const duration_ms = static_cast<double>(duration_ns) / 1e6;
    double const r_upper = rightPartRadiusMm(suit, BodyPartKind::k_upper_arm);
    double const r_fore = rightPartRadiusMm(suit, BodyPartKind::k_forearm);
    TickPoint const start = tickFromNanos(1'000'000'000);
    auto const melee = static_cast<std::uint8_t>(InventorySlot::k_melee);
    double const inf = std::numeric_limits<double>::infinity();
    TubeRightArmClearance result{.upper_arm_mm = inf,
                                 .upper_arm_ms = 0.0,
                                 .upper_arm_incoming = false,
                                 .forearm_mm = inf,
                                 .forearm_ms = 0.0,
                                 .forearm_incoming = false};
    for (double const s : tubeSampleShares(layout, keys)) {
        for (bool const incoming : {true, false}) {
            SwitchGunPose const pose = incoming
                                           ? tubeIncomingPoseOn(base, aim, layout.slot, keys, s)
                                           : tubeOutgoingPoseOn(base, aim, layout.slot, keys, s);
            if (pose.holder == Holder::k_right_hand) continue;
            PlayerState state = base;
            AgentPresentation presentation{};
            state.live.slots.switched_at = start;
            state.live.slots.current = incoming ? static_cast<std::uint8_t>(layout.slot) : melee;
            presentation.previous_slot = incoming ? melee : static_cast<std::uint8_t>(layout.slot);
            TickPoint const now = start + std::llround(s * static_cast<double>(duration_ns)) * ns;
            HumanArmPose const arm = humanArmPoses(state, aim, now, {}, presentation).right;
            V const shoulder = mmOf(arm.shoulder);
            V const elbow = mmOf(arm.elbow);
            V const middle = (elbow + mmOf(arm.wrist)) * 0.5;
            double const ms = s * duration_ms;
            for (V const& p : surfacePoints(foldedOn(pose.box, gun), sample_mm)) {
                double const upper =
                    segmentDistanceMm(p, shoulder, elbow) - r_upper - k_tube_gun_inflation_mm;
                double const fore =
                    segmentDistanceMm(p, elbow, middle) - r_fore - k_tube_gun_inflation_mm;
                if (upper < result.upper_arm_mm) {
                    result.upper_arm_mm = upper;
                    result.upper_arm_ms = ms;
                    result.upper_arm_incoming = incoming;
                }
                if (fore < result.forearm_mm) {
                    result.forearm_mm = fore;
                    result.forearm_ms = ms;
                    result.forearm_incoming = incoming;
                }
            }
        }
    }
    return result;
}

double tubeMaxStretch(TubeLayoutState const& layout) {
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    auto const length = [](TubeCurve const& curve) {
        double total = 0.0;
        V previous = tubeCurvePoint(curve, 0.0);
        for (std::size_t k = 1; k <= 64; ++k) {
            V const point = tubeCurvePoint(curve, static_cast<double>(k) / 64.0);
            total += magnitude(point - previous);
            previous = point;
        }
        return total;
    };
    PlayerState drawn = layout.state;
    drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    TickPoint const start = tickFromNanos(1'000'000'000);
    std::vector<TubeCurve> const rest = tubeCurves(drawn, aim, start);
    std::size_t const steps = static_cast<std::size_t>(std::lround(1.0 / k_tube_sample_share));
    NanosecondI64 const duration =
        suit::describe(layout.state.spawn.suit_type).slot_switch_duration;
    double stretch = 0.0;
    for (bool const incoming : {true, false}) {
        PlayerState state = layout.state;
        AgentPresentation presentation{};
        state.live.slots.switched_at = start;
        if (incoming) {
            state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
            presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
        } else {
            state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
            presentation.previous_slot = static_cast<std::uint8_t>(layout.slot);
        }
        for (std::size_t k = 0; k <= steps; ++k) {
            TickPoint const now = start + (toNanos(duration) * static_cast<std::int64_t>(k) /
                                           static_cast<std::int64_t>(steps)) *
                                              ns;
            std::vector<TubeCurve> const curves = tubeCurves(state, aim, now, {}, presentation);
            for (std::size_t i = 0; i < curves.size() && i < rest.size(); ++i) {
                double const base = length(rest[i]);
                if (base > 1e-9) stretch = std::max(stretch, length(curves[i]) / base);
            }
        }
    }
    return stretch;
}

LiftArmClearance measureLiftArmClearance(TubeLayoutState const& layout,
                                         TubeSwitchKeys const& keys) {
    PlayerState const& state = layout.state;
    suit::SuitType const suit = state.spawn.suit_type;
    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, {});
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
    Vec3<Length> const root = detail::weaponArmRootOn(state, torso, 1.0);
    ArmDirections const idle = armKeyframeDirections(ArmKeyframe::k_idle, suit, 1.0);
    Vec3<double> const h0 = idle.segment[2];
    Vec3<double> const h1 = armKeyframeDirections(ArmKeyframe::k_switch_lift, suit, 1.0).segment[2];
    double const radius =
        static_cast<double>(suitGeometry(suit).arm.segment_radius.numerical_value_in(mm));
    double const duration_ms =
        static_cast<double>(toNanos(suit::describe(suit).slot_switch_duration)) / 1e6;
    std::int64_t const steps = std::llround(duration_ms / k_lift_arm_sample_ms);
    auto const distance = [&](Vec3<double> const& hand, double p) {
        ArmDirections directions = idle;
        directions.segment[2] = hand;
        std::array<Vec3<Length>, 4> const joints = armForward(root, chest, directions, lengths, 3);
        double least = std::numeric_limits<double>::infinity();
        for (WeaponBoxPose const& box :
             {tubeIncomingPoseOn(state, aim, layout.slot, keys, p).box,
              tubeOutgoingPoseOn(state, aim, layout.slot, keys, p).box}) {
            for (std::size_t s = 0; s < 3; ++s) {
                for (int j = 0; j <= 40; ++j) {
                    Vec3<Length> const q = joints[s] + (joints[s + 1] - joints[s]) * (j / 40.0);
                    Vec3<double> const point{q.x.numerical_value_in(mm), q.y.numerical_value_in(mm),
                                             q.z.numerical_value_in(mm)};
                    least = std::min(least, liftBoxDistanceMm(box, point) - radius);
                }
            }
        }
        return least;
    };
    TickPoint const t0 = tickFromNanos(2'000'000'000);
    PlayerState rest = state;
    rest.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    rest.live.slots.switched_at.reset();
    PlayerState drawing = rest;
    drawing.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    drawing.live.slots.switched_at = t0;
    AgentPresentation const presentation = foldPresentation({}, rest, drawing, nullptr, t0);
    LiftArmClearance result{.inside_ms = 0.0, .return_mm = std::numeric_limits<double>::infinity()};
    std::int64_t inside_samples = 0;
    Vec3<double> hand = h0;
    for (std::int64_t k = 0; k <= steps; ++k) {
        TickPoint const now =
            t0 + std::llround(static_cast<double>(k) * k_lift_arm_sample_ms * 1e6) * ns;
        double const lift = tubeLiftWeight(drawing, now, presentation);
        Vec3<double> const target = normalized((h0 * (1.0 - lift)) + (h1 * lift));
        double const rate = lift > 0.0
                                ? std::max(k_switch_lift_turn_rad_s, k_arm_follow_floor_rad_s)
                                : k_arm_follow_floor_rad_s;
        if (k > 0) hand = slewedAxis(hand, target, rate * k_lift_arm_sample_ms / 1000.0);
        if (distance(hand, static_cast<double>(k) / static_cast<double>(steps)) < 0.0) {
            ++inside_samples;
        }
    }
    result.inside_ms = static_cast<double>(inside_samples) * k_lift_arm_sample_ms;
    double const angle = std::atan2(magnitude(cross(h0, h1)), dot(h0, h1));
    for (int i = 0; i <= 40; ++i) {
        Vec3<double> const back = slewedAxis(h1, h0, (i / 40.0) * angle);
        result.return_mm = std::min(result.return_mm, distance(back, 1.0));
    }
    return result;
}

SwitchPartClearance measureSwitchParts(PlayerState const& state, InventorySlot from,
                                       InventorySlot to, double sample_mm) {
    suit::SuitType const suit = state.spawn.suit_type;
    SlotWeapons const& weapons = state.spawn.loadout.weapons;
    TickPoint const t0 = tickFromNanos(2'000'000'000);
    TickPoint const t1 = t0 - 1'000'000'000 * ns;
    PlayerState s0 = state;
    s0.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s0.live.slots.switched_at.reset();
    PlayerState s1 = s0;
    s1.live.slots.current = static_cast<std::uint8_t>(from);
    s1.live.slots.switched_at = t1;
    PlayerState s2 = s1;
    s2.live.slots.current = static_cast<std::uint8_t>(to);
    s2.live.slots.switched_at = t0;
    AgentPresentation const p1 = foldPresentation({}, s0, s1, nullptr, t1);
    AgentPresentation const p2 = foldPresentation(p1, s1, s2, nullptr, t0);

    std::int64_t duration_ns = toNanos(slotPathDuration(suit, weapons, to, SlotPathKind::k_draw));
    if (from != InventorySlot::k_melee) {
        duration_ns = std::max(
            duration_ns, toNanos(slotPathDuration(suit, weapons, from, SlotPathKind::k_stow)));
    }
    std::int64_t const duration_ms = (duration_ns + 999'999) / 1'000'000;

    WeaponAim const aim{.frame = {0.0, 1.0, 0.0}, .target = {}};
    SwitchPartClearance result{.least_mm = std::numeric_limits<double>::infinity(),
                               .least_ms = 0.0,
                               .first = weapon::WeaponType::k_none,
                               .second = weapon::WeaponType::k_none,
                               .below_zero_ms = 0};
    for (std::int64_t k = 0; k <= duration_ms; ++k) {
        TickPoint const now = t0 + k * 1'000'000 * ns;
        auto const boxes = weaponBoxPoses(s2, aim, now, {}, p2);
        TubeSwitchPoses const tube = tubeSwitchPoses(s2, aim, now, {}, p2);
        std::array<bool, k_inventory_slot_count> on_path{};
        for (std::optional<SwitchGunPose> const* pose :
             {&tube.incoming, &tube.outgoing, &tube.outgoing_other}) {
            if (pose->has_value()) on_path[static_cast<std::size_t>((*pose)->slot)] = true;
        }
        for (std::optional<SwitchGunPose> const& pose : tube.returning) {
            if (pose.has_value()) on_path[static_cast<std::size_t>(pose->slot)] = true;
        }
        std::array<std::optional<WeaponPartPoses>, k_inventory_slot_count> parts{};
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (slot == InventorySlot::k_melee || slot == InventorySlot::k_arm) continue;
            if (!boxes[i].has_value()) continue;
            double const fold = 1.0 - weaponOpenFraction(s2, p2, now, slot);
            parts[i] = weaponPartPoses(*boxes[i], weapons[i], 0.0, fold, 0.0,
                                       carrierClass(suit, weapons, slot));
        }
        double least = std::numeric_limits<double>::infinity();
        std::size_t least_a = 0;
        std::size_t least_b = 0;
        for (std::size_t a = 0; a < k_inventory_slot_count; ++a) {
            if (!parts[a].has_value()) continue;
            for (std::size_t b = a + 1; b < k_inventory_slot_count; ++b) {
                if (!parts[b].has_value() || (!on_path[a] && !on_path[b])) continue;
                for (std::size_t i = 0; i < parts[a]->count; ++i) {
                    for (std::size_t j = 0; j < parts[b]->count; ++j) {
                        double const d =
                            boxBoxMm(parts[a]->parts[i].pose, parts[b]->parts[j].pose, sample_mm);
                        if (d < least) {
                            least = d;
                            least_a = a;
                            least_b = b;
                        }
                    }
                }
            }
        }
        if (least < 0.0) ++result.below_zero_ms;
        if (least < result.least_mm) {
            result.least_mm = least;
            result.least_ms = static_cast<double>(k);
            result.first = weapons[least_a];
            result.second = weapons[least_b];
        }
    }
    return result;
}

}  // namespace unbound
