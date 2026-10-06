// PLAN-mannequin-skeleton smoke: three agents, one per suit, stepped by stepWorld through a walk, a
// ski and looks at +89 and -89 degrees. Every frame the posed mannequin has its 30 finite parts and
// its finite eye orbs on both seats, the mesh-mode draws have their documented count and finite
// frames (PLAN-anatomy-mesh), and the core mannequin under the target motion (arms at rest) does
// not clip itself (bodySelfOverlaps, the A6 check, on the states the simulation actually produces).
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"

namespace unbound {
namespace {

constexpr double k_deg = 3.14159265358979323846 / 180.0;
constexpr int k_ticks = 150;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

bool finite(Vec3<Length> const& v) {
    return std::isfinite(v.x.numerical_value_in(mm)) && std::isfinite(v.y.numerical_value_in(mm)) &&
           std::isfinite(v.z.numerical_value_in(mm));
}

bool finite(Vec3<double> const& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Distinct made-up mesh indices: base 1000 s + i, armour 1000 s + 100 + i on every other part,
// hands 1000 s + 200 + p (no GPU).
render::SuitMeshTable madeUpSuitMeshTable() {
    render::SuitMeshTable table;
    for (std::size_t s = 0; s < render::SuitMeshTable::k_suits; ++s) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            table.base_mesh[s][i] = (1000 * s) + i;
            if (i % 2 == 0) table.armor_mesh[s][i] = (1000 * s) + 100 + i;
        }
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            table.hand_mesh[s][p] = (1000 * s) + 200 + p;
        }
    }
    return table;
}

// The view pitch (degrees) at `tick`: level, then +89, then -89, then sweeping through both.
double pitchAt(int tick) {
    if (tick < 20) return 0.0;
    if (tick < 40) return 89.0;
    if (tick < 60) return -89.0;
    int const cycle = tick % 30;
    return cycle < 10 ? 89.0 : (cycle < 20 ? -89.0 : 0.0);
}

TEST(MannequinStepWorldSmokeTest, ThreeSuitsWalkSkiAndLookUpAndDownWithoutClipping) {
    GameMap const map = flatFloor();
    WorldState world;
    world.constraint = freeHeading();
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        PlayerState agent;
        agent.agent_id = i + 1;
        agent.suit_type = k_suits[i];
        agent.vitals.energy = suit::describe(k_suits[i]).energy;
        agent.vitals.armor = suit::describe(k_suits[i]).armor;
        agent.body.position =
            Vec3Point<ExactLength>{0 * mm, static_cast<std::int64_t>(4000 * i) * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        agent.body.grounded = true;
        world.agents.push_back(agent);
    }
    render::SuitMeshTable const meshes = madeUpSuitMeshTable();
    std::array<bool, 3> walked{};
    std::array<bool, 3> skied{};
    int frames = 0;
    for (int tick = 0; tick < k_ticks; ++tick) {
        WorldInput input;
        for (std::size_t i = 0; i < k_suits.size(); ++i) {
            PlayerInputState in;
            in.controls.move_forward = true;
            in.controls.ski_held = tick >= 70;
            in.controls.view_yaw =
                yawToQuantum((2.0 * tick + 40.0 * static_cast<double>(i)) * k_deg);
            in.controls.view_pitch = pitchToQuantum(pitchAt(tick) * k_deg);
            input.agent_inputs.push_back(in);
        }
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (std::size_t i = 0; i < k_suits.size(); ++i) {
            PlayerState const& state = world.agents[i];
            auto const s = static_cast<std::size_t>(state.suit_type);
            std::size_t armour_meshes = 0;
            for (std::size_t p = 0; p < k_body_part_max; ++p) {
                bool const hand = suitBody(state.suit_type)[p].kind == BodyPartKind::k_hand;
                if (!hand && meshes.armor_mesh[s][p]) ++armour_meshes;
            }
            SCOPED_TRACE(::testing::Message() << suit::name(state.suit_type) << " tick " << tick);
            if (walksOnFoot(state)) walked[i] = true;
            if (state.body.skiing) skied[i] = true;
            Vec3<double> const aim_dir = aimDirFromViewAngles(state);
            WeaponAim const aim =
                weaponAim(state, eyePoint(state) + aim_dir * (10'000.0 * mm), aim_dir);
            BodyMotion const motion = bodyMotionTarget(state, aim);

            BodyPartPoses const parts = posedBodyPartPoses(state, aim, world.tick, motion);
            ASSERT_EQ(parts.count, k_body_part_max);
            for (std::size_t p = 0; p < parts.count; ++p) {
                EXPECT_TRUE(finite(parts.parts[p].a)) << p;
                EXPECT_TRUE(finite(parts.parts[p].b)) << p;
                EXPECT_TRUE(finite(parts.parts[p].frame_origin)) << p;
            }
            for (EyeSeat const seat : {EyeSeat::k_drawn, EyeSeat::k_mesh}) {
                EyeOrbPoses const orbs =
                    eyeOrbPosesOn(state, posedSkeleton(state, aim, world.tick, motion), seat);
                EXPECT_EQ(orbs.count, armorLayout(state.suit_type).helmet_optics);
                for (std::size_t i = 0; i < orbs.count; ++i) {
                    EXPECT_TRUE(finite(orbs.orbs[i].center));
                    EXPECT_TRUE(std::isfinite(orbs.orbs[i].radius.numerical_value_in(mm)));
                }
            }

            // PLAN-anatomy-mesh smoke: the mesh-mode draws, armour on, have the documented
            // count (28 part bases, one per armour mesh, 14 hand boxes) and finite frames.
            std::vector<render::SuitMeshDraw> const draws = render::suitMeshDraws(
                state, aim, world.tick, motion, meshes, render::SuitMeshScope::k_whole, true);
            EXPECT_EQ(draws.size(),
                      (k_body_part_max - 2) + armour_meshes + (2 * k_hand_part_count));
            for (render::SuitMeshDraw const& draw : draws) {
                EXPECT_TRUE(finite(draw.origin));
                EXPECT_TRUE(finite(draw.right) && finite(draw.up) && finite(draw.forward));
            }

            std::vector<PartOverlap> const overlaps = bodySelfOverlaps(
                state, torsoSkeletonPose(state, aim.frame, motion), BodyLayer::k_core, 4.0);
            if (!overlaps.empty()) {
                std::ostringstream pairs;
                for (PartOverlap const& o : overlaps) {
                    pairs << " (" << o.first << ", " << o.second << ", " << o.depth_mm << " mm)";
                }
                ADD_FAILURE() << "the core mannequin clips:" << pairs.str();
            }
            ++frames;
        }
        if (::testing::Test::HasFailure()) return;
    }
    EXPECT_EQ(frames, k_ticks * static_cast<int>(k_suits.size()));
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        EXPECT_TRUE(walked[i]) << suit::name(k_suits[i]);
        EXPECT_TRUE(skied[i]) << suit::name(k_suits[i]);
    }
}

}  // namespace
}  // namespace unbound
