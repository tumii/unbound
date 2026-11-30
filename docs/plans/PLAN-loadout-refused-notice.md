# PLAN-loadout-refused-notice: a red "not selectable" notice with its reason for a refused loadout pick

Status: ready
Pair: low
Backlog source: none (developer request in the planning session: "message if a loadout is not available (instead of the 'Loadout X selected' => make text red, change to not selectable and give a second line with reason why (e.g., overall restriction of 1/3 of the team heavy, or due to global limit to X, which has the special case 0: light/medium/heavy suits disabled))").
Concept sources: none. The suit cap rule itself is `unbound/game/suit_cap.hpp` (ModeRules::suit_cap_thirds); this plan only explains it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Pressing the number key of a saved loadout whose suit the team may not field does nothing visible today, so the player cannot tell why the pick did not take. The pick should instead answer in red with "Loadout <name> not selectable" and a second line giving the reason: the suit is disabled, or it is capped at a share of the team and that share is taken.

## Scope

- In:
  - A refused saved-row pick (`chooseSavedLoadout` whose `chooseLoadout` returns false) shows a red two-line notice, under the same gate as today's amber one (a team picked, not watching): line 1 `Loadout <name> not selectable`, line 2 the cap reason.
  - The spawn-time refusal (`confirmRespawn`, today `suitFullText`) keeps its first line, turns red and gains the same reason line.
  - Reason texts: suit closed (cap 0 thirds) and suit capped at 1/3 or 2/3 with the counts.
  - Accepted picks keep today's amber one-line "Loadout <name> selected".
- Out:
  - No new restriction. The developer confirmed that "global limit to X" is the existing per-team thirds cap (`suit_cap_light/medium/heavy` 0..3, 0 closes the suit); an absolute player-count cap would be a separate plan.
  - The funnel's loadout panel rows already go disabled when the suit is closed or full (`app/shell_panels.cpp` `drawLoadoutPanelBody`, `ImGui::BeginDisabled(!view.suit_open[...])`). Their look is unchanged.
  - Loadout-editor row selection (`SelectLoadoutRow`, `PanelActions::loadout_screen_select`) stays silent.
  - Fade timing is unchanged.

## Current state

Code read at HEAD `cc07aaa`.

- `src/unbound/shell/loadout_notice.hpp` (target `//src/unbound/shell:loadout_notice`, deps `//unbound/common:suit`, namespace `unbound::app`): `loadoutSelectedText(name)` = `"Loadout " + name + " selected"`; `suitFullText(suit)` = `displayName(suit) + " is full on your team"`; `loadoutNoticeAlpha(age_s)` (hold 2 s, fade 1 s).
- `src/unbound/shell/funnel_state.hpp`: `struct LoadoutNotice { std::string text; std::int64_t shown_at_ns = 0; };` and `FunnelState::loadout_notice` (optional).
- `src/unbound/shell/funnel.cpp`:
  - `chooseLoadout` returns false without side effects when `ui::suitAllowedForTeam(view.match, ui::localBodyTeam(...), team, loadout.suit, ui::bodiesInSuit(*view.others, team, loadout.suit))` is false.
  - `chooseSavedLoadout` returns early on that false, so no notice is shown. On success, with a team picked and not watching, it sets `LoadoutNotice{app::loadoutSelectedText(name), now_ns}`.
  - `confirmRespawn` (line ~157) sets `LoadoutNotice{app::suitFullText(suit), in.now_ns}` on a capped spawn.
- `ui::suitAllowedForTeam` (`src/unbound/ui/join_flow.hpp`) is the client mirror of the server's `spawnRefusal` (`src/unbound/rules/spawn_gate.hpp`, `k_suit_full`). Both call `suitCapAllows(thirds, n, others_in_suit)` from `unbound/game/suit_cap.hpp`: `suitCap(thirds, n) = (n * thirds + 2) / 3`, allowed iff `others_in_suit < suitCap`. `ui::suitCapTeamSize(match, local_body_team, team)` (`src/unbound/ui/funnel_panels.hpp`) is exactly the `n` that `suitAllowedForTeam` uses.
- `src/unbound/shell/shell.hpp`: `struct LoadoutNoticeView { std::string text; float alpha = 1.0F; };`, `FrameLabels::loadout_notice`. `src/unbound/shell/shell.cpp` (~line 790) fills it from `FunnelState::loadout_notice` while `loadoutNoticeAlpha > 0`.
- `src/unbound/app/main.cpp` `drawLoadoutNotice(text, alpha)`: one line, centred on the main viewport, at `k_time_scale_label_top_px + 2 * GetTextLineHeightWithSpacing()`, colour `k_time_scale_label_color` (amber `IM_COL32(255, 191, 64, 255)`) with alpha scaled.
- Key path: `ChooseLoadout` command in `shell.cpp` (~line 425) calls `chooseSavedLoadout`. Panel click path: `applyFunnelPanelActions` → `chooseSavedLoadout` (a disabled row cannot be clicked, so in practice refusals come from keys).
- Issues touching the area: none open about this notice (`grep -l loadout_notice docs/issues` empty).

## Design

Modules: `shell` (notice data and texts, funnel logic, labels) and `app` (drawing). No new dependency edge between modules: `shell:funnel` already depends on `//src/unbound/ui:funnel_panels` and `//src/unbound/ui:join_flow`. It gains a direct dep on `//unbound/game:suit_cap` (already a transitive dep through `join_flow`).

- `loadout_notice.hpp`: two new pure text functions (see sketch). They take plain numbers so the header keeps its single dep.
- `funnel_state.hpp`: `LoadoutNotice` gains `reason` and `refused`, appended after `shown_at_ns`, so the existing two-element initialisers stay valid.
- `funnel.cpp`:
  - New file-local helper `std::string capReason(SessionView const& view, std::uint8_t team, suit::SuitType suit)`. It computes `thirds = view.match.suit_cap_thirds[suit]`, `n = ui::suitCapTeamSize(view.match, ui::localBodyTeam(view.local.has_body, view.local.state), team)`, `cap = suitCap(thirds, n)`, `taken = ui::bodiesInSuit(*view.others, team, suit)`, and returns `app::suitCapReasonText(suit, thirds, cap, taken)`. The refusal itself stays `ui::suitAllowedForTeam`, the shared predicate that mirrors the server; the helper only explains a refusal that predicate already made.
  - `chooseSavedLoadout`: when `chooseLoadout` returns false and `state.join_funnel.team.has_value() && !state.join_funnel.watching`, set `state.loadout_notice = LoadoutNotice{app::loadoutRefusedText(name), now_ns, capReason(view, team, loadout.suit), true}` and return. Nothing else changes: no pending loadout, no pick count, no screen close.
  - `confirmRespawn`'s capped branch: `LoadoutNotice{app::suitFullText(suit), in.now_ns, capReason(*in.view, team, suit), true}`.
- `shell.hpp`: `LoadoutNoticeView` gains `std::string reason;` and `bool refused = false;`. `shell.cpp` copies both from the `LoadoutNotice`.
- `main.cpp`:
  - `drawLoadoutNotice` takes the whole `LoadoutNoticeView` (`text`, `reason`, `refused`, `alpha`).
  - Colour: `k_loadout_refused_color = IM_COL32(255, 80, 64, 255)` when `refused` (engineering choice: the red of the KILLCAM label, `app/shell_panels.cpp` `k_killcam_label_color`), else today's amber.
  - Line 1 sits where it does today. When `reason` is non-empty, line 2 is drawn centred one `GetTextLineHeightWithSpacing()` below line 1, in the same colour and alpha.
- Texts (engineering choices, wording from the developer's request):
  - closed: `<Suit> suits are disabled` (e.g. `Heavy suits are disabled`)
  - capped: `<Suit> is limited to <t>/3 of your team (<taken> of <cap> taken)` (e.g. `Heavy is limited to 1/3 of your team (2 of 2 taken)`)
- Threads: all on the app thread (shell step and ImGui draw). No sim, wire, config or key change. KEYS.md unaffected.

### Public API sketch

```cpp
// src/unbound/shell/loadout_notice.hpp (namespace unbound::app)

/// \brief The notice text for a refused pick of the loadout named `name`: exactly
///   `"Loadout " + name + " not selectable"` (no quotes, no trailing punctuation; `name` verbatim,
///   empty allowed and giving `"Loadout  not selectable"`).
[[nodiscard]] std::string loadoutRefusedText(std::string_view name);

/// \brief Why the suit cap refuses `suit`: the second line of a refused pick's notice.
/// \detail With D = suit::displayName(suit):
///   - `thirds == 0`: exactly D + " suits are disabled".
///   - `thirds == 1` or `thirds == 2`: exactly D + " is limited to " + thirds + "/3 of your team ("
///     + taken + " of " + cap + " taken)", numbers in decimal without padding.
///   - `thirds >= 3` (k_suit_cap_unlimited: no cap applies): the empty string.
///   `cap` and `taken` are printed as given and not checked against each other. Pure.
/// \pre `suit` is a valid SuitType.
[[nodiscard]] std::string suitCapReasonText(suit::SuitType suit, std::uint8_t thirds,
                                            std::size_t cap, std::size_t taken);

// src/unbound/shell/funnel_state.hpp

/// \brief The loadout notice on screen: its first line, the frame time (FrameInputs::now_ns) it was
///   shown at, its second line and whether it reports a refusal.
/// \detail An accepted saved-row pick: text loadoutSelectedText, reason empty, refused false. A
///   refused saved-row pick: text loadoutRefusedText, reason suitCapReasonText, refused true. A
///   capped spawn (confirmRespawn): text suitFullText, reason suitCapReasonText, refused true.
struct LoadoutNotice {
    std::string text;
    std::int64_t shown_at_ns = 0;
    std::string reason;    ///< second line; empty: none
    bool refused = false;  ///< drawn red, else amber
};

// src/unbound/shell/funnel.hpp: chooseSavedLoadout's contract (the declaration is unchanged)

/// \brief Takes saved loadout row `index` (`loadout`, named `name`) as chooseLoadout does. Only
///   while a team is picked and not watching, a notice is set at `now_ns`: when it was taken,
///   LoadoutNotice{app::loadoutSelectedText(name), now_ns, "", false}; when chooseLoadout refused
///   it, LoadoutNotice{app::loadoutRefusedText(name), now_ns, app::suitCapReasonText(suit,
///   view.match.suit_cap_thirds[suit], suitCap(thirds, ui::suitCapTeamSize(view.match,
///   ui::localBodyTeam of view.local, team)), ui::bodiesInSuit(*view.others, team, suit)), true}
///   with suit = loadout.suit and team the funnel's team. A refused pick changes nothing else (no
///   pending loadout, pick count or screen change). Then, when it was taken, app_mode is
///   k_birds_eye_select_spawn and ui::spawnScreenClosesOnPick(k_loadout, state.reopen_with_spot,
///   `auto_close`, `tutorial`): the exit nag ends, leaveSpawnPicks, app_mode becomes k_playing.
void chooseSavedLoadout(FunnelState& state, ScreenState& screen, DeathState& death,
                        SessionView const& view, int index, Loadout const& loadout,
                        std::string_view name, std::int64_t now_ns, bool auto_close,
                        bool tutorial);

// confirmRespawn's contract, changed sentence only: "... nothing is published: loadout_notice
//   becomes LoadoutNotice{app::suitFullText(that suit), in.now_ns, app::suitCapReasonText(that
//   suit, its thirds, its cap, its taken count, computed as for chooseSavedLoadout), true} and the
//   funnel is back at its loadout step."

// src/unbound/shell/shell.hpp

/// \brief The loadout notice on screen.
struct LoadoutNoticeView {
    std::string text;
    float alpha = 1.0F;    ///< in (0, 1]
    std::string reason;    ///< second line; empty: none
    bool refused = false;  ///< drawn red, else amber
};
// FrameLabels::loadout_notice: text, reason and refused copied from FunnelState::loadout_notice;
// alpha app::loadoutNoticeAlpha(age); unset once the alpha reaches 0 (unchanged rule).
```

### Blast radius

- `//src/unbound/shell:loadout_notice`: 15 reverse deps (shell's funnel, frame_assembly, shell and their tests; `app:main`; five `//dist` targets).
- `//src/unbound/shell:funnel_state`: 16. `//src/unbound/shell:funnel`: 13. `//src/unbound/shell:shell`: 9.
- No header the whole tree includes. Files: `shell/loadout_notice.hpp`, `shell/funnel_state.hpp`, `shell/funnel.hpp`, `shell/funnel.cpp`, `shell/shell.hpp`, `shell/shell.cpp`, `shell/BUILD.bazel`, `app/main.cpp`: 8 files, 2 modules, about 30 coder turns.

### Derived data

None: no wire, config, snapshot, kernel hash or map change.

## Acceptance criteria

1. `loadout_notice.hpp` declares `loadoutRefusedText` and `suitCapReasonText` with the documented texts. `loadoutSelectedText` and `suitFullText` are unchanged.
2. `LoadoutNotice` and `LoadoutNoticeView` carry `reason` and `refused` as sketched. `shell.cpp` copies both.
3. A key pick of a saved row whose suit `ui::suitAllowedForTeam` refuses, with a team picked and not watching, sets a refused notice whose text is `loadoutRefusedText(name)` and whose reason is `suitCapReasonText` of that suit's thirds, cap and taken count. `pending_loadout`, `pending_loadout_index`, `loadout_picks` and `app_mode` are unchanged.
4. The same refused pick before a team pick or while watching sets no notice.
5. A capped spawn in `confirmRespawn` sets text `suitFullText(suit)`, a non-empty reason and `refused` true.
6. An accepted pick sets text `loadoutSelectedText(name)`, an empty reason and `refused` false.
7. `main.cpp` draws a refused notice in `IM_COL32(255, 80, 64, ...)` with the reason on a second centred line, and an accepted one in amber on one line.
8. `funnel.cpp` decides the refusal only through `ui::suitAllowedForTeam`. No second copy of the cap predicate exists (grep: `suitCapAllows` appears in `funnel.cpp` zero times).
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `loadoutRefusedText`: a plain name, an empty name (`"Loadout  not selectable"`), a name with spaces or digits kept verbatim.
- `suitCapReasonText`: each suit × thirds 0 (closed text naming that suit's display name), thirds 1 and 2 (the capped text with the given numbers, e.g. taken 2 cap 2, taken 0 cap 0, multi-digit counts), thirds 3 and 4 (empty). Assert via `suit::displayName`, not a literal suit name.
- `chooseSavedLoadout` (funnel_test, with the existing `heavyClosed` view style: `suit_cap_thirds`, `team_count 2`, `team_population`, `local_team`):
  - refused with team 1 picked: notice set, `refused`, text and reason as contracted, nothing else changed;
  - refused before a team pick, and refused while watching: no notice;
  - capped (thirds 1, team population 3 so cap 1, one teammate already in the suit): the reason's numbers equal `suitCap(1, n)` and `bodiesInSuit`, with n from `suitCapTeamSize`;
  - accepted: `refused` false, reason empty (extends the existing accepted-notice tests).
- `confirmRespawn` capped (existing test near funnel_test.cc:1278): additionally `refused` true and reason equal to `suitCapReasonText(...)` of the same view.
- Shell (`shell_test`): after a refused key pick (`ChooseLoadout` command with heavy closed), `FrameLabels::loadout_notice` has `refused` true and the reason. After the hold plus fade it is unset.
- Smoke: drive `stepShell` with a session whose match closes heavy (`suit_cap_thirds {3, 3, 0}`), team 1 picked, a `ChooseLoadout` for a heavy row. The frame's labels carry the red refusal with "Heavy suits are disabled", built from `displayName`.
- Do not test: the colour constant, the pixel position of either line, the hold and fade durations.

## Playtest steps

- P-HUD-56 Refused loadout pick (`./play --host` with a server config setting `suit_cap_heavy = 0`, at 1280x720 and 1920x1080): pick team 1, press the key of a saved heavy row (default set: the heavy row). Correct: centred under the replay row, in red, "Loadout <name> not selectable" and below it "Heavy suits are disabled", fading after about 2 s. Pressing a light row then shows the amber one-line "Loadout <name> selected". Then set `suit_cap_heavy = 1` with 2 bots on team 1 and one of them heavy, and press the heavy row: the second line reads "Heavy is limited to 1/3 of your team (1 of 1 taken)". Wrong: no notice, an amber notice, or the second line missing or overlapping another label. Over-corrected: a red notice for an accepted pick.

## Sequencing

1. `loadout_notice.hpp`: add `loadoutRefusedText` and `suitCapReasonText` (needs `<cstddef>`, `<cstdint>`). Builds alone.
2. `funnel_state.hpp`: append `reason` and `refused` to `LoadoutNotice` and update its brief. `shell.hpp`: same for `LoadoutNoticeView`. `shell.cpp`: copy both. Builds (existing initialisers stay valid).
3. `funnel.cpp` + `shell/BUILD.bazel` (`//unbound/game:suit_cap` on `:funnel`): the `capReason` helper, the refused branch in `chooseSavedLoadout`, and the reason in `confirmRespawn`. `funnel.hpp`: update both contracts.
4. `main.cpp`: `drawLoadoutNotice(LoadoutNoticeView const&)` with the red colour and the second line.
5. `tools/run_tests.sh` and the two dependency checks.

It runs in parallel with plans that do not touch `src/unbound/shell/funnel*`, `shell.{hpp,cpp}` or `app/main.cpp`'s notice code. Check the queue: `main.cpp` is shared by many plans, but this plan's edit there is one function and its call site.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric or search premise; derived data: none.
- [x] Playtest ID P-HUD-56 is free (highest in PLAYTEST.md and plans: P-HUD-55); no issue IDs; no "with tests" in coder steps.
- [x] No new module dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header; the plan fits the size limit.
- [x] Simulation invariants: untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
