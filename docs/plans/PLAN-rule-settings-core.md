# PLAN-rule-settings-core: the match-rule settings table and the rabbit/ftdm mode presets as game data

Status: ready
Pair: low
Backlog source: docs/backlog/command-line-interface.md lines "settings (list of all server settings <- yes, we need to add the server settings to the interface>)" and "mode (ctf, duel, ffa, shootout, tdm; rabbit (ffa with flag settings), ftdm (tdm with flag settings))" (plan 5 of 7)
Concept sources: guidance/unbound - menus.csv row "… manage admin rights and server settings from here, too." The preset numbers come from the shipped server presets `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` (docs/status/config.md: "Shipped server presets besides `default`: `rabbit` (ffa, only the carrier scores) and `ftdm` (tdm on lives, carrier kills cost 2)").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: nothing; a leaf in `//unbound/game`. Can run beside PLAN-command-grammar.

## Goal

One table says which match rules a running server may change by command, how their values are written and in which range, and two named mode presets (rabbit, ftdm) say which rules they set. PLAN-rule-settings-apply and PLAN-rule-settings-chat build the session and chat sides on it; keeping it in `//unbound/game` lets the server, the session and the client's tab completion read the same names.

## Scope

- In: `unbound/game/rule_settings.hpp/.cpp` (new target `//unbound/game:rule_settings`): `k_rule_settings` (16 keys), lookup, value parse and text, current value, "applies to these rules", apply one and apply an overlay; `k_mode_presets` (rabbit, ftdm), lookup, apply.
- Out: any user of it (the next two plans); `respawn_delay_s` (developer decision: stays a startup key, follow-up with ISSUE 26-08-08-00); startup keys (server_name, net_port, upnp, max_players, map_path, game_mode, bots, bot_team, record_replays, replay_fidelity, server_clamp, spawn_reservation_distance_m, admin_password) are not rule settings and never listed by command (developer decision: settable keys only).

## Current state

- `unbound/game/game_mode.hpp` `struct ModeRules` (kind, team_count, scoring, life, score_limit, time_limit_s, warmup_s, intermission_s, friendly_fire, flag_return_s (default 60, no preset overrides it), overtime_min, match_limit, map_time_limit_s, suit_cap_thirds[3], flag_kill_holder, flag_kill_others, flag_hold_score); `constexpr ModeRules rulesFor(ModeKind)`; `k_max_teams = 4`. Target `//unbound/game:game_mode` (deps `//unbound/common:suit`). `//unbound/game` reaches nothing in `//src` (`scripts/check_structural_deps.sh` assertion 7).
- `src/unbound/config/game_config.cpp` `modeRulesFromConfig`: config semantics with "keep the preset" markers (score_limit, warmup_s, intermission_s, time_limit_s, flag_return_s: 0 keeps; match_limit, map_time_limit_s: 0 keeps, -1 sets 0; suit caps: -1 keeps; team_count: 0 keeps; flag_kill_holder/others/hold_score copied whatever their value; ctf_overtime_min into overtime_min only for k_ctf).
- Config ranges (`config/game_config_fields.cpp` k_server rows): score_limit 0..1'000'000, match_limit -1..100, map_time_limit_s -1..86400, time_limit_s 0..86400, warmup_s 0..3600, intermission_s 0..3600, team_count 0..k_max_teams, suit caps -1..3, flag_return_s 0..3600, ctf_overtime_min -1..600, flag_kill_holder/others, flag_hold_score 0..1000, friendly_fire bool.
- `configs/rabbit.server.cfg`: game_mode ffa, score_limit 300, flag_kill_holder 10, flag_kill_others 0, flag_hold_score 1, every other rule key at its keep-the-preset marker or the shared default (flag_return_s 60). `configs/ftdm.server.cfg`: game_mode tdm, score_limit 50, flag_kill_holder 2, flag_kill_others 1, flag_hold_score 0, the rest likewise. Both are in `//configs:default_cfgs`, a data dep of the config tests.

## Design

- Rule semantics, not config semantics: a value is what lands in `ModeRules` (score_limit 0 means 0, not "keep the preset"). So the ranges are the config ranges without the keep markers: match_limit and map_time_limit_s start at 0, suit caps at 0, team_count at 1, flag_return_s at 1 (0 is only the config's keep marker).
- `ruleSettingApplies`: `team_count` only to rules with teams (`team_count > 0`: a teamless mode stays teamless); `ctf_overtime_min` only to `kind == k_ctf` (the config applies it the same way); every other key always.
- Presets carry exactly the rule values in which their shipped cfg file differs from `rulesFor(kind)` after `modeRulesFromConfig`, so `withModePreset(rulesFor(kind), preset) == modeRulesFromConfig(<preset cfg>)` holds; a config-package test binds the two homes of these numbers.
- Data in the header (`constexpr` arrays); the algorithms in the .cpp. No dependency beyond `:game_mode`.

### Public API sketch

```cpp
/// \brief How a rule setting's value is written in a command.
enum class RuleSettingKind : std::uint8_t {
    k_integer,  ///< decimal, optional leading '-', at most 9 digits
    k_bool,     ///< true | false | on | off (ASCII case-insensitive); held as 1 / 0
};

/// \brief One match rule a running server may change: its server-config key, value kind and
///   accepted range (rule semantics: the value is what ModeRules holds).
struct RuleSetting {
    std::string_view key;
    RuleSettingKind kind = RuleSettingKind::k_integer;
    std::int64_t min = 0;
    std::int64_t max = 0;  ///< k_bool: min 0, max 1
};

/// \brief Every rule setting, in the order /list settings shows them.
inline constexpr std::array<RuleSetting, 16> k_rule_settings{{
    {"score_limit", RuleSettingKind::k_integer, 0, 1'000'000},
    {"match_limit", RuleSettingKind::k_integer, 0, 100},
    {"map_time_limit_s", RuleSettingKind::k_integer, 0, 86'400},
    {"time_limit_s", RuleSettingKind::k_integer, 0, 86'400},
    {"friendly_fire", RuleSettingKind::k_bool, 0, 1},
    {"warmup_s", RuleSettingKind::k_integer, 0, 3'600},
    {"intermission_s", RuleSettingKind::k_integer, 0, 3'600},
    {"team_count", RuleSettingKind::k_integer, 1, k_max_teams},
    {"suit_cap_light", RuleSettingKind::k_integer, 0, 3},
    {"suit_cap_medium", RuleSettingKind::k_integer, 0, 3},
    {"suit_cap_heavy", RuleSettingKind::k_integer, 0, 3},
    {"flag_return_s", RuleSettingKind::k_integer, 1, 3'600},
    {"ctf_overtime_min", RuleSettingKind::k_integer, -1, 600},
    {"flag_kill_holder", RuleSettingKind::k_integer, 0, 1'000},
    {"flag_kill_others", RuleSettingKind::k_integer, 0, 1'000},
    {"flag_hold_score", RuleSettingKind::k_integer, 0, 1'000},
}};

/// \brief The row whose key equals `key` byte for byte, or nullptr.
[[nodiscard]] RuleSetting const* findRuleSetting(std::string_view key);

/// \brief `text` as a value of `setting`, or nullopt.
/// \detail k_integer: an optional '-' then 1 to 9 decimal digits, nothing else ("+1", "1.0",
///   " 1", "" are not integers), and the value within [min, max]. k_bool: "true" or "on" -> 1,
///   "false" or "off" -> 0, ASCII case-insensitive; anything else nullopt. Pure.
[[nodiscard]] std::optional<std::int64_t> parseRuleSettingValue(RuleSetting const& setting,
                                                                std::string_view text);

/// \brief How `value` is written: k_bool "true" (non-zero) or "false"; k_integer decimal with a
///   leading '-' when negative. Pure.
[[nodiscard]] std::string ruleSettingText(RuleSetting const& setting, std::int64_t value);

/// \brief Whether `setting` changes `rules` at all: team_count only when rules.team_count > 0;
///   ctf_overtime_min only when rules.kind == ModeKind::k_ctf; every other key always. Pure.
[[nodiscard]] bool ruleSettingApplies(RuleSetting const& setting, ModeRules const& rules);

/// \brief The value `rules` holds for `setting` (friendly_fire 1 or 0; suit caps the thirds at
///   that suit's index; ctf_overtime_min is overtime_min). Pure.
[[nodiscard]] std::int64_t ruleSettingValue(ModeRules const& rules, RuleSetting const& setting);

/// \brief `rules` with `setting` set to `value` where ruleSettingApplies, else `rules` unchanged.
///   Afterwards ruleSettingValue(result, setting) == value whenever it applied. Pure.
/// \pre parseRuleSettingValue would accept `value` (min <= value <= max).
[[nodiscard]] ModeRules withRuleSetting(ModeRules rules, RuleSetting const& setting,
                                        std::int64_t value);

/// \brief Rule settings set by command: key -> value.
using RuleOverlay = std::map<std::string, std::int64_t, std::less<>>;

/// \brief `rules` with every overlay entry applied by withRuleSetting, in k_rule_settings order
///   (team_count's applicability judged on the rules as they stand when it is reached); a key
///   with no row is ignored. Pure.
/// \pre every value is within its row's range.
[[nodiscard]] ModeRules withRuleOverlay(ModeRules rules, RuleOverlay const& overlay);

/// \brief A named mode preset: a mode plus rule values (the shipped server presets).
struct ModePreset {
    std::string_view name;
    ModeKind kind = ModeKind::k_roam;
    std::array<std::pair<std::string_view, std::int64_t>, 4> values{};
};

/// \brief The presets, in /list modes order after the plain modes.
inline constexpr std::array<ModePreset, 2> k_mode_presets{{
    {"rabbit", ModeKind::k_ffa,
     {{{"score_limit", 300}, {"flag_kill_holder", 10}, {"flag_kill_others", 0},
       {"flag_hold_score", 1}}}},
    {"ftdm", ModeKind::k_tdm,
     {{{"score_limit", 50}, {"flag_kill_holder", 2}, {"flag_kill_others", 1},
       {"flag_hold_score", 0}}}},
}};

/// \brief The preset named `name` byte for byte, or nullptr.
[[nodiscard]] ModePreset const* findModePreset(std::string_view name);

/// \brief `rules` with each of `preset`'s values applied by withRuleSetting, in its order. Pure.
[[nodiscard]] ModeRules withModePreset(ModeRules rules, ModePreset const& preset);
```

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| unbound/game/rule_settings.hpp (new) | //unbound/game:rule_settings | 0 |

Changed files: 3 (`rule_settings.hpp`, `rule_settings.cpp`, `unbound/game/BUILD.bazel`); one module. About 25 coder turns.

### Derived data

None.

## Acceptance criteria

1. `k_rule_settings` has the 16 rows of the sketch; every key is a `ConfigSection::k_server` descriptor key, and each row's range lies inside that descriptor's range (bool rows on BoolFields) — a config-package relation test.
2. For each preset P: `withModePreset(rulesFor(P.kind), P) == modeRulesFromConfig(<configs/P.name.server.cfg parsed>)` — a config-package relation test over `//configs:default_cfgs`.
3. `parseRuleSettingValue`, `ruleSettingText`, `ruleSettingApplies`, `ruleSettingValue`, `withRuleSetting`, `withRuleOverlay`, `findRuleSetting`, `findModePreset` behave as documented.
4. `scripts/check_structural_deps.sh` (assertion 7: game reaches nothing in //src), `bazel test //...` and the dependency checks pass.

## Test contract

- `findRuleSetting` / `findModePreset`: each key or name; "", a case variant ("Score_Limit": nullptr), a prefix ("score": nullptr).
- `parseRuleSettingValue` integer: min, max, min - 1, max + 1 (nullopt), "-1" for ctf_overtime_min (accepted) and for score_limit (below min), "+1", "1.0", " 1", "", 9 digits within range, 10 digits; bool: true/false/on/off in mixed case, "1", "yes", "" (nullopt).
- `ruleSettingText`: bool both values; negative and zero integers.
- `ruleSettingApplies`: team_count on rulesFor of a mode with teams and one without; ctf_overtime_min on k_ctf and on another mode; any other key on both.
- `ruleSettingValue` / `withRuleSetting`: round trip for every row on a rules value where it applies (derive the test value from the row's range, e.g. its max, not a literal); not applying: rules unchanged (whole-struct equality).
- `withRuleOverlay`: empty overlay (unchanged); unknown key (ignored); team_count on a teamless mode (ignored); two keys at once.
- `withModePreset`: the two config relation tests of acceptance 1 and 2 (they live in `src/unbound/config/`, which may depend on game); no literal preset numbers in tests.
- Do not test: the numbers in the table as literals (ranges are exercised through min/max of the row).

## Playtest steps

None (no behaviour a player sees until PLAN-rule-settings-chat).

## Sequencing

1. `unbound/game/rule_settings.hpp/.cpp` and its `cc_library` (deps `:game_mode`, `visibility` public like its neighbours). Builds alone.

Parallel with every other plan of the draft (new files only).

## Out of scope / follow-ups

- `respawn_delay_s` as a live setting (session-captured today, ISSUE 26-08-08-00).
- The config descriptors reading their rule ranges from this table (single source of the ranges); for now acceptance 1's relation test binds them.
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".
