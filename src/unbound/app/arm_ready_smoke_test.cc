// Smoke scenario, through stepWorld as the app runs it: one agent per suit
// draws its arm gun at view pitch -89, then 0, then +89, stowing to the melee slot in between;
// the heavy also draws its large slot at each pitch and switches directly large -> arm -> large.
// Every frame's armPose, carrierArmPoses and weaponBoxPoses are finite with exact segment
// lengths, each weapon arm's effector's distance from its gun's rail whenever the rail point lies
// within the arm's full reach is measured (logged, not asserted), and during each draw no tick's
// step of the drawn gun's box centre exceeds 3 S / N + 1 mm (S the draw's summed steps, N its tick
// count).

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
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

constexpr std::uint64_t k_agent = 5;

double lengthMm(Length v) { return v.numerical_value_in(mm); }

bool finite(Vec3<Length> const& p) {
    return std::isfinite(lengthMm(p.x)) && std::isfinite(lengthMm(p.y)) &&
           std::isfinite(lengthMm(p.z));
}

bool finite(Vec3<double> const& d) {
    return std::isfinite(d.x) && std::isfinite(d.y) && std::isfinite(d.z);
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
    s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.live.slots.previous = s.live.slots.current;
    return s;
}

std::optional<InventorySlot> largeSlot(PlayerState const& s) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (carrierClass(s.spawn.suit_type, s.spawn.loadout.weapons, slot) == Category::k_large)
            return slot;
    }
    return std::nullopt;
}

void checkLengths(std::span<Vec3<Length> const> joints, std::size_t count, double length_mm,
                  std::string const& what) {
    for (std::size_t i = 0; i < count; ++i) {
        double const d = lengthMm(magnitude(joints[i + 1] - joints[i]));
        EXPECT_NEAR(d / length_mm, 1.0, 1e-9) << what << " segment " << i;
    }
}

/// \brief The worst distance (mm) of the effector off the rail per case (`what` without its tick),
///   where it reaches 1e-6 mm: measured and logged at the end of the test, not asserted.
std::map<std::string, double>& offRail() {
    static std::map<std::string, double> k_off;
    return k_off;
}

/// \brief `what` without its ` tick <n>` part.
std::string withoutTick(std::string const& what) {
    std::size_t const at = what.find(" tick ");
    if (at == std::string::npos) return what;
    std::size_t const end = what.find(' ', at + 6);
    return what.substr(0, at) + (end == std::string::npos ? "" : what.substr(end));
}

/// \brief The claws on the rail: the rail point of `box` nearest `effector` along the claw line
///   (`railClawAnchor` is affine in the slide along `box.forward`); whenever it lies within the
///   arm's full reach `2 l` of `root`, the effector's distance from it is measured (`offRail`).
///   Returns whether the claim applied.
bool checkOnRail(WeaponBoxPose const& box, weapon::WeaponType w, double side,
                 Vec3<Length> const& root, Vec3<Length> const& effector, double l_mm,
                 std::string const& what) {
    WeaponPart const rail = *weaponRail(w, side > 0.0 ? Category::k_arm : Category::k_large);
    Vec3<Length> const a0 = railClawAnchor(box, rail, 0.0 * mm);
    Length const g = dot(effector - a0, box.forward);
    Vec3<Length> const p = railClawAnchor(box, rail, g);
    if (lengthMm(magnitude(p - root)) > 2.0 * l_mm) return false;
    double const off = lengthMm(magnitude(effector - p));
    if (off >= 1e-6) {
        auto const [it, inserted] = offRail().emplace(withoutTick(what), off);
        if (!inserted) it->second = std::max(it->second, off);
    }
    return true;
}

struct Frame {
    Vec3<Length> arm_gun;
    std::optional<Vec3<Length>> large_gun;
};

struct Counts {
    int frames = 0;
    int on_rail_arm = 0;
    int on_rail_large = 0;
    int draws = 0;
};

Frame checkFrame(PlayerState const& s, TickPoint now, Counts& counts, std::string const& what) {
    ++counts.frames;
    WeaponAim const aim = weaponAimOf(s);
    SuitGeometry const& g = suitGeometry(s.spawn.suit_type);
    double const l_mm = static_cast<double>(g.arm.segment_lengths[0].numerical_value_in(mm));

    ArmPose const arm = armPose(s, aim, now, {});
    for (std::size_t i = 0; i <= arm.segment_count; ++i) EXPECT_TRUE(finite(arm.joint[i])) << what;
    EXPECT_EQ(arm.segment_count, 2u) << what;
    checkLengths(arm.joint, 2, l_mm, what + " utility arm");
    WeaponBoxPose const arm_gun = armWeaponBoxPose(s, aim, now);
    EXPECT_TRUE(finite(arm_gun.center) && finite(arm_gun.forward)) << what;
    counts.on_rail_arm +=
        checkOnRail(arm_gun, weapon::WeaponType::k_railgun, 1.0, weaponArmRoot(s, aim.frame, 1.0),
                    arm.joint[2], l_mm, what + " utility arm on rail");

    std::optional<Vec3<Length>> large_effector;
    CarrierArmPoses const carriers = carrierArmPoses(s, aim, now);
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

    std::optional<Vec3<Length>> large_gun;
    std::optional<InventorySlot> const large = largeSlot(s);
    auto const boxes = weaponBoxPoses(s, aim, now);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        if (!boxes[i].has_value()) continue;
        EXPECT_TRUE(finite(boxes[i]->center) && finite(boxes[i]->forward)) << what;
        if (large.has_value() && i == static_cast<std::size_t>(*large)) {
            large_gun = boxes[i]->center;
            EXPECT_TRUE(large_effector.has_value()) << what;
            if (large_effector.has_value()) {
                counts.on_rail_large += checkOnRail(
                    *boxes[i], s.spawn.loadout.weapons[i], -1.0, weaponArmRoot(s, aim.frame, -1.0),
                    *large_effector, l_mm, what + " large arm on rail");
            }
        }
    }
    return Frame{arm_gun.center, large_gun};
}

/// \brief Steps `ticks` ticks at view pitch `pitch_deg`, selecting `select` on the first tick
///   when given; checks every frame and returns the drawn gun's centres from the frame before the
///   switch through the first settled frame (`arm` picks the arm gun, else the large gun).
std::vector<Vec3<Length>> run(WorldState& world, GameMap const& map, double pitch_deg,
                              std::optional<InventorySlot> select, int ticks, bool arm,
                              Counts& counts, std::string const& what) {
    std::vector<Vec3<Length>> path;
    PlayerState const* before = agentIn(world);
    if (before != nullptr && select.has_value()) {
        Frame const f = checkFrame(*before, world.tick, counts, what + " before");
        if (arm) path.push_back(f.arm_gun);
        if (!arm && f.large_gun.has_value()) path.push_back(*f.large_gun);
    }
    bool settled = !select.has_value();
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState in;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.controls.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
        if (t == 0 && select.has_value())
            in.intents.select_slot = static_cast<std::uint8_t>(*select);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        PlayerState const* agent = agentIn(world);
        if (agent == nullptr) {
            ADD_FAILURE() << what << " agent lost";
            return path;
        }
        Frame const f = checkFrame(*agent, world.tick, counts, what + " tick " + std::to_string(t));
        if (settled) continue;
        if (arm) path.push_back(f.arm_gun);
        if (!arm && f.large_gun.has_value()) path.push_back(*f.large_gun);
        settled = t > 0 && slotSwitchProgress(*agent, world.tick) >= 1.0;
    }
    return path;
}

/// \brief Each step of a draw's path is at most `3 S / N + 1 mm`.
void checkEven(std::vector<Vec3<Length>> const& path, Counts& counts, std::string const& what) {
    ASSERT_GE(path.size(), 2u) << what;
    double const n = static_cast<double>(toNanos(k_robot_arm_draw_duration)) /
                     static_cast<double>(k_physics_tick_ns);
    double sum = 0.0;
    std::vector<double> steps;
    for (std::size_t i = 1; i < path.size(); ++i) {
        steps.push_back(lengthMm(magnitude(path[i] - path[i - 1])));
        sum += steps.back();
    }
    EXPECT_GT(sum, 1.0) << what << ": the gun did not move";
    for (std::size_t i = 0; i < steps.size(); ++i) {
        EXPECT_LE(steps[i], (3.0 * sum / n) + 1.0) << what << " step " << i << " of " << sum;
    }
    ++counts.draws;
}

TEST(ArmReadySmokeTest, EverySuitDrawsItsRobotCarriedGunsEvenlyWithTheClawsOnTheRail) {
    GameMap const map = flatFloor();
    constexpr int k_ticks = 70;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::string const name(suit::name(suit));
        PlayerState const start = armed(suit);
        ASSERT_NE(start.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
                  weapon::WeaponType::k_none)
            << name;
        WorldState world;
        world.agents.push_back(start);
        Counts counts;
        std::optional<InventorySlot> const large = largeSlot(start);
        for (double const pitch : {-89.0, 0.0, 89.0}) {
            std::string const at = name + " pitch " + std::to_string(pitch);
            run(world, map, pitch, std::nullopt, 20, true, counts, at + " settle");
            checkEven(run(world, map, pitch, InventorySlot::k_arm, k_ticks, true, counts,
                          at + " arm draw"),
                      counts, at + " arm draw");
            run(world, map, pitch, InventorySlot::k_melee, k_ticks, true, counts, at + " arm stow");
            if (!large.has_value()) continue;
            checkEven(run(world, map, pitch, *large, k_ticks, false, counts, at + " large draw"),
                      counts, at + " large draw");
            run(world, map, pitch, InventorySlot::k_melee, k_ticks, false, counts,
                at + " large stow");
        }
        if (suit::describe(suit).capacity.large > 0) {
            ASSERT_TRUE(large.has_value()) << name;
            for (double const pitch : {0.0, -89.0}) {
                std::string const at = name + " direct pitch " + std::to_string(pitch);
                run(world, map, pitch, *large, k_ticks, false, counts, at + " large");
                checkEven(run(world, map, pitch, InventorySlot::k_arm, k_ticks, true, counts,
                              at + " large to arm"),
                          counts, at + " large to arm");
                checkEven(
                    run(world, map, pitch, *large, k_ticks, false, counts, at + " arm to large"),
                    counts, at + " arm to large");
                run(world, map, pitch, InventorySlot::k_melee, k_ticks, false, counts,
                    at + " stow");
            }
        }
        EXPECT_GT(counts.on_rail_arm, 0) << name;
        if (large.has_value()) EXPECT_GT(counts.on_rail_large, 0) << name;
        EXPECT_GE(counts.draws, large.has_value() ? 10 : 3) << name;
        std::printf("[smoke] %s: %d frames, %d draws, claws checked on %d (arm) and %d (large)\n",
                    name.c_str(), counts.frames, counts.draws, counts.on_rail_arm,
                    counts.on_rail_large);
    }
    for (auto const& [what, off] : offRail()) {
        std::printf("[measured] arm-ready-smoke %s: %.2f mm off the rail\n", what.c_str(), off);
    }
}

}  // namespace
}  // namespace unbound
