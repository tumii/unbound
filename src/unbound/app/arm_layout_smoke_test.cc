// Smoke scenario, through stepWorld as the app runs it: one agent per suit
// draws its arm gun (the railgun in the arm slot), looks from -89 to +89 degrees over 2 s and
// stows it again; the heavy then does the same with its large slot. Every frame's armPose,
// carrierArmPoses and weaponBoxPoses are finite with exact segment lengths, and on every settled
// draw frame each weapon arm's effector holds the drawn gun's rail at its grip slide
// (`railGripSlide`, clamped into the comfortable reach interval) where it reaches it; a slot with
// no reached settled frame is logged, measured.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::uint64_t k_agent = 3;

double lengthMm(Length v) { return v.numerical_value_in(mm); }

bool finite(Vec3<Length> const& p) {
    return std::isfinite(lengthMm(p.x)) && std::isfinite(lengthMm(p.y)) &&
           std::isfinite(lengthMm(p.z));
}

PlayerState const* agentIn(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

PlayerState armed(suit::SuitType suit) {
    PlayerState s;
    s.spawn.agent_id = k_agent;
    s.spawn.suit_type = suit;
    s.live.vitals.energy = suit::describe(suit).energy;
    s.live.vitals.armor = suit::describe(suit).armor;
    s.live.body.grounded = true;
    s.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    s.live.arm.item = ArmItem::k_weapon;
    s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    return s;
}

// The slot the large carrier holds, if any.
std::optional<InventorySlot> largeSlot(PlayerState const& s) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (carrierClass(s.spawn.suit_type, s.spawn.loadout.weapons, slot) == Category::k_large)
            return slot;
    }
    return std::nullopt;
}

struct Checked {
    int frames = 0;
    int settled_arm = 0;
    int settled_large = 0;
    int reached_arm = 0;
    int reached_large = 0;
};

void checkLengths(std::span<Vec3<Length> const> joints, std::size_t count, double length_mm,
                  std::string const& what) {
    for (std::size_t i = 0; i < count; ++i) {
        double const d = lengthMm(magnitude(joints[i + 1] - joints[i]));
        EXPECT_NEAR(d / length_mm, 1.0, 1e-9) << what << " segment " << i;
    }
}

/// \brief The settled weapon arm on `side` holds `held`'s rail at its grip slide clamped into the
///   comfortable reach interval; returns whether that interval is non-empty (the frames the claim
///   covers).
bool checkSettled(PlayerState const& s, WeaponAim const& aim, double side,
                  WeaponBoxPose const& held, weapon::WeaponType w, Vec3<Length> const& effector,
                  std::string const& what) {
    WeaponPart const rail = *weaponRail(w, side > 0.0 ? Category::k_arm : Category::k_large);
    Length const l = MilliMeterF64{suitGeometry(s.spawn.suit_type).arm.segment_lengths[0]};
    Length const comfort = l * 2.0 * (1.0 - k_rail_arm_soft_reach_band);
    Vec3<Length> const root = weaponArmRoot(s, aim.frame, side);
    std::optional<RailReach> const reach = railReachInterval(root, comfort, held, rail);
    if (!reach.has_value()) return false;
    Vec3<Length> const anchor = railClawAnchor(
        held, rail,
        std::clamp(Length{MilliMeterF64{railGripSlide(rail)}}, reach->low, reach->high));
    EXPECT_LT(lengthMm(magnitude(effector - anchor)), 1e-6) << what;
    return true;
}

void checkFrame(PlayerState const& s, TickPoint now, Checked& checked, std::string const& what) {
    ++checked.frames;
    WeaponAim const aim = weaponAimOf(s);
    SuitGeometry const& g = suitGeometry(s.spawn.suit_type);

    ArmPose const arm = armPose(s, aim, now, {});
    for (std::size_t i = 0; i <= arm.segment_count; ++i) EXPECT_TRUE(finite(arm.joint[i])) << what;
    ASSERT_EQ(arm.segment_count, 2u) << what;
    checkLengths(arm.joint, 2, static_cast<double>(g.arm.segment_lengths[0].numerical_value_in(mm)),
                 what + " utility arm");

    CarrierArmPoses const carriers = carrierArmPoses(s, aim, now);
    std::optional<Vec3<Length>> large_effector;
    for (std::size_t a = 0; a < carriers.count; ++a) {
        CarrierArmPose const& c = carriers.arms[a];
        for (std::size_t i = 0; i <= c.segment_count; ++i) EXPECT_TRUE(finite(c.joint[i])) << what;
        CarrierArmGeometry const& cg = c.carrier == Category::k_small    ? g.carriers.small_pair
                                       : c.carrier == Category::k_medium ? g.carriers.medium_pair
                                                                         : g.carriers.large_arm;
        double const carrier_length_mm =
            static_cast<double>(cg.segment_length.numerical_value_in(mm));
        if (c.carrier == Category::k_large) {
            checkLengths(c.joint, c.segment_count, carrier_length_mm,
                         what + " carrier " + std::to_string(a));
        } else {
            for (std::size_t i = 0; i < c.segment_count; ++i) {
                double const d = lengthMm(magnitude(c.link_end[i] - c.joint[i]));
                EXPECT_NEAR(d / carrier_length_mm, 1.0, 1e-9)
                    << what << " carrier " << a << " link " << i;
            }
        }
        if (c.carrier == Category::k_large) large_effector = c.joint[2];
    }

    for (std::optional<WeaponBoxPose> const& box : weaponBoxPoses(s, aim, now)) {
        if (!box.has_value()) continue;
        EXPECT_TRUE(finite(box->center)) << what;
        EXPECT_TRUE(std::isfinite(box->forward.x) && std::isfinite(box->forward.y) &&
                    std::isfinite(box->forward.z))
            << what;
    }

    bool const settled = slotSwitchProgress(s, now) >= 1.0;
    auto const current = static_cast<InventorySlot>(s.live.slots.current);
    if (settled && current == InventorySlot::k_arm) {
        ++checked.settled_arm;
        checked.reached_arm +=
            checkSettled(s, aim, 1.0, firingWeaponPose(s, aim, InventorySlot::k_arm),
                         s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                         arm.joint[2], what + " utility arm settled");
    }
    std::optional<InventorySlot> const large = largeSlot(s);
    if (settled && large.has_value() && current == *large) {
        ++checked.settled_large;
        ASSERT_TRUE(large_effector.has_value()) << what;
        checked.reached_large +=
            checkSettled(s, aim, -1.0, firingWeaponPose(s, aim, *large),
                         s.spawn.loadout.weapons[static_cast<std::size_t>(*large)], *large_effector,
                         what + " large arm settled");
    }
}

/// \brief Draws `slot`, sweeps the view pitch from -89 to +89 degrees over 2 s, then draws `back`.
void drawSweepAndStow(WorldState& world, GameMap const& map, InventorySlot slot, InventorySlot back,
                      Checked& checked, std::string const& what) {
    constexpr int k_sweep_ticks = 200;
    constexpr int k_settle_ticks = 100;
    for (int t = 0; t < k_settle_ticks + k_sweep_ticks + k_settle_ticks; ++t) {
        PlayerInputState in;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        int const sweep = std::clamp(t - k_settle_ticks, 0, k_sweep_ticks);
        double const pitch_deg = -89.0 + (178.0 * sweep / k_sweep_ticks);
        in.controls.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
        if (t == 0) in.intents.select_slot = static_cast<std::uint8_t>(slot);
        if (t == k_settle_ticks + k_sweep_ticks)
            in.intents.select_slot = static_cast<std::uint8_t>(back);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        PlayerState const* agent = agentIn(world);
        ASSERT_NE(agent, nullptr);
        checkFrame(*agent, world.tick, checked, what + " tick " + std::to_string(t));
        if (t == 1) EXPECT_EQ(agent->live.slots.current, static_cast<std::uint8_t>(slot)) << what;
    }
}

TEST(ArmLayoutSmokeTest, EverySuitDrawsSweepsAndStowsItsArmGunsWithTheClawsOnTheGrip) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::string const name(suit::name(suit));
        WorldState world;
        world.agents.push_back(armed(suit));
        Checked checked;
        drawSweepAndStow(world, map, InventorySlot::k_arm, InventorySlot::k_weapon_1, checked,
                         name + " arm slot");
        EXPECT_GT(checked.settled_arm, 0) << name;
        if (checked.reached_arm == 0) {
            std::printf("[measured] arm-layout-smoke %s arm slot: no settled frame reached\n",
                        name.c_str());
        }
        std::optional<InventorySlot> const large = largeSlot(armed(suit));
        if (suit::describe(suit).capacity.large > 0) {
            ASSERT_TRUE(large.has_value()) << name;
            drawSweepAndStow(world, map, *large, InventorySlot::k_weapon_1, checked,
                             name + " large slot");
            EXPECT_GT(checked.settled_large, 0) << name;
            if (checked.reached_large == 0) {
                std::printf("[measured] arm-layout-smoke %s large slot: no settled frame reached\n",
                            name.c_str());
            }
        }
    }
}

}  // namespace
}  // namespace unbound
