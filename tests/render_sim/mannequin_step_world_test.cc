/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Three agents, one per suit, stepped by stepWorld through a walk, a
// ski and looks at +89 and -89 degrees. Every frame the posed mannequin has its 30 finite parts and
// its finite eye orbs on both seats, the mesh-mode draws have their documented count and finite
// frames, and the core mannequin under the target motion (arms at rest) does
// not clip itself (bodySelfOverlaps, on the states the simulation actually produces).
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <sstream>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

constexpr double k_deg = std::numbers::pi / 180.0;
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
    world.rules.constraint = freeHeading();
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        PlayerState agent;
        agent.spawn.agent_id = i + 1;
        agent.spawn.suit_type = k_suits[i];
        agent.live.vitals.energy = suit::describe(k_suits[i]).energy;
        agent.live.vitals.armor = suit::describe(k_suits[i]).armor;
        agent.live.body.position =
            Vec3Point<ExactLength>{0 * mm, static_cast<std::int64_t>(4000 * i) * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
        agent.live.body.grounded = true;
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
            auto const s = static_cast<std::size_t>(state.spawn.suit_type);
            std::size_t armour_meshes = 0;
            for (std::size_t p = 0; p < k_body_part_max; ++p) {
                bool const hand = suitBody(state.spawn.suit_type)[p].kind == BodyPartKind::k_hand;
                if (!hand && meshes.armor_mesh[s][p]) ++armour_meshes;
            }
            SCOPED_TRACE(::testing::Message()
                         << suit::name(state.spawn.suit_type) << " tick " << tick);
            if (walksOnFoot(state)) walked[i] = true;
            if (state.live.body.skiing) skied[i] = true;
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
                EXPECT_EQ(orbs.count, 2 * armorLayout(state.spawn.suit_type).eyes_per_side);
                for (std::size_t o = 0; o < orbs.count; ++o) {
                    EXPECT_TRUE(finite(orbs.orbs[o].center));
                    EXPECT_TRUE(std::isfinite(orbs.orbs[o].radius.numerical_value_in(mm)));
                }
            }

            std::vector<render::SuitMeshDraw> const draws =
                render::suitMeshDraws(state, AgentPresentation{}, aim, world.tick, motion, meshes,
                                      render::SuitMeshScope::k_whole, true);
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

// `offset` (body frame, mm) on the posed bone of `part`, whose rest joint is `joint`.
Vec3<Length> onBone(BodyPartPose const& part, FrameOffsetMm const& joint, double right,
                    double forward, double up) {
    double const r = right - static_cast<double>(joint.right.numerical_value_in(mm));
    double const f = forward - static_cast<double>(joint.forward.numerical_value_in(mm));
    double const u = up - static_cast<double>(joint.up.numerical_value_in(mm));
    Vec3<double> const d = part.frame_right * r + part.frame_forward * f + part.frame_up * u;
    return part.frame_origin + Vec3<Length>{d.x * mm, d.y * mm, d.z * mm};
}

// A standing heavy and a standing light, stepped by stepWorld for one second looking fully down,
// then fully up: every torso and leg part is drawn with a non-empty mesh in body mode and in mesh
// mode, the hip ball stays hidden inside the posed thigh, and the waist seams stay closed: the
// front and back of the side-profile line (1.5 mm inside it) at `chest_joint_up` and at
// `abdomen_joint_up`, each taken in the posed frame of the block above that seam (chest, abdomen),
// lie inside the union of the posed torso blocks.
TEST(MannequinStepWorldSmokeTest, AStandingHeavyAndLightKeepTheHipBallHiddenAndTheWaistClosed) {
    constexpr std::array<suit::SuitType, 2> k_standing = {suit::SuitType::k_heavy,
                                                          suit::SuitType::k_light};
    auto const leg_or_torso = [](BodyPartKind k) {
        return k == BodyPartKind::k_chest || k == BodyPartKind::k_abdomen ||
               k == BodyPartKind::k_pelvis || k == BodyPartKind::k_hip_joint ||
               k == BodyPartKind::k_thigh || k == BodyPartKind::k_knee_joint ||
               k == BodyPartKind::k_shin || k == BodyPartKind::k_ankle_joint ||
               k == BodyPartKind::k_foot;
    };
    render::SuitMeshTable const meshes = madeUpSuitMeshTable();
    for (suit::SuitType const t : k_standing) {
        std::array<render3d::EntityMeshData, k_body_part_max> const body_mode =
            render3d::buildMannequinMeshes(t);
        std::array<render3d::SuitPartMeshes, k_body_part_max> const mesh_mode =
            render3d::buildSuitMeshes(t, render::SuitMeshStyle{});
        for (std::size_t p = 0; p < k_body_part_max; ++p) {
            if (!leg_or_torso(suitBody(t)[p].kind)) continue;
            EXPECT_FALSE(body_mode[p].indices.empty()) << suit::name(t) << " part " << p;
            EXPECT_FALSE(mesh_mode[p].base.indices.empty()) << suit::name(t) << " part " << p;
        }
    }
    int const ticks = static_cast<int>(std::lround(1.0 / k_physics_tick.numerical_value_in(s)));
    std::vector<std::array<double, 3>> directions;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                double const n = std::sqrt(static_cast<double>((x * x) + (y * y) + (z * z)));
                directions.push_back({x / n, y / n, z / n});
            }
        }
    }
    GameMap const map = flatFloor();
    for (double const pitch : {-89.0, 89.0}) {
        WorldState world;
        world.rules.constraint = freeHeading();
        for (std::size_t i = 0; i < k_standing.size(); ++i) {
            PlayerState agent;
            agent.spawn.agent_id = i + 1;
            agent.spawn.suit_type = k_standing[i];
            agent.live.vitals.energy = suit::describe(k_standing[i]).energy;
            agent.live.vitals.armor = suit::describe(k_standing[i]).armor;
            agent.live.body.position =
                Vec3Point<ExactLength>{0 * mm, static_cast<std::int64_t>(4000 * i) * mm, 0 * mm};
            agent.live.body.prev_position = agent.live.body.position;
            agent.live.body.grounded = true;
            world.agents.push_back(agent);
        }
        for (int tick = 0; tick < ticks; ++tick) {
            WorldInput input;
            for (std::size_t i = 0; i < k_standing.size(); ++i) {
                PlayerInputState in;
                in.controls.view_pitch = pitchToQuantum(pitch * k_deg);
                input.agent_inputs.push_back(in);
            }
            world = stepWorld(world, input, map);
        }
        ASSERT_EQ(world.agents.size(), k_standing.size());
        for (PlayerState const& state : world.agents) {
            suit::SuitType const t = state.spawn.suit_type;
            SCOPED_TRACE(::testing::Message() << suit::name(t) << " pitch " << pitch);
            Vec3<double> const aim_dir = aimDirFromViewAngles(state);
            WeaponAim const aim =
                weaponAim(state, eyePoint(state) + aim_dir * (10'000.0 * mm), aim_dir);
            BodyMotion const motion = bodyMotionTarget(state, aim);

            auto const s_index = static_cast<std::size_t>(t);
            std::vector<render::SuitMeshDraw> const draws =
                render::suitMeshDraws(state, AgentPresentation{}, aim, world.tick, motion, meshes,
                                      render::SuitMeshScope::k_whole, false);
            BodyPartPoses const drawn = posedBodyPartPoses(state, aim, world.tick, motion);
            ASSERT_EQ(drawn.count, k_body_part_max);
            for (std::size_t p = 0; p < drawn.count; ++p) {
                if (!leg_or_torso(drawn.parts[p].kind)) continue;
                bool found = false;
                for (render::SuitMeshDraw const& d : draws) {
                    found = found || d.mesh == meshes.base_mesh[s_index][p];
                }
                EXPECT_TRUE(found) << "part " << p;
            }

            BodyPartPoses const core = bodyPartPosesOn(
                state, posedSkeleton(state, aim, world.tick, motion), BodyLayer::k_core);
            ASSERT_EQ(core.count, k_body_part_max);
            auto const index = [&](BodyPartKind kind, BodySide side) {
                for (std::size_t p = 0; p < core.count; ++p) {
                    if (core.parts[p].kind == kind && core.parts[p].side == side) return p;
                }
                return core.count;
            };
            for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
                std::size_t const ball = index(BodyPartKind::k_hip_joint, side);
                std::size_t const thigh = index(BodyPartKind::k_thigh, side);
                ASSERT_LT(ball, core.count);
                ASSERT_LT(thigh, core.count);
                double const r = core.parts[ball].radius.numerical_value_in(mm);
                for (std::array<double, 3> const& d : directions) {
                    Vec3<Length> const probe =
                        core.parts[ball].a +
                        Vec3<Length>{r * d[0] * mm, r * d[1] * mm, r * d[2] * mm};
                    EXPECT_LT(
                        posedBodyPartOutsideMm(state, BodyLayer::k_core, core.parts[thigh], probe),
                        0.0)
                        << (side == BodySide::k_left ? "left" : "right");
                }
            }

            BodyProportions const& prop = suitGeometry(t).body_proportions;
            struct Seam {
                BodyPartKind upper;
                MilliMeterI32 up;
                char const* name;
            };
            for (Seam const& seam :
                 {Seam{BodyPartKind::k_chest, prop.chest_joint_up, "chest"},
                  Seam{BodyPartKind::k_abdomen, prop.abdomen_joint_up, "abdomen"}}) {
                std::size_t const upper = index(seam.upper, BodySide::k_center);
                ASSERT_LT(upper, core.count);
                FrameOffsetMm const joint =
                    suitSkeleton(t)
                        .joint[toUnderlying(bodyPartBones(seam.upper, BodySide::k_center).bone)];
                double const front = torsoHalfForwardAt(prop, seam.up).numerical_value_in(mm) - 1.5;
                for (double const sign : {1.0, -1.0}) {
                    Vec3<Length> const probe = onBone(core.parts[upper], joint, 0.0, sign * front,
                                                      seam.up.numerical_value_in(mm));
                    double inside = 1e9;
                    for (BodyPartKind const kind :
                         {BodyPartKind::k_chest, BodyPartKind::k_abdomen, BodyPartKind::k_pelvis}) {
                        std::size_t const block = index(kind, BodySide::k_center);
                        ASSERT_LT(block, core.count);
                        inside = std::min(inside, posedBodyPartOutsideMm(state, BodyLayer::k_core,
                                                                         core.parts[block], probe));
                    }
                    EXPECT_LT(inside, 0.0)
                        << seam.name << " joint " << (sign > 0 ? "front" : "back");
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
