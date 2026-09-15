# PLAN-session-view: one published game-state struct that HUD, keymap context and the tutorial shell derive from

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("refactor game state")
Concept sources: docs/TARGET.md "Server-authoritative multiplayer with snapshot correction" (snapshots are truth), "Config as data"; docs/GUIDELINES.md "Architecture: the main loop shall be only minimal orchestration"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 7 of 7 — last, by developer decision 2026-09-15 (no player-visible payoff before the beta test; highest regression surface). Must run alone (it rewrites the session→render seam every other plan touches).

## Goal

Everything the render thread knows about the game arrives as one `SessionView` value per tick — the world (local ego, others, projectiles, explosions, deployables, flags), the roster, the stats, the match state, the chat and event lines, the session info, ping and timing — instead of eighteen `SnapshotBuffer`s read piecemeal in `main.cpp`. HUD state, the key mapper's `EgoContext`, the chat/event/scoreboard composition and the tutorial's shell-side logic become pure functions of that view plus shell-local state, so the full game state is deducible from one struct, the modules can be tested without the shell, and `main.cpp` shrinks to orchestration.

## Scope

- In:
  - `app/session_view.hpp` (`:session_view`, SDL-free): `SessionView` and the sub-structs it reuses from `session.hpp`/`view_state.hpp`; a `SessionViewBuilder` the three thread mains fill and publish.
  - The three thread mains publish `SnapshotBuffer<SessionView>` (shared-pointer publish/`readShared`) in place of: `state_buffer`, `bots_buffer`, `projectile_buffer`, `explosion_buffer`, `deployable_buffer`, `flag_buffer`, `timing_buffer`, `roster_buffer`, `stats_buffer`, `ping_buffer`, `hit_buffer`, `chat_lines_buffer`, `match_buffer`, `spawn_markers_buffer`, `session_info_buffer`, `team_count_buffer`, `tutorial_view_buffer`. Main→session request buffers (respawn, identity, constraint, team, suicide, chat, tutorial app state, input) stay as they are.
  - Pure derivations: `app::hudStateInputFrom(SessionView const&, ShellHudInputs const&)`, `app::egoContextFrom(SessionView const&, nearest_face_normal)` (replaces the `LocalPlayerView` overload), `ui::scoreRowsFrom(SessionView const&)`, `ui::chatOverlayLinesFrom(SessionView const&, now_ns)`, `ui::eventLogFrom(SessionView const&, now_ns)`, `ui::announcementsFrom(...)`.
  - Tutorial shell logic out of `main.cpp` into `app/tutorial_shell.hpp` (`TutorialShell::update(SessionView const&, ShellEvents const&) → TutorialShellActions`): name capture from chat, keys-configured latch, completion write trigger, side-view key gating, `TutorialAppState` composition.
  - `tools/scene_viewer` builds a `SessionView` too (it already builds `HudStateInput`).
- Out (non-goals and follow-ups):
  - Moving `TutorialDirector` (already a module on the physics thread reading `GameServer`) or changing its interface.
  - Changing what the wire carries; changing any request channel; render backends' `FrameScene` (`app/frame_scene.hpp`) beyond reading from the view.
  - Threading model changes (still one physics/session thread + the main thread).

## Current state

- `app/session.hpp`: the thread mains take ~20 `SnapshotBuffer<...>*` (listed under `runPhysicsThread`/`runHostThread`/`runClientThread`), `LocalPlayerView`, `PlayerTag`, `PlayerScore`, `ChatLineTag`, `MatchViewState`, `SessionInfo`, `SpawnMarkerTag`, `HitConfirmation`, `publishWorld(...)` (six buffers per call).
- `render/view_state.hpp`: `HudState`, `ScoreRow`, `PhysicsTickTiming`, `NetworkPing`, `HudAnnouncement`; `app/hud_state.hpp`: `HudStateInput` + `buildHudState` (pure).
- `app/ego_context.hpp`: `egoContextFrom(LocalPlayerView const&, nearest_face_normal)`.
- `app/main.cpp` (2 932 lines): buffer declarations `:590–705`, per-frame reads (`session_info_buffer` `:1347`, chat overlay `:2252–2300`, scoreboard join `:2889`, announcements/event log composition after plan 3), tutorial shell logic (`tutorial_active`, `tutorial_name_answered`, `tutorial_keys_written`, `tutorial_completion_written`, `send_chat_line` hook `:1134–1160`, `TutorialAppState` publish).
- `app/tutorial_channels.hpp`: `TutorialAppState`, `TutorialChannels{director, app_in, view_out}`.
- `tools/scene_viewer/scene_viewer.cpp` builds `HudStateInput` and `FrameScene` from plain values.
- MAP.md "app": "main.cpp (minimal orchestration by intent)". ISSUES "Refactor / architecture".

## Design

### `SessionView` (`app/session_view.hpp`, deps: `physics:types`, `render:api`, `world`, `ui:tutorial_view`, `sync:snapshot_buffer`)

```cpp
struct SessionView {
    TickPoint world_tick;
    LocalPlayerView local;                               // has_body, bodiless_kind, server_team, state
    std::shared_ptr<std::vector<PlayerState> const> others;
    std::shared_ptr<std::vector<ProjectileState> const> projectiles;
    std::shared_ptr<std::vector<Explosion> const> explosions;
    std::shared_ptr<std::vector<DeployableState> const> deployables;
    std::shared_ptr<std::vector<FlagState> const> flags;
    std::shared_ptr<std::vector<PlayerTag> const> roster;        // replaced on change only
    std::shared_ptr<std::vector<PlayerScore> const> stats;       // replaced on cadence
    std::shared_ptr<std::vector<SpawnMarkerTag> const> spawn_markers;
    MatchViewState match;                                // incl. events ring (MatchEventTag)
    std::shared_ptr<std::vector<ChatLineTag> const> chat;
    SessionInfo session;                                 // clamp, respawn delay, reservation distance, map_name
    std::uint8_t team_count;
    NetworkPing ping;
    PhysicsTickTiming timing;
    HitConfirmation hit;
    std::optional<ui::TutorialView> tutorial;            // nullopt outside the tutorial
};
```
- Vectors that change every tick are fresh `shared_ptr`s per publish; roster/stats/markers/chat are replaced only when they change (the builder keeps the last pointer), so per-tick cost is the world copy `publishWorld` already pays.
- `SessionViewBuilder` (owned by each thread main): `setWorld(WorldState const&, local_agent_id, offset, bodiless_kind, server_team)` (the old `publishWorld` body), `setRoster(...)`, `setStats(...)`, `setMatch(...)`, `setChat(...)`, `setSession(...)`, `setPing/Timing/Hit/Tutorial`, `publish(SnapshotBuffer<SessionView>*)`. `publishWorld` is deleted.
- `SnapshotBuffer<SessionView>::publish` stores a `shared_ptr<SessionView const>`; `readShared()` on the main thread (the pattern `chat_lines_buffer.readShared()` already uses).

### Derivations (pure, tested)

- `app/hud_state.hpp`: `HudStateInput hudStateInputFrom(SessionView const& view, ShellHudInputs const& shell)` where `ShellHudInputs` carries what only the shell knows: `app_mode`, `pending_suit_type`, `fps`, `max_fps`, `layout`, `crosshair`, `keys`, `weapon_keys`, `key_labels`, `show_debug_panel`, `overview*` pointers, `modal_open`, `speed_unit`, `bar_stat_visible`, `fov_deg`, `spectating`, `followed`. Everything else (`snapshot`, `timing`, `ping`, `live_owned_mines` (counted from `view.deployables`), `match`, `local_team` (`view.local.server_team`), `flags`, `announcements`, `event_log`, `hide_melee_slot`/`hide_arm_slot` (from `view.tutorial`)) comes from the view. `buildHudState` unchanged.
- `app/ego_context.hpp`: `egoContextFrom(SessionView const&, std::optional<Vec3d>)` — the same rule over `view.local`.
- `ui/session_derivations.hpp` (`:session_derivations`, deps `render:api`, `world`, `physics:types`, and the `app:session_view` types — since `ui` may not depend on `app`, the view's *sub-types* used here (`PlayerTag`, `PlayerScore`, `ChatLineTag`, `MatchEventTag`, `SessionInfo`) move to a new leaf `render/session_types.hpp` in `render:api` (SDL-free data, like `view_state.hpp`), which both `app` and `ui` may include. `SessionView` itself stays in `app`.
  - `ui::scoreRowsFrom(stats, roster, bot_suit_memory, others)` → the joined, sorted `ScoreRow`s (today's `main.cpp:2889` block; bot naming rule kept).
  - `ui::chatOverlayLinesFrom(chat, roster, viewer_team, now_ns)` → lines with sender colour/scope colour/alpha (today's `:2252–2300` block; `chatLineColor` stays in `render/visuals.hpp` and is passed as a function pointer, the `entity_effects` precedent).
  - `ui::eventLogFrom(events, roster, viewer, now_ns, speed_unit)` and `ui::announcementsFrom(events, roster, viewer_team, now_ns)` (the plan-3 composition moved out of `main.cpp`).
- `app/tutorial_shell.hpp`: `class TutorialShell { TutorialShellActions update(SessionView const&, ShellEvents const&); TutorialAppState appState() const; }` — `ShellEvents` = {chat line sent (text), key walkthrough finished, view kind}; `TutorialShellActions` = {open key picker, write completion, write player config, force 2D view, hide melee/arm}. `main.cpp` applies actions; the class holds `name_answered`, `player_name`, `keys_configured`, `completion_written`. Tested without SDL.

### main.cpp after

- Declares one `SnapshotBuffer<SessionView>`; per frame `auto view = session_view_buffer.readShared();` then `hudStateInputFrom(*view, shell)`, `egoContextFrom(*view, ...)`, `scoreRowsFrom(...)`, `chatOverlayLinesFrom(...)`, `tutorial_shell.update(*view, events)`; the map-swap block reads `view->session.map_name`; the spawn screen reads `view->spawn_markers`, `view->team_count`.
- Target: `main.cpp` under 2 000 lines; no `SnapshotBuffer` read for game state other than the one.

### Threads

- Publishing cadence unchanged (per physics tick / per client tick); the main thread reads the latest. No new locks; `SnapshotBuffer` semantics unchanged.

### Numbers

None new.

### Public API sketch

```cpp
// app/session_view.hpp
/// \brief Everything the render thread may know about the game this tick (see Design). Every
///   pointer member is non-null after the first publish (empty vectors, not null).
struct SessionView { ... };
/// \brief Accumulates the pieces a thread main knows and publishes one consistent SessionView.
/// \detail `setWorld` splits the world by `local_agent_id` exactly as `publishWorld` did (id
///   match, never vector front; render offset added to the published local position only);
///   the rarely-changing vectors keep their previous shared_ptr until set again. `publish` copies
///   the current view into a fresh shared_ptr. Not thread-safe; one builder per producing thread.
class SessionViewBuilder {
   public:
    void setWorld(WorldState const& world, std::uint64_t local_agent_id, Vec3i const& offset_mm,
                  ui::BodilessKind bodiless_kind, std::uint8_t server_team);
    void setRoster(std::vector<PlayerTag> roster);
    void setStats(std::vector<PlayerScore> stats);
    void setSpawnMarkers(std::vector<SpawnMarkerTag> markers);
    void setMatch(MatchViewState match);
    void setChat(std::vector<ChatLineTag> lines);
    void setSession(SessionInfo info, std::uint8_t team_count);
    void setPing(NetworkPing ping);
    void setTiming(PhysicsTickTiming timing);
    void setHit(HitConfirmation hit);
    void setTutorial(std::optional<ui::TutorialView> view);
    [[nodiscard]] SessionView const& current() const;
    void publish(SnapshotBuffer<SessionView>* out);
};

// app/hud_state.hpp
/// \brief `HudStateInput` from the published view plus the shell-only inputs (see Design).
///   `live_owned_mines` counts `view.deployables` with kind k_mine, owner == local agent,
///   hitpoints > 0; `local_team = view.local.server_team`; tutorial visibility from
///   `view.tutorial`. Pure.
[[nodiscard]] HudStateInput hudStateInputFrom(SessionView const& view, ShellHudInputs const& shell);

// app/ego_context.hpp
/// \brief As before, over `view.local`. Pure.
[[nodiscard]] EgoContext egoContextFrom(SessionView const& view, std::optional<Vec3d> nearest_face_normal);

// ui/session_derivations.hpp
/// \brief The scoreboard rows: stats joined with the roster by agent id (bots named
///   "bot_<suit>" from `others`, then `bot_suit_memory`, else "agent <id>"), sorted by
///   `scoreRowBefore`. Pure.
[[nodiscard]] std::vector<ScoreRow> scoreRowsFrom(std::vector<PlayerScore> const& stats,
    std::vector<PlayerTag> const& roster, std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, SuitType> const& bot_suit_memory);
/// \brief Chat overlay lines newest-last with sender name, sender colour, scope colour (via
///   `scope_color`) and alpha by age (hold/fade constants). Pure.
[[nodiscard]] std::vector<ChatOverlayLine> chatOverlayLinesFrom(std::vector<ChatLineTag> const& chat,
    std::vector<PlayerTag> const& roster, std::uint8_t viewer_team, std::int64_t now_ns,
    ScopeColorFn scope_color);
/// (eventLogFrom / announcementsFrom: the plan-3 composition, same inputs + now_ns.)

// app/tutorial_shell.hpp
/// \brief The shell half of the tutorial (name capture, keys latch, completion), a pure state
///   machine over the published view and the shell's events; the director stays on the physics
///   thread. `update` is called once per frame; actions are applied by the caller.
class TutorialShell { ... };
```

## Acceptance criteria

- `SessionView`/`SessionViewBuilder` exist; the three thread mains take one `SnapshotBuffer<SessionView>*` for session→render data; `publishWorld` and the seventeen replaced buffers are gone from `session.hpp` and `main.cpp`.
- `hudStateInputFrom`, `egoContextFrom(SessionView)`, `scoreRowsFrom`, `chatOverlayLinesFrom`, `eventLogFrom`, `announcementsFrom`, `TutorialShell` are unit-tested without SDL.
- `main.cpp` reads game state from the one view only; the tutorial shell state lives in `TutorialShell`.
- `ui` does not depend on `app` (`scripts/dependency-graph.sh --check` green); `render/session_types.hpp` is in `render:api`.
- Behaviour unchanged: the tutorial completes end to end; host + client play, chat, scoreboard, event log, map change, spectator follow all work as before (playtest); `bazel test //...` green.

## Test contract

- `SessionViewBuilder`: `setWorld` splits by id (local not at the vector front), offset applied to the local copy only, bodiless view when the id is absent; unset rarely-changing members are empty non-null vectors; `publish` twice without `setRoster` between → same roster pointer; after `setRoster` → a new one.
- `hudStateInputFrom`: `live_owned_mines` counting (own/other owner, dead mine); `local_team` from `server_team`; tutorial flags from a present/absent `tutorial`; shell inputs copied through.
- `egoContextFrom(SessionView)`: the existing `ego_context_test` cases over the wrapped view.
- `scoreRowsFrom`: roster name wins; bot naming fallbacks in order; ordering by `scoreRowBefore`.
- `chatOverlayLinesFrom`: sender colour from the roster; scope colour via the injected function; alpha 1 within hold, 0 past hold+fade; unknown sender → "agent <id>"; `k_server_chat_agent_id` → "server".
- `TutorialShell`: name captured from the first chat line that `tutorialNameFromChat` accepts, once; keys latch; completion action emitted exactly once when the director's view reports completion; no action outside the tutorial.
- Smoke: `net_session_test`-style host + client where the client's thread publishes a `SessionView`; assert it carries the roster, stats and a chat line after the host posts one.
- Must not be tested: `main.cpp` (no seam), line counts, pointer identity beyond the "unchanged until set" rule.

## Playtest steps

1. `./play --tutorial`: the whole course, name prompt via chat, key walkthrough, completion written (`tutorial_completed = 1`).
2. `./play --host` + a joiner: HUD bars, scoreboard, chat, event log, team borders in the viewer's team colour, spectator F5/F6/F7 follow HUD, `/map` change — all as before this plan.
3. Wrong: any stale/frozen HUD element (a buffer left unpublished), or the tutorial not reacting to chat.

## Sequencing

1. `render/session_types.hpp` (move `PlayerTag`, `PlayerScore`, `ChatLineTag`, `MatchEventTag`, `MatchViewState`, `SessionInfo`, `SpawnMarkerTag`, `HitConfirmation` out of `session.hpp`; `session.hpp` includes it). Green, no behaviour change.
2. `app/session_view.hpp` + builder + tests; thread mains publish it *in addition to* the old buffers. Green.
3. `ui/session_derivations` + `hudStateInputFrom` + `egoContextFrom(SessionView)` + tests; `main.cpp` switched to them, old reads deleted one group at a time (world → roster/stats → chat/match → session info/markers). Green after each group.
4. `TutorialShell` + tests; `main.cpp` tutorial blocks replaced. Green.
5. Remove the old buffers from the thread-main signatures and `publishWorld`; `scene_viewer` on the builder. Green; dependency check; playtest.

Runs alone (after plans 1–6 have merged).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none real beyond builder ownership).
- [x] Every number has a source (none new).
- [x] No new dependency edge violates MAP.md: `ui` → `render:api` (existing) for the moved types; `app` → everything (existing).
- [x] Simulation invariants untouched (session→render hand-off only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
