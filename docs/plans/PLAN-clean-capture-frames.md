# PLAN-clean-capture-frames: a capture's first frame complete, a HUD-off frame clean, the queue strip removable

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A2 (developer: "plan the cluster A fixes", one plan per cluster, split where size forces). A2 is split in two: this plan, and `PLAN-flag-patch-faint-glow.md` (ISSUE 26-12-06-04); disjoint files.
Developer decisions (this session): "Empty = clean; the up next thing should be completely removable and be removed for the videos in general".
Concept sources: none (`guidance/unbound - hud.csv` and `- spectating.csv` have no row on captures, the queue strip or name plates).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Advent videos are replay captures. Today their frames carry things a video does not want: the "spectating | up next: <name>" strip on every frame, name plates, health bars and the CAPTURE tag even with `--capture-hud no`, a first frame without the strip it shows from frame 1 on, and a `<set>.hud.cfg` that is a directory silently applies the default HUD.
After this plan a HUD layout with no enabled element gives a clean picture, the spectator queue line is a HUD element of its own that a layout can leave out (the shipped `video`, `pov` and `no` sets leave it out), and a capture's first written frame already shows every HUD window.
The replay timeline's hover label also stays inside the display vertically.

## Scope

- In:
  - New HUD element type `queue`: the spectator queue line ("in queue: #<n>" or "spectating", then " | up next: <name>"), drawn only from a layout that holds it. The "Match" strip no longer draws that line.
  - The shipped default spectator layout (schema default in `config/game_config.hpp` and `configs/default.hud.cfg`), `configs/tumi.hud.cfg` and `configs/tester.hud.cfg` gain one `queue` element where the strip drew it; `configs/video.hud.cfg`, `configs/pov.hud.cfg`, `configs/no.hud.cfg` do not get one.
  - Clean picture: a non-null active layout with no enabled element draws neither the match HUD (`drawMatchHud`: front label, shootout rows, round banner) nor the world-anchored marks (debug vectors, name plates with their health bars, knowledge markers, CAPTURE/RETURN flag markers, the grapple no-attach mark), in both renderers where they draw them.
  - `CaptureRun` renders `k_capture_warmup_frames` leading frames that it does not write (ISSUE 26-12-06-01).
  - Timeline hover label clamped in both directions, below the rect when there is no room above (ISSUE 26-12-06-02), through a pure placement function.
  - `applyCaptureHud` refuses a path that is not a regular file with its documented "cannot read" message (ISSUE 26-11-30-05).
  - The browser HUD editor's dictionary lists `queue`.
- Out:
  - The carried flag's white patch: `PLAN-flag-patch-faint-glow.md`.
  - A crop in `clip_edit`; a separate switch for name plates in a non-empty layout (developer chose the empty-layout rule).
  - Moving the slice-wars front label or the shootout rows into elements: they stay in the strip.

## Current state

- `src/unbound/render/hud_common.cpp:452-492` `drawMatchStrip`: top-centre ImGui window "Match" at (`width/2`, `k_match_hud_top_px` = 72, `render/view_tuning.hpp:139`), pivot (0.5, 0), `AlwaysAutoResize`, `k_hud_panel_bg_alpha`; draws the front label, then while `match.spectating` "in queue: #<n>" (queue_position > 0) or "spectating", then "| up next:" and `up_next_name` (SameLine), then the shootout rows. `matchStripHasContent` (`hud_common.hpp:88`) counts `match.spectating`. `drawMatchHud` (line 500) returns on `!match.show`, draws the strip when it has content, then the banner (foreground draw list). Called from `renderer3d_impl.cpp:751` and `renderer2d_impl.cpp:276`. Carries `// ISSUE 26-12-06-01` and `// ISSUE 26-12-06-03`.
- `src/unbound/render/renderer3d_impl.cpp:609-686`: the world-anchored marks, drawn into the background draw list before `drawHudLayout`, gated `!hud.modal_open && playing` (debug vectors additionally `s.ego_has_body && s.debug_overlay`): `drawNameplate3d` (name and vitals), `drawKnowledgeMarker3d`, `drawFlagMarker3d` (CAPTURE/RETURN with brackets, from `ui::flagHighlights` when `s.show_flag_markers`), `drawGrappleNoAttachMark3d`. `renderer2d_impl.cpp` draws none of these marks (grep: only `drawMatchHud`).
- `HudState::layout` (`render/view_state.hpp:292`, target `//src/unbound/render:api`, 239 dependents): the active layout, spectator layout while watching or in a replay; nullptr draws no HUD layout.
- `src/unbound/render/hud_layout.hpp` (`//src/unbound/render:hud_layout`, 260 dependents): `enum class HudElementType` (last value `k_voice_timers`), `struct HudLayout{elements, errors}`, `hasEnabledCrosshair(layout)`; parse words in `hud_layout.cpp:~200` (`"voice_timers"`), required-size list and serializer in the same file. Element visibility per type in `render/hud.cpp:~2510-2545`, dispatch in `hud.cpp:~2850-2895` (`k_score` visible when `(gameplay_hud || (world_hud && spectator_layout)) && match != nullptr && match->show`).
- Shipped spectator layouts: `configs/default.hud.cfg`, `tumi.hud.cfg`, `tester.hud.cfg` use `spectator_element_1..13` (score at `anchor=top offset=0,12 size=520,40`; health/shield/energy bars at `offset=±140/0,76 size=100,10`); `spectator_element_14` is empty. The schema defaults are the `std::string spectator_element_N` members of `GameConfig` (`config/game_config.hpp:721-749`, `//src/unbound/config:config`, 116 dependents); `config/default_config_files_test` pins `default.hud.cfg` against them. `video.hud.cfg` (score, announce, eventlog), `pov.hud.cfg` (15 elements, no strip) and `no.hud.cfg` (all empty) are the capture presets (`app/replay_capture.hpp`, `capture_hud_presets_test.cc`).
- HUD editor: `src/unbound/serve/config_page/config_page.html` has one `<tr id="hud-type-<word>">` row per type (line ~298 `player_list`, ~303 `voice_timers`) and the `size=` required list (line ~310); `serve/hud_dictionary_test.cc:89-92` lists every type word.
- ImGui 1.92.8 (`imgui.h:32`): `imgui.cpp:7648-7650` "Hide new windows for one frame until they calculate their size": a window created without an API-set size on both axes has `HiddenFramesCannotSkipItems = 1` on its first frame. Every HUD window that first appears on capture frame 0 is therefore missing from frame 0.
- `src/unbound/app/capture_run.hpp`: `CaptureRun::beginFrame` publishes frame f's views via `ReplayCaptureFeed::showAt(recordingNs(f), ...)` and, for f > 0, renders the audio of f-1; `endFrame` writes `captureFramePath(dir, f)`, after the last frame `audio.wav`. `main.cpp:1388-1390` and `2356-2367` call them once per loop iteration. `ReplayCaptureFeed::showAt` (`session/replay_capture_feed.hpp:44-76`): a later call publishes the grid points in (last, G(q)] and "nothing when G(q) == last", and returns the fraction; calling it again with the same recording time publishes nothing and pushes no sound.
- `src/unbound/app/replay_capture.cpp:182-196` `applyCaptureHud`: opens with `std::ifstream`, reads with `text << file.rdbuf()`, checks `file.bad()`; a directory opens on Linux, the read sets failbit on `text`, so an empty text parses to the default HUD (ISSUE 26-11-30-05, reasoned). `loadTrackFile` in the same file already guards with `std::filesystem::is_regular_file(path, ec)` (line 202).
- `src/unbound/render/hud.cpp:2385-2393` `drawTimelineMarkers`: hovered label at `x = clamp(marker_x - w/2, 0, max(0, display_w - w))`, `y = rect.y - 4 - h`, no vertical clamp; `hud.hpp:~159` says "clamped inside the display". `timelineLayout` lives in `render/spectator_hud_geometry.hpp:98` (`//src/unbound/render:spectator_hud_geometry`, 28 dependents).

## Design

- `queue` element (`HudElementType::k_queue`, appended after `k_voice_timers` so every existing value keeps its number; type word `queue`; `size=` required; generic tokens as `player_list`: `bg`, `border`, `color`, `font`, `enabled`, `anchor`, `pivot`, `offset`, `name`, `group`). Visible when `hud_state.match != nullptr && hud_state.match->show && hud_state.match->spectating`. Draws a backdrop (`drawSpectatorBackdrop` with the element's `bg` and `border`, as `player_list` does) and one line centred in its rect: "in queue: #<queue_position>" when `queue_position > 0`, else "spectating"; then, when `up_next_name` is non-empty, " | up next: <up_next_name>"; in `color` (default white), font `font` (default the HUD font), clipped to the rect.
- Shipped placement: `type=queue name=queue anchor=top offset=0,72 size=320,28 bg=#00000070` as `spectator_element_14` in the schema default, `default.hud.cfg`, `tumi.hud.cfg` and `tester.hud.cfg` (top 72 = `k_match_hud_top_px`, where the strip drew it; 320x28 covers "in queue: #12 | up next: <16-char name>" at the default font; `#00000070` is the strip's panel alpha look). Engineering choice; the art critic reviews it.
- Strip: `drawMatchStrip` drops the spectator branch; `matchStripHasContent` drops `match.spectating`.
- Clean picture: `render::hasEnabledElement(layout)` (new, `hud_layout.hpp`). In `renderer3d_impl.cpp` `bool const clean_picture = hud.layout != nullptr && !render::hasEnabledElement(*hud.layout);` gates the whole world-anchored marks block and the `drawMatchHud` call; `renderer2d_impl.cpp` gates its `drawMatchHud` call the same way. A null layout keeps today's behaviour (tools that pass none are unchanged).
- Capture warm-up: `CaptureRun` gains `k_capture_warmup_frames = 2` (engineering: ImGui hides a new window for one frame; the issue saw the strip "from frame 1 or 2 on", so two frames cover a window that first appears one frame late). The first two `beginFrame` calls show `recordingNs(0)` and return `CaptureFrame{index = 0, now_ns = captureVideoNs(0, fps), epoch_now_ns = base + that, sub_tick, warmup = true}`; their `endFrame` writes nothing, renders no audio and checks nothing, and returns true. Frame 0 is the third `beginFrame`. Because `showAt` at an unchanged recording time publishes nothing, the warm-ups add no sound and do not shift any one-shot. `main.cpp` is unchanged (the loop already pairs `beginFrame`/`endFrame`). `frameCount()`, `summary()` and `audio.wav` are unchanged.
- Timeline label: `render::timelineLabelOrigin(marker_x, label_w, label_h, rect, display_w, display_h)` in `spectator_hud_geometry.hpp`; `drawTimelineMarkers` uses it.
- `applyCaptureHud`: before opening, `std::filesystem::is_regular_file(path, ec)` false (a directory, a missing path, an error) returns "--capture-hud: cannot read <path>"; and the read's success is checked on `text` as well.
- HUD editor: a `hud-type-queue` row ("the spectator queue line: queue place or spectating, and who is up next", required `size`, layout "spectator"), `queue` added to the `size=` required list; `bg`/`border`/`color`/`font` key rows list `queue` where they list `player_list`.
- Dependencies: none new.

### Public API sketch

```cpp
// src/unbound/render/hud_layout.hpp
enum class HudElementType : std::uint8_t {
    // ... unchanged ...
    k_voice_timers,
    k_queue,  ///< the spectator queue line (drawQueueElement; HudState::match)
};

/// \brief Whether `layout` holds at least one element with `enabled`. Pure.
/// \detail A layout whose every element is disabled, or that has no element (every line empty,
///   as `configs/no.hud.cfg`), is false: the renderers then draw a clean picture (no match HUD and
///   no world-anchored marks, see HudState::layout).
[[nodiscard]] bool hasEnabledElement(HudLayout const& layout);
```

`parseHudElement`'s Doxygen gains: "`type=queue` requires `size`; it accepts the generic tokens and `bg`, `border`, `color`, `font`; any other key is the usual unknown-key error." The serializer writes `type=queue` and round-trips like `player_list`.

`HudState::layout` (`view_state.hpp`) Doxygen gains: "A non-null layout with no enabled element (`hasEnabledElement` false) is a clean picture: neither renderer draws the match HUD (`drawMatchHud`) or the world-anchored marks (debug vectors, name plates and their vitals, knowledge markers, flag markers, the grapple no-attach mark). nullptr keeps them."

`hud.hpp` `drawHudLayout` Doxygen gains a `queue` bullet: "`queue` requires `hud_state.match != nullptr && match->show && match->spectating`: a backdrop (bg, border) and one centred line, "in queue: #<queue_position>" when queue_position > 0 else "spectating", followed by " | up next: <up_next_name>" when that is non-empty." The timeline bullet's "clamped inside the display" becomes "placed by `render::timelineLabelOrigin`".

`hud_common.hpp`: `matchStripHasContent` reads "a slice-wars front label or the shootout next-round rows"; `drawMatchHud`'s brief drops "a spectator's queue strip under it".

```cpp
// src/unbound/render/spectator_hud_geometry.hpp

/// \brief The top-left corner of the timeline's hovered-marker label of size `label_w` x
///   `label_h`, for a marker at `marker_x` over the timeline element `rect`, in a `display_w` x
///   `display_h` display.
/// \detail x = clamp(marker_x - label_w / 2, 0, max(0, display_w - label_w)). y = rect.y -
///   k_timeline_label_gap_px - label_h when that is >= 0 (above the rect); else rect.y + rect.h +
///   k_timeline_label_gap_px (below it), then clamped to [0, max(0, display_h - label_h)]. So the
///   label is inside the display whenever it fits (label_w <= display_w, label_h <= display_h),
///   and starts at 0 on an axis where it does not. k_timeline_label_gap_px = 4 (today's gap).
///   Pure.
[[nodiscard]] HudPoint timelineLabelOrigin(float marker_x, float label_w, float label_h,
                                           HudRect const& rect, float display_w,
                                           float display_h);
inline constexpr float k_timeline_label_gap_px = 4.0f;
```

```cpp
// src/unbound/app/capture_run.hpp

/// \brief Leading frames a capture renders but does not write, so every HUD window ImGui hides on
///   its first frame is on frame 0.
inline constexpr int k_capture_warmup_frames = 2;

struct CaptureFrame {
    // ... unchanged ...
    bool warmup = false;  ///< one of the k_capture_warmup_frames leading frames: not written
};
```

`CaptureRun::beginFrame` Doxygen, new first sentence: "The first k_capture_warmup_frames calls are warm-ups: each runs feed.showAt(recordingNs(0), views, sounds, scenes), renders no audio and returns {0, captureVideoNs(0, fps), base + that, showAt's fraction, warmup = true}. Later calls start frame f (the number of non-warm-up endFrame calls so far) as today, with warmup = false." `endFrame` Doxygen: "For a warm-up frame it writes nothing, renders no audio, reads nothing from `shot` and returns true; done() stays false." Precondition text unchanged.

`applyCaptureHud` Doxygen: "Returns "--capture-hud: cannot read <path>" when <path> is not a regular file (missing, a directory, a filesystem error) or cannot be read, ..." (rest unchanged).

### Blast radius

| Header | Target | Dependents | Edit |
|---|---|---|---|
| `render/hud_layout.hpp` | `//src/unbound/render:hud_layout` | 260 | enum value appended, one declaration: step 1, alone |
| `config/game_config.hpp` | `//src/unbound/config:config` | 116 | one default string: step 2, alone |
| `render/view_state.hpp` | `//src/unbound/render:api` | 239 | Doxygen only (step 4) |
| `render/spectator_hud_geometry.hpp` | `//src/unbound/render:spectator_hud_geometry` | 28 | one declaration and a constant |
| `render/hud_common.hpp` | `//src/unbound/render:hud_common` | 20 | Doxygen only |
| `app/capture_run.hpp` | `//src/unbound/app:capture_run` | 9 | constant, field, Doxygen |
| `app/replay_capture.hpp` | `//src/unbound/app:replay_capture` | 13 | Doxygen only |

Size: 15 changed files (`hud_layout.{hpp,cpp}`, `hud.{hpp,cpp}`, `hud_common.{hpp,cpp}`, `spectator_hud_geometry.{hpp,cpp}`, `view_state.hpp`, `renderer3d_impl.cpp`, `renderer2d_impl.cpp`, `game_config.hpp`, `capture_run.{hpp,cpp}`, `replay_capture.{hpp,cpp}`, `config_page.html`, three `.hud.cfg`), modules render, config, app, serve and the config data. This is above the dozen-file guide; it stays one plan because the developer asked for one plan per cluster and every file outside render is a one-line or Doxygen edit; the two wide headers are API-stable steps of their own. About 90 coder turns.

### Derived data

- `configs/default.hud.cfg` must equal the schema default (`default_config_files_test`): both change together in step 2.
- Shipped HUD sets: `tumi.hud.cfg`, `tester.hud.cfg` gain `spectator_element_14`; `video`, `pov`, `no` unchanged (checked: `capture_hud_presets_test.cc` pins the presets; it must still pass unchanged).
- No wire, snapshot, replay, kernel or map change. Existing advent captures are not re-rendered by this plan.

## Acceptance criteria

- `parseHudElement("type=queue name=q anchor=top offset=0,72 size=320,28")` succeeds with `type == k_queue`; without `size` it fails with the required-size error; serialize/parse round-trips (hud_layout test).
- `hasEnabledElement` is false for an empty layout and for one whose every element has `enabled=0`, true with one enabled element.
- With the default spectator layout a spectating `MatchHudView` draws the queue line through the `queue` element; with `video.hud.cfg`, `pov.hud.cfg` or `no.hud.cfg` no frame of a replay capture shows "spectating" or "up next" (capture of `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay`, first 2 s, each preset; the reviewer reads the frames listed in the coder's commit message).
- With `--capture-hud no` the same capture shows no name plate, no health bar, no CAPTURE/RETURN tag and no match strip or banner (frames of a stretch with a flag carrier on screen: `generated/advent/02/dangerous_crossing_t2.ubreplay` 63450 to 64400 ms with the advent track's camera).
- `matchStripHasContent` is false for a view that is only spectating; the strip window is not drawn for it.
- A capture's `frame_000000.png` shows every HUD window `frame_000001.png` shows, for `--capture-hud video` at 1280x720 and 1920x1080 (the score bar and event log are on both); the number of PNGs equals `frameCount()` and `audio.wav` has `captureSampleIndex(frameCount(), fps)` frames (capture_run test and the capture above).
- `timelineLabelOrigin` keeps the label inside the display for a rect at the top of the screen (y = 0), at the bottom and at both side edges (geometry test).
- `applyCaptureHud` with `<set>.hud.cfg` a directory returns "--capture-hud: cannot read <path>" and leaves `*config` unchanged (replay_capture test).
- `serve/hud_dictionary_test` passes with `queue` in its type list.
- Issue files 26-12-06-01, 26-12-06-02, 26-12-06-03 and 26-11-30-05 are deleted with every link (`grep -rn "ISSUE 26-12-06-0[123]\|ISSUE 26-11-30-05" src` empty).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`hasEnabledElement`: empty layout; layout of only disabled elements; one enabled among disabled; errors-only layout (false).

`parseHudElement` / serializer for `queue`: minimal valid line; missing `size` (error); `bg`, `border`, `color`, `font` accepted; an unknown key (e.g. `team=1`) refused with the unknown-key error; round trip of a line with every accepted key.

`drawHudLayout` visibility (through the existing visibility helper the hud tests use, if public; else through the shell's `buildHudState` path that the scene viewer uses): `queue` hidden when `match == nullptr`, when `!match->show`, when `!match->spectating`; visible otherwise. The text (when the test can read it): "spectating" with queue_position 0; "in queue: #3" with 3; " | up next: tumi" appended with up_next_name "tumi".

`matchStripHasContent`: spectating only → false; front label → true; shootout rows → true.

`timelineLabelOrigin`: room above (label above, y = rect.y - 4 - h); rect at y = 0 (label below, y = rect.y + rect.h + 4); rect at the bottom with room above (above); label wider than the display (x = 0); marker at x = 0 and at x = display_w (clamped inside); a label taller than the display (y = 0). Float bounds one pixel inside and outside the edges.

`CaptureRun` (`app/capture_run_test.cc` fixture): the first `k_capture_warmup_frames` begin/end pairs return `warmup == true`, `index == 0`, write no file (directory still empty) and `done()` is false; the next pair writes `frame_000000.png`; after all frames the directory holds `frameCount()` PNGs plus `audio.wav` of `captureSampleIndex(frameCount(), fps)` frames; a null `shot` on a warm-up frame is accepted; a null `shot` on frame 0 still fails with "capture: frame 0 has no screenshot". The sounds pushed during the warm-ups and frame 0 together equal those pushed by frame 0 without warm-ups (none: the first publish pushes no sounds).

`applyCaptureHud`: a directory at `<config_dir>/<set>.hud.cfg` → "--capture-hud: cannot read <path>", config unchanged; a missing file → same message (today's class, keep); a valid file → nullopt (keep).

Smoke: `capture_run_slowmo_smoke_test` (existing) keeps passing; extend it (or the capture presets test) so a capture with the `no` set is asserted to have written exactly `frameCount()` frames.

Do not test: the 320x28 size, the offset 72, the warm-up count's value (use the constant), pixel colours of the strip.

## Playtest steps

`P-REP-35` (next free REP id):
1. `./play --replay replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` (default HUD). Correct: "spectating | up next: <name>" in its box under the score, where it was. Wrong: missing. Check at 1280x720 and 1920x1080: the box does not overlap the score bar.
2. Configure page, HUD tab: the `queue` element appears in the spectator layout list; disabling it removes the line in the running replay within a second (hot reload).
3. `./play --replay <same> --capture $TMPDIR/cap --capture-from 500000 --capture-to 502000 --capture-hud no`: open `frame_000000.png` and a later frame: no text, tag, plate, bar or box anywhere. With `--capture-hud video`: score bar and event log on frame 0 already; no queue line.

## Sequencing

1. `render/hud_layout.hpp`: append `k_queue`, declare `hasEnabledElement`; `hud_layout.cpp`: type word, required size, serializer, `hasEnabledElement`. `hud.cpp`: add `k_queue` to every exhaustive `switch` over the type as "not visible / draws nothing" so the tree stays green. One commit (the 260-target rebuild happens once).
2. `config/game_config.hpp` default `spectator_element_14`; `configs/default.hud.cfg`, `tumi.hud.cfg`, `tester.hud.cfg` line 14. One commit.
3. `render/hud.cpp`, `hud.hpp`: the `queue` visibility and draw; `hud_common.{hpp,cpp}`: strip without the spectator branch.
4. `view_state.hpp` Doxygen; `renderer3d_impl.cpp` and `renderer2d_impl.cpp` clean-picture gate.
5. `spectator_hud_geometry.{hpp,cpp}` `timelineLabelOrigin`; `hud.cpp` `drawTimelineMarkers` uses it; `hud.hpp` timeline text.
6. `app/capture_run.{hpp,cpp}` warm-up frames.
7. `app/replay_capture.{hpp,cpp}` regular-file check.
8. `serve/config_page/config_page.html` dictionary rows.
9. Issue files deleted, links removed.

Steps 6-8 are independent of 3-5 and of each other. Disjoint from `PLAN-flag-patch-faint-glow.md` except `renderer3d_impl.cpp` (different functions: the world-marks block here, the flag draw there); the orchestrator merges the second one on top.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source (72 = `k_match_hud_top_px`, gap 4 = today's, warm-up 2 = ImGui 1 frame + the issue's "frame 1 or 2", size 320x28 stated as an engineering choice).
- [x] Every "Current state" claim and the ImGui behaviour are cited from code read for this plan (imgui 1.92.8, `imgui.cpp:7648`).
- [x] No geometric premise needing a probe; derived data listed.
- [x] P-REP-35 free; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the two wide headers are steps of their own; size over a dozen files stated and justified.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
