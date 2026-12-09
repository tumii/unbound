/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"

// ArmMeshDraws' draw order, matching and frames against a SuitMeshTable built from armMeshSet with
// made-up indices (no GPU), the fallback path, and A3: over the static pose set no element falls
// back. RobotArmCurve's knots and gripperMeshDraws' relation to armMeshDraws over the same poses.
namespace unbound::render {
namespace {

using Category = weapon::WeaponCategoryType;
using render3d::ArmMeshSet;
using render3d::k_arm_mesh_match_mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::int64_t k_t0_ns = 5'000'000'000;
constexpr std::size_t k_segment_base = 100;
constexpr std::size_t k_ball_base = 200;
constexpr std::size_t k_block_base = 300;

double lengthMm(Length v) { return v.numerical_value_in(mm); }

Vec3<double> mmVec(Vec3<Length> const& v) { return {lengthMm(v.x), lengthMm(v.y), lengthMm(v.z)}; }

double dot3(Vec3<double> const& a, Vec3<double> const& b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

Vec3<double> cross3(Vec3<double> const& a, Vec3<double> const& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

double norm3(Vec3<double> const& a) { return std::sqrt(dot3(a, a)); }

Vec3<double> unit3(Vec3<double> const& a) {
    double const n = norm3(a);
    return {a.x / n, a.y / n, a.z / n};
}

void expectVecNear(Vec3<double> const& got, Vec3<double> const& want, double tol,
                   std::string const& what) {
    EXPECT_NEAR(got.x, want.x, tol) << what;
    EXPECT_NEAR(got.y, want.y, tol) << what;
    EXPECT_NEAR(got.z, want.z, tol) << what;
}

void expectPointNear(Vec3<Length> const& got, Vec3<Length> const& want, std::string const& what) {
    expectVecNear(mmVec(got), mmVec(want), 1e-6, what);
}

// Every suit's arm meshes from armMeshSet, under distinct made-up indices.
SuitMeshTable armTable() {
    SuitMeshTable table;
    for (suit::SuitType const suit : k_suits) {
        auto const s = static_cast<std::size_t>(suit);
        ArmMeshSet const set = render3d::armMeshSet(suit);
        ArmMeshIndices& arm = table.arm[s];
        for (std::size_t i = 0; i < set.segments.size(); ++i) {
            arm.segments.emplace_back(set.segments[i].length_mm, (1000 * s) + k_segment_base + i);
        }
        for (std::size_t i = 0; i < set.balls.size(); ++i) {
            arm.balls.emplace_back(set.balls[i].radius_mm, (1000 * s) + k_ball_base + i);
        }
        for (std::size_t i = 0; i < set.blocks.size(); ++i) {
            arm.blocks.emplace_back(set.blocks[i].half_mm, (1000 * s) + k_block_base + i);
        }
    }
    return table;
}

PlayerState agent(suit::SuitType suit, ArmItem item, double pitch_deg) {
    PlayerState state;
    state.spawn.agent_id = 7;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    state.live.arm.item = item;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    state.live.body.position = Vec3Point<ExactLength>{1500 * mm, -700 * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return state;
}

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

std::optional<InventorySlot> largeSlot(PlayerState const& s) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (carrierClass(s.spawn.suit_type, s.spawn.loadout.weapons, slot) == Category::k_large)
            return slot;
    }
    return std::nullopt;
}

// The documented A and G of `arm`; nullopt when the suit has no such arm.
struct ArmAndGripper {
    std::array<Vec3<Length>, 6> joint{};
    std::size_t n = 0;
    double radius_mm = 0.0;
    GripperPose gripper;
};

std::optional<ArmAndGripper> posed(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                   std::span<FlagState const> flags, RobotArm arm) {
    ArmAndGripper out;
    if (arm == RobotArm::k_utility) {
        ArmPose const a = armPose(state, aim, now, flags, BodyMotion{});
        for (std::size_t i = 0; i < a.joint.size(); ++i) out.joint[i] = a.joint[i];
        out.n = a.segment_count;
        out.radius_mm = lengthMm(a.segment_radius);
        out.gripper = utilityGripperPose(state, aim, now, flags, BodyMotion{});
        return out;
    }
    std::optional<LargeArmPose> const large = largeArmPose(state, aim, now, BodyMotion{});
    if (!large.has_value()) return std::nullopt;
    for (std::size_t i = 0; i < large->joint.size(); ++i) out.joint[i] = large->joint[i];
    out.n = large->joint.size() - 1;
    out.radius_mm = lengthMm(large->segment_radius);
    out.gripper = *largeGripperPose(state, aim, now, BodyMotion{});
    return out;
}

// The first table entry within the match distance, as the header documents.
template <typename Key, typename Near>
std::optional<std::size_t> firstMatch(std::vector<std::pair<Key, std::size_t>> const& entries,
                                      Near near) {
    for (auto const& [key, index] : entries) {
        if (near(key)) return index;
    }
    return std::nullopt;
}

struct Checked {
    std::size_t draws = 0;
    std::size_t fallbacks = 0;
};

// Walks the documented element order of `arm` and checks each against `got`: matched elements are
// the next draw (mesh index, frame), unmatched ones the next fallback of their kind.
Checked expectDocumentedDraws(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                              std::span<FlagState const> flags, SuitMeshTable const& table,
                              RobotArm arm, ArmMeshDraws const& got, std::string const& what) {
    Checked checked;
    std::optional<ArmAndGripper> const a = posed(state, aim, now, flags, arm);
    if (!a.has_value()) {
        EXPECT_TRUE(got.draws.empty() && got.fallback_segments.empty() &&
                    got.fallback_balls.empty() && got.fallback_boxes.empty())
            << what;
        return checked;
    }
    ArmMeshIndices const& keys = table.arm[static_cast<std::size_t>(state.spawn.suit_type)];
    std::size_t d = 0;
    std::size_t fs = 0;
    std::size_t fb = 0;
    std::size_t fx = 0;
    auto next_draw = [&]() -> SuitMeshDraw const* {
        if (d >= got.draws.size()) {
            ADD_FAILURE() << what << ": too few draws";
            return nullptr;
        }
        return &got.draws[d++];
    };
    auto ball = [&](Vec3<Length> const& center, double radius, std::string const& el) {
        std::optional<std::size_t> const m = firstMatch(
            keys.balls, [&](double k) { return std::abs(k - radius) <= k_arm_mesh_match_mm; });
        if (!m.has_value()) {
            ++checked.fallbacks;
            ASSERT_LT(fb, got.fallback_balls.size()) << what << el;
            expectPointNear(got.fallback_balls[fb].center, center, what + el);
            EXPECT_NEAR(lengthMm(got.fallback_balls[fb].radius), radius, 1e-6) << what << el;
            ++fb;
            return;
        }
        SuitMeshDraw const* draw = next_draw();
        if (draw == nullptr) return;
        EXPECT_EQ(draw->mesh, *m) << what << el;
        expectPointNear(draw->origin, center, what + el);
        expectVecNear(draw->right, {1, 0, 0}, 1e-12, what + el);
        expectVecNear(draw->up, {0, 0, 1}, 1e-12, what + el);
        expectVecNear(draw->forward, {0, 1, 0}, 1e-12, what + el);
    };
    double const joint_r = a->radius_mm * k_arm_elbow_joint_radius_scale;
    for (std::size_t i = 0; i < a->n; ++i)
        ball(a->joint[i], joint_r, " joint " + std::to_string(i));
    for (std::size_t i = 0; i < a->n; ++i) {
        std::string const el = " segment " + std::to_string(i);
        Vec3<Length> const start = a->joint[i];
        Vec3<Length> const end = i + 1 == a->n ? a->gripper.hub_center : a->joint[i + 1];
        Vec3<double> const dir = mmVec(end - start);
        double const len = norm3(dir);
        if (len < 1e-6) continue;
        std::optional<std::size_t> const m = firstMatch(
            keys.segments, [&](double k) { return std::abs(k - len) <= k_arm_mesh_match_mm; });
        if (!m.has_value()) {
            ++checked.fallbacks;
            if (fs >= got.fallback_segments.size()) {
                ADD_FAILURE() << what << el << " length " << len << ": no fallback segment";
                return checked;
            }
            expectPointNear(got.fallback_segments[fs].start, start, what + el);
            expectPointNear(got.fallback_segments[fs].end, end, what + el);
            EXPECT_NEAR(lengthMm(got.fallback_segments[fs].radius), a->radius_mm, 1e-6) << what;
            ++fs;
            continue;
        }
        SuitMeshDraw const* draw = next_draw();
        if (draw == nullptr) return checked;
        EXPECT_EQ(draw->mesh, *m) << what << el;
        expectPointNear(draw->origin, start, what + el);
        Vec3<double> const forward = unit3(dir);
        Vec3<double> const ref =
            std::abs(forward.z) >= 0.9 ? Vec3<double>{1, 0, 0} : Vec3<double>{0, 0, 1};
        Vec3<double> const right = unit3(cross3(forward, ref));
        expectVecNear(draw->forward, forward, 1e-9, what + el + " forward");
        expectVecNear(draw->right, right, 1e-9, what + el + " right");
        expectVecNear(draw->up, cross3(draw->right, draw->forward), 1e-12, what + el + " up");
        EXPECT_NEAR(norm3(draw->up), 1.0, 1e-9) << what << el;
        EXPECT_NEAR(dot3(draw->right, draw->forward), 0.0, 1e-9) << what << el;
    }
    ball(a->gripper.hub_center, lengthMm(a->gripper.hub_radius), " hub");
    for (std::size_t p = 0; p < a->gripper.count; ++p) {
        std::string const el = " part " + std::to_string(p);
        WeaponBoxPose const& part = a->gripper.parts[p];
        std::array<double, 3> const half{lengthMm(part.half_extents.x),
                                         lengthMm(part.half_extents.y),
                                         lengthMm(part.half_extents.z)};
        std::optional<std::size_t> const m =
            firstMatch(keys.blocks, [&](std::array<double, 3> const& k) {
                return std::abs(k[0] - half[0]) <= k_arm_mesh_match_mm &&
                       std::abs(k[1] - half[1]) <= k_arm_mesh_match_mm &&
                       std::abs(k[2] - half[2]) <= k_arm_mesh_match_mm;
            });
        if (!m.has_value()) {
            ++checked.fallbacks;
            if (fx >= got.fallback_boxes.size()) {
                ADD_FAILURE() << what << el << ": no fallback box";
                return checked;
            }
            expectPointNear(got.fallback_boxes[fx].center, part.center, what + el);
            ++fx;
            continue;
        }
        SuitMeshDraw const* draw = next_draw();
        if (draw == nullptr) return checked;
        EXPECT_EQ(draw->mesh, *m) << what << el;
        expectPointNear(draw->origin, part.center, what + el);
        expectVecNear(draw->right, part.right, 1e-12, what + el);
        expectVecNear(draw->up, part.up, 1e-12, what + el);
        expectVecNear(draw->forward, part.forward, 1e-12, what + el);
    }
    EXPECT_EQ(d, got.draws.size()) << what;
    EXPECT_EQ(fs, got.fallback_segments.size()) << what;
    EXPECT_EQ(fb, got.fallback_balls.size()) << what;
    EXPECT_EQ(fx, got.fallback_boxes.size()) << what;
    checked.draws = d;
    return checked;
}

bool noFallback(ArmMeshDraws const& d) {
    return d.fallback_segments.empty() && d.fallback_balls.empty() && d.fallback_boxes.empty();
}

TickPoint t0() { return tickFromNanos(k_t0_ns); }

// The rail claw's parts (railClawPose): the saddle and one box per jaw.
constexpr std::size_t k_rail_claw_parts =
    1 + std::tuple_size_v<decltype(RailClawGeometry::jaw_offset)>;

TEST(ArmMeshDrawsTest, ARestingGrenadeArmDrawsJointsSegmentsHubThenTheGrippersParts) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = agent(suit, ArmItem::k_grenade, 0.0);
        WeaponAim const aim = aimAt(state, 0.0);
        ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aim, t0(), {}, {},
                                              BodyMotion{}, table, RobotArm::k_utility);
        ArmPose const a = armPose(state, aim, t0(), {}, BodyMotion{});
        GripperPose const g = utilityGripperPose(state, aim, t0(), {}, BodyMotion{});
        EXPECT_EQ(got.draws.size(), (2 * std::size_t{a.segment_count}) + 1 + g.count);
        EXPECT_TRUE(noFallback(got));
        expectDocumentedDraws(state, aim, t0(), {}, table, RobotArm::k_utility, got, "grenade");
    }
}

TEST(ArmMeshDrawsTest, ADrawnWeaponArmEndsInTheRailClawParts) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = agent(suit, ArmItem::k_weapon, 0.0);
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        WeaponAim const aim = aimAt(state, 0.0);
        ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aim, t0(), {}, {},
                                              BodyMotion{}, table, RobotArm::k_utility);
        ArmPose const a = armPose(state, aim, t0(), {}, BodyMotion{});
        GripperPose const g = utilityGripperPose(state, aim, t0(), {}, BodyMotion{});
        ASSERT_EQ(g.count, k_rail_claw_parts);
        EXPECT_EQ(got.draws.size(), (2 * std::size_t{a.segment_count}) + 1 + k_rail_claw_parts);
        expectDocumentedDraws(state, aim, t0(), {}, table, RobotArm::k_utility, got, "weapon");
    }
}

TEST(ArmMeshDrawsTest, TheLargeArmDrawsWithItsSlotOccupiedAndEmpty) {
    SuitMeshTable const table = armTable();
    PlayerState occupied = agent(suit::SuitType::k_heavy, ArmItem::k_grenade, 0.0);
    std::optional<InventorySlot> const slot = largeSlot(occupied);
    ASSERT_TRUE(slot.has_value());
    PlayerState empty = occupied;
    empty.spawn.loadout.weapons[static_cast<std::size_t>(*slot)] = weapon::WeaponType::k_none;
    for (PlayerState const* state : {&occupied, &empty}) {
        WeaponAim const aim = aimAt(*state, 0.0);
        ArmMeshDraws const got = armMeshDraws(*state, AgentPresentation{}, aim, t0(), {}, {},
                                              BodyMotion{}, table, RobotArm::k_large);
        EXPECT_FALSE(got.draws.empty());
        EXPECT_TRUE(noFallback(got));
        expectDocumentedDraws(*state, aim, t0(), {}, table, RobotArm::k_large, got,
                              state == &occupied ? "occupied" : "empty");
    }
}

TEST(ArmMeshDrawsTest, TheLargeArmOnTheLightAndMediumDrawsNothing) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        PlayerState const state = agent(suit, ArmItem::k_grenade, 0.0);
        ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aimAt(state, 0.0), t0(),
                                              {}, {}, BodyMotion{}, table, RobotArm::k_large);
        EXPECT_TRUE(got.draws.empty());
        EXPECT_TRUE(noFallback(got));
    }
}

TEST(ArmMeshDrawsTest, WithNoSegmentMeshesEverySegmentFallsBackWithItsEndsAndRadius) {
    SuitMeshTable table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        table.arm[static_cast<std::size_t>(suit)].segments.clear();
        for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_weapon}) {
            PlayerState const state = agent(suit, item, 0.0);
            WeaponAim const aim = aimAt(state, 0.0);
            ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aim, t0(), {}, {},
                                                  BodyMotion{}, table, RobotArm::k_utility);
            ArmPose const a = armPose(state, aim, t0(), {}, BodyMotion{});
            EXPECT_EQ(got.fallback_segments.size(), a.segment_count);
            EXPECT_TRUE(got.fallback_balls.empty());
            EXPECT_TRUE(got.fallback_boxes.empty());
            Checked const c = expectDocumentedDraws(state, aim, t0(), {}, table,
                                                    RobotArm::k_utility, got, "no segments");
            EXPECT_EQ(c.fallbacks, a.segment_count);
        }
    }
}

// A3: per suit, every arm item at rest, the arm gun at every k_arm_ready_pitches entry and tau 0,
// 1/4, 1/2, 3/4 and 1 of its ready, the throw windup at its keyframes (and the swing and return of
// each throwable and placeable), and the heavy's large slot occupied and empty: no fallback.
TEST(ArmMeshDrawsTest, A3NoPoseOfThePoseSetFallsBack) {
    SuitMeshTable const table = armTable();
    std::size_t poses = 0;
    std::size_t draws = 0;
    auto check = [&](PlayerState const& state, WeaponAim const& aim, TickPoint now,
                     std::string const& what) {
        for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
            ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aim, now, {}, {},
                                                  BodyMotion{}, table, arm);
            EXPECT_TRUE(noFallback(got))
                << what << (arm == RobotArm::k_large ? " large" : " utility") << ": "
                << got.fallback_segments.size() << " segments, " << got.fallback_balls.size()
                << " balls, " << got.fallback_boxes.size() << " boxes";
            draws += got.draws.size();
        }
        ++poses;
    };
    for (suit::SuitType const suit : k_suits) {
        std::string const name(suit::name(suit));
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret,
              ArmItem::k_weapon, ArmItem::k_grapple, ArmItem::k_flag}) {
            for (double const pitch : {-89.0, 0.0, 89.0}) {
                PlayerState const state = agent(suit, item, pitch);
                check(state, aimAt(state, pitch), t0(),
                      name + " rest item " + std::to_string(static_cast<int>(item)));
            }
        }
        for (std::int32_t const pitch : k_arm_ready_pitches) {
            for (double const tau : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                PlayerState state = agent(suit, ArmItem::k_weapon, pitch);
                state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
                state.live.slots.switched_at = t0();
                auto const offset = static_cast<std::int64_t>(
                    tau * static_cast<double>(toNanos(k_robot_arm_draw_duration)));
                check(state, aimAt(state, pitch), tickFromNanos(k_t0_ns + offset),
                      name + " gun pitch " + std::to_string(pitch) + " tau " + std::to_string(tau));
            }
        }
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret}) {
            for (int k = 1; k <= 8; ++k) {
                PlayerState state = agent(suit, item, 0.0);
                state.live.arm.charge_ns = (k * toNanos(k_arm_spinup_ns) / 8) * ns;
                check(state, aimAt(state, 0.0), t0(), name + " windup " + std::to_string(k));
                PlayerState cooling = agent(suit, item, 0.0);
                cooling.live.arm.cooldown_remaining =
                    (k * toNanos(armFireCooldownNs(item)) / 8) * ns;
                check(cooling, aimAt(cooling, 0.0), t0(), name + " cooldown " + std::to_string(k));
            }
        }
        PlayerState const heavy_like = agent(suit, ArmItem::k_grenade, 0.0);
        if (std::optional<InventorySlot> const slot = largeSlot(heavy_like)) {
            for (double const pitch : {-89.0, 0.0, 89.0}) {
                PlayerState drawn = agent(suit, ArmItem::k_grenade, pitch);
                drawn.live.slots.current = static_cast<std::uint8_t>(*slot);
                check(drawn, aimAt(drawn, pitch), t0(), name + " large drawn");
                PlayerState empty = agent(suit, ArmItem::k_grenade, pitch);
                empty.spawn.loadout.weapons[static_cast<std::size_t>(*slot)] =
                    weapon::WeaponType::k_none;
                check(empty, aimAt(empty, pitch), t0(), name + " large empty");
            }
        }
    }
    EXPECT_GT(draws, poses);
}

struct ArmScene {
    PlayerState state;
    std::string what;
    std::vector<FlagState> flags{};
};

// A dropped enemy flag a metre along +x from `state`'s body, inside the arm's reach.
std::vector<FlagState> flagInReach(PlayerState const& state) {
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = state.live.body.position;
    flag.live.position.x += 1000 * mm;
    return {flag};
}

// A3, flags: per suit, the carried flag (the flag item with a flag the agent holds) and the
// reach blend toward an enemy flag dropped or standing at home within reach: no fallback.
TEST(ArmMeshDrawsTest, A3NoFlagPoseFallsBack) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : k_suits) {
        std::string const name(suit::name(suit));
        std::vector<std::pair<PlayerState, std::vector<FlagState>>> scenes;
        PlayerState const carrier = agent(suit, ArmItem::k_flag, 0.0);
        FlagState carried;
        carried.spawn.team_id = 2;
        carried.live.phase = FlagPhase::k_carried;
        carried.live.holder = carrier.spawn.agent_id;
        carried.live.position = carrier.live.body.position;
        scenes.emplace_back(carrier, std::vector<FlagState>{carried});
        for (FlagPhase const phase : {FlagPhase::k_dropped, FlagPhase::k_home}) {
            PlayerState reaching = agent(suit, ArmItem::k_grenade, 0.0);
            reaching.spawn.team_id = 1;
            std::vector<FlagState> flags = flagInReach(reaching);
            flags[0].live.phase = phase;
            scenes.emplace_back(reaching, flags);
        }
        for (auto const& [state, flags] : scenes) {
            for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
                ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aimAt(state, 0.0),
                                                      t0(), flags, {}, BodyMotion{}, table, arm);
                EXPECT_TRUE(noFallback(got))
                    << name << " item " << static_cast<int>(state.live.arm.item) << " flag phase "
                    << static_cast<int>(flags[0].live.phase)
                    << (arm == RobotArm::k_large ? " large" : " utility");
            }
        }
    }
}

// Per suit: at rest, reaching for a flag, the windup and return of a throw, the arm gun, and the
// large arm drawn where the suit has one.
std::vector<ArmScene> armScenes(suit::SuitType suit) {
    std::vector<ArmScene> scenes;
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_flag, ArmItem::k_grapple}) {
        scenes.push_back({agent(suit, item, 0.0), "rest"});
    }
    PlayerState reaching = agent(suit, ArmItem::k_grenade, 0.0);
    reaching.spawn.team_id = 1;
    scenes.push_back({reaching, "flag reach", flagInReach(reaching)});
    for (int k = 1; k <= 4; ++k) {
        PlayerState windup = agent(suit, ArmItem::k_grenade, 0.0);
        windup.live.arm.charge_ns = (k * toNanos(k_arm_spinup_ns) / 4) * ns;
        scenes.push_back({windup, "windup"});
        PlayerState cooling = agent(suit, ArmItem::k_grenade, 0.0);
        cooling.live.arm.cooldown_remaining =
            (k * toNanos(armFireCooldownNs(ArmItem::k_grenade)) / 4) * ns;
        scenes.push_back({cooling, "throw return"});
    }
    PlayerState gun = agent(suit, ArmItem::k_weapon, 0.0);
    gun.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    scenes.push_back({gun, "arm gun"});
    PlayerState drawn = agent(suit, ArmItem::k_grenade, 0.0);
    if (std::optional<InventorySlot> const slot = largeSlot(drawn)) {
        drawn.live.slots.current = static_cast<std::uint8_t>(*slot);
        scenes.push_back({drawn, "large ready"});
    }
    return scenes;
}

std::optional<RobotArmCurve> curveOf(PlayerState const& state, RobotArm arm,
                                     std::span<FlagState const> flags = {}) {
    return robotArmCurve(state, AgentPresentation{}, aimAt(state, 0.0), t0(), flags, {},
                         BodyMotion{}, arm);
}

TEST(RobotArmCurveTest, AFlagInReachMovesTheHub) {
    PlayerState state = agent(suit::SuitType::k_medium, ArmItem::k_grenade, 0.0);
    state.spawn.team_id = 1;
    std::vector<FlagState> const flags = flagInReach(state);
    std::optional<RobotArmCurve> const idle = curveOf(state, RobotArm::k_utility);
    std::optional<RobotArmCurve> const reach = curveOf(state, RobotArm::k_utility, flags);
    ASSERT_TRUE(idle.has_value());
    ASSERT_TRUE(reach.has_value());
    Vec3<double> const moved = idle->knots_mm.back() - reach->knots_mm.back();
    EXPECT_GT(dot(moved, moved), 1.0);
}

TEST(RobotArmCurveTest, KnotsAreTheArmsJointsThenTheGripperHub) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmScene const& scene : armScenes(suit)) {
            for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + scene.what);
                std::optional<ArmAndGripper> const a =
                    posed(scene.state, aimAt(scene.state, 0.0), t0(), scene.flags, arm);
                std::optional<RobotArmCurve> const curve = curveOf(scene.state, arm, scene.flags);
                ASSERT_EQ(curve.has_value(), a.has_value());
                if (!a.has_value()) continue;
                ASSERT_EQ(curve->knots_mm.size(), a->n + 1);
                if (arm == RobotArm::k_large) EXPECT_EQ(curve->knots_mm.size(), 3u);
                for (std::size_t i = 0; i < a->n; ++i) {
                    expectVecNear(curve->knots_mm[i], mmVec(a->joint[i]), 1e-6, "joint");
                }
                expectVecNear(curve->knots_mm.back(), mmVec(a->gripper.hub_center), 1e-6, "hub");
            }
        }
    }
}

TEST(RobotArmCurveTest, TheLargeArmOfTheLightAndMediumIsNullopt) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        EXPECT_FALSE(curveOf(agent(suit, ArmItem::k_grenade, 0.0), RobotArm::k_large).has_value());
    }
}

TEST(RobotArmCurveTest, RootIsTheSegmentRadiusAndTipItsTentacleShare) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmScene const& scene : armScenes(suit)) {
            for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
                std::optional<ArmAndGripper> const a =
                    posed(scene.state, aimAt(scene.state, 0.0), t0(), scene.flags, arm);
                std::optional<RobotArmCurve> const curve = curveOf(scene.state, arm, scene.flags);
                if (!a.has_value()) continue;
                ASSERT_TRUE(curve.has_value());
                EXPECT_NEAR(curve->root_radius_mm, a->radius_mm, 1e-6);
                EXPECT_DOUBLE_EQ(curve->tip_radius_mm,
                                 k_tentacle_tip_share * curve->root_radius_mm);
            }
        }
    }
}

TEST(RobotArmCurveTest, TheSampledPathRunsFromTheRootJointToTheHub) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmScene const& scene : armScenes(suit)) {
            for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + scene.what);
                std::optional<RobotArmCurve> const curve = curveOf(scene.state, arm, scene.flags);
                if (!curve.has_value()) continue;
                std::vector<CubicSpan> const spans = knotSpline(curve->knots_mm);
                std::vector<TubeSample> const path =
                    sampleTube(spans, k_tentacle_samples_per_span, curve->root_radius_mm,
                               curve->tip_radius_mm);
                ASSERT_FALSE(path.empty());
                expectVecNear(path.front().center_mm, curve->knots_mm.front(), 1e-6, "root");
                expectVecNear(path.back().center_mm, curve->knots_mm.back(), 1e-6, "hub");
            }
        }
    }
}

void expectSameDraw(SuitMeshDraw const& got, SuitMeshDraw const& want) {
    EXPECT_EQ(got.mesh, want.mesh);
    expectPointNear(got.origin, want.origin, "origin");
    expectVecNear(got.right, want.right, 1e-12, "right");
    expectVecNear(got.up, want.up, 1e-12, "up");
    expectVecNear(got.forward, want.forward, 1e-12, "forward");
    EXPECT_EQ(got.skin, want.skin);
}

// `gripper` against the tail of `whole`: the draws, then each fallback list's tail.
void expectGripperIsTail(ArmMeshDraws const& gripper, ArmMeshDraws const& whole) {
    ASSERT_LE(gripper.draws.size(), whole.draws.size());
    std::size_t const offset = whole.draws.size() - gripper.draws.size();
    for (std::size_t i = 0; i < gripper.draws.size(); ++i) {
        expectSameDraw(gripper.draws[i], whole.draws[offset + i]);
    }
    ASSERT_LE(gripper.fallback_balls.size(), whole.fallback_balls.size());
    std::size_t const ball_offset = whole.fallback_balls.size() - gripper.fallback_balls.size();
    for (std::size_t i = 0; i < gripper.fallback_balls.size(); ++i) {
        expectPointNear(gripper.fallback_balls[i].center,
                        whole.fallback_balls[ball_offset + i].center, "ball");
    }
    EXPECT_EQ(gripper.fallback_boxes.size(), whole.fallback_boxes.size());
    EXPECT_TRUE(gripper.fallback_segments.empty());
}

ArmMeshDraws gripperOf(PlayerState const& state, SuitMeshTable const& table, RobotArm arm,
                       std::span<FlagState const> flags = {}) {
    return gripperMeshDraws(state, AgentPresentation{}, aimAt(state, 0.0), t0(), flags, {},
                            BodyMotion{}, table, arm);
}

ArmMeshDraws wholeArmOf(PlayerState const& state, SuitMeshTable const& table, RobotArm arm,
                        std::span<FlagState const> flags = {}) {
    return armMeshDraws(state, AgentPresentation{}, aimAt(state, 0.0), t0(), flags, {},
                        BodyMotion{}, table, arm);
}

TEST(GripperMeshDrawsTest, EqualsTheTailOfArmMeshDrawsFromTheHubBallOn) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : k_suits) {
        for (ArmScene const& scene : armScenes(suit)) {
            for (RobotArm const arm : {RobotArm::k_utility, RobotArm::k_large}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + scene.what);
                ArmMeshDraws const got = gripperOf(scene.state, table, arm, scene.flags);
                std::optional<ArmAndGripper> const a =
                    posed(scene.state, aimAt(scene.state, 0.0), t0(), scene.flags, arm);
                EXPECT_TRUE(noFallback(got));
                if (!a.has_value()) {
                    EXPECT_TRUE(got.draws.empty());
                    continue;
                }
                EXPECT_EQ(got.draws.size(), 1 + std::size_t{a->gripper.count});
                ASSERT_FALSE(got.draws.empty());
                expectPointNear(got.draws.front().origin, a->gripper.hub_center, "hub ball");
                expectGripperIsTail(got, wholeArmOf(scene.state, table, arm, scene.flags));
            }
        }
    }
}

TEST(GripperMeshDrawsTest, WithNoBallMeshesOnlyTheHubFallsBack) {
    SuitMeshTable table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        table.arm[static_cast<std::size_t>(suit)].balls.clear();
        PlayerState const state = agent(suit, ArmItem::k_grenade, 0.0);
        ArmMeshDraws const got = gripperOf(state, table, RobotArm::k_utility);
        GripperPose const g = utilityGripperPose(state, aimAt(state, 0.0), t0(), {}, BodyMotion{});
        ASSERT_EQ(got.fallback_balls.size(), 1u);
        expectPointNear(got.fallback_balls[0].center, g.hub_center, "hub");
        EXPECT_NEAR(lengthMm(got.fallback_balls[0].radius), lengthMm(g.hub_radius), 1e-6);
        expectGripperIsTail(got, wholeArmOf(state, table, RobotArm::k_utility));
    }
}

TEST(GripperMeshDrawsTest, WithNoBlockMeshesEveryPartFallsBackAsInArmMeshDraws) {
    SuitMeshTable table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        table.arm[static_cast<std::size_t>(suit)].blocks.clear();
        PlayerState const state = agent(suit, ArmItem::k_grenade, 0.0);
        ArmMeshDraws const got = gripperOf(state, table, RobotArm::k_utility);
        GripperPose const g = utilityGripperPose(state, aimAt(state, 0.0), t0(), {}, BodyMotion{});
        EXPECT_EQ(got.fallback_boxes.size(), g.count);
        EXPECT_EQ(got.draws.size(), 1u);
        expectGripperIsTail(got, wholeArmOf(state, table, RobotArm::k_utility));
    }
}

TEST(GripperMeshDrawsTest, ArmSegmentsThatFallBackStayOutOfTheGrippersLists) {
    SuitMeshTable table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        table.arm[static_cast<std::size_t>(suit)].segments.clear();
        PlayerState const state = agent(suit, ArmItem::k_grenade, 0.0);
        EXPECT_TRUE(noFallback(gripperOf(state, table, RobotArm::k_utility)));
    }
}

}  // namespace
}  // namespace unbound::render
