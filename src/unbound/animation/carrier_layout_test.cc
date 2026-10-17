// The carrier-pair promise model (carrier_layout.hpp): the table's layout, the reach sets, the
// consistency of the model's rest, folded and key poses with carrierArmPoses (A4), the key
// violations on the table's key (none), hand-made breaks that give their named kind, sorting and
// determinism, and the table layout's pair violations as a [measured] log (not promised: the
// pasted layouts leave pair violations on every suit).

#include "src/unbound/animation/carrier_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(100'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<CarrierPairId, 2> k_pairs = {CarrierPairId::k_small, CarrierPairId::k_medium};

double lengthMm(Length v) { return v.numerical_value_in(mm); }

JointLimitTable const& bakedTable(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> const k_tables = [] {
        std::array<std::optional<JointLimitTable>, 3> tables;
        std::array<char const*, 3> const files = {"src/unbound/animation/joint_limits_light.jlt",
                                                  "src/unbound/animation/joint_limits_medium.jlt",
                                                  "src/unbound/animation/joint_limits_heavy.jlt"};
        for (std::size_t i = 0; i < files.size(); ++i) {
            std::ifstream in(files[i], std::ios::binary);
            EXPECT_TRUE(in.good()) << files[i];
            std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
            std::vector<std::byte> bytes(chars.size());
            std::memcpy(bytes.data(), chars.data(), chars.size());
            tables[i] = parseJointLimitTable(std::span<std::byte const>(bytes));
        }
        return tables;
    }();
    auto const& table = k_tables[static_cast<std::size_t>(suit)];
    EXPECT_TRUE(table.has_value());
    return *table;
}

bool hasPair(suit::SuitType suit, CarrierPairId pair) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    return pair == CarrierPairId::k_small ? cap.small > 0 : cap.medium > 0;
}

Category carrierOf(CarrierPairId pair) {
    return pair == CarrierPairId::k_small ? Category::k_small : Category::k_medium;
}

std::string label(suit::SuitType suit, CarrierPairId pair) {
    return std::string(suit::name(suit)) +
           (pair == CarrierPairId::k_small ? " small pair" : " medium pair");
}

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
// below `carrier` are taken by fillers in lower positions. nullopt when the positions run out.
std::optional<std::pair<SlotWeapons, InventorySlot>> placedOn(suit::SuitType suit,
                                                              weapon::WeaponType w,
                                                              Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < capacityOf(suit, static_cast<Category>(c)); ++n) {
            if (position > static_cast<std::size_t>(InventorySlot::k_weapon_4)) return std::nullopt;
            weapons[position++] = firstOf(static_cast<Category>(c));
        }
    }
    if (position > static_cast<std::size_t>(InventorySlot::k_weapon_4)) return std::nullopt;
    weapons[position] = w;
    auto const slot = static_cast<InventorySlot>(position);
    if (carrierClass(suit, weapons, slot) != carrier) return std::nullopt;
    return std::pair{weapons, slot};
}

// The model state of `suit` (`armLayoutState(suit, 0)`) with `weapons`, `current` and the
// previous slot `previous`, switched `t` of the current slot's switch ago (settled for t >= 1).
/// \brief A model state and its presentation (the previous slot).
struct ModelState {
    PlayerState state;
    AgentPresentation presentation;
};

ModelState modelState(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current,
                      InventorySlot previous, double t) {
    PlayerState state = armLayoutState(suit, 0.0);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(previous);
    std::int64_t const duration = toNanos(slotSwitchDuration(suit, weapons, current));
    std::int64_t const ago =
        t >= 1.0 ? 10 * duration : std::llround(static_cast<double>(duration) * t);
    state.live.slots.switched_at = k_now - ago * ns;
    return ModelState{state, presentation};
}

// The two members of `pair` in `poses` (`[0]` left, `[1]` right).
std::array<CarrierArmPose, 2> membersOf(CarrierArmPoses const& poses, CarrierPairId pair) {
    std::array<CarrierArmPose, 2> members{};
    for (std::size_t i = 0; i < poses.count; ++i) {
        CarrierArmPose const& arm = poses.arms[i];
        if (arm.carrier != carrierOf(pair)) continue;
        members[arm.side == BodySide::k_left ? 0 : 1] = arm;
    }
    return members;
}

void expectSamePose(CarrierArmPose const& model, CarrierArmPose const& runtime) {
    EXPECT_EQ(model.carrier, runtime.carrier);
    EXPECT_EQ(model.side, runtime.side);
    ASSERT_EQ(model.segment_count, runtime.segment_count);
    EXPECT_EQ(model.holding, runtime.holding);
    for (std::size_t k = 0; k <= model.segment_count; ++k) {
        EXPECT_LE(lengthMm(magnitude(model.joint[k] - runtime.joint[k])), 1e-6) << "joint " << k;
    }
    for (std::size_t k = 0; k < model.segment_count; ++k) {
        EXPECT_LE(lengthMm(magnitude(model.link_end[k] - runtime.link_end[k])), 1e-6)
            << "link end " << k;
    }
}

constexpr double k_deg = 3.14159265358979323846 / 180.0;

CarrierArmPoses runtimePoses(ModelState const& model, double pitch_deg) {
    return carrierArmPoses(model.state, armLayoutAim(model.state.spawn.suit_type, 0.0), k_now,
                           BodyMotion{.torso_pitch = pitch_deg * k_deg}, model.presentation);
}

bool isKeyKind(CarrierViolationKind k) {
    return k == CarrierViolationKind::k_hand_reach || k == CarrierViolationKind::k_hand_limits ||
           k == CarrierViolationKind::k_hand_limb || k == CarrierViolationKind::k_hand_gun ||
           k == CarrierViolationKind::k_key_gun_body;
}

bool hasKind(std::vector<CarrierViolation> const& v, CarrierViolationKind kind) {
    return std::any_of(v.begin(), v.end(),
                       [&](CarrierViolation const& x) { return x.kind == kind; });
}

// Whether `pair` of `layout` keeps the pair clauses on `k_suit_geometries` (`pairHolds`), the
// precondition of the family predicates.
bool admissible(CarrierLayout const& layout, suit::SuitType suit, CarrierPairId pair) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    bool const small = pair == CarrierPairId::k_small;
    return detail::pairHolds(p,
                             derivedCarrierPair(p, 1, small ? layout.small : layout.medium,
                                                small ? k_small_pair_link : k_medium_pair_link),
                             small ? k_small_pair_link : k_medium_pair_link);
}

// --- the table's layout and the reach sets ---

TEST(SuitCarrierLayoutTest, IsTheInputRowsPairsAndKey) {
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        suit::SuitType const suit = k_suits[i];
        CarrierLayout const layout = suitCarrierLayout(suit);
        auto const& row = k_suit_geometry_inputs[static_cast<std::size_t>(suit)];
        EXPECT_EQ(layout.small, row.small_pair) << suit::name(suit);
        EXPECT_EQ(layout.medium, row.medium_pair) << suit::name(suit);
        EXPECT_EQ(layout.key, row.handover) << suit::name(suit);
    }
}

TEST(CarrierReachSetTest, IsEveryGunOfThePairsClassesInTypeOrderButTheBallLauncher) {
    for (suit::SuitType const suit : k_suits) {
        for (CarrierPairId const pair : k_pairs) {
            SCOPED_TRACE(label(suit, pair));
            std::vector<weapon::WeaponType> const set = carrierReachSet(suit, pair);
            if (!hasPair(suit, pair)) {
                EXPECT_TRUE(set.empty());
                continue;
            }
            std::vector<weapon::WeaponType> want;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                if (w == weapon::WeaponType::k_ball_launcher) continue;
                Category const c = weapon::category(w);
                bool const in = c == Category::k_side_arm || c == Category::k_small ||
                                (pair == CarrierPairId::k_medium && c == Category::k_medium);
                if (in) want.push_back(w);
            }
            EXPECT_EQ(set, want);
        }
    }
}

TEST(CarrierTorsoPitchesTest, AreTheRangesEndsAndZeroAscending) {
    EXPECT_EQ(k_carrier_torso_pitches[0], static_cast<I32>(k_torso_pitch_range.min));
    EXPECT_EQ(k_carrier_torso_pitches[1], 0);
    EXPECT_EQ(k_carrier_torso_pitches[2], static_cast<I32>(k_torso_pitch_range.max));
    EXPECT_TRUE(std::is_sorted(k_carrier_torso_pitches.begin(), k_carrier_torso_pitches.end()));
}

// --- A4: the model's poses are carrierArmPoses' ---

TEST(CarrierLayoutPoseTest, RestPosesAreCarrierArmPosesWithTheGunStowedAndAnotherSlotCurrent) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        CarrierLayout const layout = suitCarrierLayout(suit);
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            for (weapon::WeaponType const w : carrierReachSet(suit, pair)) {
                auto const placed = placedOn(suit, w, carrierOf(pair));
                if (!placed) continue;
                ModelState const state = modelState(suit, placed->first, InventorySlot::k_melee,
                                                    InventorySlot::k_melee, 1.0);
                for (I32 const pitch : k_carrier_torso_pitches) {
                    SCOPED_TRACE(label(suit, pair) + " " + std::string(weapon::name(w)) +
                                 " pitch " + std::to_string(pitch));
                    auto const model =
                        carrierLayoutPose(layout, suit, pair, w, SwingKey::k_stow, true, pitch);
                    auto const runtime = membersOf(runtimePoses(state, pitch), pair);
                    for (std::size_t m = 0; m < 2; ++m) expectSamePose(model[m], runtime[m]);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(CarrierLayoutPoseTest, FoldedPosesAreCarrierArmPosesWithThePairEmpty) {
    for (suit::SuitType const suit : k_suits) {
        CarrierLayout const layout = suitCarrierLayout(suit);
        SlotWeapons empty{};
        empty.fill(weapon::WeaponType::k_none);
        empty[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
        ModelState const state =
            modelState(suit, empty, InventorySlot::k_melee, InventorySlot::k_melee, 1.0);
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            for (I32 const pitch : k_carrier_torso_pitches) {
                SCOPED_TRACE(label(suit, pair) + " pitch " + std::to_string(pitch));
                // `w` is not read when folded; two different values give the same poses.
                auto const model = carrierLayoutPose(layout, suit, pair, weapon::WeaponType::k_none,
                                                     SwingKey::k_stow, false, pitch);
                auto const other =
                    carrierLayoutPose(layout, suit, pair, carrierReachSet(suit, pair)[0],
                                      SwingKey::k_stow, false, pitch);
                auto const runtime = membersOf(runtimePoses(state, pitch), pair);
                for (std::size_t m = 0; m < 2; ++m) {
                    EXPECT_FALSE(model[m].holding);
                    expectSamePose(model[m], runtime[m]);
                    expectSamePose(other[m], model[m]);
                }
            }
        }
    }
}

// k_hand_over at t = 1/2 of an equip from the melee slot (the right member holds, the left is
// folded); k_hand_back at t = 1/2 of an unequip to the melee slot (the left member holds).
TEST(CarrierLayoutPoseTest, KeyPosesAreCarrierArmPosesAtHalfAnEquipAndAnUnequipFromTheMeleeSlot) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        CarrierLayout const layout = suitCarrierLayout(suit);
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            for (weapon::WeaponType const w : carrierReachSet(suit, pair)) {
                auto const placed = placedOn(suit, w, carrierOf(pair));
                if (!placed) continue;
                for (SwingKey const key : {SwingKey::k_hand_over, SwingKey::k_hand_back}) {
                    bool const equip = key == SwingKey::k_hand_over;
                    ModelState const state = modelState(
                        suit, placed->first, equip ? placed->second : InventorySlot::k_melee,
                        equip ? InventorySlot::k_melee : placed->second, 0.5);
                    ASSERT_EQ(equip ? slotSwitchProgress(state.state, k_now)
                                    : slotStowProgress(state.state, state.presentation, k_now),
                              0.5);
                    for (I32 const pitch : k_carrier_torso_pitches) {
                        SCOPED_TRACE(label(suit, pair) + " " + std::string(weapon::name(w)) +
                                     (equip ? " hand over" : " hand back") + " pitch " +
                                     std::to_string(pitch));
                        // `holding` is not read at a key.
                        auto const model =
                            carrierLayoutPose(layout, suit, pair, w, key, true, pitch);
                        auto const same =
                            carrierLayoutPose(layout, suit, pair, w, key, false, pitch);
                        auto const runtime = membersOf(runtimePoses(state, pitch), pair);
                        std::size_t const folded = equip ? 0 : 1;
                        EXPECT_FALSE(model[folded].holding);
                        for (std::size_t m = 0; m < 2; ++m) {
                            expectSamePose(model[m], runtime[m]);
                            expectSamePose(same[m], model[m]);
                        }
                        ++checked;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- keyViolations ---

TEST(KeyViolationsTest, TheTablesKeyHasNoneOnAnySuit) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<CarrierViolation> const v =
            keyViolations(bakedTable(suit), suitCarrierLayout(suit).key, suit);
        EXPECT_TRUE(v.empty()) << suit::name(suit) << ": " << v.size() << " key violations";
    }
}

TEST(KeyViolationsTest, AKeyFourHundredAheadIsOutOfTheHandsReach) {
    for (suit::SuitType const suit : k_suits) {
        HandoverKey const far{.lead = 400 * mm, .rise = 0 * mm};
        std::vector<CarrierViolation> const v = keyViolations(bakedTable(suit), far, suit);
        EXPECT_TRUE(hasKind(v, CarrierViolationKind::k_hand_reach)) << suit::name(suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end())) << suit::name(suit);
        for (CarrierViolation const& x : v) {
            EXPECT_TRUE(isKeyKind(x.kind));
            EXPECT_EQ(x.member, BodySide::k_center);
            EXPECT_TRUE(x.key == SwingKey::k_hand_over || x.key == SwingKey::k_hand_back);
            EXPECT_TRUE(hasPair(suit, x.pair));
            std::vector<weapon::WeaponType> const set = carrierReachSet(suit, x.pair);
            EXPECT_NE(std::find(set.begin(), set.end(), x.weapon), set.end());
            EXPECT_NE(std::find(k_carrier_torso_pitches.begin(), k_carrier_torso_pitches.end(),
                                x.torso_pitch_deg),
                      k_carrier_torso_pitches.end());
            if (x.kind != CarrierViolationKind::k_key_gun_body) EXPECT_EQ(x.obstacle, 0u);
        }
    }
}

TEST(KeyViolationsTest, IsDeterministic) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    HandoverKey const far{.lead = 400 * mm, .rise = 0 * mm};
    EXPECT_EQ(keyViolations(bakedTable(suit), far, suit),
              keyViolations(bakedTable(suit), far, suit));
}

// --- k_link_pair obstacles ---

// A folded stack's bars lie two thicknesses apart, so no folded member crosses itself (obstacle
// 2); the obstacle is 0, 1 or 2, and 1 (the other pair) only when the other pair is checked and
// present.
TEST(CarrierPairFamilyViolationsTest,
     LinkPairObstaclesAreInRangeAndAFoldedStackDoesNotCrossItself) {
    for (suit::SuitType const suit : k_suits) {
        CarrierLayout const layout = suitCarrierLayout(suit);
        bool const both =
            hasPair(suit, CarrierPairId::k_small) && hasPair(suit, CarrierPairId::k_medium);
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            for (bool const other : {false, true}) {
                for (CarrierStateFamily const family :
                     {CarrierStateFamily::k_rest, CarrierStateFamily::k_folded,
                      CarrierStateFamily::k_key}) {
                    std::vector<CarrierViolation> const v =
                        carrierPairFamilyViolations(layout, suit, pair, family, other);
                    for (CarrierViolation const& x : v) {
                        if (x.kind != CarrierViolationKind::k_link_pair) continue;
                        SCOPED_TRACE(label(suit, pair));
                        EXPECT_LE(x.obstacle, 2u);
                        if (x.obstacle == 1) EXPECT_TRUE(other && both);
                        if (family == CarrierStateFamily::k_folded) EXPECT_NE(x.obstacle, 2u);
                    }
                }
            }
        }
    }
}

// --- hand-made breaks of the link families ---

TEST(CarrierPairFamilyViolationsTest, ThreeLinksOfSixtyLeaveTheStowsUnreached) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            CarrierLayout layout = suitCarrierLayout(suit);
            CarrierPairLayout& p = pair == CarrierPairId::k_small ? layout.small : layout.medium;
            p.segment_count = 3;
            p.segment_length = 60 * mm;
            SCOPED_TRACE(label(suit, pair));
            if (!admissible(layout, suit, pair)) {
                std::printf("[measured] %s: three links of 60 mm break the pair clauses\n",
                            label(suit, pair).c_str());
                continue;
            }
            // The keys beside the hips lie far below the pack's side edge; a stow may lie close
            // enough to the waypoint to stay in reach, so the rest family alone is not enough.
            std::vector<CarrierViolation> v =
                carrierPairFamilyViolations(layout, suit, pair, CarrierStateFamily::k_rest, false);
            EXPECT_TRUE(std::is_sorted(v.begin(), v.end()));
            std::vector<CarrierViolation> const keys =
                carrierPairFamilyViolations(layout, suit, pair, CarrierStateFamily::k_key, false);
            EXPECT_TRUE(std::is_sorted(keys.begin(), keys.end()));
            v.insert(v.end(), keys.begin(), keys.end());
            EXPECT_TRUE(hasKind(v, CarrierViolationKind::k_unreached));
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Stand-off index 23 is the candidate turned 12 * 15 = 180 degrees from `n_0` (`-Q.forward` made
// orthogonal to the reach line), so its stand-off points forward, into the body and the pack.
TEST(CarrierPairFamilyViolationsTest, ARestStandoffPointingIntoTheChestHitsTheBodyOrThePack) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            CarrierLayout layout = suitCarrierLayout(suit);
            CarrierPairLayout& p = pair == CarrierPairId::k_small ? layout.small : layout.medium;
            p.rest_standoff = k_carrier_standoff_count - 1;
            SCOPED_TRACE(label(suit, pair));
            ASSERT_TRUE(admissible(layout, suit, pair));
            std::vector<CarrierViolation> const v =
                carrierPairFamilyViolations(layout, suit, pair, CarrierStateFamily::k_rest, false);
            EXPECT_TRUE(hasKind(v, CarrierViolationKind::k_link_body) ||
                        hasKind(v, CarrierViolationKind::k_link_pack));
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(CarrierPairFamilyViolationsTest, EntriesAreOfTheFamilysPairAndKindsSortedAndDeterministic) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    CarrierLayout const layout = suitCarrierLayout(suit);
    for (CarrierPairId const pair : k_pairs) {
        for (CarrierStateFamily const family :
             {CarrierStateFamily::k_rest, CarrierStateFamily::k_folded,
              CarrierStateFamily::k_key}) {
            std::vector<CarrierViolation> const v =
                carrierPairFamilyViolations(layout, suit, pair, family, true);
            EXPECT_EQ(v, carrierPairFamilyViolations(layout, suit, pair, family, true));
            EXPECT_TRUE(std::is_sorted(v.begin(), v.end()));
            EXPECT_EQ(std::adjacent_find(v.begin(), v.end()), v.end());
            for (CarrierViolation const& x : v) {
                EXPECT_EQ(x.pair, pair);
                EXPECT_FALSE(isKeyKind(x.kind));
                EXPECT_NE(x.member, BodySide::k_center);
                if (family == CarrierStateFamily::k_folded) {
                    EXPECT_EQ(x.weapon, weapon::WeaponType::k_none);
                    EXPECT_EQ(x.key, SwingKey::k_stow);
                } else if (family == CarrierStateFamily::k_rest) {
                    EXPECT_EQ(x.key, SwingKey::k_stow);
                } else {
                    EXPECT_NE(x.key, SwingKey::k_stow);
                }
            }
        }
    }
}

// --- A3 on the table's layouts: measured, not promised ---

// carrierPairViolations is the sorted union of the family and key lists; its count per suit is
// logged (stop condition (2): the pasted layouts leave pair violations), grouped by pair, state
// family and kind.
TEST(CarrierPairViolationsTest, TheTablesLayoutIsTheUnionOfItsFamiliesAndKeysAndItsCountIsLogged) {
    constexpr std::array<char const*, 13> k_kind_names = {
        "unreached", "link_body", "link_pack",   "link_orb",   "link_stow",
        "link_arm",  "link_pair", "link_human",  "hand_reach", "hand_limits",
        "hand_limb", "hand_gun",  "key_gun_body"};
    for (suit::SuitType const suit : k_suits) {
        CarrierLayout const layout = suitCarrierLayout(suit);
        JointLimitTable const& table = bakedTable(suit);
        std::vector<CarrierViolation> const all = carrierPairViolations(table, layout, suit);
        std::vector<CarrierViolation> want = keyViolations(table, layout.key, suit);
        for (CarrierPairId const pair : k_pairs) {
            if (!hasPair(suit, pair)) continue;
            for (CarrierStateFamily const family :
                 {CarrierStateFamily::k_rest, CarrierStateFamily::k_folded,
                  CarrierStateFamily::k_key}) {
                std::vector<CarrierViolation> const f =
                    carrierPairFamilyViolations(layout, suit, pair, family, true);
                want.insert(want.end(), f.begin(), f.end());
            }
        }
        std::sort(want.begin(), want.end());
        EXPECT_EQ(all, want) << suit::name(suit);
        EXPECT_TRUE(std::is_sorted(all.begin(), all.end()));
        std::map<std::string, std::size_t> groups;
        for (CarrierViolation const& x : all) {
            ++groups[std::string(x.pair == CarrierPairId::k_small ? "small " : "medium ") +
                     k_kind_names[static_cast<std::size_t>(x.kind)]];
        }
        std::string const name(suit::name(suit));
        std::printf("[measured] carrier-pair-violations %s: %zu\n", name.c_str(), all.size());
        for (auto const& [group, n] : groups) {
            std::printf("[measured]   %s %s: %zu\n", name.c_str(), group.c_str(), n);
        }
    }
}

}  // namespace
}  // namespace unbound
