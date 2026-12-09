/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

// slewedThrusterPodPoses on agents stepped by stepWorld: equal to thrusterPodPoses on the first
// frame and once settled, never firing a pod before its axis is thrusterPodPoses', turning toward
// the new axis after a demand change; and the smoke of an agent that starts jetting up. Lives
// outside //src so no render target depends on the simulation kernel.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int64_t k_frame_ns = 10'000'000;  // one 10 ms frame per stepWorld tick
constexpr int k_stand_frames = 10;

MilliMeterF64 const k_flame = render::k_thruster_flame_length_mm * mm;

ThrusterClearance const& clearanceOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_flame),
        buildThrusterClearance(suit::SuitType::k_medium, k_flame),
        buildThrusterClearance(suit::SuitType::k_heavy, k_flame)};
    return k_tables[static_cast<std::size_t>(suit)];
}

WeaponAim aimOf(PlayerState const& state, Vec3<double> const& dir) {
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return WeaponAim{.frame = dir,
                     .target = feet + Vec3<Length>{dir.x * 10'000.0 * mm, dir.y * 10'000.0 * mm,
                                                   dir.z * 10'000.0 * mm}};
}

bool same(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

/// \brief `world` in the frame of pod `i`'s bone.
Vec3<double> inBone(render::ThrusterPodPoses const& p, suit::SuitType suit, std::size_t i,
                    Vec3<double> const& world) {
    auto const& f = p.torso.bones[static_cast<std::size_t>(thrusterBone(suitThrusters(suit)[i]))];
    return {dot(f.right, world), dot(f.forward, world), dot(f.up, world)};
}

/// \brief Every field of every pod, the count and the torso bones equal.
void expectSamePoses(render::ThrusterPodPoses const& a, render::ThrusterPodPoses const& b) {
    ASSERT_EQ(a.count, b.count);
    for (std::size_t i = 0; i < a.count; ++i) {
        EXPECT_TRUE(same(a.pods[i].center_mm, b.pods[i].center_mm)) << i;
        EXPECT_TRUE(same(a.pods[i].axis, b.pods[i].axis)) << i;
        EXPECT_EQ(a.pods[i].firing, b.pods[i].firing) << i;
        EXPECT_TRUE(same(a.pods[i].idle_axis, b.pods[i].idle_axis)) << i;
        EXPECT_TRUE(same(a.pods[i].root_mm, b.pods[i].root_mm)) << i;
        EXPECT_TRUE(same(a.pods[i].root_tangent, b.pods[i].root_tangent)) << i;
    }
    for (std::size_t k = 0; k < a.torso.bones.size(); ++k) {
        EXPECT_TRUE(same(a.torso.bones[k].right, b.torso.bones[k].right)) << k;
        EXPECT_TRUE(same(a.torso.bones[k].forward, b.torso.bones[k].forward)) << k;
        EXPECT_TRUE(same(a.torso.bones[k].up, b.torso.bones[k].up)) << k;
    }
}

/// \brief Every pod field but the axis, `firing` and `arrival_reach_mm` of the result is the
///   input's, and so is every field of every torso bone.
void expectOtherFieldsKept(render::ThrusterPodPoses const& in,
                           render::ThrusterPodPoses const& out) {
    ASSERT_EQ(in.count, out.count);
    for (std::size_t i = 0; i < in.count; ++i) {
        EXPECT_TRUE(same(in.pods[i].center_mm, out.pods[i].center_mm)) << i;
        EXPECT_TRUE(same(in.pods[i].idle_axis, out.pods[i].idle_axis)) << i;
        EXPECT_TRUE(same(in.pods[i].root_mm, out.pods[i].root_mm)) << i;
        EXPECT_TRUE(same(in.pods[i].root_tangent, out.pods[i].root_tangent)) << i;
        EXPECT_EQ(in.pods[i].arrival_reach_long_mm, out.pods[i].arrival_reach_long_mm) << i;
    }
    for (std::size_t k = 0; k < in.torso.bones.size(); ++k) {
        EXPECT_TRUE(in.torso.bones[k].origin.x == out.torso.bones[k].origin.x &&
                    in.torso.bones[k].origin.y == out.torso.bones[k].origin.y &&
                    in.torso.bones[k].origin.z == out.torso.bones[k].origin.z)
            << k;
        EXPECT_TRUE(same(in.torso.bones[k].right, out.torso.bones[k].right)) << k;
        EXPECT_TRUE(same(in.torso.bones[k].forward, out.torso.bones[k].forward)) << k;
        EXPECT_TRUE(same(in.torso.bones[k].up, out.torso.bones[k].up)) << k;
    }
}

/// \brief One agent of `suit` standing for `k_stand_frames` and then jetting straight up, one
///   stepWorld tick per frame.
class JetUpRun {
   public:
    explicit JetUpRun(suit::SuitType suit) : m_suit(suit) {
        m_world.rules.constraint = freeHeading();
        PlayerState agent;
        agent.spawn.agent_id = 1;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        m_world.agents.push_back(agent);
    }

    /// \brief Steps one frame and returns `thrusterPodPoses` of it.
    render::ThrusterPodPoses step() {
        WorldInput input;
        PlayerInputState in;
        in.controls.jet_held = m_frame >= k_stand_frames;
        in.controls.thrust_z = 1;
        input.agent_inputs.push_back(in);
        WorldState const before = m_world;
        WorldStepEvents events;
        m_world = stepWorld(m_world, input, m_map, nullptr, &events, nullptr);
        m_folded = foldWorldPresentation(m_folded, before, m_world, events);
        ++m_frame;
        return posesFor(aimDirFromViewAngles(state()));
    }

    render::ThrusterPodPoses posesFor(Vec3<double> const& aim_dir) const {
        PlayerState const& s = state();
        WeaponAim const aim = aimOf(s, aim_dir);
        BodyMotion const motion = bodyMotionTarget(s, aim);
        return render::thrusterPodPoses(s, presentationOf(m_folded, s.spawn.agent_id), aim, motion,
                                        clearanceOf(m_suit));
    }

    PlayerState const& state() const { return m_world.agents.front(); }
    std::int64_t poseNs() const { return m_frame * k_frame_ns; }
    int frame() const { return m_frame; }

   private:
    suit::SuitType m_suit;
    GameMap m_map = flatFloor();
    WorldState m_world;
    WorldPresentation m_folded;
    int m_frame = 0;
};

TEST(SlewedThrusterPodPosesTest, FirstFrameEqualsTheInputPoses) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JetUpRun run(suit);
        ThrusterAimHold hold;
        render::ThrusterPodPoses const in = run.step();
        expectSamePoses(render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs()), in);
    }
}

TEST(SlewedThrusterPodPosesTest, ADemandChangeTurnsThePodsDarkTowardTheNewAxis) {
    double const reach = k_thruster_slew_rate_rad_s * static_cast<double>(k_frame_ns) * 1e-9;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JetUpRun run(suit);
        ThrusterAimHold hold;
        render::ThrusterPodPoses prev_in;
        render::ThrusterPodPoses prev_out;
        int turning_checked = 0;
        while (run.frame() < k_stand_frames) {
            prev_in = run.step();
            prev_out = render::slewedThrusterPodPoses(hold, run.state(), prev_in, run.poseNs());
        }
        // The first jetting frame and the frames after it: wherever the input axis moved (in its
        // bone) by more than a frame's reach, the drawn pod is dark and between where it was and
        // where it goes.
        for (int n = 0; n < 4; ++n) {
            render::ThrusterPodPoses const in = run.step();
            render::ThrusterPodPoses const out =
                render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs());
            expectOtherFieldsKept(in, out);
            for (std::size_t i = 0; i < in.count; ++i) {
                Vec3<double> const was = inBone(prev_in, suit, i, prev_out.pods[i].axis);
                Vec3<double> const goes = inBone(in, suit, i, in.pods[i].axis);
                Vec3<double> const now = inBone(in, suit, i, out.pods[i].axis);
                if (angleBetween(was, goes) <= reach + 1e-9) continue;
                ++turning_checked;
                EXPECT_FALSE(out.pods[i].firing) << "frame " << n << " pod " << i;
                EXPECT_NEAR(magnitude(out.pods[i].axis), 1.0, 1e-9) << i;
                EXPECT_NEAR(angleBetween(was, now) + angleBetween(now, goes),
                            angleBetween(was, goes), 1e-6)
                    << "frame " << n << " pod " << i;
                EXPECT_NEAR(angleBetween(was, now), reach, 1e-6) << "frame " << n << " pod " << i;
            }
            prev_in = in;
            prev_out = out;
        }
        EXPECT_GT(turning_checked, 0) << "no pod had to turn more than a frame's reach";
    }
}

TEST(SlewedThrusterPodPosesTest, AFiringPodsAxisIsTheInputsAndSteadyFlightSettlesOnTheInput) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JetUpRun run(suit);
        ThrusterAimHold hold;
        render::ThrusterPodPoses in;
        render::ThrusterPodPoses out;
        while (run.frame() < k_stand_frames + 100) {
            in = run.step();
            out = render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs());
            for (std::size_t i = 0; i < in.count; ++i) {
                if (!out.pods[i].firing) continue;
                EXPECT_TRUE(in.pods[i].firing) << "frame " << run.frame() << " pod " << i;
                EXPECT_TRUE(same(out.pods[i].axis, in.pods[i].axis))
                    << "frame " << run.frame() << " pod " << i;
            }
        }
        expectSamePoses(out, in);
    }
}

TEST(SlewedThrusterPodPosesTest, JettingUpANewHeadingLeavesEveryPodOnItsBone) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JetUpRun run(suit);
        ThrusterAimHold hold;
        while (run.frame() < k_stand_frames + 100) {
            render::ThrusterPodPoses const in = run.step();
            (void)render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs());
        }
        ASSERT_TRUE(run.state().live.body.jetting);
        Vec3<double> const d = aimDirFromViewAngles(run.state());
        Vec3<double> const turned = normalized(Vec3<double>{-d.y, d.x, d.z});
        render::ThrusterPodPoses const in = run.posesFor(turned);
        expectSamePoses(
            render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs() + k_frame_ns), in);
    }
}

/// \brief Smoke: an agent that starts jetting up, frame by frame at 10 ms: no pod fires before its
///   drawn axis is thrusterPodPoses', and within 250 ms of the change every pod thrusterPodPoses
///   fires is firing.
/// \detail A pod may have to turn up to 180 degrees, so the 250 ms bound implicitly requires
///   `k_thruster_slew_rate_rad_s` of at least about 720 degrees per second. The snap boundary
///   (`k_thruster_slew_snap_ns`) has no test: the rate times that gap exceeds pi, so a turn
///   continued over the longest gap and a snap land on the same axis.
TEST(ThrusterSlewStepWorldTest, StartingToJetUpNoPodFiresEarlyAndAllFireWithin250Ms) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JetUpRun run(suit);
        ThrusterAimHold hold;
        int const settle_frame = k_stand_frames + 25;
        while (run.frame() < k_stand_frames + 60) {
            render::ThrusterPodPoses const in = run.step();
            render::ThrusterPodPoses const out =
                render::slewedThrusterPodPoses(hold, run.state(), in, run.poseNs());
            pruneThrusterAimHold(hold);
            for (std::size_t i = 0; i < in.count; ++i) {
                if (out.pods[i].firing) {
                    EXPECT_TRUE(same(out.pods[i].axis, in.pods[i].axis))
                        << "frame " << run.frame() << " pod " << i;
                }
                if (run.frame() >= settle_frame && in.pods[i].firing) {
                    EXPECT_TRUE(out.pods[i].firing) << "frame " << run.frame() << " pod " << i;
                }
            }
        }
    }
}

/// \brief A mesh table with only the clearance tables filled, every suit and tuck step, as
///   `drawnThrusterPodPoses` needs them.
render::SuitMeshTable const& clearanceMeshTable() {
    static render::SuitMeshTable const k_table = [] {
        render::SuitMeshTable t;
        for (suit::SuitType const suit : k_suits) {
            for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
                t.clearance[static_cast<std::size_t>(suit)][n] =
                    buildThrusterClearance(suit, n, k_flame);
            }
        }
        return t;
    }();
    return k_table;
}

/// \brief Pod `i`'s slide (world, mm) for its world `axis`, in its bone's axes and mapped back.
Vec3<double> drawnSlideMm(render::ThrusterPodPoses const& p, suit::SuitType suit, std::size_t i,
                          Vec3<double> const& axis) {
    ThrusterGeometry const& spec = suitThrusters(suit)[i];
    Vec3<double> const s = thrusterSlideMm(suit, spec.role, spec.side, inBone(p, suit, i, axis));
    auto const& f = p.torso.bones[static_cast<std::size_t>(thrusterBone(spec))];
    return (f.right * s.x) + (f.forward * s.y) + (f.up * s.z);
}

/// \brief Smoke, through `drawnThrusterPodPoses`: a heavy agent stepped by `stepWorld` jets off the
///   floor, then dives (`move_forward` with `thrust_z = -1`: the mains exhaust back and up). Once
///   the slew has settled every firing main's drawn centre is its rest centre slid for its axis,
///   and some firing main stands more than 1 mm off its rest centre; after the jet is released and
///   the slew settles again every centre is back at rest.
TEST(ThrusterSlewStepWorldTest, ADivingHeavysFiringMainsStandSlidAndReturnToRestAfterwards) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    render::SuitMeshTable const& meshes = clearanceMeshTable();
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.constraint = freeHeading();
    PlayerState agent;
    agent.spawn.agent_id = 1;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    world.agents.push_back(agent);
    WorldPresentation folded;
    ThrusterAimHold hold;
    constexpr int k_dive_from = k_stand_frames + 40;  // after jetting up off the floor
    constexpr int k_release_at = k_dive_from + 60;
    constexpr int k_end = k_release_at + 60;
    constexpr int k_settle = 25;  // 250 ms, past 180 degrees at the slew rate
    int checked = 0;
    int stood_off = 0;
    for (int frame = 0; frame < k_end; ++frame) {
        WorldInput input;
        PlayerInputState in;
        bool const diving = frame >= k_dive_from && frame < k_release_at;
        in.controls.jet_held = frame >= k_stand_frames && frame < k_release_at;
        in.controls.move_forward = diving;
        in.controls.thrust_z = diving ? -1 : 0;
        input.agent_inputs.push_back(in);
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events, nullptr);
        folded = foldWorldPresentation(folded, before, world, events);
        PlayerState const& s = world.agents.front();
        WeaponAim const aim = aimOf(s, aimDirFromViewAngles(s));
        BodyMotion const motion = bodyMotionTarget(s, aim);
        AgentPresentation const presentation = presentationOf(folded, s.spawn.agent_id);
        // The rest centres: thrusterPodPoses' centre does not depend on the clearance table.
        render::ThrusterPodPoses const rest =
            render::thrusterPodPoses(s, presentation, aim, motion, clearanceOf(suit));
        render::ThrusterPodPoses const drawn = render::drawnThrusterPodPoses(
            s, presentation, aim, motion, meshes, hold, (frame + 1) * k_frame_ns);
        ASSERT_EQ(drawn.count, rest.count);
        SCOPED_TRACE(::testing::Message() << "frame " << frame);
        if (frame >= k_dive_from + k_settle && frame < k_release_at) {
            for (std::size_t i = 0; i < drawn.count; ++i) {
                if (!drawn.pods[i].firing || !isMainThruster(specs[i].role)) continue;
                ++checked;
                Vec3<double> const slide = drawnSlideMm(rest, suit, i, drawn.pods[i].axis);
                Vec3<double> const want = rest.pods[i].center_mm + slide;
                EXPECT_NEAR(drawn.pods[i].center_mm.x, want.x, 1e-9) << "pod " << i;
                EXPECT_NEAR(drawn.pods[i].center_mm.y, want.y, 1e-9) << "pod " << i;
                EXPECT_NEAR(drawn.pods[i].center_mm.z, want.z, 1e-9) << "pod " << i;
                stood_off += magnitude(drawn.pods[i].center_mm - rest.pods[i].center_mm) > 1.0;
            }
        }
        if (frame >= k_release_at + k_settle) {
            for (std::size_t i = 0; i < drawn.count; ++i) {
                EXPECT_TRUE(same(drawn.pods[i].center_mm, rest.pods[i].center_mm)) << "pod " << i;
            }
        }
    }
    EXPECT_GT(checked, 0) << "no main fired while diving";
    EXPECT_GT(stood_off, 0) << "no firing main stood more than 1 mm off its rest centre";
}

/// \brief One frame of a stepped run: the state, `thrusterPodPoses` and the slewed poses.
struct SteeredFrame {
    PlayerState state;
    render::ThrusterPodPoses in;
    render::ThrusterPodPoses out;
};

/// \brief One agent of `suit` on a flat floor, stepped `frames` 10 ms frames by `stepWorld` with
///   the controls `controls(frame)` gives, one hold carried through.
template <typename ControlsAt>
std::vector<SteeredFrame> steeredRun(suit::SuitType suit, int frames, ControlsAt const& controls) {
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.constraint = freeHeading();
    PlayerState agent;
    agent.spawn.agent_id = 1;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    world.agents.push_back(agent);
    WorldPresentation folded;
    ThrusterAimHold hold;
    std::vector<SteeredFrame> run;
    for (int frame = 0; frame < frames; ++frame) {
        WorldInput input;
        PlayerInputState in;
        in.controls = controls(frame);
        input.agent_inputs.push_back(in);
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events, nullptr);
        folded = foldWorldPresentation(folded, before, world, events);
        PlayerState const& s = world.agents.front();
        WeaponAim const aim = aimOf(s, aimDirFromViewAngles(s));
        render::ThrusterPodPoses const poses =
            render::thrusterPodPoses(s, presentationOf(folded, s.spawn.agent_id), aim,
                                     bodyMotionTarget(s, aim), clearanceOf(suit));
        run.push_back(
            {s, poses, render::slewedThrusterPodPoses(hold, s, poses, (frame + 1) * k_frame_ns)});
        pruneThrusterAimHold(hold);
    }
    return run;
}

/// \brief ISSUE 26-11-14-17 (a) and (h): jetting up with a strafe held, then releasing it in
///   flight. A pod firing on the frame before the release and once its turn is complete fires on
///   every frame between.
TEST(ThrusterSlewStepWorldTest, APodLitThroughAStrafeReleaseStaysLitThroughItsTurn) {
    constexpr int k_release = k_stand_frames + 50;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<SteeredFrame> const run = steeredRun(suit, k_release + 60, [](int frame) {
            PlayerControls c;
            c.jet_held = frame >= k_stand_frames;
            c.thrust_z = 1;
            c.move_right = frame >= k_stand_frames && frame < k_release;
            return c;
        });
        ASSERT_TRUE(run[k_release - 1].state.live.body.jetting);
        int checked = 0;
        int lit_mid_turn = 0;
        for (std::size_t i = 0; i < run[k_release - 1].out.count; ++i) {
            if (!run[k_release - 1].out.pods[i].firing) continue;
            std::size_t done = k_release;
            while (done < run.size() &&
                   !same(run[done].out.pods[i].axis, run[done].in.pods[i].axis)) {
                ++done;
            }
            if (done == run.size() || !run[done].out.pods[i].firing) continue;
            ++checked;
            if (done > k_release) ++lit_mid_turn;
            for (std::size_t f = k_release; f <= done; ++f) {
                EXPECT_TRUE(run[f].out.pods[i].firing) << "frame " << f << " pod " << i;
            }
        }
        EXPECT_GT(checked, 0) << "no pod fired both before the release and after its turn";
        EXPECT_GT(lit_mid_turn, 0) << "no counted pod was still turning after the release";
    }
}

/// \brief Smoke: jetting up with `move_right`, then `move_left` mid-burn: some pod fires on every
///   frame from the flip on.
TEST(ThrusterSlewStepWorldTest, AStrafeFlipMidBurnKeepsSomePodFiringOnEveryFrame) {
    constexpr int k_flip = k_stand_frames + 40;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<SteeredFrame> const run = steeredRun(suit, k_flip + 60, [](int frame) {
            PlayerControls c;
            c.jet_held = frame >= k_stand_frames;
            c.thrust_z = 1;
            c.move_right = frame >= k_stand_frames && frame < k_flip;
            c.move_left = frame >= k_flip;
            return c;
        });
        for (std::size_t f = k_flip - 1; f < run.size(); ++f) {
            ASSERT_TRUE(run[f].state.live.body.jetting) << "frame " << f;
            bool any = false;
            for (std::size_t i = 0; i < run[f].out.count; ++i)
                any = any || run[f].out.pods[i].firing;
            EXPECT_TRUE(any) << "frame " << f;
        }
    }
}

/// \brief Smoke: running forward, then pressing jet: the pods, pre-aimed while running, fire on
///   the first jetting frame.
TEST(ThrusterSlewStepWorldTest, PressingJetWhileRunningLightsThePreAimedPodsOnThePressFrame) {
    constexpr int k_press = 40;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<SteeredFrame> const run = steeredRun(suit, k_press + 20, [](int frame) {
            PlayerControls c;
            c.move_forward = true;
            c.jet_held = frame >= k_press;
            return c;
        });
        std::size_t first = 0;
        while (first < run.size() && !run[first].state.live.body.jetting) ++first;
        ASSERT_LT(first, run.size()) << "never jetted";
        ASSERT_GT(first, 0u);
        bool any = false;
        for (std::size_t i = 0; i < run[first].out.count; ++i) {
            EXPECT_FALSE(run[first - 1].out.pods[i].firing) << "pod " << i;
            any = any || run[first].out.pods[i].firing;
        }
        EXPECT_TRUE(any) << "no pod fired on the press frame " << first;
    }
}

}  // namespace
}  // namespace unbound
