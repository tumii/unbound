/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/arm_layout/carry_probe.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <tuple>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::tools {
namespace {

using P = Vec3<double>;
using Category = weapon::WeaponCategoryType;

/// \brief The grid's view follows, lateral offsets, drops, backs and tilts.
constexpr double k_follows[] = {0.0, 0.5};
constexpr double k_laterals_mm[] = {-100.0, -50.0, 0.0, 50.0, 100.0};
constexpr double k_drops_mm[] = {50.0, 100.0, 150.0, 200.0, 250.0, 300.0, 350.0};
constexpr double k_backs_mm[] = {0.0, 50.0, 100.0, 150.0, 200.0};
constexpr double k_tilts_deg[] = {0.0, 15.0, 30.0, 45.0, 60.0};

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The untyped mm point `p` as a length vector.
Vec3<Length> lengthOf(P const& p) { return Vec3<Length>{p.x * mm, p.y * mm, p.z * mm}; }

/// \brief The chest bone of `torso`.
BoneFrame const& chestOf(SkeletonPose const& torso) {
    return torso.bones[toUnderlying(Bone::k_chest)];
}

/// \brief Whether `a` and `b` are equal in every component.
template <typename Q>
bool sameVec(Vec3<Q> const& a, Vec3<Q> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// \brief Whether the two bone frames are equal in every component.
bool sameFrame(BoneFrame const& a, BoneFrame const& b) {
    return sameVec(a.origin, b.origin) && sameVec(a.right, b.right) &&
           sameVec(a.forward, b.forward) && sameVec(a.up, b.up);
}

/// \brief `v` (a direction) carried from the frame `from` onto the frame `to`.
P carriedDirection(BoneFrame const& from, BoneFrame const& to, P const& v) {
    return to.right * dot(v, from.right) + to.forward * dot(v, from.forward) +
           to.up * dot(v, from.up);
}

/// \brief `box` carried rigidly from the frame `from` onto the frame `to`; `box` itself when the
///   frames are equal.
WeaponBoxPose carriedBox(BoneFrame const& from, BoneFrame const& to, WeaponBoxPose const& box) {
    if (sameFrame(from, to)) return box;
    P const local = mmOf(box.center) - mmOf(from.origin);
    P const center = mmOf(to.origin) + carriedDirection(from, to, local);
    return WeaponBoxPose{lengthOf(center), carriedDirection(from, to, box.forward),
                         carriedDirection(from, to, box.right), carriedDirection(from, to, box.up),
                         box.half_extents};
}

/// \brief `v` turned about +x by `angle_rad` (right-handed).
P turnedAboutX(P const& v, double c, double s) {
    return P{v.x, (v.y * c) - (v.z * s), (v.y * s) + (v.z * c)};
}

/// \brief `v` turned about the unit axis `k` by the angle of cosine `c` and sine `s`
///   (right-handed, Rodrigues).
P turnedAbout(P const& v, P const& k, double c, double s) {
    return (v * c) + (cross(k, v) * s) + (k * (dot(k, v) * (1.0 - c)));
}

/// \brief The rest carry `rest` of `w` for `suit` posed on the chest bone `to` (rest chest bone
///   `from`) at view pitch `pitch_deg`: carried rigidly, then turned about the axis through its
///   right-hand grip point along `to.right` by `follow * pitch_deg`; no turn when that angle is 0.
WeaponBoxPose posedCarry(suit::SuitType suit, weapon::WeaponType w, WeaponBoxPose const& rest,
                         BoneFrame const& from, BoneFrame const& to, double follow,
                         double pitch_deg) {
    WeaponBoxPose box = carriedBox(from, to, rest);
    double const angle = follow * pitch_deg;
    if (angle == 0.0) return box;
    double const a = angle * std::numbers::pi / 180.0;
    double const c = std::cos(a);
    double const s = std::sin(a);
    P const axis = to.right;
    P const grip = mmOf(gripPalmPoint(box, w, suit, BodySide::k_right));
    WeaponBoxPose turned = box;
    turned.center = lengthOf(grip + turnedAbout(mmOf(box.center) - grip, axis, c, s));
    turned.forward = turnedAbout(box.forward, axis, c, s);
    turned.right = turnedAbout(box.right, axis, c, s);
    turned.up = turnedAbout(box.up, axis, c, s);
    return turned;
}

/// \brief The level held box of `w` on `carrier` for `suit` (`firingWeaponPose` at pitch 0).
WeaponBoxPose levelHeldBox(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    auto const [weapons, slot] = placedOn(suit, w, carrier);
    PlayerState state = armLayoutState(suit, 0.0);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    return firingWeaponPose(state, armLayoutAim(suit, 0.0), slot);
}

/// \brief The rest carry of `candidate` for the level held box `held` of `w` (plan construction:
///   the turn about +x through the right grip, then the move right, back and down).
WeaponBoxPose restCarry(suit::SuitType suit, weapon::WeaponType w, WeaponBoxPose const& held,
                        CarryCandidate const& candidate) {
    WeaponBoxPose box = held;
    if (candidate.tilt_deg != 0.0) {
        double const a = -candidate.tilt_deg * std::numbers::pi / 180.0;
        double const c = std::cos(a);
        double const s = std::sin(a);
        P const grip = mmOf(gripPalmPoint(held, w, suit, BodySide::k_right));
        box.center = lengthOf(grip + turnedAboutX(mmOf(held.center) - grip, c, s));
        box.forward = turnedAboutX(held.forward, c, s);
        box.right = turnedAboutX(held.right, c, s);
        box.up = turnedAboutX(held.up, c, s);
    }
    if (candidate.lateral_mm != 0.0 || candidate.back_mm != 0.0 || candidate.drop_mm != 0.0) {
        box.center = lengthOf(mmOf(box.center) +
                              P{candidate.lateral_mm, -candidate.back_mm, -candidate.drop_mm});
    }
    return box;
}

/// \brief The robot gun's ready progress values measured.
constexpr std::array<double, 5> k_taus{0.0, 0.25, 0.5, 0.75, 1.0};

/// \brief The face grid of the stage-1 (coarse) and stage-2 (full) samples.
constexpr int k_coarse_grid = 3;
constexpr int k_full_grid = 5;

/// \brief The screen-share ray grid and the view's tangents (vertical FOV 90 degrees, 16:9).
constexpr int k_screen_columns = 64;
constexpr int k_screen_rows = 36;
constexpr double k_tan_half_vertical = 1.0;
constexpr double k_tan_half_horizontal = 16.0 / 9.0;

/// \brief The lowest whole-degree pitch and the number of pitches the scenes are cached for.
constexpr I32 k_scene_pitch_min = -89;
constexpr std::size_t k_scene_pitch_count = 179;

/// \brief `|v|`.
double normOf(P const& v) { return std::sqrt(dot(v, v)); }

/// \brief An oriented box in untyped mm: centre, axes, half extents (x right, y up, z forward)
///   and a bounding radius.
struct Box {
    P center;
    P right;
    P up;
    P forward;
    P half;
    double bound = 0.0;
};

/// \brief `pose` as a `Box`.
Box boxOf(WeaponBoxPose const& pose) {
    P const h = mmOf(pose.half_extents);
    return Box{mmOf(pose.center), pose.right, pose.up, pose.forward, h, normOf(h)};
}

/// \brief `part` as a `Box`: a cylinder's or frustum's radial half extents both the larger of its
///   two, a rounded box its box envelope.
Box partBoxOf(WeaponPartPose const& part) {
    Box box = boxOf(part.pose);
    if (checkedShape(part.shape) != WeaponPartShape::k_box) {
        double const radial = std::max(box.half.x, box.half.y);
        box.half = P{radial, radial, box.half.z};
        box.bound = normOf(box.half);
    }
    return box;
}

/// \brief The boxes of every part of `poses`.
std::vector<Box> partBoxesOf(WeaponPartPoses const& poses) {
    std::vector<Box> boxes;
    for (std::size_t i = 0; i < poses.count; ++i) boxes.push_back(partBoxOf(poses.parts[i]));
    return boxes;
}

/// \brief The signed distance (mm) of `p` to `box`: the Euclidean distance to its surface
///   outside, minus the depth to the nearest face inside.
double boxDistanceMm(Box const& box, P const& p) {
    P const d = p - box.center;
    double const qx = std::abs(dot(d, box.right)) - box.half.x;
    double const qy = std::abs(dot(d, box.up)) - box.half.y;
    double const qz = std::abs(dot(d, box.forward)) - box.half.z;
    double const ox = std::max(qx, 0.0);
    double const oy = std::max(qy, 0.0);
    double const oz = std::max(qz, 0.0);
    return std::sqrt((ox * ox) + (oy * oy) + (oz * oz)) + std::min(std::max({qx, qy, qz}), 0.0);
}

/// \brief Appends the surface samples of `box` on an `n` x `n` grid per face, edges included.
/// \pre `n >= 2`.
void appendSamples(Box const& box, int n, std::vector<P>& points) {
    std::array<P, 3> const axes = {box.right, box.up, box.forward};
    std::array<double, 3> const half = {box.half.x, box.half.y, box.half.z};
    for (std::size_t normal = 0; normal < 3; ++normal) {
        std::size_t const a = (normal + 1) % 3;
        std::size_t const b = (normal + 2) % 3;
        for (double const sign : {-1.0, 1.0}) {
            for (int i = 0; i < n; ++i) {
                for (int j = 0; j < n; ++j) {
                    double const sa = -half[a] + (2.0 * half[a] * i / (n - 1));
                    double const sb = -half[b] + (2.0 * half[b] * j / (n - 1));
                    points.push_back(box.center + axes[normal] * (sign * half[normal]) +
                                     axes[a] * sa + axes[b] * sb);
                }
            }
        }
    }
}

/// \brief The distance (mm) from `p` to the segment `a`-`b`.
double segmentDistanceMm(P const& p, P const& a, P const& b) {
    P const ab = b - a;
    double const length_sq = dot(ab, ab);
    double const t = length_sq > 0.0 ? std::clamp(dot(p - a, ab) / length_sq, 0.0, 1.0) : 0.0;
    return normOf(p - (a + ab * t));
}

/// \brief A set of boxes with their coarse and full samples and a bounding sphere.
struct Solid {
    std::vector<Box> boxes;
    std::vector<P> coarse;
    std::vector<P> full;
    P center;
    double bound = 0.0;
};

/// \brief The solid of `boxes`, its bounding sphere about the first box's centre, sampled on
///   `coarse_grid` and `full_grid` per face (a zero grid leaves those samples empty).
/// \pre `boxes` non-empty.
Solid solidOf(std::vector<Box> boxes, int coarse_grid, int full_grid) {
    Solid solid;
    solid.boxes = std::move(boxes);
    solid.center = solid.boxes.front().center;
    for (Box const& box : solid.boxes) {
        solid.bound = std::max(solid.bound, normOf(box.center - solid.center) + box.bound);
        if (coarse_grid > 0) appendSamples(box, coarse_grid, solid.coarse);
        if (full_grid > 0) appendSamples(box, full_grid, solid.full);
    }
    return solid;
}

/// \brief One robot case: the gun `gun` at ready progress `tau` (0 for a hanging gun), its parts
///   and its arm's joints.
struct RobotCase {
    weapon::WeaponType gun;
    double tau;
    Solid solid;
    std::array<P, 3> joint;
};

/// \brief One stow obstacle carried by the posed chest.
struct StowSolid {
    weapon::WeaponType weapon;
    std::vector<Box> boxes;
};

/// \brief Everything the gaps read at one view pitch.
struct CarryScene {
    PlayerState state;
    BoneFrame chest;
    std::vector<BodyPartPose> body;
    std::vector<std::pair<P, double>> orbs;
    std::vector<StowSolid> stows;
    std::vector<RobotCase> ready;
    std::vector<RobotCase> hang;
    P shoulder;
};

/// \brief Whether `kind` is a human arm part (excluded from the body obstacles).
bool armPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief The robot case of `ready` for gun `gun` on carrier `carrier` at `tau`.
RobotCase readyCase(ArmReadyPose const& ready, weapon::WeaponType gun, Category carrier,
                    double tau) {
    return RobotCase{
        gun,
        tau,
        solidOf(partBoxesOf(weaponPartPoses(ready.gun, gun, 0.0, 1.0 - tau, 0.0, carrier)),
                k_coarse_grid, k_full_grid),
        {mmOf(ready.joint[0]), mmOf(ready.joint[1]), mmOf(ready.joint[2])}};
}

/// \brief The hanging robot case of gun `gun` on `side` of `layout` at `pitch_deg`.
RobotCase hangCase(ArmLayout const& layout, suit::SuitType suit, weapon::WeaponType gun,
                   double side, double pitch_deg) {
    ArmLayoutHang const hang = armLayoutHang(layout, suit, gun, side, pitch_deg);
    Category const carrier = side > 0.0 ? Category::k_arm : Category::k_large;
    return RobotCase{gun,
                     0.0,
                     solidOf(partBoxesOf(weaponPartPoses(hang.gun, gun, 0.0, 1.0, 0.0, carrier)),
                             k_coarse_grid, k_full_grid),
                     {mmOf(hang.joint[0]), mmOf(hang.joint[1]), mmOf(hang.joint[2])}};
}

/// \brief The scene of `suit` at `pitch_deg`.
CarryScene buildScene(suit::SuitType suit, I32 pitch_deg) {
    double const p = pitch_deg;
    CarryScene scene;
    scene.state = armLayoutState(suit, p);
    SkeletonPose const torso = armLayoutTorso(suit, p);
    BoneFrame const rest_chest = chestOf(armLayoutTorso(suit, 0.0));
    scene.chest = chestOf(torso);
    BodyPartPoses const parts = bodyPartPosesOn(scene.state, torso, BodyLayer::k_drawn);
    for (std::size_t i = 0; i < parts.count; ++i) {
        if (!armPart(parts.parts[i].kind)) scene.body.push_back(parts.parts[i]);
    }
    for (ThrusterGeometry const& orb : suitThrusters(suit)) {
        scene.orbs.emplace_back(mmOf(restPointOn(suit, torso, thrusterBone(orb), orb.center)),
                                static_cast<double>(orb.radius.numerical_value_in(mm)));
    }
    for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
        StowSolid solid{stow.weapon, {}};
        for (std::size_t i = 0; i < stow.solid_count; ++i) {
            solid.boxes.push_back(boxOf(carriedBox(rest_chest, scene.chest, stow.solids[i])));
        }
        scene.stows.push_back(std::move(solid));
    }
    ArmLayout const layout = suitArmLayout(suit);
    for (weapon::WeaponType const gun : armGunSet(suit, 1.0)) {
        if (gun == weapon::WeaponType::k_grapple) continue;
        for (double const tau : k_taus) {
            scene.ready.push_back(readyCase(armLayoutReady(layout, suit, gun, 1.0, p, tau), gun,
                                            Category::k_arm, tau));
        }
    }
    std::span<weapon::WeaponType const> const large = armGunSet(suit, -1.0);
    for (weapon::WeaponType const gun : large) {
        for (double const tau : k_taus) {
            scene.ready.push_back(readyCase(armLayoutReady(layout, suit, gun, -1.0, p, tau), gun,
                                            Category::k_large, tau));
        }
    }
    if (!large.empty()) {
        for (weapon::WeaponType const gun : large) {
            scene.hang.push_back(hangCase(layout, suit, gun, -1.0, p));
        }
        scene.hang.push_back(hangCase(layout, suit, weapon::WeaponType::k_railgun, 1.0, p));
    }
    scene.shoulder = mmOf(torso.bones[toUnderlying(Bone::k_right_upper_arm)].origin);
    return scene;
}

/// \brief The scene of `suit` at the whole-degree pitch `pitch_deg`, built once and shared
///   (thread-safe).
/// \pre `suit` valid; `pitch_deg` in [-89, 89].
CarryScene const& sceneAt(suit::SuitType suit, I32 pitch_deg) {
    static std::array<std::array<std::once_flag, k_scene_pitch_count>, 3> once;
    static std::array<std::array<CarryScene, k_scene_pitch_count>, 3> scenes;
    std::size_t const s = toUnderlying(suit);
    auto const i = static_cast<std::size_t>(pitch_deg - k_scene_pitch_min);
    std::call_once(once[s][i], [&] { scenes[s][i] = buildScene(suit, pitch_deg); });
    return scenes[s][i];
}

/// \brief Keeps `gap` and its case in `worst` when smaller.
void keep(CarryWorst& worst, double gap, weapon::WeaponType w, weapon::WeaponType robot, double tau,
          I32 pitch_deg) {
    if (gap < worst.gap_mm) worst = CarryWorst{gap, w, robot, tau, pitch_deg};
}

/// \brief The worst gaps of one gun.
struct GunGaps {
    CarryWorst body, orb, robot_gun, robot_arm, hang, stow, reach;
    bool visible = false;
    double share = 0.0;
};

/// \brief The smallest of the seven hard gaps of `g`.
double minHard(GunGaps const& g) {
    return std::min({g.body.gap_mm, g.orb.gap_mm, g.robot_gun.gap_mm, g.robot_arm.gap_mm,
                     g.hang.gap_mm, g.stow.gap_mm, g.reach.gap_mm});
}

/// \brief Keeps in `gun` the gaps between the carry `carry` (samples `samples`) and the gun of
///   `robot`, both ways, and in `arm` those to its arm's two segments.
/// \detail A part whose bounding sphere keeps at least the current worst gap from the carry's
///   is skipped: it cannot lower the worst.
void robotGaps(Solid const& carry, std::vector<P> const& samples, RobotCase const& robot, bool full,
               CarryWorst& gun, CarryWorst& arm, weapon::WeaponType w, I32 pitch) {
    double const apart = normOf(carry.center - robot.solid.center) - carry.bound;
    if (apart - robot.solid.bound < gun.gap_mm) {
        for (Box const& box : robot.solid.boxes) {
            if (normOf(carry.center - box.center) - carry.bound - box.bound >= gun.gap_mm) {
                continue;
            }
            for (P const& s : samples) {
                keep(gun, boxDistanceMm(box, s), w, robot.gun, robot.tau, pitch);
            }
        }
        std::vector<P> const& robot_samples = full ? robot.solid.full : robot.solid.coarse;
        for (Box const& box : carry.boxes) {
            if (normOf(robot.solid.center - box.center) - robot.solid.bound - box.bound >=
                gun.gap_mm) {
                continue;
            }
            for (P const& s : robot_samples) {
                keep(gun, boxDistanceMm(box, s), w, robot.gun, robot.tau, pitch);
            }
        }
    }
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    for (std::size_t j = 0; j + 1 < robot.joint.size(); ++j) {
        P const& a = robot.joint[j];
        P const& b = robot.joint[j + 1];
        if (segmentDistanceMm(carry.center, a, b) - carry.bound - r >= arm.gap_mm) continue;
        for (P const& s : samples) {
            keep(arm, segmentDistanceMm(s, a, b) - r, w, robot.gun, robot.tau, pitch);
        }
    }
}

/// \brief Whether the ray from `origin` along `dir` hits `box` at a non-negative parameter (slab
///   test).
bool rayHits(Box const& box, P const& origin, P const& dir) {
    P const o = origin - box.center;
    double t_min = 0.0;
    double t_max = std::numeric_limits<double>::infinity();
    std::array<P, 3> const axes = {box.right, box.up, box.forward};
    std::array<double, 3> const half = {box.half.x, box.half.y, box.half.z};
    for (std::size_t i = 0; i < 3; ++i) {
        double const od = dot(o, axes[i]);
        double const dd = dot(dir, axes[i]);
        if (std::abs(dd) < 1e-12) {
            if (std::abs(od) > half[i]) return false;
            continue;
        }
        double const t1 = (-half[i] - od) / dd;
        double const t2 = (half[i] - od) / dd;
        t_min = std::max(t_min, std::min(t1, t2));
        t_max = std::min(t_max, std::max(t1, t2));
        if (t_max < t_min) return false;
    }
    return true;
}

/// \brief Whether `p` lies in the view frustum from `eye` (view +y, up +z).
bool inFrustum(P const& eye, P const& p) {
    P const d = p - eye;
    return d.y > 0.0 && std::abs(d.z) <= d.y * k_tan_half_vertical &&
           std::abs(d.x) <= d.y * k_tan_half_horizontal;
}

/// \brief The fraction of the pixel-centre rays from `eye` that hit a box of `boxes`.
double screenShare(P const& eye, std::vector<Box> const& boxes) {
    int hits = 0;
    for (int i = 0; i < k_screen_columns; ++i) {
        double const u = ((2.0 * (i + 0.5) / k_screen_columns) - 1.0) * k_tan_half_horizontal;
        for (int j = 0; j < k_screen_rows; ++j) {
            double const v = ((2.0 * (j + 0.5) / k_screen_rows) - 1.0) * k_tan_half_vertical;
            P const dir{u, 1.0, v};
            for (Box const& box : boxes) {
                if (rayHits(box, eye, dir)) {
                    ++hits;
                    break;
                }
            }
        }
    }
    return static_cast<double>(hits) / (k_screen_columns * k_screen_rows);
}

/// \brief The carry solid of `box` for gun `w` on `carrier`: its parts on the full grid when
///   `full`, else the envelope box on the coarse grid.
Solid carrySolid(WeaponBoxPose const& box, weapon::WeaponType w, Category carrier, bool full) {
    if (full) {
        return solidOf(partBoxesOf(weaponPartPoses(box, w, 0.0, 0.0, 0.0, carrier)), 0,
                       k_full_grid);
    }
    return solidOf({boxOf(box)}, k_coarse_grid, 0);
}

/// \brief The gaps of gun `w` on `carrier` for `suit` with the rest carry `rest` and view follow
///   `follow` at `pitches`, and its view at pitch 0.
GunGaps gunGaps(suit::SuitType suit, weapon::WeaponType w, Category carrier,
                WeaponBoxPose const& rest, double follow, std::span<I32 const> pitches, bool full) {
    GunGaps g;
    CarryScene const& level_scene = sceneAt(suit, 0);
    BodyProportions const& proportions = suitGeometry(suit).body_proportions;
    double const reach = k_hold_reach_fraction *
                         static_cast<double>(proportions.upper_arm_length.numerical_value_in(mm) +
                                             proportions.forearm_length.numerical_value_in(mm));
    double const to_palm = detail::wristToPalm(suit).numerical_value_in(mm);
    weapon::WeaponType const none = weapon::WeaponType::k_none;
    for (I32 const pitch : pitches) {
        CarryScene const& scene = sceneAt(suit, pitch);
        WeaponBoxPose const box =
            posedCarry(suit, w, rest, level_scene.chest, scene.chest, follow, pitch);
        Solid const carry = carrySolid(box, w, carrier, full);
        std::vector<P> const& samples = full ? carry.full : carry.coarse;
        for (P const& s : samples) {
            Vec3<Length> const point = lengthOf(s);
            for (BodyPartPose const& part : scene.body) {
                keep(g.body, posedBodyPartOutsideMm(scene.state, BodyLayer::k_drawn, part, point),
                     w, none, 1.0, pitch);
            }
            for (auto const& [center, radius] : scene.orbs) {
                keep(g.orb, normOf(s - center) - radius, w, none, 1.0, pitch);
            }
        }
        for (RobotCase const& robot : scene.ready) {
            robotGaps(carry, samples, robot, full, g.robot_gun, g.robot_arm, w, pitch);
        }
        for (RobotCase const& robot : scene.hang) {
            robotGaps(carry, samples, robot, full, g.hang, g.hang, w, pitch);
        }
        for (StowSolid const& stow : scene.stows) {
            if (stow.weapon == w) continue;
            for (Box const& solid : stow.boxes) {
                if (normOf(carry.center - solid.center) - carry.bound - solid.bound >=
                    g.stow.gap_mm) {
                    continue;
                }
                for (P const& s : samples) {
                    keep(g.stow, boxDistanceMm(solid, s), w, stow.weapon, 1.0, pitch);
                }
            }
        }
        detail::HandTarget const grip = detail::gripTarget(box, w, suit, BodySide::k_right);
        double const wrist_to_shoulder =
            normOf(mmOf(grip.palm) - (grip.forward * to_palm) - scene.shoulder);
        keep(g.reach, reach - wrist_to_shoulder, w, none, 1.0, pitch);
    }
    Solid const view = carrySolid(rest, w, carrier, full);
    P const eye = mmOf(eyePointForLook(level_scene.state, std::numbers::pi / 2.0, 0.0));
    P const center = mmOf(rest.center);
    for (P const& s : full ? view.full : view.coarse) {
        if (dot(s - center, rest.forward) > 0.0 && inFrustum(eye, s)) {
            g.visible = true;
            break;
        }
    }
    g.share = screenShare(eye, view.boxes);
    return g;
}

/// \brief Keeps `from` in `into` when smaller.
void keepWorst(CarryWorst& into, CarryWorst const& from) {
    if (from.gap_mm < into.gap_mm) into = from;
}

/// \brief The hand-held guns of `carrier`: every weapon of category `k_side_arm`, `k_small` or
///   `k_medium` the carrier takes, ascending.
std::vector<weapon::WeaponType> carrierGuns(Category carrier) {
    std::vector<weapon::WeaponType> guns;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const own = weapon::category(w);
        bool const held =
            own == Category::k_side_arm || own == Category::k_small || own == Category::k_medium;
        if (held && carrierTakes(carrier, own)) guns.push_back(w);
    }
    return guns;
}

}  // namespace

std::vector<CarryCandidate> carryGrid() {
    std::vector<CarryCandidate> grid;
    for (double const follow : k_follows) {
        for (double const lateral : k_laterals_mm) {
            for (double const drop : k_drops_mm) {
                for (double const back : k_backs_mm) {
                    for (double const tilt : k_tilts_deg) {
                        grid.push_back({.drop_mm = drop,
                                        .back_mm = back,
                                        .tilt_deg = tilt,
                                        .lateral_mm = lateral,
                                        .follow = follow});
                    }
                }
            }
        }
    }
    return grid;
}

WeaponBoxPose carryBox(suit::SuitType suit, weapon::WeaponType w, Category carrier,
                       CarryCandidate const& candidate, double pitch_deg) {
    WeaponBoxPose const rest = restCarry(suit, w, levelHeldBox(suit, w, carrier), candidate);
    SkeletonPose const rest_torso = armLayoutTorso(suit, 0.0);
    SkeletonPose const torso = armLayoutTorso(suit, pitch_deg);
    return posedCarry(suit, w, rest, chestOf(rest_torso), chestOf(torso), candidate.follow,
                      pitch_deg);
}

double CarryGaps::minHardMm() const {
    return std::min({body.gap_mm, orb.gap_mm, robot_gun.gap_mm, robot_arm.gap_mm, hang.gap_mm,
                     stow.gap_mm, reach.gap_mm});
}

bool CarryGaps::passes() const { return minHardMm() >= 0.0; }

CarryGaps carryGaps(suit::SuitType suit, Category carrier, CarryCandidate const& candidate,
                    std::span<I32 const> pitches, bool full) {
    CarryGaps gaps;
    gaps.visible = true;
    for (weapon::WeaponType const w : carrierGuns(carrier)) {
        WeaponBoxPose const rest = restCarry(suit, w, levelHeldBox(suit, w, carrier), candidate);
        GunGaps const g = gunGaps(suit, w, carrier, rest, candidate.follow, pitches, full);
        keepWorst(gaps.body, g.body);
        keepWorst(gaps.orb, g.orb);
        keepWorst(gaps.robot_gun, g.robot_gun);
        keepWorst(gaps.robot_arm, g.robot_arm);
        keepWorst(gaps.hang, g.hang);
        keepWorst(gaps.stow, g.stow);
        keepWorst(gaps.reach, g.reach);
        gaps.visible = gaps.visible && g.visible;
        gaps.screen_share = std::max(gaps.screen_share, g.share);
        ++gaps.guns;
        gaps.failing_guns += minHard(g) < 0.0 ? 1 : 0;
        gaps.unseen_guns += g.visible ? 0 : 1;
    }
    return gaps;
}

namespace {

/// \brief The stage-1 candidates the shared ranking keeps for stage 2.
constexpr std::size_t k_stage2_shared = 10;

/// \brief The shared ranks the report prints.
constexpr std::size_t k_report_ranks = 5;

/// \brief The rank keys of one candidate over a set of suits.
struct RankKeys {
    int failing = 0;
    int failing_out = 0;
    int unseen = 0;
    double share = 0.0;
    double min_hard = std::numeric_limits<double>::infinity();
    double min_hard_out = std::numeric_limits<double>::infinity();
};

/// \brief The rank keys of `ranked` over `only` (every suit of its gaps when empty): the in-band
///   ones and the share from `gaps`, the out-of-band ones from `gaps_out`.
RankKeys keysOf(CarryRanked const& ranked, std::optional<suit::SuitType> only) {
    RankKeys keys;
    for (auto const& [key, gaps] : ranked.gaps) {
        if (only.has_value() && key.first != *only) continue;
        keys.failing += gaps.failing_guns;
        keys.unseen += gaps.unseen_guns;
        keys.share = std::max(keys.share, gaps.screen_share);
        keys.min_hard = std::min(keys.min_hard, gaps.minHardMm());
    }
    for (auto const& [key, gaps] : ranked.gaps_out) {
        if (only.has_value() && key.first != *only) continue;
        keys.failing_out += gaps.failing_guns;
        keys.min_hard_out = std::min(keys.min_hard_out, gaps.minHardMm());
    }
    return keys;
}

/// \brief The candidate's tie-break tuple `(follow, lateral, drop, back, tilt)`.
auto candidateKey(CarryCandidate const& c) {
    return std::tuple(c.follow, c.lateral_mm, c.drop_mm, c.back_mm, c.tilt_deg);
}

/// \brief Whether `a` ranks before `b` over `only` (every suit when empty): in-band failing
///   ascending, unseen ascending, out-of-band failing ascending, share ascending, smallest
///   in-band hard gap descending, then `candidateKey` ascending.
bool ranksBefore(CarryRanked const& a, CarryRanked const& b, std::optional<suit::SuitType> only) {
    RankKeys const ka = keysOf(a, only);
    RankKeys const kb = keysOf(b, only);
    return std::tuple(ka.failing, ka.unseen, ka.failing_out, ka.share, -ka.min_hard,
                      candidateKey(a.candidate)) < std::tuple(kb.failing, kb.unseen, kb.failing_out,
                                                              kb.share, -kb.min_hard,
                                                              candidateKey(b.candidate));
}

/// \brief Whether `a` ranks before `b` in the "clear at every pitch" ranking: unseen ascending,
///   share ascending, smallest in-band hard gap descending, then `candidateKey` ascending.
bool clearRanksBefore(CarryRanked const& a, CarryRanked const& b) {
    return std::tuple(a.unseen_pairs, a.max_share, -a.min_hard_mm, candidateKey(a.candidate)) <
           std::tuple(b.unseen_pairs, b.max_share, -b.min_hard_mm, candidateKey(b.candidate));
}

/// \brief Whether `a` ranks before `b` in the "visible" ranking: in-band failing ascending,
///   out-of-band failing ascending, share ascending, smallest in-band hard gap descending, then
///   `candidateKey` ascending.
bool visibleRanksBefore(CarryRanked const& a, CarryRanked const& b) {
    return std::tuple(a.failing_pairs, a.failing_pairs_out, a.max_share, -a.min_hard_mm,
                      candidateKey(a.candidate)) < std::tuple(b.failing_pairs, b.failing_pairs_out,
                                                              b.max_share, -b.min_hard_mm,
                                                              candidateKey(b.candidate));
}

/// \brief Whether `r` fails no hard gap in band or out of band.
bool clearAtEveryPitch(CarryRanked const& r) {
    return r.failing_pairs == 0 && r.failing_pairs_out == 0;
}

/// \brief Whether `r` is visible for every (suit, gun) pair.
bool visibleEverywhere(CarryRanked const& r) { return r.unseen_pairs == 0; }

/// \brief The best entry of `ranked` satisfying `keep` by `before`, or null when none does.
template <typename Keep, typename Before>
CarryRanked const* bestWhere(std::span<CarryRanked const> ranked, Keep keep, Before before) {
    CarryRanked const* best = nullptr;
    for (CarryRanked const& r : ranked) {
        if (keep(r) && (best == nullptr || before(r, *best))) best = &r;
    }
    return best;
}

/// \brief `pitches` split into the in-band ones (`|p| <= k_arm_fire_band_deg`) and the others,
///   each in the given order.
std::pair<std::vector<I32>, std::vector<I32>> bandsOf(std::span<I32 const> pitches) {
    std::pair<std::vector<I32>, std::vector<I32>> bands;
    for (I32 const p : pitches) {
        (std::abs(p) <= k_arm_fire_band_deg ? bands.first : bands.second).push_back(p);
    }
    return bands;
}

/// \brief The number of carriers of hand-held class `c` that `suit` has.
int carriersOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    if (c == Category::k_side_arm) return capacity.sidearm;
    if (c == Category::k_small) return capacity.small;
    return capacity.medium;
}

/// \brief `candidate` measured for every suit of `suits` and every hand carrier it has, on the
///   in-band and the out-of-band pitches of `pitches` apart, with its shared keys.
CarryRanked measured(std::span<suit::SuitType const> suits, CarryCandidate const& candidate,
                     std::span<I32 const> pitches, bool full) {
    auto const [in_band, out_band] = bandsOf(pitches);
    CarryRanked ranked{.candidate = candidate};
    for (suit::SuitType const suit : suits) {
        for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (carriersOf(suit, c) == 0) continue;
            ranked.gaps.push_back({{suit, c}, carryGaps(suit, c, candidate, in_band, full)});
            ranked.gaps_out.push_back({{suit, c}, carryGaps(suit, c, candidate, out_band, full)});
        }
    }
    RankKeys const keys = keysOf(ranked, std::nullopt);
    ranked.failing_pairs = keys.failing;
    ranked.failing_pairs_out = keys.failing_out;
    ranked.unseen_pairs = keys.unseen;
    ranked.max_share = keys.share;
    ranked.min_hard_mm = keys.min_hard;
    ranked.min_hard_mm_out = keys.min_hard_out;
    return ranked;
}

/// \brief Every candidate of `candidates` measured (`measured`) on `threads` threads, in the
///   order of `candidates`.
std::vector<CarryRanked> measuredAll(std::span<suit::SuitType const> suits,
                                     std::vector<CarryCandidate> const& candidates,
                                     std::span<I32 const> pitches, bool full, int threads) {
    std::vector<CarryRanked> results(candidates.size());
    std::atomic<std::size_t> next{0};
    auto const work = [&] {
        for (std::size_t i = next++; i < candidates.size(); i = next++) {
            results[i] = measured(suits, candidates[i], pitches, full);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& thread : pool) thread.join();
    return results;
}

/// \brief Whether `a` and `b` are the same candidate.
bool sameCandidate(CarryCandidate const& a, CarryCandidate const& b) {
    return candidateKey(a) == candidateKey(b);
}

/// \brief Seconds since `start`.
double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/// \brief The report name of the hand carrier `c`.
char const* carrierName(Category c) {
    if (c == Category::k_side_arm) return "side";
    if (c == Category::k_small) return "small";
    return "medium";
}

/// \brief The name of `w`.
std::string weaponName(weapon::WeaponType w) { return std::string(weapon::describe(w).name); }

/// \brief Writes the rank line `label` of `ranked` with the keys over `only`.
void printRankLine(std::FILE* out, std::string const& label, CarryRanked const& ranked,
                   std::optional<suit::SuitType> only) {
    RankKeys const keys = keysOf(ranked, only);
    std::fprintf(out,
                 "%s: drop %.0f back %.0f tilt %.0f lateral %.0f follow %.1f: fail %d fail_out %d "
                 "unseen %d share %.3f min %.1f min_out %.1f\n",
                 label.c_str(), ranked.candidate.drop_mm, ranked.candidate.back_mm,
                 ranked.candidate.tilt_deg, ranked.candidate.lateral_mm, ranked.candidate.follow,
                 keys.failing, keys.failing_out, keys.unseen, keys.share, keys.min_hard,
                 keys.min_hard_out);
}

/// \brief `worst` as `<mm> (<weapon> pitch <p>)`.
std::string plainWorst(CarryWorst const& worst) {
    char text[128];
    std::snprintf(text, sizeof(text), "%.1f (%s pitch %d)", worst.gap_mm,
                  weaponName(worst.weapon).c_str(), worst.pitch_deg);
    return text;
}

/// \brief `worst` as `<mm> (<weapon> vs <robot> tau <t> pitch <p>)`.
std::string robotWorst(CarryWorst const& worst) {
    char text[160];
    std::snprintf(text, sizeof(text), "%.1f (%s vs %s tau %.2f pitch %d)", worst.gap_mm,
                  weaponName(worst.weapon).c_str(), weaponName(worst.robot).c_str(), worst.tau,
                  worst.pitch_deg);
    return text;
}

/// \brief `worst` as `<mm> (<weapon> vs <stowed> pitch <p>)`.
std::string stowWorst(CarryWorst const& worst) {
    char text[160];
    std::snprintf(text, sizeof(text), "%.1f (%s vs %s pitch %d)", worst.gap_mm,
                  weaponName(worst.weapon).c_str(), weaponName(worst.robot).c_str(),
                  worst.pitch_deg);
    return text;
}

/// \brief Writes the gap line of `g` for `suit` and `carrier` with the band prefix `band`.
void printBandLine(std::FILE* out, char const* band, suit::SuitType suit, Category carrier,
                   CarryGaps const& g) {
    std::fprintf(out,
                 "  %s %s %s worst body %s orb %s gun %s arm %s hang %s stow %s reach %s share "
                 "%.3f visible %s\n",
                 band, std::string(suit::name(suit)).c_str(), carrierName(carrier),
                 plainWorst(g.body).c_str(), plainWorst(g.orb).c_str(),
                 robotWorst(g.robot_gun).c_str(), robotWorst(g.robot_arm).c_str(),
                 robotWorst(g.hang).c_str(), stowWorst(g.stow).c_str(), plainWorst(g.reach).c_str(),
                 g.screen_share, g.visible ? "yes" : "no");
}

/// \brief Writes two lines per (suit, hand carrier) of `ranked` over `only` (every suit when
///   empty): prefixed `in` with the in-band gaps, then `out` with the out-of-band ones.
void printGapLines(std::FILE* out, CarryRanked const& ranked, std::optional<suit::SuitType> only) {
    for (std::size_t i = 0; i < ranked.gaps.size(); ++i) {
        auto const& [key, in_band] = ranked.gaps[i];
        if (only.has_value() && key.first != *only) continue;
        printBandLine(out, "in", key.first, key.second, in_band);
        printBandLine(out, "out", key.first, key.second, ranked.gaps_out[i].second);
    }
}

/// \brief Writes the candidate block `label` of `ranked` (its rank line and gap lines over
///   `only`), or `<label>: none` when `ranked` is null.
void printBlock(std::FILE* out, std::string const& label, CarryRanked const* ranked,
                std::optional<suit::SuitType> only) {
    if (ranked == nullptr) {
        std::fprintf(out, "%s: none\n", label.c_str());
        return;
    }
    printRankLine(out, label, *ranked, only);
    printGapLines(out, *ranked, only);
}

/// \brief Writes the identity line: the default candidate (the held pose) measured on full
///   samples at pitch 0 for every hand carrier of each suit of `suits`; a suit reads `visible
///   yes` when every carrier is visible, with the largest share.
void printIdentityLine(std::FILE* out, std::span<suit::SuitType const> suits) {
    constexpr std::array<I32, 1> k_level{0};
    std::fprintf(out, "identity:");
    char const* separator = " ";
    for (suit::SuitType const suit : suits) {
        bool visible = true;
        double share = 0.0;
        for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (carriersOf(suit, c) == 0) continue;
            CarryGaps const g = carryGaps(suit, c, CarryCandidate{}, k_level, true);
            visible = visible && g.visible;
            share = std::max(share, g.screen_share);
        }
        std::fprintf(out, "%s%s visible %s share %.3f", separator,
                     std::string(suit::name(suit)).c_str(), visible ? "yes" : "no", share);
        separator = "; ";
    }
    std::fprintf(out, "\n");
}

}  // namespace

std::vector<CarryRanked> carryProbe(std::span<suit::SuitType const> suits, int threads,
                                    CarryStageTimes* times) {
    auto const start1 = std::chrono::steady_clock::now();
    std::vector<CarryRanked> stage1 =
        measuredAll(suits, carryGrid(), k_arm_ready_pitches, false, threads);
    std::ranges::sort(stage1, [](CarryRanked const& a, CarryRanked const& b) {
        return ranksBefore(a, b, std::nullopt);
    });
    std::vector<CarryCandidate> picks;
    for (std::size_t i = 0; i < std::min(k_stage2_shared, stage1.size()); ++i) {
        picks.push_back(stage1[i].candidate);
    }
    for (suit::SuitType const suit : suits) {
        auto const best = std::ranges::min_element(
            stage1,
            [suit](CarryRanked const& a, CarryRanked const& b) { return ranksBefore(a, b, suit); });
        bool const present = std::ranges::any_of(
            picks, [&](CarryCandidate const& c) { return sameCandidate(c, best->candidate); });
        if (!present) picks.push_back(best->candidate);
    }
    std::span<CarryRanked const> const all = stage1;
    for (CarryRanked const* best : {bestWhere(all, clearAtEveryPitch, clearRanksBefore),
                                    bestWhere(all, visibleEverywhere, visibleRanksBefore)}) {
        if (best == nullptr) continue;
        bool const present = std::ranges::any_of(
            picks, [&](CarryCandidate const& c) { return sameCandidate(c, best->candidate); });
        if (!present) picks.push_back(best->candidate);
    }
    double const stage1_s = secondsSince(start1);
    auto const start2 = std::chrono::steady_clock::now();
    std::vector<CarryRanked> stage2 =
        measuredAll(suits, picks, k_arm_layout_pitches, true, threads);
    std::ranges::sort(stage2, [](CarryRanked const& a, CarryRanked const& b) {
        return ranksBefore(a, b, std::nullopt);
    });
    if (times != nullptr) *times = CarryStageTimes{stage1_s, secondsSince(start2)};
    return stage2;
}

void printCarryReport(std::FILE* out, std::span<suit::SuitType const> suits,
                      std::span<CarryRanked const> ranked, double stage1_s, double stage2_s) {
    std::fprintf(out, "carry probe: suits");
    for (suit::SuitType const suit : suits) {
        std::fprintf(out, " %s", std::string(suit::name(suit)).c_str());
    }
    std::fprintf(out, "; stage 1 %zu candidates (%.1f s); stage 2 %zu candidates (%.1f s)\n",
                 carryGrid().size(), stage1_s, ranked.size(), stage2_s);
    printIdentityLine(out, suits);
    for (std::size_t i = 0; i < std::min(k_report_ranks, ranked.size()); ++i) {
        printBlock(out, "shared rank " + std::to_string(i + 1), &ranked[i], std::nullopt);
    }
    printBlock(out, "best clear at every pitch",
               bestWhere(ranked, clearAtEveryPitch, clearRanksBefore), std::nullopt);
    printBlock(out, "best visible", bestWhere(ranked, visibleEverywhere, visibleRanksBefore),
               std::nullopt);
    for (suit::SuitType const suit : suits) {
        if (ranked.empty()) break;
        auto const best = std::ranges::min_element(
            ranked,
            [suit](CarryRanked const& a, CarryRanked const& b) { return ranksBefore(a, b, suit); });
        printBlock(out, "best " + std::string(suit::name(suit)), &*best, suit);
    }
}

}  // namespace unbound::tools
