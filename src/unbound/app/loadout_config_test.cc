#include "src/unbound/app/loadout_config.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"

// The config <-> physics/loadout.hpp bridge: installLoadoutChoices fills the loadouts domain's
// enum choices from the game's own tables, and loadoutFromConfig/loadoutToConfig/loadoutName
// round-trip a config's plain-string fields against the sim's Loadout. See
// game_config_fields.hpp's setEnumFieldChoices for why the choice lists are process-global,
// mutable state.
namespace unbound::app {
namespace {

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

// Per the header: "none" plus every table row whose own slot category is
// sidearm, in table declaration order -- pistol, shotgun, thumper today.
TEST(InstallLoadoutChoicesTest, SidearmChoicesAreNoneAndEveryFittingRowInTableOrder) {
    installLoadoutChoices();
    std::vector<std::string_view> const expected = {"none", "pistol", "shotgun", "thumper",
                                                    "ball_launcher"};
    EXPECT_EQ(choicesFor("loadout_1_sidearm"), expected);
}

// The capacity-ladder rule (PLAN-weapons-balance) means a sidearm-category weapon like the pistol
// now fits every non-melee slot a suit has, not just its own; a small-category weapon (the small
// disc launcher) fits small and up, but never the flat sidearm slot.
TEST(InstallLoadoutChoicesTest, PistolFitsSmallMediumAndLargeToo) {
    installLoadoutChoices();
    EXPECT_TRUE(contains(choicesFor("loadout_1_small"), "pistol"));
    EXPECT_TRUE(contains(choicesFor("loadout_1_medium"), "pistol"));
    EXPECT_TRUE(contains(choicesFor("loadout_1_large"), "pistol"));
}

TEST(InstallLoadoutChoicesTest, DiscLauncherSFitsSmallAndUpButNotTheFlatSidearmSlot) {
    installLoadoutChoices();
    EXPECT_TRUE(contains(choicesFor("loadout_1_small"), "disc_launcher_s"));
    EXPECT_TRUE(contains(choicesFor("loadout_1_medium"), "disc_launcher_s"));
    EXPECT_TRUE(contains(choicesFor("loadout_1_large"), "disc_launcher_s"));
    EXPECT_FALSE(contains(choicesFor("loadout_1_sidearm"), "disc_launcher_s"));
}

// The large slot accepts sidearm/small/medium/large-category weapons (the single capacity ladder
// PLAN-weapons-balance's weaponCategoryFitsInventoryCategory rule builds -- a sidearm weapon like
// the pistol fits every non-melee slot) but never melee or the arm_throw sentinel.
TEST(InstallLoadoutChoicesTest, LargeChoicesIncludeEveryFittingRowAndExcludeMeleeArmThrow) {
    installLoadoutChoices();
    std::vector<std::string_view> const& large = choicesFor("loadout_1_large");
    for (char const* token :
         {"none", "mortar", "chaingun_s", "chaingun_m", "chaingun_l", "disc_launcher_s",
          "disc_launcher_m", "disc_launcher_l", "grenade_launcher_s", "grenade_launcher_m",
          "grenade_launcher_l", "pistol", "shotgun", "thumper"}) {
        EXPECT_TRUE(contains(large, token)) << "missing: " << token;
    }
    for (char const* token : {"melee", "arm_throw"}) {
        EXPECT_FALSE(contains(large, token)) << "unexpectedly present: " << token;
    }
}

TEST(InstallLoadoutChoicesTest, FillsAllNineLoadoutsEveryField) {
    installLoadoutChoices();
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        EXPECT_FALSE(choicesFor("loadout_" + n + "_suit").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_sidearm").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_small").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_medium").empty()) << n;
        EXPECT_FALSE(choicesFor("loadout_" + n + "_large").empty()) << n;
    }
}

TEST(InstallLoadoutChoicesTest, CallingTwiceLeavesTheChoicesUnchanged) {
    installLoadoutChoices();
    std::vector<std::string_view> const first_sidearm = choicesFor("loadout_1_sidearm");
    std::vector<std::string_view> const first_large = choicesFor("loadout_9_large");
    installLoadoutChoices();
    EXPECT_EQ(choicesFor("loadout_1_sidearm"), first_sidearm);
    EXPECT_EQ(choicesFor("loadout_9_large"), first_large);
}

// The grenade chassis/payload/arm_item EnumFields' choices are the fixed literal tokens
// (game_config.hpp's own doc comment: "unlike the suit/weapon-slot fields, their choices are the
// fixed literal tokens... config stays physics-free without needing installLoadoutChoices for
// these three") -- present without ever calling installLoadoutChoices.
TEST(GrenadeConfigChoicesTest, ChassisAndPayloadChoicesAreTheFixedLiteralTokens) {
    std::vector<std::string_view> const expected_chassis = {"impact", "bouncy", "sticky", "mine",
                                                            "ground_mine"};
    std::vector<std::string_view> const expected_payload = {"explosive", "kinetic"};
    std::vector<std::string_view> const expected_arm_item = {"grenade", "protector", "weapon",
                                                             "grapple"};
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
    config.loadout_2_grenade_payload = "kinetic";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(loadout.grenade.chassis, GrenadeChassis::k_sticky);
    EXPECT_EQ(loadout.grenade.payload, GrenadePayload::k_kinetic);
}

TEST(LoadoutFromConfigTest, UnrecognizedGrenadeTokensReadAsTheDefaults) {
    GameConfig config;
    config.loadout_2_grenade_chassis = "not_a_chassis";
    config.loadout_2_grenade_payload = "not_a_payload";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(loadout.grenade.chassis, GrenadeChassis::k_bouncy);
    EXPECT_EQ(loadout.grenade.payload, GrenadePayload::k_explosive);
}

// PLAN-deployables: loadout_N_arm_item, mapped through armItemFromToken then sanitizeLoadout --
// a heavy has enough grenade slots for "protector" to survive sanitation.
TEST(LoadoutFromConfigTest, ReadsTheProtectorArmItemTokenOnAnEligibleSuit) {
    GameConfig config;
    config.loadout_2_suit = "heavy";
    config.loadout_2_arm_item = "protector";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(loadout.arm_item, ArmItem::k_protector_turret);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, UnrecognizedArmItemTokenReadsAsGrenade) {
    GameConfig config;
    config.loadout_2_arm_item = "not_an_arm_item";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(loadout.arm_item, ArmItem::k_grenade);
}

// sanitizeLoadout resets a protector pick that the suit can't carry (fewer than
// k_protector_min_grenade_slots grenade slots) back to grenade -- a light reading "protector" from
// a hand-edited file must not survive loadoutFromConfig's bridge.
TEST(LoadoutFromConfigTest, ProtectorOnALightSuitIsSanitizedBackToGrenade) {
    GameConfig config;
    config.loadout_2_suit = "light";
    config.loadout_2_arm_item = "protector";
    Loadout const loadout = loadoutFromConfig(config, 2);
    EXPECT_EQ(loadout.arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, MapsEveryConfiguredSlotWithMeleeAlwaysMelee) {
    GameConfig config;
    config.loadout_1_suit = "heavy";
    config.loadout_1_sidearm = "shotgun";
    config.loadout_1_small = "chaingun_s";
    config.loadout_1_medium = "disc_launcher_m";
    config.loadout_1_large = "mortar";
    Loadout const loadout = loadoutFromConfig(config, 1);

    EXPECT_EQ(loadout.suit, SuitType::k_heavy);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              WeaponType::k_melee);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)],
              WeaponType::k_shotgun);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)],
              WeaponType::k_chaingun_s);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)],
              WeaponType::k_disc_launcher_m);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_mortar);
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(LoadoutFromConfigTest, UnrecognizedWeaponTokenMapsToNone) {
    GameConfig config;
    config.loadout_1_suit = "heavy";
    config.loadout_1_small = "frobnicator";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)],
              WeaponType::k_none);
}

TEST(LoadoutFromConfigTest, UnrecognizedSuitTokenReadsAsLight) {
    GameConfig config;
    config.loadout_1_suit = "not_a_suit";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.suit, SuitType::k_light);
}

// A hand-edited (or stale) file naming a slot the suit doesn't have is
// sanitized, not carried through as-is -- the result always validates.
TEST(LoadoutFromConfigTest, LightSuitWithALargeSlotWeaponIsSanitizedToNone) {
    GameConfig config;
    config.loadout_1_suit = "light";
    config.loadout_1_large = "mortar";
    Loadout const loadout = loadoutFromConfig(config, 1);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(loadout));
}

// --- loadoutToConfig / loadoutFromConfig round trip ---

TEST(LoadoutToConfigTest, RoundTripsEveryDefaultLoadoutThroughFromConfig) {
    GameConfig config;
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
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
    Loadout original = defaultLoadout(SuitType::k_heavy);
    original.grenade = GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_kinetic};
    loadoutToConfig(config, 4, "Round Trip", original);
    EXPECT_EQ(config.loadout_4_grenade_chassis, "mine");
    EXPECT_EQ(config.loadout_4_grenade_payload, "kinetic");
    Loadout const round = loadoutFromConfig(config, 4);
    EXPECT_EQ(round.grenade.chassis, GrenadeChassis::k_mine);
    EXPECT_EQ(round.grenade.payload, GrenadePayload::k_kinetic);
}

TEST(LoadoutToConfigTest, RoundTripsTheProtectorArmItem) {
    GameConfig config;
    Loadout original = defaultLoadout(SuitType::k_heavy);
    original.arm_item = ArmItem::k_protector_turret;
    loadoutToConfig(config, 4, "Round Trip", original);
    EXPECT_EQ(config.loadout_4_arm_item, "protector");
    Loadout const round = loadoutFromConfig(config, 4);
    EXPECT_EQ(round.arm_item, ArmItem::k_protector_turret);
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

// --- Smoke: PLAN-loadout-screen's designated end-to-end scenario ---

// A joiner whose CONFIG selects loadout 3 (the seeded heavy default, a mortar
// in the large slot) spawns, over a real client/server/link session, as heavy
// with that mortar on the host's authoritative world -- the whole
// config -> loadoutFromConfig -> spawn path exercised through the same
// GameServer/GameClient/LoopbackLink harness net_session_test.cc's own suite
// uses.
TEST(LoadoutConfigNetSmokeTest, JoinerConfigSelectingLoadoutThreeSpawnsHeavyWithMortarOnTheHost) {
    GameConfig const config;  // loadout 3's seeded default: heavy, ..., mortar in the large slot
    Loadout const loadout = loadoutFromConfig(config, 3);
    ASSERT_EQ(loadout.suit, SuitType::k_heavy);
    ASSERT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_mortar);
    ASSERT_TRUE(validateLoadout(loadout));

    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 512);
    PlayerState spawn_state = makeAgent(0.0, 5000.0);
    spawn_state.suit_type = loadout.suit;
    spawn_state.weapons = loadout.weapons;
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
        in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
        PlayerInputState const stamped = client.predict(in);
        link.client().send(serializePlayerInput(stamped));
        for (auto const& [from, dg] : link.server().receive()) {
            server.setInput(joiner, deserializePlayerInput(dg));
        }
        server.tick();
        link.server().send(server.snapshot());
    }

    bool found = false;
    for (PlayerState const& a : server.state().agents) {
        if (a.agent_id != joiner) continue;
        found = true;
        EXPECT_EQ(a.suit_type, SuitType::k_heavy);
        EXPECT_EQ(a.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
                  WeaponType::k_mortar);
    }
    EXPECT_TRUE(found) << "the joiner's agent never showed up in the host's world";
}

}  // namespace
}  // namespace unbound::app
