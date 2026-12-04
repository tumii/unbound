# PLAN-vgs-menu: the full grid-keyed voice menu (categories, role pages, Ready on W)

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md (whole draft, menu part). Part 2b of 4: PLAN-vgs-lines, PLAN-vgs-grid-keys, this plan, PLAN-vgs-grid-view.
Concept sources: guidance/unbound - gameplay.csv row ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Prerequisites: PLAN-vgs-lines (the 47 lines, `VoiceCall` arguments, `//unbound/game:voice_rules`) and PLAN-vgs-grid-keys (`ShellBindings::voice_grid`, `k_voice_grid_letters`, `voiceMenuKeyOf`) have landed. Both are on `main` before this plan starts.

## Goal

Replace the 8-node Shazbot menu with the draft's full menu. The pages are vicinity, global, basics, flag, taunt and compliment, plus the player's CTF role page with direction and time arguments. Ready/Unready moves to W, and the menu is keyed by grid position so the 15 bindings decide which physical key picks which entry. This makes the voice system usable for team play (TARGET's public-play goal via the gameplay row above). The open menu still draws as a list; the keyboard-grid look is PLAN-vgs-grid-view.

## Scope

- In:
  - The menu tree (below) in `ui/voice_menu`, addressed by a canonical path string.
  - Role gating through `voiceCallAllowed`.
  - Routing reads keys through `voiceMenuKeyOf`.
  - The shell feeds the own role and the grid key names.
  - The poll panel's ready hint names the W position's key.
  - `drawVoiceMenu` prints each row's key name.
  - An open menu closes when its page stops existing.
- Out:
  - The 3×5 grid drawing and the HUD layout move (PLAN-vgs-grid-view).
  - Samples for the new lines.
  - The on-screen timer follow-up.
  - Any server change: the server rule landed with PLAN-vgs-lines.
  - Keypad digits as time keys.

## Current state

- `src/unbound/ui/voice_menu.hpp`/`.cpp` (`//src/unbound/ui:voice_menu`, deps `//unbound/game:poll_state`, `:voice_line`, 71 rdeps):
  - The public `k_voice_menu` node array (8 nodes) and `VoiceMenuNodeId` (uint8).
  - `VoiceMenuAvailability {vote, ready, own_ready}`, built by `voiceMenuAvailability(PollState)`.
  - The step variant `VoiceMenuMiss | Descend{node} | Say{call} | Act{action}`.
  - `stepVoiceMenu(at, letter, available)`, `voiceMenuNodeAt(path)`, `voiceMenuPath(call)`, `voiceChatText(call)` (after PLAN-vgs-lines it uses `voiceCallText`).
  - `VoiceMenuRow {char letter; std::string label}`, `VoiceMenuView {title, rows}` and `voiceMenuView(at, available)`: title "<letters> <label>"; the k_toggle_ready row reads "Unready" when own_ready.
- `src/unbound/shell/routing.hpp:249`: `RoutingState::voice_menu` is `std::optional<ui::VoiceMenuNodeId>`. `RouteContext::voice_availability` (line 320).
  - `routing.cpp:155-190`, stage `k_voice_menu`: the letter comes from `letterOf(key)`, then `stepVoiceMenu`. Descend moves and captures, Say gives `SayVoiceLine`, Act gives `SendPollAction`, and anything else closes the menu and lets the key go on. Escape closes; a repeat of a captured key is swallowed.
  - `routing.cpp:277-284`, stage `k_voice_menu_open`: opens at `k_voice_menu_root`.
- `src/unbound/shell/shell.cpp`:
  - Line 308: `context.voice_availability = ui::voiceMenuAvailability(m_view.poll.state)`.
  - Line ~550: after the events, an open menu closes when `voiceMenuAllowed` fails.
  - Lines 858-869: `labels.voice_menu = ui::voiceMenuView(...)`, else `labels.poll_panel = ui::pollPanelView(state, age, menu_reachable, <bind_voice_menu primary else secondary>)`.
  - The own role on the client: `m_s.funnel.join_funnel.roles` is true when the announced mode has roles and the session is not the tutorial (`shell/funnel.cpp:131-135`, `ui/join_flow.hpp:51-56`). `m_s.funnel.join_funnel.role` is `std::optional<PlayerRole>`.
- `src/unbound/ui/poll_panel.hpp:40-62`: `pollPanelView(state, age_ns, menu_reachable, menu_key_name)`; the ready hint is "<key> R unready" / "<key> R ready".
- `src/unbound/app/shell_panels.cpp:69-88`: `drawVoiceMenu` prints the title, then "[" + row.letter + "] " + row.label per row, clipped at the rect's bottom.
- `tools/scene_viewer/scene_script.hpp:428-441` and `scene_script.cpp:867-870`: `--voice-menu PATH` parses through `ui::voiceMenuNodeAt` into `std::optional<ui::VoiceMenuNodeId>`. `scene_viewer.cpp:1012-1027` draws `voiceMenuView(*script.voice_menu, voiceMenuAvailability(script.poll))` and `pollPanelView(script.poll, 0, true, "V")` in the voice-menu element. `scene_script_test.cc:128-147` pins both.
- `docs/KEYS.md:57`: the voice-menu row (V G S, V V S, V Y, V N, V R; "Menu letters are fixed, not bindable").
- The server rule `GameServer::acceptsVoiceCall` uses `voiceCallAllowed(call, agentRole(speaker))` (PLAN-vgs-lines). `agentRole` is nullopt outside role modes and `k_flex` without a pick.

## Design

### Modules and files

| File | Change |
|---|---|
| `src/unbound/ui/voice_menu.hpp`, `.cpp`, `ui/BUILD.bazel` | New tree and API. Deps add `//unbound/game:voice_rules`, `//unbound/game:player_role`, `:voice_grid` (`k_voice_grid_letters`, `k_voice_grid_size`, `voiceGridIndex` from PLAN-vgs-grid-keys). `k_voice_menu` and `VoiceMenuNodeId` leave the header (the tree is an internal detail of the `.cpp`). |
| `src/unbound/ui/poll_panel.hpp`, `.cpp` | The `ready_key_name` parameter. |
| `src/unbound/shell/routing.hpp`, `.cpp` | Path state; `voiceMenuKeyOf`. |
| `src/unbound/shell/shell.cpp`, `shell.hpp` (doc) | Availability with role; grid key names; the close rule. |
| `src/unbound/app/shell_panels.cpp` | `row.key` in place of `row.letter`. |
| `tools/scene_viewer/scene_script.hpp`, `.cpp`, `scene_viewer.cpp` | Follow the API. `SceneScript::voice_menu` becomes `std::optional<std::string>`, checked at parse with `ui::voiceMenuOpen(value, ui::VoiceMenuAvailability{})`; the error text "invalid --voice-menu '<PATH>'" is unchanged. `scene_viewer.cpp` passes the default grid names (each `k_voice_grid_letters` char as a string) to `voiceMenuView`, and passes `"W"` as `ready_key_name` to `pollPanelView`. Staging role pages (`--voice-role`) is PLAN-vgs-grid-view. |

- New edges: `ui -> game` already exists. `ui:voice_menu -> shell:keys` is **not** added: the menu takes canonical chars, and the shell converts keys.
- Main thread only. No sim, wire or snapshot change.

### Decisions (developer, 2026-12-04)

- Ready/Unready is **W** (it was R). R is Role.
- R exists only for capper, offense, defense and on flag (not Flex, not outside role modes).
- F (flag) is offered in every mode.
- Capper: "VR to" then either a "from" direction (the "to" direction is not offered) and a time, or a time. 0 means no time; 1-9 mean 5-45 s.
- Digits 0-9 are the top-row keys, fixed. Y and N stay fixed vote keys.
- The chat path shows canonical letters, whatever the speaker's binds.

### The tree (canonical keys; path = letters from the root, root 'V' first)

Rows are listed in view order: grid order Q W E R T A S D F G Z X C V B, then Y, then N, then the digit row. Every page is a node, and every leaf ends the menu.

- Root "V" title label "Voice":
  - W "Ready" (or "Unready" when own_ready): action `k_toggle_ready`, exists iff `available.ready`.
  - R: the role page, exists iff at least one leaf under it is allowed (`voiceCallAllowed(leaf call, available.role)`). This is exactly when `available.role` is capper, offense, defense or on flag. Row label `playerRoleName(*available.role)`.
  - T "Taunt", F "Flag", G "Global", C "Compliment", V "Vicinity", B "Basics".
  - Y "Vote yes" and N "Vote no": actions, exist iff `available.vote`.
- "VV" Vicinity ({k_nearby, k_positional}), "VG" Global ({k_all, k_radio}), "VB" Basics ({k_team, k_radio}): the same 15 leaves.
  - Q k_quiet, W k_wait, E k_move, R k_oops, T k_thanks.
  - A k_anytime, S k_shazbot, D k_dont_know, F k_woohoo, G k_hi.
  - Z k_yes, X k_no, C k_sorry, V k_help, B k_bye.
- "VF" Flag ({k_team, k_radio}): D k_defend_our_flag, F k_have_flag, G k_give_flag, R k_retrieve_flag, S k_flag_secure, T k_take_flag.
- "VT" Taunt ({k_all, k_radio}): A k_too_bad, B k_best_you_can, G k_greatest, T k_graceful, W k_when_learn.
- "VC" Compliment ({k_all, k_radio}): A k_awesome, G k_good_game, C k_nice_move, S k_great_shot, R k_you_rock.
- "VR" (every role line {k_team, k_radio}). Direction keys: Q west, W front, E east, A left, S back, D right.
  - Capper:
    - The six direction keys are nodes "VR<to>" (row label "To <word>").
    - R k_will_capture, F k_clear_enemy_stand, C k_cover_me.
    - "VR<to>":
      - The other five direction keys are nodes "VR<to><from>" (row label "From <word>").
      - Digit row: '0'..'9' → leaf k_grab_exit{direction = to, time_step = digit}.
    - "VR<to><from>": digit row only, '0'..'9' → leaf k_grab_route{direction = to, direction2 = from, time_step = digit}.
  - Offense: direction keys → leaf k_attack_via{direction}; R k_will_attack, F k_grab_time_query, C k_enemy_stand_clear.
  - Defense: direction keys → leaf k_roaming{direction}; digit row → leaf k_capper_incoming{time_step = digit}; R k_will_defend, F k_spot_capper, C k_our_stand_clear.
  - On flag: direction keys → leaf k_incoming_from{direction}; digit row → leaf k_capper_incoming{time_step}; R k_will_stay_on_flag, F k_spot_capper, C k_our_stand_clear.

Labels:
- A leaf row's label is `voiceCallText` of its call ("Quiet", "Attacking via front").
- A page's title is the path, a space, then the page label. Page labels: "Voice", "Vicinity", "Global", "Basics", "Flag", "Taunt", "Compliment", `playerRoleName(role)` for "VR", "To <word>" for "VR<to>", "<From word, first letter upper> to <to word>" for "VR<to><from>" (for example "VRWS Back to front").
- The digit row has letter '0', key "0-9", and label `voiceCallText(<the step-0 leaf>)` + " [1-9: 5-45 s]". For example "Grabbing, exit front [1-9: 5-45 s]" and "Enemy capper incoming! [1-9: 5-45 s]". The bracket is built from `k_voice_time_steps` and `k_voice_time_step_s`.
- A row's key:
  - for a grid letter: the shell-provided name of that grid position, or "-" when it is empty (unbound);
  - "Y" and "N" for the vote rows;
  - "0-9" for the digit row.

Implementation hint (not contract): a static table in the `.cpp` for the fixed pages, plus code that builds the role pages from the path and `available.role`, keeps the tree in one place. Generating every capper leaf is not needed.

### Public API sketch

`src/unbound/ui/voice_menu.hpp` (replaces the node-id API; `voiceChatText` keeps its signature):

```cpp
/// \brief What the menu offers now: the poll entries and the speaker's role.
/// \detail `role` is what GameServer::agentRole would say: nullopt when the mode has no roles
///   (or in the tutorial), k_flex without a pick. The shell fills it from its join funnel.
struct VoiceMenuAvailability {
    bool vote = false;       ///< Y and N exist
    bool ready = false;      ///< W (Ready) exists
    bool own_ready = false;  ///< W reads "Unready"
    std::optional<PlayerRole> role;
    bool operator==(VoiceMenuAvailability const&) const = default;
};

/// \brief vote, ready, own_ready from `state` as before (vote = state.vote set; ready =
///   state.ready set and own_counts; own_ready = state.ready set and own_ready); role nullopt.
[[nodiscard]] VoiceMenuAvailability voiceMenuAvailability(PollState const& state);

/// \brief The path the voice-menu key opens: "V".
inline constexpr std::string_view k_voice_menu_root = "V";

/// \brief One step: descend to `path` (the old path plus the key).
struct VoiceMenuDescend { std::string path; };
struct VoiceMenuSay { VoiceCall call; };   ///< say `call`; the menu closes
struct VoiceMenuMiss {};                   ///< the menu closes, the key goes on
struct VoiceMenuAct { PollAction action; };///< act on the poll; the menu closes
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay, VoiceMenuAct>;

/// \brief Whether `path` is an open page under `available`: "V", or a path every one of whose
///   letters after the first was a VoiceMenuDescend step from the page before. Pure.
/// \detail False for "", a path not starting with 'V', a path through a missing or unavailable
///   entry (for example "VR" with role nullopt or k_flex), and a path that ends on a leaf.
[[nodiscard]] bool voiceMenuOpen(std::string_view path, VoiceMenuAvailability const& available);

/// \brief The step canonical key `key` takes from the open page `path`.
/// \pre voiceMenuOpen(path, available).
/// \detail `key` is a voiceMenuKeyOf result: 'A'..'Z' or '0'..'9'. Per the tree of
///   PLAN-vgs-menu: a page child gives VoiceMenuDescend{path + key}; a line leaf gives
///   VoiceMenuSay with the leaf's full call (line, audience, placement, direction, direction2,
///   time_step); an available action leaf gives VoiceMenuAct; any key with no available entry on
///   this page (another letter, a digit on a page without a digit row, a lowercase letter, any
///   other char, the "to" direction on a "VR<to>" page) gives VoiceMenuMiss. Every Say call is
///   voiceCallAllowed(call, available.role).
[[nodiscard]] VoiceMenuStep stepVoiceMenu(std::string_view path, char key,
                                          VoiceMenuAvailability const& available);

/// \brief The canonical keys from the root to the leaf that says `call`, root first. Pure.
/// \detail "VGS" {k_shazbot, k_all, k_radio}; "VVS" {k_shazbot, k_nearby, k_positional};
///   "VBS" {k_shazbot, k_team, k_radio}; "VFD" {k_defend_our_flag, team, radio};
///   "VRWS4" {k_grab_route, team, radio, front, back, 4}; "VRQ0" {k_grab_exit, team, radio,
///   west, -, 0}; "VRE" {k_attack_via, team, radio, east}; "VR7" {k_capper_incoming, team,
///   radio, -, -, 7}; "VRR" for each role's R leaf. Independent of role and poll. nullopt when
///   no leaf says `call` (a malformed call, or a line with an audience or placement its page
///   does not use, for example a flag line to k_all).
[[nodiscard]] std::optional<std::string> voiceMenuPath(VoiceCall call);

/// \brief One drawn row of an open page.
/// \detail `letter` is the canonical key ('0' for the digit row); `key` is what the player
///   presses (the bound key's name); `label` is the row text.
struct VoiceMenuRow {
    char letter = 'A';
    std::string key;
    std::string label;
    bool operator==(VoiceMenuRow const&) const = default;
};
struct VoiceMenuView {
    std::string title;
    std::vector<VoiceMenuRow> rows;
    bool operator==(VoiceMenuView const&) const = default;
};

/// \brief The view of the open page `path`.
/// \pre voiceMenuOpen(path, available).
/// \detail title = path + " " + page label; rows = exactly the keys stepVoiceMenu does not
///   miss on this page, one row each except the digit row (one row for '0'..'9'), in the order
///   grid letters by k_voice_grid_letters index, then Y, then N, then the digit row. Row key:
///   grid_keys[index] for a grid letter ("-" when that string is empty), "Y", "N", "0-9". Row
///   labels and page labels as PLAN-vgs-menu "Labels" (leaf: voiceCallText of its call; page:
///   its page label; W: "Unready" when own_ready, else "Ready"; Y "Vote yes", N "Vote no"; digit
///   row: voiceCallText of its step-0 leaf + " [1-9: 5-45 s]" built from k_voice_time_steps and
///   k_voice_time_step_s).
[[nodiscard]] VoiceMenuView voiceMenuView(std::string_view path,
                                          VoiceMenuAvailability const& available,
                                          std::array<std::string, k_voice_grid_size> const& grid_keys);
```

`src/unbound/ui/poll_panel.hpp`:

```cpp
/// \detail ... Ready hint, only when own_counts: "<key> <ready_key> unready" or
///   "<key> <ready_key> ready" by own_ready when `menu_reachable`, else "/ready". <key> is
///   `menu_key_name`, <ready_key> `ready_key_name`, both verbatim. (Vote and map switch
///   unchanged.)
[[nodiscard]] std::optional<PollPanelView> pollPanelView(PollState const& state,
                                                         std::int64_t age_ns, bool menu_reachable,
                                                         std::string_view menu_key_name,
                                                         std::string_view ready_key_name);
```

`src/unbound/shell/routing.hpp`:
- `RoutingState::voice_menu` becomes `std::optional<std::string>` ("the open page's path").
- The `k_voice_menu` doc:
  - "a non-repeat key down whose `voiceMenuKeyOf(key, in.bindings->voice_grid)` gives a key that stepVoiceMenu ...". The rest is unchanged: Descend sets the path, captures and ends; Say gives SayVoiceLine; Act gives SendPollAction; nullopt or Miss closes and goes on.
  - `k_voice_menu_open` opens at `std::string{ui::k_voice_menu_root}`.

`src/unbound/shell/shell.hpp` doc and `shell.cpp`:
- One private helper builds the availability for both uses (the route context and the labels): `voiceMenuAvailability(m_view.poll.state)` with `role = join_funnel.roles ? std::optional{join_funnel.role.value_or(PlayerRole::k_flex)} : std::nullopt`.
- The grid key names are each `bind_voice_*` binding's primary, else its secondary (as the poll panel's menu key), in grid index order.
- After the events, an open menu also closes when `!ui::voiceMenuOpen(path, availability)`. An example is a role change or a vote ending while its page is open; the captured keys are kept, as for the existing close rule.
- `pollPanelView` gets the W position's (grid index 1) key name as `ready_key_name`.

`src/unbound/app/shell_panels.cpp` `drawVoiceMenu`: "[" + row.key + "] " + row.label.

### KEYS.md (orchestrator, on landing)

Replace the voice-menu row of `docs/KEYS.md` with:

> Voice menu (VGS): opens the on-screen menu; the next keys pick by grid position (`bind_voice_top_1..5` Q-T, `bind_voice_mid_1..5` A-G, `bind_voice_bot_1..5` Z-B). Top level: V Vicinity, G Global, B Basics, F Flag, T Taunt, C Compliment, R your CTF role's lines (not Flex), W Ready/Unready in warmup, Y/N vote while a vote runs. A role page takes W S A D Q E as front, back, left, right, west, east and the top-row digits 0-9 as times (0 none, n = 5n s). A key not in the page closes the menu and does its own job; Escape closes it; captured keys stay off for gameplay until released. Opens only in play (as before).

Also add rows for the 15 `bind_voice_*` bindings.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `ui/voice_menu.hpp` | `//src/unbound/ui:voice_menu` | 71 |
| `ui/poll_panel.hpp` | `//src/unbound/ui:poll_panel` | 21 |
| `shell/routing.hpp` | `//src/unbound/shell:routing` | 23 |
| `shell/shell.hpp` (doc) | `//src/unbound/shell:shell` | 10 |
| `app/shell_panels.cpp` (source) | `//src/unbound/app:shell_panels` | 15 |

- No header the whole tree includes.
- Size: 13 files: modules ui and shell, plus one line in app and three mechanical follow-the-API edits in `tools/scene_viewer` (`//tools/scene_viewer:all` has 33 rdeps). Only those mechanical edits put it over the dozen-file guideline, and splitting them out would leave the tree red.
- About 100-130 coder turns, mostly the tree and the rewritten existing tests (`ui/voice_menu_test.cc`, `shell/routing_test.cc` voice cases, `shell/shell_smoke_test.cc:600`, `ui/poll_panel_test.cc`, `tools/scene_viewer/scene_script_test.cc:128-147`). The coder keeps them compiling by following the API change and lists them under "Tests I rewrote or deleted".

### Derived data

- None stored: no layout, snapshot, wire or config change. The HUD element keeps its 240×120 size until PLAN-vgs-grid-view, so a long page is clipped at the bottom by `drawVoiceMenu`'s existing clip.
- Playtest P-VGS-07 below accepts that clipping.

## Acceptance criteria

1. `k_voice_menu` and `VoiceMenuNodeId` are gone from `ui/voice_menu.hpp`; the API matches the sketch.
2. For each page of the tree, `voiceMenuView` lists exactly the rows the tree names, in the stated order. This holds for each of role ∈ {nullopt, flex, capper, offense, defense, on flag} at the root and on "VR".
3. W is Ready/Unready, and R appears only for the four named roles.
4. `voiceMenuPath` gives the nine examples of its `\detail`.
5. Every `VoiceMenuSay` call is `voiceCallAllowed` for the availability it was stepped with. `voiceCallAllowed` is the only role rule in `ui/voice_menu.cpp` (no PlayerRole comparisons beyond choosing which role page to build).
6. Routing uses `voiceMenuKeyOf`. With default bindings, the key sequences V V S, V G S and V B S say Shazbot with the three audiences.
7. The poll panel's ready hint uses the W position's key name.
8. An open "VR…" page closes when the role changes so that `voiceMenuOpen` fails.
9. `bazel build //...` and `tools/run_tests.sh` pass; so do the dependency and unused-dep checks.

## Test contract

- `voiceMenuOpen`:
  - "V" is true for every availability.
  - Every category is true ("VV", "VG", "VB", "VF", "VT", "VC").
  - "VR" is true only for the four roles.
  - "VRW" is true for capper only; for offense W is a leaf, so false.
  - "VRWS" is true for capper; "VRWW" is false.
  - "", "G", "vg", "VX" and "VGS" (a leaf) are false.
  - "VW" is always false (an action leaf).
- `stepVoiceMenu`:
  - Each category letter at the root descends.
  - Each of the 15 basics letters on VV, VG and VB says its catalogue line with that page's audience and placement.
  - Flag, taunt and compliment letters say their lines; other letters on those pages miss.
  - Capper:
    - "VR" + direction descends;
    - "VR<to>" + same direction misses, + other direction descends;
    - "VR<to>" + digit d says k_grab_exit{to, d};
    - "VR<to><from>" + d says k_grab_route{to, from, d};
    - a letter on "VR<to><from>" misses;
    - boundary digits '0' and '9'.
  - Offense: direction says k_attack_via; a digit misses.
  - Defense and on flag: direction says their line; digit d says k_capper_incoming{d}; R, F and C say their lines (F and C give the same line for both roles).
  - Root:
    - W gives Act k_toggle_ready only when ready, else Miss;
    - Y and N give Act only when vote;
    - R gives Miss for nullopt and flex.
  - Every Say for every role passes `voiceCallAllowed(call, role)`. This is a relation over a full walk, not a list.
- `voiceMenuPath`:
  - The nine examples.
  - For every reachable leaf, walking `voiceMenuPath(call)` with `stepVoiceMenu` from "V" (with that leaf's role) ends in Say of the same call. That is the round trip.
  - nullopt for a flag line to k_all, a malformed call, and Shazbot {k_nearby, k_radio}.
- `voiceMenuView`:
  - Row sets equal the non-miss keys of the page (the relation with `stepVoiceMenu`).
  - Grid-index order.
  - Title "VB Basics" and "VRWS Back to front".
  - The W label is "Unready" with own_ready.
  - With grid_keys[1] = "K", W's row key is "K"; with grid_keys[1] = "", it is "-".
  - The digit row key is "0-9" and its label ends with " [1-9: 5-45 s]".
- `voiceChatText`: "[VRWS4] Grabbing, back to front, in 20s" for the k_grab_route example; "[VBS] Shazbot".
- `pollPanelView`: the ready hint with `ready_key_name` "W" reads "<key> W ready" and "<key> W unready"; "/ready" when not reachable; the vote hint is unchanged.
- Routing (`routeEventStep`):
  - With default bindings, V then B then S gives SayVoiceLine{Shazbot, team, radio}.
  - With `bind_voice_mid_2` rebound to K, V B K says it and V B S misses (closes the menu, S goes on).
  - Digit key 4 on a capper "VRWS" page says time_step 4.
  - Keypad 4 there misses.
  - Escape closes.
- Shell:
  - The role in the availability follows the funnel (roles false gives nullopt; role unset with roles gives k_flex).
  - An open "VR" closes after the funnel role becomes k_flex.
- Smoke (`shell_smoke_test`): a CTF frame sequence as capper presses V R W S 2 and issues a VoiceRequest whose call is k_grab_route{front, back, 2}, team, radio.
- Scene viewer parse: `--voice-menu` accepts "V", "VG" and "VB", and refuses "VGS", "X", "" and "VR" (no role staged), each with the "--voice-menu" error.
- Do not test: label wording beyond the documented examples and the relations; the implementation table; the order of descriptor rows.

## Playtest steps

The orchestrator files these as P-VGS-07 and P-VGS-08.

- **P-VGS-07 Full voice menu, listen host** (`./play --host`, ctf, a second `./play --connect 127.0.0.1` on the same team; 1280x720):
  1. Host picks capper and joiner picks defense.
  2. Host presses V B W. Correct: chat shows "[VBW] Wait" for both, and nobody on the other team sees it.
  3. Host: V G S. Correct: Shazbot is heard centred, chat "[VGS] Shazbot".
  4. Host: V R W S 4. Correct: chat "[VRWS4] Grabbing, back to front, in 20s" for both. On the "VRW" page, W itself is not listed.
  5. Host: V R Q 0. Correct: "[VRQ0] Grabbing, exit west".
  6. Joiner: V R 3. Correct: "[VR3] Enemy capper incoming in 15 seconds!". Joiner: V R W. Correct: "Roaming front".
  7. A third client joins the same team, picks AUTO/FLEX and presses V. Correct: no R row; V R closes the menu. Then the host types `/mode tdm`: the host's menu has no R row either.
  8. Wrong: a line reaching the other team; R visible for Flex. Over-corrected: R missing for capper.
  9. Long pages (Basics) are cut at the bottom of the box until PLAN-vgs-grid-view; that is expected.
- **P-VGS-08 Ready on W and rebinding**:
  1. In warmup (ctf, host and joiner), press V. Correct: "[W] Ready"; V W toggles, and the poll panel's hint reads "V W ready" / "V W unready".
  2. Set `bind_voice_mid_2 = K` in the input tab and press V B K. Correct: Shazbot to the team, and the Basics page shows "[K] Shazbot".
  3. Wrong: R still toggling Ready; the old letter S still saying the line after the rebind.

## Sequencing

1. `ui/voice_menu.{hpp,cpp}` plus BUILD deps: the new API and tree. `routing.cpp`, `shell.cpp` and `shell_panels.cpp` get the minimal edits to compile against it (path state opened at "V", `row.key`, the availability helper), and so do the three scene-viewer files (see the files table). Existing voice tests follow the API. The tree is green.
2. `ui/poll_panel.{hpp,cpp}` and its call in `shell.cpp`: `ready_key_name`.
3. `shell/routing.{hpp,cpp}`: `voiceMenuKeyOf` replaces `letterOf` in the `k_voice_menu` stage; doc.
4. `shell/shell.cpp` and `shell.hpp`: role in the availability, the grid key names, the `voiceMenuOpen` close rule; doc.

This plan conflicts with any plan touching `routing.cpp`, `shell.cpp` or `voice_menu.*`.

## Out of scope / follow-ups

- PLAN-vgs-grid-view (pair art-ultra, to be planned):
  - Draw `VoiceMenuView` as a 3×5 keyboard grid by `row.letter`'s grid index, with Y/N and the digit row below it.
  - Move the default `voice_menu` element to the left screen edge at the usual margin.
  - Raise the left speed bar's bottom so the menu fits below it, and raise the right speed bar's bottom the same.
  - Check at 720p and 1080p; update P-HUD-38's "Press V" line.
- Issue `low-26-11-11-03` (c) (the hint with an unbound menu key) is untouched here.
- Recorded samples and the on-screen timer (backlog follow-ups).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (digits and times from the draft and PLAN-vgs-lines; grid index from PLAN-vgs-grid-keys).
- [x] Every "Current state" claim is cited from code read for this plan (line numbers as of `5db6fab`; PLAN-vgs-lines and PLAN-vgs-grid-keys state is as those plans specify).
- [x] No geometry premise; derived data listed.
- [x] P-VGS-07 and P-VGS-08 are free (no P-VGS step is in PLAYTEST.md; 01-06 were used before); no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; 13 files: 2 modules plus one app line and three mechanical scene-viewer edits, with the reason stated.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
