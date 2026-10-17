// Smoke scenario through stepWorld: one agent per suit on a flat floor draws the pistol, a small
// gun and (medium, heavy) a medium gun in turn, then sweeps the view pitch from -89 to 89 degrees
// and back over 4 s while standing, and again while walking (forward and back in turns of 0.5 s,
// so the walker stays on the floor). On every frame humanArmPoses is
// finite; on every settled frame the right wrist is on its (possibly eased) target within
// `k_hold_reach_fraction` of the reach, and at and below the gun's grip top that target is the
// grip itself; between consecutive settled frames
// the left palm moves at most 25 mm per tenth of a degree of pitch change (at least one) plus the
// held gun's own displacement at the palm.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_id = 11;
constexpr int k_sweep_ticks = 400;
constexpr int k_draw_ticks = 40;

PlayerState const* findAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_id) return &a;
    }
    return nullptr;
}

PlayerState agentOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.agent_id = k_id;
    state.spawn.suit_type = suit;
    state.live.vitals.energy = suit::describe(suit).energy;
    state.live.vitals.armor = suit::describe(suit).armor;
    state.live.body.grounded = true;
    state.live.arm.items_ready = armCapacity(suit, state.live.arm.item);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_melee;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        WeaponType::k_chaingun_s;
    if (suit::describe(suit).capacity.medium > 0) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
            WeaponType::k_chaingun_m;
    }
    for (std::size_t s = 0; s < state.spawn.loadout.weapons.size(); ++s) {
        state.live.slots.magazine_rounds[s] = magazineRounds(state.spawn.loadout.weapons[s]);
    }
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    state.live.slots.previous = state.live.slots.current;
    return state;
}

double pitchOfTick(int tick) {
    int const half = k_sweep_ticks / 2;
    double const s = tick <= half ? static_cast<double>(tick) / half
                                  : static_cast<double>(k_sweep_ticks - tick) / half;
    return -89.0 + (178.0 * s);
}

bool finite(Vec3<Length> const& v) {
    return std::isfinite(v.x.numerical_value_in(mm)) && std::isfinite(v.y.numerical_value_in(mm)) &&
           std::isfinite(v.z.numerical_value_in(mm));
}

// The point of `now` that has the coordinates `p` has in `before`'s frame.
Vec3<Length> carried(WeaponBoxPose const& before, WeaponBoxPose const& now, Vec3<Length> const& p) {
    Vec3<Length> const d = p - before.center;
    return now.center + now.right * dot(d, before.right) + now.up * dot(d, before.up) +
           now.forward * dot(d, before.forward);
}

TEST(HeldArmSmokeTest, SweepingThePitchHoldsTheGripAndEasesTheSteadyingHand) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
        std::size_t const guns = suit::describe(suit).capacity.medium > 0 ? 3 : 2;
        for (std::size_t g = 0; g < guns; ++g) {
            for (bool const walking : {false, true}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " slot " << g + 1
                                                  << (walking ? " walking" : " standing"));
                WorldState world;
                world.agents.push_back(agentOf(suit));
                int settled_frames = 0;
                std::optional<Vec3<Length>> previous_palm;
                std::optional<WeaponBoxPose> previous_gun;
                double previous_pitch = 0.0;
                for (int tick = 0; tick < k_draw_ticks + k_sweep_ticks; ++tick) {
                    double const pitch =
                        tick < k_draw_ticks ? -89.0 : pitchOfTick(tick - k_draw_ticks);
                    PlayerInputState in;
                    in.controls.view_pitch = pitchToQuantum(pitch * std::numbers::pi / 180.0);
                    bool const forward_phase = (tick / 50) % 2 == 0;
                    in.controls.move_forward = walking && forward_phase;
                    in.controls.move_back = walking && !forward_phase;
                    if (tick == 0) in.intents.select_slot = static_cast<std::uint8_t>(g + 1);
                    in.controls.tick = world.tick + k_physics_tick_ns * ns;
                    WorldInput wi;
                    wi.agent_inputs.push_back(AgentInput(in));
                    world = stepWorld(world, wi, map, nullptr, nullptr);
                    PlayerState const* agent = findAgent(world);
                    ASSERT_NE(agent, nullptr);
                    WeaponAim const aim = weaponAimOf(*agent);
                    BodyMotion const motion = bodyMotionTarget(*agent, aim);
                    TickPoint const now = world.tick;
                    HumanArmPoses const arms = humanArmPoses(*agent, aim, now, motion);
                    for (HumanArmPose const* arm : {&arms.left, &arms.right}) {
                        EXPECT_TRUE(finite(arm->shoulder) && finite(arm->elbow) &&
                                    finite(arm->wrist));
                    }
                    auto const slot = static_cast<InventorySlot>(agent->live.slots.current);
                    bool const settled = tick >= k_draw_ticks &&
                                         slotSwitchProgress(*agent, now) >= 1.0 &&
                                         !reloadMotion(*agent, now).has_value() &&
                                         !meleeSwingProgress(*agent).has_value() &&
                                         slot == static_cast<InventorySlot>(g + 1);
                    if (!settled) {
                        previous_palm.reset();
                        continue;
                    }
                    ++settled_frames;
                    WeaponBoxPose const gun = firingWeaponPose(*agent, aim, slot);
                    double const view_pitch = steadyViewPitchDeg(*agent);
                    SkeletonPose const torso = torsoSkeletonPose(*agent, aim.frame, motion);
                    detail::HoldTargets const targets = detail::settledHoldTargets(
                        *agent, aim, gun, torso,
                        steadyPitchInterval(suit, agent->spawn.loadout.weapons[g + 1]),
                        gripPitchTop(suit, agent->spawn.loadout.weapons[g + 1]));
                    Vec3<Length> const wrist_target =
                        targets.right.palm - arms.right.hand_forward * detail::wristToPalm(suit);
                    EXPECT_LT(magnitude(arms.right.wrist - wrist_target).numerical_value_in(mm),
                              1e-3)
                        << "pitch " << view_pitch;
                    EXPECT_LE(magnitude(wrist_target - arms.right.shoulder),
                              reach * k_hold_reach_fraction + 1e-6 * mm)
                        << "pitch " << view_pitch;
                    if (view_pitch <= gripPitchTop(suit, agent->spawn.loadout.weapons[g + 1])) {
                        detail::HandTarget const grip = detail::gripTarget(
                            targets.grip_box, agent->spawn.loadout.weapons[g + 1], suit,
                            BodySide::k_right);
                        EXPECT_EQ(arms.right.hold, HandHold::k_grip) << "pitch " << view_pitch;
                        EXPECT_LT(magnitude(targets.right.palm - grip.palm).numerical_value_in(mm),
                                  1e-6)
                            << "the right hand on the un-eased grip, pitch " << view_pitch;
                    }
                    Vec3<Length> const palm = palmCenter(suit, arms.left);
                    if (previous_palm.has_value()) {
                        double const tenths =
                            std::max(1.0, std::abs(view_pitch - previous_pitch) * 10.0);
                        double const gun_move =
                            magnitude(carried(*previous_gun, gun, *previous_palm) - *previous_palm)
                                .numerical_value_in(mm);
                        EXPECT_LE(magnitude(palm - *previous_palm).numerical_value_in(mm),
                                  (25.0 * tenths) + gun_move)
                            << "pitch " << view_pitch;
                    }
                    previous_palm = palm;
                    previous_gun = gun;
                    previous_pitch = view_pitch;
                }
                EXPECT_GT(settled_frames, k_sweep_ticks / 2);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
