#include "src/unbound/animation/carrier_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <numbers>
#include <optional>
#include <span>
#include <thread>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;
using P = Vec3<double>;

/// \brief Samples per link, ends included.
constexpr int k_link_samples = 41;

/// \brief Grid points per axis of a gun part's `k_key_gun_body` samples.
constexpr int k_gun_grid = 9;

/// \brief The extra distance (mm) a bounding cull keeps, so a rounding difference never culls a
///   sample the exact test would count.
constexpr double k_cull_slack_mm = 1.0;

/// \brief The tolerance (mm) of the holding hand's reach (as held_arm_model's).
constexpr double k_reach_tolerance_mm = 1e-6;

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `|v|`.
double lengthOf(P const& v) { return std::sqrt(dot(v, v)); }

/// \brief The distance (mm) from `p` to the segment `a`-`b`.
double segmentDistanceMm(P const& p, P const& a, P const& b) {
    P const ab = b - a;
    double const length_sq = dot(ab, ab);
    double const t = length_sq > 0.0 ? std::clamp(dot(p - a, ab) / length_sq, 0.0, 1.0) : 0.0;
    return lengthOf(p - (a + ab * t));
}

/// \brief A bounding sphere, mm.
struct Bound {
    P center;
    double radius;
};

/// \brief Whether the spheres `a` and `b` lie farther apart than `margin` plus the slack.
bool apart(Bound const& a, Bound const& b, double margin) {
    return lengthOf(a.center - b.center) > a.radius + b.radius + margin + k_cull_slack_mm;
}

/// \brief An oriented box in untyped mm (a cylinder or frustum part as the box of its larger
///   radial extent).
struct Box {
    P center;
    P right;
    P up;
    P forward;
    P half;
    Bound bound;
};

/// \brief `pose` as a `Box`.
Box boxOf(WeaponBoxPose const& pose, bool round) {
    P half = mmOf(pose.half_extents);
    if (round) {
        double const radial = std::max(half.x, half.y);
        half.x = radial;
        half.y = radial;
    }
    P const center = mmOf(pose.center);
    return Box{.center = center,
               .right = pose.right,
               .up = pose.up,
               .forward = pose.forward,
               .half = half,
               .bound = {center, lengthOf(half)}};
}

/// \brief The signed distance (mm, negative inside) of `p` to `box`.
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

/// \brief The boxes of the parts of `parts`.
std::vector<Box> boxesOf(WeaponPartPoses const& parts) {
    std::vector<Box> boxes;
    for (std::size_t i = 0; i < parts.count; ++i) {
        boxes.push_back(boxOf(parts.parts[i].pose, parts.parts[i].shape != WeaponPartShape::k_box));
    }
    return boxes;
}

/// \brief The bounding sphere of the posed body part `part`.
Bound boundOf(BodyPartPose const& part) {
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return {mmOf(part.a), part.radius.numerical_value_in(mm)};
        case BodyPartShape::k_capsule: {
            P const a = mmOf(part.a);
            P const b = mmOf(part.b);
            double const reach = std::max(part.radius.numerical_value_in(mm),
                                          part.end_radius.numerical_value_in(mm));
            return {(a + b) * 0.5, (lengthOf(b - a) * 0.5) + reach};
        }
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            P h = mmOf(part.box.half_extents);
            h.x = std::max(h.x, part.taper_bottom_half_right.numerical_value_in(mm));
            h.z = std::max(h.z, part.taper_bottom_half_forward.numerical_value_in(mm));
            return {mmOf(part.box.center), lengthOf(h)};
        }
    }
    return {mmOf(part.a), 0.0};
}

/// \brief Whether `kind` is a human arm part.
bool isHumanArmKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief The pair's carrier class.
Category carrierOf(CarrierPairId pair) {
    return pair == CarrierPairId::k_small ? Category::k_small : Category::k_medium;
}

/// \brief The pair's link section.
LinkSection linkOf(CarrierPairId pair) {
    return pair == CarrierPairId::k_small ? k_small_pair_link : k_medium_pair_link;
}

/// \brief The other pair.
CarrierPairId otherOf(CarrierPairId pair) {
    return pair == CarrierPairId::k_small ? CarrierPairId::k_medium : CarrierPairId::k_small;
}

/// \brief `pair`'s layout in `layout`.
CarrierPairLayout const& pairLayoutOf(CarrierLayout const& layout, CarrierPairId pair) {
    return pair == CarrierPairId::k_small ? layout.small : layout.medium;
}

/// \brief Whether `suit` has `pair`.
bool hasPair(suit::SuitType suit, CarrierPairId pair) {
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    return (pair == CarrierPairId::k_small ? capacity.small : capacity.medium) > 0;
}

/// \brief One stow obstacle posed: its carrier and its solids.
struct Stow {
    Category carrier;
    std::vector<Box> solids;
};

/// \brief One robot obstacle posed: a segment (`a`-`b`) or a gun part (`box`).
struct Robot {
    bool segment;
    P a;
    P b;
    Box box;
    Bound bound;
};

/// \brief The core human-arm parts of a pose, with their bounds.
struct HumanParts {
    BodyPartPoses core;
    std::vector<std::size_t> arm_parts;
    std::vector<Bound> bounds;
};

/// \brief One human-arm obstacle variant: the core arm parts and the boxes of the gun the hands
///   hold and of the melee weapon at rest.
struct HumanScene {
    HumanParts parts;
    std::vector<Box> guns;
    Category carrier = Category::k_none;
};

/// \brief Everything the predicates read at one torso pitch.
struct PitchScene {
    I32 pitch_deg;
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    SkeletonPose torso;
    BodyPartPoses drawn;
    std::vector<Bound> drawn_bounds;
    std::size_t backpack;
    std::vector<Bound> orbs;
    std::vector<Stow> stows;
    std::vector<Robot> robots;
    std::vector<HumanScene> holds;
};

/// \brief Fills `scene.holds` (`carrierPairFamilyViolations`' rest and folded human variants).
void addHolds(PitchScene& scene);

/// \brief The chest of `torso`.
BoneFrame const& chestOf(SkeletonPose const& torso) {
    return torso.bones[toUnderlying(Bone::k_chest)];
}

/// \brief The rigid map from the rest chest `rest` onto the posed chest `posed`, on points.
P chestPoint(BoneFrame const& rest, BoneFrame const& posed, Vec3<Length> const& x) {
    P const d = mmOf(x - rest.origin);
    return mmOf(posed.origin) +
           boneDirection(posed, P{dot(d, rest.right), dot(d, rest.forward), dot(d, rest.up)});
}

/// \brief The rigid map from the rest chest `rest` onto the posed chest `posed`, on directions.
P chestDirection(BoneFrame const& rest, BoneFrame const& posed, P const& d) {
    return boneDirection(posed, P{dot(d, rest.right), dot(d, rest.forward), dot(d, rest.up)});
}

/// \brief `box` carried from the rest chest `rest` onto the posed chest `posed`.
WeaponBoxPose carriedBox(BoneFrame const& rest, BoneFrame const& posed, WeaponBoxPose const& box) {
    P const c = chestPoint(rest, posed, box.center);
    return WeaponBoxPose{Vec3<Length>{c.x * mm, c.y * mm, c.z * mm},
                         chestDirection(rest, posed, box.forward),
                         chestDirection(rest, posed, box.right),
                         chestDirection(rest, posed, box.up), box.half_extents};
}

/// \brief The model state at `pitch_deg` of torso pitch.
PitchScene buildScene(suit::SuitType suit, I32 pitch_deg) {
    PitchScene scene;
    scene.pitch_deg = pitch_deg;
    scene.state = armLayoutState(suit, 0.0);
    scene.aim = armLayoutAim(suit, 0.0);
    scene.motion =
        BodyMotion{.torso_pitch = static_cast<double>(pitch_deg) * std::numbers::pi / 180.0};
    scene.torso = torsoSkeletonPose(scene.state, scene.aim.frame, scene.motion);
    BoneFrame const rest = chestOf(torsoSkeletonPose(scene.state, scene.aim.frame, {}));
    BoneFrame const& chest = chestOf(scene.torso);
    scene.drawn = bodyPartPosesOn(scene.state, scene.torso, BodyLayer::k_drawn);
    for (std::size_t i = 0; i < scene.drawn.count; ++i) {
        scene.drawn_bounds.push_back(boundOf(scene.drawn.parts[i]));
        if (scene.drawn.parts[i].kind == BodyPartKind::k_backpack) scene.backpack = i;
    }
    for (ThrusterGeometry const& orb : suitThrusters(suit)) {
        scene.orbs.push_back({mmOf(restPointOn(suit, scene.torso, thrusterBone(orb), orb.center)),
                              static_cast<double>(orb.radius.numerical_value_in(mm))});
    }
    for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
        Stow posed{.carrier = stow.carrier, .solids = {}};
        for (std::size_t i = 0; i < stow.solid_count; ++i) {
            posed.solids.push_back(boxOf(carriedBox(rest, chest, stow.solids[i]), false));
        }
        scene.stows.push_back(posed);
    }
    for (CarrierRobotObstacle const& obstacle : carrierRobotObstacles(suit)) {
        Robot robot{};
        robot.segment = obstacle.segment;
        if (obstacle.segment) {
            robot.a = chestPoint(rest, chest, obstacle.a);
            robot.b = chestPoint(rest, chest, obstacle.b);
            robot.bound = {
                (robot.a + robot.b) * 0.5,
                (lengthOf(robot.b - robot.a) * 0.5) +
                    static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm))};
        } else {
            robot.box = boxOf(carriedBox(rest, chest, obstacle.part), false);
            robot.bound = robot.box.bound;
        }
        scene.robots.push_back(robot);
    }
    return scene;
}

/// \brief The scenes of `suit` at `k_carrier_torso_pitches`, built once per suit (thread-safe).
std::array<PitchScene, 3> const& scenesOf(suit::SuitType suit) {
    static std::array<std::once_flag, 3> once;
    static std::array<std::array<PitchScene, 3>, 3> scenes;
    std::size_t const s = toUnderlying(suit);
    std::call_once(once[s], [suit, s] {
        for (std::size_t i = 0; i < k_carrier_torso_pitches.size(); ++i) {
            scenes[s][i] = buildScene(suit, k_carrier_torso_pitches[i]);
            addHolds(scenes[s][i]);
        }
    });
    return scenes[s];
}

/// \brief The gun box of `w` on `pair`'s carrier at `key` in `scene` for the hand-over anchor of
///   `key_layout`.
WeaponBoxPose gunBoxAt(PitchScene const& scene, CarrierPairId pair, weapon::WeaponType w,
                       SwingKey key, HandoverKey key_layout) {
    BodyProportions const& p = suitGeometry(scene.state.spawn.suit_type).body_proportions;
    return detail::swingKeyframeAt(scene.state, scene.torso, w, carrierOf(pair), key,
                                   derivedHandover(p, key_layout));
}

/// \brief The two members of `pair` of `layout` in `scene` (`carrierLayoutPose`).
std::array<CarrierArmPose, 2> posePair(CarrierLayout const& layout, PitchScene const& scene,
                                       CarrierPairId pair, weapon::WeaponType w, SwingKey key,
                                       bool holding) {
    suit::SuitType const suit = scene.state.spawn.suit_type;
    CarrierPairLayout const& pair_layout = pairLayoutOf(layout, pair);
    CarrierArmGeometry const geometry =
        derivedCarrierPair(suitGeometry(suit).body_proportions, 1, pair_layout, linkOf(pair));
    BoneFrame const& chest = chestOf(scene.torso);
    bool const fold_up = carrierPairFoldsUp(suit, pair_layout.root_up);
    std::optional<WeaponBoxPose> box;
    if (key != SwingKey::k_stow || holding) box = gunBoxAt(scene, pair, w, key, layout.key);
    double const front_side = pair == CarrierPairId::k_medium ? 1.0 : -1.0;
    std::array<CarrierArmPose, 2> members{};
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        double const sign = side == BodySide::k_right ? 1.0 : -1.0;
        bool const holds = key == SwingKey::k_stow        ? holding
                           : key == SwingKey::k_hand_over ? side == BodySide::k_right
                                                          : side == BodySide::k_left;
        std::optional<Vec3<Length>> target;
        if (holds && box.has_value()) {
            double const end = sign == front_side ? 1.0 : -1.0;
            target = box->center + box->forward * (box->half_extents.z * end);
        }
        FrameOffsetMm const root =
            side == BodySide::k_right ? geometry.root : mirroredAcrossRight(geometry.root);
        std::uint8_t const standoff =
            key == SwingKey::k_stow ? geometry.rest_standoff : geometry.key_standoff;
        members[side == BodySide::k_right ? 1 : 0] = carrierPairMemberPose(
            chest, carrierOf(pair), side, restPointOn(suit, scene.torso, Bone::k_chest, root),
            geometry, fold_up, target, standoff, false);
    }
    return members;
}

/// \brief One member's link samples and bounds, mm.
struct MemberSamples {
    std::vector<std::array<P, k_link_samples>> links;
    std::vector<std::pair<P, P>> axes;
    std::vector<Bound> bounds;
    double radius;
    double thickness;
    P root;
    P effector;
};

/// \brief The samples of `member`.
MemberSamples samplesOf(CarrierArmPose const& member) {
    MemberSamples s;
    s.radius = member.segment_radius.numerical_value_in(mm);
    s.thickness = member.link_thickness.numerical_value_in(mm);
    s.root = mmOf(member.joint[0]);
    s.effector = mmOf(member.joint[member.segment_count]);
    for (std::size_t k = 0; k < member.segment_count; ++k) {
        P const a = mmOf(member.joint[k]);
        P const b = mmOf(member.link_end[k]);
        std::array<P, k_link_samples> link{};
        for (int i = 0; i < k_link_samples; ++i) {
            link[i] = a + (b - a) * (static_cast<double>(i) / (k_link_samples - 1));
        }
        s.links.push_back(link);
        s.axes.emplace_back(a, b);
        s.bounds.push_back({(a + b) * 0.5, lengthOf(b - a) * 0.5});
    }
    return s;
}

/// \brief Whether a sample of `member` passing `keep` lies within the distance `distance(p) <
///   margin` of an obstacle bounded by `bound` (culled by bounds first).
template <typename Distance, typename Keep>
bool memberNear(MemberSamples const& member, Bound const& bound, double margin,
                Distance const& distance, Keep const& keep) {
    for (std::size_t k = 0; k < member.links.size(); ++k) {
        if (apart(member.bounds[k], bound, margin)) continue;
        for (P const& p : member.links[k]) {
            if (keep(p) && distance(p) < margin) return true;
        }
    }
    return false;
}

/// \brief The human arms of a state: both ready, or the holding arm at a key on its grip.
struct HumanArms {
    HumanArmPoses arms;
    std::optional<BodySide> holding;
};

/// \brief The ready arms of `scene`.
HumanArms readyArms(PitchScene const& scene) {
    return HumanArms{.arms = {.left = detail::readyArmPose(scene.torso, BodySide::k_left),
                              .right = detail::readyArmPose(scene.torso, BodySide::k_right)},
                     .holding = std::nullopt};
}

/// \brief The arms of `scene` with the arm on `side` holding `w` posed as `box` on its grip (the
///   `keyViolations` hold).
HumanArms holdingArms(PitchScene const& scene, WeaponBoxPose const& box, weapon::WeaponType w,
                      BodySide side) {
    HumanArms arms = readyArms(scene);
    BoneFrame const& chest = chestOf(scene.torso);
    suit::SuitType const suit = scene.state.spawn.suit_type;
    detail::HandTarget const target = detail::gripTarget(box, w, suit, side);
    HumanArmPose& arm = side == BodySide::k_right ? arms.arms.right : arms.arms.left;
    arm = detail::solvedArmPose(scene.state, arm, target, detail::keyElbowHint(chest),
                                HandHold::k_grip, chest.right);
    arms.holding = side;
    return arms;
}

/// \brief The posed core arm parts of `arms` in `scene`.
HumanParts humanPartsOf(PitchScene const& scene, HumanArms const& arms) {
    HumanParts parts;
    SkeletonPose const pose =
        detail::skeletonWithArms(scene.state, scene.aim, arms.arms, scene.motion);
    parts.core = bodyPartPosesOn(scene.state, pose, BodyLayer::k_core);
    for (std::size_t i = 0; i < parts.core.count; ++i) {
        if (!isHumanArmKind(parts.core.parts[i].kind)) continue;
        parts.arm_parts.push_back(i);
        parts.bounds.push_back(boundOf(parts.core.parts[i]));
    }
    return parts;
}

/// \brief The human-arm variant of `arms` in `scene` with the forearm rests (`idleWeaponPose`):
///   the melee weapon on the left forearm and, unless `side_arm_drawn` or the suit has no side-arm
///   carrier, the largest side arm on the right forearm; plus `guns`.
HumanScene humanVariant(PitchScene const& scene, HumanArms const& arms, std::vector<Box> guns,
                        bool side_arm_drawn) {
    suit::SuitType const suit = scene.state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    detail::HeadingBasis const heading = detail::headingBasis(scene.aim.frame);
    auto const rest = [&](weapon::WeaponType w, bool right_arm, Category carrier) {
        WeaponBoxPose const box =
            detail::forearmRestPose(right_arm ? arms.arms.right : arms.arms.left, heading,
                                    weaponFrameVec(weaponFoldedHalfExtents(w)), right_arm, p);
        std::vector<Box> const boxes = boxesOf(weaponPartPoses(box, w, 0.0, 0.0, 0.0, carrier));
        guns.insert(guns.end(), boxes.begin(), boxes.end());
    };
    rest(weapon::WeaponType::k_melee, false, Category::k_melee);
    if (!side_arm_drawn && suit::describe(suit).capacity.sidearm > 0) {
        rest(largestWeaponOf(Category::k_side_arm), true, Category::k_side_arm);
    }
    return HumanScene{.parts = humanPartsOf(scene, arms), .guns = std::move(guns)};
}

void addHolds(PitchScene& scene) {
    suit::SuitType const suit = scene.state.spawn.suit_type;
    scene.holds.push_back(humanVariant(scene, readyArms(scene), {}, false));
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
        int const count = c == Category::k_side_arm ? capacity.sidearm
                          : c == Category::k_small  ? capacity.small
                                                    : capacity.medium;
        if (count == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (w == weapon::WeaponType::k_ball_launcher || weapon::category(w) != c) continue;
            auto const [weapons, slot] = placedOn(suit, w, c);
            PlayerState state = scene.state;
            state.spawn.loadout.weapons = weapons;
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            state.live.slots.previous = state.live.slots.current;
            WeaponBoxPose const held = firingWeaponPose(state, scene.aim, slot);
            HumanArms const arms{.arms = settledHoldArms(state, scene.aim, held, scene.motion),
                                 .holding = std::nullopt};
            HumanScene variant =
                humanVariant(scene, arms, boxesOf(weaponPartPoses(held, w, 0.0, 0.0, 0.0, c)),
                             c == Category::k_side_arm);
            variant.carrier = c;
            scene.holds.push_back(std::move(variant));
        }
    }
}

/// \brief Every member pose of the other pair a state of `family` meets in `scene`: folded, and
///   (unless `family` is folded) at rest on each gun of its reach set.
std::vector<MemberSamples> otherPairSamples(CarrierLayout const& layout, PitchScene const& scene,
                                            CarrierPairId other, CarrierStateFamily family) {
    std::vector<MemberSamples> samples;
    auto const add = [&](std::array<CarrierArmPose, 2> const& members) {
        for (CarrierArmPose const& m : members) samples.push_back(samplesOf(m));
    };
    add(posePair(layout, scene, other, weapon::WeaponType::k_none, SwingKey::k_stow, false));
    if (family == CarrierStateFamily::k_folded) return samples;
    for (weapon::WeaponType const w : carrierReachSet(scene.state.spawn.suit_type, other)) {
        add(posePair(layout, scene, other, w, SwingKey::k_stow, true));
    }
    return samples;
}

/// \brief Whether a sample of `a` lies within `a.radius + b.radius` of a link axis of `b`.
bool membersClash(MemberSamples const& a, MemberSamples const& b) {
    double const margin = a.radius + b.radius;
    for (std::size_t j = 0; j < b.axes.size(); ++j) {
        P const& p0 = b.axes[j].first;
        P const& p1 = b.axes[j].second;
        if (memberNear(
                a, b.bounds[j], margin, [&](P const& p) { return segmentDistanceMm(p, p0, p1); },
                [](P const&) { return true; })) {
            return true;
        }
    }
    return false;
}

/// \brief Whether a sample of a link of `m` lies within `m.thickness` of the axis of a link of `m`
///   at least two links away (the member crossing itself; the flat bars of a folded stack lie
///   `2 m.thickness` apart and pass).
bool selfClash(MemberSamples const& m) {
    for (std::size_t i = 0; i < m.links.size(); ++i) {
        for (std::size_t j = i + 2; j < m.links.size(); ++j) {
            if (apart(m.bounds[i], m.bounds[j], m.thickness)) continue;
            P const& a = m.axes[j].first;
            P const& b = m.axes[j].second;
            for (P const& p : m.links[i]) {
                if (segmentDistanceMm(p, a, b) < m.thickness) return true;
            }
        }
    }
    return false;
}

/// \brief The context of one member check.
struct MemberCase {
    PitchScene const* scene;
    CarrierPairId pair;
    weapon::WeaponType weapon;
    SwingKey key;
    CarrierArmPose const* member;
    MemberSamples const* samples;
    MemberSamples const* partner;
    std::vector<MemberSamples> const* others;
    std::vector<HumanScene> const* humans;
    std::optional<BodySide> holding_hand;
    std::optional<std::vector<Box>> own_gun;
    std::optional<Vec3<Length>> target;
};

/// \brief Appends the link violations of one member case to `out`.
void memberViolations(MemberCase const& c, std::vector<CarrierViolation>& out) {
    PitchScene const& scene = *c.scene;
    MemberSamples const& m = *c.samples;
    CarrierArmPose const& member = *c.member;
    double const r = m.radius;
    auto const add = [&](CarrierViolationKind kind, std::size_t obstacle) {
        out.push_back(CarrierViolation{.pair = c.pair,
                                       .weapon = c.weapon,
                                       .key = c.key,
                                       .torso_pitch_deg = scene.pitch_deg,
                                       .member = member.side,
                                       .kind = kind,
                                       .obstacle = obstacle});
    };
    auto const all = [](P const&) { return true; };

    if (c.target.has_value()) {
        std::size_t const free = member.segment_count - 1U;
        double const reach = 0.9 * static_cast<double>(free) *
                             magnitude(member.link_end[0] - member.joint[0]).numerical_value_in(mm);
        P const shifted = mmOf(*c.target) -
                          P{member.link_normal[1]} * (static_cast<double>(free) *
                                                      member.link_thickness.numerical_value_in(mm));
        if (!member.holding || lengthOf(shifted - mmOf(member.link_end[0])) > reach) {
            add(CarrierViolationKind::k_unreached, 0);
        }
    }

    for (std::size_t i = 0; i < scene.drawn.count; ++i) {
        BodyPartKind const kind = scene.drawn.parts[i].kind;
        if (kind == BodyPartKind::k_backpack || isHumanArmKind(kind)) continue;
        BodyPartPose const& part = scene.drawn.parts[i];
        if (memberNear(
                m, scene.drawn_bounds[i], r,
                [&](P const& p) {
                    return posedBodyPartOutsideMm(scene.state, BodyLayer::k_drawn, part,
                                                  Vec3<Length>{p.x * mm, p.y * mm, p.z * mm});
                },
                all)) {
            add(CarrierViolationKind::k_link_body, i);
            break;
        }
    }

    {
        BodyPartPose const& pack = scene.drawn.parts[scene.backpack];
        if (memberNear(
                m, scene.drawn_bounds[scene.backpack], r,
                [&](P const& p) {
                    return posedBodyPartOutsideMm(scene.state, BodyLayer::k_drawn, pack,
                                                  Vec3<Length>{p.x * mm, p.y * mm, p.z * mm});
                },
                [&](P const& p) { return lengthOf(p - m.root) >= 2.0 * r; })) {
            add(CarrierViolationKind::k_link_pack, scene.backpack);
        }
    }

    for (std::size_t i = 0; i < scene.orbs.size(); ++i) {
        Bound const& orb = scene.orbs[i];
        if (memberNear(
                m, {orb.center, 0.0}, r + orb.radius,
                [&](P const& p) { return lengthOf(p - orb.center); }, all)) {
            add(CarrierViolationKind::k_link_orb, i);
            break;
        }
    }

    {
        Category const own = carrierOf(c.pair);
        std::optional<std::size_t> hit;
        for (std::size_t i = 0; i < scene.stows.size() && !hit; ++i) {
            if (scene.stows[i].carrier == own) continue;
            for (Box const& box : scene.stows[i].solids) {
                if (memberNear(
                        m, box.bound, r, [&](P const& p) { return boxDistanceMm(box, p); }, all)) {
                    hit = i;
                    break;
                }
            }
        }
        if (!hit && c.own_gun.has_value()) {
            for (Box const& box : *c.own_gun) {
                if (memberNear(
                        m, box.bound, r, [&](P const& p) { return boxDistanceMm(box, p); },
                        [&](P const& p) { return lengthOf(p - m.effector) >= 2.0 * r; })) {
                    hit = scene.stows.size();
                    break;
                }
            }
        }
        if (hit) add(CarrierViolationKind::k_link_stow, *hit);
    }

    {
        double const arm_r =
            static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
        for (std::size_t i = 0; i < scene.robots.size(); ++i) {
            Robot const& robot = scene.robots[i];
            bool const near =
                robot.segment
                    ? memberNear(
                          m, robot.bound, r + arm_r,
                          [&](P const& p) { return segmentDistanceMm(p, robot.a, robot.b); }, all)
                    : memberNear(
                          m, robot.bound, r,
                          [&](P const& p) { return boxDistanceMm(robot.box, p); }, all);
            if (near) {
                add(CarrierViolationKind::k_link_arm, i);
                break;
            }
        }
    }

    bool const other_pair_clash =
        c.others != nullptr &&
        std::any_of(c.others->begin(), c.others->end(),
                    [&](MemberSamples const& other) { return membersClash(m, other); });
    if (membersClash(m, *c.partner)) {
        add(CarrierViolationKind::k_link_pair, 0);
    } else if (other_pair_clash) {
        add(CarrierViolationKind::k_link_pair, 1);
    } else if (selfClash(m)) {
        add(CarrierViolationKind::k_link_pair, 2);
    }

    std::optional<std::size_t> human_hit;
    for (HumanScene const& variant : *c.humans) {
        HumanParts const& human = variant.parts;
        for (std::size_t j = 0; j < human.arm_parts.size(); ++j) {
            BodyPartPose const& part = human.core.parts[human.arm_parts[j]];
            bool const held_hand = c.holding_hand.has_value() &&
                                   part.kind == BodyPartKind::k_hand &&
                                   part.side == *c.holding_hand;
            if (memberNear(
                    m, human.bounds[j], r,
                    [&](P const& p) {
                        return posedBodyPartOutsideMm(scene.state, BodyLayer::k_core, part,
                                                      Vec3<Length>{p.x * mm, p.y * mm, p.z * mm});
                    },
                    [&](P const& p) {
                        return !held_hand || lengthOf(p - m.effector) >= 2.0 * r;
                    })) {
                human_hit = std::min(human_hit.value_or(human.arm_parts[j]), human.arm_parts[j]);
                break;
            }
        }
        for (std::size_t k = 0; k < variant.guns.size(); ++k) {
            Box const& box = variant.guns[k];
            if (memberNear(
                    m, box.bound, r, [&](P const& p) { return boxDistanceMm(box, p); },
                    [](P const&) { return true; })) {
                std::size_t const index = k_body_part_max + k;
                human_hit = std::min(human_hit.value_or(index), index);
                break;
            }
        }
    }
    if (human_hit) add(CarrierViolationKind::k_link_human, *human_hit);
}

/// \brief The link violations of `pair` in one state of `scene`: `members` posed with `w` at `key`
///   (`target` per member), the other pair's member poses `others`, the human arms `arms`.
void stateViolations(PitchScene const& scene, CarrierPairId pair, weapon::WeaponType w,
                     SwingKey key, std::array<CarrierArmPose, 2> const& members,
                     std::array<std::optional<Vec3<Length>>, 2> const& targets,
                     std::optional<std::vector<Box>> const& own_gun,
                     std::vector<MemberSamples> const* others,
                     std::vector<HumanScene> const& humans, std::optional<BodySide> holding_hand,
                     std::vector<CarrierViolation>& out) {
    std::array<MemberSamples, 2> const samples{samplesOf(members[0]), samplesOf(members[1])};
    for (std::size_t i = 0; i < 2; ++i) {
        MemberCase const c{.scene = &scene,
                           .pair = pair,
                           .weapon = w,
                           .key = key,
                           .member = &members[i],
                           .samples = &samples[i],
                           .partner = &samples[1 - i],
                           .others = others,
                           .humans = &humans,
                           .holding_hand = holding_hand,
                           .own_gun = own_gun,
                           .target = targets[i]};
        memberViolations(c, out);
    }
}

/// \brief The end target of each member of `pair` posed in `members` on `box` when it holds.
std::array<std::optional<Vec3<Length>>, 2> targetsOf(CarrierPairId pair, WeaponBoxPose const& box,
                                                     std::array<bool, 2> holds) {
    double const front_side = pair == CarrierPairId::k_medium ? 1.0 : -1.0;
    std::array<std::optional<Vec3<Length>>, 2> targets{};
    for (std::size_t i = 0; i < 2; ++i) {
        if (!holds[i]) continue;
        double const sign = i == 1 ? 1.0 : -1.0;
        double const end = sign == front_side ? 1.0 : -1.0;
        targets[i] = box.center + box.forward * (box.half_extents.z * end);
    }
    return targets;
}

/// \brief The folded parts of `w`'s gun posed as `box` on `pair`'s carrier.
std::vector<Box> gunBoxes(WeaponBoxPose const& box, weapon::WeaponType w, CarrierPairId pair) {
    return boxesOf(weaponPartPoses(box, w, 0.0, 1.0, 0.0, carrierOf(pair)));
}

/// \brief Sorts `v` and removes duplicates.
void sortUnique(std::vector<CarrierViolation>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

/// \brief The 9 x 9 x 9 grid through the posed part `part` (a cylinder's or frustum's cut to its
///   radius).
std::vector<Vec3<Length>> gridOf(WeaponPartPose const& part) {
    WeaponBoxPose const& b = part.pose;
    double const hx = b.half_extents.x.numerical_value_in(mm);
    double const hy = b.half_extents.y.numerical_value_in(mm);
    double const hz = b.half_extents.z.numerical_value_in(mm);
    double const radius = std::max(hx, hy);
    bool const box = part.shape == WeaponPartShape::k_box;
    std::vector<Vec3<Length>> points;
    double const half_steps = (k_gun_grid - 1) / 2.0;
    for (int i = 0; i < k_gun_grid; ++i) {
        for (int j = 0; j < k_gun_grid; ++j) {
            for (int k = 0; k < k_gun_grid; ++k) {
                double const x = (box ? hx : radius) * ((i / half_steps) - 1.0);
                double const y = (box ? hy : radius) * ((j / half_steps) - 1.0);
                double const z = hz * ((k / half_steps) - 1.0);
                if (!box && (x * x) + (y * y) > radius * radius) continue;
                points.push_back(b.center + b.right * (x * mm) + b.up * (y * mm) +
                                 b.forward * (z * mm));
            }
        }
    }
    return points;
}

/// \brief The key violations of `w` at `key` in `scene` (pair field `pair`).
void keyCaseViolations(JointLimitTable const& table, PitchScene const& scene, CarrierPairId pair,
                       weapon::WeaponType w, SwingKey key, HandoverKey key_layout,
                       std::vector<CarrierViolation>& out) {
    suit::SuitType const suit = scene.state.spawn.suit_type;
    auto const add = [&](CarrierViolationKind kind, std::size_t obstacle) {
        out.push_back(CarrierViolation{.pair = pair,
                                       .weapon = w,
                                       .key = key,
                                       .torso_pitch_deg = scene.pitch_deg,
                                       .member = BodySide::k_center,
                                       .kind = kind,
                                       .obstacle = obstacle});
    };
    WeaponBoxPose const box = gunBoxAt(scene, pair, w, key, key_layout);
    BodySide const side = key == SwingKey::k_hand_over ? BodySide::k_right : BodySide::k_left;
    HumanArms const arms = holdingArms(scene, box, w, side);
    HumanArmPose const& arm = side == BodySide::k_right ? arms.arms.right : arms.arms.left;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const reach =
        k_hold_reach_fraction *
        static_cast<double>((p.upper_arm_length + p.forearm_length).numerical_value_in(mm));
    detail::HandTarget const target = detail::gripTarget(box, w, suit, side);
    double const wrist_distance =
        magnitude(target.palm - arm.hand_forward * detail::wristToPalm(suit) - arm.shoulder)
            .numerical_value_in(mm);
    if (wrist_distance > reach + k_reach_tolerance_mm) add(CarrierViolationKind::k_hand_reach, 0);
    for (HeldArmPoseFinding const& f : heldArmPoseViolations(
             table, scene.state, scene.aim, scene.motion, arms.arms, box, w, carrierOf(pair))) {
        switch (f.kind) {
            case HeldArmViolationKind::k_reach:
                add(CarrierViolationKind::k_hand_reach, 0);
                break;
            case HeldArmViolationKind::k_limits:
                add(CarrierViolationKind::k_hand_limits, 0);
                break;
            case HeldArmViolationKind::k_limb:
                add(CarrierViolationKind::k_hand_limb, 0);
                break;
            case HeldArmViolationKind::k_arm_gun:
                add(CarrierViolationKind::k_hand_gun, 0);
                break;
        }
    }
    WeaponPartPoses const parts = weaponPartPoses(box, w, 0.0, 1.0, 0.0, carrierOf(pair));
    std::vector<std::vector<Vec3<Length>>> grids;
    std::vector<Bound> part_bounds;
    for (std::size_t k = 0; k < parts.count; ++k) {
        grids.push_back(gridOf(parts.parts[k]));
        part_bounds.push_back(
            boxOf(parts.parts[k].pose, parts.parts[k].shape != WeaponPartShape::k_box).bound);
    }
    for (std::size_t i = 0; i < scene.drawn.count; ++i) {
        BodyPartPose const& part = scene.drawn.parts[i];
        if (isHumanArmKind(part.kind)) continue;
        bool inside = false;
        for (std::size_t k = 0; k < grids.size() && !inside; ++k) {
            if (apart(scene.drawn_bounds[i], part_bounds[k], 0.0)) continue;
            for (Vec3<Length> const& q : grids[k]) {
                if (posedBodyPartOutsideMm(scene.state, BodyLayer::k_drawn, part, q) < 0.0) {
                    inside = true;
                    break;
                }
            }
        }
        if (inside) {
            add(CarrierViolationKind::k_key_gun_body, i);
            break;
        }
    }
}

/// \brief Runs `job(i)` for every `i` below `count` on the machine's cores; each job writes only
///   its own output slot.
template <typename Job>
void parallelFor(std::size_t count, Job const& job) {
    std::size_t const workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1,
                                                        std::max<std::size_t>(count, 1));
    std::vector<std::jthread> threads;
    for (std::size_t w = 0; w < workers; ++w) {
        threads.emplace_back([&, w] {
            for (std::size_t i = w; i < count; i += workers) job(i);
        });
    }
}

}  // namespace

CarrierLayout suitCarrierLayout(suit::SuitType suit) {
    SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(suit)];
    return CarrierLayout{.small = in.small_pair, .medium = in.medium_pair, .key = in.handover};
}

std::vector<weapon::WeaponType> carrierReachSet(suit::SuitType suit, CarrierPairId pair) {
    std::vector<weapon::WeaponType> set;
    if (!hasPair(suit, pair)) return set;
    Category const top = carrierOf(pair);
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w == weapon::WeaponType::k_ball_launcher) continue;
        Category const c = weapon::category(w);
        if (c == Category::k_side_arm || c == Category::k_small ||
            (c == Category::k_medium && top == Category::k_medium)) {
            set.push_back(w);
        }
    }
    return set;
}

std::vector<CarrierRobotObstacle> carrierRobotObstacles(suit::SuitType suit) {
    std::vector<CarrierRobotObstacle> obstacles;
    PlayerState const state = armLayoutState(suit, 0.0);
    SkeletonPose const torso = armLayoutTorso(suit, 0.0);
    std::array<Vec3<Length>, 4> const idle = armForward(
        detail::weaponArmRootOn(state, torso, 1.0), chestOf(torso),
        armKeyframeDirections(ArmKeyframe::k_idle, suit, 1.0), detail::armSegmentLengths(suit), 3);
    for (std::size_t i = 0; i < 3; ++i) {
        obstacles.push_back({.segment = true, .a = idle[i], .b = idle[i + 1], .part = {}});
    }
    ArmLayout const layout = suitArmLayout(suit);
    for (double const side : {1.0, -1.0}) {
        Category const carrier = side > 0.0 ? Category::k_arm : Category::k_large;
        for (weapon::WeaponType const w : armGunSet(suit, side)) {
            ArmLayoutHang const hang = armLayoutHang(layout, suit, w, side);
            for (std::size_t i = 0; i < 2; ++i) {
                obstacles.push_back(
                    {.segment = true, .a = hang.joint[i], .b = hang.joint[i + 1], .part = {}});
            }
            WeaponPartPoses const parts = weaponPartPoses(hang.gun, w, 0.0, 1.0, 0.0, carrier);
            for (std::size_t k = 0; k < parts.count; ++k) {
                obstacles.push_back(
                    {.segment = false, .a = {}, .b = {}, .part = parts.parts[k].pose});
            }
        }
    }
    return obstacles;
}

std::array<CarrierArmPose, 2> carrierLayoutPose(CarrierLayout const& layout, suit::SuitType suit,
                                                CarrierPairId pair, weapon::WeaponType w,
                                                SwingKey key, bool holding,
                                                double torso_pitch_deg) {
    PitchScene scene;
    scene.state = armLayoutState(suit, 0.0);
    scene.aim = armLayoutAim(suit, 0.0);
    scene.motion = BodyMotion{.torso_pitch = torso_pitch_deg * std::numbers::pi / 180.0};
    scene.torso = torsoSkeletonPose(scene.state, scene.aim.frame, scene.motion);
    return posePair(layout, scene, pair, w, key, holding);
}

std::vector<CarrierViolation> carrierPairFamilyViolations(CarrierLayout const& layout,
                                                          suit::SuitType suit, CarrierPairId pair,
                                                          CarrierStateFamily family,
                                                          bool with_other_pair) {
    std::vector<CarrierViolation> out;
    bool const other_present = with_other_pair && hasPair(suit, otherOf(pair));
    std::vector<weapon::WeaponType> const set = carrierReachSet(suit, pair);
    for (PitchScene const& scene : scenesOf(suit)) {
        std::optional<std::vector<MemberSamples>> others;
        if (other_present) others = otherPairSamples(layout, scene, otherOf(pair), family);
        std::vector<MemberSamples> const* other_list = others.has_value() ? &*others : nullptr;
        std::vector<HumanScene> resting_humans;
        if (family != CarrierStateFamily::k_key) {
            bool const resting = family == CarrierStateFamily::k_rest;
            for (HumanScene const& variant : scene.holds) {
                if (!resting || variant.carrier != carrierOf(pair)) {
                    resting_humans.push_back(variant);
                }
            }
            std::vector<CarrierPairId> switching;
            for (CarrierPairId const p : {CarrierPairId::k_small, CarrierPairId::k_medium}) {
                if (hasPair(suit, p) && (!resting || p != pair)) switching.push_back(p);
            }
            for (CarrierPairId const p : switching) {
                for (weapon::WeaponType const w : carrierReachSet(suit, p)) {
                    for (SwingKey const key : {SwingKey::k_hand_over, SwingKey::k_hand_back}) {
                        WeaponBoxPose const box = gunBoxAt(scene, p, w, key, layout.key);
                        bool const right = key == SwingKey::k_hand_over;
                        HumanArms arms = holdingArms(scene, box, w,
                                                     right ? BodySide::k_right : BodySide::k_left);
                        arms.holding.reset();
                        resting_humans.push_back(
                            humanVariant(scene, arms, gunBoxes(box, w, p), false));
                    }
                }
            }
        }
        if (family == CarrierStateFamily::k_folded) {
            std::array<CarrierArmPose, 2> const members =
                posePair(layout, scene, pair, weapon::WeaponType::k_none, SwingKey::k_stow, false);
            stateViolations(scene, pair, weapon::WeaponType::k_none, SwingKey::k_stow, members, {},
                            std::nullopt, other_list, resting_humans, std::nullopt, out);
            continue;
        }
        for (weapon::WeaponType const w : set) {
            if (family == CarrierStateFamily::k_rest) {
                WeaponBoxPose const box = gunBoxAt(scene, pair, w, SwingKey::k_stow, layout.key);
                std::array<CarrierArmPose, 2> const members =
                    posePair(layout, scene, pair, w, SwingKey::k_stow, true);
                stateViolations(scene, pair, w, SwingKey::k_stow, members,
                                targetsOf(pair, box, {true, true}), gunBoxes(box, w, pair),
                                other_list, resting_humans, std::nullopt, out);
                continue;
            }
            for (SwingKey const key : {SwingKey::k_hand_over, SwingKey::k_hand_back}) {
                WeaponBoxPose const box = gunBoxAt(scene, pair, w, key, layout.key);
                bool const right = key == SwingKey::k_hand_over;
                std::array<CarrierArmPose, 2> const members =
                    posePair(layout, scene, pair, w, key, true);
                HumanArms const arms =
                    holdingArms(scene, box, w, right ? BodySide::k_right : BodySide::k_left);
                std::vector<HumanScene> const humans{humanVariant(scene, arms, {}, false)};
                stateViolations(scene, pair, w, key, members, targetsOf(pair, box, {!right, right}),
                                gunBoxes(box, w, pair), other_list, humans, arms.holding, out);
            }
        }
    }
    sortUnique(out);
    return out;
}

std::vector<CarrierViolation> keyViolations(JointLimitTable const& table, HandoverKey key,
                                            suit::SuitType suit) {
    struct Case {
        CarrierPairId pair;
        weapon::WeaponType weapon;
        SwingKey key;
        std::size_t pitch;
    };
    std::vector<Case> cases;
    for (CarrierPairId const pair : {CarrierPairId::k_small, CarrierPairId::k_medium}) {
        for (weapon::WeaponType const w : carrierReachSet(suit, pair)) {
            for (SwingKey const k : {SwingKey::k_hand_over, SwingKey::k_hand_back}) {
                for (std::size_t i = 0; i < k_carrier_torso_pitches.size(); ++i) {
                    cases.push_back({pair, w, k, i});
                }
            }
        }
    }
    std::array<PitchScene, 3> const& scenes = scenesOf(suit);
    std::vector<std::vector<CarrierViolation>> found(cases.size());
    parallelFor(cases.size(), [&](std::size_t i) {
        Case const& c = cases[i];
        keyCaseViolations(table, scenes[c.pitch], c.pair, c.weapon, c.key, key, found[i]);
    });
    std::vector<CarrierViolation> out;
    for (std::vector<CarrierViolation> const& f : found) out.insert(out.end(), f.begin(), f.end());
    sortUnique(out);
    return out;
}

std::vector<CarrierViolation> carrierPairViolations(JointLimitTable const& table,
                                                    CarrierLayout const& layout,
                                                    suit::SuitType suit) {
    std::vector<CarrierViolation> out = keyViolations(table, layout.key, suit);
    for (CarrierPairId const pair : {CarrierPairId::k_small, CarrierPairId::k_medium}) {
        if (!hasPair(suit, pair)) continue;
        for (CarrierStateFamily const family :
             {CarrierStateFamily::k_rest, CarrierStateFamily::k_folded,
              CarrierStateFamily::k_key}) {
            std::vector<CarrierViolation> const f =
                carrierPairFamilyViolations(layout, suit, pair, family, true);
            out.insert(out.end(), f.begin(), f.end());
        }
    }
    sortUnique(out);
    return out;
}

}  // namespace unbound
