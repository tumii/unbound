// swingKeyframe of handover_pose.hpp (PLAN-weapon-stow-and-equip): per key and carrier, the
// documented axes and the face each key puts on its anchor; orthonormal right-handed boxes; the
// medium carrier's swing keys the small ones mirrored across the mirror plane; heading covariance
// and pitch invariance. Anchors and landmarks are read from suitGeometry, never assumed.

#include "src/unbound/animation/handover_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<SwingKey, 6> k_keys = {SwingKey::k_stow,      SwingKey::k_hip_down,
                                            SwingKey::k_hand_over, SwingKey::k_front_turned,
                                            SwingKey::k_hand_back, SwingKey::k_hip_up};
constexpr Length k_tol = 1e-6 * mm;

double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }

Vec3<double> const k_up{0.0, 0.0, 1.0};

int capacityOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    if (c == Category::k_side_arm) return cap.sidearm;
    if (c == Category::k_small) return cap.small;
    if (c == Category::k_medium) return cap.medium;
    if (c == Category::k_large) return cap.large;
    return 0;
}

weapon::WeaponType firstOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::category(w) == c) return w;
    }
    return weapon::WeaponType::k_none;
}

// One gun on one pair carrier of one suit, in a state placed away from the origin.
struct Case {
    PlayerState state;
    InventorySlot slot;
    weapon::WeaponType weapon;
    Category carrier;
};

// `w` placed so that `carrierClass` gives it `carrier`: the carriers of `w`'s own class up to
// below `carrier` are taken by fillers in lower positions.
Case placedOn(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    PlayerState state;
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{-800 * mm, 1700 * mm, 250 * mm};
    state.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_melee;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < capacityOf(suit, static_cast<Category>(c)); ++n) {
            state.loadout.weapons[position++] = firstOf(static_cast<Category>(c));
        }
    }
    state.loadout.weapons[position] = w;
    return Case{state, static_cast<InventorySlot>(position), w, carrier};
}

// Every gun of the side arm, small and medium classes on every pair carrier that can hold it, on
// every suit.
std::vector<Case> allCases() {
    std::vector<Case> cases;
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
                if (static_cast<int>(own) > static_cast<int>(carrier)) continue;
                Case const c = placedOn(suit, w, carrier);
                if (carrierClass(suit, c.state.loadout.weapons, c.slot) != carrier) continue;
                cases.push_back(c);
            }
        }
    }
    return cases;
}

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

std::string describe(Case const& c) {
    return std::string(suit::name(c.state.suit_type)) + " " + std::string(weapon::name(c.weapon)) +
           (c.carrier == Category::k_small ? " small" : " medium");
}

void expectDir(Vec3<double> const& expected, Vec3<double> const& actual, char const* what) {
    EXPECT_NEAR(magnitude(expected - actual), 0.0, 1e-12) << what;
}

void expectPoint(Vec3<Length> const& expected, Vec3<Length> const& actual, char const* what) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol) << what;
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol) << what;
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol) << what;
}

// `v` mirrored across the vertical plane through the body's axis spanned by `forward` and up.
Vec3<double> mirrored(Vec3<double> const& v, Vec3<double> const& right) {
    return v - right * (2.0 * dot(v, right));
}

std::array<Vec3<double>, 3> const k_aims = {aimDirFromYawPitch(0.0, 0.0),
                                            aimDirFromYawPitch(radians(130.0), radians(-35.0)),
                                            aimDirFromYawPitch(radians(-70.0), radians(40.0))};

TEST(SwingKeyframeTest, EveryKeyIsAnOrthonormalRightHandedBoxWithTheFoldedHalfExtents) {
    std::vector<Case> const cases = allCases();
    ASSERT_GT(cases.size(), 10u);
    for (Case const& c : cases) {
        Vec3<Length> const folded = weaponFrameVec(weaponFoldedHalfExtents(c.weapon));
        for (Vec3<double> const& aim : k_aims) {
            for (SwingKey const key : k_keys) {
                SCOPED_TRACE(describe(c) + " key " + std::to_string(static_cast<int>(key)));
                WeaponBoxPose const b = swingKeyframe(c.state, along(c.state, aim), c.slot, key);
                EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-12);
                EXPECT_NEAR(magnitude(b.right), 1.0, 1e-12);
                EXPECT_NEAR(magnitude(b.up), 1.0, 1e-12);
                EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-12);
                EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-12);
                EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-12);
                expectDir(cross(b.right, b.forward), b.up, "up == cross(right, forward)");
                expectPoint(folded, b.half_extents, "folded half extents");
            }
        }
    }
}

// The small carrier's keys per the Doxygen table: each key's axes in terms of R, F, U and the face
// it puts on its anchor.
TEST(SwingKeyframeTest, SmallCarrierKeysFollowTheDocumentedAxesAndAnchors) {
    int seen = 0;
    for (Case const& c : allCases()) {
        if (c.carrier != Category::k_small) continue;
        ++seen;
        SuitGeometry const& g = suitGeometry(c.state.suit_type);
        BodyLandmarks const land = bodyLandmarks(g.body_proportions);
        for (Vec3<double> const& aim_dir : k_aims) {
            SCOPED_TRACE(describe(c));
            detail::HeadingBasis const h = detail::headingBasis(aim_dir);
            Vec3<double> const r = h.right;
            Vec3<double> const f = h.horizontal;
            auto const p = [&](FrameOffsetMm const& o) { return detail::bodyPoint(c.state, h, o); };
            auto const key = [&](SwingKey k) {
                return swingKeyframe(c.state, along(c.state, aim_dir), c.slot, k);
            };
            Vec3<Length> const origin = p(FrameOffsetMm{});

            WeaponBoxPose const s = key(SwingKey::k_stow);
            expectDir(r * -1.0, s.forward, "stow points left");
            expectDir(f, s.up, "stow top face toward the pack (grip back)");
            expectDir(k_up * -1.0, s.right, "stow right extent vertical");
            EXPECT_QUANTITY_NEAR(dot(s.center - origin, r), 0.0 * mm, k_tol) << "mirror plane";
            EXPECT_QUANTITY_NEAR(dot(s.center + s.up * s.half_extents.y - origin, f),
                                 MilliMeterF64{land.backpack_rear - k_stow_gap}, k_tol)
                << "top face on the gap plane behind the pack";
            EXPECT_QUANTITY_NEAR(dot(s.center + s.right * s.half_extents.x - origin, k_up),
                                 MilliMeterF64{land.backpack_bottom +
                                               g.carriers.small_pair.segment_radius + k_stow_gap},
                                 k_tol)
                << "lower side the small pair's radius plus the gap above the pack's bottom";

            WeaponBoxPose const d = key(SwingKey::k_hip_down);
            expectDir(k_up * -1.0, d.forward, "hip down points down");
            expectDir(r, d.up, "hip down top face outward");
            expectDir(f * -1.0, d.right, "hip down right");
            expectPoint(p(g.swing), d.center - d.up * d.half_extents.y,
                        "hip down bottom face centre on the swing anchor");

            WeaponBoxPose const ho = key(SwingKey::k_hand_over);
            expectDir(f, ho.forward, "hand-over points ahead");
            expectDir(k_up, ho.up, "hand-over upright");
            expectDir(r, ho.right, "hand-over right");
            expectPoint(p(g.handover), ho.center - ho.right * ho.half_extents.x,
                        "hand-over inner face centre on the anchor");

            FrameOffsetMm const left_handover = mirroredAcrossRight(g.handover);
            WeaponBoxPose const m = key(SwingKey::k_front_turned);
            expectDir(r * -1.0, m.forward, "front turned points left");
            expectDir(k_up, m.up, "front turned upright");
            expectDir(f, m.right, "front turned right");
            expectPoint(p(left_handover), m.center - m.forward * m.half_extents.z,
                        "front turned rear face centre on the left hand-over point");

            WeaponBoxPose const b = key(SwingKey::k_hand_back);
            expectDir(f * -1.0, b.forward, "hand back points back");
            expectDir(k_up, b.up, "hand back upright");
            expectDir(r * -1.0, b.right, "hand back right");
            expectPoint(p(left_handover), b.center + r * b.half_extents.x,
                        "hand back inner face centre on the mirrored anchor");

            WeaponBoxPose const v = key(SwingKey::k_hip_up);
            expectDir(k_up, v.forward, "hip up points up");
            expectDir(r * -1.0, v.up, "hip up top face outward");
            expectDir(f * -1.0, v.right, "hip up right");
            expectPoint(p(mirroredAcrossRight(g.swing)), v.center - v.up * v.half_extents.y,
                        "hip up bottom face centre on the mirrored swing anchor");
        }
    }
    EXPECT_GT(seen, 0);
}

// The medium carrier's stow: pointing right, grip toward the pack, bottom face on the gap plane,
// top side k_medium_stow_drop below the pack's top, on the mirror plane.
TEST(SwingKeyframeTest, MediumStowPointsRightGripInTopSideBelowThePacksTop) {
    int seen = 0;
    for (Case const& c : allCases()) {
        if (c.carrier != Category::k_medium) continue;
        ++seen;
        BodyLandmarks const land = bodyLandmarks(suitGeometry(c.state.suit_type).body_proportions);
        for (Vec3<double> const& aim_dir : k_aims) {
            SCOPED_TRACE(describe(c));
            detail::HeadingBasis const h = detail::headingBasis(aim_dir);
            Vec3<Length> const origin = detail::bodyPoint(c.state, h, FrameOffsetMm{});
            WeaponBoxPose const s =
                swingKeyframe(c.state, along(c.state, aim_dir), c.slot, SwingKey::k_stow);
            expectDir(h.right, s.forward, "points right");
            expectDir(h.horizontal * -1.0, s.up, "top face away from the pack (grip in)");
            expectDir(k_up * -1.0, s.right, "right extent vertical");
            EXPECT_QUANTITY_NEAR(dot(s.center - origin, h.right), 0.0 * mm, k_tol);
            EXPECT_QUANTITY_NEAR(dot(s.center - s.up * s.half_extents.y - origin, h.horizontal),
                                 MilliMeterF64{land.backpack_rear - k_stow_gap}, k_tol)
                << "bottom face on the gap plane";
            EXPECT_QUANTITY_NEAR(dot(s.center - s.right * s.half_extents.x - origin, k_up),
                                 MilliMeterF64{land.backpack_top - k_medium_stow_drop}, k_tol)
                << "top side k_medium_stow_drop below the pack's top";
        }
    }
    EXPECT_GT(seen, 0);
}

// Every key but the stow of a gun on the medium carrier is the same gun's small-carrier key
// mirrored by hand across the mirror plane, `right` negated back to a right-handed box.
TEST(SwingKeyframeTest, MediumSwingKeysAreTheSmallKeysMirrored) {
    int compared = 0;
    for (suit::SuitType const suit : k_suits) {
        if (capacityOf(suit, Category::k_small) == 0 || capacityOf(suit, Category::k_medium) == 0) {
            continue;
        }
        for (Category const own : {Category::k_side_arm, Category::k_small}) {
            weapon::WeaponType const w = firstOf(own);
            Case const small = placedOn(suit, w, Category::k_small);
            Case const medium = placedOn(suit, w, Category::k_medium);
            ASSERT_EQ(carrierClass(suit, small.state.loadout.weapons, small.slot),
                      Category::k_small);
            ASSERT_EQ(carrierClass(suit, medium.state.loadout.weapons, medium.slot),
                      Category::k_medium);
            for (Vec3<double> const& aim_dir : k_aims) {
                detail::HeadingBasis const h = detail::headingBasis(aim_dir);
                Vec3<Length> const origin = detail::bodyPoint(small.state, h, FrameOffsetMm{});
                for (SwingKey const key : k_keys) {
                    if (key == SwingKey::k_stow) continue;
                    SCOPED_TRACE(describe(medium) + " key " +
                                 std::to_string(static_cast<int>(key)));
                    WeaponBoxPose const a =
                        swingKeyframe(small.state, along(small.state, aim_dir), small.slot, key);
                    WeaponBoxPose const b =
                        swingKeyframe(medium.state, along(medium.state, aim_dir), medium.slot, key);
                    expectDir(mirrored(a.forward, h.right), b.forward, "forward");
                    expectDir(mirrored(a.up, h.right), b.up, "up");
                    expectDir(mirrored(a.right, h.right) * -1.0, b.right, "right");
                    Vec3<Length> const rel = a.center - origin;
                    Vec3<Length> const mirrored_center =
                        origin + rel - h.right * (2.0 * dot(rel, h.right));
                    expectPoint(mirrored_center, b.center, "centre");
                    ++compared;
                }
            }
        }
    }
    EXPECT_GT(compared, 0);
}

// Turning the aim's heading by `delta` turns every key about the vertical through the feet by
// `delta`; the aim's pitch changes nothing.
TEST(SwingKeyframeTest, KeysTurnWithTheHeadingAboutTheFeetAndIgnoreThePitch) {
    for (Case const& c : allCases()) {
        Vec3<Length> const feet{c.state.body.position.x, c.state.body.position.y,
                                c.state.body.position.z};
        for (double const yaw_deg : {0.0, 75.0, -160.0}) {
            double const delta = radians(50.0);
            double const cs = std::cos(delta);
            double const sn = std::sin(delta);
            auto const turned = [&](Vec3<double> const& v) {
                return Vec3<double>{v.x * cs - v.y * sn, v.x * sn + v.y * cs, v.z};
            };
            for (SwingKey const key : k_keys) {
                SCOPED_TRACE(describe(c) + " key " + std::to_string(static_cast<int>(key)) +
                             " yaw " + std::to_string(yaw_deg));
                Vec3<double> const aim0 = aimDirFromYawPitch(radians(yaw_deg), 0.0);
                WeaponBoxPose const a = swingKeyframe(c.state, along(c.state, aim0), c.slot, key);
                for (double const pitch_deg : {-40.0, 25.0}) {
                    Vec3<double> const pitched =
                        aimDirFromYawPitch(radians(yaw_deg), radians(pitch_deg));
                    WeaponBoxPose const p =
                        swingKeyframe(c.state, along(c.state, pitched), c.slot, key);
                    expectPoint(a.center, p.center, "pitch: centre");
                    expectDir(a.forward, p.forward, "pitch: forward");
                    expectDir(a.right, p.right, "pitch: right");
                }
                Vec3<double> const aim1 = aimDirFromYawPitch(radians(yaw_deg) + delta, 0.0);
                WeaponBoxPose const b = swingKeyframe(c.state, along(c.state, aim1), c.slot, key);
                Vec3<Length> const rel = a.center - feet;
                Vec3<Length> const rel_turned{rel.x * cs - rel.y * sn, rel.x * sn + rel.y * cs,
                                              rel.z};
                expectPoint(feet + rel_turned, b.center, "heading: centre");
                expectDir(turned(a.forward), b.forward, "heading: forward");
                expectDir(turned(a.right), b.right, "heading: right");
                expectDir(turned(a.up), b.up, "heading: up");
            }
        }
    }
}

// --- returnsBesideOwnFlank ---

// The first numbered slot of `state`'s loadout carried by `carrier`, if any.
std::optional<InventorySlot> slotOn(PlayerState const& state, Category carrier) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (state.loadout.weapons[static_cast<std::size_t>(slot)] == weapon::WeaponType::k_none) {
            continue;
        }
        if (carrierClass(state.suit_type, state.loadout.weapons, slot) == carrier) return slot;
    }
    return std::nullopt;
}

// True exactly for the just-left slot of a direct switch between the small and the medium pair,
// either way; false for the incoming slot, a switch from or to a non-pair slot, and no switch.
TEST(ReturnsBesideOwnFlankTest, HoldsExactlyForTheOutgoingGunOfADirectPairToPairSwitch) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base;
        base.suit_type = suit;
        base.loadout.weapons = defaultLoadout(suit).weapons;
        std::optional<InventorySlot> const small = slotOn(base, Category::k_small);
        std::optional<InventorySlot> const medium = slotOn(base, Category::k_medium);
        if (!small || !medium) continue;
        auto const switched = [&](InventorySlot from, InventorySlot to) {
            PlayerState s = base;
            s.slots.previous = static_cast<std::uint8_t>(from);
            s.slots.current = static_cast<std::uint8_t>(to);
            return s;
        };
        for (auto const [from, to] : {std::pair{*small, *medium}, std::pair{*medium, *small}}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " from " +
                         std::to_string(static_cast<int>(from)));
            PlayerState const s = switched(from, to);
            EXPECT_TRUE(returnsBesideOwnFlank(s, from));
            EXPECT_FALSE(returnsBesideOwnFlank(s, to));
            EXPECT_FALSE(returnsBesideOwnFlank(switched(from, InventorySlot::k_melee), from));
            EXPECT_FALSE(returnsBesideOwnFlank(switched(InventorySlot::k_melee, to), to));
            EXPECT_FALSE(returnsBesideOwnFlank(switched(from, from), from));
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- currentSlotNeedsHand and returnsBesideOwnFlank per switch combination (fix round 3) ---

// `suit`'s default loadout with the railgun in the arm slot when the suit has one.
PlayerState fullLoadout(suit::SuitType suit) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons = defaultLoadout(suit).weapons;
    if (suitHasSlot(suit, InventorySlot::k_arm)) {
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
    }
    return state;
}

// The hand each current-slot class needs before half its switch, per the Doxygen table.
bool documentedNeed(Category c, BodySide side) {
    if (side == BodySide::k_right) return c == Category::k_small || c == Category::k_side_arm;
    return c == Category::k_medium || c == Category::k_large || c == Category::k_arm;
}

TEST(CurrentSlotNeedsHandTest, EachCarrierClassNeedsItsDocumentedHand) {
    std::vector<Category> seen;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = fullLoadout(suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            PlayerState state = base;
            state.slots.current = static_cast<std::uint8_t>(slot);
            state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_melee);
            Category const c = carrierClass(suit, state.loadout.weapons, slot);
            seen.push_back(c);
            for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
                EXPECT_EQ(currentSlotNeedsHand(state, side), documentedNeed(c, side))
                    << suit::name(suit) << " slot " << i << " class " << static_cast<int>(c)
                    << " side " << static_cast<int>(side);
            }
        }
    }
    for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium,
                             Category::k_large, Category::k_arm, Category::k_melee}) {
        EXPECT_NE(std::find(seen.begin(), seen.end(), c), seen.end()) << static_cast<int>(c);
    }
}

// For every outgoing pair-carried slot and every other slot as the incoming one: true exactly when
// the incoming slot needs the left hand (small gun) or the right hand (medium gun); never for the
// incoming slot itself or without a switch. Spot checks of the named cases.
TEST(ReturnsBesideOwnFlankTest, HoldsExactlyWhenTheIncomingSlotNeedsTheHandBackFlanksHand) {
    int direct_small_medium = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const base = fullLoadout(suit);
        for (std::size_t p = 0; p < k_inventory_slot_count; ++p) {
            auto const from = static_cast<InventorySlot>(p);
            Category const out = carrierClass(suit, base.loadout.weapons, from);
            if (out != Category::k_small && out != Category::k_medium) continue;
            for (std::size_t c = 0; c < k_inventory_slot_count; ++c) {
                auto const to = static_cast<InventorySlot>(c);
                PlayerState state = base;
                state.slots.previous = static_cast<std::uint8_t>(from);
                state.slots.current = static_cast<std::uint8_t>(to);
                Category const in = carrierClass(suit, base.loadout.weapons, to);
                SCOPED_TRACE(std::string(suit::name(suit)) + " from " + std::to_string(p) + " to " +
                             std::to_string(c) + " class " + std::to_string(static_cast<int>(in)));
                if (to == from) {
                    EXPECT_FALSE(returnsBesideOwnFlank(state, from));
                    continue;
                }
                bool const expected = out == Category::k_small
                                          ? documentedNeed(in, BodySide::k_left)
                                          : documentedNeed(in, BodySide::k_right);
                EXPECT_EQ(returnsBesideOwnFlank(state, from), expected);
                EXPECT_FALSE(returnsBesideOwnFlank(state, to));
                if (in == Category::k_melee) EXPECT_FALSE(returnsBesideOwnFlank(state, from));
                if ((out == Category::k_small && in == Category::k_medium) ||
                    (out == Category::k_medium && in == Category::k_small)) {
                    EXPECT_TRUE(returnsBesideOwnFlank(state, from));
                    ++direct_small_medium;
                }
                if (out == Category::k_medium && in == Category::k_side_arm) {
                    EXPECT_TRUE(returnsBesideOwnFlank(state, from));
                }
                if (out == Category::k_small &&
                    (in == Category::k_large || in == Category::k_arm)) {
                    EXPECT_TRUE(returnsBesideOwnFlank(state, from));
                }
                if (out == Category::k_small && in == Category::k_side_arm) {
                    EXPECT_FALSE(returnsBesideOwnFlank(state, from));
                }
            }
        }
    }
    EXPECT_GT(direct_small_medium, 0);
}

}  // namespace
}  // namespace unbound
