/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/tube_switch.hpp and tube_layout.hpp: the switch path of a tube-stowed gun (its ends,
// holders, keys, timeline, continuity and leg speed), single-gun and interrupted switches, the
// drawn tubes and the utility arm's lift, and the clearance and reach the tube table promises
// (the matrix over suits x slots x guns x pitches of the plan's acceptance criteria).
#include "src/unbound/animation/tube_switch.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr std::array k_pitches_deg{-60.0, 0.0, 60.0};
constexpr Length k_on_key = 0.01 * mm;
constexpr Length k_on_point = 1.0 * mm;  // criterion 3
// Criterion 2's bound per 1 ms sample for every tube end that is not attached (`tubeCurves`).
constexpr Length k_max_jump = 20.0 * mm;
// The bound per 1 ms sample for the gun's driven point (its rear-face centre, on the outgoing
// left-hand leg its muzzle face centre) and `held_step_mm` (`k_tube_rows`' promise).
constexpr Length k_max_driven_jump = 35.0 * mm;

// Logs the 1 ms samples whose step exceeds `k_max_jump`, and the largest step, per case.
struct JumpLog {
    std::string name;
    int over = 0;
    double max_mm = 0.0;
    void add(Length step) {
        double const v = step.numerical_value_in(mm);
        max_mm = std::max(max_mm, v);
        if (step > k_max_jump) ++over;
    }
    ~JumpLog() {
        if (over > 0) {
            std::printf("[measured] %s: %d 1 ms steps over 20 mm, largest %.1f mm\n", name.c_str(),
                        over, max_mm);
        }
    }
};

std::string label(suit::SuitType suit, StowSlot slot, weapon::WeaponType gun, double pitch) {
    return std::string(suit::name(suit)) + " slot " + std::to_string(static_cast<int>(slot)) +
           " gun " + std::to_string(static_cast<int>(gun)) + " pitch " + std::to_string(pitch);
}

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    // The layout state faces +y.
    Vec3<double> const view =
        aimDirFromYawPitch(std::numbers::pi / 2.0, pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

Vec3<Length> anchorOf(WeaponBoxPose const& box) {
    return box.center - box.forward * box.half_extents.z;
}

Vec3<Length> muzzleOf(WeaponBoxPose const& box) {
    return box.center + box.forward * box.half_extents.z;
}

// The point the leg of `holder` drives: the muzzle face centre on the outgoing left-hand and tube
// legs, else the rear-face centre.
Vec3<Length> drivenOf(WeaponBoxPose const& box, Holder holder) {
    return holder == Holder::k_left_tube || holder == Holder::k_left_hand ? muzzleOf(box)
                                                                          : anchorOf(box);
}

Vec3<Length> toLength(Vec3<double> const& v_mm) {
    return Vec3<Length>{v_mm.x * mm, v_mm.y * mm, v_mm.z * mm};
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got, Length tol) {
    expectNear(want.center, got.center, tol);
    expectNear(want.half_extents, got.half_extents, tol);
    for (auto const& [a, b] : {std::pair{want.forward, got.forward}, std::pair{want.up, got.up},
                               std::pair{want.right, got.right}}) {
        EXPECT_NEAR(a.x, b.x, 1e-6);
        EXPECT_NEAR(a.y, b.y, 1e-6);
        EXPECT_NEAR(a.z, b.z, 1e-6);
    }
}

Holder incomingHolder(double p) {
    return p < k_tube_in_end ? Holder::k_right_tube : Holder::k_right_hand;
}

Holder outgoingHolder(double p) {
    if (p < k_take_over_end) return Holder::k_right_hand;
    if (p < k_hand_back_end) return Holder::k_left_hand;
    return Holder::k_left_tube;
}

// Every layout of every suit, slot and gun the slot stows.
std::vector<std::pair<StowSlot, TubeLayoutState>> layouts(suit::SuitType suit) {
    std::vector<std::pair<StowSlot, TubeLayoutState>> out;
    for (StowSlot const slot : k_slots) {
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
            std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
            if (l.has_value()) out.emplace_back(slot, *l);
        }
    }
    return out;
}

// `layout`'s gun drawn from the melee slot (incoming) or put away to it (outgoing), the switch
// stamped at `k_now`.
struct Switching {
    PlayerState state;
    AgentPresentation presentation;
};

Switching incomingSwitch(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

Switching outgoingSwitch(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(layout.slot);
    return s;
}

std::int64_t switchNs(suit::SuitType suit) {
    return toNanos(suit::describe(suit).slot_switch_duration);
}

TickPoint atMs(double ms) { return k_now + static_cast<std::int64_t>(std::llround(ms * 1e6)) * ns; }

// --- tubeSwitchPoses: ends ---

TEST(TubeSwitchPosesTest, WithoutASwitchOrAtTheEndBothAreEmpty) {
    for (suit::SuitType const suit : k_suits) {
        TubeLayoutState const layout = layouts(suit).front().second;
        WeaponAim const aim = aimAt(layout.state, 0.0);
        PlayerState drawn = layout.state;
        drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
        TubeSwitchPoses const none = tubeSwitchPoses(drawn, aim, k_now, {}, presentation);
        EXPECT_FALSE(none.incoming.has_value());
        EXPECT_FALSE(none.outgoing.has_value());
        for (Switching const& s : {incomingSwitch(layout), outgoingSwitch(layout)}) {
            TubeSwitchPoses const done =
                tubeSwitchPoses(s.state, aim, k_now + switchNs(suit) * ns, {}, s.presentation);
            EXPECT_FALSE(done.incoming.has_value()) << suit::name(suit);
            EXPECT_FALSE(done.outgoing.has_value()) << suit::name(suit);
            TubeSwitchPoses const at_one =
                tubeSwitchPosesAt(s.state, aim, 1.0, 1.0, {}, s.presentation);
            EXPECT_FALSE(at_one.incoming.has_value());
            EXPECT_FALSE(at_one.outgoing.has_value());
        }
    }
}

TEST(TubeSwitchPosesTest, AtTheStartTheOutgoingGunIsHeldAndTheIncomingOnItsStow) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        // Two tube-stowed guns of one loadout: the small and the medium slot's.
        TubeLayoutState const layout = *tubeLayoutState(
            suit, StowSlot::k_medium, tubeSlotGuns(suit, StowSlot::k_medium).back());
        InventorySlot small_slot = InventorySlot::k_melee;
        for (std::uint8_t i = 1; i <= 4; ++i) {
            if (tubeSlotOf(layout.state, static_cast<InventorySlot>(i)) == StowSlot::k_small) {
                small_slot = static_cast<InventorySlot>(i);
            }
        }
        ASSERT_NE(small_slot, InventorySlot::k_melee) << suit::name(suit);
        PlayerState state = layout.state;
        state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
        state.live.slots.switched_at = k_now;
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(small_slot);
        for (double const pitch : k_pitches_deg) {
            WeaponAim const aim = aimAt(state, pitch);
            TubeSwitchPoses const p = tubeSwitchPoses(state, aim, k_now, {}, presentation);
            ASSERT_TRUE(p.incoming.has_value());
            ASSERT_TRUE(p.outgoing.has_value());
            EXPECT_EQ(p.incoming->slot, layout.slot);
            EXPECT_EQ(p.outgoing->slot, small_slot);
            EXPECT_EQ(p.incoming->holder, Holder::k_right_tube);
            EXPECT_EQ(p.outgoing->holder, Holder::k_right_hand);
            expectSameBox(tubeStowPose(state, aim, layout.slot), p.incoming->box, k_on_key);
            expectSameBox(firingWeaponPose(state, aim, small_slot), p.outgoing->box, k_on_key);
        }
    }
}

TEST(TubeSwitchPosesTest, TheStowPoseIsTheStowKeysPose) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            WeaponAim const aim = aimAt(layout.state, 0.0);
            expectSameBox(
                tubeKeyPose(
                    layout.state, aim, layout.slot,
                    tubeSwitchKeys(
                        suit, slot,
                        layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)])
                        ->stow),
                tubeStowPose(layout.state, aim, layout.slot), k_on_key);
        }
    }
}

// With the zero motion the key is placed at the feet along the heading (the layout state stands
// at the origin facing +y, world x its right).
TEST(TubeKeyPoseTest, WithTheZeroMotionIsTheKeyAtTheFeetAlongTheHeading) {
    for (suit::SuitType const suit : k_suits) {
        auto const& [slot, layout] = layouts(suit).front();
        TubeSwitchKeys const keys = *tubeSwitchKeys(
            suit, slot, layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)]);
        for (GunKey const& key : {keys.stow, keys.hand_over, keys.take_over}) {
            WeaponBoxPose const box =
                tubeKeyPose(layout.state, aimAt(layout.state, 0.0), layout.slot, key);
            expectNear(
                Vec3<Length>{MilliMeterF64{key.anchor.right}, MilliMeterF64{key.anchor.forward},
                             MilliMeterF64{key.anchor.up}},
                anchorOf(box), 1.0 * mm);
            EXPECT_NEAR(box.forward.x, key.forward.right / 1000.0, 2e-3);
            EXPECT_NEAR(box.forward.y, key.forward.forward / 1000.0, 2e-3);
            EXPECT_NEAR(box.forward.z, key.forward.up / 1000.0, 2e-3);
            expectNear(
                weaponFrameVec(weaponFoldedHalfExtents(
                    layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)])),
                box.half_extents, k_on_key);
        }
    }
}

// --- tubeSwitchPoses: holders, keys and the timeline (criteria 1, 2, 4) over 1 ms samples ---

TEST(TubeSwitchMatrixTest, EverySwitchRunsInsideTheBudget) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(switchNs(suit), 150'000'000) << suit::name(suit);
        for (auto const& [slot, layout] : layouts(suit)) {
            EXPECT_EQ(
                toNanos(slotSwitchDuration(suit, layout.state.spawn.loadout.weapons, layout.slot)),
                switchNs(suit));
        }
    }
}

TEST(TubeSwitchMatrixTest, IncomingRunsItsHoldersKeysAndTimelineContinuously) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        double const d_ms = switchNs(suit) / 1e6;
        for (auto const& [slot, layout] : layouts(suit)) {
            TubeSwitchKeys const keys = *tubeSwitchKeys(
                suit, slot,
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)]);
            Switching const s = incomingSwitch(layout);
            for (double const pitch : k_pitches_deg) {
                weapon::WeaponType const gun =
                    layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
                SCOPED_TRACE(label(suit, slot, gun, pitch));
                WeaponAim const aim = aimAt(s.state, pitch);
                std::optional<Vec3<Length>> last;
                for (double const key : {k_tube_in_end}) {
                    auto const at = [&](double p) {
                        return anchorOf(tubeSwitchPosesAt(s.state, aim, p, 1.0, {}, s.presentation)
                                            .incoming->box);
                    };
                    EXPECT_LE(magnitude(at(key) - at(key - 1e-7)), 0.1 * mm) << "jump at " << key;
                }
                for (int ms = 0; ms < static_cast<int>(d_ms); ++ms) {
                    TickPoint const now = atMs(ms);
                    std::optional<SwitchGunPose> const in =
                        tubeSwitchPoses(s.state, aim, now, {}, s.presentation).incoming;
                    ASSERT_TRUE(in.has_value()) << ms;
                    EXPECT_EQ(in->slot, layout.slot);
                    EXPECT_EQ(in->holder, incomingHolder(tubeIncomingProgress(s.state, now))) << ms;
                    Vec3<Length> const a = anchorOf(in->box);
                    if (last) EXPECT_LE(magnitude(a - *last), k_max_driven_jump) << ms;
                    last = a;
                }
                // Into the right hand at the hand-over key at k_tube_in_end (65 ms)...
                Vec3<Length> const hand_over =
                    anchorOf(tubeKeyPose(s.state, aim, layout.slot, keys.hand_over));
                expectNear(
                    hand_over,
                    anchorOf(tubeSwitchPosesAt(s.state, aim, k_tube_in_end, 1.0, {}, s.presentation)
                                 .incoming->box),
                    k_on_key);
                expectNear(hand_over,
                           anchorOf(tubeSwitchPoses(s.state, aim, atMs(d_ms * k_tube_in_end), {},
                                                    s.presentation)
                                        .incoming->box),
                           k_on_key);
                EXPECT_NEAR(d_ms * k_tube_in_end, 65.0, 1.0);
                // ... and the aim at the end.
                expectSameBox(firingWeaponPose(s.state, aim, layout.slot),
                              tubeSwitchPosesAt(s.state, aim, 1.0 - 1e-9, 1.0, {}, s.presentation)
                                  .incoming->box,
                              0.1 * mm);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubeSwitchMatrixTest, OutgoingRunsItsHoldersKeysAndTimelineContinuously) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        double const d_ms = switchNs(suit) / 1e6;
        for (auto const& [slot, layout] : layouts(suit)) {
            TubeSwitchKeys const keys = *tubeSwitchKeys(
                suit, slot,
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)]);
            Switching const s = outgoingSwitch(layout);
            for (double const pitch : k_pitches_deg) {
                weapon::WeaponType const gun =
                    layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
                SCOPED_TRACE(label(suit, slot, gun, pitch));
                WeaponAim const aim = aimAt(s.state, pitch);
                std::optional<Vec3<Length>> last;
                for (double const key : {k_take_over_end, k_hand_back_end}) {
                    auto const at = [&](double p) {
                        return tubeSwitchPosesAt(s.state, aim, 1.0, p, {}, s.presentation)
                            .outgoing->box;
                    };
                    EXPECT_LE(magnitude(anchorOf(at(key)) - anchorOf(at(key - 1e-7))), 0.1 * mm)
                        << "jump at " << key;
                    EXPECT_LE(magnitude(muzzleOf(at(key)) - muzzleOf(at(key - 1e-7))), 0.1 * mm)
                        << "jump at " << key;
                }
                std::optional<WeaponBoxPose> last_box;
                Holder last_holder = Holder::k_right_hand;
                for (int ms = 0; ms < static_cast<int>(d_ms); ++ms) {
                    TickPoint const now = atMs(ms);
                    TubeSwitchPoses const p =
                        tubeSwitchPoses(s.state, aim, now, {}, s.presentation);
                    EXPECT_FALSE(p.incoming.has_value()) << "the melee slot has no tube path";
                    ASSERT_TRUE(p.outgoing.has_value()) << ms;
                    EXPECT_EQ(p.outgoing->slot, layout.slot);
                    EXPECT_EQ(p.outgoing->holder,
                              outgoingHolder(tubeOutgoingProgress(s.state, now)))
                        << ms;
                    if (last_box) {
                        Holder const h = last_holder;
                        EXPECT_LE(magnitude(drivenOf(p.outgoing->box, h) - drivenOf(*last_box, h)),
                                  k_max_driven_jump)
                            << ms;
                    }
                    last_box = p.outgoing->box;
                    last_holder = p.outgoing->holder;
                }
                // Criterion 4: left hand from 20 ms, left hand-over key at 85 ms, stow at 150 ms.
                EXPECT_NEAR(d_ms * k_take_over_end, 20.0, 1.0);
                EXPECT_NEAR(d_ms * k_hand_back_end, 85.0, 1.0);
                auto const at = [&](double p) {
                    return tubeSwitchPosesAt(s.state, aim, 1.0, p, {}, s.presentation).outgoing;
                };
                expectSameBox(firingWeaponPose(s.state, aim, layout.slot), at(0.0)->box, k_on_key);
                expectNear(anchorOf(tubeKeyPose(s.state, aim, layout.slot, keys.take_over)),
                           anchorOf(at(k_take_over_end)->box), k_on_key);
                EXPECT_EQ(at(k_take_over_end)->holder, Holder::k_left_hand);
                expectSameBox(tubeKeyPose(s.state, aim, layout.slot, keys.hand_back),
                              at(k_hand_back_end)->box, k_on_key);
                EXPECT_EQ(at(k_hand_back_end)->holder, Holder::k_left_tube);
                expectSameBox(tubeStowPose(s.state, aim, layout.slot), at(1.0 - 1e-9)->box,
                              0.1 * mm);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The outgoing holder by progress class, one step inside each side of both boundaries, and the box
// at each inner key is that key's box.
TEST(TubeSwitchMatrixTest, OutgoingHolderChangesExactlyAtTheKeysWhereTheBoxIsTheKeysBox) {
    constexpr double k_step = 1e-6;
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            TubeSwitchKeys const keys = *tubeSwitchKeys(suit, slot, gun);
            Switching const s = outgoingSwitch(layout);
            SCOPED_TRACE(label(suit, slot, gun, 0.0));
            WeaponAim const aim = aimAt(s.state, 0.0);
            auto const at = [&](double p) {
                return *tubeSwitchPosesAt(s.state, aim, 1.0, p, {}, s.presentation).outgoing;
            };
            EXPECT_EQ(at(0.0).holder, Holder::k_right_hand);
            EXPECT_EQ(at(k_take_over_end - k_step).holder, Holder::k_right_hand);
            EXPECT_EQ(at(k_take_over_end).holder, Holder::k_left_hand);
            EXPECT_EQ(at(k_take_over_end + k_step).holder, Holder::k_left_hand);
            EXPECT_EQ(at(k_hand_back_end - k_step).holder, Holder::k_left_hand);
            EXPECT_EQ(at(k_hand_back_end).holder, Holder::k_left_tube);
            EXPECT_EQ(at(k_hand_back_end + k_step).holder, Holder::k_left_tube);
            EXPECT_EQ(at(1.0 - k_step).holder, Holder::k_left_tube);
            expectSameBox(tubeKeyPose(s.state, aim, layout.slot, keys.take_over),
                          at(k_take_over_end).box, k_on_key);
            expectSameBox(tubeKeyPose(s.state, aim, layout.slot, keys.hand_back),
                          at(k_hand_back_end).box, k_on_key);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Within each hand leg the driven point (the rear-face centre, on the outgoing left-hand leg the
// muzzle face centre) moves at uniform speed: equal path per equal time within 5 %. Each step's
// path is the sum of 8 sub-chords, so a tight turn at a key is measured along the path, not across
// it. The tube legs are eased (the pivot rule) and not checked here.
TEST(TubeSwitchMatrixTest, WithinAHandLegTheDrivenPointMovesAtUniformSpeed) {
    constexpr int k_steps = 24;
    constexpr int k_sub = 8;
    auto const check_leg = [](auto const& anchor_at, double a, double b, char const* leg) {
        std::vector<double> step_mm;
        Vec3<Length> prev = anchor_at(a);
        for (int i = 1; i <= k_steps; ++i) {
            double path = 0.0;
            for (int j = 1; j <= k_sub; ++j) {
                double const p =
                    std::min(a + (b - a) * (((i - 1) * k_sub) + j) / (k_steps * k_sub), b - 1e-9);
                Vec3<Length> const next = anchor_at(p);
                path += magnitude(next - prev).numerical_value_in(mm);
                prev = next;
            }
            step_mm.push_back(path);
        }
        double mean = 0.0;
        for (double const v : step_mm) mean += v;
        mean /= step_mm.size();
        if (mean < 0.5) return;  // a leg too short to measure
        for (std::size_t i = 0; i < step_mm.size(); ++i) {
            EXPECT_NEAR(step_mm[i], mean, 0.05 * mean) << leg << " step " << i;
        }
    };
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            Switching const in = incomingSwitch(layout);
            Switching const out = outgoingSwitch(layout);
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(label(suit, slot, gun, pitch));
                WeaponAim const aim = aimAt(in.state, pitch);
                auto const in_at = [&](double p) {
                    return anchorOf(tubeSwitchPosesAt(in.state, aim, p, 1.0, {}, in.presentation)
                                        .incoming->box);
                };
                auto const out_at = [&](double p) {
                    return anchorOf(tubeSwitchPosesAt(out.state, aim, 1.0, p, {}, out.presentation)
                                        .outgoing->box);
                };
                check_leg(in_at, k_tube_in_end, 1.0, "right hand");
                check_leg(out_at, 0.0, k_take_over_end, "right hand");
                auto const out_muzzle_at = [&](double p) {
                    return muzzleOf(tubeSwitchPosesAt(out.state, aim, 1.0, p, {}, out.presentation)
                                        .outgoing->box);
                };
                check_leg(out_muzzle_at, k_take_over_end, k_hand_back_end, "left hand");
            }
        }
    }
}

// --- single-gun, no-tube and interrupted switches ---

struct OtherEnd {
    char const* name;
    InventorySlot slot;
};

TEST(TubeSwitchPosesTest, ASingleGunSwitchRunsOnlyTheTubeGunsPath) {
    for (suit::SuitType const suit : k_suits) {
        Loadout const loadout = defaultLoadout(suit);
        SlotWeapons weapons = loadout.weapons;
        weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
        std::optional<InventorySlot> tube_slot;
        std::vector<OtherEnd> others{{"melee", InventorySlot::k_melee},
                                     {"arm", InventorySlot::k_arm}};
        std::optional<InventorySlot> empty_slot;
        for (std::uint8_t i = 1; i <= 4; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            weapon::WeaponCategoryType const c = carrierClass(suit, weapons, slot);
            if (tubeStowSlot(c).has_value() && !tube_slot) tube_slot = slot;
            if (c == weapon::WeaponCategoryType::k_side_arm) others.push_back({"side arm", slot});
            if (c == weapon::WeaponCategoryType::k_large) others.push_back({"large", slot});
            if (c == weapon::WeaponCategoryType::k_none && !empty_slot) empty_slot = slot;
        }
        ASSERT_TRUE(tube_slot.has_value()) << suit::name(suit);
        for (OtherEnd const& other : others) {
            for (bool const tube_incoming : {true, false}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + other.name +
                             (tube_incoming ? " -> tube" : " <- tube"));
                PlayerState state;
                state.spawn.suit_type = suit;
                state.spawn.loadout.weapons = weapons;
                state.live.slots.current =
                    static_cast<std::uint8_t>(tube_incoming ? *tube_slot : other.slot);
                if (state.live.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm)) {
                    state.live.arm.item = ArmItem::k_weapon;
                }
                state.live.slots.switched_at = k_now;
                AgentPresentation presentation;
                presentation.previous_slot =
                    static_cast<std::uint8_t>(tube_incoming ? other.slot : *tube_slot);
                if (!tube_incoming) presentation.hand_slot = presentation.previous_slot;
                ASSERT_FALSE(tubeSlotOf(state, other.slot).has_value());
                weapon::WeaponCategoryType const other_carrier =
                    carrierClass(suit, weapons, other.slot);
                // Switching to a robot-carried gun keeps the tube gun in the hand carry.
                bool const kept =
                    !tube_incoming && (other_carrier == weapon::WeaponCategoryType::k_arm ||
                                       other_carrier == weapon::WeaponCategoryType::k_large);
                WeaponAim const aim = aimAt(state, 0.0);
                for (double const share : {0.0, 0.25, 0.5, 0.9}) {
                    TickPoint const now =
                        k_now + static_cast<std::int64_t>(share * switchNs(suit)) * ns;
                    TubeSwitchPoses const p = tubeSwitchPoses(state, aim, now, {}, presentation);
                    EXPECT_EQ(p.incoming.has_value(), tube_incoming) << share;
                    EXPECT_EQ(p.outgoing.has_value(), !tube_incoming && !kept) << share;
                    if (tube_incoming && p.incoming) {
                        EXPECT_EQ(p.incoming->holder,
                                  incomingHolder(tubeIncomingProgress(state, now)));
                    }
                    if (!tube_incoming && p.outgoing) {
                        EXPECT_EQ(p.outgoing->holder,
                                  outgoingHolder(tubeOutgoingProgress(state, now)));
                        EXPECT_DOUBLE_EQ(tubeOutgoingProgress(state, now), share)
                            << "the put-away runs on the suit's duration";
                    }
                }
            }
        }
        if (empty_slot) {
            // An empty other end: nothing to draw, only the tube gun goes away.
            PlayerState state;
            state.spawn.suit_type = suit;
            state.spawn.loadout.weapons = weapons;
            state.live.slots.current = static_cast<std::uint8_t>(*empty_slot);
            state.live.slots.switched_at = k_now;
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(*tube_slot);
            TubeSwitchPoses const p = tubeSwitchPoses(state, aimAt(state, 0.0),
                                                      k_now + 10'000'000 * ns, {}, presentation);
            EXPECT_FALSE(p.incoming.has_value());
            EXPECT_TRUE(p.outgoing.has_value());
        }
    }
}

TEST(TubeSwitchPosesTest, ASwitchWithNoTubeGunOnEitherEndHasNoPaths) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.spawn.loadout.weapons = defaultLoadout(suit::SuitType::k_medium).weapons;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    state.live.arm.item = ArmItem::k_weapon;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.live.slots.switched_at = k_now;
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    TubeSwitchPoses const p =
        tubeSwitchPoses(state, aimAt(state, 0.0), k_now + 30'000'000 * ns, {}, presentation);
    EXPECT_FALSE(p.incoming.has_value());
    EXPECT_FALSE(p.outgoing.has_value());
    EXPECT_EQ(tubeLiftWeight(state, k_now + 30'000'000 * ns, presentation), 0.0);
}

// A switch that interrupts another starts the outgoing gun from its held pose (tubeSwitchPosesAt's
// \detail: the presentation keeps no earlier switch).
TEST(TubeSwitchPosesTest, AnInterruptingSwitchStartsTheOutgoingGunFromItsHeldPose) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    TubeLayoutState const layout =
        *tubeLayoutState(suit, StowSlot::k_medium, tubeSlotGuns(suit, StowSlot::k_medium).back());
    InventorySlot small_slot = InventorySlot::k_melee;
    for (std::uint8_t i = 1; i <= 4; ++i) {
        if (tubeSlotOf(layout.state, static_cast<InventorySlot>(i)) == StowSlot::k_small) {
            small_slot = static_cast<InventorySlot>(i);
        }
    }
    ASSERT_NE(small_slot, InventorySlot::k_melee);
    // small -> medium stamped at k_now, interrupted halfway by medium -> small.
    PlayerState state = layout.state;
    state.live.slots.current = static_cast<std::uint8_t>(small_slot);
    TickPoint const back_at = k_now + switchNs(suit) / 2 * ns;
    state.live.slots.switched_at = back_at;
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(layout.slot);
    WeaponAim const aim = aimAt(state, 0.0);
    TubeSwitchPoses const p = tubeSwitchPoses(state, aim, back_at, {}, presentation);
    ASSERT_TRUE(p.outgoing.has_value());
    ASSERT_TRUE(p.incoming.has_value());
    expectSameBox(firingWeaponPose(state, aim, layout.slot), p.outgoing->box, k_on_key);
    expectSameBox(tubeStowPose(state, aim, small_slot), p.incoming->box, k_on_key);
}

// --- tubeAttachPoint ---

TEST(TubeAttachPointTest, IsTheAttachOffsetInTheBoxsFrame) {
    WeaponBoxPose box{};
    box.center = Vec3<Length>{100.0 * mm, -50.0 * mm, 900.0 * mm};
    box.forward = Vec3<double>{0.0, 0.0, -1.0};
    box.up = Vec3<double>{0.0, 1.0, 0.0};
    box.right = cross(box.forward, box.up);
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_impaler_m}) {
        box.half_extents = weaponFrameVec(weaponFoldedHalfExtents(type));
        for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
            FrameOffsetMm const o =
                side == TubeSide::k_right ? tubeRearAttach(type) : tubeMuzzleAttach(type);
            Vec3<Length> const want = box.center + box.right * MilliMeterF64{o.right} +
                                      box.up * MilliMeterF64{o.up} +
                                      box.forward * MilliMeterF64{o.forward};
            expectNear(want, tubeAttachPoint(box, type, side), 1e-6 * mm);
        }
        expectNear(anchorOf(box), tubeAttachPoint(box, type, TubeSide::k_right), 1e-6 * mm);
        expectNear(muzzleOf(box), tubeAttachPoint(box, type, TubeSide::k_left), 1e-6 * mm);
    }
}

// --- tubeBendRadiusMm, tubeGraspPoint ---

TEST(TubeBendRadiusTest, IsTheRadiusPlusHalfTheStowGap) {
    double const half_gap = 0.5 * k_stow_gap.numerical_value_in(mm);
    for (MilliMeterI32 const r : {14 * mm, 31 * mm}) {
        EXPECT_DOUBLE_EQ(tubeBendRadiusMm(r) - r.numerical_value_in(mm), half_gap);
    }
    EXPECT_DOUBLE_EQ(tubeBendRadiusMm(31 * mm) - tubeBendRadiusMm(14 * mm), 17.0);
}

Vec3<Length> rotatedZ(Vec3<Length> const& v, double c, double s) {
    return Vec3<Length>{(v.x * c) - (v.y * s), (v.x * s) + (v.y * c), v.z};
}

Vec3<double> rotatedZ(Vec3<double> const& v, double c, double s) {
    return Vec3<double>{(v.x * c) - (v.y * s), (v.x * s) + (v.y * c), v.z};
}

TEST(TubeGraspPointTest, IsTheGraspOffsetInTheBoxsFrameAndMovesWithTheBox) {
    WeaponBoxPose box{};
    box.center = Vec3<Length>{100.0 * mm, -50.0 * mm, 900.0 * mm};
    box.forward = Vec3<double>{0.0, 0.0, -1.0};
    box.up = Vec3<double>{0.0, 1.0, 0.0};
    box.right = cross(box.forward, box.up);
    Vec3<Length> const shift{30.0 * mm, -70.0 * mm, 12.0 * mm};
    double const c = std::cos(0.7);
    double const sn = std::sin(0.7);
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_impaler_m}) {
        box.half_extents = weaponFrameVec(weaponFoldedHalfExtents(type));
        for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
            for (MilliMeterI32 const r : {14 * mm, 18 * mm}) {
                FrameOffsetMm const o = tubeGraspOffset(type, side, r);
                Vec3<Length> const at = tubeGraspPoint(box, type, side, r);
                expectNear(box.center + box.right * MilliMeterF64{o.right} +
                               box.up * MilliMeterF64{o.up} +
                               box.forward * MilliMeterF64{o.forward},
                           at, 1e-6 * mm);
                WeaponBoxPose moved = box;
                moved.center = box.center + shift;
                expectNear(at + shift, tubeGraspPoint(moved, type, side, r), 1e-6 * mm);
                WeaponBoxPose turned = box;
                turned.center = rotatedZ(box.center, c, sn);
                turned.forward = rotatedZ(box.forward, c, sn);
                turned.up = rotatedZ(box.up, c, sn);
                turned.right = rotatedZ(box.right, c, sn);
                expectNear(rotatedZ(at, c, sn), tubeGraspPoint(turned, type, side, r), 1e-6 * mm);
            }
        }
    }
}

// A non-zero right_offset moves the grip along the box's right axis by that much, and the grip
// still moves rigidly with the box.
TEST(TubeGraspPointTest, ARightOffsetSlidesTheGripAlongTheBoxsRightAxisAndMovesWithTheBox) {
    WeaponBoxPose box{};
    box.center = Vec3<Length>{-40.0 * mm, 80.0 * mm, 1100.0 * mm};
    box.forward = Vec3<double>{-1.0, 0.0, 0.0};
    box.up = Vec3<double>{0.0, 1.0, 0.0};
    box.right = cross(box.forward, box.up);
    Vec3<Length> const shift{-25.0 * mm, 40.0 * mm, -60.0 * mm};
    double const c = std::cos(-1.1);
    double const sn = std::sin(-1.1);
    MilliMeterI32 const r = 14 * mm;
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_disc_launcher_s}) {
        box.half_extents = weaponFrameVec(weaponFoldedHalfExtents(type));
        for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
            Vec3<Length> const centred = tubeGraspPoint(box, type, side, r);
            expectNear(centred, tubeGraspPoint(box, type, side, r, 0 * mm), 1e-6 * mm);
            for (MilliMeterI32 const off : {-9 * mm, 23 * mm}) {
                FrameOffsetMm const o = tubeGraspOffset(type, side, r, off);
                Vec3<Length> const at = tubeGraspPoint(box, type, side, r, off);
                expectNear(box.center + box.right * MilliMeterF64{o.right} +
                               box.up * MilliMeterF64{o.up} +
                               box.forward * MilliMeterF64{o.forward},
                           at, 1e-6 * mm);
                expectNear(centred + box.right * MilliMeterF64{off}, at, 1e-6 * mm);
                WeaponBoxPose moved = box;
                moved.center = box.center + shift;
                expectNear(at + shift, tubeGraspPoint(moved, type, side, r, off), 1e-6 * mm);
                WeaponBoxPose turned = box;
                turned.center = rotatedZ(box.center, c, sn);
                turned.forward = rotatedZ(box.forward, c, sn);
                turned.up = rotatedZ(box.up, c, sn);
                turned.right = rotatedZ(box.right, c, sn);
                expectNear(rotatedZ(at, c, sn), tubeGraspPoint(turned, type, side, r, off),
                           1e-6 * mm);
            }
        }
    }
}

// --- the root height rule, tubeGraspRight on the shipped rows ---

// k_tube_rows: base.up is E + 2 H_min - radius - k_stow_gap on the small slot and E - 2 H_min +
// radius + k_stow_gap on the medium, H_min the smallest stowHalfHeight of tubeSlotGuns and E the
// stows' common edge (small: the floor plus k_stow_gap; medium: the highest corner tubeStowKey
// allows, the lower of the pack top and the arm root bound).
TEST(TubeRootHeightTest, EveryRootSitsAtItsSlotsRootHeight) {
    int roots = 0;
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& sg = suitGeometry(suit);
        BodyLandmarks const land = bodyLandmarks(sg.body_proportions);
        for (StowSlot const slot : k_slots) {
            std::optional<TubeArmGeometry> const g = tubeArm(suit, slot, TubeSide::k_right);
            if (!g.has_value()) continue;
            SCOPED_TRACE(label(suit, slot, weapon::WeaponType::k_none, 0.0));
            std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
            ASSERT_FALSE(guns.empty());
            MilliMeterI32 h_min = stowHalfHeight(guns.front());
            for (weapon::WeaponType const gun : guns) h_min = std::min(h_min, stowHalfHeight(gun));
            if (slot == StowSlot::k_small) {
                MilliMeterI32 const edge = sg.stow_floor_up + k_stow_gap;
                EXPECT_EQ(g->base.up, edge + (2 * h_min) - g->radius - k_stow_gap);
            } else {
                MilliMeterI32 const edge =
                    std::min(land.backpack_top - k_stow_gap,
                             sg.arm.root.up - sg.arm.segment_radius - k_stow_arm_root_gap);
                EXPECT_EQ(g->base.up, edge - (2 * h_min) + g->radius + k_stow_gap);
            }
            EXPECT_EQ(tubeArm(suit, slot, TubeSide::k_left)->base.up, g->base.up);
            ++roots;
        }
    }
    EXPECT_EQ(roots, 5);
}

// tubeGraspRight's stated consequence: on every gun of every slot the offset leaves the ball on
// the face and puts the stowed grip within 1 mm of the root's height.
TEST(TubeGraspRightTest, EveryTubeGunIsGrippedUnclampedWithinAMillimetreOfTheRootHeight) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            std::optional<TubeArmGeometry> const g = tubeArm(suit, slot, TubeSide::k_right);
            if (!g.has_value()) continue;
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                GunKey const a = *tubeStowKey(suit, slot, gun);
                FrameOffsetMm const h = weaponFoldedHalfExtents(gun);
                MilliMeterI32 const rho = tubeGraspRight(suit, slot, gun, g->radius);
                EXPECT_LT(rho, h.right - g->radius) << "unclamped";
                EXPECT_GT(rho, -(h.right - g->radius)) << "unclamped";
                double const u_z = a.up.up / 1000.0;
                double const r_z = ((double(a.forward.right) * a.up.forward) -
                                    (double(a.forward.forward) * a.up.right)) /
                                   1.0e6;
                Length const grip = MilliMeterF64{a.anchor.up} + (MilliMeterF64{rho} * r_z) +
                                    (MilliMeterF64{h.up - g->radius} * u_z);
                EXPECT_QUANTITY_NEAR(grip, Length{MilliMeterF64{g->base.up}}, 1.0 * mm);
            }
        }
    }
}

// --- tubeCurves ---

std::vector<TubeCurve> curvesAt(Switching const& s, double pitch, TickPoint now) {
    return tubeCurves(s.state, aimAt(s.state, pitch), now, {}, s.presentation);
}

TEST(TubeCurvesTest, OneCurvePerTubeSmallSlotFirstRightBeforeLeft) {
    for (suit::SuitType const suit : k_suits) {
        TubeLayoutState const layout = layouts(suit).front().second;
        std::vector<TubeCurve> const curves =
            tubeCurves(layout.state, aimAt(layout.state, 0.0), k_now);
        std::vector<std::pair<StowSlot, TubeSide>> want;
        for (StowSlot const slot : k_slots) {
            for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                if (tubeArm(suit, slot, side)) want.emplace_back(slot, side);
            }
        }
        EXPECT_EQ(want.size(), suit == suit::SuitType::k_light ? 2u : 4u);
        ASSERT_EQ(curves.size(), want.size()) << suit::name(suit);
        for (std::size_t i = 0; i < curves.size(); ++i) {
            EXPECT_EQ(curves[i].slot, want[i].first);
            EXPECT_EQ(curves[i].side, want[i].second);
            TubeArmGeometry const g = *tubeArm(suit, want[i].first, want[i].second);
            EXPECT_DOUBLE_EQ(curves[i].radius_mm, g.radius.numerical_value_in(mm));
            EXPECT_DOUBLE_EQ(curves[i].base_flatten, g.base_flatten);
        }
    }
}

// Stowed: both tubes attached, the right on the rear attach, the left on the front (criterion 3);
// the roots sit on the tube's base (zero motion: at the feet along the heading).
TEST(TubeCurvesTest, AStowedGunsTubesHoldItAtItsAttachPoints) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            WeaponAim const aim = aimAt(layout.state, 0.0);
            WeaponBoxPose const stow = tubeStowPose(layout.state, aim, layout.slot);
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (TubeCurve const& c : tubeCurves(layout.state, aim, k_now)) {
                if (c.slot != slot) continue;
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                EXPECT_TRUE(c.attached);
                TubeArmGeometry const g = *tubeArm(suit, c.slot, c.side);
                expectNear(tubeGraspPoint(stow, gun, c.side, g.radius,
                                          tubeGraspRight(suit, c.slot, gun, g.radius)),
                           toLength(c.shape.bend_mm[3]), k_on_point);
                expectNear(Vec3<Length>{MilliMeterF64{g.base.right}, MilliMeterF64{g.base.forward},
                                        MilliMeterF64{g.base.up}},
                           toLength(c.shape.leg_mm[0]), 1.0 * mm);
            }
        }
    }
}

// Stowed: the attached right tube arrives along the box's forward (into the rear face), the left
// along its reverse (into the muzzle face): the last control leg points along the end tangent.
TEST(TubeCurvesTest, AttachedTubesArriveIntoTheRearAndMuzzleFaces) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            WeaponAim const aim = aimAt(layout.state, 0.0);
            WeaponBoxPose const stow = tubeStowPose(layout.state, aim, layout.slot);
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (TubeCurve const& c : tubeCurves(layout.state, aim, k_now)) {
                if (c.slot != slot) continue;
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                ASSERT_TRUE(c.attached);
                Vec3<double> const leg = c.shape.bend_mm[3] - c.shape.bend_mm[2];
                ASSERT_GT(magnitude(leg), 0.0);
                Vec3<double> const want =
                    c.side == TubeSide::k_right ? stow.forward : -stow.forward;
                EXPECT_NEAR(dot(normalized(leg), want), 1.0, 1e-9)
                    << "side " << static_cast<int>(c.side);
            }
        }
    }
}

// Drawn and done: both tubes of the drawn slot free on their rest ends; a slot with no gun rests
// the same way.
TEST(TubeCurvesTest, FreeTubesEndOnTheirRestEnds) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            PlayerState drawn = layout.state;
            drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (TubeCurve const& c : tubeCurves(drawn, aimAt(drawn, 0.0), k_now)) {
                if (c.slot != slot) continue;
                EXPECT_FALSE(c.attached);
                TubeArmGeometry const g = *tubeArm(suit, c.slot, c.side);
                expectNear(
                    Vec3<Length>{MilliMeterF64{g.rest_end.right}, MilliMeterF64{g.rest_end.forward},
                                 MilliMeterF64{g.rest_end.up}},
                    toLength(c.shape.bend_mm[3]), 1.0 * mm);
            }
        }
    }
}

// Stowed (every gun of every slot): both tubes attached and bent into a U in [0.980 pi, pi].
TEST(TubeCurvesTest, AStowedGunsTubesBendIntoAU) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (TubeCurve const& c : tubeCurves(layout.state, aimAt(layout.state, 0.0), k_now)) {
                if (c.slot != slot) continue;
                SCOPED_TRACE(label(suit, slot, gun, 0.0) + " side " +
                             std::to_string(static_cast<int>(c.side)));
                ASSERT_TRUE(c.attached);
                EXPECT_GE(c.shape.bend_rad, 0.980 * std::numbers::pi);
                EXPECT_LE(c.shape.bend_rad, std::numbers::pi + 1e-6);
            }
        }
    }
}

// Criterion 7: drawn, the slot's tubes are straight stubs: no bend, the whole tube on the root's
// tangent line.
TEST(TubeCurvesTest, DrawnTubesAreStraightStubsOnTheirRootTangent) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            PlayerState drawn = layout.state;
            drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (TubeCurve const& c : tubeCurves(drawn, aimAt(drawn, 0.0), k_now)) {
                if (c.slot != slot) continue;
                SCOPED_TRACE(label(suit, slot, gun, 0.0) + " side " +
                             std::to_string(static_cast<int>(c.side)));
                EXPECT_FALSE(c.attached);
                EXPECT_NEAR(c.shape.bend_rad, 0.0, 1e-9);
                Vec3<double> const root = c.shape.leg_mm[0];
                Vec3<double> const out = c.shape.leg_mm[1] - root;
                ASSERT_GT(magnitude(out), 1e-9);
                Vec3<double> const u = normalized(out);
                for (double const t : {0.25, 0.5, 0.75, 1.0}) {
                    Vec3<double> const rel = tubeCurvePoint(c, t) - root;
                    EXPECT_NEAR(magnitude(rel - (u * dot(rel, u))), 0.0, 1e-6) << t;
                    EXPECT_GE(dot(rel, u), 0.0) << t;
                }
            }
        }
    }
}

// Criterion 3: every root's ball lies within its stowed gun's vertical extent, so it hides behind
// the gun seen from behind.
TEST(TubeCurvesTest, EveryRootBallLiesWithinItsStowedGunsHeight) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                MilliMeterI32 const centre = tubeStowKey(suit, slot, gun)->anchor.up;
                MilliMeterI32 const half = weaponFoldedHalfExtents(gun).right;
                for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                    TubeArmGeometry const g = *tubeArm(suit, slot, side);
                    EXPECT_GE(g.base.up - g.radius, centre - half);
                    EXPECT_LE(g.base.up + g.radius, centre + half);
                }
            }
        }
    }
}

// Through every switch: every tube end not attached at both of two
// consecutive 1 ms samples moves at most 20 mm between them at pitch 0, with no exception; an end
// attached at both rides its grip point and is not speed-bounded; every end continuous across the
// keys, `attached` exactly while the tube holds the gun, an attached end on its attach point, every
// control point finite.
TEST(TubeSwitchMatrixTest, TubeEndsAreContinuousAndHoldTheGunAtItsAttachPoints) {
    for (suit::SuitType const suit : k_suits) {
        double const d_ms = switchNs(suit) / 1e6;
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (bool const incoming : {true, false}) {
                Switching const s = incoming ? incomingSwitch(layout) : outgoingSwitch(layout);
                for (double const pitch : k_pitches_deg) {
                    SCOPED_TRACE(label(suit, slot, gun, pitch) + (incoming ? " in" : " out"));
                    WeaponAim const aim = aimAt(s.state, pitch);
                    std::array<std::optional<Vec3<double>>, 2> last;
                    std::array<bool, 2> last_attached{false, false};
                    std::string const name =
                        label(suit, slot, gun, pitch) + (incoming ? " in" : " out");
                    std::array<JumpLog, 2> logs{JumpLog{"right tube end " + name},
                                                JumpLog{"left tube end " + name}};
                    // Continuity across every key: the ends 1 us either side agree.
                    for (double const key :
                         {k_take_over_end, k_tube_in_end, k_hand_back_end - k_tube_in_end,
                          2.0 * k_tube_in_end, k_hand_back_end}) {
                        TickPoint const t =
                            k_now +
                            static_cast<std::int64_t>(std::llround(key * switchNs(suit))) * ns;
                        std::vector<TubeCurve> const a = curvesAt(s, pitch, t - 1000 * ns);
                        std::vector<TubeCurve> const b = curvesAt(s, pitch, t + 1000 * ns);
                        ASSERT_EQ(a.size(), b.size());
                        for (std::size_t i = 0; i < a.size(); ++i) {
                            EXPECT_LE(magnitude(toLength(a[i].shape.bend_mm[3]) -
                                                toLength(b[i].shape.bend_mm[3])),
                                      0.5 * mm)
                                << "tube " << i << " jumps at " << key;
                        }
                    }
                    for (int ms = 0; ms <= static_cast<int>(d_ms); ++ms) {
                        TickPoint const now = atMs(ms);
                        TubeSwitchPoses const p =
                            tubeSwitchPoses(s.state, aim, now, {}, s.presentation);
                        std::optional<SwitchGunPose> const g = incoming ? p.incoming : p.outgoing;
                        for (TubeCurve const& c : curvesAt(s, pitch, now)) {
                            for (auto const& span : {c.shape.leg_mm, c.shape.bend_mm}) {
                                for (Vec3<double> const& q : span) {
                                    ASSERT_TRUE(std::isfinite(q.x) && std::isfinite(q.y) &&
                                                std::isfinite(q.z));
                                }
                            }
                            if (c.slot != slot) continue;
                            std::size_t const side = static_cast<std::size_t>(c.side);
                            if (last[side]) {
                                Length const step =
                                    magnitude(toLength(c.shape.bend_mm[3]) - toLength(*last[side]));
                                logs[side].add(step);
                                bool const held_both = c.attached && last_attached[side];
                                if (pitch == 0.0 && !held_both) {
                                    EXPECT_LE(step, k_max_jump) << ms << " side " << side;
                                }
                            }
                            last[side] = c.shape.bend_mm[3];
                            last_attached[side] = c.attached;
                            if (!g.has_value()) continue;
                            Holder const mine = c.side == TubeSide::k_right ? Holder::k_right_tube
                                                                            : Holder::k_left_tube;
                            EXPECT_EQ(c.attached, g->holder == mine) << ms << " side " << side;
                            if (c.attached) {
                                MilliMeterI32 const r = tubeArm(suit, slot, c.side)->radius;
                                expectNear(tubeGraspPoint(g->box, gun, c.side, r,
                                                          tubeGraspRight(suit, slot, gun, r)),
                                           toLength(c.shape.bend_mm[3]), k_on_point);
                            }
                        }
                    }
                }
            }
        }
    }
}

// The right tube released at the right hand-over pulls back behind its release point, stays
// inside the hull of the release point, the retreat point and its rest end, and is at rest by
// `k_tube_in_end + k_tube_release_share`, before the switch ends.
TEST(TubeCurvesTest, TheReleasedRightTubePullsBackThenRestsBeforeTheSwitchEnds) {
    EXPECT_LT(k_tube_in_end + k_tube_release_share, 1.0);
    EXPECT_GT(k_tube_release_retreat_mm, 0.0);
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            SCOPED_TRACE(label(suit, slot, gun, 0.0));
            Switching const s = incomingSwitch(layout);
            auto const at = [&](double p) {
                return k_now + static_cast<std::int64_t>(std::llround(p * switchNs(suit))) * ns;
            };
            auto const right_end = [&](TickPoint now) {
                for (TubeCurve const& c : curvesAt(s, 0.0, now)) {
                    if (c.slot == slot && c.side == TubeSide::k_right) {
                        return toLength(c.shape.bend_mm[3]);
                    }
                }
                ADD_FAILURE() << "no right tube";
                return Vec3<Length>{};
            };
            // The chest's forward at pitch 0 with the zero motion: the layout state faces +y.
            Vec3<double> const forward{0.0, 1.0, 0.0};
            Vec3<Length> const release = right_end(at(k_tube_in_end));
            Vec3<Length> const rest = right_end(at(1.0) + 1000 * ns);
            Vec3<Length> const early = right_end(at(k_tube_in_end + 0.02 * k_tube_release_share));
            Vec3<Length> const moved = early - release;
            ASSERT_GT(magnitude(moved), 0.0 * mm);
            EXPECT_GT(dot(normalized(moved), forward * -1.0), 0.9) << "pulls straight back";
            Length const front = std::max(dot(release, forward), dot(rest, forward));
            for (int i = 1; i <= 20; ++i) {
                double const p = k_tube_in_end + k_tube_release_share * (i / 20.0);
                EXPECT_LE(dot(right_end(at(p)), forward), front + 0.5 * mm) << p;
            }
            expectNear(rest, right_end(at(k_tube_in_end + k_tube_release_share) + 1000 * ns),
                       k_on_point);
        }
    }
}

// --- tubeCurves: the outgoing right end, tangent turn and shape step ---

// The end tangent as tubeCurves' Doxygen defines it.
Vec3<double> endTangent(TubeCurve const& c) {
    Vec3<double> d = c.shape.bend_mm[3] - c.shape.bend_mm[2];
    if (magnitude(d) < 1e-9) d = c.shape.leg_mm[3] - c.shape.leg_mm[2];
    if (magnitude(d) < 1e-9) d = c.shape.leg_mm[3] - c.shape.leg_mm[0];
    return normalized(d);
}

std::vector<Vec3<double>> polyline(TubeCurve const& c) {
    std::vector<Vec3<double>> out;
    for (int q = 0; q <= 32; ++q) out.push_back(tubeCurvePoint(c, q / 32.0));
    return out;
}

double pointToPolylineMm(Vec3<double> const& p, std::vector<Vec3<double>> const& line) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        Vec3<double> const ab = line[i + 1] - line[i];
        double const len2 = dot(ab, ab);
        double const t = len2 > 0.0 ? std::clamp(dot(p - line[i], ab) / len2, 0.0, 1.0) : 0.0;
        best = std::min(best, magnitude(p - (line[i] + ab * t)));
    }
    return best;
}

double hausdorffMm(std::vector<Vec3<double>> const& a, std::vector<Vec3<double>> const& b) {
    double h = 0.0;
    for (Vec3<double> const& p : a) h = std::max(h, pointToPolylineMm(p, b));
    for (Vec3<double> const& p : b) h = std::max(h, pointToPolylineMm(p, a));
    return h;
}

TubeCurve rightCurve(std::vector<TubeCurve> const& curves, StowSlot slot) {
    for (TubeCurve const& c : curves) {
        if (c.slot == slot && c.side == TubeSide::k_right) return c;
    }
    ADD_FAILURE() << "no right tube";
    return curves.front();
}

// On the outgoing tube leg the own slot's right tube is free and its end runs linearly in `p_out`
// from its rest end (the drawn state's free end) to `R` of the gun's stow box; one sample before
// the end it is near `R`, at the end and after it attached on `R`.
TEST(TubeSwitchMatrixTest, TheOutgoingRightTubeEndRunsLinearlyFromItsRestEndToItsStowGrip) {
    for (suit::SuitType const suit : k_suits) {
        std::int64_t const d_ns = switchNs(suit);
        int const d_ms = static_cast<int>(d_ns / 1'000'000);
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            Switching const s = outgoingSwitch(layout);
            PlayerState drawn = layout.state;
            drawn.live.slots.current = static_cast<std::uint8_t>(layout.slot);
            MilliMeterI32 const r = tubeArm(suit, slot, TubeSide::k_right)->radius;
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(label(suit, slot, gun, pitch));
                WeaponAim const aim = aimAt(s.state, pitch);
                Vec3<Length> const grip =
                    tubeGraspPoint(tubeStowPose(s.state, aim, layout.slot), gun, TubeSide::k_right,
                                   r, tubeGraspRight(suit, slot, gun, r));
                TickPoint const t_hb =
                    k_now + static_cast<std::int64_t>(std::llround(k_hand_back_end * d_ns)) * ns;
                double const p_hb = tubeOutgoingProgress(s.state, t_hb);
                ASSERT_NEAR(p_hb, k_hand_back_end, 1e-6);
                TubeCurve const c0 = rightCurve(curvesAt(s, pitch, t_hb), slot);
                EXPECT_FALSE(c0.attached);
                Vec3<Length> const e0 = toLength(c0.shape.bend_mm[3]);
                Vec3<Length> const rest =
                    toLength(rightCurve(tubeCurves(drawn, aimAt(drawn, pitch), t_hb), slot)
                                 .shape.bend_mm[3]);
                expectNear(rest, e0, k_on_key);
                int samples = 0;
                for (int ms = 0; ms < d_ms; ++ms) {
                    TickPoint const now = atMs(ms);
                    double const p = tubeOutgoingProgress(s.state, now);
                    if (p < p_hb || p >= 1.0) continue;
                    TubeCurve const c = rightCurve(curvesAt(s, pitch, now), slot);
                    EXPECT_FALSE(c.attached) << ms;
                    double const f = (p - p_hb) / (1.0 - p_hb);
                    expectNear(e0 + (grip - e0) * f, toLength(c.shape.bend_mm[3]), k_on_key);
                    ++samples;
                }
                EXPECT_GT(samples, 0);
                TubeCurve const last =
                    rightCurve(curvesAt(s, pitch, k_now + (d_ns - 1'000'000) * ns), slot);
                EXPECT_LE(magnitude(toLength(last.shape.bend_mm[3]) - grip), k_max_jump);
                for (std::int64_t const after : {std::int64_t{0}, std::int64_t{10'000'000}}) {
                    TubeCurve const c =
                        rightCurve(curvesAt(s, pitch, k_now + (d_ns + after) * ns), slot);
                    EXPECT_TRUE(c.attached) << after;
                    expectNear(grip, toLength(c.shape.bend_mm[3]), k_on_point);
                }
            }
        }
    }
}

// For every tube, both paths and pitches -60, 0 and 60, per pair of consecutive 1 ms samples: an
// end not attached at both turns its tangent by at most 6 degrees; the 33-point polylines lie
// within the end's move plus 20 mm of each other (symmetric Hausdorff distance).
TEST(TubeSwitchMatrixTest, TubeEndTangentsTurnSlowlyAndShapesStepWithTheirEnds) {
    double const max_turn = std::cos(6.0 * std::numbers::pi / 180.0);
    for (suit::SuitType const suit : k_suits) {
        int const d_ms = static_cast<int>(switchNs(suit) / 1'000'000);
        for (auto const& [slot, layout] : layouts(suit)) {
            weapon::WeaponType const gun =
                layout.state.spawn.loadout.weapons[static_cast<std::size_t>(layout.slot)];
            for (bool const incoming : {true, false}) {
                Switching const s = incoming ? incomingSwitch(layout) : outgoingSwitch(layout);
                for (double const pitch : k_pitches_deg) {
                    SCOPED_TRACE(label(suit, slot, gun, pitch) + (incoming ? " in" : " out"));
                    std::vector<TubeCurve> prev = curvesAt(s, pitch, atMs(0));
                    for (int ms = 1; ms <= d_ms; ++ms) {
                        std::vector<TubeCurve> const cur = curvesAt(s, pitch, atMs(ms));
                        ASSERT_EQ(cur.size(), prev.size());
                        for (std::size_t i = 0; i < cur.size(); ++i) {
                            double const end_move =
                                magnitude(cur[i].shape.bend_mm[3] - prev[i].shape.bend_mm[3]);
                            EXPECT_LE(hausdorffMm(polyline(prev[i]), polyline(cur[i])),
                                      end_move + 20.0)
                                << "tube " << i << " at " << ms;
                            if (cur[i].attached && prev[i].attached) continue;
                            EXPECT_GE(dot(endTangent(prev[i]), endTangent(cur[i])), max_turn)
                                << "tube " << i << " at " << ms;
                        }
                        prev = cur;
                    }
                }
            }
        }
    }
}

// --- tubeLiftWeight (criterion 7) ---

TEST(TubeLiftWeightTest, LiftsWhileATubeGunIsOnItsPathAndRestsOtherwise) {
    for (suit::SuitType const suit : k_suits) {
        TubeLayoutState const layout = layouts(suit).front().second;
        EXPECT_EQ(tubeLiftWeight(layout.state, k_now), 0.0) << "no switch";
        double const d_ms = switchNs(suit) / 1e6;
        for (Switching const& s : {incomingSwitch(layout), outgoingSwitch(layout)}) {
            double previous = 0.0;
            for (int ms = 1; ms < static_cast<int>(d_ms); ++ms) {
                double const q = ms / d_ms;
                double const w = tubeLiftWeight(s.state, atMs(ms), s.presentation);
                EXPECT_GT(w, 0.0) << ms;
                EXPECT_LE(w, 1.0) << ms;
                if (q >= k_switch_lift_blend && q <= 1.0 - k_switch_lift_blend) {
                    EXPECT_DOUBLE_EQ(w, 1.0) << ms;
                }
                if (q <= k_switch_lift_blend) EXPECT_GE(w, previous) << "rising " << ms;
                if (q > 1.0 - k_switch_lift_blend) EXPECT_LE(w, previous) << "lowering " << ms;
                previous = w;
            }
            EXPECT_EQ(tubeLiftWeight(s.state, atMs(d_ms), s.presentation), 0.0) << "done";
        }
    }
}

// --- the tube table's promised reach and held-point speed; its gun clearance, measured ---

TEST(TubeLayoutTest, EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            std::vector<weapon::WeaponType> const guns = tubeSlotGuns(suit, slot);
            EXPECT_EQ(guns.empty(), !tubeArm(suit, slot, TubeSide::k_right).has_value());
            for (weapon::WeaponType const gun : guns) {
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
                if (!layout) continue;
                EXPECT_EQ(tubeSlotOf(layout->state, layout->slot), slot);
                TubePathMeasure const m =
                    measureTubePaths(*layout, *tubeSwitchKeys(suit, slot, gun), 15.0);
                std::printf(
                    "[measured] %s gun clearance body %.1f (part %zu at %.0f ms) main %.1f (at "
                    "%.0f ms) waist %.1f (at %.0f ms)\n",
                    label(suit, slot, gun, 0.0).c_str(), m.body_mm, m.body_part, m.body_ms,
                    m.main_mm, m.main_ms, m.waist_mm, m.waist_ms);
                EXPECT_LE(m.right_reach_mm, 0.0);
                EXPECT_LE(m.left_reach_mm, 0.0);
                EXPECT_LE(m.held_step_mm, k_max_driven_jump.numerical_value_in(mm));
                // The turning utility arm holds a switching gun at most a frame and clears it on
                // its way back.
                LiftArmClearance const lift =
                    measureLiftArmClearance(*layout, *tubeSwitchKeys(suit, slot, gun));
                EXPECT_LE(lift.inside_ms, k_switch_lift_inside_max_ms);
                EXPECT_GE(lift.return_mm, 0.0);
                TubeClearance const c = measureTubeClearance(*layout);
                std::printf("[measured] %s tube clearance own stow %.1f\n",
                            label(suit, slot, gun, 0.0).c_str(), c.own_stow_mm);
                EXPECT_GE(c.own_stow_mm, 0.0);
                std::printf(
                    "[measured] %s tube clearance stow body %.1f rest body %.1f rest main "
                    "%.1f\n",
                    label(suit, slot, gun, 0.0).c_str(), c.stow_body_mm, c.rest_body_mm,
                    c.rest_main_mm);
                EXPECT_GE(c.stow_body_mm, 0.0) << "stowed tubes against the body";
                EXPECT_GE(c.rest_body_mm, 0.0) << "drawn slot's stubs against the body";
                EXPECT_GE(c.rest_main_mm, 0.0) << "drawn slot's stubs against the main orbs";
                for (std::size_t i = 0; i < 2; ++i) {
                    std::printf(
                        "[measured] %s %s tube clearance body %.1f main %.1f gun %.1f "
                        "own gun %.1f end step %.1f shape step %.1f\n",
                        label(suit, slot, gun, 0.0).c_str(), i == 0 ? "in" : "out", c.body_mm[i],
                        c.main_mm[i], c.gun_mm[i], c.own_gun_mm[i], c.end_step_mm[i],
                        c.shape_step_mm[i]);
                    EXPECT_LE(c.shape_step_mm[i], c.end_step_mm[i] + 20.0);
                    EXPECT_GE(c.main_mm[i], 0.0) << "switching tubes against the main orbs";
                }
                std::printf("[measured] %s stretch %.2f\n", label(suit, slot, gun, 0.0).c_str(),
                            tubeMaxStretch(*layout));
            }
        }
    }
}

TEST(TubeLayoutTest, LiftArmInsideSamplesCountWithinTheSwitchAndNeverOnTheLight) {
    for (suit::SuitType const suit : k_suits) {
        double const d_ms = static_cast<double>(switchNs(suit)) * 1e-6;
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                SCOPED_TRACE(label(suit, slot, gun, 0.0));
                std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
                if (!layout) continue;
                LiftArmClearance const lift =
                    measureLiftArmClearance(*layout, *tubeSwitchKeys(suit, slot, gun));
                EXPECT_GE(lift.inside_ms, 0.0);
                std::printf("[measured] %s lift arm inside %.1f ms\n",
                            label(suit, slot, gun, 0.0).c_str(), lift.inside_ms);
                EXPECT_LE(lift.inside_ms, d_ms + k_lift_arm_sample_ms)
                    << "one sample step per count";
                double const samples = lift.inside_ms / k_lift_arm_sample_ms;
                EXPECT_NEAR(samples, std::round(samples), 1e-6) << "a sample count";
                EXPECT_LE(lift.inside_ms, k_switch_lift_inside_max_ms);
                EXPECT_GE(lift.return_mm, 0.0);
                if (suit == suit::SuitType::k_light) EXPECT_EQ(lift.inside_ms, 0.0);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
