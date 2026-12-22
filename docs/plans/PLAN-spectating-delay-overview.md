# PLAN-spectating-delay-overview: the browser overview shows the match `spectator_delay_s` late

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "preview (browser mini overview): shall have pure spectator latency."
Concept sources: guidance/unbound - spectating.csv row "overview: like above but just show minimap version of game-play, for mobile-clients or as second overview for casters etc.". Runway `PLAN-RUNWAY-spectating.md` decision D18.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Anyone can ask a server for its overview without joining, so today the browser's watch view is a way round the spectator delay. After this plan it answers with the match as it was `spectator_delay_s` ago. In duel and slice wars, where nobody is delayed, it stays live (developer, 2026-12-21).

## Scope

- In:
  - `session/overview_log`: the last minutes of overview frames, with each frame's terrain;
  - both hosting sessions answer `k_overview_request` and `k_overview_terrain_request` through it;
  - `GameHost::matchDelayed`.
- Out:
  - The browser page and the wire format.
  - A countdown in the browser: until the first frame is due, the answer is a frame without agents, shots, blasts or flags.
  - Reading L2a's ring: decoding up to 100 batches per query on the host thread costs more than keeping small frames.

## Current state (read at 4785ed181 on `feature/spectating`)

- **Responders:** `src/unbound/session/host_session.cpp:211-230` and `src/unbound/session/dedicated_server.cpp:140-165` hold the same code:
  - the overview answers `encodeOverview(buildOverviewFrame(host.state(), *active_map, std::nullopt))` per query;
  - the terrain is built once per `host.mapGeneration()`, and answered as encoded bytes.
- Responders run inside `host.poll()`, on the host's thread.
- `buildOverviewFrame(world, map, viewer)` and `OverviewFrame{tick_ns, map_width_mm, map_depth_mm, agents, shots, blasts, flags, beams}`: `src/unbound/overview/overview.hpp`. `encodeOverview`: `src/unbound/net/messages.hpp`.
- The page (`src/unbound/serve/config_page/config_page.html:2664`, `pollOverview`) asks for the terrain once per watch and then polls the overview.
- `GameHost::spectatorDelay()` returns the delay; `ladderRounds(m_server.match())` is the ladder-mode test `GameServer::isQueueEntrant` uses.

## Design

1. **`GameHost::matchDelayed()`**: `spectatorDelay() > 0` and not a ladder mode. L1c's `joinerDelayed` uses it for its own mode test.
2. **`OverviewLog`** keeps an encoded frame every `k_overview_log_period_ticks` (10 ticks, 100 ms) for the delay plus 1 s, each with a shared pointer to its map's encoded terrain. It answers both queries.
3. **Both sessions** own one `OverviewLog`, built with `serve_settings.spectator_delay_s`, and call `log.tick(host.state(), *active_map, host.mapGeneration())` after each `host.tick()`. Their responders become `log.overview(host.matchDelayed(), host.state(), *active_map)` and `log.terrain(...)`. The duplicated terrain cache goes.
   With delay 0 the log records nothing and answers live, as today.
4. **The terrain** answered while delayed is that of the frame that is due, so a watch opened just after a map change shows the old map's frames on the old map's terrain.

5. **Nothing younger than the delay shows, neither in an answer nor in when it changes.** Frames are kept on a fixed period of `tick()` calls, never because something happened, and an answer goes out only when asked. While delayed, only two things may come from the live match: the map (size and terrain) of an answer for which no frame is due yet, and whether the mode is a ladder mode. Both are known live anyway: `ServerInfoData` gives anyone the map's name, and every joiner's match state gives the mode, also a delayed one's. Do not put a live tick, count or flag state into the empty frame.

### Public API sketch

`src/unbound/session/overview_log.hpp` (new, target `//src/unbound/session:overview_log`; deps `//src/unbound/net:messages`, `//src/unbound/overview`, `//src/unbound/world:map_data`, `:overview_terrain_build`, `//unbound/state:world`):

```cpp
/// \brief How often a delayed server keeps an overview frame, in ticks.
inline constexpr std::int64_t k_overview_log_period_ticks = 10;

/// \brief Answers a server's out-of-band overview queries, live or as the match was a while ago.
class OverviewLog {
   public:
    /// \brief An empty log for a delay of `delay_s` seconds; with 0 it never records.
    /// \pre delay_s >= 0.
    explicit OverviewLog(int delay_s);

    /// \brief Notes one host tick; every k_overview_log_period_ticks-th call, the first included,
    ///   keeps buildOverviewFrame(world, map, nullopt) and the map's terrain. Frames that no later
    ///   query can need are dropped. Nothing with a delay of 0.
    void tick(WorldState const& world, GameMap const& map, std::uint32_t map_generation);

    /// \brief The k_overview datagram to answer with.
    /// \detail Not `delayed`: the frame of `world` now. `delayed`: the newest kept frame that is at
    ///   least the delay old (counted in tick() calls); when none is, a frame with `world`'s map
    ///   size, tick 0 and no agents, shots, blasts or flags.
    [[nodiscard]] std::vector<std::byte> overview(bool delayed, WorldState const& world,
                                                  GameMap const& map) const;

    /// \brief The k_overview_terrain datagram to answer with: the terrain of the frame overview()
    ///   answers with; `map`'s when that is the live or the empty one. Built once per map
    ///   generation.
    [[nodiscard]] std::vector<std::byte> terrain(bool delayed, GameMap const& map,
                                                 std::uint32_t map_generation);
};
```

`src/unbound/server/game_host.hpp`:

```cpp
    /// \brief Whether this match is shown late to those who may not see it live: spectatorDelay()
    ///   > 0 and the mode is not a ladder mode (duel, slice wars), where every joiner is an entrant.
    [[nodiscard]] bool matchDelayed() const;
```

### Blast radius

`//src/unbound/server:game_host` 93 dependents, `//src/unbound/session:host_session` 20; the new header 0.
Files: `overview_log.hpp`, `.cpp`; `session/BUILD.bazel`; `host_session.cpp`; `dedicated_server.cpp`; `game_host.hpp`, `.cpp`. That is 7 files, about 40 coder turns.

### Derived data

None.

## Acceptance criteria

1. With delay 0, or in duel or slice wars, both queries answer byte for byte as before.
2. With a delay in any other mode, no answer holds anything of the last `spectator_delay_s` seconds.
3. After a map change, delayed answers give the old map's frames and terrain until the delay has passed, then the new map's.
4. A mode change from duel to ctf answers late at once, from frames kept during the duel.
5. The log's memory stops growing after the delay plus 1 s.
6. `bazel test //...` is green.

## Test contract

- **`OverviewLog`:** delay 0; not delayed with a delay set; the first query on an empty log; one tick before and at the moment the first frame is due; the newest due frame is chosen; a map change inside the window; frames dropped after the window; the terrain built once per generation (equal bytes, no count asserted).
- **No leak, by comparison:** two logs on the same map get the same worlds up to a tick T, and different ones after it (one with a kill, a shot, a blast and a flag grab, the other without). Asked with `delayed` after every tick, both give byte-equal overviews and terrains until the delay after T has passed; the same from the first tick on, while no frame is due.
- **`matchDelayed`:** delay 0; ctf; duel; slice wars.
- **Smoke:** a dedicated server thread with delay 1 s and bots, queried over UDP as the browser panel does: first an empty frame, then a frame whose `tick_ns` is at least 1 s behind the host's.
- **Must not be tested:** the period, or frame sizes.

## Playtest steps

`P-SPEC-06`, the browser overview.
- **Settings:** the server of `P-SPEC-04`; `./play --configure`, play tab, the server's address, "watch".
- **Do:** compare the overview with a playing client's minimap while that player flies across the map.
- **Correct:** the dot follows the same path 15 s later.
- **Wrong:** it moves at the same moment, or the overview stays empty after 20 s.

It supersedes no step.

## Sequencing

1. `matchDelayed`, used by `joinerDelayed`.
2. `overview_log`.
3. Both sessions.
4. `bazel test //...`.

Each step builds on its own. It needs L1b (the setting in `ServeSettings`) and L1c, not L2a, L2b or L3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief`.
- [x] Numbers: 100 ms per frame is a planner's choice, finer than a minimap needs; memory is 3000 frames for 300 s, at most a few KB each (the frame's lists are capped so that a datagram fits one send).
- [x] Every "Current state" claim is cited from code read at 4785ed181; L1b and L1c from their plans.
- [x] No probe needed.
- [x] Playtest step `P-SPEC-06` is free on the branch.
- [x] New edges `session -> net, overview, world, state` are allowed.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
