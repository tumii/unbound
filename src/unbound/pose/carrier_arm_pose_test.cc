// PLAN-weapon-carrier-arms: carrierArmPoses (count, order, roots, segment lengths, targets on the
// drawn boxes at rest, mid-switch and firing, the fold of an empty carrier, determinism), the
// reach criterion over each carrier's reach set, and the stepWorld smoke of a medium's
// default loadout (grenade throw from throwOrigin, the medium pair handing the drawn disc launcher
// over and folding).

#include "src/unbound/pose/carrier_arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/body_pose.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "src/unbound/pose/weapon_progress.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Category, 4> k_carried = {Category::k_side_arm, Category::k_small,
                                               Category::k_medium, Category::k_large};
constexpr std::array<InventorySlot, 4> k_positions = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};

double lengthMm(Length v) { return v.numerical_value_in(mm); }

// --- state helpers ---

PlayerState stateWith(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current,
                      double yaw_deg, double pitch_deg) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons = weapons;
    state.slots.current = static_cast<std::uint8_t>(current);
    state.slots.previous = state.slots.current;
    state.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    state.look.view_yaw = yawToQuantum(yaw_deg * std::numbers::pi / 180.0);
    state.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return state;
}

WeaponAim aimOf(PlayerState const& state, double yaw_deg, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                                                 pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

CarrierArmGeometry const& carrierGeometry(suit::SuitType suit, Category carrier) {
    CarrierArms const& arms = suitGeometry(suit).carriers;
    if (carrier == Category::k_small) return arms.small_pair;
    if (carrier == Category::k_medium) return arms.medium_pair;
    return arms.large_arm;
}

// The documented order of present arms: small left, small right, medium left, medium right, large.
struct Expected {
    Category carrier;
    BodySide side;
};

std::vector<Expected> expectedArms(suit::SuitType suit) {
    std::vector<Expected> arms;
    for (Category const c : {Category::k_small, Category::k_medium}) {
        if (carrierGeometry(suit, c).segment_count == 0) continue;
        arms.push_back({c, BodySide::k_left});
        arms.push_back({c, BodySide::k_right});
    }
    if (carrierGeometry(suit, Category::k_large).segment_count > 0) {
        arms.push_back({Category::k_large, BodySide::k_left});
    }
    return arms;
}

FrameOffsetMm rootOffset(suit::SuitType suit, Category carrier, BodySide side) {
    FrameOffsetMm const root = carrierGeometry(suit, carrier).root;
    return carrier != Category::k_large && side == BodySide::k_left ? mirroredAcrossRight(root)
                                                                    : root;
}

// The documented attach point of `arm` on `box`: the large arm on the rear-bottom edge centre; a
// pair's left member on the rear (bottom) face centre, its right member on the muzzle face centre.
Vec3<Length> attachPoint(WeaponBoxPose const& box, CarrierArmPose const& arm) {
    Vec3<Length> const e = box.half_extents;
    if (arm.carrier == Category::k_large) return box.center - box.forward * e.z - box.up * e.y;
    return arm.side == BodySide::k_right ? box.center + box.forward * e.z
                                         : box.center - box.forward * e.z;
}

// The drawn box of the first numbered slot `arm`'s carrier holds, and that slot.
std::optional<std::pair<WeaponBoxPose, InventorySlot>> carriedBoxOf(PlayerState const& state,
                                                                    WeaponAim const& aim,
                                                                    CarrierArmPose const& arm) {
    auto const boxes = weaponBoxPoses(state, aim, k_now);
    for (InventorySlot const slot : k_positions) {
        if (carrierClass(state.suit_type, state.loadout.weapons, slot) != arm.carrier) continue;
        std::optional<WeaponBoxPose> const& box = boxes[static_cast<std::size_t>(slot)];
        if (!box.has_value()) continue;
        return std::pair{*box, slot};
    }
    return std::nullopt;
}

// Whether a pair has handed its weapon over: the carried slot is current and the switch done.
bool handedOver(PlayerState const& state, CarrierArmPose const& arm, InventorySlot slot) {
    return arm.carrier != Category::k_large &&
           static_cast<std::uint8_t>(slot) == state.slots.current &&
           slotSwitchProgress(state, k_now) >= 1.0;
}

// The documented target of `arm` in `state`: the attach point on the drawn box of the first
// numbered slot its carrier holds, unless a pair has handed that weapon over; else the fold
// target.
Vec3<Length> documentedTarget(PlayerState const& state, WeaponAim const& aim,
                              CarrierArmPose const& arm, bool* holds = nullptr) {
    auto const carried = carriedBoxOf(state, aim, arm);
    if (carried.has_value() && !handedOver(state, arm, carried->second)) {
        if (holds != nullptr) *holds = true;
        return attachPoint(carried->first, arm);
    }
    if (holds != nullptr) *holds = false;
    detail::HeadingBasis const h = detail::headingBasis(aim.frame);
    CarrierArmGeometry const& g = carrierGeometry(state.suit_type, arm.carrier);
    Length const l = MilliMeterF64{g.segment_length};
    if (arm.carrier == Category::k_large) return arm.joint[0] - h.horizontal * l;
    // The folded pair's effector: `joint[0] + c*h.right*r - h.horizontal*sqrt(L^2 - r^2) +
    // world_up*v`, `v = -/+ backpack_half.up*2/3` for the small/medium pair.
    double const c = arm.side == BodySide::k_right ? 1.0 : -1.0;
    double const r = static_cast<double>(g.segment_radius.numerical_value_in(mm));
    double const l_mm = static_cast<double>(g.segment_length.numerical_value_in(mm));
    MilliMeterI32 const q = suitGeometry(state.suit_type).body_proportions.backpack_half.up * 2 / 3;
    double const v = static_cast<double>(q.numerical_value_in(mm)) *
                     (arm.carrier == Category::k_small ? -1.0 : 1.0);
    return arm.joint[0] + h.right * (c * r * mm) -
           h.horizontal * (std::sqrt(l_mm * l_mm - r * r) * mm) +
           Vec3<double>{0.0, 0.0, 1.0} * (v * mm);
}

Length reachOf(suit::SuitType suit, Category carrier) {
    CarrierArmGeometry const& g = carrierGeometry(suit, carrier);
    return MilliMeterF64{g.segment_length} * static_cast<double>(g.segment_count);
}

Length effectorTolerance(Category carrier) {
    // Both solves put the effector on a target within reach to 1e-6 mm (header \detail); the
    // large arm keeps criterion 2's 0.01 mm.
    return carrier == Category::k_large ? Length{0.01 * mm} : Length{1e-6 * mm};
}

// Asserts every documented structural fact of `poses` for `state`/`aim`, and that each effector
// is on its target when that target lies within 9/10 of the chain's reach of the root.
void expectDocumentedArms(PlayerState const& state, WeaponAim const& aim,
                          CarrierArmPoses const& poses) {
    std::vector<Expected> const expected = expectedArms(state.suit_type);
    ASSERT_EQ(poses.count, expected.size());
    detail::HeadingBasis const h = detail::headingBasis(aim.frame);
    for (std::size_t i = 0; i < poses.count; ++i) {
        CarrierArmPose const& arm = poses.arms[i];
        CarrierArmGeometry const& g = carrierGeometry(state.suit_type, expected[i].carrier);
        SCOPED_TRACE("arm " + std::to_string(i));
        EXPECT_EQ(arm.carrier, expected[i].carrier);
        EXPECT_EQ(arm.side, expected[i].side);
        EXPECT_EQ(arm.segment_count, g.segment_count);
        EXPECT_QUANTITY_NEAR(arm.segment_radius, MilliMeterF64{g.segment_radius}, 1e-9 * mm);
        Vec3<Length> const root =
            detail::bodyPoint(state, h, rootOffset(state.suit_type, arm.carrier, arm.side));
        EXPECT_LT(lengthMm(magnitude(arm.joint[0] - root)), 1e-6);
        double const l = static_cast<double>(g.segment_length.numerical_value_in(mm));
        for (std::size_t j = 1; j <= arm.segment_count; ++j) {
            EXPECT_NEAR(lengthMm(magnitude(arm.joint[j] - arm.joint[j - 1])), l, l * 1e-6) << j;
        }
        for (std::size_t j = arm.segment_count + 1; j < arm.joint.size(); ++j) {
            EXPECT_EQ(lengthMm(magnitude(arm.joint[j])), 0.0) << j;
        }
        Vec3<Length> const target = documentedTarget(state, aim, arm);
        if (magnitude(target - arm.joint[0]) <= reachOf(state.suit_type, arm.carrier) * 0.9) {
            EXPECT_LE(lengthMm(magnitude(arm.joint[arm.segment_count] - target)),
                      lengthMm(effectorTolerance(arm.carrier)));
        }
    }
}

// --- structure ---

TEST(CarrierArmPosesTest, CountOrderSidesRootsAndSegmentsFollowTheSuitsCarriers) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {-45.0, 0.0, 45.0}) {
            for (double const yaw : {0.0, 90.0}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " yaw " + std::to_string(yaw) +
                             " pitch " + std::to_string(pitch));
                PlayerState const state = stateWith(suit, defaultLoadout(suit).weapons,
                                                    InventorySlot::k_melee, yaw, pitch);
                WeaponAim const aim = aimOf(state, yaw, pitch);
                expectDocumentedArms(state, aim, carrierArmPoses(state, aim, k_now));
            }
        }
    }
    EXPECT_EQ(expectedArms(suit::SuitType::k_light).size(), 2u);
    EXPECT_EQ(expectedArms(suit::SuitType::k_medium).size(), 4u);
    EXPECT_EQ(expectedArms(suit::SuitType::k_heavy).size(), 5u);
}

TEST(CarrierArmPosesTest, EffectorsSitOnTheDrawnBoxAtRestAndMidSwitchAndPairsHandOverWhenSettled) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (InventorySlot const slot : k_positions) {
            Category const c = carrierClass(suit, weapons, slot);
            if (c != Category::k_small && c != Category::k_medium && c != Category::k_large) {
                continue;
            }
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                // At rest (the melee slot drawn), mid-switch to the slot, and settled on it.
                for (int phase = 0; phase < 3; ++phase) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                                 std::to_string(static_cast<int>(slot)) + " pitch " +
                                 std::to_string(pitch) + " phase " + std::to_string(phase));
                    PlayerState state = stateWith(
                        suit, weapons, phase == 0 ? InventorySlot::k_melee : slot, 20.0, pitch);
                    if (phase == 1) {
                        state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_melee);
                        state.slots.switched_at =
                            k_now - toNanos(suit::describe(suit).slot_switch_duration) / 2 * ns;
                        double const t = slotSwitchProgress(state, k_now);
                        ASSERT_GT(t, 0.0);
                        ASSERT_LT(t, 1.0);
                    }
                    WeaponAim const aim = aimOf(state, 20.0, pitch);
                    CarrierArmPoses const poses = carrierArmPoses(state, aim, k_now);
                    expectDocumentedArms(state, aim, poses);
                    bool any_holding = false;
                    for (std::size_t i = 0; i < poses.count; ++i) {
                        if (poses.arms[i].carrier != c) continue;
                        bool holds = false;
                        (void)documentedTarget(state, aim, poses.arms[i], &holds);
                        any_holding = any_holding || holds;
                    }
                    // Settled on a small or medium weapon, its pair has handed it over (folds);
                    // the large arm keeps holding.
                    bool const handed_over = phase == 2 && c != Category::k_large;
                    EXPECT_EQ(any_holding, !handed_over);
                }
            }
        }
    }
}

TEST(CarrierArmPosesTest, AnEmptyCarrierFoldsOntoItsFoldTarget) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons weapons{};
        weapons.fill(weapon::WeaponType::k_none);
        weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
        for (double const pitch : {-45.0, 0.0, 45.0}) {
            PlayerState const state =
                stateWith(suit, weapons, InventorySlot::k_melee, -70.0, pitch);
            WeaponAim const aim = aimOf(state, -70.0, pitch);
            CarrierArmPoses const poses = carrierArmPoses(state, aim, k_now);
            ASSERT_EQ(poses.count, expectedArms(suit).size());
            for (std::size_t i = 0; i < poses.count; ++i) {
                CarrierArmPose const& arm = poses.arms[i];
                bool holds = true;
                Vec3<Length> const fold = documentedTarget(state, aim, arm, &holds);
                ASSERT_FALSE(holds);
                ASSERT_LT(magnitude(fold - arm.joint[0]), reachOf(suit, arm.carrier) * 0.9);
                EXPECT_LE(lengthMm(magnitude(arm.joint[arm.segment_count] - fold)),
                          lengthMm(effectorTolerance(arm.carrier)))
                    << suit::name(suit) << " arm " << i << " pitch " << pitch;
            }
        }
    }
}

TEST(CarrierArmPosesTest, TwoCallsGiveIdenticalBits) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state =
            stateWith(suit, defaultLoadout(suit).weapons, InventorySlot::k_weapon_2, 33.0, -12.0);
        state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        state.slots.switched_at = k_now - 40'000'000 * ns;
        WeaponAim const aim = aimOf(state, 33.0, -12.0);
        CarrierArmPoses const a = carrierArmPoses(state, aim, k_now);
        CarrierArmPoses const b = carrierArmPoses(state, aim, k_now);
        ASSERT_EQ(a.count, b.count);
        for (std::size_t i = 0; i < a.count; ++i) {
            EXPECT_EQ(a.arms[i].carrier, b.arms[i].carrier);
            EXPECT_EQ(a.arms[i].side, b.arms[i].side);
            EXPECT_EQ(a.arms[i].segment_count, b.arms[i].segment_count);
            EXPECT_EQ(lengthMm(a.arms[i].segment_radius), lengthMm(b.arms[i].segment_radius));
            for (std::size_t j = 0; j < a.arms[i].joint.size(); ++j) {
                EXPECT_EQ(lengthMm(a.arms[i].joint[j].x), lengthMm(b.arms[i].joint[j].x));
                EXPECT_EQ(lengthMm(a.arms[i].joint[j].y), lengthMm(b.arms[i].joint[j].y));
                EXPECT_EQ(lengthMm(a.arms[i].joint[j].z), lengthMm(b.arms[i].joint[j].z));
            }
        }
    }
}

// --- reach (acceptance criterion 2) ---

int capacityOf(suit::SuitType suit, Category c) {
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

weapon::WeaponType firstOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::category(w) == c) return w;
    }
    return weapon::WeaponType::k_none;
}

// `w` placed so that `carrierClass` gives it `carrier`: the carriers of `w`'s own class up to
// below `carrier` are taken by fillers in lower positions.
std::pair<SlotWeapons, InventorySlot> placedOn(suit::SuitType suit, weapon::WeaponType w,
                                               Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < capacityOf(suit, static_cast<Category>(c)); ++n) {
            weapons[position++] = firstOf(static_cast<Category>(c));
        }
    }
    weapons[position] = w;
    return {weapons, static_cast<InventorySlot>(position)};
}

// The reach set of `carrier` (orchestrator decision D4, 2026-09-28): the weapons of its own class
// and of the class directly below.
bool inReachSet(Category own, Category carrier) {
    return own == carrier || static_cast<int>(own) + 1 == static_cast<int>(carrier);
}

TEST(CarrierArmReachTest, EveryAttachPointOfEveryWeaponInTheReachSetIsWithinNineTenthsOfTheChain) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : {Category::k_small, Category::k_medium, Category::k_large}) {
            if (capacityOf(suit, carrier) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                bool const carried = own == Category::k_side_arm || own == Category::k_small ||
                                     own == Category::k_medium || own == Category::k_large;
                if (!carried || !inReachSet(own, carrier)) continue;
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                ASSERT_EQ(carrierClass(suit, weapons, slot), carrier)
                    << suit::name(suit) << " " << weapon::name(w);
                // At rest (melee drawn, pitch 0) and firing at -45..+45 in 5 degree steps.
                std::vector<std::pair<InventorySlot, double>> cases = {
                    {InventorySlot::k_melee, 0.0}};
                for (int p = -45; p <= 45; p += 5) cases.push_back({slot, static_cast<double>(p)});
                for (auto const& [current, pitch] : cases) {
                    PlayerState const state = stateWith(suit, weapons, current, 0.0, pitch);
                    WeaponAim const aim = aimOf(state, 0.0, pitch);
                    CarrierArmPoses const poses = carrierArmPoses(state, aim, k_now);
                    for (std::size_t a = 0; a < poses.count; ++a) {
                        CarrierArmPose const& arm = poses.arms[a];
                        if (arm.carrier != carrier) continue;
                        // The reach is measured on the drawn box even where a pair has handed
                        // the weapon over (the switch blend's end point).
                        auto const carried = carriedBoxOf(state, aim, arm);
                        ASSERT_TRUE(carried.has_value());
                        Vec3<Length> const target = attachPoint(carried->first, arm);
                        Length const distance = magnitude(target - arm.joint[0]);
                        EXPECT_LE(lengthMm(distance), lengthMm(reachOf(suit, carrier) * 0.9))
                            << suit::name(suit) << " " << weapon::name(w) << " arm " << a
                            << (current == InventorySlot::k_melee ? " at rest" : " firing")
                            << " pitch " << pitch;
                        Vec3<Length> const documented = documentedTarget(state, aim, arm);
                        EXPECT_LE(lengthMm(magnitude(arm.joint[arm.segment_count] - documented)),
                                  lengthMm(effectorTolerance(carrier)))
                            << suit::name(suit) << " " << weapon::name(w) << " arm " << a
                            << (current == InventorySlot::k_melee ? " at rest" : " firing")
                            << " pitch " << pitch;
                    }
                }
            }
        }
    }
}

// --- smoke ---

constexpr std::uint64_t k_agent = 5;

PlayerState const* agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.agent_id == k_agent) return &a;
    }
    return nullptr;
}

WorldState mediumWorld() {
    PlayerState agent;
    agent.agent_id = k_agent;
    agent.suit_type = suit::SuitType::k_medium;
    agent.vitals.energy = suit::describe(agent.suit_type).energy;
    agent.vitals.armor = suit::describe(agent.suit_type).armor;
    agent.body.grounded = true;
    agent.arm.item = ArmItem::k_grenade;
    agent.arm.items_ready = armCapacity(agent.suit_type, ArmItem::k_grenade);
    agent.loadout.weapons = defaultLoadout(suit::SuitType::k_medium).weapons;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        agent.slots.magazine_rounds[i] = magazineRounds(agent.loadout.weapons[i]);
    }
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    agent.slots.previous = agent.slots.current;
    WorldState world;
    world.agents.push_back(agent);
    return world;
}

TEST(CarrierArmsSmokeTest, AMediumThrowsFromThrowOriginAndItsMediumPairHandsTheDiscLauncherOver) {
    GameMap const map = flatFloor();
    WorldState world = mediumWorld();
    ASSERT_EQ(world.agents[0].loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_chaingun_s);
    ASSERT_EQ(world.agents[0].loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_disc_launcher_m);

    // Throw a grenade at level aim: hold the arm key past the spin-up, then release.
    std::int64_t const spinup_ticks =
        (k_arm_spinup_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    PlayerInputState in;
    in.controls.view_pitch = pitchToQuantum(0.0);
    bool thrown = false;
    for (std::int64_t t = 0; t < spinup_ticks + 200 && !thrown; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.intents.throw_held = t < spinup_ticks + 5;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        PlayerState const* author = agentIn(world);
        ASSERT_NE(author, nullptr);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_agent || r.action.kind != ActionKind::k_arm_throw) continue;
            FireEvent const* fire = nullptr;
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) fire = &f;
            }
            ASSERT_NE(fire, nullptr);
            thrown = true;
            Vec3<Length> const origin = throwOrigin(*author, weaponAimOf(*author).frame);
            // throwLaunchBasis rounds throwOrigin to whole mm.
            Vec3<Length> const spawn{fire->position.x, fire->position.y, fire->position.z};
            EXPECT_LE(lengthMm(magnitude(spawn - origin)), std::sqrt(3.0) * 0.5 + 1e-9);
        }
    }
    ASSERT_TRUE(thrown);

    // Switch to position 3 and wait out the switch.
    auto const position_3 = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    in = PlayerInputState{};
    in.intents.select_slot = position_3;
    int const switch_ticks = static_cast<int>(
        toNanos(suit::describe(suit::SuitType::k_medium).slot_switch_duration) / k_physics_tick_ns);
    for (int t = 0; t < switch_ticks + 60; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        in.intents.select_slot.reset();
    }
    PlayerState const* agent = agentIn(world);
    ASSERT_NE(agent, nullptr);
    ASSERT_EQ(agent->slots.current, position_3);
    ASSERT_EQ(slotSwitchProgress(*agent, world.tick), 1.0);

    WeaponAim const aim = weaponAimOf(*agent);
    auto const boxes = weaponBoxPoses(*agent, aim, world.tick);
    std::optional<WeaponBoxPose> const& disc =
        boxes[static_cast<std::size_t>(InventorySlot::k_weapon_3)];
    std::optional<WeaponBoxPose> const& chaingun =
        boxes[static_cast<std::size_t>(InventorySlot::k_weapon_2)];
    ASSERT_TRUE(disc.has_value());
    ASSERT_TRUE(chaingun.has_value());
    WeaponBoxPose const chaingun_rest =
        idleWeaponPose(*agent, aim, world.tick, InventorySlot::k_weapon_2);

    CarrierArmPoses const poses = carrierArmPoses(*agent, aim, world.tick);
    ASSERT_EQ(poses.count, 4u);
    for (std::size_t i = 0; i < poses.count; ++i) {
        CarrierArmPose const& arm = poses.arms[i];
        if (arm.carrier == Category::k_medium) {
            // The disc launcher is drawn and the switch is done: the medium pair has handed it
            // over and folds against the pack.
            bool holds = true;
            Vec3<Length> const fold = documentedTarget(*agent, aim, arm, &holds);
            EXPECT_FALSE(holds) << "arm " << i;
            EXPECT_LE(lengthMm(magnitude(arm.joint[arm.segment_count] - fold)),
                      lengthMm(Length{k_arm_chain_target_tolerance_mm}))
                << "arm " << i;
            continue;
        }
        // The small pair holds the resting chaingun at its bottom (left member) and muzzle end
        // (right member).
        Vec3<Length> const end = attachPoint(chaingun_rest, arm);
        EXPECT_LE(lengthMm(magnitude(arm.joint[arm.segment_count] - end)),
                  lengthMm(Length{k_arm_chain_target_tolerance_mm}))
            << "arm " << i;
        double const s = arm.side == BodySide::k_right ? 1.0 : -1.0;
        EXPECT_NEAR(lengthMm(dot(arm.joint[arm.segment_count] - chaingun_rest.center,
                                 chaingun_rest.forward)) *
                        s,
                    lengthMm(chaingun_rest.half_extents.z),
                    k_arm_chain_target_tolerance_mm.numerical_value_in(mm))
            << "arm " << i;
    }
    // The chaingun is at rest: its drawn box is its rest box.
    EXPECT_LT(lengthMm(magnitude(chaingun->center - chaingun_rest.center)), 1e-6);
}

// --- hand-over ---

// A pair follows its weapon into a switch, folds once the switch is done, and takes it back from
// the first tick of a switch away; the large arm never lets go.
TEST(CarrierArmHandOverTest, PairsFoldWhenSettledAndHoldMidSwitchBothWays) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (InventorySlot const slot : k_positions) {
            Category const c = carrierClass(suit, weapons, slot);
            if (c != Category::k_small && c != Category::k_medium && c != Category::k_large) {
                continue;
            }
            std::int64_t const duration = toNanos(suit::describe(suit).slot_switch_duration);
            struct Phase {
                char const* name;
                InventorySlot current;
                InventorySlot previous;
                std::int64_t elapsed_ns;
                bool pair_holds;
            };
            std::array<Phase, 5> const phases = {{
                {"into, first tick", slot, InventorySlot::k_melee, 0, true},
                {"into, mid", slot, InventorySlot::k_melee, duration / 2, true},
                {"settled", slot, slot, duration, false},
                {"away, first tick", InventorySlot::k_melee, slot, 0, true},
                {"away, mid", InventorySlot::k_melee, slot, duration / 2, true},
            }};
            for (Phase const& phase : phases) {
                PlayerState state = stateWith(suit, weapons, phase.current, 10.0, 0.0);
                state.slots.previous = static_cast<std::uint8_t>(phase.previous);
                state.slots.switched_at = k_now - phase.elapsed_ns * ns;
                WeaponAim const aim = aimOf(state, 10.0, 0.0);
                CarrierArmPoses const poses = carrierArmPoses(state, aim, k_now);
                auto const boxes = weaponBoxPoses(state, aim, k_now);
                ASSERT_TRUE(boxes[static_cast<std::size_t>(slot)].has_value());
                WeaponBoxPose const& box = *boxes[static_cast<std::size_t>(slot)];
                for (std::size_t i = 0; i < poses.count; ++i) {
                    CarrierArmPose const& arm = poses.arms[i];
                    if (arm.carrier != c) continue;
                    bool const holds = c == Category::k_large || phase.pair_holds;
                    Vec3<Length> const effector = arm.joint[arm.segment_count];
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " + phase.name + " arm " +
                                 std::to_string(i));
                    if (holds) {
                        if (magnitude(attachPoint(box, arm) - arm.joint[0]) <=
                            reachOf(suit, c) * 0.9) {
                            EXPECT_LE(lengthMm(magnitude(effector - attachPoint(box, arm))),
                                      lengthMm(effectorTolerance(c)));
                        }
                    } else {
                        bool attached = true;
                        Vec3<Length> const fold = documentedTarget(state, aim, arm, &attached);
                        EXPECT_FALSE(attached);
                        EXPECT_LE(lengthMm(magnitude(effector - fold)), 1e-6);
                    }
                }
            }
        }
    }
}

// --- pair clearance and the pack bottom ---

// How deep (mm) `p` lies strictly inside `part` (<= 0 outside or on it).
double depthIn(BodyPartPose const& part, Vec3<Length> const& p) {
    double const r = lengthMm(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return r - lengthMm(magnitude(p - part.a));
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            Vec3<Length> const ab = part.b - part.a;
            double const len2 = lengthMm(magnitude(ab)) * lengthMm(magnitude(ab));
            double const t =
                len2 > 0.0 ? std::clamp(lengthMm(dot(p - part.a, normalized(ab))) / std::sqrt(len2),
                                        0.0, 1.0)
                           : 0.0;
            return r - lengthMm(magnitude(p - (part.a + ab * t)));
        }
        case BodyPartShape::k_box: {
            Vec3<Length> const rel = p - part.box.center;
            return std::min(
                {lengthMm(part.box.half_extents.x) - std::abs(lengthMm(dot(rel, part.box.right))),
                 lengthMm(part.box.half_extents.y) - std::abs(lengthMm(dot(rel, part.box.up))),
                 lengthMm(part.box.half_extents.z) -
                     std::abs(lengthMm(dot(rel, part.box.forward)))});
        }
    }
    return 0.0;
}

// The deepest point of any pair member's segment axes inside the chest, abdomen or backpack.
double deepestPairInTorso(PlayerState const& state, WeaponAim const& aim,
                          CarrierArmPoses const& poses, std::string* where) {
    BodyPartPoses const body = bodyPartPoses(state, aim.frame);
    double deepest = 0.0;
    for (std::size_t i = 0; i < poses.count; ++i) {
        CarrierArmPose const& arm = poses.arms[i];
        if (arm.carrier == Category::k_large) continue;
        for (std::size_t j = 0; j < arm.segment_count; ++j) {
            for (int k = 0; k <= 40; ++k) {
                Vec3<Length> const p =
                    arm.joint[j] + (arm.joint[j + 1] - arm.joint[j]) * (k / 40.0);
                for (std::size_t b = 0; b < body.count; ++b) {
                    BodyPartKind const kind = body.parts[b].kind;
                    if (kind != BodyPartKind::k_chest && kind != BodyPartKind::k_abdomen &&
                        kind != BodyPartKind::k_backpack) {
                        continue;
                    }
                    double const d = depthIn(body.parts[b], p);
                    if (d > deepest) {
                        deepest = d;
                        *where = "arm " + std::to_string(i) + " segment " + std::to_string(j) +
                                 " into part kind " + std::to_string(static_cast<int>(kind));
                    }
                }
            }
        }
    }
    return deepest;
}

TEST(CarrierArmClearanceTest, NoPairSegmentEntersTheTorsoAtRestFoldedOrWithItsWeaponDrawn) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : {Category::k_small, Category::k_medium}) {
            if (capacityOf(suit, carrier) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (!inReachSet(own, carrier)) continue;
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                SlotWeapons empty{};
                empty.fill(weapon::WeaponType::k_none);
                empty[static_cast<std::size_t>(InventorySlot::k_melee)] =
                    weapon::WeaponType::k_melee;
                for (int pitch = -45; pitch <= 45; pitch += 5) {
                    struct Case {
                        char const* name;
                        SlotWeapons const* loadout;
                        InventorySlot current;
                    };
                    for (Case const& c : {Case{"at rest", &weapons, InventorySlot::k_melee},
                                          Case{"drawn", &weapons, slot},
                                          Case{"empty", &empty, InventorySlot::k_melee}}) {
                        PlayerState const state =
                            stateWith(suit, *c.loadout, c.current, 0.0, pitch);
                        ASSERT_EQ(slotSwitchProgress(state, k_now), 1.0);
                        WeaponAim const aim = aimOf(state, 0.0, pitch);
                        std::string where;
                        double const d = deepestPairInTorso(
                            state, aim, carrierArmPoses(state, aim, k_now), &where);
                        EXPECT_LE(d, 1e-6) << suit::name(suit) << " " << weapon::name(w) << " "
                                           << c.name << " pitch " << pitch << ": " << where;
                    }
                }
            }
        }
    }
}

TEST(CarrierArmClearanceTest, NoRestingPairJointIsBelowTheBackpackBottom) {
    for (suit::SuitType const suit : k_suits) {
        Length const bottom_up =
            MilliMeterF64{bodyLandmarks(suitGeometry(suit).body_proportions).backpack_bottom};
        for (Category const carrier : {Category::k_small, Category::k_medium}) {
            if (capacityOf(suit, carrier) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (!inReachSet(own, carrier)) continue;
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                (void)slot;
                for (int pitch = -45; pitch <= 45; pitch += 15) {
                    PlayerState const state =
                        stateWith(suit, weapons, InventorySlot::k_melee, 40.0, pitch);
                    WeaponAim const aim = aimOf(state, 40.0, pitch);
                    CarrierArmPoses const poses = carrierArmPoses(state, aim, k_now);
                    Length const bottom_z = MilliMeterF64{state.body.position.z} + bottom_up;
                    for (std::size_t a = 0; a < poses.count; ++a) {
                        CarrierArmPose const& arm = poses.arms[a];
                        if (arm.carrier == Category::k_large) continue;
                        for (std::size_t j = 0; j <= arm.segment_count; ++j) {
                            EXPECT_GE(lengthMm(arm.joint[j].z - bottom_z), -1e-6)
                                << suit::name(suit) << " " << weapon::name(w) << " arm " << a
                                << " joint " << j << " pitch " << pitch;
                        }
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
