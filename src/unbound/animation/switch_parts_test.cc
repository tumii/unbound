/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// measureSwitchParts: the drawn guns of a loadout against each other over one switch. The
// relations of its result on one case per switch kind, the no-pair and the far-apart loadouts, and
// the promise over the shipped rows' matrix (which runs them through weaponBoxPoses and
// tubeSwitchPoses, the renderers' entry points).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr double k_sample_mm = 5.0;
constexpr double k_fine_mm = 2.5;
constexpr int k_promised_below_zero_ms = 50;

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_numbered{InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                InventorySlot::k_weapon_3, InventorySlot::k_weapon_4};

WeaponType& at(PlayerState& s, InventorySlot slot) {
    return s.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
}

// One switch of the Doxygen's matrix: a loadout and the switch from `from` to `to`.
struct Switch {
    std::string label;
    std::string kind;  // suit and switch kind, e.g. "medium S to M"
    PlayerState state;
    InventorySlot from;
    InventorySlot to;
};

// The numbered slot of `state` holding `w`.
std::optional<InventorySlot> slotOf(PlayerState const& state, WeaponType w) {
    for (InventorySlot const s : k_numbered) {
        if (state.spawn.loadout.weapons[static_cast<std::size_t>(s)] == w) return s;
    }
    return std::nullopt;
}

// Puts `w` in the first empty numbered position of `state`; false when there is none.
bool addGun(PlayerState& state, WeaponType w) {
    for (InventorySlot const s : k_numbered) {
        if (at(state, s) != WeaponType::k_none) continue;
        at(state, s) = w;
        return true;
    }
    return false;
}

// The Doxygen's loadout of `suit` with small gun `s` and, on the medium and heavy, medium gun `m`:
// light {sword, S, pistol}, medium {sword, S, M, pistol}, heavy {sword, S, M, pistol, mortar}.
std::optional<PlayerState> matrixLoadout(suit::SuitType suit, WeaponType s,
                                         std::optional<WeaponType> m) {
    std::optional<TubeLayoutState> const base = tubeLayoutState(suit, StowSlot::k_small, s);
    if (!base.has_value()) return std::nullopt;
    PlayerState state = base->state;
    state.spawn.loadout.weapons.fill(WeaponType::k_none);
    at(state, InventorySlot::k_melee) = WeaponType::k_sword;
    std::vector<WeaponType> guns{s};
    if (m.has_value()) guns.push_back(*m);
    guns.push_back(WeaponType::k_pistol);
    if (suit == suit::SuitType::k_heavy) guns.push_back(WeaponType::k_mortar);
    for (WeaponType const w : guns) {
        if (!addGun(state, w)) return std::nullopt;
    }
    return state;
}

std::vector<WeaponType> mediumGuns(suit::SuitType suit) {
    std::vector<WeaponType> out;
    for (WeaponType const w : tubeSlotGuns(suit, StowSlot::k_medium)) {
        if (weapon::category(w) == weapon::WeaponCategoryType::k_medium) out.push_back(w);
    }
    return out;
}

std::string gunName(WeaponType w) { return std::string(weapon::name(w)); }

// The (S, M) pairs of the Doxygen's matrix: on the light every S alone; on the medium every S with
// every M; on the heavy the i-th S with the (i mod count)-th M, so every S and every M runs.
std::vector<std::pair<WeaponType, std::optional<WeaponType>>> matrixPairs(suit::SuitType suit) {
    std::vector<WeaponType> const smalls = tubeSlotGuns(suit, StowSlot::k_small);
    std::vector<std::pair<WeaponType, std::optional<WeaponType>>> out;
    if (suit == suit::SuitType::k_light) {
        for (WeaponType const s : smalls) out.emplace_back(s, std::nullopt);
        return out;
    }
    std::vector<WeaponType> const mediums = mediumGuns(suit);
    if (smalls.empty() || mediums.empty()) return out;
    if (suit == suit::SuitType::k_medium) {
        for (WeaponType const s : smalls) {
            for (WeaponType const m : mediums) out.emplace_back(s, m);
        }
        return out;
    }
    for (std::size_t i = 0; i < smalls.size(); ++i) {
        out.emplace_back(smalls[i], mediums[i % mediums.size()]);
    }
    return out;
}

// The matrix of the Doxygen: per suit and (S, M) pair, S drawn from melee (and stowed to melee on
// the light), and on the medium and heavy S to M and M to S.
std::vector<Switch> matrix() {
    std::vector<Switch> out;
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [s, m] : matrixPairs(suit)) {
            std::optional<PlayerState> const state = matrixLoadout(suit, s, m);
            if (!state.has_value()) continue;
            std::optional<InventorySlot> const ss = slotOf(*state, s);
            std::string const sn(suit::name(suit));
            std::string const base =
                sn + " S " + gunName(s) + (m.has_value() ? " M " + gunName(*m) : std::string{});
            out.push_back(
                {base + " melee to S", sn + " melee to S", *state, InventorySlot::k_melee, *ss});
            if (suit == suit::SuitType::k_light) {
                out.push_back({base + " S to melee", sn + " S to melee", *state, *ss,
                               InventorySlot::k_melee});
            }
            if (m.has_value()) {
                std::optional<InventorySlot> const ms = slotOf(*state, *m);
                std::string const& pair = base;
                out.push_back({pair + " S to M", sn + " S to M", *state, *ss, *ms});
                out.push_back({pair + " M to S", sn + " M to S", *state, *ms, *ss});
            }
        }
    }
    return out;
}

// D of the Doxygen: the longer of the draw of `to` and, from a numbered slot, the stow of `from`,
// in whole ms rounded up.
double durationMs(Switch const& c) {
    suit::SuitType const suit = c.state.spawn.suit_type;
    auto const& weapons = c.state.spawn.loadout.weapons;
    double ns =
        static_cast<double>(toNanos(slotPathDuration(suit, weapons, c.to, SlotPathKind::k_draw)));
    if (c.from != InventorySlot::k_melee) {
        ns = std::max(ns, static_cast<double>(toNanos(
                              slotPathDuration(suit, weapons, c.from, SlotPathKind::k_stow))));
    }
    return std::ceil(ns * 1e-6);
}

void log(Switch const& c, SwitchPartClearance const& r) {
    std::printf("[measured] %s: %.1f (%s vs %s, %.0f ms), %d ms below 0\n", c.label.c_str(),
                r.least_mm, gunName(r.first).c_str(), gunName(r.second).c_str(), r.least_ms,
                r.below_zero_ms);
}

// The relations every result keeps against its switch's duration D.
void expectRelations(Switch const& c, SwitchPartClearance const& r) {
    double const d = durationMs(c);
    EXPECT_GE(r.least_ms, 0.0);
    EXPECT_LE(r.least_ms, d);
    EXPECT_GE(r.below_zero_ms, 0);
    EXPECT_LE(r.below_zero_ms, d + 1.0);
    if (r.least_mm >= 0.0) EXPECT_EQ(r.below_zero_ms, 0);
    bool const named = r.first != WeaponType::k_none && r.second != WeaponType::k_none;
    EXPECT_EQ(named, std::isfinite(r.least_mm));
}

// One switch per class: melee to S on each suit, S to melee on the light, S to M and M to S on
// the medium and heavy (the first of each in the matrix).
std::vector<Switch> classes() {
    std::vector<Switch> out;
    std::vector<std::string> seen;
    for (Switch const& c : matrix()) {
        if (std::find(seen.begin(), seen.end(), c.kind) != seen.end()) continue;
        seen.push_back(c.kind);
        out.push_back(c);
    }
    return out;
}

TEST(SwitchPartsTest, EveryClassHasACase) {
    // light: melee to S, S to melee; medium and heavy: melee to S, S to M, M to S.
    EXPECT_EQ(classes().size(), 8U);
}

TEST(SwitchPartsTest, EachClassKeepsTheResultsRelationsToTheSwitchDuration) {
    for (Switch const& c : classes()) {
        SCOPED_TRACE(c.label);
        SwitchPartClearance const r = measureSwitchParts(c.state, c.from, c.to, k_sample_mm);
        log(c, r);
        expectRelations(c, r);
    }
}

TEST(SwitchPartsTest, IsDeterministic) {
    for (Switch const& c : classes()) {
        SCOPED_TRACE(c.label);
        SwitchPartClearance const a = measureSwitchParts(c.state, c.from, c.to, k_sample_mm);
        SwitchPartClearance const b = measureSwitchParts(c.state, c.from, c.to, k_sample_mm);
        EXPECT_EQ(a.least_mm, b.least_mm);
        EXPECT_EQ(a.least_ms, b.least_ms);
        EXPECT_EQ(a.first, b.first);
        EXPECT_EQ(a.second, b.second);
        EXPECT_EQ(a.below_zero_ms, b.below_zero_ms);
    }
}

// A finer surface grid finds points the coarser one skips, so it may lower the least; it never
// raises it by more than the coarser grid's step.
TEST(SwitchPartsTest, AFinerGridNeverRaisesTheLeastByMoreThanTheCoarserStep) {
    std::vector<Switch> const all = classes();
    ASSERT_FALSE(all.empty());
    Switch const& c = all.front();
    SCOPED_TRACE(c.label);
    SwitchPartClearance const coarse = measureSwitchParts(c.state, c.from, c.to, k_sample_mm);
    SwitchPartClearance const fine = measureSwitchParts(c.state, c.from, c.to, k_fine_mm);
    ASSERT_TRUE(std::isfinite(coarse.least_mm));
    EXPECT_LE(fine.least_mm, coarse.least_mm + k_sample_mm);
}

// A loadout with a single tube gun and nothing else: a draw has no pair to measure.
TEST(SwitchPartsTest, ASingleGunsDrawHasNoPair) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        WeaponType const s = tubeSlotGuns(suit, StowSlot::k_small).front();
        std::optional<TubeLayoutState> const base = tubeLayoutState(suit, StowSlot::k_small, s);
        ASSERT_TRUE(base.has_value());
        PlayerState state = base->state;
        state.spawn.loadout.weapons.fill(WeaponType::k_none);
        at(state, InventorySlot::k_melee) = WeaponType::k_sword;
        at(state, InventorySlot::k_weapon_1) = s;
        SwitchPartClearance const r = measureSwitchParts(state, InventorySlot::k_melee,
                                                         InventorySlot::k_weapon_1, k_sample_mm);
        EXPECT_TRUE(std::isinf(r.least_mm) && r.least_mm > 0.0) << r.least_mm;
        EXPECT_EQ(r.least_ms, 0.0);
        EXPECT_EQ(r.first, WeaponType::k_none);
        EXPECT_EQ(r.second, WeaponType::k_none);
        EXPECT_EQ(r.below_zero_ms, 0);
    }
}

// A loadout whose other gun stays far from every path still has a pair: a finite, positive least
// with both weapons named, the lower slot first.
TEST(SwitchPartsTest, AFarOtherGunGivesAFinitePositiveLeast) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    WeaponType const s = tubeSlotGuns(heavy, StowSlot::k_small).front();
    std::optional<TubeLayoutState> const base = tubeLayoutState(heavy, StowSlot::k_small, s);
    ASSERT_TRUE(base.has_value());
    PlayerState state = base->state;
    state.spawn.loadout.weapons.fill(WeaponType::k_none);
    at(state, InventorySlot::k_melee) = WeaponType::k_sword;
    at(state, InventorySlot::k_weapon_1) = s;
    at(state, InventorySlot::k_weapon_2) = WeaponType::k_mortar;
    SwitchPartClearance const r =
        measureSwitchParts(state, InventorySlot::k_melee, InventorySlot::k_weapon_1, k_sample_mm);
    std::printf("[measured] heavy %s with mortar: %.1f\n", gunName(s).c_str(), r.least_mm);
    EXPECT_TRUE(std::isfinite(r.least_mm)) << r.least_mm;
    EXPECT_GT(r.least_mm, 0.0);
    EXPECT_EQ(r.first, s);
    EXPECT_EQ(r.second, WeaponType::k_mortar);
    EXPECT_EQ(r.below_zero_ms, 0);
}

// The promise over the shipped rows: no switch of the matrix interpenetrates for more than 50 ms.
TEST(SwitchPartsSmokeTest, EverySwitchOfTheShippedMatrixClipsForAtMostFiftyMs) {
    std::vector<Switch> const all = matrix();
    ASSERT_FALSE(all.empty());
    for (Switch const& c : all) {
        SCOPED_TRACE(c.label);
        SwitchPartClearance const r = measureSwitchParts(c.state, c.from, c.to, k_sample_mm);
        log(c, r);
        expectRelations(c, r);
        EXPECT_LE(r.below_zero_ms, k_promised_below_zero_ms);
    }
}

}  // namespace
}  // namespace unbound
