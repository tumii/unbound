# PLAN-vgs-labels: short voice-grid labels and the voice-menu logic nits

Status: ready
Pair: low
Backlog source: docs/backlog/add-full-vgs.md (the landed VGS series' leftovers); ISSUES 26-12-04-06, -01, -02, -03, -04
Concept sources: none (no guidance CSV row covers the voice menu; the line texts come from the backlog draft)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans after the VGS series: this one (labels and logic nits in ui, session, shell), then `PLAN-vgs-box-style` (the voice-menu box's team style, HUD fit captions, ISSUES 26-12-04-05 and 26-11-10-20), then the on-screen timer.

## Goal

Seven voice-grid cells today end in "..." and three of them lose their meaning ("Enemy stand is...", "What is the flag-...", "Spot the enemy flag..."). Each of them gets a short menu label that the 76 px cell draws whole; chat and the spoken line keep the full text. The same pass closes the logic nits the VGS series left: a malformed delivered call no longer reaches the chat, the menu builds each page once per lookup, and `letterOf` (dead API) goes.

## Scope

- In:
  - `ui::voiceMenuLabel(VoiceCall)`: the grid label of a call, a short label for seven lines (developer's choice, table below), `voiceCallText` for every other call. `voiceMenuView` row labels and the digit row use it.
  - The menu tree built once per public call, each page once (ISSUE 26-12-04-03); `buildPage`'s wrong `\pre` goes with it (the comment part of ISSUE 26-12-04-04).
  - `voiceDeliveryShown(VoiceDelivery)` in `session/voice_feed`; the client session drops a delivery for which it is false: no chat line, no sound (ISSUE 26-12-04-01).
  - `shell::letterOf` removed with its tests (ISSUE 26-12-04-02).
  - Issue files 26-12-04-01, -02, -03, -06 deleted with their code links; 26-12-04-04 deleted once the tester's test exists (see Test contract).
- Out:
  - Chat text, `voiceCallText`, `k_voice_lines` and the wire: unchanged. `voiceChatText` keeps the full text.
  - The grid drawing (`app/shell_panels.cpp` `drawVoiceMenu`, `voiceCutLine`): unchanged apart from deleting the ISSUE 26-12-04-06 link line. The cut rule stays for rebound long key names.
  - Box colour and border, the HUD fit and the config page: `PLAN-vgs-box-style`.
  - Voice samples, the timer.

## Current state

- `unbound/game/voice_line.hpp`: `k_voice_lines` (47 lines, `text`/`timed_text`/`shape`/`sample_file`); `voiceLineDescription`. `unbound/game/voice_rules.hpp`: `voiceCallWellFormed`, `voiceCallAllowed`, `voiceDirectionWord`, `voiceCallText` (`\pre voiceCallWellFormed`).
- `src/unbound/ui/voice_menu.{hpp,cpp}` (target `//src/unbound/ui:voice_menu`): the tree comment at the top of the header; `voiceMenuOpen`, `stepVoiceMenu`, `voiceMenuPath`, `voiceChatText`, `voiceMenuView`. In the `.cpp`, `addSay` stores `voiceCallText(call)` as each leaf's `Entry::label`; `allowedOnly` prunes a page entry by building its whole sub-page again (`buildPage(path + key)`), and `pageAt` builds every level of the path, so one lookup builds sub-trees many times (ISSUE 26-12-04-03, link at `voice_menu.cpp:211`). `buildPage`'s `\pre` ("`path` minus its last key is an open page") is false since `allowedOnly` builds child pages while the parent is being built. `voiceMenuPath` searches under five roles (nullopt, capper, offense, defense, on flag).
- `voiceMenuView` callers: `shell/shell.cpp:887` (`FrameLabels::voice_menu`) and `tools/scene_viewer/scene_viewer.cpp:1029`. Both draw through `app::drawVoiceMenu` (`app/shell_panels.cpp`), which draws "[key] label" over two lines of a 76 px cell at 10 px and cuts with "..." (the vector UI font has no U+2026; probe below).
- `src/unbound/session/voice_feed.{hpp,cpp}`: `voiceChatLine` calls `ui::voiceChatText` without checking its `\pre` (link `voice_feed.cpp:13`). Callers: `client_session.cpp:809-816` (deliveries decoded from the wire by `decodeVoiceLine`, which range-checks bytes, not shape), `host_session.cpp:421`, `local_session.cpp:521` (both get deliveries from the in-process server, always well-formed).
- `src/unbound/shell/keys.hpp:112-118`: `letterOf`, used only by `keys_test.cc` (`LetterOfTest` and one `ASSERT_EQ` in `VoiceMenuKeyOfTest.EachGridKeyGivesItsPositionsLetter`, lines 119-155).
- `src/unbound/shell/shell_smoke_test.cc:739-751`: `ShellVoiceRoleTest.ARoleDroppedByTheFunnelSyncClosesTheRolePageInThatFrame` drops the role through a tdm announce, which `beginFunnelFrame` applies before routing, so it does not guard the close-after-sync order (ISSUE 26-12-04-04).
- No test or scene script pins any of the seven long texts (grep over `src` and `tools`).
- STATUS: `docs/status/network.md` voice-commands bullet ends "seven long labels lose their last words to the two-line cell".

## Design

### Short labels (decided with the developer)

| Line | Full text (chat, voice) | Grid label |
|---|---|---|
| `k_too_bad` | Awww, that's too bad! | Too bad! |
| `k_best_you_can` | Is that the best you can do? | Is that your best? |
| `k_will_capture` | I will capture the enemy flag! | I'll capture! |
| `k_clear_enemy_stand` | Clear the enemy flag stand! | Clear their stand! |
| `k_grab_time_query` | What is the flag-grab time? | Grab time? |
| `k_enemy_stand_clear` | Enemy stand is clear. | Enemy stand clear |
| `k_spot_capper` | Spot the enemy flag capper! | Spot the capper! |

All seven are `VoiceArgShape::k_none` lines, so the label does not depend on the call's arguments.
The table lives in `voice_menu.cpp` (an anonymous-namespace `constexpr` array of `{VoiceLineId, std::string_view}`), not in `voice_line.hpp`: it is menu presentation, and `//unbound/game:voice_line` is included far more widely.

Probe `vgs-labels-1` (`generated/probe/vgs-labels-1/`, BASE 564e3ef) walked every grid cell `voiceMenuView` produces under all five roles and both ready states, with default keys (83 distinct cells), through a verbatim copy of `drawVoiceMenu`'s two-line rule and the production font (`render::installUiFont`) at 10 px in a 76 px cell. Sanity: today's labels cut exactly the seven cells ISSUE 26-12-04-06 lists, "[A] Awww, / that's too...". With the short labels: 0 of 83 cells cut, 0 overflow, at DisplayFramebufferScale 1.0 and 1.5 (identical widths). Tightest: "[F] Grab time?" on one line, 75.5 of 76 px; widest second line 70.1 px.

### Tree built once (ISSUE 26-12-04-03)

Replace the build-and-prune scheme in `voice_menu.cpp`:
- A leaf `Entry` no longer stores a label for `k_say` entries (labels are made only for the rows of the shown page, in `voiceMenuView`, by `voiceMenuLabel`). Page and action entries keep their short fixed labels.
- A `Node` holds a page (label, entries) and, per page entry, its child `Node`. `buildTree(path, available)` builds a page's raw entries, then each page entry's child `Node` by recursion, then drops say-leaves `voiceCallAllowed` refuses and page entries whose child has no entries. Each page of the tree is built exactly once per `buildTree` call.
- `pageAt(path, available)` builds the tree from the root once and walks it down the path; `voiceMenuPath` searches one tree per role (five trees, each page once). `allowedOnly` and the recursive `buildPage` re-entry go; the ISSUE link at line 211 goes.
- The capper's whole tree is about 44 pages and no `voiceCallText` call; that is the per-call cost, which is fine for a menu that runs only while open plus once per delivered line.

### Malformed delivery (ISSUE 26-12-04-01)

`voiceDeliveryShown(delivery)` = `voiceCallWellFormed(delivery.call)`. `client_session.cpp`'s `k_voice_line` case returns from the case without publishing or pushing a sound when it is false. Host and local sessions are unchanged (their deliveries come from `acceptsVoiceCall`). `voiceChatLine` gains `\pre voiceDeliveryShown(delivery)`. `//src/unbound/session:voice_feed` gains the direct dep `//unbound/game:voice_rules`.

### letterOf (ISSUE 26-12-04-02)

Delete `letterOf` and its `\todo` from `shell/keys.hpp`; in `keys_test.cc` delete `LetterOfTest` (both tests) and the `ASSERT_EQ(letterOf(...))` line in `EachGridKeyGivesItsPositionsLetter`; fix the `letterKey` helper's comment ("the inverse of letterOf") to "the SDL scancode of letter key `letter`". Report these under "Tests I rewrote or deleted".

### Public API sketch

`src/unbound/ui/voice_menu.hpp`, new, after `voiceChatText`:

```cpp
/// \brief The label a voice-menu cell shows for a leaf saying `call`. Pure.
/// \pre voiceCallWellFormed(call).
/// \detail A short label for seven lines, independent of the call's arguments, audience and
///   placement: k_too_bad "Too bad!", k_best_you_can "Is that your best?", k_will_capture
///   "I'll capture!", k_clear_enemy_stand "Clear their stand!", k_grab_time_query "Grab time?",
///   k_enemy_stand_clear "Enemy stand clear", k_spot_capper "Spot the capper!". For every other
///   call: voiceCallText(call). Chat (voiceChatText) always uses voiceCallText, never this.
[[nodiscard]] std::string voiceMenuLabel(VoiceCall call);
```

`voiceMenuView` Doxygen, changed sentences only:

```cpp
///   ... Row label: a line leaf's voiceMenuLabel of its call; a page's label as in the title,
///   except "From <word>" for a "VR<to><from>" row; W "Unready" when own_ready, else "Ready";
///   Y "Vote yes", N "Vote no"; the digit row voiceMenuLabel of its step-0 leaf + " [1-9: 5-45 s]"
///   (built from k_voice_time_steps and k_voice_time_step_s).
```

`src/unbound/session/voice_feed.hpp`, new, before `voiceChatLine`; `voiceChatLine` gains the `\pre`:

```cpp
/// \brief Whether a delivered voice line shows and plays on its receiver:
///   voiceCallWellFormed(delivery.call). Pure.
/// \detail The client session drops a received k_voice_line for which this is false: no chat
///   line, no sound. A well-formed server never sends one (GameServer::acceptsVoiceCall refuses
///   it); the wire decoder checks byte ranges only.
[[nodiscard]] bool voiceDeliveryShown(VoiceDelivery const& delivery);

/// \brief ... (unchanged)
/// \pre voiceDeliveryShown(delivery).
[[nodiscard]] ChatLine voiceChatLine(VoiceDelivery const& delivery);
```

`client_session.hpp:145` Doxygen: "each received k_voice_line that is voiceDeliveryShown publishes voiceChatLine ... ; any other is dropped."

`src/unbound/shell/keys.hpp`: `letterOf` removed.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `ui/voice_menu.hpp` | `//src/unbound/ui:voice_menu` | 72 |
| `shell/keys.hpp` | `//src/unbound/shell:keys` | 33 |
| `session/voice_feed.hpp` | `//src/unbound/session:voice_feed` | 16 |

No header the whole tree includes. Each header change is a commit of its own (steps 1, 3, 4). Expected size: 10 changed files (`voice_menu.{hpp,cpp}`, `voice_feed.{hpp,cpp}`, `session/BUILD.bazel`, `client_session.{hpp,cpp}`, `keys.hpp`, `keys_test.cc`, one comment line in `app/shell_panels.cpp`) plus four issue files deleted; modules ui, session, shell (app: one comment line); about 40-60 coder turns.

### Derived data

None: no wire, snapshot, kernel hash, layout or baked data changes. `docs/status/network.md`'s "seven long labels lose their last words" sentence becomes false; the orchestrator rewrites it ("the grid shows short labels for seven long lines; chat keeps the full text"). Scene script `tools/scene_viewer/scenes/vgs_menu.sh` is unchanged and its shots change (the seven cells).

## Acceptance criteria

1. `voice_menu.hpp` declares `voiceMenuLabel` with the Doxygen above; `voice_menu.cpp` holds the seven-entry table and no other label overrides.
2. `voiceMenuView` rows for the seven lines carry the short labels at every page that holds them (VT A, VT B; capper VR R and F; offense VR F and C; defense and on-flag VR F); every other line row's label equals `voiceCallText` of its call.
3. `voiceChatText` of each of the seven calls still shows the full catalogue text (e.g. "[VTA] Awww, that's too bad!").
4. In `voice_menu.cpp`, `allowedOnly` is gone, every public function builds at most one tree per role it looks at, `buildTree` builds each page once, and no `k_say` entry stores a label; the reviewer checks this in the diff. All existing `//src/unbound/ui:voice_menu_test` and shell voice tests pass unchanged (apart from the letterOf deletions).
5. `voice_feed.hpp` declares `voiceDeliveryShown`; `client_session.cpp` publishes no chat line and pushes no sound for a delivery that is not `voiceDeliveryShown`.
6. `grep -rn letterOf src tools` finds nothing.
7. `grep -rn 'ISSUE 26-12-04-0[1236]' src tools` finds nothing, and those four issue files are deleted; the 26-12-04-04 file and its test link are deleted in the tester's commit that adds the forced-team test.
8. `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- `voiceMenuLabel`:
  - Class "short-label line": for each of the seven lines, called with each audience/placement its page uses: the label differs from `voiceCallText(call)` and does not end in "..." (do not pin the seven strings beyond what the Doxygen states; pinning them is allowed since they are documented, but one table-driven test is enough).
  - Class "every other line": for every other `VoiceLineId`, with a well-formed call of its shape (direction lines with each direction, timed lines with time_step 0 and 9, the grab route with two different directions): equals `voiceCallText(call)`.
  - Argument independence: a short-label line gives the same label for k_team, k_all and k_nearby.
  - Precondition: a malformed call is undefined; do not test it.
- `voiceMenuView`: for each role page and VT, the row of each short-label key carries `voiceMenuLabel` of the call `stepVoiceMenu` says on that key (relate the two functions; no literals beyond the documented ones). The digit row still ends with the bracket hint.
- `voiceChatText`: each of the seven calls contains its full `k_voice_lines` text.
- `voiceDeliveryShown`: true for a well-formed delivery of each shape; false for a `k_none` line with `time_step` 1, a `k_direction` line with `direction` k_none, a `k_two_directions_time` line with equal directions.
- Shell (closes ISSUE 26-12-04-04): a test forces a team change on a capper with "VR" open (the funnel's `adoptForcedTeam` path through the shell's server-team sync, or a move to spectator) and asserts, in that same frame, `labels.voice_menu` and `routing.voice_menu` both empty. Rename `ARoleDroppedByTheFunnelSyncClosesTheRolePageInThatFrame` to the step it exercises (the mode announce in `beginFunnelFrame`), and delete its ISSUE link and `docs/issues/nit-26-12-04-04-voice-menu-forced-team-close-untested.md` in that commit.
- Smoke: the existing `//src/unbound/session:voice_lines_smoke_test` and `ShellVoiceRoleTest.ACapperSaysATimedRouteThroughTheMenu` stay green; add one shell assertion that after V T the open view's A row label is `voiceMenuLabel` of the Taunt A call, while the said call's chat text (`voiceChatText`) is the full line.
- Do not test: pixel widths or whether a label fits a cell (font metrics are not reachable from tests; the probe and the playtest cover it), build counts or timings of the tree, the table's storage.

## Playtest steps

P-VGS-09 Short grid labels (fresh config dir; `./play --host`, ctf, a second `./play --connect 127.0.0.1` on the same team; 3D; 1280x720 windowed, then borderless 1920x1080; default bindings):
1. Press V T. Correct: "[A] Too bad!" and "[B] Is that / your best?" whole, no "...". V T A: chat "[VTA] Awww, that's too bad!".
2. Host picks capper: V R shows "[R] I'll / capture!" and "[F] Clear / their stand!". Joiner picks offense: V R shows "[F] Grab time?" and "[C] Enemy / stand clear"; V R F: chat "[VRF] What is the flag-grab time?".
3. Joiner switches to defense, then on flag: V R shows "[F] Spot the / capper!" both times.
4. Wrong: any of these cells ending in "...", a short label in chat. Over-corrected: other cells changed, chat shortened.

## Sequencing

1. `ui/voice_menu.hpp`: declare `voiceMenuLabel`, update `voiceMenuView`'s Doxygen. `voice_menu.cpp`: the label table and `voiceMenuLabel`; leaf labels still built as today but through `voiceMenuLabel`. Build and test `//src/unbound/ui/...` and `//src/unbound/shell/...`; commit.
2. `voice_menu.cpp`: the `Node`/`buildTree` rewrite; leaf labels made in `voiceMenuView` only; drop `allowedOnly`, the ISSUE 26-12-04-03 link and the wrong `\pre`. Delete the ISSUE 26-12-04-06 link line in `app/shell_panels.cpp`. Delete issue files 26-12-04-03 and -06. Commit.
3. `session/voice_feed.{hpp,cpp}` and `session/BUILD.bazel`: `voiceDeliveryShown`, the `\pre`, remove the ISSUE link; `client_session.{hpp,cpp}`: the drop. Delete issue file 26-12-04-01. Commit.
4. `shell/keys.hpp`: delete `letterOf`; `keys_test.cc` deletions as in Design. Delete issue file 26-12-04-02. Commit.

Steps 3 and 4 are independent of 1-2 and of each other. Disjoint from `PLAN-vgs-box-style` except `app/shell_panels.cpp` (one comment line here, `drawVoiceMenu` there): run this plan first or merge the one-line hunk by hand.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`vgs-labels-1`, BASE 564e3ef) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`session:voice_feed` -> `//unbound/game:voice_rules` is session -> game, allowed; it already reaches it through `ui:voice_menu`); no include cycle.
- [x] Blast radius filled in; shared-header edits are steps of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
