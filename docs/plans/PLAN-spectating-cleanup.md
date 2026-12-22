# PLAN-spectating-cleanup: capture HUD sets, comments, dead code and test gaps of the series

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since); runway `PLAN-RUNWAY-spectating.md`, "Leftovers for the cleanup plan" and "Branch end".
Concept sources: none; no player-visible change.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The last piece of the series: the advent videos' HUD sets keep looking as before, comments say what the code does, one unused function goes, and the tests the reviews missed exist.

## Scope

- In: the four parts below, and nothing beside them.
- Out:
  - `GameHost::joinerDelayed`, its Doxygen and the class entries "Delayed joiners" and "Delay switch" (`PLAN-spectating-delay-bodiless.md` owns them).
  - The game version cut in `k_game_versions`: the orchestrator does it at the merge (docs/ORCHESTRATION.md, "Game version cut").
  - Behaviour and looks. Every leftover of the runway not named here is dropped or has an issue file.

## Current state (read at b97486f55 on `feature/spectating`)

- `configs/default.hud.cfg` has four `hud_element` lines with `when=follow` (26 to 29: team list, timeline, transport, speed dial). They draw while a player is followed.
- `tools/capture/advent/config.sh`, `advent_config`, derives `ego.hud.cfg`, `spot.hud.cfg` and `keys.hud.cfg` from that file by blanking element types it lists; `tools/capture/advent/18/scenes.sh`, `voice_hud`, does the same for `voice.hud.cfg`. None of the lists has the four new types, so they would show in footage that follows a player. The spectator lines are blanked except the event log, as before. `video.hud.cfg` and `no.hud.cfg` have no such line.
- `render::weaponsBackdropRect` (`src/unbound/render/hud_layout.hpp:580`) is called only by tests; `render::weaponsBackdropHeight` (`hud_row_scale.hpp`) is what the drawing uses.

## Design

### Part 1: capture HUD sets

1. `config.sh` gets `advent_player_no_follow='s/^(hud_element_[0-9]+ = ).* when=follow .*/\1/'`, a sed expression with a comment: it blanks every player element that draws only while a player is followed, keeping its key. The three sets built from `default.hud.cfg` in `advent_config` use it beside `advent_spectator_eventlog_only`.
2. `voice_hud` moves from `18/scenes.sh` into `config.sh` with its comment, and uses it too. `scenes.sh` already sources `config.sh`. The header comment of `config.sh` names the expression, `voice_hud`, and that no set draws the followed player's list or playback controls.
3. `tools/capture/advent/BUILD.bazel` gets a `filegroup` `config_sh` with `config.sh`, for the test.

### Part 2: dead code

Delete `weaponsBackdropRect` (declaration and definition) and its tests: the `WeaponsBackdropRectTest` cases with their helpers `backdropHeight`, `suitRows` and `expectBackdrop` where nothing else uses them, and `WeaponsBackdropHeightTest.AtFullFontEqualsTheBackdropRectForEveryRowCount`. The mention in `hud_layout.hpp:439` becomes `weaponsBackdropHeight(k_hud_weapons_max_rows, 16)`.

### Part 3: comments

Comment text only, one commit. For each line: read the code, and leave the comment alone when it already says this.

| File | Say |
|---|---|
| `src/unbound/render/hud_layout.hpp`, `HudAnchor`, `resolveHudRect` | nine references, not eight |
| same, `HudElement::team` | `voice_timers`: 0 = the followed player's team while one is followed, else every team |
| same, `k_hud_max_team` | rewrap the brief to full lines |
| same, `parseHudElement` | a bad `team=` value is reported before "unknown key: team" on a type that takes none |
| `src/unbound/render/view_state.hpp`, `offense_timers`, `defense_timers` | rows of the followed player's team while one is followed, else of all teams |
| `src/unbound/render/hud_row_geometry.hpp`, header comment | the constants are the full-size row (`font=16`); the drawers read `hudRowMetrics`, which scales them |
| `src/unbound/serve/config_page/config_page.html`, rows `hud-key-team` and `voice_timers` | team 0 on `voice_timers`: the followed player's team, else every team; the box is in the colours of the team it names |
| same, after `hud-key-thickness` | new row `hud-key-extend`: `max_range`, none, `line`, "stretches the line down to the weapon's longest drop"; and `extend` in `k_keys` of `hud_dictionary_test.cc` |
| `src/unbound/net/reliable_stream.hpp`, `resent_sample_after_acks` | the sample is possibly too long after a loss; a negative value acts as 0 |
| `src/unbound/audio/sound_types.hpp`, `LoopSource` | `source_id` is the round's id for `k_beam_hum` too, `owner` its owner |
| `src/unbound/audio/sound_player.hpp`, `runSoundThread` | `knowledge` is read after the queue is drained |
| `src/unbound/session/sound_feed.hpp`, `liveNetEventSounds`, `playbackSoundEvents` | `object_id` is the event's `projectile_id` for `k_fire`, `k_explosion` and `k_bounce` |
| `src/unbound/session/dedicated_server.hpp`, `host_session.hpp`, the two thread functions | they answer the overview queries through `OverviewLog`, late by the spectator delay outside the ladder modes |
| `src/unbound/serve/config_server.hpp`, `/overview` | mend the split sentence about `k_overview` |
| `src/unbound/session/overview_log.cpp` | drop the unused `#include <utility>` |
| `src/unbound/config/game_config.hpp`, `spectator_delay_s`, and its help text in `game_config_fields.cpp` | the browser overview is as late; a joiner that has not picked a team yet too |
| `src/unbound/shell/shell.hpp`, `ShellState::voice_timers` | the speaker's team is looked up in the stats, then among the drawn agents, the local one included |
| `src/unbound/shell/watcher_filter.hpp`, `src/unbound/render/flag_holder.hpp` | rewrap lines that hold a single word |

The rows on `voice_timers` follow what `app/main.cpp` fills: `voiceTimerRows(..., shell.assembly.followed_team)`, all teams without one.

### Part 4: test gaps (tester)

See the test contract. No production change.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at b97486f55: `//src/unbound/render:hud_layout` 351, `//src/unbound/config:config` 148. Parts 2 and 3 touch these headers once, in two commits next to each other. About 22 files, most of them one comment: above the usual file count, but no design decision is left open. About 60 coder turns.

### Derived data

None. The capture sets are written by the scripts at each run.

## Acceptance criteria

1. `ego`, `spot`, `keys` and `voice.hud.cfg` hold no `when=follow`, still have 64 `hud_element` and 64 `spectator_element` lines, and each non-empty player line equals the shipped file's.
2. `weaponsBackdropRect` occurs nowhere in the tree.
3. The diff of part 3 changes no code but the `#include`, the page's row and `k_keys`.
4. `tools/merge_gate.sh --config=quiet` passes.

## Test contract

- **Capture sets:** a `py_test` `config_test` in `tools/capture/advent` that sources `config.sh` with bash, runs `advent_config` and `voice_hud` into a temporary directory from the runfiles root, and checks criterion 1 for all four sets.
- **Dictionary:** `extend` has a row (`k_keys`).
- **`GameHost`, a duel:** a joiner waiting on the ladder that leaves, and one that times out, is off the queue.
- **`GameHost`, id-less picks in a ladder mode with teams (slice wars):** a pick the mode has not got changes nothing.
- **Client thread, delayed:** a kill-cam request and a highlight request made during the delay start nothing, neither then nor when the delay ends.
- **Client thread:** the led blast of a remote round carries the round's owner.
- **Reliable stream through `GameHost`:** `AJoinerThatNeverAcksASnapshotGetsEachPrivateLineOnce` is run once with `k_host_stream_resent_sample_acks` set to 0 and must fail; the tester says so in the commit message and leaves the constant as it was.
- **Smoke:** the capture-set test above is the entry point the scripts use.
- **Must not be tested:** comment texts.

## Playtest steps

None.

## Sequencing

1. Part 1.
2. Part 2. Test `//src/unbound/render/...`.
3. Part 3. Build `//...`.
4. `bazel test //...`.

It runs last, after `PLAN-spectating-delay-bodiless.md`, `PLAN-spectating-last-fixes.md` and `PLAN-spectating-flag-carrier.md`: they change some of the same headers.

## Open questions

None.

## Ready checklist (planner)

- [x] No new C++ function.
- [x] No new number.
- [x] The four parts' "Current state" was read at b97486f55. The table of part 3 comes from the reviews; the planner checked the HUD, config and stream rows in the code, the coder checks each before changing it.
- [x] No probe needed.
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled; the size is named and justified.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
