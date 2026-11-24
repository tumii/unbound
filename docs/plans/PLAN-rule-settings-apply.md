# PLAN-rule-settings-apply: sessions keep command-set rule settings and apply them at the next map or mode change; presets through the mode commands

Status: ready
Pair: normal
Backlog source: docs/backlog/command-line-interface.md lines "settings (list of all server settings <- yes, we need to add the server settings to the interface>)" and "mode (… rabbit (ffa with flag settings), ftdm (tdm with flag settings))" (plan 6 of 7). Developer decisions in planning: settable = the match-rule keys; they apply at the next map change ("It is fine to apply server settings only on map change (rather than restart)"); respawn_delay_s stays a startup key.
Concept sources: guidance/unbound - menus.csv row "… manage admin rights and server settings from here, too."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-rule-settings-core (`//unbound/game:rule_settings`), PLAN-command-grammar and PLAN-kickban-mute (same files: `server_command.hpp`, `host_commands`, `chat_commands.hpp`).

## Goal

A server remembers rule settings changed by command for the rest of its run and applies them whenever it next builds rules (a map change, also to the same map, or a mode change), and a mode change may name a preset (rabbit, ftdm) that brings its own rule values. This plan is the execution side; PLAN-rule-settings-chat is the chat side that produces the commands.

## Scope

- In:
  - `SetRuleSettingCommand{key, value}` (a ServerCommand and a VoteProposal); `ChangeMapCommand::preset`, `SetModeCommand::preset`.
  - Session state per session thread (listen host, dedicated server, local play): `RuleOverlay rule_overlay` and `std::string running_preset` (empty = a plain mode), passed to both executors.
  - Executors: SetRuleSetting stores into the overlay and announces; SetMode and ChangeMap-with-mode build rules with `rulesForModeChange` (preset, then overlay); ChangeMap without a mode applies the overlay to the running rules; a team_count change behaves like a mode change for teams.
  - `GameHost::broadcastServerLine`; `CommandContext::rule_overlay` and `CommandContext::running_preset`, filled by GameHost (mirrored after every executed command) and by local play (read by the parser in PLAN-rule-settings-chat).
- Out: the chat syntax, `/list settings`, preset names in mode matching (PLAN-rule-settings-chat); applying on `/restart` (a restart keeps the running rules, per the developer's "only on map change"); persisting the overlay to the config file; respawn_delay_s.

## Current state

- `src/unbound/server/server_command.hpp`: `ChangeMapCommand{stem, std::optional<ModeKind> mode}`, `SetModeCommand{kind}`, `VoteProposal` (after PLAN-kickban-mute: ChangeMap, SetMode, Restart, Kick, Spectate, MoveTeam, KickBan, Mute).
- `src/unbound/session/command_rules.hpp` `rulesForCommandedMode(kind, configured, ctf_overtime_min)`: `rulesFor(kind)` keeping the configured friendly_fire, flag_return_s, flag_kill_holder, flag_kill_others, flag_hold_score, and overtime_min = ctf_overtime_min for k_ctf.
- `src/unbound/session/host_commands.hpp` `HostCommandTarget{host, roster, owned_map, active_map, map_stem, mode_rules, configured_rules, ctf_overtime_min, constraint, bot_rng, spawn_hold, log_tag, replay, replay_fidelity}`; `executeHostCommand`: ChangeMap with a mode sets `mode_rules = rulesForCommandedMode(…)`, `host.setModeRules`, rebuilds, `resetTeamsForNewMode`, `mode_changed`; without a mode only rebuilds; SetMode likewise plus `restartReplayMap`; after every command it refreshes `host.setCommandSessionFacts` and `host.setRecordingStatus`.
- `src/unbound/session/local_commands.hpp` `LocalCommandTarget{server, roster, owned_map, active_map, loaded_map_name, mode_rules, configured_rules, ctf_overtime_min, constraint, bot_rng, spawn_hold}`; "Mode" step = rules, `server.setModeRules`, `server.assignSpectator(k_ego_agent_id)`, `mode_changed`; lines go to the chat overlay.
- The three sessions build their targets positionally: `host_session.cpp:163-176`, `dedicated_server.cpp:102-115`, `local_session.cpp:331-334`; each has `ModeRules const configured_rules = mode_rules;` just before.
- `GameHost::setModeRules` (`game_host.hpp:307`), `resetTeamsForNewMode` (`:502`, after setModeRules and changeMap); `deliverChat` is private (`:831`), `deliverPrivateChat` public (`:463`).
- `CommandContext` (`server/chat_commands.hpp`) after PLAN-command-grammar: `…, sender, rights, admin_password`.

## Design

- `server_command.hpp` (no new BUILD dep: the command carries plain fields):

```cpp
/// \brief Set the match-rule setting `key` (a k_rule_settings key) to `value` from the next map
///   or mode change (`/force <key> <value>`, a settings vote).
struct SetRuleSettingCommand {
    std::string key;
    std::int64_t value = 0;
};
// ChangeMapCommand gains: std::optional<std::string> preset;  ///< a k_mode_presets name; set
//   only together with `mode`, which is then that preset's kind
// SetModeCommand gains:   std::optional<std::string> preset;  ///< likewise; `kind` is its kind
// ServerCommand and VoteProposal gain SetRuleSettingCommand as their last alternative.
```

- `command_rules.hpp/.cpp` (BUILD dep `//unbound/game:rule_settings`):

```cpp
/// \brief The rules a mode change starts: rulesForCommandedMode(kind, configured,
///   ctf_overtime_min), then withModePreset with the preset named `preset` when it is non-empty
///   and names one, then withRuleOverlay(…, overlay). Pure.
/// \pre `preset` is empty or names a k_mode_presets row whose kind is `kind`.
[[nodiscard]] ModeRules rulesForModeChange(ModeKind kind, std::string_view preset,
                                           ModeRules const& configured,
                                           std::int32_t ctf_overtime_min,
                                           RuleOverlay const& overlay);

/// \brief The announcement of a stored rule setting: "<key> = <ruleSettingText> from the next
///   map". Pure.
/// \pre findRuleSetting(key) is non-null.
[[nodiscard]] std::string ruleSettingStoredLine(std::string_view key, std::int64_t value);
```

- Both targets gain two reference members after `ctf_overtime_min`: `RuleOverlay& rule_overlay;` and `std::string& running_preset;`. The sessions declare `RuleOverlay rule_overlay;` and `std::string running_preset;` next to `configured_rules` and pass them.
- `executeHostCommand` (doc rewritten for the touched branches):
  - SetModeCommand{kind, preset}: `mode_rules = rulesForModeChange(kind, preset.value_or(""), configured_rules, ctf_overtime_min, rule_overlay)`, `running_preset = preset.value_or("")`, then as today (setModeRules, rebuild, resetTeamsForNewMode, restartReplayMap, world_rebuilt, mode_changed).
  - ChangeMapCommand with `mode`: on a successful load, the same rules and `running_preset` as SetMode, then as today.
  - ChangeMapCommand without `mode`: on a successful load, `next = withRuleOverlay(mode_rules, rule_overlay)`; when `next != mode_rules`: `mode_rules = next` and `host.setModeRules(mode_rules)` before the rebuild; when `team_count` changed, `host.resetTeamsForNewMode()` after it and `mode_changed`. `running_preset` is kept.
  - A load failure changes neither the overlay nor `running_preset`.
  - SetRuleSettingCommand{key, value}: an unknown key or a value outside its range: nothing (the parser never produces one). Else `rule_overlay[key] = value` and `host.broadcastServerLine(ruleSettingStoredLine(key, value))`; no rebuild, no flag.
  - The refresh after every command additionally calls `host.setCommandRuleState(rule_overlay, running_preset)`.
- `executeLocalCommand`: the same rules for SetMode / ChangeMap ("the mode steps" uses `rulesForModeChange` and sets `running_preset`); ChangeMap without a mode applies the overlay as above and, when `team_count` changed, does `server.setModeRules(mode_rules)`, `server.assignSpectator(k_ego_agent_id)` and `mode_changed` (local play's team reset); SetRuleSetting stores and pushes `ruleSettingStoredLine` to `lines`.
- `local_session.cpp` fills the two new `CommandContext` fields from its own `rule_overlay` and `running_preset` where it builds the context (around line 477).
- `GameHost`:

```cpp
/// \brief Every client gets `line` as a server chat line (k_server_chat_agent_id, k_all, clamped
///   to k_max_chat_text_bytes), and the record feed sees it, as for a vote line.
void broadcastServerLine(std::string_view line);

/// \brief What runChatCommand sees as the stored rule settings and the running preset (empty: a
///   plain mode). Called by the session thread after every executed command; empty until then.
void setCommandRuleState(RuleOverlay overlay, std::string running_preset);
```

  `routeChatOrCommand` copies both into the context.
- `chat_commands.hpp` `CommandContext` gains `RuleOverlay rule_overlay;` ("settings stored by command, applied at the next map or mode change") and `std::string running_preset;` ("the running preset's name, empty for a plain mode"); chat_commands BUILD dep `//unbound/game:rule_settings`. The parser ignores them until PLAN-rule-settings-chat.
- Numbers: none new (ranges and presets come from `k_rule_settings`, `k_mode_presets`).
- Threads: all state lives on the session thread that already owns `mode_rules`; GameHost's mirror is written by that thread between ticks, as `setCommandSessionFacts` is today.

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| server/server_command.hpp | //src/unbound/server:server_command | 53 |
| server/chat_commands.hpp | //src/unbound/server:chat_commands | 50 |
| server/game_host.hpp | //src/unbound/server:game_host | 48 |
| session/command_rules.hpp | //src/unbound/session:command_rules | 25 |
| session/host_commands.hpp | //src/unbound/session:host_commands | 19 |
| session/local_commands.hpp | //src/unbound/session:local_commands | 10 |

Changed files: 15 (`server_command.hpp`, `chat_commands.hpp`, `game_host.hpp/.cpp`, `server/BUILD.bazel`, `command_rules.hpp/.cpp`, `host_commands.hpp/.cpp`, `local_commands.hpp/.cpp`, `host_session.cpp`, `dedicated_server.cpp`, `local_session.cpp`, `session/BUILD.bazel`); modules server and session. Above the dozen-file guide on purpose: half of the files take one or two lines (the three session declarations, the two BUILD deps, two header fields), and splitting them off would leave a plan with no behaviour. About 90-110 coder turns.

### Derived data

None (rules are not serialized differently; `MatchState` and SimRules already carry the running rules to clients; no snapshot, kernel or replay format change).

## Acceptance criteria

1. `rulesForModeChange(kind, "", configured, o, {}) == rulesForCommandedMode(kind, configured, o)`; with a preset its values hold in the result; an overlay value beats a preset value for the same key.
2. Host executor: SetRuleSetting stores, broadcasts "<key> = <value> from the next map" and does not rebuild; the next ChangeMap (same stem or another) runs with the overlay applied (`host`'s rules after it hold the value); a later SetMode keeps applying it.
3. A team_count change applied at a map change resets teams (`mode_changed`); any other key does not.
4. SetMode{k_ffa, "rabbit"} yields `withModePreset(rulesForCommandedMode(k_ffa, …), rabbit)` (plus the overlay) and `running_preset == "rabbit"`; a following SetMode{k_ffa} clears `running_preset` and the preset's values.
5. Local play's executor does the same; its announcement is a `LocalCommandOutcome::lines` entry (the chat overlay), not a broadcast.
6. A passed vote whose proposal is SetRuleSettingCommand executes through `takePendingCommands` (proposal visited generically).
7. `bazel test //...`, `//:smoke` and the dependency checks pass.

## Test contract

- `rulesForModeChange`: no preset, empty overlay; each preset (compare against `withModePreset` + `rulesForCommandedMode`, not literals); overlay over preset on a shared key; overlay key that does not apply to the mode (team_count on ffa, ctf_overtime_min on tdm).
- `ruleSettingStoredLine`: an integer and a bool row (text via `ruleSettingText`).
- `executeHostCommand` (existing `host_commands_test` fixture style): SetRuleSetting (overlay, broadcast seen on the link or the local chat, no world rebuild); ChangeMap without mode before and after a stored setting; ChangeMap with a mode and a preset; load failure leaves overlay and preset; team_count change resets teams.
- `executeLocalCommand`: the same classes through its outcome lines and `mode_changed`.
- `GameHost::broadcastServerLine`: reaches the ego's `takeLocalChat` and every joiner, clamped at the bound.
- Do not test: concrete preset numbers (go through `k_mode_presets`), the exact text format beyond `ruleSettingStoredLine`.

## Playtest steps

None of its own: nothing produces these commands from chat until PLAN-rule-settings-chat, whose playtest covers both.

## Sequencing

1. `server_command.hpp` (new command, two `preset` fields, variant alternatives) and `chat_commands.hpp` (two context fields, BUILD dep). Builds alone (executors ignore the new command; `preset` unset everywhere).
2. `command_rules.hpp/.cpp`: `rulesForModeChange`, `ruleSettingStoredLine`. Builds alone.
3. `GameHost::broadcastServerLine`, `setCommandRuleState`, the context copy in `routeChatOrCommand`. Builds alone.
4. Targets' two members, both executors, the three sessions' declarations and context fill. Builds alone.

Not parallel with PLAN-command-grammar, PLAN-kickban-mute or PLAN-rule-settings-chat.

## Out of scope / follow-ups

- `/restart` applying stored settings (deliberately not: the developer chose map change).
- respawn_delay_s live (ISSUE 26-08-08-00).
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] No new numbers.
- [x] Current state cited from code read at 082fd9f; the "after PLAN-…" lines are predecessor contracts.
- [x] No probe needed; derived data: none.
- [x] No playtest of its own; no "with tests" in coder steps.
- [x] session -> game and server -> game exist; no cycle.
- [x] Blast radius filled; 15 files in 2 modules, above the guide with the reason stated.
- [x] Simulation invariants untouched: rules change only between ticks on the owning session thread, as `/mode` does today.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
