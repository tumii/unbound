#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// ArmMeshDraws' draw order, matching and frames against a SuitMeshTable built from armMeshSet with
// made-up indices (no GPU), the fallback path, and A3: over the static pose set no element falls
// back.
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
    CarrierArmPoses const arms = carrierArmPoses(state, aim, now, BodyMotion{});
    CarrierGripperPoses const grippers = carrierGripperPoses(state, aim, now, BodyMotion{});
    for (std::size_t i = 0; i < arms.count; ++i) {
        if (arms.arms[i].carrier != Category::k_large) continue;
        out.joint = arms.arms[i].joint;
        out.n = arms.arms[i].segment_count;
        out.radius_mm = lengthMm(arms.arms[i].segment_radius);
        out.gripper = grippers.grippers[i];
        return out;
    }
    return std::nullopt;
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

TEST(ArmMeshDrawsTest, ADrawnWeaponArmEndsInTheFiveRailClawParts) {
    SuitMeshTable const table = armTable();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = agent(suit, ArmItem::k_weapon, 0.0);
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        WeaponAim const aim = aimAt(state, 0.0);
        ArmMeshDraws const got = armMeshDraws(state, AgentPresentation{}, aim, t0(), {}, {},
                                              BodyMotion{}, table, RobotArm::k_utility);
        GripperPose const g = utilityGripperPose(state, aim, t0(), {}, BodyMotion{});
        ASSERT_EQ(g.count, 5u);
        EXPECT_EQ(got.draws.size(), 2u + 2u + 1u + 5u);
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

}  // namespace
}  // namespace unbound::render
