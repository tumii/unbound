# PLAN-tutorial-prompts: stale name line out of chat, early zoom hint, map and loadout popups

Status: ready
Pair: low
Backlog source: docs/backlog/further-improve-tutorial.md (items 1, 2, 7; items 3-6 are PLAN-tutorial-legs, item 8 is the follow-up PLAN-bounds-grid-amd-slabs)
Concept sources: guidance/unbound - progression.csv row ",core tutorials,""all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory ...""" (no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Playtesters miss the two screen keys the course teaches late (M for the map, L for the loadout screen) because these are only a line in the panel and the chat. They also read a tutor line asking for their name after they have already given it, and only learn about the mouse-wheel zoom deep in the bowl step.
This plan makes the M and L lessons popups, drops the name prompt from the chat, and moves the zoom hint to the second step.

Backlog quotes:
- "prune lines from the chat that do not make sense anymore (like: tell me your name..)"
- "add info that player can zoom with mousewheel rather early"
- "the prompts to use M for the first time and the one for L shall be popups rather than just text (people did miss these a lot)"

## Scope

- In:
  - The k_name row's message is no longer posted to the chat. It stays the Tutorial panel's prompt. Every other phase entry still posts its message. "Nice to meet you, <name>!" is still posted.
  - The mouse-wheel sentence moves from k_bowl_exit's message to k_move_right's message.
  - Two new popup kinds, `k_map_screen` and `k_loadout_screen`. Entering Phase::k_map raises the first and entering Phase::k_loadout raises the second. The body of each is its row's message, key-substituted.
- Out (non-goals):
  - Removing other tutor lines from the chat, or retracting lines when a step completes (the developer decided: only the name line goes).
  - The "(spec)" tag before "unbound-tutor" in the chat. Rewording any other step or popup.
  - Any map geometry (PLAN-tutorial-legs). The AMD bounds-grid slabs (PLAN-bounds-grid-amd-slabs, follow-up).

## Current state

- `src/unbound/tutorial/steps.hpp` `k_steps`:
  - The k_name row's message is "Welcome to unbound! Tell me who you are.".
  - The k_move_right message is "Now walk right with {right} into the marked zone.".
  - The k_bowl_exit message is "Play around as long as you like, then keep going right. The mouse wheel zooms the view in and out. Curious what pushes you around? F3 shows the force arrows.".
  - The k_map and k_loadout rows have no `popup`. Only k_disc (k_shield), k_grenades (k_grenades) and k_done (k_complete) have one.
- `src/unbound/tutorial/director.cpp` `TutorialDirector::queueEntryLines(Phase)`:
  - It pushes "Nice to meet you, <name>!" when the previous row's rule is k_name_answered.
  - It then always pushes `ui::substituteKeyNames(step(phase).message, key_names)` onto `m_tutor_lines`.
  - It is called for the initial phase (k_name) in the first beforeTick (director.cpp:539) and for every advance (director.cpp:675).
  - `advancePhase` then raises `step(m_phase).popup`.
- `src/unbound/session/local_session.cpp`:660 posts every `takeTutorLines()` line as `k_tutor_agent_id`, scope k_all. Chat lines show for `k_feed_line_hold_s` (12 s) and then fade, and show fully while the chat field is open (`ui/session_derivations.cpp` `chatOverlayLinesFrom`).
- `src/unbound/ui/tutorial_view.hpp`:
  - `enum class TutorialPopupKind` has 10 values, ending `k_boom_blaster, k_laser_aim, k_complete`.
  - `k_tutorial_popup_kind_count = 10`. The arrays sized by it are `TutorialAppState::popups_dismissed`, `TutorialDirector::m_popup_raised` and `TutorialShell::m_popup_dismissed`.
- director.cpp `popupFor(kind, key_names)` is an exhaustive `switch` with no `default`, so a new enum value without a case fails `-Wswitch`.
- The shell draws every popup generically (`app/shell_panels.cpp` `drawTutorialPopup`): title, body and a dismiss button, available after `k_tutorial_popup_min_open_ns`. No per-kind code exists outside director.cpp and course.cpp.
- `TutorialKeyNames` has `map` (`{map}`), `loadout` (`{loadout}`) and `respawn` (`{respawn}`). These are the only placeholders the two rows' messages use.
- The Tutorial bullet in docs/status/modes.md does not list popups per phase. No open issue covers these items (`grep -l -i tutorial docs/issues/*` returns only tutorial-tunnel and render items).

## Design

Touched: module `ui` (one header, enum only) and module `tutorial` (steps.hpp, director.cpp, director.hpp). No new files, no new dependency edge, no sim, wire, map or threading change. KEYS.md is unchanged.

1. `TutorialPopupKind` gets `k_map_screen` and `k_loadout_screen`, inserted after `k_laser_aim` and before `k_complete`. `k_tutorial_popup_kind_count` becomes 12. `tutorialPopupOffersQuit` is unchanged (true for k_complete only).
2. `popupFor`:
   - `k_map_screen`: title "MAP SCREEN", body `std::string(step(Phase::k_map).message)`.
   - `k_loadout_screen`: title "LOADOUT SCREEN", body `std::string(step(Phase::k_loadout).message)`.
   The function's common tail already substitutes key names. The row text is the single source, so the panel prompt, the chat line and the popup cannot drift apart.
3. `steps.hpp`:
   - The k_map row gets `.popup = ui::TutorialPopupKind::k_map_screen`. The k_loadout row gets `.popup = ui::TutorialPopupKind::k_loadout_screen`.
   - The k_move_right message becomes "Now walk right with {right} into the marked zone. The mouse wheel zooms the view in and out.".
   - The k_bowl_exit message becomes "Play around as long as you like, then keep going right. Curious what pushes you around? F3 shows the force arrows.".
   The mouse wheel in the 2D side view is the pixel zoom (KEYS.md "Mouse wheel"), so the sentence is true at k_move_right.
4. `queueEntryLines(phase)` pushes the row's message only when `step(phase).rule != CompletionRule::k_name_answered`. The rule is the predicate rather than `phase == Phase::k_name`, because the name dialog asks for exactly what that row's message asks. The "Nice to meet you" line keeps its own condition.
5. `director.hpp` `afterTick` `\detail`: the sentence "Every phase entry queues that phase's message as a tutor line" becomes the contract below.

Numbers: none new. Popup minimum open time stays `k_tutorial_popup_min_open_ns`.

### Public API sketch

```cpp
// src/unbound/ui/tutorial_view.hpp
/// \brief Which teaching popup the tutorial shows.
enum class TutorialPopupKind : std::uint8_t {
    k_shield,
    k_grenades,
    k_shock_payload,
    k_impulse_payload,
    k_protector,
    k_marker,
    k_arm_weapons,
    k_boom_blaster,   // (existing Doxygen kept)
    k_laser_aim,      // (existing Doxygen kept)
    /// The map lesson's popup, raised on entering tutorial::Phase::k_map; titled "MAP SCREEN";
    /// its body is that row's message with key names substituted.
    k_map_screen,
    /// The loadout lesson's popup, raised on entering tutorial::Phase::k_loadout; titled
    /// "LOADOUT SCREEN"; its body is that row's message with key names substituted.
    k_loadout_screen,
    k_complete        // (existing Doxygen kept)
};

/// \brief Number of TutorialPopupKind values.
inline constexpr std::size_t k_tutorial_popup_kind_count = 12;
```

```cpp
// src/unbound/tutorial/director.hpp, TutorialDirector::afterTick \detail, replacing the
// "Every phase entry queues ..." sentence:
///   Every phase entry queues that phase's message as a tutor line, except a row whose rule is
///   k_name_answered (k_name: the name dialog asks for the name, so its message is only the
///   panel's prompt and never reaches the chat); entering the step after the k_name_answered row
///   first queues "Nice to meet you, <name>!" (name, or "friend" when empty). Popups: entering
///   a row with `Step::popup` raises that kind (k_disc k_shield, k_grenades k_grenades, k_map
///   k_map_screen, k_loadout k_loadout_screen, k_done k_complete); ...
///   The k_map_screen popup is titled "MAP SCREEN" and its body is
///   ui::substituteKeyNames(step(Phase::k_map).message, key names); the k_loadout_screen popup
///   is titled "LOADOUT SCREEN" and its body is
///   ui::substituteKeyNames(step(Phase::k_loadout).message, key names).
void afterTick(GameServer const& server, WorldStepEvents const& events);
```

`Step` and `k_steps` keep their shape. Only the row values listed in Design 3 change.

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `src/unbound/ui/tutorial_view.hpp` | `//src/unbound/ui:tutorial_view` | 140 |
| `src/unbound/tutorial/steps.hpp` | `//src/unbound/tutorial:steps` | 21 |
| `src/unbound/tutorial/director.hpp` (+ .cpp) | `//src/unbound/tutorial:director` | 13 |

`tutorial_view.hpp` is included by most of the client. Its edit is the enum and count only: step 1, API-stable, with the matching `popupFor` cases in the same commit so the tree stays green. Expected size: 4 changed files, 2 modules, about 20 coder turns.

### Derived data

None. No map, kernel hash, snapshot version, wire format or layout changes. Config keys are unchanged. `TutorialAppState::popups_dismissed` grows with the count, inside one process only (main thread to physics thread, never persisted).

## Acceptance criteria

1. `ui/tutorial_view.hpp`: `TutorialPopupKind` holds `k_map_screen` and `k_loadout_screen` between `k_laser_aim` and `k_complete`, and `k_tutorial_popup_kind_count == 12`.
2. `tutorial/steps.hpp`: the k_map row's `popup` is `k_map_screen`, the k_loadout row's is `k_loadout_screen`, and no other row's popup changed.
3. `tutorial/steps.hpp`: k_move_right's message contains "mouse wheel". k_bowl_exit's message does not. No other row's message mentions the mouse wheel.
4. Running the director from start to k_move_left: the drained tutor lines contain no line equal to the substituted k_name message. They do contain "Nice to meet you, <name>!" followed by the substituted k_move_left message, in that order.
5. Every phase entered after k_name still drains exactly its own substituted message as one tutor line (plus the "Nice to meet you" line before k_move_left's).
6. On entering k_map, `view().popup` has kind `k_map_screen`, title "MAP SCREEN" and body equal to `ui::substituteKeyNames(step(Phase::k_map).message, key_names)`. The same holds for k_loadout with `k_loadout_screen` and "LOADOUT SCREEN". Neither body contains `{`.
7. `docs/KEYS.md` and any file outside `src/unbound/ui/tutorial_view.hpp` and `src/unbound/tutorial/` are unchanged by the coder.

## Test contract

- `TutorialPopupKind` / `k_tutorial_popup_kind_count`:
  - The count equals the number of enumerators: casting `k_tutorial_popup_kind_count - 1` gives `k_complete`.
  - `tutorialPopupOffersQuit` is true for k_complete only, over all 12 kinds.
- `k_steps` rows (steps_test):
  - The popup per phase is k_shield at k_disc, k_grenades at k_grenades, k_map_screen at k_map, k_loadout_screen at k_loadout, k_complete at k_done, and nullopt elsewhere.
  - The mouse-wheel sentence sits in k_move_right only (case-insensitive "mouse wheel" in exactly one row's message, that row's phase is k_move_right).
- `TutorialDirector` tutor lines (director_test):
  - Boundary: the k_name entry (first beforeTick) drains no line equal to the k_name message.
  - The phase after k_name drains "Nice to meet you, <name>!" then its message, both for a given name and for an empty name ("friend").
  - Every later phase entry drains exactly one line equal to its substituted message, besides booth, flag-arm and boss lines raised by other rules.
- `TutorialDirector` popups (director_test):
  - Entering k_map raises k_map_screen. While it is not dismissed, `view().popup->kind == k_map_screen`. Dismissed, the popup clears.
  - Raising it again in one run does nothing. A K respawn during k_map does not re-raise it.
  - Same for k_loadout and k_loadout_screen.
  - The title and body follow criterion 6. Bodies are key-substituted with non-default key names (e.g. map bound to "F1"): the substituted name appears and no `{` remains.
- Shell (shell_state_test): an existing popup-dismiss case run with `k_map_screen` reports that kind dismissed in `TutorialAppState::popups_dismissed[index]` and no other kind. This shows the arrays grew with the count.
- Smoke: the director harness completes phases from k_name through k_loadout with the existing per-phase recipes, dismissing each popup as it appears. In order it sees popups k_shield, k_grenades, k_map_screen, then k_loadout_screen (booth popups raised in k_booths may come between k_map_screen and k_loadout_screen). The drained tutor lines never contain the k_name message.
- Must not test: the exact wording of messages or popup bodies beyond the stated relations (body equals the row's substituted message; "mouse wheel" placement), popup sizes, ImGui layout, tuning constants.

## Playtest steps

- P-MOD-87 Tutorial prompts (`./play --tutorial` from a fresh start, 3D after the boss, 1280x720 and 1920x1080):
  - Enter a name. Correct: the chat never shows "Tell me who you are". It shows "Nice to meet you, <name>!" and then the walk-left line.
  - At "Now walk right": the chat and panel mention the mouse wheel. Scroll the wheel: the 2D view zooms.
  - At the bowl: no mouse-wheel sentence.
  - After leg E lands on the roof: a MAP SCREEN popup appears with the M/suit/respawn instruction. It can be closed after 1 s. Pressing M after closing it opens the map.
  - After the sixth target bot dies: a LOADOUT SCREEN popup appears with the L instruction.
  - Both popups read fully at 720p without clipping.
  - Wrong: either popup missing, shown twice in one run, clipped, or with a raw `{map}`/`{loadout}`.
  - Over-corrected: other tutor lines missing from the chat.

## Sequencing

1. `ui/tutorial_view.hpp`: add the two enumerators with their Doxygen and set the count to 12. In the same commit, `tutorial/director.cpp` `popupFor` gets the two cases (Design 2). Builds green on its own. The rows do not raise the kinds yet.
2. `tutorial/steps.hpp`: add the two `popup` values and move the mouse-wheel sentence (Design 3).
3. `tutorial/director.cpp` `queueEntryLines` skips the k_name_answered row's message (Design 4). `tutorial/director.hpp` gets the `afterTick` `\detail` update from the API sketch.

Disjoint from PLAN-tutorial-legs (no shared file). Both can run in parallel. Not parallel with another plan that edits `ui/tutorial_view.hpp` or `tutorial/steps.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none here); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
