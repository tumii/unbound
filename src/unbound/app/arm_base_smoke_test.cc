// Smoke scenario, through stepWorld as the app runs it, with the body moved by bodyMotionTarget:
// one agent per suit draws its arm gun (the railgun in the arm slot), looks from -60 to +60
// degrees over 2 s, stows, then looks to -89 and to +89; the heavy also does this with its large
// slot. Every frame's armPose, carrierArmPoses and weaponBoxPoses are finite with exact segment
// lengths; on every settled in-band frame no sample of the drawn gun lies inside the posed drawn
// body; a weapon-arm sample within r of it (the mount region excepted) is measured and logged, not
// asserted; at every frame no
// robot-carried gun sample lies inside the helmet or the jaw and the view ray clears the weapon
// arms and their guns (arm_layout.hpp: the model equals the runtime, and the firing, hang and
// ready promises).

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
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

// The surface samples of a posed gun part, as arm_layout.hpp samples them: a box on a 5 x 5 grid
// on each face, a cylinder or frustum on 16 around x 9 along its mantle plus each cap's centre.
void samplePart(WeaponPartPose const& part, std::vector<Vec3<Length>>& out) {
    WeaponBoxPose const& b = part.pose;
    if (part.shape == WeaponPartShape::k_box) {
        for (int axis = 0; axis < 3; ++axis) {
            for (double const sign : {-1.0, 1.0}) {
                for (int i = 0; i <= 4; ++i) {
                    for (int j = 0; j <= 4; ++j) {
                        double const u = -1.0 + (i / 2.0);
                        double const v = -1.0 + (j / 2.0);
                        std::array<double, 3> c{};
                        c[static_cast<std::size_t>(axis)] = sign;
                        c[static_cast<std::size_t>((axis + 1) % 3)] = u;
                        c[static_cast<std::size_t>((axis + 2) % 3)] = v;
                        out.push_back(b.center + b.right * (b.half_extents.x * c[0]) +
                                      b.up * (b.half_extents.y * c[1]) +
                                      b.forward * (b.half_extents.z * c[2]));
                    }
                }
            }
        }
        return;
    }
    bool const frustum = part.shape == WeaponPartShape::k_frustum;
    for (int k = 0; k <= 8; ++k) {
        double const t = -1.0 + (k / 4.0);
        Length const radius =
            frustum ? (b.half_extents.x * (1.0 + t) / 2.0) + (b.half_extents.y * (1.0 - t) / 2.0)
                    : b.half_extents.x;
        for (int a = 0; a < 16; ++a) {
            double const phi = 2.0 * std::numbers::pi * a / 16.0;
            out.push_back(b.center + b.forward * (b.half_extents.z * t) +
                          b.right * (radius * std::cos(phi)) + b.up * (radius * std::sin(phi)));
        }
    }
    out.push_back(b.center + b.forward * b.half_extents.z);
    out.push_back(b.center - b.forward * b.half_extents.z);
}

// Strictly inside a posed gun part (a box's or a cylinder's exact inside test; a frustum as the
// cylinder of its larger radius, which only widens the check).
bool insidePart(WeaponPartPose const& part, Vec3<Length> const& p) {
    WeaponBoxPose const& b = part.pose;
    Vec3<Length> const d = p - b.center;
    double const x = lengthMm(dot(d, b.right));
    double const y = lengthMm(dot(d, b.up));
    double const z = lengthMm(dot(d, b.forward));
    double const hx = lengthMm(b.half_extents.x);
    double const hy = lengthMm(b.half_extents.y);
    double const hz = lengthMm(b.half_extents.z);
    if (part.shape == WeaponPartShape::k_box) {
        return std::abs(x) < hx && std::abs(y) < hy && std::abs(z) < hz;
    }
    double const radius = part.shape == WeaponPartShape::k_frustum ? std::max(hx, hy) : hx;
    return std::hypot(x, y) < radius && std::abs(z) < hz;
}

double segmentDistanceMm(Vec3<Length> const& p, Vec3<Length> const& a, Vec3<Length> const& b) {
    auto const v = [](Vec3<Length> const& q) {
        return Vec3<double>{lengthMm(q.x), lengthMm(q.y), lengthMm(q.z)};
    };
    Vec3<double> const ab = v(b) - v(a);
    double const len2 = dot(ab, ab);
    double const t = len2 > 0.0 ? std::clamp(dot(v(p) - v(a), ab) / len2, 0.0, 1.0) : 0.0;
    return magnitude(v(p) - (v(a) + ab * t));
}

struct Arm {
    Vec3<Length> root;
    std::vector<std::pair<Vec3<Length>, Vec3<Length>>> segments;
};

struct Checked {
    int frames = 0;
    int in_band_settled = 0;
    std::map<std::string, double> arm_near;
};

bool humanArm(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_elbow_joint ||
           k == BodyPartKind::k_forearm || k == BodyPartKind::k_hand;
}

void checkFrame(PlayerState const& s, TickPoint now, std::optional<InventorySlot> drawn,
                Checked& checked, std::string const& what) {
    ++checked.frames;
    WeaponAim const aim = weaponAimOf(s);
    BodyMotion const motion = bodyMotionTarget(s, aim);
    SuitGeometry const& g = suitGeometry(s.spawn.suit_type);
    double const r = lengthMm(MilliMeterF64{k_utility_arm_segment_radius});

    std::vector<Arm> arms;
    ArmPose const arm = armPose(s, aim, now, {}, motion);
    ASSERT_EQ(arm.segment_count, 2u) << what;
    for (std::size_t i = 0; i <= arm.segment_count; ++i) EXPECT_TRUE(finite(arm.joint[i])) << what;
    checkLengths(arm.joint, 2, static_cast<double>(g.arm.segment_lengths[0].numerical_value_in(mm)),
                 what + " weapon arm");
    arms.push_back(Arm{arm.joint[0], {{arm.joint[0], arm.joint[1]}, {arm.joint[1], arm.joint[2]}}});

    CarrierArmPoses const carriers = carrierArmPoses(s, aim, now, motion);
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
        if (c.carrier == Category::k_large) {
            arms.push_back(Arm{c.joint[0], {{c.joint[0], c.joint[1]}, {c.joint[1], c.joint[2]}}});
        }
    }

    // The robot-carried guns (arm slot and, with a large carrier, the large slot) and their parts.
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const boxes =
        weaponBoxPoses(s, aim, now, motion);
    for (std::optional<WeaponBoxPose> const& box : boxes) {
        if (!box.has_value()) continue;
        EXPECT_TRUE(finite(box->center)) << what;
    }
    std::optional<InventorySlot> const large = largeSlot(s);
    std::vector<std::pair<InventorySlot, WeaponPartPoses>> guns;
    auto const arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);
    guns.emplace_back(
        InventorySlot::k_arm,
        weaponPartPoses(armWeaponBoxPose(s, aim, now, motion), s.spawn.loadout.weapons[arm_slot],
                        0.0,
                        1.0 - weaponOpenFraction(s, AgentPresentation{}, now, InventorySlot::k_arm),
                        0.0, Category::k_arm));
    if (large.has_value() && boxes[static_cast<std::size_t>(*large)].has_value()) {
        auto const i = static_cast<std::size_t>(*large);
        guns.emplace_back(
            *large, weaponPartPoses(*boxes[i], s.spawn.loadout.weapons[i], 0.0,
                                    1.0 - weaponOpenFraction(s, AgentPresentation{}, now, *large),
                                    0.0, Category::k_large));
    }

    SkeletonPose const torso = torsoSkeletonPose(s, aim.frame, motion);
    BodyPartPoses const body = bodyPartPosesOn(s, torso);

    // No robot-carried gun sample inside the helmet or the jaw, at every frame.
    for (auto const& [slot, parts] : guns) {
        std::vector<Vec3<Length>> samples;
        for (std::size_t k = 0; k < parts.count; ++k) samplePart(parts.parts[k], samples);
        for (std::size_t b = 0; b < body.count; ++b) {
            BodyPartPose const& part = body.parts[b];
            if (part.kind != BodyPartKind::k_head && part.kind != BodyPartKind::k_jaw) continue;
            double worst = 0.0;
            for (Vec3<Length> const& p : samples) {
                worst = std::min(worst, posedBodyPartOutsideMm(s, BodyLayer::k_drawn, part, p));
            }
            EXPECT_GE(worst, 0.0) << what << " slot " << static_cast<int>(slot) << " in part " << b;
        }
    }

    // The view ray clears the weapon arms (by r) and their guns.
    double const pitch = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
    double const yaw = std::atan2(aim.frame.y, aim.frame.x);
    Vec3<Length> const eye = eyePointForLook(s, yaw, pitch);
    for (int k = 1; k <= 600; ++k) {
        Vec3<Length> const p = eye + aim.frame * (k * k_arm_view_step_mm * mm);
        for (Arm const& a : arms) {
            for (auto const& [from, to] : a.segments) {
                EXPECT_GE(segmentDistanceMm(p, from, to), r) << what << " view sample " << k;
            }
        }
        for (auto const& [slot, parts] : guns) {
            for (std::size_t q = 0; q < parts.count; ++q) {
                EXPECT_FALSE(insidePart(parts.parts[q], p))
                    << what << " view sample " << k << " slot " << static_cast<int>(slot);
            }
        }
    }

    // Settled in band: the drawn gun is clear of the posed body, its arm by r (mount region
    // excepted).
    double const pitch_deg = pitch * 180.0 / std::numbers::pi;
    bool const settled = slotSwitchProgress(s, now) >= 1.0;
    auto const current = static_cast<InventorySlot>(s.live.slots.current);
    if (!settled || !drawn.has_value() || current != *drawn ||
        std::abs(pitch_deg) > k_arm_fire_band_deg) {
        return;
    }
    ++checked.in_band_settled;
    for (auto const& [slot, parts] : guns) {
        if (slot != current) continue;
        std::vector<Vec3<Length>> samples;
        for (std::size_t k = 0; k < parts.count; ++k) samplePart(parts.parts[k], samples);
        for (std::size_t b = 0; b < body.count; ++b) {
            BodyPartPose const& part = body.parts[b];
            if (humanArm(part.kind) || part.kind == BodyPartKind::k_head ||
                part.kind == BodyPartKind::k_jaw) {
                continue;
            }
            double worst = 0.0;
            for (Vec3<Length> const& p : samples) {
                worst = std::min(worst, posedBodyPartOutsideMm(s, BodyLayer::k_drawn, part, p));
            }
            EXPECT_GE(worst, 0.0) << what << " drawn gun in part " << b;
        }
    }
    Arm const& drawn_arm = current == InventorySlot::k_arm ? arms.front() : arms.back();
    for (std::size_t b = 0; b < body.count; ++b) {
        BodyPartPose const& part = body.parts[b];
        if (humanArm(part.kind) || part.kind == BodyPartKind::k_backpack ||
            part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_jaw) {
            continue;
        }
        bool const host = part.kind == BodyPartKind::k_yoke || part.kind == BodyPartKind::k_chest;
        bool const root_touches =
            host && posedBodyPartOutsideMm(s, BodyLayer::k_drawn, part, drawn_arm.root) < r;
        double worst = std::numeric_limits<double>::infinity();
        for (auto const& [from, to] : drawn_arm.segments) {
            for (int i = 0; i <= 40; ++i) {
                Vec3<Length> const p = from + (to - from) * (i / 40.0);
                if (root_touches && lengthMm(magnitude(p - drawn_arm.root)) <= 2.0 * r) continue;
                worst = std::min(worst, posedBodyPartOutsideMm(s, BodyLayer::k_drawn, part, p));
            }
        }
        if (worst < r) {
            std::string const key =
                what.substr(0, what.find(" tick ")) + " part " + std::to_string(b);
            auto const [it, inserted] = checked.arm_near.emplace(key, worst);
            if (!inserted) it->second = std::min(it->second, worst);
        }
    }
}

double radians(double deg_value) { return deg_value * std::numbers::pi / 180.0; }

/// \brief Draws `slot` at -60, sweeps to +60 over 2 s, stows to `back`, then looks to -89 and to
///   +89, checking every frame.
void drawSweepStowAndLook(WorldState& world, GameMap const& map, InventorySlot slot,
                          InventorySlot back, Checked& checked, std::string const& what) {
    constexpr int k_settle = 100;
    constexpr int k_sweep = 200;
    constexpr int k_total = (4 * k_settle) + k_sweep;
    for (int t = 0; t < k_total; ++t) {
        PlayerInputState in;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        double pitch_deg = -60.0;
        if (t >= k_settle) pitch_deg = -60.0 + (120.0 * std::min(t - k_settle, k_sweep) / k_sweep);
        if (t >= (2 * k_settle) + k_sweep) pitch_deg = -89.0;
        if (t >= (3 * k_settle) + k_sweep) pitch_deg = 89.0;
        in.controls.view_pitch = pitchToQuantum(radians(pitch_deg));
        if (t == 0) in.intents.select_slot = static_cast<std::uint8_t>(slot);
        if (t == k_settle + k_sweep) in.intents.select_slot = static_cast<std::uint8_t>(back);
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        PlayerState const* agent = agentIn(world);
        ASSERT_NE(agent, nullptr);
        checkFrame(*agent, world.tick, slot, checked, what + " tick " + std::to_string(t));
    }
}

TEST(ArmBaseSmokeTest, EverySuitDrawsSweepsStowsAndLooksWithTheHeadAndViewClear) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::string const name(suit::name(suit));
        WorldState world;
        world.agents.push_back(armed(suit));
        Checked checked;
        drawSweepStowAndLook(world, map, InventorySlot::k_arm, InventorySlot::k_weapon_1, checked,
                             name + " arm slot");
        EXPECT_GT(checked.in_band_settled, 0) << name;
        if (suit::describe(suit).capacity.large > 0) {
            std::optional<InventorySlot> const large = largeSlot(armed(suit));
            ASSERT_TRUE(large.has_value()) << name;
            int const before = checked.in_band_settled;
            drawSweepStowAndLook(world, map, *large, InventorySlot::k_weapon_1, checked,
                                 name + " large slot");
            EXPECT_GT(checked.in_band_settled, before) << name;
        }
        for (auto const& [key, worst] : checked.arm_near) {
            std::printf("[measured] arm-base-arm-near %s: %.2f mm inside the segment radius\n",
                        key.c_str(), lengthMm(MilliMeterF64{k_utility_arm_segment_radius}) - worst);
        }
    }
}

}  // namespace
}  // namespace unbound
