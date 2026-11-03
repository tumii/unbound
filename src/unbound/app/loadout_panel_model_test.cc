#include "src/unbound/app/loadout_panel_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_screen_row.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/sign_text.hpp"
#include "unbound/kinematics/weapon.hpp"

// loadoutPanelModel is a pure text-line builder over unbound/game/loadout_stats.hpp's LoadoutStats
// --
// every assertion below compares against LoadoutStats/the physics tables rather than a pinned
// literal, except the panel's own documented per-line text shape (the
// \detail on LoadoutPanelModel/loadoutPanelModel).
namespace unbound::app {
namespace {

bool anyLineContains(std::vector<std::string> const& lines, std::string const& needle) {
    return std::any_of(lines.begin(), lines.end(), [&](std::string const& line) {
        return line.find(needle) != std::string::npos;
    });
}

// -- suit_lines ---------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, SuitLinesFollowTheDocumentedOrderAndContentForAHeavyDefault) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.suit_lines.size(), 7u);
    EXPECT_EQ(model.suit_lines[0], stats.suit_name);
    EXPECT_EQ(model.suit_lines[1], "Hitpoints " + std::to_string(stats.armor_max));
    EXPECT_EQ(model.suit_lines[2], "Shield " + std::to_string(stats.shield_max));
    EXPECT_EQ(model.suit_lines[3], "Energy " + std::to_string(stats.energy_max) + " (+" +
                                       std::to_string(stats.energy_regen_per_s) + "/s)");
    // mass_kg's own decimal formatting isn't pinned by the header doc beyond "Mass <mass_kg> kg",
    // so only the integer part and the surrounding text are checked here.
    EXPECT_TRUE(model.suit_lines[4].starts_with("Mass "));
    EXPECT_TRUE(model.suit_lines[4].ends_with(" kg"));
    EXPECT_NE(model.suit_lines[4].find(std::to_string(static_cast<int>(stats.mass_kg))),
              std::string::npos);
    EXPECT_EQ(model.suit_lines[5], "Thrusters " + std::to_string(stats.thruster_count));
    EXPECT_EQ(model.suit_lines[6], "Weapon slots " + std::to_string(stats.weapon_slot_count));
}

// -- capacity_rows --------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, CapacityRowsMirrorCapacityPipRowsWithPositionAndCategoryLabels) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_none;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.capacity_rows.size(), stats.capacity_rows.size());
    bool saw_free = false;
    for (std::size_t i = 0; i < stats.capacity_rows.size(); ++i) {
        CapacityPipRow const& cap = stats.capacity_rows[i];
        std::string category;
        switch (cap.category) {
            case weapon::WeaponCategoryType::k_side_arm:
                category = "sidearm";
                break;
            case weapon::WeaponCategoryType::k_small:
                category = "small";
                break;
            case weapon::WeaponCategoryType::k_medium:
                category = "medium";
                break;
            case weapon::WeaponCategoryType::k_large:
                category = "large";
                break;
            default:
                FAIL() << "no melee/arm/none row";
        }
        std::string const number =
            cap.position.has_value()
                ? std::to_string(static_cast<int>(*cap.position) -
                                 static_cast<int>(InventorySlot::k_weapon_1) + 1)
                : std::string("-");
        saw_free = saw_free || !cap.position.has_value();
        EXPECT_EQ(model.capacity_rows[i].label, number + " " + category) << i;
        EXPECT_EQ(model.capacity_rows[i].pips, cap.pips) << i;
        EXPECT_EQ(model.capacity_rows[i].filled, cap.filled) << i;
    }
    EXPECT_TRUE(saw_free);
}

// -- weapon_cards ---------------------------------------------------------------------------------

WeaponCardView const* cardFor(LoadoutPanelModel const& model, InventorySlot slot) {
    for (WeaponCardView const& card : model.weapon_cards) {
        if (card.slot == slot) return &card;
    }
    return nullptr;
}

std::vector<std::string> cardTexts(WeaponCardView const& card) {
    std::vector<std::string> texts;
    for (StatLineView const& line : card.lines) texts.push_back(line.text);
    return texts;
}

// A splash weapon without a magazine (the mortar, the heavy default's own large-slot weapon): its
// card has a "splash" line and no "magazine" line.
TEST(LoadoutPanelModelTest, SplashWeaponCardShowsSplashLineButNoMagazineLine) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_4);
    ASSERT_NE(card, nullptr);
    EXPECT_FALSE(card->lines.empty());
    EXPECT_TRUE(anyLineContains(cardTexts(*card), "splash"));
    EXPECT_FALSE(anyLineContains(cardTexts(*card), "magazine"));
}

// An empty numbered position gets no card.
TEST(LoadoutPanelModelTest, EmptyPositionHasNoCard) {
    Loadout const light = defaultLoadout(suit::SuitType::k_light);
    ASSERT_EQ(light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    LoadoutScreenRow const row{"Light", light};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_3);
    EXPECT_EQ(cardFor(model, InventorySlot::k_weapon_3), nullptr);
}

// The melee card always exists; the default blade's card shows meleeStatLines minus its name line.
TEST(LoadoutPanelModelTest, BladeMeleeCardShowsMeleeStatLinesWithoutName) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> expected = meleeStatLines(weapon::WeaponType::k_melee);
    ASSERT_FALSE(expected.empty());
    expected.erase(expected.begin());
    EXPECT_EQ(cardTexts(*card), expected);
    EXPECT_TRUE(card->focused);
}

// The shock lance's melee card shows meleeStatLines minus its name line.
TEST(LoadoutPanelModelTest, ShockLanceMeleeCardShowsMeleeStatLinesWithoutName) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> expected = meleeStatLines(weapon::WeaponType::k_shock_lance);
    ASSERT_FALSE(expected.empty());
    expected.erase(expected.begin());
    EXPECT_EQ(cardTexts(*card), expected);
    EXPECT_FALSE(card->lines.empty());
}

// shots_per_second prints to two decimal places so rate *
// per-hit visibly agrees with dps for a slow-firing weapon.
TEST(LoadoutPanelModelTest, WeaponRateLinePrintsShotsPerSecondToTwoDecimalPlaces) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    std::size_t const large_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_TRUE(stats.weapons[large_index].has_value());

    std::ostringstream expected_rate;
    expected_rate << std::fixed << std::setprecision(2)
                  << stats.weapons[large_index]->shots_per_second;
    std::string const expected = "rate " + expected_rate.str() + "/s";

    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_4);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> const texts = cardTexts(*card);
    EXPECT_NE(std::find(texts.begin(), texts.end(), expected), texts.end()) << expected;
}

// Acceptance criterion 2: a heavy with mediums in positions 1 and 2 reads "1 medium" fully filled
// and "2 large" filled with a medium's pips.
TEST(LoadoutPanelModelTest, HeavyWithTwoMediumsLabelsMediumAndLargeRowsByPosition) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        loadout.weapons[static_cast<std::size_t>(s)] = weapon::WeaponType::k_none;
    }
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_m;
    LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);

    std::uint8_t const medium = capacityPipCount(weapon::WeaponCategoryType::k_medium);
    std::uint8_t const large = capacityPipCount(weapon::WeaponCategoryType::k_large);
    auto const find = [&](std::string const& label) {
        return std::find_if(model.capacity_rows.begin(), model.capacity_rows.end(),
                            [&](CapacityRowView const& r) { return r.label == label; });
    };
    auto const m = find("1 medium");
    ASSERT_NE(m, model.capacity_rows.end());
    EXPECT_EQ(m->pips, medium);
    EXPECT_EQ(m->filled, medium);
    auto const l = find("2 large");
    ASSERT_NE(l, model.capacity_rows.end());
    EXPECT_EQ(l->pips, large);
    EXPECT_EQ(l->filled, medium);
    EXPECT_NE(find("- sidearm"), model.capacity_rows.end());
    EXPECT_NE(find("- small"), model.capacity_rows.end());
}

// -- weapon_cards: presence, order, titles, focus ---------------------------------------------

std::vector<InventorySlot> expectedCardSlots(Loadout const& loadout) {
    std::vector<InventorySlot> slots{InventorySlot::k_melee};
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (loadout.weapons[static_cast<std::size_t>(s)] != weapon::WeaponType::k_none) {
            slots.push_back(s);
        }
    }
    if (armItem(loadout) == ArmItem::k_weapon) slots.push_back(InventorySlot::k_arm);
    return slots;
}

std::vector<InventorySlot> cardSlots(LoadoutPanelModel const& model) {
    std::vector<InventorySlot> slots;
    for (WeaponCardView const& card : model.weapon_cards) slots.push_back(card.slot);
    return slots;
}

std::string cardName(weapon::WeaponType w) { return std::string(weapon::describe(w).display_name); }

TEST(LoadoutPanelModelTest, OneCardPerOccupiedSlotInSlotOrderForEverySuitDefault) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout const loadout = defaultLoadout(s);
        LoadoutPanelModel const model = loadoutPanelModel({"Suit", loadout}, std::nullopt);
        EXPECT_EQ(cardSlots(model), expectedCardSlots(loadout)) << static_cast<int>(s);
    }
}

TEST(LoadoutPanelModelTest, ArmCardAppearsOnlyWhileTheArmItemIsAWeapon) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_grapple);
    EXPECT_EQ(cardFor(loadoutPanelModel({"Heavy", loadout}, std::nullopt), InventorySlot::k_arm),
              nullptr);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);
    WeaponCardView const* arm = cardFor(model, InventorySlot::k_arm);
    ASSERT_NE(arm, nullptr);
    EXPECT_EQ(arm->title, "Arm: " + cardName(weapon::WeaponType::k_railgun));
    EXPECT_EQ(model.weapon_cards.back().slot, InventorySlot::k_arm);
}

TEST(LoadoutPanelModelTest, CardTitlesUseMeleeLabelAndPositionNumbers) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);
    for (WeaponCardView const& card : model.weapon_cards) {
        std::string const name = cardName(loadout.weapons[static_cast<std::size_t>(card.slot)]);
        std::string label;
        if (card.slot == InventorySlot::k_melee) {
            label = "Melee";
        } else if (card.slot == InventorySlot::k_arm) {
            label = "Arm";
        } else {
            label = std::to_string(static_cast<int>(card.slot) -
                                   static_cast<int>(InventorySlot::k_weapon_1) + 1);
        }
        EXPECT_EQ(card.title, label + ": " + name);
        EXPECT_FALSE(card.preview);
    }
}

TEST(LoadoutPanelModelTest, NonMeleeCardLinesFollowTheDocumentedOrder) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    std::vector<std::string> const order{"dps ",     "splash dps ", "hits ",  "refill ",
                                         "per hit ", "knockback ",  "rate ",  "speed ",
                                         "splash ",  "magazine ",   "reload "};
    for (WeaponCardView const& card : model.weapon_cards) {
        if (card.slot == InventorySlot::k_melee) continue;
        std::size_t next = 0;
        for (StatLineView const& line : card.lines) {
            while (next < order.size() && !line.text.starts_with(order[next])) ++next;
            ASSERT_LT(next, order.size()) << card.title << ": " << line.text;
            EXPECT_FALSE(line.delta.has_value());
            EXPECT_EQ(line.sense, DeltaSense::k_neutral);
            ++next;
        }
        ASSERT_GE(card.lines.size(), 5u);
        EXPECT_TRUE(anyLineContains(cardTexts(card), "speed "));
        bool const has_mag = anyLineContains(cardTexts(card), "magazine ");
        EXPECT_EQ(has_mag, anyLineContains(cardTexts(card), "reload ")) << card.title;
    }
}

TEST(LoadoutPanelModelTest, OnlyTheFocusedSlotsCardIsFocused) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_1);
    for (WeaponCardView const& card : model.weapon_cards) {
        EXPECT_EQ(card.focused, card.slot == InventorySlot::k_weapon_1) << card.title;
    }
    for (WeaponCardView const& card : loadoutPanelModel(row, std::nullopt).weapon_cards) {
        EXPECT_FALSE(card.focused) << card.title;
    }
}

TEST(LoadoutPanelModelTest, FocusingASlotWithoutACardFocusesNothing) {
    Loadout const light = defaultLoadout(suit::SuitType::k_light);
    ASSERT_EQ(light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    LoadoutPanelModel const model = loadoutPanelModel({"Light", light}, InventorySlot::k_weapon_3);
    for (WeaponCardView const& card : model.weapon_cards) EXPECT_FALSE(card.focused);
}

// -- weapon_cards: preview and deltas -------------------------------------------------------------

// Every non-melee weapon that the live option filter offers for `slot`, other than `k_none`.
std::vector<weapon::WeaponType> offeredWeapons(Loadout const& loadout, InventorySlot slot) {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w == weapon::WeaponType::k_none) continue;
        if (weaponFitsLoadout(loadout, slot, w)) out.push_back(w);
    }
    return out;
}

std::string statKey(std::string const& text) {
    std::size_t const last_space_before_number = text.find_first_of("0123456789+-");
    return text.substr(0, last_space_before_number);
}

double statValue(std::string const& text) {
    return std::stod(text.substr(text.find_first_of("0123456789")));
}

StatLineView const* lineWithKey(WeaponCardView const& card, std::string const& key) {
    for (StatLineView const& line : card.lines) {
        if (statKey(line.text) == key) return &line;
    }
    return nullptr;
}

TEST(LoadoutPanelModelTest, PreviewingTheCurrentWeaponMarksThePreviewButGivesNoDeltas) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    weapon::WeaponType const current =
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)];
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutPanelModel const plain = loadoutPanelModel(row, std::nullopt);
    LoadoutPanelModel const model =
        loadoutPanelModel(row, std::nullopt, SlotPreview{InventorySlot::k_weapon_4, current});
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_4);
    WeaponCardView const* before = cardFor(plain, InventorySlot::k_weapon_4);
    ASSERT_NE(card, nullptr);
    ASSERT_NE(before, nullptr);
    EXPECT_TRUE(card->preview);
    EXPECT_EQ(card->title, before->title + " (preview)");
    EXPECT_EQ(cardTexts(*card), cardTexts(*before));
    for (StatLineView const& line : card->lines) {
        EXPECT_FALSE(line.delta.has_value()) << line.text;
        EXPECT_EQ(line.sense, DeltaSense::k_neutral) << line.text;
    }
    EXPECT_EQ(cardSlots(model), cardSlots(plain));
}

// For every offered replacement of an occupied position: the preview card shows the hovered
// weapon, and each line's delta is the signed difference of the displayed values, ASCII sign,
// with the documented better/worse direction (reload inverted).
TEST(LoadoutPanelModelTest, PreviewDeltasAreSignedDifferencesOfDisplayedValuesWithDirection) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutPanelModel const plain = loadoutPanelModel(row, std::nullopt);
    bool saw_better = false;
    bool saw_worse = false;
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_4}) {
        WeaponCardView const* before = cardFor(plain, slot);
        ASSERT_NE(before, nullptr);
        for (weapon::WeaponType const w : offeredWeapons(loadout, slot)) {
            LoadoutPanelModel const model =
                loadoutPanelModel(row, std::nullopt, SlotPreview{slot, w});
            WeaponCardView const* card = cardFor(model, slot);
            ASSERT_NE(card, nullptr);
            EXPECT_TRUE(card->preview);
            EXPECT_TRUE(card->title.ends_with(cardName(w) + " (preview)")) << card->title;
            for (StatLineView const& line : card->lines) {
                EXPECT_EQ(line.sense == DeltaSense::k_neutral, !line.delta.has_value())
                    << line.text;
                StatLineView const* old = lineWithKey(*before, statKey(line.text));
                if (old == nullptr) {
                    EXPECT_FALSE(line.delta.has_value()) << card->title << " " << line.text;
                    continue;
                }
                double const diff = statValue(line.text) - statValue(old->text);
                if (std::abs(diff) < 1e-9) {
                    EXPECT_FALSE(line.delta.has_value()) << card->title << " " << line.text;
                    continue;
                }
                ASSERT_TRUE(line.delta.has_value()) << card->title << " " << line.text;
                std::string const& d = *line.delta;
                ASSERT_FALSE(d.empty());
                EXPECT_EQ(d[0], diff > 0 ? '+' : '-') << d;
                EXPECT_NEAR(std::stod(d), diff, 1e-6) << card->title << " " << line.text;
                bool const lower_is_better = line.text.starts_with("reload ");
                DeltaSense const want =
                    (diff > 0) != lower_is_better ? DeltaSense::k_better : DeltaSense::k_worse;
                EXPECT_EQ(line.sense, want) << card->title << " " << line.text << " " << d;
                saw_better = saw_better || line.sense == DeltaSense::k_better;
                saw_worse = saw_worse || line.sense == DeltaSense::k_worse;
            }
        }
    }
    EXPECT_TRUE(saw_better);
    EXPECT_TRUE(saw_worse);
}

TEST(LoadoutPanelModelTest, PreviewDoesNotChangeOtherCardsOrBlocks) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutScreenRow const row{"Heavy", loadout};
    std::vector<weapon::WeaponType> const offered =
        offeredWeapons(loadout, InventorySlot::k_weapon_4);
    ASSERT_FALSE(offered.empty());
    LoadoutPanelModel const plain = loadoutPanelModel(row, InventorySlot::k_weapon_1);
    LoadoutPanelModel const model = loadoutPanelModel(
        row, InventorySlot::k_weapon_1, SlotPreview{InventorySlot::k_weapon_4, offered.front()});
    EXPECT_EQ(model.suit_lines, plain.suit_lines);
    EXPECT_EQ(model.arm_lines, plain.arm_lines);
    EXPECT_EQ(model.grenade_lines, plain.grenade_lines);
    EXPECT_EQ(model.warning, plain.warning);
    ASSERT_EQ(model.capacity_rows.size(), plain.capacity_rows.size());
    for (std::size_t i = 0; i < model.capacity_rows.size(); ++i) {
        EXPECT_EQ(model.capacity_rows[i].label, plain.capacity_rows[i].label);
        EXPECT_EQ(model.capacity_rows[i].filled, plain.capacity_rows[i].filled);
    }
    ASSERT_EQ(cardSlots(model), cardSlots(plain));
    for (std::size_t i = 0; i < model.weapon_cards.size(); ++i) {
        if (model.weapon_cards[i].slot == InventorySlot::k_weapon_4) continue;
        EXPECT_EQ(model.weapon_cards[i].title, plain.weapon_cards[i].title);
        EXPECT_EQ(cardTexts(model.weapon_cards[i]), cardTexts(plain.weapon_cards[i]));
        EXPECT_EQ(model.weapon_cards[i].focused, plain.weapon_cards[i].focused);
    }
}

TEST(LoadoutPanelModelTest, PreviewingNoneRemovesThatSlotsCard) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutScreenRow const row{"Heavy", loadout};
    ASSERT_NE(cardFor(loadoutPanelModel(row, std::nullopt), InventorySlot::k_weapon_1), nullptr);
    LoadoutPanelModel const model = loadoutPanelModel(
        row, std::nullopt, SlotPreview{InventorySlot::k_weapon_1, weapon::WeaponType::k_none});
    EXPECT_EQ(cardFor(model, InventorySlot::k_weapon_1), nullptr);
    std::vector<InventorySlot> expected = expectedCardSlots(loadout);
    std::erase(expected, InventorySlot::k_weapon_1);
    EXPECT_EQ(cardSlots(model), expected);
}

TEST(LoadoutPanelModelTest, PreviewIntoAnEmptySlotInsertsACardInSlotOrderWithoutDeltas) {
    Loadout empty_first = defaultLoadout(suit::SuitType::k_heavy);
    empty_first.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_none;
    std::vector<weapon::WeaponType> const offered =
        offeredWeapons(empty_first, InventorySlot::k_weapon_1);
    ASSERT_FALSE(offered.empty());
    LoadoutScreenRow const row{"Heavy", empty_first};
    for (weapon::WeaponType const w : offered) {
        LoadoutPanelModel const model =
            loadoutPanelModel(row, std::nullopt, SlotPreview{InventorySlot::k_weapon_1, w});
        Loadout with = empty_first;
        with.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
        EXPECT_EQ(cardSlots(model), expectedCardSlots(with));
        WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_1);
        ASSERT_NE(card, nullptr);
        EXPECT_TRUE(card->preview);
        EXPECT_EQ(card->title, "1: " + cardName(w) + " (preview)");
        EXPECT_FALSE(card->lines.empty());
        for (StatLineView const& line : card->lines) {
            EXPECT_FALSE(line.delta.has_value()) << line.text;
            EXPECT_EQ(line.sense, DeltaSense::k_neutral) << line.text;
        }
    }
}

// The knockback line is a "more is better" line.
TEST(LoadoutPanelModelTest, PreviewWithMoreKnockbackIsBetterAndLessIsWorse) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutScreenRow const row{"Heavy", loadout};
    bool saw_more = false;
    bool saw_less = false;
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_4}) {
        weapon::WeaponType const occupant = loadout.weapons[static_cast<std::size_t>(slot)];
        ASSERT_NE(occupant, weapon::WeaponType::k_none);
        double const before = std::round(weaponStats(occupant).knockback_ns);
        for (weapon::WeaponType const w : offeredWeapons(loadout, slot)) {
            double const after = std::round(weaponStats(w).knockback_ns);
            if (after == before) continue;
            LoadoutPanelModel const model =
                loadoutPanelModel(row, std::nullopt, SlotPreview{slot, w});
            WeaponCardView const* card = cardFor(model, slot);
            ASSERT_NE(card, nullptr);
            StatLineView const* line = lineWithKey(*card, "knockback ");
            ASSERT_NE(line, nullptr) << card->title;
            ASSERT_TRUE(line->delta.has_value()) << line->text;
            if (after > before) {
                saw_more = true;
                EXPECT_TRUE(line->delta->starts_with("+")) << *line->delta;
                EXPECT_EQ(line->sense, DeltaSense::k_better) << line->text;
            } else {
                saw_less = true;
                EXPECT_TRUE(line->delta->starts_with("-")) << *line->delta;
                EXPECT_EQ(line->sense, DeltaSense::k_worse) << line->text;
            }
        }
    }
    EXPECT_TRUE(saw_more);
    EXPECT_TRUE(saw_less);
}

TEST(LoadoutPanelModelTest, RangedCardsKnockbackLineFollowsThePerHitLine) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    for (WeaponCardView const& card : loadoutPanelModel(row, std::nullopt).weapon_cards) {
        if (card.slot == InventorySlot::k_melee) continue;
        auto const per_hit = std::ranges::find_if(
            card.lines, [](StatLineView const& l) { return l.text.starts_with("per hit "); });
        ASSERT_NE(per_hit, card.lines.end()) << card.title;
        ASSERT_NE(per_hit + 1, card.lines.end()) << card.title;
        EXPECT_TRUE((per_hit + 1)->text.starts_with("knockback ")) << (per_hit + 1)->text;
        EXPECT_TRUE((per_hit + 1)->text.ends_with(" N\xC2\xB7s")) << (per_hit + 1)->text;
    }
}

TEST(LoadoutPanelModelTest, BladeCardHasTwoLines) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    EXPECT_EQ(card->lines.size(), 2u);
}

// Acceptance 3: every non-melee card line is weaponStats(w) printed at the documented precision.
std::string fmt(double v, int decimals) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
    return buf;
}

std::vector<std::string> expectedWeaponLines(WeaponStats const& w) {
    std::vector<std::string> lines;
    if (w.dps != 0) lines.push_back("dps " + fmt(w.dps, 0));
    if (w.splash_dps != 0) lines.push_back("splash dps " + fmt(w.splash_dps, 0));
    if (w.pouch_refill_s != 0) {
        std::string hits = "hits ";
        for (std::size_t i = 0; i < w.hits_to_kill.size(); ++i) {
            hits += (i > 0 ? "/" : "") + std::to_string(w.hits_to_kill[i]);
        }
        lines.push_back(hits);
        lines.push_back("refill " + fmt(w.pouch_refill_s, 0) + " s");
    }
    lines.push_back("per hit " + std::to_string(std::llround(w.shot_damage)));
    lines.push_back("knockback " + std::to_string(std::llround(w.knockback_ns)) + " N\xC2\xB7s");
    lines.push_back("rate " + fmt(w.shots_per_second, 2) + "/s");
    lines.push_back("speed " + fmt(w.muzzle_speed_kph, 0) + " km/h");
    if (w.splash_radius_m != 0) lines.push_back("splash " + fmt(w.splash_radius_m, 1) + " m");
    if (w.magazine != 0) {
        lines.push_back("magazine " + std::to_string(w.magazine));
        lines.push_back("reload " + fmt(w.magazine_reload_s, 1) + " s");
    }
    return lines;
}

// Checks every non-melee card of `loadout` against LoadoutStats; returns how many it checked.
int checkCardLinesMatchWeaponStats(Loadout const& loadout) {
    LoadoutStats const stats = loadoutStats(loadout);
    LoadoutPanelModel const model = loadoutPanelModel({"Suit", loadout}, std::nullopt);
    int checked = 0;
    for (WeaponCardView const& card : model.weapon_cards) {
        if (card.slot == InventorySlot::k_melee) continue;
        auto const& entry = stats.weapons[static_cast<std::size_t>(card.slot)];
        EXPECT_TRUE(entry.has_value()) << card.title;
        if (!entry.has_value()) continue;
        EXPECT_EQ(cardTexts(card), expectedWeaponLines(*entry)) << card.title;
        ++checked;
    }
    return checked;
}

TEST(LoadoutPanelModelTest, EveryCardLineIsWeaponStatsAtTheDocumentedPrecision) {
    int checked = 0;
    bool saw_arm = false;
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        // Full loadout: each position filled in turn from the live option filter, arm weapon on.
        Loadout full = defaultLoadout(s);
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            if (!suitHasSlot(full.suit, slot)) continue;
            full.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_none;
            std::vector<weapon::WeaponType> const offered = offeredWeapons(full, slot);
            if (!offered.empty()) full.weapons[static_cast<std::size_t>(slot)] = offered.back();
        }
        setArmItem(full, ArmItem::k_weapon);
        std::vector<weapon::WeaponType> const arm = offeredWeapons(full, InventorySlot::k_arm);
        if (!arm.empty()) {
            full.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm.front();
            saw_arm = saw_arm || cardFor(loadoutPanelModel({"Suit", full}, std::nullopt),
                                         InventorySlot::k_arm) != nullptr;
        }
        checked += checkCardLinesMatchWeaponStats(full);

        // Every weapon each slot offers, one at a time over the suit's default.
        Loadout const base = defaultLoadout(s);
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            if (!suitHasSlot(base.suit, slot)) continue;
            Loadout cleared = base;
            cleared.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_none;
            for (weapon::WeaponType const w : offeredWeapons(cleared, slot)) {
                Loadout with = cleared;
                with.weapons[static_cast<std::size_t>(slot)] = w;
                checked += checkCardLinesMatchWeaponStats(with);
            }
        }
    }
    EXPECT_TRUE(saw_arm);
    EXPECT_GT(checked, 0);
}

// The light default's small position, holding `w`.
Loadout lightWithSmall(weapon::WeaponType w) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
    return loadout;
}

Loadout lightWithArmWeapon(weapon::WeaponType w) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    return loadout;
}

// The text of `card` up to its "per hit" line, which every ranged card has.
std::vector<std::string> linesBeforePerHit(WeaponCardView const& card) {
    std::vector<std::string> out;
    for (StatLineView const& line : card.lines) {
        if (line.text.starts_with("per hit ")) return out;
        out.push_back(line.text);
    }
    ADD_FAILURE() << card.title << " has no per hit line";
    return out;
}

TEST(LoadoutPanelModelTest, ADiscCardOpensWithDpsThenSplashDps) {
    weapon::WeaponType const disc = weapon::WeaponType::k_disc_launcher_s;
    WeaponStats const stats = weaponStats(disc);
    LoadoutPanelModel const model =
        loadoutPanelModel({"Light", lightWithSmall(disc)}, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_2);
    ASSERT_NE(card, nullptr);
    EXPECT_EQ(linesBeforePerHit(*card),
              (std::vector<std::string>{"dps " + fmt(stats.dps, 0),
                                        "splash dps " + fmt(stats.splash_dps, 0)}));
}

TEST(LoadoutPanelModelTest, AChaingunCardOpensWithTheOneDps) {
    weapon::WeaponType const chaingun = weapon::WeaponType::k_chaingun_s;
    LoadoutPanelModel const model =
        loadoutPanelModel({"Light", lightWithSmall(chaingun)}, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_2);
    ASSERT_NE(card, nullptr);
    EXPECT_EQ(linesBeforePerHit(*card),
              std::vector<std::string>{"dps " + fmt(weaponStats(chaingun).dps, 0)});
}

TEST(LoadoutPanelModelTest, ARailgunCardHasHitsAndRefillAndNoDpsLine) {
    weapon::WeaponType const railgun = weapon::WeaponType::k_railgun;
    WeaponStats const stats = weaponStats(railgun);
    LoadoutPanelModel const model =
        loadoutPanelModel({"Light", lightWithArmWeapon(railgun)}, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_arm);
    ASSERT_NE(card, nullptr);
    std::string hits = "hits ";
    for (std::size_t i = 0; i < stats.hits_to_kill.size(); ++i) {
        hits += (i > 0 ? "/" : "") + std::to_string(stats.hits_to_kill[i]);
    }
    EXPECT_EQ(linesBeforePerHit(*card),
              (std::vector<std::string>{hits, "refill " + fmt(stats.pouch_refill_s, 0) + " s"}));
}

// Previews every pair of blast rows a heavy's positions offer: "splash dps" is a more-is-better
// line, matched against "splash dps" and never against the "splash" radius line.
TEST(LoadoutPanelModelTest, PreviewWithMoreSplashDpsIsBetterAndLessIsWorse) {
    bool saw_more = false;
    bool saw_less = false;
    Loadout const base = defaultLoadout(suit::SuitType::k_heavy);
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (!suitHasSlot(base.suit, slot)) continue;
        Loadout cleared = base;
        cleared.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_none;
        for (weapon::WeaponType const occupant : offeredWeapons(cleared, slot)) {
            if (weaponStats(occupant).splash_dps == 0) continue;
            Loadout with = cleared;
            with.weapons[static_cast<std::size_t>(slot)] = occupant;
            double const before = std::stod(fmt(weaponStats(occupant).splash_dps, 0));
            for (weapon::WeaponType const w : offeredWeapons(with, slot)) {
                if (weaponStats(w).splash_dps == 0) continue;
                double const after = std::stod(fmt(weaponStats(w).splash_dps, 0));
                LoadoutPanelModel const model =
                    loadoutPanelModel({"Heavy", with}, std::nullopt, SlotPreview{slot, w});
                WeaponCardView const* card = cardFor(model, slot);
                ASSERT_NE(card, nullptr);
                StatLineView const* line = lineWithKey(*card, "splash dps ");
                ASSERT_NE(line, nullptr) << card->title;
                if (after == before) {
                    EXPECT_FALSE(line->delta.has_value()) << line->text;
                    continue;
                }
                ASSERT_TRUE(line->delta.has_value()) << line->text;
                (after > before ? saw_more : saw_less) = true;
                EXPECT_EQ(line->delta->front(), after > before ? '+' : '-') << *line->delta;
                EXPECT_EQ(line->sense, after > before ? DeltaSense::k_better : DeltaSense::k_worse)
                    << line->text;
            }
        }
    }
    EXPECT_TRUE(saw_more);
    EXPECT_TRUE(saw_less);
}

// A row with a blast previewed over one without: "splash dps" exists on one side only.
TEST(LoadoutPanelModelTest, SplashDpsPresentOnOneSideHasNoDelta) {
    Loadout const loadout = lightWithSmall(weapon::WeaponType::k_chaingun_s);
    ASSERT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_2,
                                  weapon::WeaponType::k_disc_launcher_s));
    LoadoutPanelModel const model = loadoutPanelModel(
        {"Light", loadout}, std::nullopt,
        SlotPreview{InventorySlot::k_weapon_2, weapon::WeaponType::k_disc_launcher_s});
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_2);
    ASSERT_NE(card, nullptr);
    StatLineView const* line = lineWithKey(*card, "splash dps ");
    ASSERT_NE(line, nullptr);
    EXPECT_FALSE(line->delta.has_value());
    EXPECT_EQ(line->sense, DeltaSense::k_neutral);
}

// The railgun previewed over another arm weapon: hits never has a delta, and refill exists on one
// side only.
TEST(LoadoutPanelModelTest, RailgunPreviewHasNoDeltaOnHitsOrRefill) {
    Loadout const loadout = lightWithArmWeapon(weapon::WeaponType::k_disc_launcher_s);
    ASSERT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_railgun));
    LoadoutPanelModel const model =
        loadoutPanelModel({"Light", loadout}, std::nullopt,
                          SlotPreview{InventorySlot::k_arm, weapon::WeaponType::k_railgun});
    WeaponCardView const* card = cardFor(model, InventorySlot::k_arm);
    ASSERT_NE(card, nullptr);
    for (std::string const key : {"hits ", "refill "}) {
        StatLineView const* line = lineWithKey(*card, key);
        ASSERT_NE(line, nullptr) << key;
        EXPECT_FALSE(line->delta.has_value()) << key;
        EXPECT_EQ(line->sense, DeltaSense::k_neutral) << key;
    }
}

// What follows `prefix` on the line starting with it, or empty without such a line.
std::string valueAfter(std::vector<std::string> const& lines, std::string const& prefix) {
    for (std::string const& line : lines) {
        if (line.starts_with(prefix)) return line.substr(prefix.size());
    }
    return {};
}

// Every slot row a heavy can carry: the card and the sign print one number, or neither prints
// any, and the card's "%.0f" agrees with the rounding of the sign and the browser's Math.round.
TEST(LoadoutPanelModelTest, CardAndSignRoundEveryDpsToOneNumber) {
    int checked = 0;
    Loadout const base = defaultLoadout(suit::SuitType::k_heavy);
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (!suitHasSlot(base.suit, slot)) continue;
        Loadout cleared = base;
        cleared.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_none;
        for (weapon::WeaponType const w : offeredWeapons(cleared, slot)) {
            Loadout with = cleared;
            with.weapons[static_cast<std::size_t>(slot)] = w;
            LoadoutPanelModel const model = loadoutPanelModel({"Heavy", with}, std::nullopt);
            WeaponCardView const* card = cardFor(model, slot);
            ASSERT_NE(card, nullptr);
            std::vector<std::string> const texts = cardTexts(*card);
            std::vector<std::string> const sign =
                signLines(SignContent{.source = SignSource::k_weapon_stats, .weapon = w});
            EXPECT_EQ(valueAfter(texts, "dps "), valueAfter(sign, "DPS ")) << card->title;
            EXPECT_EQ(valueAfter(texts, "splash dps "), valueAfter(sign, "SPLASH DPS "))
                << card->title;
            WeaponStats const stats = weaponStats(w);
            EXPECT_EQ(fmt(stats.dps, 0), std::to_string(std::llround(stats.dps))) << card->title;
            EXPECT_EQ(fmt(stats.splash_dps, 0), std::to_string(std::llround(stats.splash_dps)))
                << card->title;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(LoadoutPanelModelTest, CardAndSignShowTheSameRailgunHitsAndRefill) {
    weapon::WeaponType const railgun = weapon::WeaponType::k_railgun;
    LoadoutPanelModel const model =
        loadoutPanelModel({"Light", lightWithArmWeapon(railgun)}, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_arm);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> const texts = cardTexts(*card);
    std::vector<std::string> const sign =
        signLines(SignContent{.source = SignSource::k_weapon_stats, .weapon = railgun});
    EXPECT_FALSE(valueAfter(texts, "hits ").empty());
    EXPECT_EQ(valueAfter(texts, "hits "), valueAfter(sign, "HITS "));
    std::string refill = valueAfter(sign, "REFILL ");
    ASSERT_TRUE(refill.ends_with(" S")) << refill;
    refill.back() = 's';
    EXPECT_EQ(valueAfter(texts, "refill "), refill);
}

// A magazine weapon previewed over a non-magazine occupant: its magazine and reload lines exist on
// one side only and carry no delta.
TEST(LoadoutPanelModelTest, LinesPresentOnOnlyOneSideHaveNoDelta) {
    bool ran = false;
    Loadout const base = defaultLoadout(suit::SuitType::k_heavy);
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (ran || !suitHasSlot(base.suit, slot)) continue;
        Loadout cleared = base;
        cleared.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_none;
        for (weapon::WeaponType const occupant : offeredWeapons(cleared, slot)) {
            if (ran || weaponStats(occupant).magazine != 0) continue;
            Loadout with = cleared;
            with.weapons[static_cast<std::size_t>(slot)] = occupant;
            for (weapon::WeaponType const w : offeredWeapons(with, slot)) {
                if (ran || weaponStats(w).magazine == 0) continue;
                LoadoutPanelModel const model =
                    loadoutPanelModel({"Heavy", with}, std::nullopt, SlotPreview{slot, w});
                WeaponCardView const* card = cardFor(model, slot);
                ASSERT_NE(card, nullptr);
                StatLineView const* mag = lineWithKey(*card, "magazine ");
                StatLineView const* reload = lineWithKey(*card, "reload ");
                ASSERT_NE(mag, nullptr);
                ASSERT_NE(reload, nullptr);
                EXPECT_FALSE(mag->delta.has_value());
                EXPECT_EQ(mag->sense, DeltaSense::k_neutral);
                EXPECT_FALSE(reload->delta.has_value());
                EXPECT_EQ(reload->sense, DeltaSense::k_neutral);
                ran = true;
            }
        }
    }
    EXPECT_TRUE(ran) << "no magazine weapon offered over a non-magazine occupant";
}

TEST(LoadoutPanelModelTest, MeleePreviewShowsTheHoveredMeleeWithoutDeltas) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    ASSERT_TRUE(
        weaponFitsLoadout(loadout, InventorySlot::k_melee, weapon::WeaponType::k_shock_lance));
    LoadoutPanelModel const model =
        loadoutPanelModel({"Heavy", loadout}, InventorySlot::k_melee,
                          SlotPreview{InventorySlot::k_melee, weapon::WeaponType::k_shock_lance});
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    EXPECT_TRUE(card->preview);
    EXPECT_TRUE(card->focused);
    EXPECT_EQ(card->title, "Melee: " + cardName(weapon::WeaponType::k_shock_lance) + " (preview)");
    std::vector<std::string> expected = meleeStatLines(weapon::WeaponType::k_shock_lance);
    ASSERT_FALSE(expected.empty());
    expected.erase(expected.begin());
    EXPECT_EQ(cardTexts(*card), expected);
    for (StatLineView const& line : card->lines) {
        EXPECT_FALSE(line.delta.has_value());
        EXPECT_EQ(line.sense, DeltaSense::k_neutral);
    }
}

// -- grenade_lines --------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, GrenadeLinesAreTheChassisThenPayloadDescriptionForTheGrenadeArm) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setArmItem(loadout, ArmItem::k_grenade);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky,
                                               weapon::PayloadType::k_shock));
    LoadoutPanelModel const model = loadoutPanelModel({"Medium", loadout}, std::nullopt);
    ASSERT_EQ(model.grenade_lines.size(), 3u);
    EXPECT_EQ(model.grenade_lines[0], grenadeChassisDescription(weapon::ImpactBehavior::k_sticky));
    EXPECT_EQ(model.grenade_lines[1], grenadePayloadDescription(weapon::PayloadType::k_shock));
    EXPECT_EQ(model.grenade_lines[2],
              grenadeBlastLine(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock));
}

TEST(LoadoutPanelModelTest, GrenadeLinesFollowTheRowsOwnGrenade) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_grenade);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact,
                                               weapon::PayloadType::k_impulse));
    LoadoutPanelModel const model = loadoutPanelModel({"Light", loadout}, std::nullopt);
    ASSERT_EQ(model.grenade_lines.size(), 3u);
    EXPECT_EQ(model.grenade_lines[0], grenadeChassisDescription(weapon::ImpactBehavior::k_impact));
    EXPECT_EQ(model.grenade_lines[1], grenadePayloadDescription(weapon::PayloadType::k_impulse));
    EXPECT_EQ(model.grenade_lines[2],
              grenadeBlastLine(weapon::ImpactBehavior::k_impact, weapon::PayloadType::k_impulse));
}

TEST(LoadoutPanelModelTest, GrenadeLinesAreEmptyForEveryOtherArmItem) {
    for (ArmItem const item :
         {ArmItem::k_protector_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        setArmItem(loadout, item);
        if (item == ArmItem::k_weapon) {
            loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
                weapon::WeaponType::k_railgun;
        }
        LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);
        EXPECT_TRUE(model.grenade_lines.empty()) << static_cast<int>(item);
    }
}

// -- warning ----------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, WarningAbsentWhenArmItemIsTheUtilityGrenade) {
    LoadoutScreenRow const row{"Light",
                               defaultLoadout(suit::SuitType::k_light)};  // arm_item defaults
                                                                          // to k_grenade
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    EXPECT_FALSE(model.warning.has_value());
}

TEST(LoadoutPanelModelTest, WarningPresentAndEqualToKArmFlagWarningWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutScreenRow const row{"Light", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    ASSERT_TRUE(model.warning.has_value());
    EXPECT_EQ(*model.warning, k_arm_flag_warning);
}

}  // namespace
}  // namespace unbound::app
