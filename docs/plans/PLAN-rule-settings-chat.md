# PLAN-rule-settings-chat: rule settings and the rabbit/ftdm presets on the chat command line

Status: ready
Pair: normal
Backlog source: docs/backlog/command-line-interface.md lines "settings (list of all server settings <- yes, we need to add the server settings to the interface>)", "mode (ctf, duel, ffa, shootout, tdm; rabbit (ffa with flag settings), ftdm (tdm with flag settings))" and "preamble (vote <command>: … force: same but directly set, only for admins)" (plan 7 of 7). Developer decisions: settable keys only, ever (no read-only startup keys in `/list settings`); settings apply at the next map change.
Concept sources: guidance/unbound - menus.csv row "… manage admin rights and server settings from here, too."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-rule-settings-apply (SetRuleSettingCommand, `preset` fields, `CommandContext::rule_overlay` / `running_preset`), PLAN-kickban-mute (help and grammar files), PLAN-chat-history-completion (`ui/chat_completion`).

## Goal

The host types `/score_limit 10`, an admin `/force friendly_fire on`, anyone `/vote warmup_s 0`, and the value holds from the next map; `/list settings` shows every match rule with its current and stored value; `rabbit` and `ftdm` are modes like any other in `/mode`, `/map … <mode>`, `/vote` and `/list modes`; Tab completes setting names.

## Scope

- In:
  - Every `k_rule_settings` key is a command word: bare for the host, after `/force`, after `/vote`; without a value it reports (anyone).
  - `/list settings` (a sixth list).
  - Preset names in mode matching and listing (`commandModeNames()` appends offered presets); mode equality includes the preset.
  - Tab completion of setting names and the `settings` list filter.
  - One help line.
- Out: startup keys (developer: settable keys only); respawn_delay_s; completing setting values.

## Current state

- After PLAN-command-grammar and PLAN-kickban-mute: `world/command_grammar.hpp` `k_command_words` (23 rows), `k_command_lists` (commands, maps, modes, players, preambles), `commandModeNames()` (offered modes in enum order); `server/chat_commands.cpp` dispatcher (rights, preambles, change forms, `/list`), `k_chat_command_help` (22 lines, each at most 48 bytes).
- After PLAN-rule-settings-apply: `CommandContext::rule_overlay` (stored settings), `CommandContext::running_preset` (empty = plain mode), both filled by GameHost and local play; `SetRuleSettingCommand{key, value}`, `ChangeMapCommand::preset`, `SetModeCommand::preset`; the executors broadcast `ruleSettingStoredLine` when a setting is stored.
- After PLAN-rule-settings-core: `unbound/game/rule_settings.hpp` (`k_rule_settings`, `findRuleSetting`, `parseRuleSettingValue`, `ruleSettingText`, `ruleSettingValue`, `k_mode_presets`, `findModePreset`).
- After PLAN-chat-history-completion: `ui/chat_completion.hpp` `completionCandidates` (first word: listed rows then preambles; after a preamble: votable/forcible rows; arguments by kind; `k_list_filter` items per list).
- No setting key equals a command word or preamble (checked against both tables; a test keeps it so).

## Design

- `world/command_grammar.hpp/.cpp` (BUILD dep `//unbound/game:rule_settings`): `k_command_lists` gains "settings" at the end (6); `commandModeNames()` = the offered modes in enum order, then each `k_mode_presets` name whose kind `isOfferedMode`, in table order.
- `server/chat_commands.cpp`:
  - Mode resolution: a matched mode name that `findModePreset` finds gives (preset.kind, name); any other gives (`modeKindFromName`, none). The running mode's name is `running_preset` when non-empty, else `modeName(rules.kind)`; "the running mode" for the map/mode forms' "unset when current" rule is equal kind and equal preset (none == empty `running_preset`). `<mode>` in reply texts (e.g. "no team 3 in <mode>", "/list modes" prefix "mode: <mode>; modes: ") becomes that running name.
  - SetModeCommand / ChangeMapCommand carry `preset` when the chosen name is a preset.
  - A command word W with no `k_command_words` row and a `findRuleSetting(W)` row S is a setting word: BareUse k_host, forcible, votable, one argument.
    - No argument (bare, any rights, also k_player): the line "<key> is <ruleSettingText(running)>", plus " (next map: <text>)" when `rule_overlay` holds a value for the key different from the running value; no command. After `/force` or `/vote` without an argument: the usage line below.
    - Exactly one argument, bare from a non-host: "use /vote <key> or, as admin, /force <key>" (as every votable change word). More than one argument: the usage line.
    - The argument through `parseRuleSettingValue(S, arg)`; nullopt: usage "usage: /<key> <min>..<max>" for k_integer, "usage: /<key> true|false" for k_bool.
    - The stored value (overlay) when present, else the running value, equals the parsed value: "<key> is already <text>", no command.
    - Else SetRuleSettingCommand{key, value} and no lines (the executor's broadcast announces it). Voted: question "set <key> to <text>".
  - `/list settings`: "settings: " + one item per `k_rule_settings` row in order, "<key> <running text>" with " (next map: <text>)" appended when the overlay holds a different value; wrapped; a filter matches the keys (items keep their full form).
  - `k_chat_command_help` gains "settings: /vote|/force <setting> <value>" (40 bytes) directly after "/spec|merc|core|deep <player>" (23 lines).
- `ui/chat_completion.cpp` (BUILD dep `//unbound/game:rule_settings`): first-word candidates are the listed rows, then every `k_rule_settings` key, then the preambles; after a preamble, the matching rows then every key; a setting word's argument is k_none; the `settings` list's items for `k_list_filter` are the keys.
- "Running value" everywhere = `ruleSettingValue(context.rules, S)`.
- No new dependency edge between packages (world -> game, ui -> game, server -> game exist).

### Public API sketch

`src/unbound/world/command_grammar.hpp`:

```cpp
/// \brief The list names /list takes, in order: "commands", "maps", "modes", "players",
///   "preambles", "settings".
inline constexpr std::array<std::string_view, 6> k_command_lists{
    "commands", "maps", "modes", "players", "preambles", "settings"};

/// \brief The mode names a command matches and lists: modeName(kind) for every kind in
///   k_all_mode_kinds order with isOfferedMode(kind), then the name of every k_mode_presets row
///   whose kind isOfferedMode, in table order.
[[nodiscard]] std::vector<std::string> commandModeNames();
```

`src/unbound/server/chat_commands.hpp`, additions to `runChatCommand`'s detail (every other rule as before):

```cpp
///   Running mode: `context.running_preset` when non-empty, else modeName(context.rules.kind);
///   it is the `<mode>` of every reply. A mode needle matches over commandModeNames(); a matched
///   preset name P chooses kind findModePreset(P)->kind with preset P, any other name its
///   ModeKind with no preset. SetModeCommand and ChangeMapCommand carry the preset. In the map
///   and mode forms `mode` is unset when the chosen (kind, preset) equals the running (kind,
///   running_preset or none).
///   Setting words: a name with no k_command_words row for which findRuleSetting gives S.
///   - no args, bare, any rights: "<key> is <running>" [+ " (next map: <stored>)" when
///     rule_overlay holds a value != running]; no command.
///   - after /force or /vote with no args, or more than one arg anywhere: "usage: /<key>
///     <min>..<max>" (k_integer) or "usage: /<key> true|false" (k_bool).
///   - one arg, bare, rights != k_host: "use /vote <key> or, as admin, /force <key>".
///   - one arg that parseRuleSettingValue rejects: the usage line.
///   - parsed value equal to the stored value (when the overlay holds one) or else to the
///     running value: "<key> is already <text>".
///   - else SetRuleSettingCommand{key, value}, no lines; voted: CallVoteCommand with question
///     "set <key> to <text>".
///   Texts use ruleSettingText; <running> is ruleSettingText(S, ruleSettingValue(context.rules,
///   S)).
///   /list settings: prefix "settings: ", one item "<key> <running>" per k_rule_settings row in
///   order, with " (next map: <stored>)" when the overlay holds a different value; the filter
///   matches keys.
///   The "no lines and a command" case now also covers an accepted setting change.
```

`k_chat_command_help`: 23 lines, "settings: /vote|/force <setting> <value>" after "/spec|merc|core|deep <player>".

`src/unbound/ui/chat_completion.hpp` `completionCandidates` detail: "first word: every listed k_command_words name, then every k_rule_settings key, then k_command_preambles; after vote/force: the votable/forcible listed rows, then every k_rule_settings key; a setting key as the command word takes no argument candidates; k_list_filter of `settings`: the k_rule_settings keys."

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| world/command_grammar.hpp | //src/unbound/world:command_grammar | chat_commands (50) and the completer |
| server/chat_commands.hpp | //src/unbound/server:chat_commands | 50 |
| ui/chat_completion.hpp | //src/unbound/ui:chat_completion | app only |

Changed files: 8 (`command_grammar.hpp/.cpp`, `world/BUILD.bazel`, `chat_commands.hpp/.cpp`, `chat_completion.hpp/.cpp`, `ui/BUILD.bazel`); modules world, server, ui. About 70-90 coder turns.

### Derived data

None.

## Acceptance criteria

1. Host bare `/score_limit 10` yields SetRuleSettingCommand{"score_limit", 10} with no lines; a k_player's bare `/score_limit 10` gets the use-/vote line; anyone's bare `/score_limit` reports the running value; `/vote score_limit 10` calls a vote "set score_limit to 10"; `/force friendly_fire on` (admin) yields value 1.
2. A value outside a row's range, a malformed one, and a second argument answer the row's usage line; a value equal to the stored (or, with none stored, running) one answers "already".
3. `/list settings` has one item per `k_rule_settings` row in order and marks exactly the keys whose stored value differs from the running one.
4. `commandModeNames()` ends with "rabbit", "ftdm" (both kinds offered); `/mode rabbit` yields SetModeCommand{k_ffa, "rabbit"}; `/map <m> ftdm` yields ChangeMapCommand{m, k_tdm, "ftdm"}; with rabbit running, `/map <m> rabbit` leaves mode unset and `/map <m> ffa` sets it (k_ffa, no preset); `/list modes` names "rabbit" as the running mode.
5. End to end on a GameHost (host ego): `/score_limit 3`, the broadcast "score_limit = 3 from the next map", then `/map <current stem>` and after its hold the running rules' score_limit is 3 and `/list settings` shows no "(next map …)" for it.
6. `completionCandidates("/sco", …)` offers "score_limit"; after "/force " it offers the keys after the rows; "/list settings " offers the keys.
7. Every `/help` line is 1..48 bytes; no setting key equals a `k_command_words` name or a preamble.
8. `bazel test //...`, `//:smoke` and the dependency checks pass.

## Test contract

- Setting words: per rights (player, admin, host) × form (bare no arg, bare one arg, /force, /vote); an integer row at min, max, min - 1, max + 1 taken from the row (not literals); a bool row with on/off/true/false and "1"; two args; equal to running (no overlay), equal to stored (overlay), stored differs from running.
- `/list settings`: empty overlay; one stored key equal to running (no mark) and one different (mark); filter by a key part.
- Presets: `commandModeNames` order (offered modes, then offered presets; derive both from the tables); `/mode` and `/map` with each preset; running preset vs plain mode equality in both directions; the running name in `/list modes` and in a refusal that names the mode.
- Completion: first word, after each preamble, list filter `settings`, a setting word followed by a space (no candidates).
- Smoke: acceptance 5 (GameHost with the session executor or `host_commands` driving `takePendingCommands`).
- Do not test: preset numbers or range numbers as literals.

## Playtest steps

`P-MOD-79` Listen host on `rabbit_hole` in tdm, one joiner:
1. Host: `/list settings`: every match rule with its value.
2. Host: `/score_limit 3`: everyone sees "score_limit = 3 from the next map"; `/score_limit` answers "score_limit is <old> (next map: 3)".
3. Host: `/map rabbit_hole`: after the countdown, `/list settings` shows "score_limit 3"; the match ends at 3 kills.
4. Joiner: `/vote mode rabbit`, host `/y`: the mode switches; `/list modes` reads "mode: rabbit; modes: …"; a kill by the flag carrier scores 10.
5. Joiner: `/score_limit 5`: "use /vote score_limit or, as admin, /force score_limit".
Wrong: the value applies at once mid-match; the mode reads "ffa" while rabbit runs; a carrier kill scores 1.

## Sequencing

1. One commit (a preset name in `commandModeNames()` without the parser's preset resolution would fall through `modeKindFromName` to the wrong kind): `command_grammar.hpp/.cpp` (sixth list, presets in `commandModeNames`, BUILD dep) and `chat_commands.hpp/.cpp` (mode resolution with presets, setting words, `/list settings`, help line).
2. `ui/chat_completion.hpp/.cpp` + BUILD dep. Builds alone.

Not parallel with PLAN-rule-settings-apply or PLAN-kickban-mute.

## Out of scope / follow-ups

- respawn_delay_s as a setting (ISSUE 26-08-08-00).
- Completing setting values (true/false, a range hint).
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every rule in the sketch is stated per input class.
- [x] Help line counted (40 bytes); counts of lists (6) and help lines (23) follow from the predecessors.
- [x] Current state: the predecessor plans' contracts; code at 082fd9f for `modeKindFromName` (returns nullopt for a preset name, hence the one-commit step 1).
- [x] No probe needed; derived data: none.
- [x] P-MOD-79 free; no "with tests" in coder steps.
- [x] world -> game, ui -> game, server -> game exist; no cycle.
- [x] Blast radius filled; 8 files, 3 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
