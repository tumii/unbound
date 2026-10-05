// PLAN-joint-limits A1, A4, A5, A6, A7 and the smoke test, on the baked tables
// ("src/unbound/animation/joint_limits_<suit>.jlt", :joint_limit_tables).
//   A1: rebuilding a suit's table gives the baked bytes.
//   A4 (asserted): poses inside random allowed leaves, at random trunk angles in range, have no
//   overlap between a limb part and a non-adjacent trunk part (bodySelfOverlaps, core, 2 mm).
//   A5 (asserted): the rest pose of every suit is all_ok.
//   A6 (asserted): clampToJointLimits of random poses is all_ok and idempotent and keeps allowed
//   parts bit for bit.
//   A7 (measured, not asserted): the all_ok share of the driven set (PLAN-mannequin-skeleton's,
//   arms at rest, and its held set) per suit, limb and state family.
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
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/joint_limit_build.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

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
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.body.prev_position = state.body.position;
    state.body.grounded = true;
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
            }
        }
    }
}

// --- A4 ---

bool isTrunk(BodyPartPose const& p) {
    return p.side == BodySide::k_center && p.kind != BodyPartKind::k_backpack;
}

void rigorFor(suit::SuitType suit, LimbKind kind, int leaves_n, std::uint32_t seed) {
    JointLimitTable const& table = baked(suit);
    LimbLimitTree const& tree = limbTree(table, kind);
    std::vector<LimitLeaf> allowed;
    for (LimitLeaf const& l : limitLeaves(tree)) {
        if (l.state == LimitNodeState::k_allowed) allowed.push_back(l);
    }
    ASSERT_FALSE(allowed.empty());
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<std::size_t> pick(0, allowed.size() - 1);
    auto const within = [&](AngleRange r) { return r.min + (r.max - r.min) * unit(rng); };
    PlayerState const state = stateOf(suit);
    Limb const left = kind == LimbKind::k_arm ? Limb::k_left_arm : Limb::k_left_leg;
    Limb const right = kind == LimbKind::k_arm ? Limb::k_right_arm : Limb::k_right_leg;
    int failures = 0;
    for (int n = 0; n < leaves_n && failures < 10; ++n) {
        LimitLeaf const& leaf = allowed[pick(rng)];
        LimbDirections const d{within(leaf.box.range[0]), within(leaf.box.range[1]),
                               within(leaf.box.range[2]), within(leaf.box.range[3])};
        for (int t = 0; t < 3; ++t) {
            BodyMotion const m{.torso_pitch = within(table.torso_pitch) * k_deg,
                               .head_pitch = within(table.head_pitch) * k_deg};
            SkeletonPose pose = torsoSkeletonPose(state, aimDirFromYawPitch(0.3, 0.0), m);
            pose = withLimb(suit, pose, left, d);
            pose = withLimb(suit, pose, right, d);
            std::vector<PartOverlap> const overlaps =
                bodySelfOverlaps(state, pose, BodyLayer::k_core, 2.0);
            if (overlaps.empty()) continue;
            BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
            for (PartOverlap const& o : overlaps) {
                BodyPartPose const& a = parts.parts[o.first];
                BodyPartPose const& b = parts.parts[o.second];
                if (isTrunk(a) == isTrunk(b)) continue;  // trunk-trunk or limb-limb
                ++failures;
                ADD_FAILURE() << suit::name(suit) << " kind " << static_cast<int>(kind) << " leaf "
                              << leaf.index << " d (" << d.theta_u << ", " << d.alpha_u << ", "
                              << d.theta_v << ", " << d.alpha_v << ") torso "
                              << m.torso_pitch / k_deg << " head " << m.head_pitch / k_deg
                              << ": parts kind " << static_cast<int>(a.kind) << " side "
                              << static_cast<int>(a.side) << " and kind "
                              << static_cast<int>(b.kind) << " side " << static_cast<int>(b.side)
                              << " depth " << o.depth_mm << " mm";
                break;
            }
        }
    }
}

// 20,000 random allowed leaves per suit and limb kind, one pose each at three trunk angle pairs,
// in 10 chunks of 2,000 (each its own seed) so the shards share the work.
constexpr int k_rigor_chunks = 10;
constexpr int k_rigor_leaves_per_chunk = 20'000 / k_rigor_chunks;

class JointLimitsRigorTest : public ::testing::TestWithParam<std::tuple<int, int, int>> {};

TEST_P(JointLimitsRigorTest, NoLimbPartOverlapsANonAdjacentTrunkPartInsideAllowedLeaves) {
    auto const [suit_i, kind_i, chunk] = GetParam();
    rigorFor(k_suits[static_cast<std::size_t>(suit_i)], static_cast<LimbKind>(kind_i),
             k_rigor_leaves_per_chunk,
             static_cast<std::uint32_t>(1000 * suit_i + 100 * kind_i + chunk + 1));
}

INSTANTIATE_TEST_SUITE_P(AllSuitsAndKinds, JointLimitsRigorTest,
                         ::testing::Combine(::testing::Range(0, 3), ::testing::Range(0, 2),
                                            ::testing::Range(0, k_rigor_chunks)));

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

// --- A7: the driven set (PLAN-mannequin-skeleton's, as body_no_clip_test.cc builds it) ---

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
    state.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::cos(direction_rad))) * mm / s,
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::sin(direction_rad))) * mm / s,
        0 * mm / s};
}

std::vector<Driven> drivenSet(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot slot) {
    auto const make = [&](double pitch_deg) {
        PlayerState state = stateOf(suit);
        state.look.view_yaw = yawToQuantum(0.0);
        state.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
        state.loadout.weapons = weapons;
        state.slots.current = static_cast<std::uint8_t>(slot);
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
                    state.body.skiing = true;
                    state.body.ski_locked = locked;
                    state.body.ski_normal = normal;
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
                state.body.grounded = false;
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                set.push_back(driven(Family::k_airborne, state, pitch));
            }
        }
    }
    Length const cap =
        MilliMeterF64{suit::describe(suit).height} * (k_crouch_drop_cap_percent / 100.0);
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        PlayerState state = make(pitch);
        state.body.skiing = true;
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

TEST(JointLimitsReportTest, TheHeldSetIsMeasured) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2}) {
            if (weapons[static_cast<std::size_t>(slot)] == weapon::WeaponType::k_none) continue;
            std::array<Tally, 5> tallies{};
            for (Driven const& d : drivenSet(suit, weapons, slot)) {
                SkeletonPose const pose = posedSkeleton(d.state, d.aim, k_now, d.motion);
                JointLimitCheck const c = withinJointLimits(baked(suit), pose);
                tally(tallies[static_cast<std::size_t>(d.family)], c);
            }
            std::string const name =
                "held " + std::string(weapon::name(weapons[static_cast<std::size_t>(slot)]));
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
        agent.agent_id = 7;
        agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        agent.loadout.weapons = defaultLoadout(suit).weapons;
        agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        agent.slots.previous = agent.slots.current;
        agent.vitals.energy = suit::describe(suit).energy;
        agent.vitals.armor = suit::describe(suit).armor;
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
                if (a.agent_id == 7) author = &a;
            }
            ASSERT_NE(author, nullptr);
            WeaponAim const aim = weaponAimOf(*author);
            SkeletonPose const pose =
                posedSkeleton(*author, aim, world.tick, bodyMotionTarget(*author, aim));
            JointLimitCheck const c = withinJointLimits(table, pose);
            (void)c;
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
