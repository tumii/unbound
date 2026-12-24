/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/game_config_fields.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/window_mode.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/bot_limit.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/offered_modes.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/round_roster.hpp"

namespace unbound {

namespace {

// The modeName of every ModeKind (enum order) whose isOfferedMode equals `offered`.
std::vector<std::string_view> modeTokens(bool offered) {
    std::vector<std::string_view> tokens;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind) == offered) tokens.push_back(modeName(kind));
    }
    return tokens;
}

// Eleven keys per loadout ("loadout_<i>_name/suit/melee/weapon_1/weapon_2/weapon_3/weapon_4/
// grenade_chassis/grenade_payload/arm_item/arm_weapon"),
// `i` in 1-9: STATIC storage so the `string_view` keys in loadoutFieldDescriptors' FieldDescriptors
// below stay valid for the program's lifetime (fieldDescriptors()'s table is itself a
// function-static, so its rows must outlive any one call).
std::vector<std::string> const& loadoutFieldKeys() {
    static std::vector<std::string> const k_keys = [] {
        std::vector<std::string> keys;
        for (int i = 1; i <= 9; ++i) {
            std::string const n = std::to_string(i);
            for (char const* suffix :
                 {"_name", "_suit", "_melee", "_weapon_1", "_weapon_2", "_weapon_3", "_weapon_4",
                  "_grenade_chassis", "_grenade_payload", "_arm_item", "_arm_weapon"}) {
                keys.push_back("loadout_" + n + suffix);
            }
        }
        return keys;
    }();
    return k_keys;
}

// One row per `i` (1-9) x {name, suit, melee, weapon_1, weapon_2, weapon_3, weapon_4,
// grenade_chassis, grenade_payload, arm_item, arm_weapon}: 99 fields. Suit/melee/weapon-position/
// arm_weapon fields are `EnumField`s with EMPTY choices -- filled at runtime by
// `setEnumFieldChoices` (see game_config_fields.hpp), never here, so this file stays free of a
// `physics` dependency. grenade_chassis/grenade_payload/arm_item are the exception: their legal
// values are a fixed, physics-independent literal vocabulary (the weapon::ImpactBehavior/
// weapon::PayloadType tokens of unbound/game/loadout.hpp's armThrowBehaviors/armThrowPayloads and
// unbound/game/arm_item.hpp's ArmItem tokens,
// spelled out here as plain strings), so their `EnumField`s carry real choices straight away, with
// no runtime fill needed.
std::vector<FieldDescriptor> loadoutFieldDescriptors() {
    std::vector<FieldDescriptor> fields;
    std::vector<std::string> const& keys = loadoutFieldKeys();
    struct Row {
        std::string GameConfig::* name;
        std::string GameConfig::* suit;
        std::string GameConfig::* melee;
        std::string GameConfig::* weapon_1;
        std::string GameConfig::* weapon_2;
        std::string GameConfig::* weapon_3;
        std::string GameConfig::* weapon_4;
        std::string GameConfig::* grenade_chassis;
        std::string GameConfig::* grenade_payload;
        std::string GameConfig::* arm_item;
        std::string GameConfig::* arm_weapon;
    };
    std::array<Row, 9> const rows = {{
        {&GameConfig::loadout_1_name, &GameConfig::loadout_1_suit, &GameConfig::loadout_1_melee,
         &GameConfig::loadout_1_weapon_1, &GameConfig::loadout_1_weapon_2,
         &GameConfig::loadout_1_weapon_3, &GameConfig::loadout_1_weapon_4,
         &GameConfig::loadout_1_grenade_chassis, &GameConfig::loadout_1_grenade_payload,
         &GameConfig::loadout_1_arm_item, &GameConfig::loadout_1_arm_weapon},
        {&GameConfig::loadout_2_name, &GameConfig::loadout_2_suit, &GameConfig::loadout_2_melee,
         &GameConfig::loadout_2_weapon_1, &GameConfig::loadout_2_weapon_2,
         &GameConfig::loadout_2_weapon_3, &GameConfig::loadout_2_weapon_4,
         &GameConfig::loadout_2_grenade_chassis, &GameConfig::loadout_2_grenade_payload,
         &GameConfig::loadout_2_arm_item, &GameConfig::loadout_2_arm_weapon},
        {&GameConfig::loadout_3_name, &GameConfig::loadout_3_suit, &GameConfig::loadout_3_melee,
         &GameConfig::loadout_3_weapon_1, &GameConfig::loadout_3_weapon_2,
         &GameConfig::loadout_3_weapon_3, &GameConfig::loadout_3_weapon_4,
         &GameConfig::loadout_3_grenade_chassis, &GameConfig::loadout_3_grenade_payload,
         &GameConfig::loadout_3_arm_item, &GameConfig::loadout_3_arm_weapon},
        {&GameConfig::loadout_4_name, &GameConfig::loadout_4_suit, &GameConfig::loadout_4_melee,
         &GameConfig::loadout_4_weapon_1, &GameConfig::loadout_4_weapon_2,
         &GameConfig::loadout_4_weapon_3, &GameConfig::loadout_4_weapon_4,
         &GameConfig::loadout_4_grenade_chassis, &GameConfig::loadout_4_grenade_payload,
         &GameConfig::loadout_4_arm_item, &GameConfig::loadout_4_arm_weapon},
        {&GameConfig::loadout_5_name, &GameConfig::loadout_5_suit, &GameConfig::loadout_5_melee,
         &GameConfig::loadout_5_weapon_1, &GameConfig::loadout_5_weapon_2,
         &GameConfig::loadout_5_weapon_3, &GameConfig::loadout_5_weapon_4,
         &GameConfig::loadout_5_grenade_chassis, &GameConfig::loadout_5_grenade_payload,
         &GameConfig::loadout_5_arm_item, &GameConfig::loadout_5_arm_weapon},
        {&GameConfig::loadout_6_name, &GameConfig::loadout_6_suit, &GameConfig::loadout_6_melee,
         &GameConfig::loadout_6_weapon_1, &GameConfig::loadout_6_weapon_2,
         &GameConfig::loadout_6_weapon_3, &GameConfig::loadout_6_weapon_4,
         &GameConfig::loadout_6_grenade_chassis, &GameConfig::loadout_6_grenade_payload,
         &GameConfig::loadout_6_arm_item, &GameConfig::loadout_6_arm_weapon},
        {&GameConfig::loadout_7_name, &GameConfig::loadout_7_suit, &GameConfig::loadout_7_melee,
         &GameConfig::loadout_7_weapon_1, &GameConfig::loadout_7_weapon_2,
         &GameConfig::loadout_7_weapon_3, &GameConfig::loadout_7_weapon_4,
         &GameConfig::loadout_7_grenade_chassis, &GameConfig::loadout_7_grenade_payload,
         &GameConfig::loadout_7_arm_item, &GameConfig::loadout_7_arm_weapon},
        {&GameConfig::loadout_8_name, &GameConfig::loadout_8_suit, &GameConfig::loadout_8_melee,
         &GameConfig::loadout_8_weapon_1, &GameConfig::loadout_8_weapon_2,
         &GameConfig::loadout_8_weapon_3, &GameConfig::loadout_8_weapon_4,
         &GameConfig::loadout_8_grenade_chassis, &GameConfig::loadout_8_grenade_payload,
         &GameConfig::loadout_8_arm_item, &GameConfig::loadout_8_arm_weapon},
        {&GameConfig::loadout_9_name, &GameConfig::loadout_9_suit, &GameConfig::loadout_9_melee,
         &GameConfig::loadout_9_weapon_1, &GameConfig::loadout_9_weapon_2,
         &GameConfig::loadout_9_weapon_3, &GameConfig::loadout_9_weapon_4,
         &GameConfig::loadout_9_grenade_chassis, &GameConfig::loadout_9_grenade_payload,
         &GameConfig::loadout_9_arm_item, &GameConfig::loadout_9_arm_weapon},
    }};
    std::vector<std::string_view> const chassis_choices = {"impact", "bouncy", "sticky", "mine",
                                                           "ground_mine"};
    std::vector<std::string_view> const payload_choices = {"explosive", "impulse", "shock",
                                                           "rubber"};
    std::vector<std::string_view> const arm_item_choices = {"grenade", "protector", "marker",
                                                            "weapon", "grapple"};
    for (std::size_t i = 0; i < rows.size(); ++i) {
        Row const& row = rows[i];
        fields.push_back({keys[i * 11 + 0], ConfigSection::k_loadouts, StringField{row.name}});
        fields.push_back({keys[i * 11 + 1], ConfigSection::k_loadouts, EnumField{row.suit, {}}});
        // melee: EMPTY choices, filled at runtime by
        // installLoadoutChoices, same as the four hand-slot/arm_weapon EnumFields below -- it
        // names a weapon::WeaponType (unbound/common/weapon/weapon_table.hpp) whose own catalogue
        // category is
        // melee.
        fields.push_back({keys[i * 11 + 2], ConfigSection::k_loadouts, EnumField{row.melee, {}}});
        fields.push_back(
            {keys[i * 11 + 3], ConfigSection::k_loadouts, EnumField{row.weapon_1, {}}});
        fields.push_back(
            {keys[i * 11 + 4], ConfigSection::k_loadouts, EnumField{row.weapon_2, {}}});
        fields.push_back(
            {keys[i * 11 + 5], ConfigSection::k_loadouts, EnumField{row.weapon_3, {}}});
        fields.push_back(
            {keys[i * 11 + 6], ConfigSection::k_loadouts, EnumField{row.weapon_4, {}}});
        fields.push_back({keys[i * 11 + 7], ConfigSection::k_loadouts,
                          EnumField{row.grenade_chassis, chassis_choices}});
        fields.push_back({keys[i * 11 + 8], ConfigSection::k_loadouts,
                          EnumField{row.grenade_payload, payload_choices}});
        fields.push_back({keys[i * 11 + 9], ConfigSection::k_loadouts,
                          EnumField{row.arm_item, arm_item_choices}});
        // arm_weapon: EMPTY choices, filled at runtime by
        // installLoadoutChoices like the four hand-slot EnumFields above -- it names a
        // weapon::WeaponType (unbound/common/weapon/weapon_table.hpp), unlike arm_item's own fixed
        // literal
        // vocabulary.
        fields.push_back(
            {keys[i * 11 + 10], ConfigSection::k_loadouts, EnumField{row.arm_weapon, {}}});
    }
    return fields;
}

// "hud_element_1".."hud_element_64": STATIC storage for the same reason loadoutFieldKeys() is
// (the FieldDescriptor rows below hold `string_view`s into this).
std::vector<std::string> const& hudElementFieldKeys() {
    static std::vector<std::string> const k_keys = [] {
        std::vector<std::string> keys;
        for (int i = 1; i <= 64; ++i) keys.push_back("hud_element_" + std::to_string(i));
        return keys;
    }();
    return k_keys;
}

// One StringField per hud_element_<i>, all tagged ConfigSection::k_hud, in line order (1-64) --
// each line is one HudElement in src/unbound/render/hud_layout.hpp's grammar, free text so the
// config core stays free of a `render` dependency (world only).
std::vector<FieldDescriptor> hudElementFieldDescriptors() {
    std::array<std::string GameConfig::*, 64> const members = {
        &GameConfig::hud_element_1,  &GameConfig::hud_element_2,  &GameConfig::hud_element_3,
        &GameConfig::hud_element_4,  &GameConfig::hud_element_5,  &GameConfig::hud_element_6,
        &GameConfig::hud_element_7,  &GameConfig::hud_element_8,  &GameConfig::hud_element_9,
        &GameConfig::hud_element_10, &GameConfig::hud_element_11, &GameConfig::hud_element_12,
        &GameConfig::hud_element_13, &GameConfig::hud_element_14, &GameConfig::hud_element_15,
        &GameConfig::hud_element_16, &GameConfig::hud_element_17, &GameConfig::hud_element_18,
        &GameConfig::hud_element_19, &GameConfig::hud_element_20, &GameConfig::hud_element_21,
        &GameConfig::hud_element_22, &GameConfig::hud_element_23, &GameConfig::hud_element_24,
        &GameConfig::hud_element_25, &GameConfig::hud_element_26, &GameConfig::hud_element_27,
        &GameConfig::hud_element_28, &GameConfig::hud_element_29, &GameConfig::hud_element_30,
        &GameConfig::hud_element_31, &GameConfig::hud_element_32, &GameConfig::hud_element_33,
        &GameConfig::hud_element_34, &GameConfig::hud_element_35, &GameConfig::hud_element_36,
        &GameConfig::hud_element_37, &GameConfig::hud_element_38, &GameConfig::hud_element_39,
        &GameConfig::hud_element_40, &GameConfig::hud_element_41, &GameConfig::hud_element_42,
        &GameConfig::hud_element_43, &GameConfig::hud_element_44, &GameConfig::hud_element_45,
        &GameConfig::hud_element_46, &GameConfig::hud_element_47, &GameConfig::hud_element_48,
        &GameConfig::hud_element_49, &GameConfig::hud_element_50, &GameConfig::hud_element_51,
        &GameConfig::hud_element_52, &GameConfig::hud_element_53, &GameConfig::hud_element_54,
        &GameConfig::hud_element_55, &GameConfig::hud_element_56, &GameConfig::hud_element_57,
        &GameConfig::hud_element_58, &GameConfig::hud_element_59, &GameConfig::hud_element_60,
        &GameConfig::hud_element_61, &GameConfig::hud_element_62, &GameConfig::hud_element_63,
        &GameConfig::hud_element_64,
    };
    std::vector<std::string> const& keys = hudElementFieldKeys();
    std::vector<FieldDescriptor> fields;
    for (std::size_t i = 0; i < members.size(); ++i) {
        fields.push_back({keys[i], ConfigSection::k_hud, StringField{members[i]}});
    }
    return fields;
}

// "spectator_element_1".."spectator_element_64": static storage like
// hudElementFieldKeys().
std::vector<std::string> const& spectatorElementFieldKeys() {
    static std::vector<std::string> const k_keys = [] {
        std::vector<std::string> keys;
        for (int i = 1; i <= 64; ++i) keys.push_back("spectator_element_" + std::to_string(i));
        return keys;
    }();
    return k_keys;
}

// One StringField per spectator_element_<i>, all tagged ConfigSection::k_hud, in line order.
std::vector<FieldDescriptor> spectatorElementFieldDescriptors() {
    std::array<std::string GameConfig::*, 64> const members = {
        &GameConfig::spectator_element_1,  &GameConfig::spectator_element_2,
        &GameConfig::spectator_element_3,  &GameConfig::spectator_element_4,
        &GameConfig::spectator_element_5,  &GameConfig::spectator_element_6,
        &GameConfig::spectator_element_7,  &GameConfig::spectator_element_8,
        &GameConfig::spectator_element_9,  &GameConfig::spectator_element_10,
        &GameConfig::spectator_element_11, &GameConfig::spectator_element_12,
        &GameConfig::spectator_element_13, &GameConfig::spectator_element_14,
        &GameConfig::spectator_element_15, &GameConfig::spectator_element_16,
        &GameConfig::spectator_element_17, &GameConfig::spectator_element_18,
        &GameConfig::spectator_element_19, &GameConfig::spectator_element_20,
        &GameConfig::spectator_element_21, &GameConfig::spectator_element_22,
        &GameConfig::spectator_element_23, &GameConfig::spectator_element_24,
        &GameConfig::spectator_element_25, &GameConfig::spectator_element_26,
        &GameConfig::spectator_element_27, &GameConfig::spectator_element_28,
        &GameConfig::spectator_element_29, &GameConfig::spectator_element_30,
        &GameConfig::spectator_element_31, &GameConfig::spectator_element_32,
        &GameConfig::spectator_element_33, &GameConfig::spectator_element_34,
        &GameConfig::spectator_element_35, &GameConfig::spectator_element_36,
        &GameConfig::spectator_element_37, &GameConfig::spectator_element_38,
        &GameConfig::spectator_element_39, &GameConfig::spectator_element_40,
        &GameConfig::spectator_element_41, &GameConfig::spectator_element_42,
        &GameConfig::spectator_element_43, &GameConfig::spectator_element_44,
        &GameConfig::spectator_element_45, &GameConfig::spectator_element_46,
        &GameConfig::spectator_element_47, &GameConfig::spectator_element_48,
        &GameConfig::spectator_element_49, &GameConfig::spectator_element_50,
        &GameConfig::spectator_element_51, &GameConfig::spectator_element_52,
        &GameConfig::spectator_element_53, &GameConfig::spectator_element_54,
        &GameConfig::spectator_element_55, &GameConfig::spectator_element_56,
        &GameConfig::spectator_element_57, &GameConfig::spectator_element_58,
        &GameConfig::spectator_element_59, &GameConfig::spectator_element_60,
        &GameConfig::spectator_element_61, &GameConfig::spectator_element_62,
        &GameConfig::spectator_element_63, &GameConfig::spectator_element_64,
    };
    std::vector<std::string> const& keys = spectatorElementFieldKeys();
    std::vector<FieldDescriptor> fields;
    for (std::size_t i = 0; i < members.size(); ++i) {
        fields.push_back({keys[i], ConfigSection::k_hud, StringField{members[i]}});
    }
    return fields;
}

// ISSUE 26-09-07-15 Config panel page: advanced-key list kept in three places
// The keys both editors show only behind their "advanced options" tick:
// fine-tuning and bookkeeping a player rarely touches. Keep in step with the list in
// FieldDescriptor::advanced's comment (game_config_fields.hpp).
constexpr std::array<std::string_view, 58> k_advanced_keys = {
    "tutorial_completed",
    "auto_close_spawn_screen",
    "simulated_ping_ms",
    "spectator_fly_speed_mps",
    "spectator_fly_boost",
    "spectator_flyto_max_speed_mps",
    "spectator_flyto_accel_mps2",
    "spectator_flyto_turn_dps",
    "glow_percent",
    "third_1_distance_m",
    "third_1_height_m",
    "third_1_side_m",
    "third_2_distance_m",
    "third_2_height_m",
    "third_2_side_m",
    "third_3_distance_m",
    "third_3_height_m",
    "third_3_side_m",
    "fov_step_deg",
    "fov_transition_ms",
    "dash_double_tap_ms",
    "dash_while_carrying",
    "spawn_reservation_distance_m",
    "ctf_overtime_min",
    "bot_team",
    "upnp",
    "net_port",
    "color_own_team",
    "color_own_team_percent",
    "color_own_player",
    "color_own_player_percent",
    "color_own_effect",
    "color_own_effect_percent",
    "color_own_projectile",
    "color_own_projectile_percent",
    "color_enemy_team",
    "color_enemy_team_percent",
    "color_enemy_player",
    "color_enemy_player_percent",
    "color_enemy_effect",
    "color_enemy_effect_percent",
    "color_enemy_projectile",
    "color_enemy_projectile_percent",
    "admin_password",
    "server_clamp",
    "max_spectators",
    "team_count",
    "bots",
    "respawn_delay_s",
    "suit_cap_light",
    "suit_cap_medium",
    "suit_cap_heavy",
    "flag_return_s",
    "flag_kill_holder",
    "flag_kill_others",
    "flag_hold_score",
    "replay_fidelity",
    "spectator_delay_s",
};

/// \brief Whether `key` is one of the advanced keys listed above.
bool isAdvancedKey(std::string_view key) {
    for (std::string_view const advanced_key : k_advanced_keys) {
        if (advanced_key == key) return true;
    }
    return false;
}

static_assert(k_max_connections == 136, "the help of max_spectators names this number");

// Tooltip text per key, applied to FieldDescriptor::help by the same pass that marks advanced
// keys; every server key has one.
constexpr std::array<std::pair<std::string_view, std::string_view>, 38> k_field_help = {{
    {"server_name", "Name shown to players who query this server."},
    {"map_path",
     "Map the server starts on: a catalogue stem (ubd_drop) or a map file path ending in "
     ".map.ubd."},
    {"game_mode",
     "Match mode the server starts with. /force mode or a passed vote changes it in game."},
    {"max_players",
     "Player places. When they are taken, further joiners can only watch; see max_spectators."},
    {"score_limit",
     "What ends a match, by mode. ffa: kills of one player. ctf: captures. duel, shootout, "
     "slice_wars: round wins. tdm: lives each team starts with. 0 keeps the mode's preset. Not "
     "read in roam."},
    {"match_limit",
     "duel and slice_wars: matches (sets) played on a map before the map ends. 0 keeps the mode's "
     "preset, -1 means no limit."},
    {"map_time_limit_s",
     "duel and slice_wars: seconds a map runs before the map verdict decides it. 0 keeps the "
     "mode's preset, -1 means no map clock."},
    {"time_limit_s",
     "Seconds of the live clock. ffa, tdm, ctf: length of a match. duel, slice_wars: length of a "
     "round, which then ends as a draw. shootout: the bout clock, after which both fighters lose "
     "armor. 0 keeps the mode's preset."},
    {"friendly_fire", "Damage to teammates lands. Unticked keeps the mode's preset."},
    {"warmup_s",
     "Shortest warmup before a match goes live, in seconds; with players present it then waits for "
     "/ready. 0 keeps the mode's preset."},
    {"intermission_s", "Pause after a round or a match, in seconds. 0 keeps the mode's preset."},
    {"record_replays",
     "Record a replay of every map from its start. /record starts and stops recording either way."},
    {"max_spectators",
     "Spectator places beside the player places. 0 means watchers use up player places. Players "
     "and spectators together can be at most 136."},
    {"team_count",
     "Team count override. 0 keeps the mode's own number of teams. Shootout always runs two."},
    {"bots", "Test bots added at start; their suits cycle light, medium, heavy. 0 means none."},
    {"bot_team", "Team the bots join when the mode has that team; otherwise they are teamless."},
    {"respawn_delay_s",
     "Seconds a fresh spawn is held before it can move, fire or take damage. 0 means live at "
     "once."},
    {"spectator_delay_s",
     "Seconds non-admin spectators watch the match late. So do joiners without a team pick yet, "
     "and players on a team who had no body for 60 s in total while owed one. Whoever watches "
     "late cannot use commands or vote. The server browser's overview is as late. Duel and "
     "slice-wars spectators stay live. 0: no delay."},
    {"spawn_reservation_distance_m",
     "Closest a spawn pick may be to a teammate's chosen spot, in metres."},
    {"suit_cap_light",
     "Share of a team that may field the light suit, in thirds: 0 closes it, 3 means no cap, -1 "
     "keeps the mode's preset."},
    {"suit_cap_medium",
     "Share of a team that may field the medium suit, in thirds: 0 closes it, 3 means no cap, -1 "
     "keeps the mode's preset."},
    {"suit_cap_heavy",
     "Share of a team that may field the heavy suit, in thirds: 0 closes it, 3 means no cap, -1 "
     "keeps the mode's preset."},
    {"flag_return_s",
     "Seconds a dropped or flying flag waits before it returns home on its own. 0 keeps the "
     "default."},
    {"ctf_overtime_min",
     "ctf: minutes of sudden death after the clock runs out on a tie. 0 means none, -1 means no "
     "end."},
    {"flag_kill_holder",
     "What a kill by a flag carrier is worth: points in ffa, lives taken in tdm."},
    {"flag_kill_others",
     "What a kill by anyone not carrying a flag is worth. 0 means only the carrier scores."},
    {"flag_hold_score", "ffa: points per second for carrying a flag. 0 means none."},
    {"replay_fidelity", "Detail of the replays this server records: low or high."},
    {"net_port", "Port the server listens on."},
    {"upnp", "Try a UPnP port forward for net_port on start; released on a clean stop."},
    {"admin_password",
     "Password for /admin <password> in chat; empty: a random one is made at start and printed; "
     "off: no admin login."},
    {"server_clamp",
     "none: free heading. y0: every client is clamped to the shared y=0 slice. no_slice: free "
     "heading, and clients may not use the 2D slice view."},
    {"voice_pack_deep",
     "DEEP voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_deep. "
     "Restart to apply."},
    {"voice_pack_core",
     "CORE voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_core. "
     "Restart to apply."},
    {"voice_pack_merc",
     "MERC voice: a voice pack folder under sounds/voice/. Lines it lacks play from standin_merc. "
     "Restart to apply."},
    {"voice_pack_deep_female",
     "DEEP female voice: a voice pack folder under sounds/voice/. Lines it lacks play from "
     "standin_deep_female. Restart to apply."},
    {"voice_pack_core_female",
     "CORE female voice: a voice pack folder under sounds/voice/. Lines it lacks play from "
     "standin_core_female. Restart to apply."},
    {"voice_pack_merc_female",
     "MERC female voice: a voice pack folder under sounds/voice/. Lines it lacks play from "
     "standin_merc_female. Restart to apply."},
}};

/// \brief The help text of `key` from k_field_help, or an empty view when it has none.
std::string_view fieldHelp(std::string_view key) {
    for (auto const& [help_key, text] : k_field_help) {
        if (help_key == key) return text;
    }
    return {};
}

// The one mutable static: `fieldDescriptors()` and `setEnumFieldChoices` share this storage, the
// former exposing it as `const&` (every field FIXED once built) and the latter alone reaching in
// to replace one `EnumField`'s runtime-filled `choices` (see game_config_fields.hpp).
std::vector<FieldDescriptor>& mutableFieldDescriptors() {
    static std::vector<FieldDescriptor> k_table = {
        {"window_width", ConfigSection::k_graphics,
         IntField{&GameConfig::window_width, 320, 16384}},
        {"window_height", ConfigSection::k_graphics,
         IntField{&GameConfig::window_height, 240, 16384}},
        {"max_render_fps", ConfigSection::k_graphics,
         DoubleField{&GameConfig::max_render_fps, k_min_render_fps, k_max_render_fps}},
        {"vsync", ConfigSection::k_graphics, BoolField{&GameConfig::vsync}},
        {"ui_scale_percent", ConfigSection::k_graphics,
         IntField{&GameConfig::ui_scale_percent, k_min_ui_scale_percent, k_max_ui_scale_percent}},
        {"master_volume_percent", ConfigSection::k_sound,
         IntField{&GameConfig::master_volume_percent, 0, 100}},
        {"hit_sound_percent", ConfigSection::k_sound,
         IntField{&GameConfig::hit_sound_percent, 0, 100}},
        {"hit_confirm_sound_percent", ConfigSection::k_sound,
         IntField{&GameConfig::hit_confirm_sound_percent, 0, 100}},
        {"getting_hit_sound_percent", ConfigSection::k_sound,
         IntField{&GameConfig::getting_hit_sound_percent, 0, 100}},
        {"voice_line_sound_percent", ConfigSection::k_sound,
         IntField{&GameConfig::voice_line_sound_percent, 0, 100}},
        {"voice_pack_deep", ConfigSection::k_sound, StringField{&GameConfig::voice_pack_deep}},
        {"voice_pack_core", ConfigSection::k_sound, StringField{&GameConfig::voice_pack_core}},
        {"voice_pack_merc", ConfigSection::k_sound, StringField{&GameConfig::voice_pack_merc}},
        {"voice_pack_deep_female", ConfigSection::k_sound,
         StringField{&GameConfig::voice_pack_deep_female}},
        {"voice_pack_core_female", ConfigSection::k_sound,
         StringField{&GameConfig::voice_pack_core_female}},
        {"voice_pack_merc_female", ConfigSection::k_sound,
         StringField{&GameConfig::voice_pack_merc_female}},
        {"render_mode", ConfigSection::k_graphics,
         EnumField{&GameConfig::render_mode, {"2d", "3d"}}},
        {"view_mode", ConfigSection::k_game,
         EnumField{&GameConfig::view_mode, {"side", "third", "first"}}},
        {"suit_model", ConfigSection::k_graphics,
         EnumField{&GameConfig::suit_model, {"body", "capsule", "mesh"}}},
        {"mesh_quality", ConfigSection::k_graphics,
         EnumField{&GameConfig::mesh_quality, {"high", "ultra"}}},
        {"body_motion", ConfigSection::k_graphics, BoolField{&GameConfig::body_motion}},
        {"death_debris", ConfigSection::k_graphics, BoolField{&GameConfig::death_debris}},
        {"glow_percent", ConfigSection::k_graphics, IntField{&GameConfig::glow_percent, 0, 200}},
        {"local_lights", ConfigSection::k_graphics, IntField{&GameConfig::local_lights, 0, 128}},
        {"bounds_grid_distance_m", ConfigSection::k_graphics,
         IntField{&GameConfig::bounds_grid_distance_m, 0, 200}},
        {"first_person_tilt_percent", ConfigSection::k_game,
         IntField{&GameConfig::first_person_tilt_percent, 0, 100}},
        {"self_view", ConfigSection::k_graphics,
         EnumField{&GameConfig::self_view, {"no", "med", "high"}}},
        {"third_1_enabled", ConfigSection::k_game, BoolField{&GameConfig::third_1_enabled}},
        {"third_1_distance_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_1_distance_m, 0.5, 20.0}},
        {"third_1_height_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_1_height_m, -2.0, 5.0}},
        {"third_1_side_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_1_side_m, -5.0, 5.0}},
        {"third_2_enabled", ConfigSection::k_game, BoolField{&GameConfig::third_2_enabled}},
        {"third_2_distance_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_2_distance_m, 0.5, 20.0}},
        {"third_2_height_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_2_height_m, -2.0, 5.0}},
        {"third_2_side_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_2_side_m, -5.0, 5.0}},
        {"third_3_enabled", ConfigSection::k_game, BoolField{&GameConfig::third_3_enabled}},
        {"third_3_distance_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_3_distance_m, 0.5, 20.0}},
        {"third_3_height_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_3_height_m, -2.0, 5.0}},
        {"third_3_side_m", ConfigSection::k_game,
         DoubleField{&GameConfig::third_3_side_m, -5.0, 5.0}},
        {"window_mode", ConfigSection::k_graphics,
         EnumField{
             &GameConfig::window_mode,
             {windowModeToken(WindowMode::k_borderless), windowModeToken(WindowMode::k_fullscreen),
              windowModeToken(WindowMode::k_windowed)}}},
        {"fov_min_deg", ConfigSection::k_game, IntField{&GameConfig::fov_min_deg, 10, 170}},
        {"fov_deg", ConfigSection::k_game, IntField{&GameConfig::fov_deg, 10, 170}},
        {"fov_max_deg", ConfigSection::k_game, IntField{&GameConfig::fov_max_deg, 10, 170}},
        {"fov_step_deg", ConfigSection::k_game, IntField{&GameConfig::fov_step_deg, 1, 100}},
        {"fov_transition_ms", ConfigSection::k_game,
         IntField{&GameConfig::fov_transition_ms, 0, 5000}},
        {"spectator_fly_speed_mps", ConfigSection::k_game,
         DoubleField{&GameConfig::spectator_fly_speed_mps, 5.0, 60.0}},
        {"spectator_fly_boost", ConfigSection::k_game,
         DoubleField{&GameConfig::spectator_fly_boost, 1.0, 10.0}},
        {"spectator_flyto_max_speed_mps", ConfigSection::k_game,
         DoubleField{&GameConfig::spectator_flyto_max_speed_mps, 5.0, 300.0}},
        {"spectator_flyto_accel_mps2", ConfigSection::k_game,
         DoubleField{&GameConfig::spectator_flyto_accel_mps2, 1.0, 500.0}},
        {"spectator_flyto_turn_dps", ConfigSection::k_game,
         DoubleField{&GameConfig::spectator_flyto_turn_dps, 10.0, 1080.0}},

        {"player_name", ConfigSection::k_player, StringField{&GameConfig::player_name}},
        {"player_color", ConfigSection::k_player,
         ColorField{&GameConfig::player_color_r, &GameConfig::player_color_g,
                    &GameConfig::player_color_b}},
        {"effect_color", ConfigSection::k_player,
         ColorField{&GameConfig::effect_color_r, &GameConfig::effect_color_g,
                    &GameConfig::effect_color_b}},
        {"player_gender", ConfigSection::k_game,
         EnumField{&GameConfig::player_gender,
                   {genderName(Gender::k_male), genderName(Gender::k_female)}}},
        {"color_scheme", ConfigSection::k_game,
         EnumField{&GameConfig::color_scheme, {"default", "canonical", "override"}}},
        {"color_own_team", ConfigSection::k_game,
         ColorField{&GameConfig::color_own_team_r, &GameConfig::color_own_team_g,
                    &GameConfig::color_own_team_b}},
        {"color_own_team_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_own_team_percent, 0, 100}},
        {"color_own_player", ConfigSection::k_game,
         ColorField{&GameConfig::color_own_player_r, &GameConfig::color_own_player_g,
                    &GameConfig::color_own_player_b}},
        {"color_own_player_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_own_player_percent, 0, 100}},
        {"color_own_effect", ConfigSection::k_game,
         ColorField{&GameConfig::color_own_effect_r, &GameConfig::color_own_effect_g,
                    &GameConfig::color_own_effect_b}},
        {"color_own_effect_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_own_effect_percent, 0, 100}},
        {"color_own_projectile", ConfigSection::k_game,
         ColorField{&GameConfig::color_own_projectile_r, &GameConfig::color_own_projectile_g,
                    &GameConfig::color_own_projectile_b}},
        {"color_own_projectile_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_own_projectile_percent, 0, 100}},
        {"color_enemy_team", ConfigSection::k_game,
         ColorField{&GameConfig::color_enemy_team_r, &GameConfig::color_enemy_team_g,
                    &GameConfig::color_enemy_team_b}},
        {"color_enemy_team_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_enemy_team_percent, 0, 100}},
        {"color_enemy_player", ConfigSection::k_game,
         ColorField{&GameConfig::color_enemy_player_r, &GameConfig::color_enemy_player_g,
                    &GameConfig::color_enemy_player_b}},
        {"color_enemy_player_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_enemy_player_percent, 0, 100}},
        {"color_enemy_effect", ConfigSection::k_game,
         ColorField{&GameConfig::color_enemy_effect_r, &GameConfig::color_enemy_effect_g,
                    &GameConfig::color_enemy_effect_b}},
        {"color_enemy_effect_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_enemy_effect_percent, 0, 100}},
        {"color_enemy_projectile", ConfigSection::k_game,
         ColorField{&GameConfig::color_enemy_projectile_r, &GameConfig::color_enemy_projectile_g,
                    &GameConfig::color_enemy_projectile_b}},
        {"color_enemy_projectile_percent", ConfigSection::k_game,
         IntField{&GameConfig::color_enemy_projectile_percent, 0, 100}},
        {"player_uid", ConfigSection::k_player, StringField{&GameConfig::player_uid}, true},
        {"tutorial_completed", ConfigSection::k_player, BoolField{&GameConfig::tutorial_completed}},
        {"speed_unit", ConfigSection::k_game,
         EnumField{&GameConfig::speed_unit, {"kmh", "ms", "mph"}}},
        {"client_record_replays", ConfigSection::k_recording,
         BoolField{&GameConfig::client_record_replays}},
        {"client_replay_fidelity", ConfigSection::k_recording,
         EnumField{&GameConfig::client_replay_fidelity, {"low", "high"}}},
        {"replay_ring", ConfigSection::k_recording, BoolField{&GameConfig::replay_ring}},
        {"spectator_rewind_buffer", ConfigSection::k_recording,
         BoolField{&GameConfig::spectator_rewind_buffer}},
        {"kill_cam", ConfigSection::k_game, BoolField{&GameConfig::kill_cam}},
        {"auto_close_spawn_screen", ConfigSection::k_game,
         BoolField{&GameConfig::auto_close_spawn_screen}},
        {"simulated_ping_ms", ConfigSection::k_game,
         IntField{&GameConfig::simulated_ping_ms, 0, 1000}},

        {"server_name", ConfigSection::k_server, StringField{&GameConfig::server_name}},
        {"map_path", ConfigSection::k_server, StringField{&GameConfig::map_path}},
        {"game_mode", ConfigSection::k_server,
         EnumField{&GameConfig::game_mode, modeTokens(true), modeTokens(false)}},
        {"max_players", ConfigSection::k_server,
         IntField{&GameConfig::max_players, 1, k_max_players_limit}},
        {"score_limit", ConfigSection::k_server, IntField{&GameConfig::score_limit, 0, 1'000'000}},
        {"match_limit", ConfigSection::k_server, IntField{&GameConfig::match_limit, -1, 100}},
        {"map_time_limit_s", ConfigSection::k_server,
         IntField{&GameConfig::map_time_limit_s, -1, 24 * 60 * 60}},
        {"time_limit_s", ConfigSection::k_server,
         IntField{&GameConfig::time_limit_s, 0, 24 * 60 * 60}},
        {"friendly_fire", ConfigSection::k_server, BoolField{&GameConfig::friendly_fire}},
        {"warmup_s", ConfigSection::k_server, IntField{&GameConfig::warmup_s, 0, 3600}},
        {"intermission_s", ConfigSection::k_server, IntField{&GameConfig::intermission_s, 0, 3600}},
        {"record_replays", ConfigSection::k_server, BoolField{&GameConfig::record_replays}},
        {"max_spectators", ConfigSection::k_server,
         IntField{&GameConfig::max_spectators, 0, k_max_players_limit}},
        {"team_count", ConfigSection::k_server, IntField{&GameConfig::team_count, 0, k_max_teams}},
        {"bots", ConfigSection::k_server,
         IntField{&GameConfig::bots, 0, static_cast<int>(k_max_bots)}},
        {"bot_team", ConfigSection::k_server,
         IntField{&GameConfig::bot_team, 0, static_cast<int>(k_max_teams)}},
        {"respawn_delay_s", ConfigSection::k_server,
         DoubleField{&GameConfig::respawn_delay_s, 0.0, 10.0}},
        {"spectator_delay_s", ConfigSection::k_server,
         IntField{&GameConfig::spectator_delay_s, 0, 300}},
        {"spawn_reservation_distance_m", ConfigSection::k_server,
         DoubleField{&GameConfig::spawn_reservation_distance_m, 0.0, 50.0}},
        {"suit_cap_light", ConfigSection::k_server, IntField{&GameConfig::suit_cap_light, -1, 3}},
        {"suit_cap_medium", ConfigSection::k_server, IntField{&GameConfig::suit_cap_medium, -1, 3}},
        {"suit_cap_heavy", ConfigSection::k_server, IntField{&GameConfig::suit_cap_heavy, -1, 3}},
        {"flag_return_s", ConfigSection::k_server, IntField{&GameConfig::flag_return_s, 0, 3600}},
        {"ctf_overtime_min", ConfigSection::k_server,
         IntField{&GameConfig::ctf_overtime_min, -1, 600}},
        {"flag_kill_holder", ConfigSection::k_server,
         IntField{&GameConfig::flag_kill_holder, 0, 1000}},
        {"flag_kill_others", ConfigSection::k_server,
         IntField{&GameConfig::flag_kill_others, 0, 1000}},
        {"flag_hold_score", ConfigSection::k_server,
         IntField{&GameConfig::flag_hold_score, 0, 1000}},
        {"replay_fidelity", ConfigSection::k_server,
         EnumField{&GameConfig::replay_fidelity, {"low", "high"}}},
        {"net_port", ConfigSection::k_server, IntField{&GameConfig::net_port, 1, 65535}},
        {"upnp", ConfigSection::k_server, BoolField{&GameConfig::upnp}},
        {"admin_password", ConfigSection::k_server, StringField{&GameConfig::admin_password}},
        {"server_clamp", ConfigSection::k_server,
         EnumField{&GameConfig::server_clamp, {"none", "y0", "no_slice"}}},

        {"mouse_dpi", ConfigSection::k_input, IntField{&GameConfig::mouse_dpi, 100, 32000}},
        {"mouse_cm_per_360", ConfigSection::k_input,
         DoubleField{&GameConfig::mouse_cm_per_360, 1.0, 200.0}},
        {"mouse_fov_scaling", ConfigSection::k_input, BoolField{&GameConfig::mouse_fov_scaling}},

        {"bind_move_left", ConfigSection::k_input, BindingField{&GameConfig::bind_move_left}},
        {"bind_move_right", ConfigSection::k_input, BindingField{&GameConfig::bind_move_right}},
        {"bind_move_forward", ConfigSection::k_input, BindingField{&GameConfig::bind_move_forward}},
        {"bind_move_back", ConfigSection::k_input, BindingField{&GameConfig::bind_move_back}},
        {"bind_up", ConfigSection::k_input, BindingField{&GameConfig::bind_up}},
        {"bind_down", ConfigSection::k_input, BindingField{&GameConfig::bind_down}},
        {"bind_jump", ConfigSection::k_input, BindingField{&GameConfig::bind_jump}},
        {"bind_ski", ConfigSection::k_input, BindingField{&GameConfig::bind_ski}},
        {"bind_attach", ConfigSection::k_input, BindingField{&GameConfig::bind_attach}},
        {"bind_jet", ConfigSection::k_input, BindingField{&GameConfig::bind_jet}},
        {"bind_ski_down", ConfigSection::k_input, BindingField{&GameConfig::bind_ski_down}},
        {"bind_up_jump", ConfigSection::k_input, BindingField{&GameConfig::bind_up_jump}},
        {"bind_up_jet", ConfigSection::k_input, BindingField{&GameConfig::bind_up_jet}},
        {"bind_up_jump_jet", ConfigSection::k_input, BindingField{&GameConfig::bind_up_jump_jet}},
        {"bind_fire", ConfigSection::k_input, BindingField{&GameConfig::bind_fire}},
        {"bind_throw", ConfigSection::k_input, BindingField{&GameConfig::bind_throw}},
        {"bind_melee", ConfigSection::k_input, BindingField{&GameConfig::bind_melee}},
        {"bind_reload", ConfigSection::k_input, BindingField{&GameConfig::bind_reload}},
        {"bind_toggle_view", ConfigSection::k_input, BindingField{&GameConfig::bind_toggle_view}},
        {"bind_toggle_slice_view", ConfigSection::k_input,
         BindingField{&GameConfig::bind_toggle_slice_view}},
        {"bind_view_first", ConfigSection::k_input, BindingField{&GameConfig::bind_view_first}},
        {"bind_view_third_1", ConfigSection::k_input, BindingField{&GameConfig::bind_view_third_1}},
        {"bind_view_third_2", ConfigSection::k_input, BindingField{&GameConfig::bind_view_third_2}},
        {"bind_view_third_3", ConfigSection::k_input, BindingField{&GameConfig::bind_view_third_3}},
        {"bind_weapon_slot_1", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_1}},
        {"bind_weapon_slot_2", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_2}},
        {"bind_weapon_slot_3", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_3}},
        {"bind_weapon_slot_4", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_4}},
        {"bind_weapon_slot_melee", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_melee}},
        {"bind_weapon_slot_arm", ConfigSection::k_input,
         BindingField{&GameConfig::bind_weapon_slot_arm}},
        {"bind_weapon_next", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_next}},
        {"bind_weapon_prev", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_prev}},
        {"bind_weapon_last", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_last}},
        {"bind_fov_hold_in", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_hold_in}},
        {"bind_fov_hold_out", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_hold_out}},
        {"bind_fov_step_in", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_step_in}},
        {"bind_fov_step_out", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_step_out}},
        {"bind_fov_min", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_min}},
        {"bind_fov_max", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_max}},
        {"bind_fov_reset", ConfigSection::k_input, BindingField{&GameConfig::bind_fov_reset}},
        {"bind_trajectory_preview", ConfigSection::k_input,
         BindingField{&GameConfig::bind_trajectory_preview}},
        {"bind_marker_laser", ConfigSection::k_input, BindingField{&GameConfig::bind_marker_laser}},
        {"trajectory_preview_toggle", ConfigSection::k_input,
         BoolField{&GameConfig::trajectory_preview_toggle}},
        {"marker_laser_toggle", ConfigSection::k_input,
         BoolField{&GameConfig::marker_laser_toggle}},
        {"melee_deploy_toggle", ConfigSection::k_input,
         BoolField{&GameConfig::melee_deploy_toggle}},
        {"jet_down_enabled", ConfigSection::k_input, BoolField{&GameConfig::jet_down_enabled}},
        {"attach_with_ski", ConfigSection::k_input, BoolField{&GameConfig::attach_with_ski}},
        {"attach_with_direction", ConfigSection::k_input,
         BoolField{&GameConfig::attach_with_direction}},
        {"attach_mode", ConfigSection::k_input,
         EnumField{&GameConfig::attach_mode, {"hold", "toggle"}}},
        {"dash_double_tap_ms", ConfigSection::k_input,
         IntField{&GameConfig::dash_double_tap_ms, 0, 5000}},
        {"dash_while_carrying", ConfigSection::k_input,
         BoolField{&GameConfig::dash_while_carrying}},
        {"bind_open_menu", ConfigSection::k_input, BindingField{&GameConfig::bind_open_menu}},
        {"bind_respawn", ConfigSection::k_input, BindingField{&GameConfig::bind_respawn}},
        {"bind_map", ConfigSection::k_input, BindingField{&GameConfig::bind_map}},
        {"bind_loadout_screen", ConfigSection::k_input,
         BindingField{&GameConfig::bind_loadout_screen}},
        {"bind_match_summary", ConfigSection::k_input,
         BindingField{&GameConfig::bind_match_summary}},
        {"bind_chat", ConfigSection::k_input, BindingField{&GameConfig::bind_chat}},
        {"bind_chat_team", ConfigSection::k_input, BindingField{&GameConfig::bind_chat_team}},
        {"bind_voice_menu", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_menu}},
        {"bind_voice_top_1", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_1}},
        {"bind_voice_top_2", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_2}},
        {"bind_voice_top_3", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_3}},
        {"bind_voice_top_4", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_4}},
        {"bind_voice_top_5", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_5}},
        {"bind_voice_mid_1", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_mid_1}},
        {"bind_voice_mid_2", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_mid_2}},
        {"bind_voice_mid_3", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_mid_3}},
        {"bind_voice_mid_4", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_mid_4}},
        {"bind_voice_mid_5", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_mid_5}},
        {"bind_voice_bot_1", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_bot_1}},
        {"bind_voice_bot_2", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_bot_2}},
        {"bind_voice_bot_3", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_bot_3}},
        {"bind_voice_bot_4", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_bot_4}},
        {"bind_voice_bot_5", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_bot_5}},
        {"bind_screenshot", ConfigSection::k_input, BindingField{&GameConfig::bind_screenshot}},
        {"bind_time_faster", ConfigSection::k_input, BindingField{&GameConfig::bind_time_faster}},
        {"bind_time_slower", ConfigSection::k_input, BindingField{&GameConfig::bind_time_slower}},
        {"bind_time_reset", ConfigSection::k_input, BindingField{&GameConfig::bind_time_reset}},
        {"bind_time_pause", ConfigSection::k_input, BindingField{&GameConfig::bind_time_pause}},
        {"bind_replay_record", ConfigSection::k_input,
         BindingField{&GameConfig::bind_replay_record}},
        {"bind_replay_save_ring", ConfigSection::k_input,
         BindingField{&GameConfig::bind_replay_save_ring}},
        {"bind_replay_back", ConfigSection::k_input, BindingField{&GameConfig::bind_replay_back}},
        {"bind_replay_forward", ConfigSection::k_input,
         BindingField{&GameConfig::bind_replay_forward}},
        {"bind_replay_start", ConfigSection::k_input, BindingField{&GameConfig::bind_replay_start}},
        {"bind_replay_end", ConfigSection::k_input, BindingField{&GameConfig::bind_replay_end}},
        {"bind_spec_next_team_1", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_next_team_1}},
        {"bind_spec_next_team_2", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_next_team_2}},
        {"bind_spec_prev_team_1", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_prev_team_1}},
        {"bind_spec_prev_team_2", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_prev_team_2}},
        {"bind_spec_top_view", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_top_view}},
        {"bind_spec_first_person", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_first_person}},
        {"bind_spec_third_person", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_third_person}},
        {"bind_spec_freelook", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_freelook}},
        {"bind_spec_toggle_free", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_toggle_free}},
        {"bind_spec_next", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_next}},
        {"bind_spec_slower", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_slower}},
        {"bind_spec_faster", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_faster}},
        {"bind_spec_pause", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_pause}},
        {"bind_spec_speed_reset", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_speed_reset}},
        {"bind_spec_hud", ConfigSection::k_input, BindingField{&GameConfig::bind_spec_hud}},
        {"bind_spec_fly_boost", ConfigSection::k_input,
         BindingField{&GameConfig::bind_spec_fly_boost}},
        {"bind_loadout_1", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_1}},
        {"bind_loadout_2", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_2}},
        {"bind_loadout_3", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_3}},
        {"bind_loadout_4", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_4}},
        {"bind_loadout_5", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_5}},
        {"bind_loadout_6", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_6}},
        {"bind_loadout_7", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_7}},
        {"bind_loadout_8", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_8}},
        {"bind_loadout_9", ConfigSection::k_input, BindingField{&GameConfig::bind_loadout_9}},

        {"screenshot_dir", ConfigSection::k_graphics, StringField{&GameConfig::screenshot_dir}},
    };
    static bool const k_loadout_fields_appended = [] {
        std::vector<FieldDescriptor> loadout_fields = loadoutFieldDescriptors();
        k_table.insert(k_table.end(), std::make_move_iterator(loadout_fields.begin()),
                       std::make_move_iterator(loadout_fields.end()));
        return true;
    }();
    (void)k_loadout_fields_appended;
    static bool const k_hud_fields_appended = [] {
        std::vector<FieldDescriptor> hud_fields = hudElementFieldDescriptors();
        k_table.insert(k_table.end(), std::make_move_iterator(hud_fields.begin()),
                       std::make_move_iterator(hud_fields.end()));
        std::vector<FieldDescriptor> spectator_fields = spectatorElementFieldDescriptors();
        k_table.insert(k_table.end(), std::make_move_iterator(spectator_fields.begin()),
                       std::make_move_iterator(spectator_fields.end()));
        return true;
    }();
    (void)k_hud_fields_appended;
    static bool const k_advanced_marked = [] {
        for (FieldDescriptor& field : k_table) {
            field.advanced = isAdvancedKey(field.key);
            field.help = fieldHelp(field.key);
        }
        return true;
    }();
    (void)k_advanced_marked;
    return k_table;
}

// Latched by fieldDescriptors()'s first call -- cheap enforcement of setEnumFieldChoices' \pre
// (its FIRST call, for any key, must run before the table is ever read). Not a synchronization
// primitive: the whole descriptor table is single-writer-then-many-readers by construction
// (installLoadoutChoices runs once, single-threaded, at startup, before session threads start), so
// a plain bool is enough to catch a misordered call in a debug build without adding a mutex to a
// hot read path.
bool g_field_descriptors_read = false;
// Latched by setEnumFieldChoices' first successful call. installLoadoutChoices is documented
// idempotent -- safe to call again later, including after g_field_descriptors_read has gone true
// (a re-install refreshing already-published choices to the same values is not the race the \pre
// guards against) -- so the debug assert below only fires for a genuinely uninitialized read: the
// very FIRST install landing too late, after something already read the table.
bool g_enum_choices_ever_installed = false;

}  // namespace

std::vector<FieldDescriptor> const& fieldDescriptors() {
    g_field_descriptors_read = true;
    return mutableFieldDescriptors();
}

bool fieldAppliesToMode(std::string_view key, ModeKind kind) {
    ModeRules const preset = rulesFor(kind);
    bool const kills = preset.scoring == ScoringKind::k_kills;
    if (key == "score_limit") return preset.scoring != ScoringKind::k_none;
    if (key == "match_limit" || key == "map_time_limit_s") {
        return usesLadder(preset.kind, preset.life);
    }
    if (key == "friendly_fire" || key == "bot_team") return preset.team_count > 0;
    if (key == "ctf_overtime_min") return kind == ModeKind::k_ctf;
    if (key == "flag_hold_score") return preset.team_count == 0 && kills;
    if (key == "flag_kill_holder" || key == "flag_kill_others") {
        return kills || preset.scoring == ScoringKind::k_lives;
    }
    return true;
}

void setEnumFieldChoices(std::string_view key, std::vector<std::string_view> choices) {
    assert((!g_field_descriptors_read || g_enum_choices_ever_installed) &&
           "setEnumFieldChoices' FIRST call (for any key) must run before fieldDescriptors() is "
           "first read (before any parse/serialize/schema call and before other threads start); "
           "a later idempotent re-install is fine even after a read");
    g_enum_choices_ever_installed = true;
    for (FieldDescriptor& field : mutableFieldDescriptors()) {
        if (field.key != key) continue;
        if (auto* enum_field = std::get_if<EnumField>(&field.spec)) {
            enum_field->choices = std::move(choices);
        }
        return;
    }
}

}  // namespace unbound
