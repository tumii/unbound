// A1, A5, A6, A7 and the smoke test, on the baked tables
// ("src/unbound/animation/joint_limits_<suit>.jlt", :joint_limit_tables).
//   A1: rebuilding a suit's table gives the baked bytes.
//   A5 (asserted): the rest pose of every suit is all_ok.
//   A6 (asserted): clampToJointLimits of random poses is all_ok and idempotent and keeps allowed
//   parts bit for bit.
//   A7 (measured, not asserted): the all_ok share of the driven set (arms at rest, and its held
//   set: the largest gun of each carrier class the suit has, and the
//   pistol, as body_no_clip_test.cc builds it) per suit, limb and state family.
//   Smoke: stepWorld walking, skiing, looking at +-89 degrees with a gun drawn; every frame's pose
//   checks and clamps finitely to all_ok.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/joint_limit_build.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Limb, 4> k_limbs = {Limb::k_left_arm, Limb::k_right_arm, Limb::k_left_leg,
                                         Limb::k_right_leg};

std::vector<std::byte> readBaked(suit::SuitType suit) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}

JointLimitTable const& baked(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    std::optional<JointLimitTable>& t = tables[toUnderlying(suit)];
    if (!t) {
        std::vector<std::byte> const bytes = readBaked(suit);
        t = parseJointLimitTable(std::span<std::byte const>(bytes));
    }
    EXPECT_TRUE(t.has_value()) << suit::name(suit);
    return *t;
}

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

bool finite(Vec3<Length> const& v) {
    return std::isfinite(v.x.numerical_value_in(mm)) && std::isfinite(v.y.numerical_value_in(mm)) &&
           std::isfinite(v.z.numerical_value_in(mm));
}

bool finite(Vec3<double> const& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finitePose(SkeletonPose const& pose) {
    for (BoneFrame const& b : pose.bones) {
        if (!finite(b.origin) || !finite(b.right) || !finite(b.forward) || !finite(b.up)) {
            return false;
        }
    }
    return true;
}

bool sameBone(BoneFrame const& a, BoneFrame const& b) {
    auto const eq = [](Vec3<double> const& x, Vec3<double> const& y) {
        return x.x == y.x && x.y == y.y && x.z == y.z;
    };
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.origin.z == b.origin.z &&
           eq(a.right, b.right) && eq(a.forward, b.forward) && eq(a.up, b.up);
}

bool samePose(SkeletonPose const& a, SkeletonPose const& b) {
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        if (!sameBone(a.bones[i], b.bones[i])) return false;
    }
    return true;
}

// `pose` with `limb` posed at directions `d` the way the table's guarantee assumes: the shoulder
// (hip) at its rest offset on the parent, the joints from limbJointsFrom, the two bones from
// detail::limbFrames with the parent's axes and the rest joints carried by the parent, the hand
// (foot) rigid with the forearm (shin) at the new wrist (ankle).
SkeletonPose withLimb(suit::SuitType suit, SkeletonPose pose, Limb limb, LimbDirections const& d) {
    LimbBones const b = limbBones(limb);
    Skeleton const& s = suitSkeleton(suit);
    BoneFrame const parent = pose.bones[toUnderlying(b.parent)];
    std::array<Vec3<Length>, 3> const rest = {
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.first)]),
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.second)]),
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.end)])};
    std::array<Vec3<Length>, 2> const j = limbJointsFrom(suit, limb, parent, d);
    detail::LimbFrames const frames = detail::limbFrames(parent, rest, {rest[0], j[0], j[1]});
    pose.bones[toUnderlying(b.first)] = frames.first;
    pose.bones[toUnderlying(b.second)] = frames.second;
    BoneFrame end = frames.second;
    end.origin = j[1];
    pose.bones[toUnderlying(b.end)] = end;
    return pose;
}

// --- A1 ---

// ISSUE 26-10-05-06 Joint limits constants, helpers and smoke nits
// ISSUE 26-10-06-02 Held arm in the view ray at steep pitches
TEST(JointLimitsBakeTest, RebuildingTheLightTableGivesTheBakedBytes) {
    std::vector<std::byte> const rebuilt =
        serializeJointLimitTable(buildJointLimitTable(suit::SuitType::k_light));
    EXPECT_TRUE(rebuilt == readBaked(suit::SuitType::k_light));
}

// --- A5 ---

TEST(JointLimitsRestTest, TheRestPoseOfEverySuitIsAllOk) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (double const yaw : {0.0, 2.0}) {
            Vec3<double> const aim = aimDirFromYawPitch(yaw, 0.0);
            for (SkeletonPose const& pose :
                 {restSkeletonPose(state, aim), torsoSkeletonPose(state, aim, BodyMotion{})}) {
                JointLimitCheck const c = withinJointLimits(baked(suit), pose);
                EXPECT_TRUE(c.trunk_ok) << suit::name(suit);
                for (Limb const limb : k_limbs) {
                    EXPECT_TRUE(c.limb_ok[toUnderlying(limb)])
                        << suit::name(suit) << " limb " << static_cast<int>(limb);
                }
                EXPECT_TRUE(c.all_ok) << suit::name(suit);
                EXPECT_TRUE(withinAnatomy(baked(suit), pose).all_ok) << suit::name(suit);
            }
        }
    }
}

// --- A6 on the baked tables ---

TEST(JointLimitsClampTest, RandomPosesClampToAllOkIdempotentlyOnTheBakedTables) {
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    auto const uniform = [&](double lo, double hi) { return lo + (hi - lo) * unit(rng); };
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const& table = baked(suit);
        for (int n = 0; n < 20; ++n) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pose " << n);
            BodyMotion const m{.torso_pitch = uniform(-30.0, 30.0) * k_deg,
                               .head_pitch = uniform(-80.0, 80.0) * k_deg};
            SkeletonPose pose = torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(1.0, 0.0), m);
            // Half the poses keep their rest limbs, half move every limb anywhere.
            if (n % 2 == 1) {
                for (Limb const limb : k_limbs) {
                    pose = withLimb(suit, pose, limb,
                                    LimbDirections{uniform(1.0, 179.0), uniform(-180.0, 180.0),
                                                   uniform(1.0, 179.0), uniform(-180.0, 180.0)});
                }
            }
            JointLimitCheck const before = withinJointLimits(table, pose);
            SkeletonPose const out = clampToJointLimits(table, pose);
            EXPECT_TRUE(finitePose(out));
            EXPECT_TRUE(withinJointLimits(table, out).all_ok);
            EXPECT_TRUE(samePose(clampToJointLimits(table, out), out));
            if (before.all_ok) EXPECT_TRUE(samePose(out, pose));
            if (before.trunk_ok) {
                for (Limb const limb : k_limbs) {
                    if (!before.limb_ok[toUnderlying(limb)]) continue;
                    LimbBones const b = limbBones(limb);
                    for (Bone const bone : {b.first, b.second, b.end}) {
                        EXPECT_TRUE(sameBone(out.bones[toUnderlying(bone)],
                                             pose.bones[toUnderlying(bone)]));
                    }
                }
            }
        }
    }
}

// --- A7: the driven set (as body_no_clip_test.cc builds it) ---

enum class Family : std::uint8_t { k_standing, k_walking, k_skiing, k_airborne, k_crouch, k_count };
constexpr std::array<char const*, 5> k_family_names = {"standing", "walking", "skiing", "airborne",
                                                       "crouch"};

struct Driven {
    Family family;
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
};

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

void setVelocity(PlayerState& state, double speed_mm_s, double direction_rad) {
    state.live.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::cos(direction_rad))) * mm / s,
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::sin(direction_rad))) * mm / s,
        0 * mm / s};
}

std::vector<Driven> drivenSet(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot slot) {
    auto const make = [&](double pitch_deg) {
        PlayerState state = stateOf(suit);
        state.live.look.view_yaw = yawToQuantum(0.0);
        state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
        state.spawn.loadout.weapons = weapons;
        state.live.slots.current = static_cast<std::uint8_t>(slot);
        return state;
    };
    auto const driven = [](Family f, PlayerState const& state, double pitch_deg) {
        WeaponAim const aim = aimAt(state, pitch_deg);
        return Driven{f, state, aim, bodyMotionTarget(state, aim)};
    };
    std::vector<Driven> set;
    for (double const pitch : {-89.0, -60.0, -45.0, -30.0, 0.0, 30.0, 45.0, 60.0, 89.0}) {
        set.push_back(driven(Family::k_standing, make(pitch), pitch));
    }
    for (double const speed_mm_s : {k_walk_min_speed.numerical_value_in(mm / s) + 2.0, 3000.0,
                                    k_run_top_speed.numerical_value_in(mm / s)}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                for (int phase = 0; phase < 16; ++phase) {
                    Driven d = driven(Family::k_walking, state, pitch);
                    d.motion.stride_phase = phase / 16.0;
                    set.push_back(d);
                }
            }
        }
    }
    double const tilt = 30.0 * k_deg;
    std::array<Vec3<double>, 3> const normals = {
        Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, std::sin(tilt), std::cos(tilt)},
        Vec3<double>{0.0, -std::sin(tilt), std::cos(tilt)}};
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        for (bool const locked : {false, true}) {
            for (Vec3<double> const& normal : normals) {
                for (bool const lifted : {false, true}) {
                    PlayerState state = make(pitch);
                    state.live.body.skiing = true;
                    state.live.body.ski_locked = locked;
                    state.live.body.ski_normal = normal;
                    Driven d = driven(Family::k_skiing, state, pitch);
                    if (lifted) d.motion.foot_lift = maxSkiFootLift(suit);
                    set.push_back(d);
                }
            }
        }
    }
    for (double const speed_mm_s : {0.0, 10'000.0, 20'000.0, 40'000.0}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                state.live.body.grounded = false;
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                set.push_back(driven(Family::k_airborne, state, pitch));
            }
        }
    }
    Length const cap =
        MilliMeterF64{suit::describe(suit).height} * (k_crouch_drop_cap_percent / 100.0);
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        PlayerState state = make(pitch);
        state.live.body.skiing = true;
        Driven d = driven(Family::k_crouch, state, pitch);
        d.motion.drop = cap;
        set.push_back(d);
    }
    return set;
}

SlotWeapons noWeapons() {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    return weapons;
}

struct Tally {
    int poses = 0;
    int all_ok = 0;
    int trunk_ok = 0;
    std::array<int, k_limb_count> limb_ok{};
};

void report(char const* set_name, suit::SuitType suit, std::array<Tally, 5> const& tallies) {
    for (std::size_t f = 0; f < tallies.size(); ++f) {
        Tally const& t = tallies[f];
        if (t.poses == 0) continue;
        double const n = t.poses;
        std::printf(
            "[measured] A7 %s %s %-8s: %4d poses, all_ok %.3f, trunk %.3f, left arm %.3f, right "
            "arm %.3f, left leg %.3f, right leg %.3f\n",
            set_name, std::string(suit::name(suit)).c_str(), k_family_names[f], t.poses,
            t.all_ok / n, t.trunk_ok / n, t.limb_ok[0] / n, t.limb_ok[1] / n, t.limb_ok[2] / n,
            t.limb_ok[3] / n);
    }
}

void tally(Tally& t, JointLimitCheck const& c) {
    ++t.poses;
    t.all_ok += c.all_ok ? 1 : 0;
    t.trunk_ok += c.trunk_ok ? 1 : 0;
    for (std::size_t i = 0; i < k_limb_count; ++i) t.limb_ok[i] += c.limb_ok[i] ? 1 : 0;
}

TEST(JointLimitsReportTest, TheDrivenSetWithTheArmsAtRestIsMeasured) {
    for (suit::SuitType const suit : k_suits) {
        std::array<Tally, 5> tallies{};
        for (Driven const& d : drivenSet(suit, noWeapons(), InventorySlot::k_weapon_1)) {
            SkeletonPose const pose = torsoSkeletonPose(d.state, d.aim.frame, d.motion);
            tally(tallies[static_cast<std::size_t>(d.family)],
                  withinJointLimits(baked(suit), pose));
        }
        report("arms at rest", suit, tallies);
    }
}

using Category = weapon::WeaponCategoryType;

int carriersOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

// The weapon of category `c` with the largest box volume (`weaponBoxHalfExtents`).
weapon::WeaponType largestWeaponOf(Category c) {
    weapon::WeaponType best = weapon::WeaponType::k_none;
    double best_volume = -1.0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) != c) continue;
        FrameOffsetMm const h = weaponBoxHalfExtents(type);
        double const volume = static_cast<double>(h.right.numerical_value_in(mm)) *
                              static_cast<double>(h.forward.numerical_value_in(mm)) *
                              static_cast<double>(h.up.numerical_value_in(mm));
        if (volume > best_volume) {
            best_volume = volume;
            best = type;
        }
    }
    return best;
}

struct Held {
    weapon::WeaponType weapon;
    Category carrier;
};

// The largest gun of every carrier class `suit` has, then the pistol on the side-arm carrier.
std::vector<Held> heldGuns(suit::SuitType suit) {
    std::vector<Held> guns;
    for (Category const c :
         {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
        if (carriersOf(suit, c) == 0) continue;
        weapon::WeaponType const w = largestWeaponOf(c);
        if (w != weapon::WeaponType::k_none) guns.push_back({w, c});
    }
    if (carriersOf(suit, Category::k_side_arm) > 0) {
        guns.push_back({weapon::WeaponType::k_pistol, Category::k_side_arm});
    }
    return guns;
}

TEST(JointLimitsReportTest, TheHeldSetIsMeasured) {
    for (suit::SuitType const suit : k_suits) {
        for (Held const& gun : heldGuns(suit)) {
            // `gun` alone in the first weapon slot (the melee in its own), so its carrier is its
            // own class.
            SlotWeapons weapons = noWeapons();
            weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
            weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = gun.weapon;
            ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1), gun.carrier);
            std::array<Tally, 5> tallies{};
            for (Driven const& d : drivenSet(suit, weapons, InventorySlot::k_weapon_1)) {
                SkeletonPose const pose = posedSkeleton(d.state, d.aim, k_now, d.motion);
                tally(tallies[static_cast<std::size_t>(d.family)],
                      withinJointLimits(baked(suit), pose));
            }
            std::string const name = "held " + std::string(weapon::name(gun.weapon)) + " carrier " +
                                     std::to_string(static_cast<int>(gun.carrier));
            report(name.c_str(), suit, tallies);
        }
    }
}

// --- smoke ---

TEST(JointLimitsSmokeTest, WalkingSkiingAndLookingWithAGunCheckAndClampEveryFrame) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JointLimitTable const& table = baked(suit);
        PlayerState agent = stateOf(suit);
        agent.spawn.agent_id = 7;
        agent.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
        agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        agent.live.slots.previous = agent.live.slots.current;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        WorldState world;
        world.agents.push_back(agent);
        PlayerInputState in;
        int frames = 0;
        for (std::int64_t t = 0; t < 400; ++t) {
            // 0-99 walk forward; 100-199 ski; 200-299 look up 89; 300-399 look down 89 walking.
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.move_forward = t < 200 || t >= 300;
            in.controls.ski_held = t >= 100 && t < 200;
            double const pitch = t >= 300 ? -89.0 : (t >= 200 ? 89.0 : 0.0);
            in.controls.view_pitch = pitchToQuantum(pitch * k_deg);
            in.controls.view_yaw = yawToQuantum(30.0 * k_deg);
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            PlayerState const* author = nullptr;
            for (PlayerState const& a : world.agents) {
                if (a.spawn.agent_id == 7) author = &a;
            }
            ASSERT_NE(author, nullptr);
            WeaponAim const aim = weaponAimOf(*author);
            SkeletonPose const pose =
                posedSkeleton(*author, aim, world.tick, bodyMotionTarget(*author, aim));
            JointLimitCheck const c = withinJointLimits(table, pose);
            (void)c;
            JointLimitCheck const anatomy = withinAnatomy(table, pose);
            EXPECT_EQ(anatomy.trunk_ok, c.trunk_ok) << "tick " << t;
            SkeletonPose const out = clampToJointLimits(table, pose);
            EXPECT_TRUE(finitePose(out)) << "tick " << t;
            EXPECT_TRUE(withinJointLimits(table, out).all_ok) << "tick " << t;
            ++frames;
        }
        EXPECT_EQ(frames, 400);
    }
}

}  // namespace
}  // namespace unbound
