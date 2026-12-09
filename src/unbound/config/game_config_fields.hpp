/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

// The config schema, as data: what parseGameConfig, serializeGameConfig and
// configSchemaJson all derive from, so a field is declared in exactly one
// place. Member pointers wire each descriptor straight to the GameConfig slot
// it reads/writes -- no name-string lookup at the call site.

/// \brief A decimal integer key bounded to [min, max]: a value outside the range (or not an
///   integer) is a bad value, so the parse keeps the default and adds one note, which names the
///   key, the value and the allowed range as `allowed [<min>, <max>]`.
struct IntField {
    int GameConfig::* member;
    int min;
    int max;
};
/// \brief A yes-or-no key: the value `true` or `false`, exactly those two words. Any other
///   value (`1`, `0`, `on`, `off`, `yes`, an empty value, another case) is a bad value, so the
///   parse keeps the default and adds one note. Serialized as `true` or `false`;
///   `configSchemaJson` gives it kind "bool" and a JSON boolean default.
/// \detail The bool keys are: vsync, third_1_enabled, third_2_enabled, third_3_enabled,
///   client_record_replays, replay_ring, spectator_rewind_buffer, kill_cam,
///   auto_close_spawn_screen, mouse_fov_scaling, trajectory_preview_toggle, marker_laser_toggle,
///   melee_deploy_toggle, jet_down_enabled, attach_with_ski, attach_with_direction,
///   dash_while_carrying, and body_motion, death_debris, tutorial_completed, upnp,
///   friendly_fire, record_replays.
struct BoolField {
    bool GameConfig::* member;
};
/// \brief A decimal floating-point key bounded to [min, max]: a value outside the range, a
///   non-finite value (nan, inf) or one that is not a number is a bad value, so the parse keeps
///   the default and adds one note, which names the key, the value and the allowed range as
///   `allowed [<min>, <max>]`.
struct DoubleField {
    double GameConfig::* member;
    double min;
    double max;
};
/// \brief A free-text key: any value is accepted as written, after the line parser trims the
///   whitespace around it, and never adds a note. An empty value (`key =`) parses to the empty
///   string without a warning.
struct StringField {
    std::string GameConfig::* member;
};
/// \brief A field whose value is one token of a fixed set.
/// \detail `choices` are the tokens both editors offer, in display order. `unlisted` are tokens
///   the parser also accepts and serialization writes back unchanged, which neither editor
///   offers: a file may name one, and an editor then shows it as the current value until the
///   player picks an offered one. A value in neither list fails the parse (warning, the field
///   keeps its default). `configSchemaJson` lists `unlisted` as `"unlisted":[...]` after
///   `"choices"`, and leaves the key out when `unlisted` is empty. `setEnumFieldChoices`
///   replaces `choices` only.
struct EnumField {
    std::string GameConfig::* member;
    std::vector<std::string_view> choices;
    std::vector<std::string_view> unlisted{};
};
// "#RRGGBB", backed by three separate 0-255 int members.
struct ColorField {
    int GameConfig::* r;
    int GameConfig::* g;
    int GameConfig::* b;
};
struct BindingField {
    GameConfig::Binding GameConfig::* member;
};

using FieldSpec = std::variant<IntField, BoolField, DoubleField, StringField, EnumField, ColorField,
                               BindingField>;

struct FieldDescriptor {
    std::string_view key;
    ConfigSection section;
    FieldSpec spec;
    // True for a field the EDITORS must not show. Parsing, serialization and the config files are
    // unaffected -- a hidden field still round-trips through every save -- but the in-game
    // settings menu and the browser panel skip its row and configSchemaJson marks it
    // "hidden":true. Today only player_uid: identity stays reachable in the file, but not one
    // click away from being edited into a collision.
    bool hidden = false;
    // True for a field both EDITORS show only while their "advanced options" tick is on
    // (fine-tuning and bookkeeping). Exactly these 56 keys, no others:
    // tutorial_completed, auto_close_spawn_screen, simulated_ping_ms, spectator_fly_speed_mps,
    // spectator_fly_boost, spectator_flyto_max_speed_mps, spectator_flyto_accel_mps2,
    // spectator_flyto_turn_dps, glow_percent, third_1_distance_m, third_1_height_m, third_1_side_m,
    // third_2_distance_m, third_2_height_m, third_2_side_m, third_3_distance_m, third_3_height_m,
    // third_3_side_m, fov_step_deg, fov_transition_ms, dash_double_tap_ms, dash_while_carrying,
    // spawn_reservation_distance_m, ctf_overtime_min, bot_team, upnp, net_port, admin_password,
    // server_clamp, team_count, bots, respawn_delay_s, suit_cap_light, suit_cap_medium,
    // suit_cap_heavy, flag_return_s, flag_kill_holder, flag_kill_others, flag_hold_score,
    // replay_fidelity, and the 16 colour overrides color_own_team, color_own_team_percent,
    // color_own_player, color_own_player_percent, color_own_effect, color_own_effect_percent,
    // color_own_projectile, color_own_projectile_percent, color_enemy_team,
    // color_enemy_team_percent, color_enemy_player, color_enemy_player_percent,
    // color_enemy_effect, color_enemy_effect_percent, color_enemy_projectile,
    // color_enemy_projectile_percent.
    // Parsing, serialization and the files are unaffected; configSchemaJson marks it
    // "advanced":true.
    bool advanced = false;
    // What the field does, for an editor's tooltip: one line of plain text without a line break;
    // empty when the field has none. Every field of ConfigSection::k_server has one. Parsing and
    // serialization never read it; configSchemaJson emits it as "help".
    std::string_view help{};
};

/// \brief One row per `GameConfig` field, in the order the config file groups them.
/// \detail The rows of ConfigSection::k_server come in this order: server_name, map_path,
///   game_mode, max_players, score_limit, match_limit, map_time_limit_s, time_limit_s,
///   friendly_fire, warmup_s, intermission_s, record_replays (none of them advanced), then the
///   section's advanced rows, of which server_clamp is the last.
std::vector<FieldDescriptor> const& fieldDescriptors();

/// \brief Whether a server started in mode `kind` reads the config key `key`.
/// \detail Judged on the mode's preset `rulesFor(kind)`; a `team_count` override in the same
///   config is not considered. Per key:
///   - score_limit: the preset's scoring is not ScoringKind::k_none.
///   - match_limit, map_time_limit_s: `usesLadder(preset.kind, preset.life)`.
///   - friendly_fire, bot_team: the preset has teams (team_count > 0).
///   - ctf_overtime_min: `kind` is ModeKind::k_ctf.
///   - flag_hold_score: the preset is teamless (team_count == 0) with ScoringKind::k_kills.
///   - flag_kill_holder, flag_kill_others: the preset's scoring is k_kills or k_lives.
///   - every other key, including one no descriptor has: true.
///   Pure; total over both arguments.
[[nodiscard]] bool fieldAppliesToMode(std::string_view key, ModeKind kind);

/// \brief The canonical key `key` is a read-only alias of, or an
///   empty `string_view` if `key` names no known alias (every ordinary key, `fieldDescriptors()`'
///   own keys included, is not an alias of itself and answers empty here).
/// \detail `loadout_N_sidearm`/`_small`/`_medium`/`_large`
///   (N in 1-9) alias `loadout_N_weapon_1`/`_2`/`_3`/`_4` respectively -- the SAME `GameConfig`
///   member, since the four numbered positions are identical by construction and only the key
///   spelling differs. Read-only: `fieldDescriptors()` never lists an old key, so
///   `serializeGameConfigDomain`/`serializeGameConfig`/`configSchemaJson` never write or show
///   one -- a save always writes the new key. `parseGameConfigDomain` (game_config.cpp) is the
///   only reader: an old key it does not otherwise recognize resolves through this function to
///   the new key's own `FieldDescriptor`, so an existing personal `.loadouts.cfg` written with the
///   legacy keys keeps its own picks on load instead of falling back to the class default with an
///   "unknown key" warning. When a file names BOTH the old and the new key for the same
///   position, the new key's value wins regardless of which line comes first (see
///   `parseGameConfigDomain`'s own doc for how).
[[nodiscard]] std::string_view canonicalLoadoutKey(std::string_view key);

/// \brief Replaces the named `EnumField`'s `choices` in place -- the one mutable part of the
///   otherwise fixed descriptor table, for a field whose legal values are not known until runtime
///   (the loadouts domain: `config` stays free of a `physics` dependency, so its own enum choices
///   start empty and a caller outside this module -- config/loadout_config.hpp's
///   installLoadoutChoices -- fills them from the game's weapon/suit tables at startup).
/// \pre The FIRST call to this function (for any key) is called before `fieldDescriptors()` is
///   ever read (the first parse, serialize, `/schema` request, or config-dir seeding) and before
///   any other thread can observe the table -- this mutates shared static storage with no lock of
///   its own, so an UNINITIALIZED read racing or preceding that first install is a data race /
///   TOCTOU, not just a stale value. A LATER call (installLoadoutChoices' own documented
///   idempotent re-install) is fine even after reads have happened, since it single-threadedly
///   republishes the same values. Debug builds assert the first-call half of this:
///   `fieldDescriptors()` latches an "already read" flag on its first call, and this function
///   asserts that flag is still unset UNLESS a choices install has already landed at least once.
/// \detail No-op (beyond the precondition check) if `key` names no field, or a field whose spec is
///   not an `EnumField`.
void setEnumFieldChoices(std::string_view key, std::vector<std::string_view> choices);

}  // namespace unbound
