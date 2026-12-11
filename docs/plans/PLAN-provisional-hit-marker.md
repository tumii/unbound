# PLAN-provisional-hit-marker: a joined client shows a thin white hit marker at its predicted hit, then the confirmed marker on the server's word

Status: ready
Pair: low
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §3 (S8, provisional hit marker: "yes, it is the original design")
Concept sources: guidance/unbound - netcode.csv row "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state"; guidance/unbound - core features.csv row "...competetive play,this implies priority on player-i/o including netcode". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The hit feedback was designed in two stages. First a local "I should hit" sound and marker the moment the client's prediction sees the hit, then the server's sound and marker on its confirm, so the gap between them shows the ping. The sound pair exists on a joined client: the thump `k_hit_local` comes from the prediction, the pling `k_hit_confirmed` or `k_hit_midair` from `k_hit_confirm`. The marker draws only on the confirm, one round trip after the press. After this plan a joined client also draws a thin white X at the predicted hit and today's marker on the confirm. Local play and the listen host, where prediction and confirmation are the same fact, keep exactly today's single marker.

## Scope

- In:
  1. `HitConfirmation` gains a predicted stage (`predicted_available`, `predicted_at_ns`) next to today's confirmed stage (`available`, `hit_at_ns`, `blocked`). Each stage keeps its own time, so both can show at once.
  2. `SessionViewBuilder::setPredictedHit(at_ns)` and `SessionViewBuilder::setConfirmedHit(at_ns, blocked)`, each setting one stage and keeping the other.
  3. The joined client publishes the predicted stage on each predicted step with `PredictedTick::local_hit`, at the time its `k_hit_local` cue carries, and the confirmed stage (blocked false) on each `k_hit_confirm`.
  4. `render::hitMarkersShown(hit, now_ns)`: which stages draw, each for `k_hitmarker_duration_ns` after its own time.
  5. `render::drawPredictedHitMarker(x, y)`: the hit marker's X, thin and white. Both backends draw it at the aim point under the confirmed marker; `FrameScene::show_predicted_hit_marker` carries it.
  6. `main.cpp` fills both FrameScene flags from `hitMarkersShown`.
  7. Docs: the HitConfirmation doc and the runClientThread hit-marker paragraph describe both stages.
- Out (non-goals and follow-ups):
  - A predicted blocked marker. `PredictedTick::local_blocked_hit` (added by `PLAN-own-shot-feedback`) keeps its sound only; the confirmed stage's `blocked` colour stays as today, set only by the authoritative paths.
  - Any change to the hit sounds, to `publishHitConfirmation` or to the authoritative paths (`host_session.cpp`, `local_session.cpp`).
  - Withdrawing a predicted marker the server does not confirm: it ages out like any marker (the accepted false marker of report S8).
  - Matching a confirm to the predicted hit it belongs to: the two stages are independent.
  - Any wire, kernel or config change; any new sound.

## Current state

- `src/unbound/render/session_types.hpp:169-183` `HitConfirmation { bool available; std::int64_t hit_at_ns; bool blocked; }`. Its doc says the authoritative paths publish it per tick from WorldStepEvents and a joined client on each `k_hit_confirm` with `blocked` false. Target `//src/unbound/render:api` (with `renderer_api.hpp`), held as `SessionView::hit` (`src/unbound/shell/session_datums.hpp:398`).
- `src/unbound/session/session_view.hpp:75-76` `void setHit(HitConfirmation hit)` ("Replaces SessionView::hit"); `session_view.cpp:134`.
- Authoritative publish: `publishHitConfirmation` (`src/unbound/session/session_sounds.hpp:156-163`, `session_sounds.cpp:172-182`) calls `setHit(HitConfirmation{true, now_ns, false})` for a confirmed hit and `{true, now_ns, true}` for a blocked-only tick. Callers: `host_session.cpp:483`, `local_session.cpp:749`. The same paths play `k_hit_local` and the confirmation sound together (`authoritativeHitSounds`, `src/unbound/session/sound_feed.hpp:256-264`: "local detection and confirmation are the same fact here").
- Joined client, confirm: `src/unbound/session/client_session.cpp:866-871`, the `k_hit_confirm` case calls `session_view.setHit(HitConfirmation{true, nowNs()})` (`:868`) and pushes `hitConfirmSoundEvent` (`sound_feed.hpp:250-254`).
- Joined client, prediction: `client_session.cpp:1167-1171`, after `client->predict`, `if (predicted.local_hit)` pushes `hitSoundEvent(SoundKind::k_hit_local, nowNs(), ...)` (`sound_feed.hpp:243-248`). No marker. `PredictedTick::local_hit` (`src/unbound/client/game_client.hpp:30-37`, filled at `game_client.cpp:102-107`): the predicted step produced a DamageEvent by the local agent on another agent with amount > 0; reconciliation replays never report.
- runClientThread doc, hit-marker paragraph: `src/unbound/session/client_session.hpp:38-43` ("published as a `SessionViewBuilder::setHit` HitConfirmation on receipt").
- Frame: `src/unbound/app/main.cpp:2367-2371` sets `scene.show_hit_marker = playing && view->hit.available && frame.epoch_now_ns - view->hit.hit_at_ns < k_hitmarker_duration_ns` and `scene.hit_marker_blocked = view->hit.blocked`. `FrameScene` fields: `src/unbound/render/renderer_api.hpp:551-555`.
- HUD: `src/unbound/render/hud_common.hpp:26-34` `hitMarkerColor(bool blocked)` and `drawHitMarker(x, y, color)`; `hud_common.cpp:26-45` draws four diagonal arms from `k_hitmarker_gap_px` to `k_hitmarker_gap_px + k_hitmarker_arm_px` at `k_hitmarker_thickness_px` on the ImGui foreground list. Tuning: `src/unbound/render/hud_overlay_tuning.hpp:28-34` (arm 7 px, gap 4 px, thickness 2 px, colour `IM_COL32(235, 60, 40, 235)`, duration 500 ms). Callers: `renderer3d_impl.cpp:766-774` (side view at the mouse, else the screen centre), `renderer2d_impl.cpp:285-287` (at the mouse).
- `PLAN-own-shot-feedback.md` (ready, lands first) rewrites the predict pass: the k_hit_local cue then carries `step_play_at_ns = pass_now_ns + steps * k_tick_ns` and stays inside `if (predicted.local_hit)` in `client_session.cpp` (its Design 4); its Scope "Out" leaves the marker confirm-only, which this plan follows up.
- STATUS: `docs/status/presentation.md` (HUD and sound) and `docs/status/combat.md:12` (the blocked marker on local play and listen host only). No `docs/issues/` file covers the marker.

## Design

Modules touched: `render` (`session_types.hpp`, `renderer_api.hpp`, `hud_overlay_tuning.hpp`, `hud_common.hpp/.cpp`, `renderer3d_impl.cpp`, `renderer2d_impl.cpp`), `session` (`session_view.hpp/.cpp`, `client_session.cpp`, `client_session.hpp`), `app` (`main.cpp`). No new dependency edge: `hud_common` already depends on `:api` (which holds `session_types.hpp`), and `main.cpp` already includes `hud_common.hpp`. No threads change: the session thread writes the view, the render thread reads the published copy, as today.

### Data

`HitConfirmation` gains two fields after `blocked`, so every positional initialiser in the tree (`HitConfirmation{true, nowNs()}`, `{true, now_ns, false}`, the tests' `{true, 123, true}`) keeps its meaning.

### Publishing

- `setConfirmedHit(at_ns, blocked)` sets `available = true`, `hit_at_ns = at_ns`, `blocked`, and keeps the predicted stage. `setPredictedHit(at_ns)` sets `predicted_available = true`, `predicted_at_ns = at_ns`, and keeps the confirmed stage. `setHit` stays and still replaces both stages: the authoritative paths and the tests keep using it, and they never set a predicted stage.
- `client_session.cpp`, `k_hit_confirm` case: `session_view.setHit(HitConfirmation{true, nowNs()})` becomes `session_view.setConfirmedHit(nowNs(), false)`. With `setHit` the confirm would erase the predicted stage that is still showing.
- `client_session.cpp`, predict loop: inside `if (predicted.local_hit)`, after the k_hit_local push, `session_view.setPredictedHit(<the play_at of that k_hit_local cue>)`: `step_play_at_ns` once `PLAN-own-shot-feedback` has landed (`nowNs()` on main before it). The thump and the white X then share one time.
- Local play and the listen host are untouched: `publishHitConfirmation` never sets the predicted stage, so `hitMarkersShown(...).predicted` stays false there and only today's marker draws.

### Showing and drawing

- `hitMarkersShown(hit, now_ns)`: `predicted = hit.predicted_available && now_ns - hit.predicted_at_ns < k_hitmarker_duration_ns`, `confirmed = hit.available && now_ns - hit.hit_at_ns < k_hitmarker_duration_ns`. This is today's confirmed rule unchanged, applied to each stage on its own. A stage time ahead of `now_ns` (a later step of a catch-up pass carries up to 30 ms ahead) shows at once, as the confirmed rule does today.
- `main.cpp:2367-2371`: `auto const shown = render::hitMarkersShown(view->hit, frame.epoch_now_ns);` then `scene.show_hit_marker = playing && shown.confirmed;`, `scene.show_predicted_hit_marker = playing && shown.predicted;`, `scene.hit_marker_blocked = view->hit.blocked;`. Update the comment above to name both stages.
- `drawPredictedHitMarker(x, y)` draws drawHitMarker's four arms in `k_hitmarker_predicted_color` at `k_hitmarker_predicted_thickness_px`. Share the arm geometry through a file-local helper in `hud_common.cpp` taking colour and thickness; `drawHitMarker` keeps its signature and output.
- Both backends: at the same point as the confirmed marker (3D: the mouse in side view, else the screen centre; 2D: the mouse), draw `drawPredictedHitMarker` when `show_predicted_hit_marker`, then `drawHitMarker` when `show_hit_marker`. Drawn in that order on the foreground list, the red 2 px X covers the white 1 px X while both show, so the player sees white at the predicted hit and red from the confirm on. When the server does not confirm, the white X stays alone for 500 ms.

What the player sees at 100 ms RTT: white X and thump at the press-tick hit, red X and pling about 100 ms later, red X gone 500 ms after the confirm. A predicted hit the server refuses (a mispredicted remote) shows the white X and plays the thump alone, as the sound already does.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_hitmarker_predicted_thickness_px` | 1.0f | `hud_overlay_tuning.hpp` | developer decision "thin" (half of `k_hitmarker_thickness_px` 2.0f) |
| `k_hitmarker_predicted_color` | `IM_COL32(255, 255, 255, 235)` | `hud_overlay_tuning.hpp` | developer decision "white", at `k_hitmarker_color`'s alpha |
| shown duration per stage | `k_hitmarker_duration_ns` (500 ms) | unchanged | today's marker |
| arms, gap | `k_hitmarker_arm_px`, `k_hitmarker_gap_px` | unchanged | the same X as today's marker |

### Public API sketch

```cpp
// src/unbound/render/session_types.hpp

/// \brief The local player's hit feedback for the render thread's hit-marker overlay, in two
///   stages. The confirmed stage (`available`, `hit_at_ns`, `blocked`): their own shot damaged
///   another agent, or (`blocked`) another agent's raised buckler absorbed it whole. The predicted
///   stage (`predicted_available`, `predicted_at_ns`): a joined client's own prediction saw its
///   shot damage another agent, before the server's word.
/// \detail Times follow nowNs()'s steady_clock convention (session/session_feed.hpp); each
///   `*available` flag distinguishes "never yet" from an honest 0 ns sample, same as NetworkPing.
///   Each stage keeps its own time, so both can show at once (render::hitMarkersShown). The
///   authoritative paths (local play, listen host) publish only the confirmed stage, per tick from
///   WorldStepEvents (publishHitConfirmation, session/session_sounds.hpp): there prediction and
///   confirmation are the same fact. A joined client publishes the predicted stage on each
///   predicted step with PredictedTick::local_hit and the confirmed stage, with `blocked` false,
///   on each k_hit_confirm.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
    /// The confirmation was a blocked hit (`blockedHitFor`): the marker draws in
    /// `render::hitMarkerColor(true)`.
    bool blocked = false;
    /// \brief A predicted hit was published at least once.
    bool predicted_available = false;
    /// \brief When the latest predicted hit was published.
    std::int64_t predicted_at_ns = 0;
};
```

```cpp
// src/unbound/session/session_view.hpp, SessionViewBuilder

/// \brief Replaces `SessionView::hit` whole, both stages.
void setHit(HitConfirmation hit);
/// \brief Sets the confirmed stage of `SessionView::hit`: `available` true, `hit_at_ns` =
///   `at_ns`, `blocked` = `blocked`. The predicted stage keeps its values.
/// \detail A later call replaces the stage's time and colour, whatever `at_ns` (no ordering
///   check).
void setConfirmedHit(std::int64_t at_ns, bool blocked);
/// \brief Sets the predicted stage of `SessionView::hit`: `predicted_available` true,
///   `predicted_at_ns` = `at_ns`. The confirmed stage keeps its values.
/// \detail A later call replaces the stage's time, whatever `at_ns` (no ordering check).
void setPredictedHit(std::int64_t at_ns);
```

```cpp
// src/unbound/render/renderer_api.hpp, FrameScene, before show_hit_marker

    // Predicted-hit marker this frame (a joined client's prediction saw an own hit): the thin
    // white X (render::drawPredictedHitMarker) at the aim point, drawn under the hit marker.
    bool show_predicted_hit_marker = false;
```

```cpp
// src/unbound/render/hud_overlay_tuning.hpp

// Predicted-hit marker: the hit marker's X, thin and white, over the aim point for
// k_hitmarker_duration_ns after a joined client's prediction saw an own hit.
constexpr float k_hitmarker_predicted_thickness_px = 1.0f;
constexpr ImU32 k_hitmarker_predicted_color = IM_COL32(255, 255, 255, 235);
```

```cpp
// src/unbound/render/hud_common.hpp (adds session_types.hpp)

/// \brief Which hit-marker stages draw in one frame.
struct HitMarkersShown {
    /// \brief The predicted stage: the thin white X (drawPredictedHitMarker).
    bool predicted = false;
    /// \brief The confirmed stage: drawHitMarker in hitMarkerColor(hit.blocked).
    bool confirmed = false;
};

/// \brief Which stages of `hit` draw at `now_ns` (nowNs()'s clock).
/// \detail `predicted`: `hit.predicted_available` and `now_ns - hit.predicted_at_ns <
///   k_hitmarker_duration_ns`. `confirmed`: `hit.available` and `now_ns - hit.hit_at_ns <
///   k_hitmarker_duration_ns`. Each stage on its own time: either, both or neither. A stage time
///   after `now_ns` counts as shown. An unavailable stage never shows, whatever its time. Pure.
[[nodiscard]] HitMarkersShown hitMarkersShown(HitConfirmation const& hit, std::int64_t now_ns);

/// \brief Draws the predicted-hit X over the aim point: drawHitMarker's arms
///   (k_hitmarker_gap_px to k_hitmarker_gap_px + k_hitmarker_arm_px) in
///   k_hitmarker_predicted_color at k_hitmarker_predicted_thickness_px.
/// \pre An ImGui frame is open.
void drawPredictedHitMarker(float center_x, float center_y);
```

### Blast radius

- `session_types.hpp` and `renderer_api.hpp` (`//src/unbound/render:api`): 251 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/render:api)' | wc -l`). Two appended struct fields with defaults; step 1, a commit of its own.
- `hud_overlay_tuning.hpp` (`//src/unbound/render:hud_overlay_tuning`): 25. `hud_common.hpp` (`//src/unbound/render:hud_common`): 22.
- `session_view.hpp` (`//src/unbound/session:session_view`): 50.
- `client_session.hpp` (`//src/unbound/session:client_session`): 9, doc only.
- Size: 12 files (`session_types.hpp`, `renderer_api.hpp`, `hud_overlay_tuning.hpp`, `hud_common.hpp`, `hud_common.cpp`, `renderer3d_impl.cpp`, `renderer2d_impl.cpp`, `session_view.hpp`, `session_view.cpp`, `client_session.cpp`, `client_session.hpp`, `main.cpp`), most of them a few lines; modules `render`, `session`, `app`. About 25-35 coder turns.

### Derived data

None. No sim file, no wire message, no snapshot or replay format, no kernel hash: `HitConfirmation` and `FrameScene` are presentation state, never serialized. `bazel test //src/unbound/physics:kernel_identity_test` passes untouched.

## Acceptance criteria

- `HitConfirmation` has `predicted_available` (false) and `predicted_at_ns` (0) after `blocked`, with the Doxygen above; every existing positional initialiser compiles unchanged.
- `SessionViewBuilder` has `setConfirmedHit` and `setPredictedHit` as sketched; each changes only its own stage; `setHit` still replaces both.
- In `client_session.cpp` the `k_hit_confirm` case calls `setConfirmedHit(nowNs(), false)` and no longer `setHit`; inside `if (predicted.local_hit)` the predicted stage is set at the same time value the k_hit_local cue of that step carries.
- `host_session.cpp`, `local_session.cpp`, `session_sounds.*` and `sound_feed.*` are not in the diff.
- `hitMarkersShown` follows its Doxygen; `main.cpp` sets `show_hit_marker` and `show_predicted_hit_marker` from it (and `playing`), and `hit_marker_blocked` from `view->hit.blocked` as today.
- Both backends draw the predicted marker, when shown, at the confirmed marker's point and before it; `drawHitMarker`'s output is unchanged.
- The two new constants live in `hud_overlay_tuning.hpp` with the values above; `k_hitmarker_predicted_color` differs from both `hitMarkerColor(false)` and `hitMarkerColor(true)`.
- The HitConfirmation doc and the runClientThread hit-marker paragraph (`client_session.hpp:38-43`) describe both stages: confirmed on k_hit_confirm through `setConfirmedHit`, predicted on `PredictedTick::local_hit` through `setPredictedHit`.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `SessionViewBuilder` (`src/unbound/session/session_view_test.cc`, reading the published `SessionView::hit`):
  - Before any call: both `available` and `predicted_available` false.
  - `setPredictedHit(t)` after `setHit(HitConfirmation{true, 123, true})`: predicted stage `(true, t)`, confirmed stage still `(true, 123, true)`.
  - `setConfirmedHit(t, false)` after `setPredictedHit(50)`: confirmed `(true, t, false)`, predicted still `(true, 50)`; `setConfirmedHit(t, true)` sets `blocked`.
  - A second call of the same stage with an earlier time stores that time.
  - `setHit` with a value whose predicted stage is unavailable clears a published predicted stage.
- `hitMarkersShown` (`src/unbound/render/hud_common_test.cc`), with D = `k_hitmarker_duration_ns`:
  - Default `HitConfirmation`: neither.
  - Predicted only, at t: shown at t, at t + D - 1; not at t + D. Confirmed only: the same boundaries.
  - Both, predicted at t and confirmed at t + 100 ms: at t + 150 ms both; at t + D + 50 ms confirmed only; at t + D + 100 ms neither.
  - A stage time after `now_ns`: shown.
  - `predicted_available` false with a recent `predicted_at_ns` (and the same for the confirmed stage): not shown.
  - `blocked` does not change which stages show.
- `k_hitmarker_predicted_color` differs from `hitMarkerColor(false)` and `hitMarkerColor(true)` (`hud_common_test.cc`): the stages stay distinguishable.
- Authoritative paths draw one marker (`src/unbound/session/session_sounds_test.cc`): `publishHitConfirmation` with a confirming DamageEvent, and with a blocked-only tick, leaves `predicted_available` false in the published view.
- Smoke (new `src/unbound/app/hit_marker_stages_smoke_test.cc`, `app -> *` allows the deps `//src/unbound/session:session_view` and `//src/unbound/render:hud_common`): a builder driven the way the joined client drives it, with `setPredictedHit(t)` then `setConfirmedHit(t + 100 ms, false)`, gives `hitMarkersShown` on the published view = predicted only at t + 50 ms, both at t + 150 ms, confirmed only at t + D + 50 ms. A builder driven by `publishHitConfirmation` with a confirming event at t gives confirmed only at t + 50 ms (no predicted stage on the authoritative path).
- Do not test: the constant values (thickness, colour channels, duration), the drawing itself (it needs an ImGui frame; the playtest covers it), `client_session.cpp` internals (reviewed against the acceptance criteria), `main.cpp`.

## Playtest steps

- P-HUD-69 Two-stage hit marker on a joiner. Machine A: `./play --host` on a map with open ground. Machine B: `./play --connect <A's IP>`, then on B `sudo tc qdisc add dev <iface> root netem delay 100ms` (200 ms round trip). On B, hit A's player (or a bot) with single disc shots and pistol shots from 20 to 40 m, 20 hits. Then repeat with the netem rule removed (`sudo tc qdisc del dev <iface> root`), and once on A alone as the listen host shooting a bot.
  Correct: on B, the thin white X appears with the thump when the round meets the target, and the red X with the pling clearly later (about 200 ms with netem, almost at once without). A shot the host does not count shows the white X alone, which fades after half a second. On A (listen host) only the red X, exactly as before, never a white one.
  Wrong: on B no white X before the red one; the red X arrives without the white one for a hit B saw land; a white X on the listen host or in local play; the white X drawn over the red one.
  Over-corrected: white X on shots that visibly missed (beyond the rare mispredicted remote); two red markers or a doubled pling for one hit.

## Sequencing

1. `render:api`: `session_types.hpp` (fields and doc) and `renderer_api.hpp` (`show_predicted_hit_marker`). A commit of its own (251 rdeps).
2. `render`: `hud_overlay_tuning.hpp` constants; `hud_common.hpp/.cpp` (`HitMarkersShown`, `hitMarkersShown`, `drawPredictedHitMarker`, the shared arm helper); `renderer3d_impl.cpp` and `renderer2d_impl.cpp` draws.
3. `session`: `session_view.hpp/.cpp` setters.
4. `session`: `client_session.cpp` (`setConfirmedHit` at `k_hit_confirm`, `setPredictedHit` in the `local_hit` block) and the `client_session.hpp` paragraph.
5. `app`: `main.cpp` from `hitMarkersShown`.
6. `tools/run_tests.sh` and the merge-gate scripts.

Steps 2 and 3 are independent after 1; 4 needs 3; 5 needs 2.

Order with the other netcode plans: this plan lands after `PLAN-own-shot-feedback` and does not run in parallel with any plan that edits `src/unbound/session/client_session.cpp` (`net-adaptive-resend`, `own-reconcile`, `correction-blending`). How it composes with own-shot-feedback:
- Predict loop: own-shot-feedback rewrites the pass (conditional consume, `pass_now_ns`, `step_play_at_ns`) and stamps the k_hit_local cue with `step_play_at_ns`, keeping it inside `if (predicted.local_hit)`. This plan adds one call in that block with the same stamp, so the white X and the thump share a time. No line of own-shot-feedback is undone.
- `k_hit_confirm` case: own-shot-feedback does not touch it (it edits the `k_game_events` case); this plan replaces its `setHit` line.
- `client_session.hpp`: own-shot-feedback adds an "Own cues" paragraph to the runClientThread doc; this plan rewrites the separate hit-marker paragraph (`:38-43`). If the "Own cues" paragraph names k_hit_local, the coder may add there "and publishes the predicted hit-marker stage at the same time" instead of repeating it.
- Its Scope "Out" ("the visual hit marker stays confirm-only") is the item this plan delivers; its predicted blocked sound stays sound-only here too.
- `PLAN-own-reconcile` notes that a lean replay can let a later `predict()` report `local_hit` for the same hit again; that replays the thump today and refreshes the white X's time with it. Accepted: no stage is shown longer than 500 ms after its latest report.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (ImGui renders a draw list's primitives in submission order, so the later red X lies over the white one).
- [x] No geometric, manoeuvre or search premise; derived data listed (none).
- [x] Playtest ID free: PLAYTEST.md's highest HUD step is P-HUD-66, and docs/reports/2026-12-10-guided-series.md names P-HUD-67 and -68, so this plan takes P-HUD-69; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (the smoke test's `app -> *` deps are allowed); no include cycle (`hud_common` already depends on `:api`).
- [x] Blast radius filled in; the `render:api` edit is a step of its own; 12 files, 3 modules, at the size limit with small edits.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
