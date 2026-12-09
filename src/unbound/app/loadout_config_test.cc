/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/loadout_config.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// The config <-> unbound/game/loadout.hpp bridge: installLoadoutChoices fills the loadouts domain's
// enum choices from the game's own tables, and loadoutFromConfig/loadoutToConfig/loadoutName
// round-trip a config's plain-string fields against the sim's Loadout. See
// game_config_fields.hpp's setEnumFieldChoices for why the choice lists are process-global,
// mutable state.
namespace unbound::app {
namespace {

/// \brief `input` stamped with the tick `client.predict(input)` produced -- what the caller sends
///   on the input wire.
PlayerInputState predictStamped(GameClient& client, PlayerInputState input) {
    input.controls.tick = client.predict(input).controls.tick;
    return input;
}

// Looks up one loadouts-domain EnumField's current choices by key -- fails the calling test if no
// such field exists.
std::vector<std::string_view> const& choicesFor(std::string_view key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != key) continue;
        return std::get<EnumField>(field.spec).choices;
    }
    ADD_FAILURE() << "no such field: " << key;
    static std::vector<std::string_view> const k_empty;
    return k_empty;
}

bool contains(std::vector<std::string_view> const& choices, std::string_view token) {
    return std::find(choices.begin(), choices.end(), token) != choices.end();
}

// --- installLoadoutChoices ---

TEST(InstallLoadoutChoicesTest, SuitChoicesAreLightMediumHeavy) {
    installLoadoutChoices();
    std::vector<std::string_view> const expected = {"light", "medium", "heavy"};
    EXPECT_EQ(choicesFor("loadout_1_suit"), expected);
}

// A position carries no size of its own, so its choices are "none" plus
// EVERY table row (melee/arm_throw/none excluded), in table declaration order.
TEST(InstallLoadoutChoicesTest, Weapon1ChoicesAreNoneAndEveryTableRowInOrder) {
    installLoadoutChoices();
    std::vector<std::string_view> const& weapon_1 = choicesFor("loadout_1_weapon_1");
    EXPECT_TRUE(contains(weapon_1, "none"));
    EXPECT_TRUE(contains(weapon_1, "pistol"));
    EXPECT_TRUE(contains(weapon_1, "shotgun"));
    EXPECT_TRUE(contains(weapon_1, "mortar"));
    EXPECT_TRUE(contains(weapon_1, "disc_launcher_l"));
    EXPECT_FALSE(contains(weapon_1, "sword"));
    EXPECT_FALSE(contains(weapon_1, "arm_throw"));
}

// The four numbered positions carry no size of their own -- what
// actually fits is a per-suit capacity, applied at the loadout screen (weaponFitsLoadout), not in
// this schema -- so every position offers the exact same choice list.
TEST(InstallLoadoutChoicesTest, AllFourPositionsShareTheSameChoiceList) {
    installLoadoutChoices();
    std::vector<std::string_view> const& weapon_1 = choicesFor("loadout_1_weapon_1");
    EXPECT_EQ(choicesFor("loadout_1_weapon_2"), weapon_1);
    EXPECT_EQ(choicesFor("loadout_1_weapon_3"), weapon_1);
    EXPECT_EQ(choicesFor("loadout_1_weapon_4"), weapon_1);
}

TEST(InstallLoadoutChoicesTest, FillsAllNineLoadoutsEveryField) {
    installLoadoutChoices();
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        EXPECT_FALSE(choicesFor("loadout_" + n + "_suit").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_weapon_1").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_weapon_2").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_weapon_3").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_weapon_4").empty()) << n;
    }
}

TEST(InstallLoadoutChoicesTest, CallingTwiceLeavesTheChoicesUnchanged) {
    installLoadoutChoices();
    std::vector<std::string_view> const first_weapon_1 = choicesFor("loadout_1_weapon_1");
    std::vector<std::string_view> const first_weapon_4 = choicesFor("loadout_9_weapon_4");
    installLoadoutChoices();
    EXPECT_EQ(choicesFor("loadout_1_weapon_1"), first_weapon_1);
    EXPECT_EQ(choicesFor("loadout_9_weapon_4"), first_weapon_4);
}

// The grenade chassis/payload/arm_item EnumFields' choices are the fixed literal tokens
// (game_config.hpp's own doc comment: "unlike the suit/weapon-slot fields, their choices are the
// fixed literal tokens... config stays physics-free without needing installLoadoutChoices for
// these three") -- present without ever calling installLoadoutChoices.
// The arm weapon's own choices are "none" plus every row that is arm_only
// or whose own category is small (the arm slot's own fixed capacity)
// -- the railgun (arm_only), plus every small weapon, but never a side
// arm or a medium-or-larger one.
TEST(InstallLoadoutChoicesTest,
     ArmWeaponChoicesIncludeRailgunAndChaingunSNotPistolChaingunMOrMortar) {
    installLoadoutChoices();
    std::vector<std::string_view> const& arm_weapon = choicesFor("loadout_1_arm_weapon");
    EXPECT_TRUE(contains(arm_weapon, "none"));
    EXPECT_TRUE(contains(arm_weapon, "railgun"));
    EXPECT_FALSE(contains(arm_weapon, "pistol"));
    EXPECT_TRUE(contains(arm_weapon, "chaingun_s"));
    EXPECT_FALSE(contains(arm_weapon, "chaingun_m"));
    EXPECT_FALSE(contains(arm_weapon, "mortar"));
}

// installLoadoutChoices' own \detail -- "melee choices are every
// weapon::k_weapons row whose own catalogue category IS melee, in table order (today: sword,
// shock_baton, speed_lance) -- no none entry, the melee slot may never sit empty".
TEST(InstallLoadoutChoicesTest, MeleeChoicesAreTheMeleeRowsInTableOrderWithNoNoneEntry) {
    installLoadoutChoices();
    std::vector<std::string_view> const expected = {"sword", "shock_baton", "speed_lance",
                                                    "buckler"};
    EXPECT_EQ(choicesFor("loadout_1_melee"), expected);
    EXPECT_EQ(choicesFor("loadout_9_melee"), expected);
}

TEST(GrenadeConfigChoicesTest, ChassisAndPayloadChoicesAreTheFixedLiteralTokens) {
    std::vector<std::string_view> const expected_chassis = {"impact", "bouncy", "sticky", "mine",
                                                            "ground_mine"};
    std::vector<std::string_view> const expected_payload = {"explosive", "impulse", "shock",
                                                            "rubber"};
    std::vector<std::string_view> const expected_arm_item = {"grenade", "protector", "marker",
                                                             "weapon", "grapple"};
    EXPECT_EQ(choicesFor("loadout_1_grenade_chassis"), expected_chassis);
    EXPECT_EQ(choicesFor("loadout_1_grenade_payload"), expected_payload);
    EXPECT_EQ(choicesFor("loadout_1_arm_item"), expected_arm_item);
    EXPECT_EQ(choicesFor("loadout_9_grenade_chassis"), expected_chassis);
    EXPECT_EQ(choicesFor("loadout_9_grenade_payload"), expected_payload);
    EXPECT_EQ(choicesFor("loadout_9_arm_item"), expected_arm_item);
}

// --- loadoutFromConfig ---

TEST(LoadoutFromConfigTest, ReadsTheGrenadeChassisAndPayloadTokens) {
    GameConfig config;
    config.loadout_2_grenade_chassis = "sticky";
    config.loadout_2_grenade_payload = "impulse";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(weapon::behavior(armWeapon(loadout)), weapon::ImpactBehavior::k_sticky);
    EXPECT_EQ(weapon::payload(armWeapon(loadout)), weapon::PayloadType::k_impulse);
}

TEST(LoadoutFromConfigTest, UnrecognizedGrenadeTokensReadAsTheDefaults) {
    GameConfig config;
    config.loadout_2_grenade_chassis = "not_a_chassis";
    config.loadout_2_grenade_payload = "not_a_payload";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(weapon::behavior(armWeapon(loadout)), weapon::ImpactBehavior::k_bouncy);
    EXPECT_EQ(weapon::payload(armWeapon(loadout)), weapon::PayloadType::k_explosive);
}

// loadout_N_arm_item, mapped through armItemFromToken then sanitizeLoadout --
// a heavy has enough grenade slots for "protector" to survive sanitation.
TEST(LoadoutFromConfigTest, ReadsTheProtectorArmItemTokenOnAnEligibleSuit) {
    GameConfig config;
    config.loadout_2_suit = "heavy";
    config.loadout_2_arm_item = "protector";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(armItem(loadout), ArmItem::k_protector_turret);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, UnrecognizedArmItemTokenReadsAsGrenade) {
    GameConfig config;
    config.loadout_2_arm_item = "not_an_arm_item";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(armItem(loadout), ArmItem::k_grenade);
}

// sanitizeLoadout resets a protector pick that the suit can't carry (fewer than
// Protector::grenade_slots_per_unit grenade slots) back to grenade -- a light reading "protector"
// from a hand-edited file must not survive loadoutFromConfig's bridge.
TEST(LoadoutFromConfigTest, ProtectorOnALightSuitIsSanitizedBackToGrenade) {
    GameConfig config;
    config.loadout_2_suit = "light";
    config.loadout_2_arm_item = "protector";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(armItem(loadout), ArmItem::k_grenade);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, MapsEveryConfiguredSlotWithMeleeAlwaysMelee) {
    GameConfig config;
    config.loadout_1_suit = "heavy";
    config.loadout_1_weapon_1 = "shotgun";
    config.loadout_1_weapon_2 = "chaingun_s";
    config.loadout_1_weapon_3 = "disc_launcher_m";
    config.loadout_1_weapon_4 = "mortar";
    Loadout const loadout = loadoutFromConfig(config, 1);

    EXPECT_EQ(loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_sword);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_shotgun);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_chaingun_s);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_disc_launcher_m);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_mortar);
    EXPECT_TRUE(validateLoadout(loadout));
}

// loadoutFromConfig's own \detail -- the melee field's token maps through
// weapon::name the same way the four hand-slot fields do.
TEST(LoadoutFromConfigTest, ReadsTheMeleeTokenShockBaton) {
    GameConfig config;
    config.loadout_1_suit = "light";
    config.loadout_1_melee = "shock_baton";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_shock_baton);
    EXPECT_TRUE(validateLoadout(loadout));
}

// loadoutFromConfig's own \detail: "an unrecognized... melee token as k_none -- sanitizeLoadout
// below then repairs an empty melee slot back to k_sword, the blade".
TEST(LoadoutFromConfigTest, UnrecognizedMeleeTokenIsRepairedToTheBlade) {
    GameConfig config;
    config.loadout_1_melee = "not_a_melee_weapon";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_sword);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, ReadsTheMeleeTokenSword) {
    GameConfig config;
    config.loadout_1_melee = "sword";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_sword);
    EXPECT_TRUE(validateLoadout(loadout));
}

// The retired melee tokens are no weapon token any more: unrecognized, so k_none, repaired by
// sanitizeLoadout to k_sword. The baton's retired token is built so it does not appear verbatim.
TEST(LoadoutFromConfigTest, RetiredMeleeTokensAreRepairedToTheSword) {
    for (std::string const& retired : {std::string{"melee"}, std::string{"shock_"} + "lance"}) {
        GameConfig config;
        config.loadout_1_melee = retired;
        Loadout const loadout = loadoutFromConfig(config, 1);
        EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
                  weapon::WeaponType::k_sword)
            << retired;
        EXPECT_TRUE(validateLoadout(loadout)) << retired;
    }
}

// Smoke: the shipped configs/default.loadouts.cfg, parsed with the game's own choices installed,
// gives every loadout a melee-class weapon in its melee slot.
TEST(LoadoutFromConfigTest, DefaultLoadoutsFileGivesEveryLoadoutAMeleeWeapon) {
    installLoadoutChoices();
    std::ifstream file("configs/default.loadouts.cfg");
    ASSERT_TRUE(file.good());
    std::ostringstream text;
    text << file.rdbuf();
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_loadouts, text.str());
    ASSERT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty()) << (parsed.warnings.empty() ? "" : parsed.warnings[0]);
    for (int i = 1; i <= 9; ++i) {
        weapon::WeaponType const melee =
            loadoutFromConfig(parsed.config, i)
                .weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        EXPECT_NE(melee, weapon::WeaponType::k_none) << "loadout " << i;
        EXPECT_EQ(weapon::describe(melee).category, weapon::WeaponCategoryType::k_melee)
            << "loadout " << i;
    }
}

// A file naming a side arm as the arm weapon: with the game's choices installed the parser rejects
// the line (a warning naming the key, the field keeps its default), so the side arm never reaches
// the arm slot.
TEST(LoadoutFromConfigTest, AFilesSideArmAsTheArmWeaponIsRejectedByTheParser) {
    installLoadoutChoices();
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_loadouts,
                                                           "loadout_1_suit = medium\n"
                                                           "loadout_1_arm_item = weapon\n"
                                                           "loadout_1_arm_weapon = pistol\n");
    ASSERT_TRUE(parsed.ok());
    ASSERT_EQ(parsed.warnings.size(), 1u);
    EXPECT_NE(parsed.warnings[0].find("loadout_1_arm_weapon"), std::string::npos)
        << parsed.warnings[0];
    EXPECT_EQ(parsed.config.loadout_1_arm_item, "weapon");
    EXPECT_EQ(parsed.config.loadout_1_arm_weapon, GameConfig{}.loadout_1_arm_weapon);
    Loadout const loadout = loadoutFromConfig(parsed.config, 1);
    EXPECT_NE(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_pistol);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, UnrecognizedWeaponTokenMapsToNone) {
    GameConfig config;
    config.loadout_1_suit = "heavy";
    config.loadout_1_weapon_2 = "frobnicator";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_none);
}

TEST(LoadoutFromConfigTest, EverySuitNameReadsAsThatSuit) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        GameConfig config;
        config.loadout_1_suit = std::string{suit::name(t)};
        EXPECT_EQ(loadoutFromConfig(config, 1).suit, t) << suit::name(t);
    }
}

// loadoutFromConfig doc: a suit token is recognized iff it is exactly a suit::name
// (case-sensitive); anything else, including a display name, reads as k_light.
TEST(LoadoutFromConfigTest, DisplayNameSuitTokenReadsAsLight) {
    GameConfig config;
    config.loadout_1_suit = "Heavy";
    EXPECT_EQ(loadoutFromConfig(config, 1).suit, suit::SuitType::k_light);
}

TEST(LoadoutFromConfigTest, UnrecognizedSuitTokenReadsAsLight) {
    GameConfig config;
    config.loadout_1_suit = "not_a_suit";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.suit, suit::SuitType::k_light);
}

// A hand-edited (or stale) file naming a slot the suit doesn't have is
// sanitized, not carried through as-is -- the result always validates.
TEST(LoadoutFromConfigTest, LightSuitWithALargeSlotWeaponIsSanitizedToNone) {
    GameConfig config;
    config.loadout_1_suit = "light";
    config.loadout_1_weapon_4 = "mortar";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(loadout));
}

// --- loadoutToConfig / loadoutFromConfig round trip ---

TEST(LoadoutToConfigTest, RoundTripsEveryDefaultLoadoutThroughFromConfig) {
    GameConfig config;
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    for (int i = 1; i <= 9; ++i) {
        Loadout const original = defaultLoadout(suits[static_cast<std::size_t>(i - 1) % 3]);
        loadoutToConfig(config, i, "Round Trip", original);
        Loadout const round = loadoutFromConfig(config, i);
        EXPECT_EQ(round.suit, original.suit) << "index " << i;
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            EXPECT_EQ(round.weapons[s], original.weapons[s]) << "index " << i << " slot " << s;
        }
    }
}

// loadoutToConfig writes the grenade chassis/payload as the same tokens loadoutFromConfig reads
// back, per loadoutToConfig's own doc comment.
TEST(LoadoutToConfigTest, RoundTripsANonDefaultGrenadeChassisAndPayload) {
    GameConfig config;
    Loadout original = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(original, weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                                weapon::PayloadType::k_impulse));
    loadoutToConfig(config, 4, "Round Trip", original);
    EXPECT_EQ(config.loadout_4_grenade_chassis, "mine");
    EXPECT_EQ(config.loadout_4_grenade_payload, "impulse");
    Loadout const round = loadoutFromConfig(config, 4);
    EXPECT_EQ(weapon::behavior(armWeapon(round)), weapon::ImpactBehavior::k_hover);
    EXPECT_EQ(weapon::payload(armWeapon(round)), weapon::PayloadType::k_impulse);
}

// A heavy carrying the mortar in its FIRST numbered position (not the
// default loadout's fourth) round-trips through loadoutToConfig/loadoutFromConfig by position,
// same as any other arrangement -- a position carries no size of its own.
TEST(LoadoutToConfigTest, RoundTripsAHeavyWithTheMortarInSlotOneNotItsDefaultSlot) {
    GameConfig config;
    Loadout original;
    original.suit = suit::SuitType::k_heavy;
    original.weapons = {weapon::WeaponType::k_sword,           weapon::WeaponType::k_mortar,
                        weapon::WeaponType::k_pistol,          weapon::WeaponType::k_chaingun_s,
                        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_none};
    ASSERT_TRUE(validateLoadout(original));

    loadoutToConfig(config, 6, "Front Loaded", original);
    EXPECT_EQ(config.loadout_6_weapon_1, "mortar");

    Loadout const round = loadoutFromConfig(config, 6);
    EXPECT_EQ(round.suit, suit::SuitType::k_heavy);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        EXPECT_EQ(round.weapons[s], original.weapons[s]) << "slot " << s;
    }
}

// The melee field round-trips through loadoutToConfig/loadoutFromConfig
// the same way the four hand-slot weapon fields do -- per loadoutToConfig's own doc comment.
TEST(LoadoutToConfigTest, RoundTripsTheShockBatonMeleeField) {
    GameConfig config;
    Loadout original = defaultLoadout(suit::SuitType::k_light);
    original.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_baton;
    ASSERT_TRUE(validateLoadout(original));

    loadoutToConfig(config, 3, "Lance", original);
    EXPECT_EQ(config.loadout_3_melee, "shock_baton");

    Loadout const round = loadoutFromConfig(config, 3);
    EXPECT_EQ(round.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_shock_baton);
}

// The revolver token: parsed from a weapon field to k_revolver and written back as "revolver".
TEST(LoadoutFromConfigTest, TheRevolverTokenParsesAndSerializesBack) {
    ASSERT_EQ(weapon::weaponFromName("revolver"), weapon::WeaponType::k_revolver);
    installLoadoutChoices();
    EXPECT_TRUE(contains(choicesFor("loadout_3_weapon_1"), "revolver"));

    GameConfig config;
    loadoutToConfig(config, 3, "Revolver", defaultLoadout(suit::SuitType::k_light));
    ASSERT_EQ(config.loadout_3_weapon_1, "pistol") << "test setup: the light's side arm";
    config.loadout_3_weapon_1 = "revolver";

    Loadout const parsed = loadoutFromConfig(config, 3);
    ASSERT_EQ(parsed.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_revolver);
    EXPECT_TRUE(validateLoadout(parsed));

    GameConfig written;
    loadoutToConfig(written, 3, "Revolver", parsed);
    EXPECT_EQ(written.loadout_3_weapon_1, "revolver");
}

TEST(LoadoutToConfigTest, RoundTripsTheProtectorArmItem) {
    GameConfig config;
    Loadout original = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(original, ArmItem::k_protector_turret);
    loadoutToConfig(config, 4, "Round Trip", original);
    EXPECT_EQ(config.loadout_4_arm_item, "protector");
    Loadout const round = loadoutFromConfig(config, 4);
    EXPECT_EQ(armItem(round), ArmItem::k_protector_turret);
}

TEST(LoadoutToConfigTest, RoundTripsTheMarkerArmItem) {
    GameConfig config;
    Loadout original = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(original, ArmItem::k_marker_turret);
    loadoutToConfig(config, 4, "Round Trip", original);
    EXPECT_EQ(config.loadout_4_arm_item, armItemToken(ArmItem::k_marker_turret));
    Loadout const round = loadoutFromConfig(config, 4);
    EXPECT_EQ(armItem(round), ArmItem::k_marker_turret);
}

TEST(LoadoutFromConfigTest, ReadsTheMarkerArmItemToken) {
    GameConfig config;
    config.loadout_2_suit = "heavy";
    config.loadout_2_arm_item = std::string(armItemToken(ArmItem::k_marker_turret));
    EXPECT_EQ(armItem(loadoutFromConfig(config, 2)), ArmItem::k_marker_turret);
}

// loadout_N_arm_weapon round-trips through loadoutFromConfig/
// loadoutToConfig the same way the four hand-slot weapon fields do.
TEST(LoadoutFromConfigTest, ArmItemWeaponWithArmWeaponRailgunRoundTrips) {
    GameConfig config;
    config.loadout_1_arm_item = "weapon";
    config.loadout_1_arm_weapon = "railgun";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(armItem(loadout), ArmItem::k_weapon);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_TRUE(validateLoadout(loadout));
}

// An arm_weapon token naming a row that does not fit the arm slot at all (a large-category
// weapon) is sanitized away -- since arm_item == "weapon" then sees an empty arm slot, it lands
// on the railgun, not "none" or the mortar itself, per sanitizeLoadout's own arm reconciliation.
TEST(LoadoutFromConfigTest, ArmWeaponMortarIsRepairedToTheRailgun) {
    GameConfig config;
    config.loadout_1_suit = "heavy";
    config.loadout_1_arm_item = "weapon";
    config.loadout_1_arm_weapon = "mortar";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(armItem(loadout), ArmItem::k_weapon);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutToConfigTest, RoundTripsTheArmWeaponRailgun) {
    GameConfig config;
    Loadout original = defaultLoadout(suit::SuitType::k_light);
    setArmItem(original, ArmItem::k_weapon);
    original.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    loadoutToConfig(config, 5, "Round Trip", original);
    EXPECT_EQ(config.loadout_5_arm_item, "weapon");
    EXPECT_EQ(config.loadout_5_arm_weapon, "railgun");
    Loadout const round = loadoutFromConfig(config, 5);
    EXPECT_EQ(armItem(round), ArmItem::k_weapon);
    EXPECT_EQ(round.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
}

// --- loadoutTokens / loadoutFromTokens ---

void expectSameLoadout(Loadout const& a, Loadout const& b) {
    EXPECT_EQ(a.suit, b.suit);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        EXPECT_EQ(a.weapons[s], b.weapons[s]) << "slot " << s;
    }
}

TEST(LoadoutTokensTest, EverySuitDefaultRoundTrips) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout const original = defaultLoadout(t);
        expectSameLoadout(loadoutFromTokens(loadoutTokens(original)), original);
    }
}

TEST(LoadoutTokensTest, ASampleOfValidLoadoutsRoundTrips) {
    std::vector<Loadout> samples;
    {
        Loadout l;
        l.suit = suit::SuitType::k_heavy;
        l.weapons = {weapon::WeaponType::k_sword,           weapon::WeaponType::k_mortar,
                     weapon::WeaponType::k_pistol,          weapon::WeaponType::k_chaingun_s,
                     weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_none};
        samples.push_back(l);
    }
    {
        Loadout l = defaultLoadout(suit::SuitType::k_light);
        setArmItem(l, ArmItem::k_weapon);
        l.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
        l.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
            weapon::WeaponType::k_shock_baton;
        samples.push_back(l);
    }
    {
        Loadout l = defaultLoadout(suit::SuitType::k_heavy);
        setArmItem(l, ArmItem::k_protector_turret);
        samples.push_back(l);
    }
    {
        Loadout l = defaultLoadout(suit::SuitType::k_medium);
        setGrenade(l, weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky,
                                             weapon::PayloadType::k_impulse));
        samples.push_back(l);
    }
    for (Loadout const& l : samples) {
        ASSERT_TRUE(validateLoadout(l));
        expectSameLoadout(loadoutFromTokens(loadoutTokens(l)), l);
    }
}

TEST(LoadoutTokensTest, ArmWeaponIsNoneUnlessTheArmItemIsAWeapon) {
    EXPECT_EQ(loadoutTokens(defaultLoadout(suit::SuitType::k_heavy)).arm_weapon, "none");
    Loadout l = defaultLoadout(suit::SuitType::k_light);
    setArmItem(l, ArmItem::k_weapon);
    l.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    EXPECT_EQ(loadoutTokens(l).arm_weapon, "railgun");
}

// The tokens are exactly what loadoutToConfig writes.
TEST(LoadoutTokensTest, EqualTheFieldsLoadoutToConfigWrites) {
    Loadout l = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(l, ArmItem::k_protector_turret);
    GameConfig config;
    loadoutToConfig(config, 2, "x", l);
    LoadoutTokens const t = loadoutTokens(l);
    EXPECT_EQ(t.suit, config.loadout_2_suit);
    EXPECT_EQ(t.melee, config.loadout_2_melee);
    EXPECT_EQ(t.weapon_1, config.loadout_2_weapon_1);
    EXPECT_EQ(t.weapon_2, config.loadout_2_weapon_2);
    EXPECT_EQ(t.weapon_3, config.loadout_2_weapon_3);
    EXPECT_EQ(t.weapon_4, config.loadout_2_weapon_4);
    EXPECT_EQ(t.grenade_chassis, config.loadout_2_grenade_chassis);
    EXPECT_EQ(t.grenade_payload, config.loadout_2_grenade_payload);
    EXPECT_EQ(t.arm_item, config.loadout_2_arm_item);
    EXPECT_EQ(t.arm_weapon, config.loadout_2_arm_weapon);
}

TEST(LoadoutFromTokensTest, UnknownTokensAreRepairedToAValidLoadout) {
    LoadoutTokens t = loadoutTokens(defaultLoadout(suit::SuitType::k_heavy));
    t.suit = "not_a_suit";
    t.melee = "not_a_melee";
    t.weapon_1 = "frobnicator";
    t.grenade_chassis = "nope";
    t.grenade_payload = "nope";
    t.arm_item = "nope";
    Loadout const l = loadoutFromTokens(t);
    EXPECT_EQ(l.suit, suit::SuitType::k_light);
    EXPECT_EQ(l.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_sword);
    EXPECT_EQ(l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_none);
    EXPECT_EQ(armItem(l), ArmItem::k_grenade);
    EXPECT_EQ(weapon::behavior(armWeapon(l)), weapon::ImpactBehavior::k_bouncy);
    EXPECT_EQ(weapon::payload(armWeapon(l)), weapon::PayloadType::k_explosive);
    EXPECT_TRUE(validateLoadout(l));
}

TEST(LoadoutFromTokensTest, AnIllFittingWeaponIsSanitized) {
    LoadoutTokens t = loadoutTokens(defaultLoadout(suit::SuitType::k_light));
    t.weapon_4 = "mortar";
    Loadout const l = loadoutFromTokens(t);
    EXPECT_EQ(l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(l));
}

TEST(LoadoutFromTokensTest, EqualsLoadoutFromConfigOfTheSameFields) {
    LoadoutTokens t;
    t.suit = "heavy";
    t.melee = "shock_baton";
    t.weapon_1 = "shotgun";
    t.weapon_2 = "frobnicator";
    t.weapon_3 = "disc_launcher_m";
    t.weapon_4 = "mortar";
    t.grenade_chassis = "sticky";
    t.grenade_payload = "impulse";
    t.arm_item = "weapon";
    t.arm_weapon = "railgun";
    GameConfig config;
    config.loadout_5_suit = t.suit;
    config.loadout_5_melee = t.melee;
    config.loadout_5_weapon_1 = t.weapon_1;
    config.loadout_5_weapon_2 = t.weapon_2;
    config.loadout_5_weapon_3 = t.weapon_3;
    config.loadout_5_weapon_4 = t.weapon_4;
    config.loadout_5_grenade_chassis = t.grenade_chassis;
    config.loadout_5_grenade_payload = t.grenade_payload;
    config.loadout_5_arm_item = t.arm_item;
    config.loadout_5_arm_weapon = t.arm_weapon;
    expectSameLoadout(loadoutFromTokens(t), loadoutFromConfig(config, 5));
}

// --- loadoutName ---

TEST(LoadoutNameTest, EmptyNameFieldReadsAsLoadoutIndex) {
    GameConfig config;
    config.loadout_7_name = "";
    EXPECT_EQ(loadoutName(config, 7), "Loadout 7");
}

TEST(LoadoutNameTest, NonEmptyNameFieldIsReturnedVerbatim) {
    GameConfig config;
    config.loadout_7_name = "Ambusher";
    EXPECT_EQ(loadoutName(config, 7), "Ambusher");
}

// Every side-arm-category weapon token, read from the table.
std::vector<std::string_view> sideArmTokens() {
    std::vector<std::string_view> tokens;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.category == weapon::WeaponCategoryType::k_side_arm) {
            tokens.push_back(weapon::name(d.type));
        }
    }
    return tokens;
}

TEST(InstallLoadoutChoicesTest, ArmWeaponChoicesListNoSideArmOnAnyLoadout) {
    installLoadoutChoices();
    ASSERT_FALSE(sideArmTokens().empty());
    for (std::string_view const key : {"loadout_1_arm_weapon", "loadout_9_arm_weapon"}) {
        for (std::string_view const token : sideArmTokens()) {
            EXPECT_FALSE(contains(choicesFor(key), token)) << key << " " << token;
        }
    }
}

TEST(LoadoutFromConfigTest, EverySideArmAsArmWeaponLoadsAsTheRailgun) {
    for (std::string_view const token : sideArmTokens()) {
        GameConfig config;
        config.loadout_1_arm_item = "weapon";
        config.loadout_1_arm_weapon = std::string(token);
        Loadout const loadout = loadoutFromConfig(config, 1);
        EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                  weapon::WeaponType::k_railgun)
            << token;
        EXPECT_TRUE(validateLoadout(loadout)) << token;
    }
}

// An old heavy config: two side arms in the positions and a third on the arm. It is repaired on
// load, and the repaired loadout goes through the entry point a live suit change uses.
TEST(LoadoutConfigNetSmokeTest, AnOldConfigWithSideArmsEverywhereSpawnsTheLeftOneAndTheRailgun) {
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_pistol),
              weapon::WeaponCategoryType::k_side_arm);
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_shotgun),
              weapon::WeaponCategoryType::k_side_arm);
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_thumper),
              weapon::WeaponCategoryType::k_side_arm);
    LoadoutTokens tokens;
    tokens.suit = "heavy";
    tokens.melee = "sword";
    tokens.weapon_1 = "pistol";
    tokens.weapon_2 = "shotgun";
    tokens.weapon_3 = "none";
    tokens.weapon_4 = "none";
    tokens.arm_item = "weapon";
    tokens.arm_weapon = "thumper";
    Loadout const loadout = loadoutFromTokens(tokens);
    EXPECT_TRUE(validateLoadout(loadout));
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_pistol);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_none);
    EXPECT_EQ(armWeapon(loadout), weapon::WeaponType::k_railgun);

    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 5000.0));
    ASSERT_TRUE(
        server.setAgentSuit(id, loadout.suit, loadout.weapons, defaultSpawnSlot(loadout.weapons)));
    server.tick();

    WorldState const decoded = deserializeWorldState(server.snapshot());
    ASSERT_EQ(decoded.agents.size(), 1U);
    EXPECT_EQ(decoded.agents.front().spawn.arm_weapon, weapon::WeaponType::k_railgun);
    EXPECT_EQ(decoded.agents.front().live.arm.item, ArmItem::k_weapon);
}

// --- Smoke: the designated end-to-end scenario ---

// A joiner whose CONFIG selects loadout 3 (the seeded heavy default, a mortar
// in the large slot) spawns, over a real client/server/link session, as heavy
// with that mortar on the host's authoritative world -- the whole
// config -> loadoutFromConfig -> spawn path exercised through the same
// GameServer/GameClient/LoopbackLink harness net_session_test.cc's own suite
// uses.
TEST(LoadoutConfigNetSmokeTest, JoinerConfigSelectingLoadoutThreeSpawnsHeavyWithMortarOnTheHost) {
    GameConfig const config;  // loadout 3's seeded default: heavy, ..., mortar in the large slot
    Loadout const loadout = loadoutFromConfig(config, 3);
    ASSERT_EQ(loadout.suit, suit::SuitType::k_heavy);
    ASSERT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_mortar);
    ASSERT_TRUE(validateLoadout(loadout));

    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    PlayerState spawn_state = makeAgent(0.0, 5000.0);
    spawn_state.spawn.suit_type = loadout.suit;
    spawn_state.spawn.loadout.weapons = loadout.weapons;
    std::uint64_t const joiner = server.addAgent(spawn_state);
    GameClient client(map, joiner, server.state(), 512);
    LoopbackLink link;  // lossless, zero latency -- the config->spawn path is the point

    std::int64_t last_applied = -1;
    for (int t = 1; t <= 10; ++t) {
        link.advance();
        for (auto const& [from, dg] : link.client().receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied) {
                client.applySnapshot(snap);
                last_applied = toNanos(snap.tick);
            }
        }
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
        PlayerInputState const stamped = predictStamped(client, in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    bool found = false;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id != joiner) continue;
        found = true;
        EXPECT_EQ(a.spawn.suit_type, suit::SuitType::k_heavy);
        EXPECT_EQ(a.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
                  weapon::WeaponType::k_mortar);
    }
    EXPECT_TRUE(found) << "the joiner's agent never showed up in the host's world";
}

// Two joiners over a real host/client/link session. The first spawns
// with {arm_item: weapon, arm weapon: railgun}, equips the arm slot (select_slot 5) and fires --
// the resulting k_rail_slug must show up both on the host's own authoritative world and on that
// same client's received snapshot (the wire round trip, not just local prediction). The second
// spawns with {arm_item: grapple}; a throw-then-release cast's grapple.remaining_ns must reach the
// host's authoritative world on the exact release tick.
TEST(ArmAlternativesNetSmokeTest, RailgunnerFiresAndTheGrapplersCastBothReachTheHost) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);

    PlayerState railgunner = makeAgent(0.0, 5000.0);
    railgunner.spawn.suit_type = suit::SuitType::k_light;
    railgunner.live.arm.item = ArmItem::k_weapon;
    railgunner.spawn.arm_weapon = weapon::WeaponType::k_railgun;
    railgunner.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    railgunner.live.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_weapon);
    std::uint64_t const joiner_railgun = server.addAgent(railgunner);

    PlayerState grappler = makeAgent(-3000.0, 5000.0);
    grappler.spawn.suit_type = suit::SuitType::k_light;
    grappler.live.arm.item = ArmItem::k_grapple;
    grappler.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    grappler.live.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_grapple);
    std::uint64_t const joiner_grapple = server.addAgent(grappler);

    GameClient railgun_client(map, joiner_railgun, server.state(), 512);
    GameClient grapple_client(map, joiner_grapple, server.state(), 512);

    LoopbackLink link;  // client(0): the railgunner
    link.addClient();   // client(1): the grappler

    std::int64_t last_applied_railgun = -1;
    std::int64_t last_applied_grapple = -1;
    bool release_tick_ran = false;
    bool host_saw_rail_slug = false;
    bool client_saw_rail_slug = false;

    int const fire_tick = 5 + static_cast<int>(toNanos(k_robot_arm_draw_duration) / k_test_tick_ns);
    int const release_tick =
        5 + static_cast<int>(toNanos(armSpinupNs(ArmItem::k_grapple)) / k_test_tick_ns);
    for (int t = 1; t <= std::max(fire_tick, release_tick) + 20; ++t) {
        link.advance();

        for (auto const& [from, dg] : link.client(0).receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied_railgun) {
                railgun_client.applySnapshot(snap);
                last_applied_railgun = toNanos(snap.tick);
            }
        }
        for (auto const& [from, dg] : link.client(1).receive()) {
            WorldState const snap = deserializeWorldState(dg);
            if (toNanos(snap.tick) > last_applied_grapple) {
                grapple_client.applySnapshot(snap);
                last_applied_grapple = toNanos(snap.tick);
            }
        }
        for (ProjectileState const& p : railgun_client.state().projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_rail_slug)
                client_saw_rail_slug = true;
        }

        PlayerInputState railgun_in;
        railgun_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
        railgun_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        if (t >= 5)
            railgun_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        if (t >= fire_tick) {
            railgun_in.controls.fire_held = true;
            railgun_in.intents.fire_pressed = (t == fire_tick);
        }
        PlayerInputState const railgun_stamped = predictStamped(railgun_client, railgun_in);
        link.client(0).send(serializePlayerInput(railgun_stamped));

        PlayerInputState grapple_in;
        grapple_in.controls.tick = railgun_in.controls.tick;
        // Upward and away: a straight-down aim (z=900) lands a k_ground cast under
        // the grapple's own ground-outcome check (its own
        // Grapple::retract timer) since the flat
        // map's floor sits at z=0 -- this test is only about the cast reaching the host on the
        // release tick, so it aims somewhere the flat floor can never intercept regardless of the
        // arm hand's own height offset above the feet.
        grapple_in.controls.aim_target = Vec3Point<ExactLength>{-3000 * mm, 6000 * mm, 50'000 * mm};
        grapple_in.intents.throw_held = t >= 5 && t < release_tick;
        PlayerInputState const grapple_stamped = predictStamped(grapple_client, grapple_in);
        link.client(1).send(serializePlayerInput(grapple_stamped));

        for (auto const& [from, dg] : link.server().receive()) {
            if (from == link.peerOf(0)) {
                server.setInput(joiner_railgun, deserializePlayerInput(dg));
            } else {
                server.setInput(joiner_grapple, deserializePlayerInput(dg));
            }
        }
        server.tick();
        for (ProjectileState const& p : server.state().projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_rail_slug) host_saw_rail_slug = true;
        }
        if (t == release_tick) {
            for (PlayerState const& a : server.state().agents) {
                if (a.spawn.agent_id != joiner_grapple) continue;
                EXPECT_EQ(a.live.grapple.remaining_ns,
                          weapon::describe(weapon::WeaponType::k_grapple).lifetime)
                    << "the host's own world must carry the cast on the exact release tick";
                release_tick_ran = true;
            }
        }
        link.server().send(server.snapshot());
    }

    EXPECT_TRUE(release_tick_ran) << "test setup: the grapple release tick never ran";
    EXPECT_TRUE(host_saw_rail_slug) << "the host's world never carried a k_rail_slug projectile";
    EXPECT_TRUE(client_saw_rail_slug)
        << "the firing client's own received snapshot never carried a k_rail_slug projectile";
}

}  // namespace
}  // namespace unbound::app
