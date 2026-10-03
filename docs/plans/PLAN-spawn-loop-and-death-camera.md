# PLAN-spawn-loop-and-death-camera: a locked-in spawn loop, death cameras per cause, the K/M prompt

Status: ready
High pair: yes (three session threads, the shell's death and spawn-screen flow in `main.cpp`, kill-cam spooling; no sim change)
Backlog source: `docs/backlog/playtesting-findings-10-01.md`, "revisit spawning loop and ensure" (every bullet; quoted where used below).

Concept sources:
- `csvs/unbound - gameplay.csv` row "spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout".
- `csvs/unbound - core features.csv` row "...being a spectator ""e-sport"",implies good observer/replay support".
- `csvs/unbound - spectating.csv` row "general,have tools available (hotkeys for players, places, flags; …)".

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-03, planning session):
- S1 **K**: while alive, K is suicide only. The death then runs like any other: a held re-spawn at the locked spot, the death camera, the K/M prompt, and no spawn screen. While dead (kill-cam, zoom-out, or held in the capsule), K means *respawn*: it asks for the release, which happens as soon as the timer allows (latched, as any key). **M** is the only way to the spawn screen.
- S2 "Orbital view" is the spectator **top view** (`ui::topViewPose`). The zoom-out is an eased glide over 4 s from the start pose and then holds until the player respawns.
- S3 The spawn screen without a selected spawn position: Escape and M **nag**. The prompt "SELECT A SPAWN POSITION" shows, and the player's viable zones blink for 2 s. The settings menu is not opened. The Loadout panel gets a **Settings** button so the menu stays reachable.
- S4 (planner, from the draft) Death causes:
  - *killed*: the killer is another agent, any kill detail, collisions included ("If he had a killer").
  - *suicide*: a self-kill after this player's own K request ("k-ed out").
  - *crater*: any other self-kill: fall damage, the own grenade, environment ("no killer").
- S5 (planner) The kill-cam replay needs the rewind buffer (host or joined client with `spectator_rewind_buffer`, as today). The zoom-out does not, so it runs in every session but the tutorial whenever `kill_cam` is on. With `kill_cam` off, a death lands in play on the held body as today.

## Goal

The spawn loop should stop throwing players back at the map. You pick a team and a spot once. From then on a death shows you what happened, and you respawn on that spot with one key. The map screen opens only when you ask for it with M. What a death shows depends on its cause: the killer's eyes, your own last seconds and then the map from above, or just the map from above after K. A K/M prompt with the countdown is always there while you wait. This serves the gameplay CSV's fast "spawn shortly in chosen loadout" loop and the spectating line of the core features.

## Scope

- In:
  1. "if player has no team (e.g., joins), always go to M screen": the spawn screen opens whenever the funnel owes a team, a loadout or a spot, and it cannot be left (except by F8, spectate) until the funnel is complete.
  2. "once player chose a team and a spawn position ... that one is locked in and he does not return to this screen if not pressing M": no death flow opens the spawn screen when a held re-spawn was published, and K no longer opens it (S1). The team keys F1-F4 keep working on the spawn screen and while watching, as today.
  3. "improve direction drawer to show an arrow rather than a row of spheres": the live spawn pick's heading is an arrow in both backends.
  4. "his last max(0,min(2s, time-to-spawn minus 1s)) are shown":
     - the kill-cam lead is `killCamLead(respawn_delay)`, and a lead of 0 runs no replay;
     - killed → the killer's first person (as today);
     - crater → the victim's own first person, then the zoom-out from the death place;
     - suicide → the zoom-out from the body's last place, no replay.
  5. "while player is dead he always has the prompt to press K for respawn or M for spawn select ... it has a respawn timer ticking down": the K/M prompt with keycaps from the bindings and the countdown replaces the SPAWN NOW button outside the spawn screen.
  6. "if the player uses the killcam to rewind, rewatch his position, the k/m dialog blinks": the prompt blinks at 2 Hz while the kill-cam has been interacted with.
  7. "return from killcam to 3d view is by any button that is not bound by spectator hud": unchanged rule; it now also applies to the zoom-out.
  8. "return from killcam to 3d view by keys other than k and m is blocked for min(1s, time-to-respawn-1s)": K and M are never gated. Every other cancel keeps `killCamSkipDelay`. The gate runs from the first frame any after-death view (kill-cam or zoom-out) is on screen.
  9. "You may close M screen with M if a spawn position is selected ... ESC also closes M ...": with a spot selected, M and Escape close the screen; without one they nag (S3).
  10. "When in spawn hold, any key (except menu keys) release you. this selection is latched": unchanged rule, kept, and K joins the releasing keys (S1).
  11. KEYS.md, PLAYTEST, STATUS lines for all of the above.
- Out (follow-ups):
  - A replay for suicides.
  - A different kill-cam tail (stays 0.5 s).
  - Free-fly or controls during the zoom-out.
  - A smooth hand-over from the crater replay to the zoom start.
  - The 2D backend's after-death camera (spectator cameras are 3D-only: the 2D view stays on the held body).
  - Changing F1-F4 in play.
  - Sounds.

## Current state

- `src/unbound/app/killcam.hpp/.cpp` (`app:killcam`):
  - constants `k_killcam_lead_ns` (2 s), `k_killcam_tail_ns`, `k_killcam_start_grace_ns`, `killCamSkipDelay`;
  - `AfterDeathView`/`afterDeathView`;
  - `startsKillCam` (a `k_kill` of the local agent by someone else, not environment or collision);
  - `KillCamInput` (incl. `k_gated`), `KillCamBindings` (`playback`, `camera`, `screenshot`, `window_mode`, `window_mode_with_alt`, `screens` = Escape, open menu, respawn, map, loadout screen, chat ×2);
  - `classifyKillCamInput`, `requestsSpawnRelease`, `killCamLabel`, `spawnButtonText`, `spawnButtonKeyHint`, `spawnButtonRect`, `rectContains`.
- Session side (`app/session.cpp`): `LiveSpool::PendingKillCam{killer_id, death_time}` is set at three sites (local thread ~1818 has match events but no buffer, host ~2195, client ~2834) when `kill_cam && startsKillCam(event, local)`. `publishLiveOrSpooled` (~397) starts it with `startKillCam(reader start, head, death)` when `killerInBuffer(reader, killer, max(start, death − k_killcam_lead_ns), death)`. `KillCamView{active, killer_id, death_time_ns, end_ns, interacted, ends}` (`app/session_view.hpp:41`). Each thread reads `SuicideRequest`s itself (`last_suicide_request_id`, ~1614, ~2095, ~3068).
- `app/session_feed.{hpp,cpp}`: `startKillCam(start, head, death_time)` uses `k_killcam_lead_ns`. `KillCamSpool{end, interacted}`, `interactKillCam`, `leaveKillCam`.
- `app/main.cpp`:
  - death flow: `publish_respawn` ~1721, `confirm_respawn` ~1779, `reopen_funnel_screen` ~1788, `open_spawn_screen` ~1804, `land_after_death` ~1816, `skip_killcam` ~1832, `release_spawn` ~1840, `leave_killcam_for_held_play` ~1852; the kill-cam entering and leaving ~3494-3515; the death edge ~3630-3650; the bodiless fallback ~3700;
  - K handling ~2693-2734 (suicide + reopen, or re-hold + spawn screen), M ~2735-2762, Escape on the spawn screen ~2533-2547 (closes only for `map_edit_mode` or `watching`), Enter confirm ~2961-2973;
  - the SPAWN NOW button `drawSpawnButton` ~406; the funnel panel `app::drawFunnelPanel` (`app/shell_panels.hpp`, `FunnelPanelActions`); the join prompt `render::drawJoinPrompt` (`render/hud_common.hpp`);
  - the spectator camera `ui::SpectatorCamera` with `followInstant`, and `topViewPose` (`ui/spectator_camera.hpp`).
- Live spawn pick: 3D `renderer3d_impl.cpp` `drawMapSelectPreviewOverlay` (~959) draws a disc and `k_map_dir_dot_count` dots toward the cursor. 2D `renderer2d_impl.cpp` `drawBirdsEyeView(..., live_pick, mouse_x, mouse_y, ...)`. The committed markers already draw a small ring-edge arrow (`render/hud_common.cpp` `drawSpawnMarkerScreen`).
- Spawn zones: `FrameScene::show_spawn_zones`, `spawn_zone_team` (own zones at full strength, the rest dimmed), `spawn_zone_effective_teams`. The dimming sites are `render3d::teamOfFill` in the 3D `SpawnZoneRenderer::render` and the 2D bird's-eye fills.
- `ui/join_prompt.hpp` `joinPromptFor`, `spawnPickPromptFor`, `JoinPromptTone`. `ui/join_flow.hpp` `joinStage`, `canRequestSpawn`, `respawnKeyReopen`, `mapKeyReopen`.
- `render/keycaps.hpp` (`:keycaps`): the `keymap` element's keycap drawing.
- STATUS "Kill-cam" (~800), "Respawn flow" (~812), spawn funnel (~2290, ~3155). KEYS lines 48-49, 113-124, 154-163, 182. ISSUES "Respawn-flow leftovers" (e) (the stale K comment block, closed by this plan) and "Kill-cam leftovers". PLAYTEST §FI, §GJ, §GQ.

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_killcam_lead_cap_ns` (replaces `k_killcam_lead_ns`) | 2 s | backlog "min(2s, …)" | `app/killcam.hpp` |
| `k_killcam_lead_respawn_margin_ns` | 1 s | backlog "time-to-spawn minus 1s" | `app/killcam.hpp` |
| `k_death_prompt_blink_half_period_ns` | 250 ms (2 Hz) | engineering: a calm blink, distinct from the overcharge pulse | `app/killcam.hpp` |
| `k_death_zoom_ns` | 4 s | S2 | `ui/death_zoom.hpp` |
| `k_death_zoom_back_mm`, `k_death_zoom_up_mm` | 6000, 4000 | engineering: the death place framed from behind and above, ~34° down | `ui/death_zoom.hpp` |
| `k_spawn_exit_nag_ns` | 2 s | S3 | `ui/spawn_screen_exit.hpp` |
| `k_spawn_zone_blink_half_period_ns` | 250 ms | engineering, same rate as the prompt | `ui/spawn_screen_exit.hpp` |
| arrow head length / half width | 0.6 × / 0.4 × the marker radius, min 10 / 6 px | engineering | `ui/spawn_marker.hpp` |

"Time to spawn" is the session's respawn delay (`SessionInfo::respawn_delay_s` through `spawnHoldFromDelay`), as `killCamSkipDelay` already reads.

### Death causes and the replay (scope 4)

`localDeathCause(event, local, suicide_requested)` classifies a `k_kill` of the local agent (S4). Each session thread keeps `ego_suicide_requested`:
- set when it applies a `SuicideRequest` for the local agent;
- cleared after it classifies the local agent's next `k_kill`, and whenever the local agent has a fresh body.

At each of the three event sites the thread:
- computes the cause;
- bumps `SessionView::local_death` (`{count, cause}`), on every session, local included;
- with `kill_cam` on and a live reader, sets `PendingKillCam{viewer, death_time, lead}` with `viewer = killCamViewer(cause, event)` and `lead = killCamLead(session respawn delay)`, but only when the viewer has a value and `lead > 0`.

`publishLiveOrSpooled` starts it when `killerInBuffer(reader, viewer, max(start, death − lead), death)` (unchanged helper, now given the viewer). `startKillCam` takes the lead. `KillCamView` renames `killer_id` to `viewer_id` and gains `cause`. The shell follows `viewer_id` in first person and labels it `killCamLabel(name_for(viewer_id))`, for a crater the player's own name.

### The shell's after-death flow (scope 4, 5, 7, 8, 10)

`main.cpp` keeps a `std::optional<DeathZoom>` (start pose, start wall time) next to the kill-cam state, and remembers last frame's local body position and view yaw (`last_body_feet_mm`, `last_body_yaw`).

- The zoom runs only when the active renderer has spectator cameras (`renderer->supportsMouselook()`, the 3D backend). With the 2D backend a death that would zoom lands as `land_after_death` says.
- **Local death** (a rise of `local_death.count`): today's death edge runs unchanged (held re-spawn published, grace, kill-cam).
  - If `deathZoomFollows(cause, config.kill_cam)` and the cause is suicide, the zoom starts at once at `deathZoomStartPose(last_body_feet_mm, last_body_yaw)`.
  - A crater waits for its replay: the zoom starts when that kill-cam ends **on its own**, or when the grace (`k_killcam_start_grace_ns`) passes with no kill-cam.
  - Killed: no zoom; the kill-cam (if any) lands in play as today.
- **While the zoom runs**:
  - The camera override is `deathZoomPose(start, topViewPose(...), now − started)`, the same top pose the spectator camera uses.
  - The world draws as for a spectator (no ego HUD weapons; the death prompt shows).
  - Input goes through `classifyKillCamInput` like a kill-cam. `k_interact` does nothing; the verdicts otherwise mean what they mean for a kill-cam: `k_skip` → `land_after_death`, `k_skip_and_release` → leave into play and request the release, `k_gated` → swallow.
  - Leaving the zoom clears it. Opening the spawn screen (M) also clears it.
- **Gate**: `killcam_shown_at_ns` is set on the first frame any after-death view (kill-cam or zoom) is on screen, once per death. The crater's hand-over from the replay to the zoom does not reset it.
- **K and M** (S1): in the kill-cam, the zoom and play with a held or in-flight body:
  - K requests the release (latched until ready) and leaves into play;
  - M opens the spawn screen (leaving the kill-cam or zoom).

  Neither is gated. While alive with a body, K publishes the suicide only (`reopen_funnel_screen` is not called; `held_respawn_after_suicide` and the K comment block at ~2693 go). The death edge then publishes the held re-spawn at the remembered spot because `had_real_spawn` and `remembered_spawn` hold. With no remembered spot (cannot happen after a real spawn) the death lands as `land_after_death` says. The tutorial's K stays suicide-only. On the spawn screen, K keeps confirming the remembered spot (`confirm_respawn`).
- **The death prompt** replaces `drawSpawnButton` outside the spawn screen.
  - It shows whenever `app_mode == k_playing`, no menu, loadout screen or chat is open, and the player is dead-waiting: a kill-cam or zoom on screen, or `held_for_release() || automatic_respawn_in_flight`.
  - `HudState::death_prompt` (`render::DeathPromptView`) carries:
    - `respawn_key`, `map_key`: the display names of the first bound key of `bind_respawn` and `bind_map`, as the weapon keys' names are made today;
    - `timer_text = deathPromptTimerText(hold_left, ready)`, where `hold_left` is the held body's `spawn_hold_remaining_ns` and `ready` is the same readiness SPAWN NOW used;
    - `visible = deathPromptVisible(killcam.interacted && kill-cam on screen, now_ns)`;
    - the rect (`spawnButtonRect`).
  - `render:hud` draws, centred in the rect: two keycaps with labels, "`<K>` Respawn   `<M>` Spawn select" (keycap style of `render/keycaps.hpp`), and the timer text under them. Nothing is drawn when `visible` is false.
  - A left press inside the rect is `over_spawn_button` (unchanged classification).
  - On the spawn screen the SPAWN NOW button with `[Enter]` stays as today.

### The spawn screen (scope 1, 2, 9; S3)

`ui::spawnScreenExit(...)` decides what M and Escape do on the screen:
- `k_return`: back to play. A dead player waits in the capsule, an alive one returns to the body, a watcher to watching.
- `k_confirm`: `confirm_respawn(remembered)`.
- `k_refuse`: nag.

On `k_refuse` the shell sets `spawn_exit_refused_at_ns = now`. For `k_spawn_exit_nag_ns`:
- the join prompt is `spawnExitRefusedPrompt(stage, has_teams)` instead of `spawnPickPromptFor`;
- `FrameScene::spawn_zone_own_dimmed = !spawnZoneBlinkOn(now − refused_at)`.

The settings menu does not open on that Escape. `FunnelPanelActions` gains `open_settings`; `drawFunnelPanel` adds a full-width "Settings" button at the bottom of the panel that opens the config menu.

Opening (scope 1): whenever the funnel's stage is `k_pick_team`, `k_pick_loadout` or `k_pick_spawn` with no body and no held or in-flight respawn, and no kill-cam or zoom is on screen, the shell is on the spawn screen. That covers a fresh join, a map change, a mode reset and a team removal. The existing open sites remain; this is the invariant they must keep, plus the refusal that stops a player leaving.

Locking in (scope 2): after a death that published a held re-spawn, no code path but M opens the spawn screen (K no longer does). Team changes (F1-F4, F5) still happen only on the screen or while watching.

### Spawn zone blink (S3)

New `FrameScene::spawn_zone_own_dimmed` (default false). When true, both renderers draw the picking team's own zones with the same dimming as the others at their two dimming sites; nothing else changes.

### Direction arrow (scope 3)

`ui::spawnDragArrow(origin_px, cursor_px, marker_radius_px)` gives the shaft from the marker's ring edge to the arrowhead's base and the head triangle with its tip on the cursor. Both backends draw it on the ImGui foreground list in `k_map_dir_line_color`, with the shaft `max(2, 0.25 × marker radius)` px wide. That replaces the dot loop in `drawMapSelectPreviewOverlay` (3D) and the 2D bird's-eye's dots. A cursor within the marker radius draws no arrow (the disc only).

### Threads

The session threads gain the cause classification, `local_death` and the viewer and lead in the pending kill-cam. The render thread (main) gains the zoom, the prompt and the spawn-screen exit rule. Nothing crosses threads except through `SessionView`, `KillCamRequest` and `SpawnReleaseRequest`, as today. No wire change.

### Dependency edges

- `ui:death_zoom` (new, header-only, deps `render:api` for `CameraPose`).
- `ui:spawn_screen_exit` (new, header-only, deps `ui:join_prompt`, `ui:join_flow`).
- `app` → both (`app` already depends on `ui`).
- `render:hud` draws `DeathPromptView` (in `render/view_state.hpp`) with `render:keycaps` (same package).

No new package edge.

### Public API sketch

```cpp
// src/unbound/app/killcam.hpp
/// \brief The longest kill-cam replay before the death (developer: "the last 2 seconds").
inline constexpr NanosecondI64 k_killcam_lead_cap_ns = 2'000'000'000 * ns;
/// \brief How long before the respawn the replay must have ended (backlog "time-to-spawn minus 1s").
inline constexpr NanosecondI64 k_killcam_lead_respawn_margin_ns = 1'000'000'000 * ns;

/// \brief How much of the time before the death a kill-cam replays:
///   `clamp(respawn_delay - k_killcam_lead_respawn_margin_ns, 0, k_killcam_lead_cap_ns)`
///   (backlog "max(0, min(2s, time-to-spawn minus 1s))").
/// \detail Classes: `respawn_delay >= 3 s` -> 2 s; between 1 s and 3 s -> `respawn_delay - 1 s`
///   (1.5 s -> 0.5 s); `respawn_delay <= 1 s` -> 0, and a lead of 0 runs no replay. Pure.
/// \pre `respawn_delay >= 0`.
[[nodiscard]] NanosecondI64 killCamLead(NanosecondI64 respawn_delay);

/// \brief Why the local player died (developer playtest 2026-10-01).
enum class DeathCause : std::uint8_t {
    k_killed,   ///< another agent is the killer (any kill detail, collisions included)
    k_suicide,  ///< a self-kill after the player's own suicide request (K)
    k_crater,   ///< any other self-kill: fall damage, the own explosive, the environment
};

/// \brief The cause of `event` for `local_agent`, or nullopt when `event` is not a `k_kill` whose
///   victim (`subject_agent`) is `local_agent`.
/// \detail `other_agent != local_agent` -> `k_killed`; `other_agent == local_agent` ->
///   `k_suicide` when `suicide_requested`, else `k_crater`. The kill detail plays no part. Pure.
[[nodiscard]] std::optional<DeathCause> localDeathCause(MatchEventData const& event,
                                                        std::uint64_t local_agent,
                                                        bool suicide_requested);

/// \brief Whose first person a kill-cam of `event` (a kill of the local player with `cause`)
///   replays: the killer (`other_agent`) for `k_killed`, the victim (`subject_agent`) for
///   `k_crater`, nullopt for `k_suicide` (no replay). Pure.
[[nodiscard]] std::optional<std::uint64_t> killCamViewer(DeathCause cause,
                                                         MatchEventData const& event);

/// \brief Whether a death with `cause` ends in the zoom-out to the top view: true for `k_suicide`
///   and `k_crater` when `kill_cam_setting` (the player's `kill_cam`), false otherwise. Pure.
[[nodiscard]] bool deathZoomFollows(DeathCause cause, bool kill_cam_setting);

/// \brief The resolved scancodes of the bindings `classifyKillCamInput` knows by name.
/// \detail (unchanged fields) plus:
///   `respawn`: `bind_respawn` (K): respawn, never gated, never a screen key.
///   `map`: `bind_map` (M): the spawn screen, never gated.
///   `screens` no longer holds `bind_respawn` or `bind_map`.
struct KillCamBindings { /* playback, camera, screenshot, window_mode, window_mode_with_alt,
                            screens, respawn, map */ };

/// \brief Classifies one input event during a kill-cam or the death zoom-out.
/// \detail As today, with two rules inserted before the `screens` rule:
///   - a key down (not a repeat) in `respawn` -> `k_skip_and_release` when `body_held`, else
///     `k_skip`;
///   - a key down (not a repeat) in `map` -> `k_skip` (the shell then opens the spawn screen).
///   These two are never turned into `k_gated`, whatever `skip_allowed`; every other `k_skip`,
///   `k_skip_and_release` or `k_spawn_now` still is while `skip_allowed` is false. A key bound to
///   both `respawn` and `camera` or `playback` stays `k_interact` (the earlier rule wins). Pure.
[[nodiscard]] KillCamInput classifyKillCamInput(KillCamInputEvent const& event,
                                                KillCamBindings const& bindings, bool spawn_ready,
                                                bool over_hud_action, bool over_spawn_button,
                                                bool body_held, bool skip_allowed);

/// \brief (unchanged contract) plus: a key down in `respawn` requests the release (K =
///   respawn while held); a key down in `map` does not. Pure.
[[nodiscard]] bool requestsSpawnRelease(KillCamInputEvent const& event,
                                        KillCamBindings const& bindings, bool over_hud_action);

/// \brief The death prompt's timer line: "spawning in <s.s> s" for a positive `hold_left`
///   (one decimal, halves up, as `spawnButtonText`), "ready" when `hold_left <= 0` and `ready`,
///   "" otherwise. Pure.
[[nodiscard]] std::string deathPromptTimerText(NanosecondI64 hold_left, bool ready);

/// \brief The prompt's blink: always true when `blinking` is false; otherwise true in the even
///   and false in the odd `k_death_prompt_blink_half_period_ns` intervals of `now_ns` (`now_ns /
///   half_period` even). Pure.
[[nodiscard]] bool deathPromptVisible(bool blinking, std::int64_t now_ns);

// startsKillCam is deleted (replaced by localDeathCause + killCamViewer).

// src/unbound/app/session_view.hpp
/// \brief The local player's deaths as the session saw them: `count` rises by one per `k_kill`
///   of the local agent; `cause` is the last one's (`localDeathCause`).
struct LocalDeathView {
    std::uint32_t count = 0;
    DeathCause cause = DeathCause::k_killed;
};
/// KillCamView: `killer_id` becomes `viewer_id` (whose first person replays) and gains
/// `DeathCause cause`. SessionView gains `LocalDeathView local_death`.

// src/unbound/app/session_feed.hpp
/// \brief A spool state that replays `[max(start, death_time - lead), death_time +
///   k_killcam_tail_ns]` from the buffer at 100 %, playing, with `killcam = {death_time +
///   k_killcam_tail_ns, not interacted}` (the clock clamped to `head`).
/// \pre `lead > 0`; `start <= head`. Pure.
[[nodiscard]] SpoolState startKillCam(NanosecondI64 start, NanosecondI64 head,
                                      NanosecondI64 death_time, NanosecondI64 lead);

// src/unbound/ui/death_zoom.hpp  (new target //src/unbound/ui:death_zoom, header-only)
inline constexpr std::int64_t k_death_zoom_ns = 4'000'000'000;
inline constexpr double k_death_zoom_back_mm = 6000.0;
inline constexpr double k_death_zoom_up_mm = 4000.0;

/// \brief Where the zoom-out starts for a death at `death_point_mm` (the body's last feet point)
///   with the body's last view yaw `view_yaw_rad`: `k_death_zoom_back_mm` behind the point along
///   the yaw's horizontal direction `(cos yaw, sin yaw, 0)` and `k_death_zoom_up_mm` above it,
///   with `yaw_rad = view_yaw_rad` and `pitch_rad = -atan2(k_death_zoom_up_mm,
///   k_death_zoom_back_mm)`, so the view axis passes through `death_point_mm`. Pure.
[[nodiscard]] CameraPose deathZoomStartPose(Vec3d const& death_point_mm, double view_yaw_rad);

/// \brief The zoom-out's pose `elapsed_ns` after it started, from `start` toward the top view
///   `top`.
/// \detail With `x = clamp(elapsed_ns / k_death_zoom_ns, 0, 1)` and `e = 3x^2 - 2x^3`: position
///   `start + (top - start) * e`, pitch likewise, yaw `start.yaw_rad + d * e` with `d` the yaw
///   difference wrapped into (-pi, pi]. `elapsed_ns <= 0` gives `start` exactly; `elapsed_ns >=
///   k_death_zoom_ns` gives `top` exactly (every field). The distance to `top` never increases with
///   `elapsed_ns`. Pure.
[[nodiscard]] CameraPose deathZoomPose(CameraPose const& start, CameraPose const& top,
                                       std::int64_t elapsed_ns);

// src/unbound/ui/spawn_screen_exit.hpp  (new target //src/unbound/ui:spawn_screen_exit)
inline constexpr std::int64_t k_spawn_exit_nag_ns = 2'000'000'000;
inline constexpr std::int64_t k_spawn_zone_blink_half_period_ns = 250'000'000;

/// \brief The key that tries to leave the spawn screen.
enum class SpawnScreenExitKey : std::uint8_t { k_map, k_escape };
/// \brief What leaving the spawn screen does.
enum class SpawnScreenExit : std::uint8_t {
    k_return,   ///< back to play (dead: wait in the capsule; alive: the body; watching: watch)
    k_confirm,  ///< confirm the remembered spot (confirm_respawn), then play
    k_refuse,   ///< stay; nag "select a spawn position" and blink the own zones
};
/// \brief The facts `spawnScreenExit` decides on.
struct SpawnScreenExitInputs {
    bool watching = false;            ///< a deliberate spectator (F8)
    bool funnel_complete = false;     ///< team and loadout picked (`canRequestSpawn`)
    bool has_spot = false;            ///< a remembered spawn spot exists
    bool alive = false;               ///< the player has a body (map_edit_mode re-pick)
    bool body_waiting = false;        ///< a held or in-flight re-spawn exists for the spot
};
/// \brief What `key` does on the spawn screen (developer playtest 2026-10-01, S3).
/// \detail In order: `watching` -> `k_return`; not `funnel_complete` or not `has_spot` ->
///   `k_refuse`; `alive` -> `k_confirm` for `k_map` (M commits the re-pick, as today) and
///   `k_return` for `k_escape`; dead with `body_waiting` -> `k_return`; dead without ->
///   `k_confirm`. Pure.
[[nodiscard]] SpawnScreenExit spawnScreenExit(SpawnScreenExitInputs const& in,
                                              SpawnScreenExitKey key);

/// \brief The prompt a refused exit shows for `k_spawn_exit_nag_ns`: for `k_pick_spawn` title
///   "SELECT A SPAWN POSITION", step 3, text "click inside a blinking zone, aim, release",
///   tone `k_step`; for every other stage `joinPromptFor(stage, has_teams)`. Pure.
[[nodiscard]] JoinPrompt spawnExitRefusedPrompt(JoinStage stage, bool has_teams);

/// \brief Whether the own spawn zones draw at full strength `since_refused_ns` after a refused
///   exit: false when `0 <= since_refused_ns < k_spawn_exit_nag_ns` and `since_refused_ns /
///   k_spawn_zone_blink_half_period_ns` is odd; true otherwise (also for a negative value and
///   from the nag's end on). Pure.
[[nodiscard]] bool spawnZoneBlinkOn(std::int64_t since_refused_ns);

// src/unbound/ui/spawn_marker.hpp
/// \brief The heading arrow of a live spawn pick, screen pixels.
struct SpawnDragArrow {
    bool show = false;
    float shaft_from_x = 0, shaft_from_y = 0, shaft_to_x = 0, shaft_to_y = 0;
    float tip_x = 0, tip_y = 0, left_x = 0, left_y = 0, right_x = 0, right_y = 0;
};
/// \brief The arrow from a spawn marker at `origin` (radius `marker_radius_px`) toward the cursor.
/// \detail `d = cursor - origin`, `L = |d|`. `show` is false when `L <= marker_radius_px`.
///   Otherwise, with `u = d / L`, head length `h = max(10, 0.6 * marker_radius_px)` and half width
///   `w = max(6, 0.4 * marker_radius_px)`: the tip is the cursor, the head's base centre `B = tip -
///   u * min(h, L - marker_radius_px)`, `left`/`right` = `B -/+ perp(u) * w` (`perp(u) = (-u.y,
///   u.x)`), the shaft runs from `origin + u * marker_radius_px` to `B`. Pure.
[[nodiscard]] SpawnDragArrow spawnDragArrow(float origin_x, float origin_y, float cursor_x,
                                            float cursor_y, float marker_radius_px);

// src/unbound/render/view_state.hpp
/// \brief The K/M prompt drawn while the local player is dead (PLAN-spawn-loop-and-death-camera).
struct DeathPromptView {
    std::string respawn_key;  ///< display name of bind_respawn's first key
    std::string map_key;      ///< display name of bind_map's first key
    std::string timer_text;   ///< deathPromptTimerText
    bool visible = true;      ///< false in the blink's off phase
    float x = 0, y = 0, width = 0, height = 0;  ///< screen rect (app::spawnButtonRect)
};
// HudState gains `std::optional<DeathPromptView> death_prompt`; drawHudLayout draws it last but
// one (before the follow announcement), whatever the layout, when set and visible.

// src/unbound/render/renderer_api.hpp -- FrameScene gains:
//   bool spawn_zone_own_dimmed = false;  ///< draw the picking team's zones dimmed (the blink)

// src/unbound/app/shell_panels.hpp -- FunnelPanelActions gains:
//   std::function<void()> open_settings;  ///< the panel's "Settings" button
```

## Acceptance criteria

1. `killCamLead`, `localDeathCause`, `killCamViewer`, `deathZoomFollows`, `classifyKillCamInput`, `requestsSpawnRelease`, `deathPromptTimerText`, `deathPromptVisible`, `startKillCam`, `deathZoomStartPose`, `deathZoomPose`, `spawnScreenExit`, `spawnExitRefusedPrompt`, `spawnZoneBlinkOn` and `spawnDragArrow` meet their Doxygen.
2. In a host or joined session with the rewind buffer and `kill_cam` on:
   - a kill by another plays the killer's first person from `death − killCamLead(delay)`;
   - a crater plays the victim's own first person over the same window, then (ending on its own) zooms out from the death place to the top view over 4 s;
   - a K suicide shows no replay and zooms out at once.

   With respawn delay 1 s there is no replay, and crater and suicide zoom at once.
3. In local play with `kill_cam` on, crater and suicide zoom out; nothing replays. With `kill_cam` off no death zooms in any session. Every zoom statement is for the 3D backend; with the 2D backend no death zooms.
4. The kill-cam, the zoom-out and the held body all show the K/M prompt with the countdown; the SPAWN NOW button shows only on the spawn screen. During an interacted kill-cam the prompt blinks at 2 Hz.
5. K and M act at once in a kill-cam and in the zoom-out, before the gate. Every other cancel is swallowed until `killCamSkipDelay(delay)` has passed since the first after-death frame.
6. While alive, K kills the player and never opens the spawn screen. While dead, K requests the release (taking effect when ready). M opens the spawn screen from every state.
7. After a death that published a held re-spawn, the spawn screen opens only by M.
8. On the spawn screen:
   - with team, loadout and a spot: M and Escape close it per `spawnScreenExit` (dead: back in the capsule without restarting the hold);
   - without them, M and Escape keep it open, show "SELECT A SPAWN POSITION" (or the owed step's prompt) and blink the own zones for 2 s, and Escape does not open the settings menu;
   - the panel's Settings button opens it.
9. A joiner with no team is on the spawn screen and cannot leave it except by F8 or by completing the funnel.
10. The live spawn pick draws an arrow (shaft and head) to the cursor in both backends; the dots are gone.
11. KEYS.md describes the new K, M and Escape meanings and the death prompt; ISSUES "Respawn-flow leftovers" (e) is closed.
12. `bazel test //...` and `//:smoke` are green; no new package edge.

## Test contract

- `killCamLead`: delays 0, 0.4 s, 1 s → 0; 1.5 s → 0.5 s; 3 s, 10 s → `k_killcam_lead_cap_ns`. Use the constants by name for the relation.
- `localDeathCause`:
  - not a `k_kill` → nullopt; another victim → nullopt;
  - a killer that is someone else → `k_killed` (with each detail class: a weapon byte, melee, environment, collision);
  - a self-kill → `k_suicide` with the flag, `k_crater` without.
- `killCamViewer`: the three causes.
- `deathZoomFollows`: 3 causes × setting.
- `classifyKillCamInput`:
  - K and M with `skip_allowed` false and true; K with and without `body_held`;
  - Escape, N and chat still gated before the gate;
  - a K that is also a camera binding → `k_interact`;
  - key repeats of K/M → `k_ignore`.
- `requestsSpawnRelease`: K → true, M → false, Escape → false.
- `deathPromptTimerText`: positive hold (rounding classes as `spawnButtonText`'s tests), 0 with ready → "ready", 0 not ready → "".
- `deathPromptVisible`: `blinking` false → always true; true → alternating across `k_death_prompt_blink_half_period_ns` boundaries.
- `startKillCam`: the clock's start is `max(start, death − lead)`, the end is `death + k_killcam_tail_ns`, and the clock is clamped to head.
- `deathZoomStartPose`: the view axis passes through the point (1e-6 mm); the pose is `k_death_zoom_back_mm` behind and `k_death_zoom_up_mm` above.
- `deathZoomPose`:
  - `elapsed ≤ 0` → start; `elapsed ≥ k_death_zoom_ns` → top (bit for bit);
  - halfway → the midpoint;
  - monotone approach;
  - yaw takes the short arc across ±π.
- `spawnScreenExit`: every row of its `\detail` for both keys.
- `spawnExitRefusedPrompt`: `k_pick_spawn` vs the others.
- `spawnZoneBlinkOn`: negative, 0, the first half period, the second, past the nag.
- `spawnDragArrow`:
  - cursor inside the radius → no arrow;
  - far cursor → tip on the cursor, head symmetric about the shaft, shaft starting on the ring edge;
  - a cursor just outside the radius → the head shortened to fit (base never behind the ring edge).
- Must not be tested: the 4 s, 6 m, 4 m, 2 s or 250 ms literals (use the constants), the prompt's pixel layout, keycap colours, or `main.cpp` wiring internals.
- Smoke (`app/killcam_smoke_test.cc`, extended):
  - (a) the existing kill by another, now asserting the spool clock starts at `death − killCamLead(delay)` for the host's `respawn_delay`;
  - (b) the joiner's suicide through `GameHost`'s suicide request: its `k_kill` gives `localDeathCause(..., true) == k_suicide` and `killCamViewer == nullopt`; the same event with `false` gives `k_crater`, viewer = the joiner, and `startKillCam` with that viewer's lead starts a replay (`killerInBuffer` true for the victim's own past body).

## Playtest steps

`./play --host`, then a second client `./play --connect 127.0.0.1`, testbed, `respawn_delay_s = 3`, `kill_cam = true`, `spectator_rewind_buffer = true`.

1. Join on the second client.
   - Correct: the spawn screen; Escape and M only nag (blinking own zones, "SELECT A SPAWN POSITION" after team and loadout); the Settings button opens the menu.
   - Then pick a team, a loadout and a spot. Correct: an arrow (not dots) follows the drag.
2. Get killed by the host.
   - Correct: 2 s of the host's view, the K/M prompt with "spawning in …" counting down, then the held body.
   - Press K before the timer ends. Correct: the release when ready, no spawn screen.
3. Rewind in a kill-cam with the playback keys. Correct: the K/M prompt blinks.
4. Fall to death (fly high, cut jets). Correct: your own last 2 s, then the camera looks down at the impact point and glides up to the map top view over ~4 s; any key (after 1 s) or K puts you back on your spot.
5. Press K while alive. Correct: an immediate zoom-out from where you stood, no spawn screen; M opens the spawn screen at any point.
6. On the spawn screen while dead with a spot: M and Escape return to the capsule without restarting the countdown.
7. Set `respawn_delay_s = 1` (host). Correct: no replays; crater and K zoom at once; any key releases at once.
8. Local play (`./play`): falls and K zoom out; kills by bots land in play at once (no buffer).

## Sequencing

1. `app/killcam`: the new pure functions, `KillCamBindings` fields and the classify/release rules, with tests. `startsKillCam` stays for now. Builds and tests green.
2. `ui/death_zoom`, `ui/spawn_screen_exit`, `ui/spawn_marker` arrow, with tests (new BUILD targets).
3. Session side: `startKillCam(…, lead)`, `PendingKillCam{viewer, death_time, lead}`, `KillCamView::viewer_id`/`cause`, `LocalDeathView`, the three event sites with `ego_suicide_requested`; delete `startsKillCam` and its tests; smoke test (a)/(b). main.cpp compiles with `viewer_id`.
4. Render: `DeathPromptView` and its drawing in `render:hud`, `FrameScene::spawn_zone_own_dimmed` at both dimming sites, the arrow in both backends.
5. `main.cpp`:
   - the bindings (`respawn`, `map`);
   - K and M handling (S1);
   - the zoom state and camera override;
   - the gate start;
   - the prompt in place of `drawSpawnButton` outside the spawn screen;
   - the spawn-screen exit, nag and blink;
   - the funnel panel's Settings button (`shell_panels`);
   - the stale K comment block.
6. KEYS.md:
   - line 48 becomes "Suicide (alive) / respawn: release the held body when ready (dead)";
   - line 120 becomes "Close the map screen (a spot selected; otherwise it nags and the own zones blink)" for both Escape and M;
   - the K paragraph (154-163) and the kill-cam paragraph (182) follow the Design's K/M rules;
   - add the death prompt.

   PLAYTEST §FI, §GJ, §GQ lines that this plan supersedes are marked, and the steps above are added (the orchestrator).

Steps 1–4 are additive and green. Step 5 is the behaviour switch.

Parallel safety:
- This plan touches no `physics/`, so it may run in parallel with PLAN-landing-and-dash-balance and PLAN-ski-lock-lean-and-laser-range.
- With PLAN-weapon-readiness it shares `render/hud.cpp` (different functions): the second to merge rebases.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
