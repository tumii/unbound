# PLAN-minimap-spot-ping: a shrinking ping and a 2 Hz pulse on the minimap when an enemy is spotted

Status: ready
Pair: normal
Backlog source: none (the draft was given in the planning session; see PLAN-minimap-heading-zoom-symbols's Goal)
Concept sources: guidance/unbound - gunplay.csv row `idea`: "marking enemies helps your team in positioning, focus fire etc. (marked enemies are visible on minimap for like 2[s])"; guidance/unbound - hud.csv row `minimap`: "freely scaleble, same view as spectator top-view but ofc. only known objects are shown." (no deviation or under-playtest file touches either)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of three plans from one draft. It starts after **both** `PLAN-minimap-heading-zoom-symbols` (it edits the same `drawMinimapElement` and `minimap_layout.*`) and `PLAN-spot-target-on-chat-line` (it reads `ChatLineTag::spotted_agent`) have landed.

## Goal

The draft, verbatim:
> if an enemy is spotted, there shall be a "ping" animation (circle centered on the spotted enemy of radius 100m, getting smaller and smaller until it collapses on the enemy's symbol; ping is in spotting player's laser color and spotted enemy pulses with 2 Hz in that color during the ping animation (2s)

A spot callout becomes visible where it matters: the team sees on the minimap who was spotted, where, and by whom (by colour). The 2 s matches the concept row's "visible on minimap for like 2[s]".

## Scope

- In:
  - `HudState::spot_pings`, built each frame by `shell::spotPingsFrom` from the published chat ring. One ping per spot callout line, with the spotter's laser colour from `sceneAgentColors(...).player`, the colour the wrist laser beam draws in (`app/preview_overlays.hpp:122`).
  - The HUD minimap, for each active ping whose target is on the minimap:
    - a ring centred on the target, starting at 100 m world radius and shrinking linearly over 2 s down to the target's symbol radius, in the ping colour;
    - the target's symbol drawn in the ping colour instead of its team colour during the "on" half of each 2 Hz period.
  - Pure ping math in `render/minimap_layout`: active, radius, pulse.
- Out:
  - Pings on the 3D map-select, the 2D bird's-eye, the 3D world or the compass.
  - Sounds.
  - A ping for a target the viewer does not see on the minimap (it is not drawn).
  - Scene-viewer support (it has no chat ring; follow-up if art review wants screenshots).
  - Changing who receives spots or the spot cooldowns (`rules/spotting.hpp`).

## Current state

- After `PLAN-spot-target-on-chat-line`: `ChatLineTag{from_agent, scope, text, received_at_ns, spotted_agent}` (`render/session_types.hpp`). `spotted_agent` is set exactly on spot callout lines. The ring is published as `SessionView::chat` (`shell/session_datums.hpp:369`, at most `k_max_chat_backlog` = 16 lines). `received_at_ns` is on the session's steady-clock epoch. `app/main.cpp:1549` ages the chat overlay against `frame.epoch_now_ns` ("never `now_ns`").
- Who receives a spot line: the spotter's team and spectators (`GameServer::chatVisibleTo`; `ui/session_derivations.hpp:83` notes spectators see every team's line). Spots exist only in team modes (`GameServer::spotLines`).
- A spot makes the target laser-tracked for the spotter's side (`visibility/knowledge.hpp:63` `laserTrackedAgents`), so the target is normally an `OverviewAgent` of the viewer's frame.
- `app/main.cpp:1829` builds `hud_state` (non-const) from `hudStateInputFrom(*view, out.frame.hud)`. `:1846` builds `FrameScene scene = shell::buildAssembledScene(out.frame, shell.palette)`. `:1940` calls `renderer->drawFrame(scene, hud_state, shell.palette)`.
- `render/renderer_api.hpp:557` `sceneAgentColors(scene, palette, agent_id, team_id)` gives the drawn colour roles of any agent, with a fallback to the team's roles for an agent not in the scene. `.player` is the laser colour.
- `HudState` lives in `render/view_state.hpp` (target `//src/unbound/render:api`). It cannot name `RenderColor` (`renderer_api.hpp` includes `view_state.hpp`; see the `SegmentColor` remark at `view_state.hpp:152`), so a colour in `HudState` uses `unbound/common/color.hpp`'s `Color` (u8 RGBA).
- Minimap drawing after `PLAN-minimap-heading-zoom-symbols`:
  - `render/hud.cpp` `drawMinimapElement` uses `minimapFrame` → `frame.view` (rotation included).
  - `drawMinimapAgent` calls `drawOverviewAgentSymbol(..., team_effect, ...)`; `team_effect` is both the fill and the sparse ring colour.
  - Symbol half-extent: `overviewAgentRadiusPx`.
  - Symbol scale: `overviewSymbolScale` of the configured rect.

## Design

- **Numbers** (all in `render/minimap_layout.hpp`, from the draft):
  - `k_spot_ping_duration_ns = 2'000'000'000` (2 s).
  - `k_spot_ping_radius_mm = 100'000.0` (100 m).
  - `k_spot_ping_pulse_period_ns = 500'000'000` (2 Hz).
  - Ring line: `1.5 * scale` px (engineering choice: the FOV ray's width).
- **Pulse rule:** "on" during the first half of each period, so 4 flashes in 2 s, starting on.
- **Ring radius:** `max(symbol_radius_px, k_spot_ping_radius_mm * (1 - age / duration) * pixels_per_mm)`. Linear in world metres, so it reads the same at every zoom. It ends exactly on the symbol.
- **Data:** `struct HudSpotPing { std::uint64_t spotter; std::uint64_t target; std::int64_t age_ns; Color color; }` and `std::vector<HudSpotPing> HudState::spot_pings` in `render/view_state.hpp`. `buildHudState`/`hudStateInputFrom` leave it empty; `main.cpp` fills it after the scene exists. That is the same "filled after build" shape as `hud_state.death_prompt` at `main.cpp:1845`.
- **Builder:** `shell::spotPingsFrom` in a new target `//src/unbound/shell:spot_pings` (`shell/spot_pings.hpp`/`.cpp`; deps `//src/unbound/render:api`, `//src/unbound/world:color_palette`).
  - It does not filter by duration: shell may not depend on `render:minimap_layout`, and the ring holds at most 16 lines. The drawer applies `spotPingActive`.
  - The spotter's team for the colour fallback is its `PlayerScore::team_id` from `stats`, else `local_team`.
  - `RenderColor` → `Color`: each channel `lround(clamp(c, 0, 1) * 255)`, alpha 255.
- **Main loop:** `app/main.cpp`, right after `scene` is built: `hud_state.spot_pings = unbound::shell::spotPingsFrom(*view->chat, *view->stats, hud_state.local_team, scene, shell.palette, frame.epoch_now_ns);`. `//src/unbound/app:main`'s deps gain `//src/unbound/shell:spot_pings` (`app -> *` allowed).
- **Draw** (`drawMinimapElement`):
  - The active ping per target is the one with the smallest `age_ns` among those with `spotPingActive`.
  - Each agent whose id has an active ping and `spotPingPulseOn(age)` draws with `team_effect` = that ping's colour (fill, or ring when sparse); otherwise as before.
  - After all agents, for each active ping whose target is in `frame.agents`: `AddCircle(target screen point, spotPingRadiusPx(age, view.pixels_per_mm, overviewAgentRadiusPx(target suit, view, font)), colour, 0, 1.5 * scale)`.
  - Skipped when `round` and the target lies outside the field (same rule as shots).
  - Rotation needs nothing extra (the centre comes from `overviewToScreen`).
- **Dependency edges:**
  - `shell:spot_pings → render:api` (`shell -> render:api` exists).
  - `→ world` (`shell -> world` exists).
  - `app → shell` (`app -> *`).
  - No new rule line.

### Public API sketch

`render/view_state.hpp`:

```cpp
/// \brief One spot callout the minimap animates: `spotter` spotted `target` `age_ns` ago
///   (negative never occurs: shell::spotPingsFrom drops lines from the future); `color` is the
///   spotter's laser colour (sceneAgentColors(...).player), opaque.
struct HudSpotPing {
    std::uint64_t spotter = 0;
    std::uint64_t target = 0;
    std::int64_t age_ns = 0;
    Color color{255, 255, 255, 255};
};

    /// \brief This frame's spot callouts in chat order, oldest first (shell::spotPingsFrom); may
    ///   hold pings past render::k_spot_ping_duration_ns -- the minimap draws only active ones.
    ///   Left empty by buildHudState; the app fills it once the frame's scene exists.
    std::vector<HudSpotPing> spot_pings;
```

`shell/spot_pings.hpp`:

```cpp
/// \brief The spot pings of one frame from the published chat ring.
/// \detail One HudSpotPing per `chat` line with `spotted_agent` set and `received_at_ns <=
///   now_ns`, in `chat` order: `spotter = from_agent`, `target = *spotted_agent`, `age_ns =
///   now_ns - received_at_ns`, `color` = `sceneAgentColors(scene, palette, from_agent, team)
///   .player` converted channel by channel as `lround(clamp(c, 0, 1) * 255)` with alpha 255, where
///   `team` is the `team_id` of the first `stats` row whose `agent_id` is `from_agent`, else
///   `local_team`. Lines without `spotted_agent`, and lines stamped after `now_ns`, give nothing.
///   No age cap (the minimap applies render::spotPingActive). Pure.
/// \pre `now_ns` and every `received_at_ns` are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudSpotPing> spotPingsFrom(std::vector<ChatLineTag> const& chat,
                                                     std::vector<PlayerScore> const& stats,
                                                     std::uint8_t local_team,
                                                     FrameScene const& scene,
                                                     ColorPalette const& palette,
                                                     std::int64_t now_ns);
```

`render/minimap_layout.hpp`:

```cpp
/// \brief How long a spot ping runs (the draft's 2 s).
inline constexpr std::int64_t k_spot_ping_duration_ns = 2'000'000'000;
/// \brief The ping ring's world radius at age 0 (the draft's 100 m).
inline constexpr double k_spot_ping_radius_mm = 100'000.0;
/// \brief One on/off cycle of the spotted symbol's pulse (the draft's 2 Hz).
inline constexpr std::int64_t k_spot_ping_pulse_period_ns = 500'000'000;

/// \brief Whether a ping of `age_ns` is running: `0 <= age_ns < k_spot_ping_duration_ns`. Pure.
[[nodiscard]] bool spotPingActive(std::int64_t age_ns);

/// \brief The ping ring's screen radius: `max(symbol_radius_px, k_spot_ping_radius_mm * (1 - f) *
///   pixels_per_mm)` with `f = clamp(age_ns / k_spot_ping_duration_ns, 0, 1)` -- 100 m at the
///   view's scale at age 0, shrinking linearly, never inside the target's symbol, exactly
///   `symbol_radius_px` from the duration on. Non-increasing in `age_ns`. Pure.
/// \pre pixels_per_mm >= 0; symbol_radius_px >= 0.
[[nodiscard]] float spotPingRadiusPx(std::int64_t age_ns, double pixels_per_mm,
                                     float symbol_radius_px);

/// \brief Whether the spotted symbol shows the ping colour now: `spotPingActive(age_ns)` and
///   `age_ns % k_spot_ping_pulse_period_ns < k_spot_ping_pulse_period_ns / 2` -- on first, 4
///   on-phases over the duration. Pure.
[[nodiscard]] bool spotPingPulseOn(std::int64_t age_ns);
```

`render/hud.hpp`, the `drawHudLayout` minimap sentence gains:
"For each `hud_state.spot_pings` entry with render::spotPingActive whose `target` is an agent of the overview (the youngest such ping per target): a ring centred on the target, radius render::spotPingRadiusPx(age, the frame's pixels_per_mm, the target's overviewAgentRadiusPx), `1.5 * scale` px, in the ping's `color`, drawn over every symbol; and while render::spotPingPulseOn(age) the target's symbol takes the ping's `color` in place of its team colour."

### Blast radius

Of 1565 targets:

| Header | Target | rdeps |
|---|---|---|
| `render/view_state.hpp` | `//src/unbound/render:api` | 200 |
| `render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 20 |
| `render/hud.hpp` | `//src/unbound/render:hud` | 17 |
| `shell/spot_pings.hpp` | new | 0 |

- `view_state.hpp` takes one struct and one member, API-stable. It is step 1 alone.
- Size: 10 files (`view_state.hpp`, `minimap_layout.hpp`/`.cpp`, `hud.hpp`/`.cpp`, `shell/spot_pings.hpp`/`.cpp`, `shell/BUILD.bazel`, `app/main.cpp`, `app/BUILD.bazel`) in 3 modules (render, shell, app). About 70 coder turns.

### Derived data

None: no wire, snapshot, kernel, replay or map change (the wire change is `PLAN-spot-target-on-chat-line`'s).

## Acceptance criteria

- `HudState::spot_pings` and `HudSpotPing` exist as sketched. `buildHudState` leaves `spot_pings` empty. `app/main.cpp` assigns it from `shell::spotPingsFrom` after `buildAssembledScene` and before `drawFrame`.
- `spotPingsFrom`:
  - gives one ping per spot line, in chat order, with `age = now − received`;
  - gives none for a line without `spotted_agent` or stamped after `now`;
  - colours each ping with the spotter's `sceneAgentColors(...).player`, both for a spotter in `scene.agents` and for one absent from the scene (team fallback through `stats`, else `local_team`).
- `spotPingActive` is true on `[0, 2 s)` only.
- `spotPingRadiusPx` equals 100 m × ppm at age 0 when that exceeds the symbol radius, and equals the symbol radius at and after 2 s. It is non-increasing in age.
- `spotPingPulseOn` is on at 0, off at 250 ms, on at 500 ms, off at 1750 ms and off at 2 s; 4 on-phases in all.
- `drawMinimapElement` draws the ring and the pulse as the `hud.hpp` sentence states (read in `hud.cpp`).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not pin the duration, the 100 m, the pulse period or the line width as literals. State the relations against the constants.

- `spotPingActive`: `-1`, `0`, `k_spot_ping_duration_ns - 1`, `k_spot_ping_duration_ns`.
- `spotPingRadiusPx`:
  - Classes: ppm 0 (symbol radius); a ppm where `k_spot_ping_radius_mm * ppm` is above the symbol radius; one where it is below (always the symbol radius).
  - Age 0, half the duration (half the start radius when that is above the symbol), duration − 1, duration, 2 × duration, a negative age (treated as 0 by the clamp).
  - Monotonic over a sweep.
- `spotPingPulseOn`:
  - Boundaries at `period / 2 − 1`, `period / 2`, `period − 1`, `period`.
  - The count of on-phases over `[0, duration)` sampled every 1 ms is `duration / period`.
  - False at `duration` and at `-1`.
- `spotPingsFrom` (new `shell/spot_pings_test.cc`):
  - Classes: an empty ring; a non-spot line only; a spot line from an agent in `scene.agents` (colour = that agent's `colors.player`); a spot line from the ego with a body (`scene.ego_colors.player`); a spotter absent from the scene with a `stats` row of team 2 (colour = `paletteTeam(palette, 2)`'s player role); absent from the scene and from `stats` (team = `local_team`); a line stamped after `now_ns` (dropped); two spot lines (order kept).
  - The colour assertion compares against the documented conversion of `sceneAgentColors(...).player`, not literals.
- Smoke (new `app/spot_ping_smoke_test.cc`). It lives in `app` because only `app -> *` may reach `session`, `shell` and `render:minimap_layout` together.
  - Run the published path the app uses: `publishChatLine(ChatLine{spotter, k_team, "Spotted …", spotted_agent = target}, t, &ring, &builder)` (session/session_feed.hpp).
  - Then `spotPingsFrom` over the builder's published chat with a `FrameScene` holding the spotter and `now = t + 500 ms`. Expected: one ping with `age_ns == 500 ms`, the spotter's `colors.player` colour, `spotPingActive(age)`, `spotPingPulseOn(age)`, and `spotPingRadiusPx` strictly between the symbol radius and `k_spot_ping_radius_mm * ppm` for a ppm where the latter is larger.
  - At `now = t + 2 s` the ping is still returned but `spotPingActive` is false.

## Playtest steps

- **P-HUD-50 Spot ping on the minimap.** `./play --host`, 3D, `/force map rolling_hills_1600x1600`, `/force mode tdm`, you on team 1, `/force bot spawn 2 2 m`; a second client `./play --connect 127.0.0.1` joins team 1. Default HUD, then ` range=300` on `hud_element_14`. 1280×720 and 1920×1080.
  - On the host, hold the marker laser (`bind_marker_laser`, default Mouse Middle) on an enemy until the "Spotted …" team line appears.
  - On both clients a ring in the host's laser colour appears around that enemy on the minimap. It shrinks over about 2 s onto the enemy's symbol. The symbol flashes 4 times in that colour, then returns to its team colour.
  - Lasering the same enemy again within 5 s gives no new ping (target cooldown).
  - The enemy client and a teamless match show nothing.
  - Wrong: the ring in the team colour instead of the laser colour, a ring that ends inside or far outside the symbol, a pulse slower or faster than about 2 per second, a ping on the enemy team's minimap.
  - Over-corrected: a ring that keeps showing after the symbol stops flashing.

## Sequencing

1. `render/view_state.hpp`: `HudSpotPing` (include `unbound/common/color.hpp`) and `HudState::spot_pings`. One commit; green (nothing reads it).
2. `render/minimap_layout.hpp`/`.cpp`: the three constants and three functions. One commit.
3. `shell/spot_pings.hpp`/`.cpp` with the `shell/BUILD.bazel` target; `app/main.cpp` call and `app/BUILD.bazel` dep. One commit.
4. `render/hud.cpp` `drawMinimapElement`/`drawMinimapAgent`: pulse colour and ring; `render/hud.hpp` Doxygen sentence. One commit.

Cannot run in parallel with `PLAN-minimap-heading-zoom-symbols` (same `hud.cpp`/`minimap_layout.*`) and needs `PLAN-spot-target-on-chat-line`'s `ChatLineTag::spotted_agent`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the draft; ring width an engineering choice), and every criterion was recomputed from them (4 on-phases = 2 s / 500 ms).
- [x] Every "Current state" claim is cited from code read for this plan (post-plan-1/2 state named as such).
- [x] No geometric premise beyond a world-radius ring through the existing `overviewToScreen`; no derived data.
- [x] Playtest ID P-HUD-50 free (after P-HUD-48/49 of plan 1); no scene shots; no "with tests" in coder steps.
- [x] No new dependency rule; no include cycle (`view_state.hpp` uses `Color`, not `RenderColor`).
- [x] Blast radius filled in; the shared-header edit is its own step; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
