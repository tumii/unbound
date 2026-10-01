# PLAN-respawn-flow: kill-cam cancel gate, respawn on the old spot, followed-player name

Status: ready
High pair: no (shell flow in `main.cpp` plus small pure helpers; no sim, no wire change)
Backlog source: `docs/backlog/housekeeping.md`, "playtest findings 10-01":
- "kill cam can only be canceled after min(1s, time-to-respawn-1s); respawn does default to old position and loadout instead of map menu"
- "spectator/killcam hud: when switching to a player, announce the name prominently (white large font centered between crosshair and score element)"

Concept sources: `csvs/unbound - gameplay.csv` row "spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout" (choosing stays available via K/M/N; this plan only changes the default); `csvs/unbound - core features.csv` row "...being a spectator ""e-sport"",implies good observer/replay support"; `csvs/unbound - spectating.csv` row "general,have tools available (hotkeys for players, places, flags; …)".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-01, this session):
- D1 The respawn default applies to **every death** for which the shell published a held re-spawn at the remembered spot and loadout: after a kill-cam and also without one (fall off the map, own mine, `kill_cam = false`). The spawn screen opens only via K, M or N. It also still opens when no held re-spawn could be published (first join, no remembered spot), and in modes whose flow does not publish one (duel elimination, the tutorial).
- D2 (planner, from the note) Before the gate time **every** cancel of the kill-cam is ignored, the screen keys (Escape, M, N, K, chat) included. Playback, camera, view, look, wheel and HUD interactions keep working. Window-mode keys and the screenshot key are ignored as today.

## Goal

Dying should not dump you on the map menu. You watch your death long enough to read it, then land back on your spot in your loadout with the countdown, ready to go. The spawn screen is one key away when you want another spot or loadout. When the spectator camera (or the kill-cam) switches to a player, that player's name appears big and centred, so a viewer always knows whom they are watching. This serves TARGET's spectator-e-sport line and the gameplay CSV's fast respawn loop.

## Scope

- In:
  1. The kill-cam cannot be left before `min(1 s, respawn_delay - 1 s)` (floored at 0) of wall time on screen.
  2. After a death with a published held re-spawn, every exit from the kill-cam leaves into play on the held body, as does a death without a kill-cam: the kill-cam ending on its own, a skip, the start grace expiring, or no kill-cam possible. Today these open the spawn screen.
  3. A screen key that leaves the kill-cam then does its own job, as in play.
  4. A follow-target name announcement: white, large, horizontally centred, vertically midway between the crosshair (viewport centre) and the bottom edge of the active HUD layout's score element. It is shown for 1.5 s and faded over 0.5 s, on every change of the spectator camera's follow target to an agent: F7, a click pick, the number keys, kill-cam start and replay start.
- Out:
  - Changing the kill-cam's length (2 s lead, 0.5 s tail).
  - A HUD-grammar element for the announcement (it is a fixed rule, not a configurable element). A layout token can follow if wanted.
  - Announcing in the 2D backend's views (spectator cameras are 3D-only, ISSUES "Kill-cam leftovers" (d)).
  - Changing SPAWN NOW, `respawn_delay_s` or the release-on-any-key rule in play.
  - Sounds.

## Current state

- `src/unbound/app/killcam.hpp`/`.cpp` (target `app:killcam`, tests `killcam_test`):
  - `startsKillCam`
  - `classifyKillCamInput(event, bindings, spawn_ready, over_hud_action, over_spawn_button, body_held)` → `KillCamInput` {k_interact, k_skip, k_skip_and_release, k_spawn_now, k_ignore}
  - `requestsSpawnRelease`, `killCamLabel`, `spawnButtonText`, `spawnButtonRect`
- `src/unbound/app/main.cpp` death and kill-cam flow:
  - lambdas `open_spawn_screen` (~1805), `skip_killcam` (~1815, publishes `KillCamRequestKind::k_skip`, then opens the spawn screen), `release_spawn` (~1823), `leave_killcam_for_held_play` (~1835)
  - kill-cam entering/leaving (~3424-3446); on leaving, `killcam_ended_on_its_own && !left_by_shell` opens the spawn screen
  - the death edge (~3563-3580): `held_respawn = had_real_spawn && remembered_spawn && publish_respawn(...)`, `automatic_respawn_in_flight = held_respawn`; with `killcam_possible` a grace `k_killcam_start_grace_ns`, else `open_spawn_screen()`
  - the bodiless fallback (~3615-3625) opens the spawn screen when `!awaiting_respawn` (it does **not** look at `automatic_respawn_in_flight`)
  - the grace expiry (~3626-3630) opens the spawn screen
- Kill-cam view: `SessionView::killcam` (`app/session_view.hpp:40` `KillCamView{active, killer_id, death_time_ns, end_ns, interacted, ends}`).
- Respawn delay a client uses: `SessionInfo::respawn_delay_s` (`render/session_types.hpp:118-126`, "the shared countdown every client's respawn scheduling must use"). `app/session.hpp` `spawnHoldFromDelay(double)` converts it to ns.
- Spectator follow: `ui/spectator_camera.hpp` (`SpectatorFrame::follow_id`). `main.cpp` ~4117-4121 derives `spectate.target_id` from it every frame. Kill-cam start calls `spectator_camera.followInstant(killer)`, and replay start calls `followInstant(viewer)`.
- Kill-cam label drawn by `main.cpp` `drawKillCamLabel` at `k_killcam_label_top_fraction = 0.18` of the height, 1.5× the HUD font, red. The name comes from `name_for(agent_id)` (~4601).
- HUD: `render/view_state.hpp` `HudState` (`layout`, `spectator_layout`, …), `render/hud.hpp` `drawHudLayout`, and `render/hud_layout.hpp` `HudLayout{elements}`, `resolveHudRect(e, vw, vh, cw, ch)`, `HudElementType::k_score`. Default player layout: `hud_element_16 = type=score … anchor=top offset=0,8 size=440,56`. Spectator layout: `spectator_element_1 = type=score … anchor=top offset=0,12 size=520,40` (`configs/default.hud.cfg`).
- ISSUES "Kill-cam leftovers" (a)-(j) and "Fov-sensitivity-and-spawn-key leftovers". PLAYTEST §FI 877-882, §GJ 993 describe today's flow; 877 ("SPAWN NOW appears after 3 s") and 879 ("No kill-cam … spawn screen with the countdown") change with this plan.

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_killcam_skip_cap_ns` | 1 s | backlog "min(1s, …)" | `app/killcam.hpp` |
| `k_killcam_skip_respawn_margin_ns` | 1 s | backlog "time-to-respawn-1s" | `app/killcam.hpp` |
| `k_follow_announce_hold_ns` | 1.5 s | engineering: long enough to read a name, short enough not to cover a fight | `ui/follow_announcement.hpp` |
| `k_follow_announce_fade_ns` | 0.5 s | engineering, matches the kill-cam tail | `ui/follow_announcement.hpp` |
| `k_follow_announce_font_scale` | 2.5 × the HUD font | engineering ("large"; the KILLCAM label is 1.5×) | `render/hud.hpp` |

"Time to respawn" is the session's respawn delay (`SessionInfo::respawn_delay_s` via `spawnHoldFromDelay`), the hold the re-spawned body starts with. The gate is measured in wall time from the first frame the kill-cam is on screen (`killcam_entering`), independent of kill-cam playback speed.

### Kill-cam gate (pure, `app:killcam`)

`killCamSkipDelay(respawn_delay)` gives the time before any cancel is honoured. `classifyKillCamInput` gains a trailing `bool skip_allowed`. While it is false, the verdicts `k_skip`, `k_skip_and_release` and `k_spawn_now` become `k_ignore`. `main.cpp` stores `killcam_shown_at_ns` on `killcam_entering` and passes `now_ns - killcam_shown_at_ns >= toNanos(killCamSkipDelay(spawnHoldFromDelay(session respawn_delay_s)))`.

### Where a death lands (pure helper + `main.cpp`)

New `app/killcam.hpp` function `afterDeathView(bool held_respawn_published)` → `AfterDeathView::k_held_play` | `k_spawn_screen`. `main.cpp` keeps whether the death edge published a held re-spawn (the existing `automatic_respawn_in_flight`, which stays set until the body arrives; add a separate `death_respawn_published` flag if the coder needs it to outlive the arrival). Every site that today calls `open_spawn_screen()` **because of a death** calls a new lambda `land_after_death()` instead. On `k_held_play` it does what `leave_killcam_for_held_play` does minus the release request: `app_mode = k_playing`, grace cleared, no live pick, map edit off. On `k_spawn_screen` it calls `open_spawn_screen()`. The sites are:

- kill-cam leaving with `killcam_ended_on_its_own && !left_by_shell`
- `skip_killcam` (the `k_skip` verdict)
- the death edge without `killcam_possible`
- the grace expiry

The bodiless fallback must not open the spawn screen while a held re-spawn is in flight: guard it with `!automatic_respawn_in_flight` as well as `!awaiting_respawn`.

Screen keys during the kill-cam (after the gate): the kill-cam is left via `land_after_death`, then the key is handled by its normal in-play handler in the same frame:

- Escape opens the menu
- M and N open their screens
- K opens the spawn screen with a fresh held re-spawn (the existing held-body branch)
- chat opens chat

If today's event loop consumes the key in the kill-cam branch, route it on.

### Follow announcement

- `ui/follow_announcement.hpp` is a new target `//src/unbound/ui:follow_announcement`. It is pure and header-only, with no deps beyond `<cstdint>` and `<optional>`. It holds the trigger state and the fade. `main.cpp` keeps a `std::optional<ui::FollowAnnouncement>` and last frame's spectate target, and updates them each frame right after `spectate` is derived (~4121) and after the kill-cam's `followInstant`.
- `HudState` gains `std::optional<render::FollowAnnouncementView> follow_announcement`, a struct `{std::string name; float alpha;}` in `view_state.hpp`. `app` fills it with `name_for(agent_id)` (the roster name the KILLCAM label uses) and `followAnnouncementAlpha(now_ns - started_ns)`. It is empty when there is no announcement or the alpha is 0.
- `render/hud_layout.hpp` gains `followAnnouncementCentreY`.
- `drawHudLayout` draws the announcement last, on top of every element, whenever `follow_announcement` is set: centred horizontally on the viewport, its text's vertical centre at `followAnnouncementCentreY(*layout, w, h)` (layout null → `h / 4`), at `k_follow_announce_font_scale` × the HUD font, white at `alpha`, with the 1 px black halo the `announce` element uses. No other gate (gameplay or spectator) applies.

### Dependency edges

`app` → `ui:follow_announcement` (app already depends on ui). `render:hud` gains nothing new (`hud_layout` is already a dep). No new package edge.

### Public API sketch

```cpp
// src/unbound/app/killcam.hpp
/// \brief The cap on the kill-cam's no-cancel time (developer playtest 2026-10-01).
inline constexpr NanosecondI64 k_killcam_skip_cap_ns = 1'000'000'000 * ns;
/// \brief How long before the respawn the kill-cam must already be cancellable.
inline constexpr NanosecondI64 k_killcam_skip_respawn_margin_ns = 1'000'000'000 * ns;

/// \brief How long a kill-cam must be on screen before any input may leave it:
///   `clamp(respawn_delay - k_killcam_skip_respawn_margin_ns, 0, k_killcam_skip_cap_ns)`, i.e.
///   `min(1 s, respawn_delay - 1 s)` floored at 0.
/// \detail Examples of the classes: 3 s -> 1 s; 1.5 s -> 0.5 s; 1 s, 0.4 s and 0 -> 0. Pure.
/// \pre `respawn_delay >= 0`.
[[nodiscard]] NanosecondI64 killCamSkipDelay(NanosecondI64 respawn_delay);

/// \brief (existing contract, extended) ... `skip_allowed`: whether the kill-cam has been on
///   screen for `killCamSkipDelay`. When false, a verdict the rules above would make `k_skip`,
///   `k_skip_and_release` or `k_spawn_now` is `k_ignore` instead; `k_interact` and `k_ignore` are
///   unchanged. When true, the result is exactly the rules above. Pure.
[[nodiscard]] KillCamInput classifyKillCamInput(KillCamInputEvent const& event,
                                                KillCamBindings const& bindings, bool spawn_ready,
                                                bool over_hud_action, bool over_spawn_button,
                                                bool body_held, bool skip_allowed);

/// \brief Where the shell goes after a death leaves the kill-cam (or when no kill-cam runs).
enum class AfterDeathView : std::uint8_t {
    k_held_play,     ///< play on the held re-spawn at the remembered spot and loadout
    k_spawn_screen,  ///< the spawn screen (map and loadout pick)
};

/// \brief `k_held_play` when the death published a held re-spawn at the remembered spot,
///   `k_spawn_screen` otherwise (developer playtest 2026-10-01: "respawn does default to old
///   position and loadout instead of map menu"). Pure.
[[nodiscard]] AfterDeathView afterDeathView(bool held_respawn_published);

// src/unbound/ui/follow_announcement.hpp
/// \brief How long the followed player's name stays fully opaque, and how long it then fades.
inline constexpr std::int64_t k_follow_announce_hold_ns = 1'500'000'000;
inline constexpr std::int64_t k_follow_announce_fade_ns = 500'000'000;

/// \brief A running name announcement: whom and since when (shell wall-clock ns).
struct FollowAnnouncement {
    std::uint64_t agent_id = 0;
    std::int64_t started_ns = 0;
};

/// \brief This frame's announcement from last frame's (`current`), last frame's follow target
///   (`previous_target`) and this frame's (`target`; nullopt = not following an agent).
/// \detail In order: `target` empty -> nullopt; `target != previous_target` (including from
///   nullopt) -> `{*target, now_ns}`; `current` set and `now_ns - current->started_ns <
///   k_follow_announce_hold_ns + k_follow_announce_fade_ns` -> `current`; else nullopt. So a
///   switch restarts the announcement for the new target, staying on one target lets it expire,
///   and leaving the follow ends it at once. Pure.
[[nodiscard]] std::optional<FollowAnnouncement> nextFollowAnnouncement(
    std::optional<FollowAnnouncement> const& current, std::optional<std::uint64_t> previous_target,
    std::optional<std::uint64_t> target, std::int64_t now_ns);

/// \brief The announcement's opacity at `age_ns` after it started: 1 for `0 <= age <
///   k_follow_announce_hold_ns`, falling linearly to 0 at `hold + fade`, 0 from there on and for a
///   negative age. Pure.
[[nodiscard]] float followAnnouncementAlpha(std::int64_t age_ns);

// src/unbound/render/view_state.hpp
/// \brief The followed player's name announcement as the HUD draws it.
struct FollowAnnouncementView {
    std::string name;
    float alpha = 0.0f;
};
// HudState gains:
/// \brief The name announcement to draw this frame (drawHudLayout), or empty.
std::optional<FollowAnnouncementView> follow_announcement;

// src/unbound/render/hud_layout.hpp
/// \brief The vertical centre (px from the top) of the followed-player name on a
///   `viewport_w` x `viewport_h` viewport: midway between the crosshair (the viewport centre,
///   `viewport_h / 2`) and `b`, the bottom edge (`y + h`) of the first enabled `k_score`
///   element of `layout` resolved with `resolveHudRect(e, viewport_w, viewport_h, 0, 0)`; `b = 0`
///   (the top edge) when `layout` has no enabled score element. Result `(viewport_h / 2 + b) / 2`.
///   Pure.
/// \pre `viewport_w > 0 && viewport_h > 0`.
[[nodiscard]] float followAnnouncementCentreY(HudLayout const& layout, float viewport_w,
                                              float viewport_h);

// src/unbound/render/hud.hpp -- drawHudLayout's contract gains:
///   Last, when `hud_state.follow_announcement` is set with alpha > 0: its `name`, centred
///   horizontally on the viewport, vertically centred at `followAnnouncementCentreY(*layout, w,
///   h)` (`h / 4` without a layout), `k_follow_announce_font_scale` times the HUD font, white
///   at that alpha with a 1 px black halo; no element gate applies to it.
inline constexpr float k_follow_announce_font_scale = 2.5f;
```

## Acceptance criteria

1. With `respawn_delay_s` 3 (default), 1.5, 1 and 0: no input leaves the kill-cam before 1 s, 0.5 s, 0 s and 0 s of it being on screen respectively. Inputs after that leave it as today. Playback, camera, view, look and wheel inputs work throughout.
2. A kill-cam that ends on its own, or is skipped, after a death that published a held re-spawn lands in play on the held body at the remembered spot with the remembered loadout, with the "spawning in …" / SPAWN NOW countdown. Never on the spawn screen.
3. A death without a kill-cam (fall, own mine, `kill_cam = false`, no killer in the rewind buffer) with a published held re-spawn lands in play on the held body likewise. The grace expiry does the same. The spawn screen never flashes for a frame in between (bodiless fallback guarded).
4. A death without a published held re-spawn still opens the spawn screen: first life never spawned, no remembered spot, duel elimination, and the tutorial's own flow.
5. After the gate, Escape during the kill-cam opens the menu over play, M the map/spawn screen, N the loadout screen, and K the spawn screen with a fresh held re-spawn. Each one press.
6. On every change of the spectator follow target to an agent, the target's roster name appears in white at 2.5× HUD font, horizontally centred, with its vertical centre midway between the viewport centre and the active layout's score bottom. This covers F7, click pick, number keys, kill-cam start (the killer) and replay start (the recorded viewer). It is fully opaque for 1.5 s and gone 2 s after the switch, and switching again restarts it.
7. At 1280x720 and 1920x1080, with the default player and spectator layouts, the announcement overlaps neither the score element nor the KILLCAM label nor the crosshair. The scene viewer cannot show a kill-cam or a follow switch, so the coder checks this in game with the screenshot key (`bind_screenshot`). That means four pictures: kill-cam and F8-watch at each resolution, handed over with the branch.
8. Leaving the follow (free fly, back to play) removes the announcement at once.
9. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `killCamSkipDelay`: classes respawn_delay ≥ 2 s → the cap; 1 s < d < 2 s → d − 1 s; d ≤ 1 s → 0. Boundaries: exactly 2 s, exactly 1 s, 0. Assert via the named constants, not literals (e.g. `killCamSkipDelay(k_killcam_skip_cap_ns + k_killcam_skip_respawn_margin_ns + 5 s) == k_killcam_skip_cap_ns`). Negative input is a precondition violation; leave it untested.
- `classifyKillCamInput` with `skip_allowed = false`: for each event class whose `skip_allowed = true` verdict is `k_skip`, `k_skip_and_release` or `k_spawn_now`, the result is `k_ignore`. Events that classify `k_interact` (playback key, camera key, wheel, right press, left press over a HUD action) stay `k_interact`. Ignored ones stay ignored. With `skip_allowed = true` every existing test still holds (update the call sites with `true`).
- `afterDeathView`: true → `k_held_play`, false → `k_spawn_screen`.
- `nextFollowAnnouncement`:
  - target nullopt → nullopt, whatever `current`
  - a new target from nullopt → started now
  - target changed A→B → `{B, now}`
  - same target within hold + fade → unchanged `current`
  - same target at exactly hold + fade → nullopt
  - same target with `current` empty (an expired one) → stays empty (no re-announce without a switch)
- `followAnnouncementAlpha`: negative → 0; 0 → 1; just below hold → 1; hold + fade/2 → 0.5; hold + fade and beyond → 0.
- `followAnnouncementCentreY`:
  - a layout with one enabled top-anchored score element → `(h/2 + bottom)/2` with bottom from `resolveHudRect`
  - a disabled score element only → `h/4`
  - two score elements → the first enabled one decides
  - the default player layout (parse `defaultHudLines()`) at 1280x720 and 1920x1080 gives a centre strictly between the score bottom and `h/2`. The spectator default lives in `config` (`GameConfig::spectator_element_1`), which `render` tests may not depend on, so criterion 7 covers it by screenshot instead.
- Smoke: `killcam_smoke_test` (network level) gains a case. A kill-cam started on a host feeds `classifyKillCamInput` a skip key at t < `killCamSkipDelay` (ignored) and at t ≥ it (skips); the death published a held re-spawn, and `afterDeathView(true)` is `k_held_play`. The `main.cpp` wiring itself is untested (as today); say so in the commit.
- Do not test: font sizes, colours, the halo, pixel positions beyond `followAnnouncementCentreY`, the hold and fade literals (use the constants).

## Playtest steps

Settings: host with bots, `render_mode = 3d`, `kill_cam = true`, `respawn_delay_s = 3` unless stated.

1. **Gate.** Get killed by a bot and immediately mash W and Escape.
   - Correct: nothing for about 1 s, then W leaves into play on your old spot (countdown) and Escape opens the menu.
   - Wrong: an instant skip.
   - Over-corrected: still stuck after 1.5 s.
   - With `respawn_delay_s = 1.5` the lock is about ½ s; with 1 none.
2. **Default respawn.** Die and do nothing.
   - Correct: after the kill-cam you are in play on your old spot and loadout with "spawning in …", then SPAWN NOW; any key releases.
   - Wrong: the map screen.
   - Press M on that held body: the map screen opens (pick a new spot, confirm). Press N: the loadout screen.
3. **No kill-cam.** Jump off the map, and separately die to your own mine; then set `kill_cam = false` and die to a bot.
   - Correct: straight into play on the held body with the countdown, no map flash.
4. **First join.** Fresh join:
   - Correct: the spawn screen as before.
   - Duel elimination still goes to the queue/spectator view.
5. **Name.** F8 to watch, F7 through the players, click one on the player list, use the number keys; start a replay; get killed (kill-cam).
   - Correct: each switch shows the player's name big and white between the crosshair and the score bar for about 2 s, fading out.
   - Wrong: the name over the score bar or over the KILLCAM label.
   - Over-corrected: so large it covers the target in first person (say at which resolution).
   - Check at 1280x720 and 1920x1080.

## Sequencing

Each step builds and passes the tests on its own.

1. `app/killcam.hpp/.cpp`: `killCamSkipDelay`, the constants, the `skip_allowed` parameter (main.cpp call site passes the computed gate), `AfterDeathView`/`afterDeathView`, tests. Main.cpp: `killcam_shown_at_ns` and the gate. Criterion 1 is done here.
2. `main.cpp`: `land_after_death`, the four call sites, the fallback guard and the screen-key routing. Update `killcam_smoke_test`. Criteria 2-5.
3. `ui/follow_announcement.hpp` + BUILD target + test; `FollowAnnouncementView` and `HudState::follow_announcement`; `followAnnouncementCentreY` + test; the drawing in `hud.cpp`; the `main.cpp` per-frame update and the `HudState` fill (`app/hud_state.cpp` if that is where `HudState` is built). Criteria 6-8.

Parallelism: touches `render/hud.cpp`/`hud.hpp`, `render/view_state.hpp` and `render/hud_layout.hpp`. PLAN-2d-capsule-world touches `hud.cpp`/`hud.hpp` too (the compass gate), in different functions; merge sequentially. Disjoint from PLAN-weapon-warmup and PLAN-large-weapon-rail.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants untouched (shell and HUD only; wall clock only in the shell).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
