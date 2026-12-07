# PLAN-minimap-rail-beam: rail shots draw as beams on the minimap for as long as the 3D beam

Status: ready (after PLAN-ended-round-state and PLAN-beam-fire-origin land)
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature (staying for the same time, giving higher minimap visibility for snipe positions)". Third of three plans: PLAN-ended-round-state, PLAN-beam-fire-origin, this plan.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... replace throwing arm with a) railgun (nigh-hitscan, only 3/4/5 shots) ..."; guidance/unbound - weapons - public summary.csv row 69 "railgun, as many shots as grenade slots, shots special reeeealy fast projectile"; guidance/unbound - hud.csv row 15 "minimap, freely scaleble, same view as spectator top-view but ofc. only known objects are shown." No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A railgun shot today is almost invisible on the minimap: the slug flies 500 m in at most 0.1 s, so the minimap's per-frame shot dot shows it for a few frames or not at all, while the 3D world shows a bright beam for 1.5 s.
After this plan the overview (`OverviewFrame`, what every top-down view reads) carries each recent rail shot as a beam from its fire origin to where it ended. The HUD minimap draws it in the 3D beam's colour and fade, so a sniper's position reads from the minimap as well as from the world.
The beams are built without per-frame state, by `buildOverviewFrame`, from the live rounds and the session's ended rounds. The ended rounds carry the true fire origin once PLAN-beam-fire-origin lands.

## Scope

- In:
  - `OverviewBeam`, `OverviewFrame::beams`, `OverviewSource::ended_rounds`, and `buildOverviewFrame` building beams from live and ended beam-kind rounds.
  - `shell/frame_assembly.cpp` passes the session's ended rounds.
  - The HUD `minimap` element draws beams under its `shots` key, clipped to the field on round frames, and skips the dot of a beam-kind shot.
  - `render::clipSegmentToConvexPolygon`.
  - The overview codec's doc states that beams are not encoded.
- Out (non-goals and follow-ups):
  - No marker at the muzzle (developer decision: line only).
  - Beams are not encoded on the overview wire (`net/messages` `encodeOverview`), so the browser watch view shows none. The server-side build (`buildOverviewFrame(WorldState, ...)`) has no ended rounds, so it would only ever carry live slugs. Follow-up: a server-side `RoundLedger` feeding the browser overview plus a wire field.
  - The 2D bird's-eye (`render/renderer.cpp:291`) and the 3D map-select/top view (`render/renderer3d_impl.cpp:1466`) keep drawing `frame.shots` as before (rail rounds as dots). Follow-up: draw `frame.beams` there too.
  - The scene viewer builds its own HUD state and shows no beams.
  - No knowledge filtering. Shots and blasts are not filtered today (`buildOverviewFrame` doc), and the 3D beam is visible to everyone, so it counts as a known object under hud.csv row 15.
  - No change to beam timing (`k_beam_hold_ns`, `k_beam_fade_ns`) or to the 3D beam. Making the 3D beam stateless is a follow-up named in PLAN-beam-fire-origin.

## Current state

(As of the two prerequisite plans landed: `EndedRound` in `unbound/state/ended_round.hpp`, target `//unbound/state:ended_round`; `beamFireOrigin` in `unbound/kinematics/beam_origin.hpp`, target `//unbound/kinematics:beam_origin`; `RoundLedger` records a beam round's fire origin as `EndedRound::muzzle`.)

- `overview/overview.hpp`: `OverviewFrame { tick_ns, map_width_mm, map_depth_mm, agents, shots, blasts, flags }`, `OverviewSource { agents, projectiles, explosions, flags, now, viewer_agent_id, knowledge }`, caps `k_overview_{agent 64, shot 128, blast 32, flag 8}_cap`.
  - `buildOverviewFrame` (`overview/overview.cpp:57`) emits one `OverviewShot` per live non-flag projectile.
  - The `WorldState` convenience overload passes no knowledge.
  - Target `//src/unbound/overview:overview` (deps include `//unbound/common:weapon`, `//unbound/kinematics:projectile`, `//unbound/state:projectile`). Rules allow `overview -> kinematics` and `overview -> state` (`scripts/dependency_rules.txt` 64–67).
- Callers of `buildOverviewFrame`: `shell/frame_assembly.cpp:338` (the HUD, aggregate-initialised `OverviewSource{state.overview_agents, *view.projectiles, *view.explosions, flags, tickFromNanos(snapshot_ns), overview_viewer_agent_id, in.knowledge}`; `view` is the `SessionView` of `assembleFrame`, line 266, whose `ended_rounds` is `std::shared_ptr<std::vector<EndedRound> const>`, already read at line 431), `session/host_session.cpp:201`, `session/dedicated_server.cpp:134`, `serve/config_server.cpp:1099` (all the `WorldState` overload).
- `net/messages.hpp:572–589`: the `encodeOverview` layout; `decodeOverview` (line 718) promises "Round-trip identity holds for any frame within the caps".
- `SessionView::ended_rounds` (`shell/session_datums.hpp:346`): every round that ended within `k_trail_history_retention_ns` (1.5 s) of the latest stepped world, oldest end first. A replay seek or a backwards tick calls `resetRounds` (`session/session_feed.cpp:368`), which empties it.
- The 3D beam (`render/renderer3d_impl.cpp` `drawBeamTrail`, line 2267) draws at `alpha = beamTrailAlpha(kind, pose_ns - spawn_ns)` in `roundKindColor(palette, owner, owner_team, kind)` (`render/visuals.hpp:92`).
  - `beamTrailAlpha` (`render/visuals.hpp:288`) is 1.0 for `age <= k_beam_hold_ns` (1.3 s), including negative ages, then linear to 0, and exactly 0 from `k_beam_hold_ns + k_beam_fade_ns` (1.5 s) on.
  - `isBeamTrailProjectile` forwards to `isBeamProjectile` (today only `k_rail_slug`).
- Rail slug: `launch_speed 5'000'000 mm/s`, `lifetime 100 ms` (`unbound/common/weapon/weapons.hpp` railgun row). Live for up to 10 ticks of 10 ms on a miss.
- HUD minimap: `render/hud.cpp` `drawMinimapElement` (line 1493).
  - The clip rect is pushed at line 1525; `outline` (`minimapFieldOutline`, convex, clockwise in screen points) at 1527; `palette` is a parameter.
  - Under `if (e.shots)` (line 1582) it draws blasts (age-filtered by `k_explosion_visual_lifetime_ns` in the drawer), then one dot per `frame.shots` entry (`drawOverviewShotSymbol`, `projectileHue(kind)`, radius `k_overview_shot_radius_px * scale`). On a round frame anchors outside the field are skipped.
  - Agents and flags draw after.
  - `render:hud -> render:visuals` and `-> render:minimap_layout` are allowed (rules 335, 339).
- STATUS: `docs/status/presentation.md` line 30 (minimap paragraph). Related open issues, untouched: `low-26-09-07-02-railgun-look.md`, `low-26-09-13-04-minimap-glyph-fixes.md`, `nit-26-09-19-09-projectile-tracer-nits.md`.

## Design

- Files:
  - `overview/overview.hpp`, `overview/overview.cpp`, `overview/BUILD.bazel` (deps add `//unbound/state:ended_round`, `//unbound/kinematics:beam_origin`)
  - `net/messages.hpp` (doc only)
  - `shell/frame_assembly.cpp`
  - `render/minimap_layout.{hpp,cpp}`
  - `render/hud.cpp`, `render/hud.hpp` (doc)
  - 9 files, no new target and no new dependency edge.
- Data and algorithm:
  - `OverviewBeam` is plain data in the overview frame. `buildOverviewFrame` derives it.
  - The drawer applies the visual window (`beamTrailAlpha`), as it already does for blasts (`OverviewBlast::age_ns` against `k_explosion_visual_lifetime_ns`). So the overview module holds no render timing.
- Beam building in `buildOverviewFrame`, after the shots:
  1. For each live projectile `p` with `isBeamProjectile(projectileBody(p))`, in order: `start = beamFireOrigin(p.live.prev_position, p.live.velocity, p.spawn.spawn_timestamp, source.now)`, `end = p.live.position`.
  2. Then for each `r` in `source.ended_rounds` with `isBeamProjectile(weapon::projectile(r.weapon))`, in order, skipping an `r.id` emitted in step 1: `start = r.muzzle`, `end = r.end_position`.
  3. Each beam: x/y rounded to whole mm (int32), `age_ns = toNanos(now) - toNanos(spawn_timestamp or spawn_tick)`, `kind`, `owner`, `owner_team`, `round_id`.
  4. Truncate to `k_overview_beam_cap = 64` keeping the first (engineering choice: equal to the agent cap; the railgun's 1.5 s cooldown gives at most about one beam per agent within the 1.5 s window).
  - Beam-kind live rounds stay in `shots` as well, so the codec and the other views are unchanged.
- `shell/frame_assembly.cpp:339`: append `*view.ended_rounds` as the new last member of the `OverviewSource` initialiser.
- Drawing, `drawMinimapElement`, inside `if (e.shots)` after the blast loop. For each `OverviewBeam` in `frame.beams`:
  1. `alpha = beamTrailAlpha(beam.kind, beam.age_ns)`; skip at `<= 0`.
  2. `a`, `b` = `overviewToScreen(view, ...)` of start and end.
  3. When `round`, `clipSegmentToConvexPolygon(a, b, outline)`, skip on nullopt; otherwise the clip rect clips.
  4. `AddLine(a, b, color, k_overview_beam_width_px * scale)`, with `color` = `roundKindColor(palette, owner, owner_team, kind)` at `alpha`.
  - The shot loop then skips `isBeamTrailProjectile(shot.kind)`.
- Numbers: `k_overview_beam_cap = 64` (overview.hpp, above). `k_overview_beam_width_px = 2.0f` (minimap_layout.hpp, beside `k_overview_shot_radius_px`; engineering choice, thicker than the 1 px outline and thinner than the 3 px shot dot). Timing: the existing `k_beam_hold_ns` / `k_beam_fade_ns`.
- Clock: the minimap ages beams at the overview's `now` (`snapshot_ns`), the 3D beam at `pose_ns`, which runs at most one tick (10 ms) ahead. The minimap line therefore ends at most one tick after the 3D beam.
- No config key, binding, wire layout, map format or snapshot change.

### Public API sketch

`overview/overview.hpp` (include `unbound/state/ended_round.hpp`):

```cpp
inline constexpr std::size_t k_overview_beam_cap = 64;

/// \brief One beam-kind round (isBeamProjectile; today the rail slug), live or ended: from its
///   fire origin (`start`) to where it is or ended (`end`), whole world millimetres, and its age
///   at the source's `now` since its spawn tick (negative when spawned after `now`; kept as is).
///   Drawers fade it by the round's beam window (render::beamTrailAlpha).
struct OverviewBeam {
    std::uint64_t round_id = 0;
    std::int32_t start_x_mm = 0;
    std::int32_t start_y_mm = 0;
    std::int32_t end_x_mm = 0;
    std::int32_t end_y_mm = 0;
    std::int64_t age_ns = 0;
    weapon::ProjectileType kind = weapon::ProjectileType::k_rail_slug;
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(OverviewBeam const&, OverviewBeam const&) = default;
};

// OverviewFrame, after blasts:
    std::vector<OverviewBeam> beams;

// OverviewSource, last member:
    /// Rounds that ended recently (SessionView::ended_rounds, oldest end first); their beam-kind
    /// entries become beams. Empty (the default) gives beams of live rounds only.
    std::span<EndedRound const> ended_rounds;
```

Appended to `buildOverviewFrame`'s `\detail`:

```
///   Beams: first one OverviewBeam per projectile with isBeamProjectile(projectileBody(p)), in
///   order: start = beamFireOrigin(prev_position, velocity, spawn_timestamp, now), end =
///   position, age_ns = toNanos(now - spawn_timestamp); then one per `ended_rounds` entry with
///   isBeamProjectile(weapon::projectile(weapon)) whose id was not emitted from a projectile, in
///   order: start = muzzle, end = end_position, age_ns = toNanos(now) - toNanos(spawn_tick). Both:
///   x/y rounded to whole mm, `round_id`, `kind` (the body), `owner`, `owner_team` copied;
///   truncated to k_overview_beam_cap keeping the first. Beam-kind projectiles also get their
///   OverviewShot as above. Knowledge does not filter beams. The WorldState overload passes no
///   ended rounds.
```

`net/messages.hpp`, `encodeOverview` doc: add "`beams` are not encoded." `decodeOverview` doc: "Round-trip identity holds for any frame within the caps" becomes "… within the caps whose `beams` is empty; decoded frames have no beams."

`render/minimap_layout.hpp`:

```cpp
/// \brief A minimap beam's line width in px at symbol scale 1 (times overviewSymbolScale).
inline constexpr float k_overview_beam_width_px = 2.0f;

/// \brief A segment in element pixels, from `a` to `b`.
struct OverviewScreenSegment {
    OverviewScreenPoint a;
    OverviewScreenPoint b;
};

/// \brief The part of the segment `a`-`b` that lies inside the convex polygon `clip`
///   (Cyrus-Beck), or nullopt when no point of the segment is inside.
/// \detail With `P(t) = a + t (b - a)`, the result is `{P(t0), P(t1)}`, where t0 <= t1 are the
///   smallest and largest `t` in [0, 1] with `P(t)` inside. A point on an edge, or within 1e-4 px
///   outside it, counts as inside. So: a segment wholly inside comes back as `{a, b}`; a crossing
///   segment comes back cut at the edges, `a`'s side first; a segment touching only a vertex comes
///   back as one repeated point; a segment along an edge comes back as its overlap with that edge.
///   `a == b` gives `{a, a}` when `a` is inside, else nullopt. `clip` may wind either way. Pure.
/// \pre `clip` is convex with at least 3 vertices, area > 0 and no repeated consecutive vertex
///   (minimapFieldOutline's output qualifies). A violated precondition gives an unspecified
///   result (no throw, no crash).
[[nodiscard]] std::optional<OverviewScreenSegment> clipSegmentToConvexPolygon(
    OverviewScreenPoint a, OverviewScreenPoint b, std::span<OverviewScreenPoint const> clip);
```

`render/hud.hpp`, `drawHudLayout` doc of the `minimap` element, appended after the round-frame sentence:

```
///   With the element's `shots` set, each `overview->beams` entry with
///   render::beamTrailAlpha(kind, age_ns) > 0 draws, after the blasts and before the shot dots,
///   as a line from start to end (overviewToScreen), `k_overview_beam_width_px * scale` wide, in
///   render::roundKindColor(palette, owner, owner_team, kind) at that alpha; on a `round` frame
///   the line is clipped to the field outline (clipSegmentToConvexPolygon) and skipped when
///   nothing is left. Shots whose kind is a beam kind (render::isBeamTrailProjectile) draw no dot.
```

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `overview/overview.hpp` | `//src/unbound/overview:overview` | 377 |
| `net/messages.hpp` (doc) | `//src/unbound/net:messages` | 193 |
| `render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 23 |
| `render/hud.hpp` (doc) | `//src/unbound/render:hud` | 19 |

`overview.hpp` and `messages.hpp` are widely included. Both edits are step 1 on their own: declarations with defaults plus doc, no behaviour.
The steps after it touch `overview.cpp` and render/shell `.cpp` files and leaves only.
9 files, modules overview, render, shell and net (doc only). About 50 coder turns.

### Derived data

None. No hold tables, layouts or baked maps change. No kernel, snapshot or wire version changes (the layout is unchanged; beams are documented as not encoded). `configs/default.hud.cfg` and `defaultHudLines()` are unchanged.
STATUS (`docs/status/presentation.md` line 30) gains a sentence on beams; MAP's overview section gains `OverviewBeam`. The orchestrator writes both at merge.

## Acceptance criteria

- `OverviewBeam`, `OverviewFrame::beams`, `OverviewSource::ended_rounds` and `k_overview_beam_cap` exist as sketched; `buildOverviewFrame`'s doc carries the beams paragraph.
- A live beam round first seen n ticks after its fire, and the same round once only in `ended_rounds`, both give a beam whose start is the fire origin (test).
- A beam's age follows `now - spawn`, so with `beamTrailAlpha` the minimap shows it exactly while the 3D beam's window is open at the overview's `now` (test on `age_ns`; drawing read in the diff).
- `shell/frame_assembly.cpp` passes `*view.ended_rounds` (diff).
- `drawMinimapElement` draws beams only under `e.shots`, clips them on round frames with `clipSegmentToConvexPolygon`, and draws no dot for a beam-kind shot (diff; `hud.hpp` doc as sketched).
- `encodeOverview`/`decodeOverview` docs state that beams are not encoded; the existing codec tests pass unchanged.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`buildOverviewFrame` beams (overview_test):
- Kinds: a live rail round gives one beam and also one shot. A live disc round gives no beam. A disc `EndedRound` gives no beam. A flag gives neither.
- Live origin: a rail round published at age n ∈ {0, 3} with `prev_position = F + beamTravel(v, n)` gives `start == F` (x/y, whole mm) and `end == position`.
- Ended: a rail `EndedRound` gives `start = muzzle`, `end = end_position`.
- Live wins: the same id live and in `ended_rounds` gives one beam, from the live round.
- Age: `age_ns == toNanos(now) - toNanos(spawn)`, also negative when spawn is after `now`.
- Copied fields: `round_id`, `kind`, `owner`, `owner_team` are copied.
- Order and cap: live beams first in projectile order, then ended in `ended_rounds` order. With more than `k_overview_beam_cap` candidates, exactly the cap is kept, the first ones.
- Defaults: empty `ended_rounds` (the default and the WorldState overload) gives live beams only.
- Knowledge: knowledge does not remove a beam.

`clipSegmentToConvexPolygon` (minimap_layout_test). Use a square and a `minimapFieldOutline` circle in both windings:
- Wholly inside: `{a, b}` within 1e-3 px. Wholly outside: nullopt.
- Crossing: both ends on the boundary (within 1e-3), on the original line, `a`'s side first, midpoint inside.
- One end inside: that end is unchanged.
- `a == b` inside: `{a, a}`. `a == b` 0.01 px outside: nullopt. `a == b` 1e-5 px outside: `{a, a}`.
- Along an edge: the overlap. Touching a vertex: one repeated point.
- Both windings give the same result.
- Violated precondition: no crash only.

Codec (messages_test): a frame with non-empty `beams` encodes and decodes to the same frame with `beams` empty, all else equal.

Smoke (an `app/` test, e.g. `app/minimap_beam_smoke_test`; it needs session and physics, which only `app` may combine with overview):
- A world with one agent with the railgun in the arm slot fires once (`stepWorld`).
- After each step, `RoundLedger::observe(world)`, then `buildOverviewFrame(OverviewSource{..., world.projectiles, ..., world.tick, ..., ledger.ended()}, map)`.
- From the fire tick until the round's age reaches `k_trail_history_retention_ns`, `beams` holds exactly one entry whose `start` is within 1 mm of the slug's fire origin and whose `end - start` points along its horizontal velocity, both while the slug is live and after it ended.

Do not test: the line width, colours, `k_beam_*` values, pixel output, or rail speed as literals (derive from `weapon::describe` / the weapon row and `k_physics_tick_ns`).

## Playtest steps

P-HUD-60 Rail beam on the minimap (`./play --host`, 3D, `/force map ubdev_rolling_hills`, `/force mode tdm`, you on team 1; a second client `./play --connect 127.0.0.1` on team 2 with the railgun as arm weapon (`--configure`, arm-weapon picker); default HUD; 1280x720 and 1920x1080).
- On the second client press F (arm slot) and fire once at the ground and once into the sky, from about 150 m from the host's player. Repeat with the host firing.
- Correct: on both clients the minimap shows a line from the shooter's position along the shot, in the 3D beam's colour. It stays as long as the 3D beam, fades with it and disappears with it (about 1.5 s). On the client that did not fire, the line starts at the shooter, not tens of metres ahead of it, and does not move during its life. A miss into the sky leaves the minimap frame or is cut at the round border.
- Wrong: a dot instead of a line, a line that vanishes clearly before or after the 3D beam, a start that jumps after about 0.2 s, a line outside the round minimap disc, a line drawn with the minimap's `shots=0`.
- Over-corrected: lines that stay after the 3D beam is gone or after a replay seek.

## Sequencing

1. `overview/overview.hpp` (`OverviewBeam`, `beams`, `ended_rounds`, cap, include, beams paragraph in the doc), `overview/BUILD.bazel` deps, `net/messages.hpp` doc lines. Nothing fills `beams` yet; builds alone. 377 + 193 dependents rebuild once.
2. `overview/overview.cpp`: build beams. Builds alone.
3. `shell/frame_assembly.cpp`: pass `*view.ended_rounds`. Builds alone.
4. `render/minimap_layout.{hpp,cpp}`: width constant, `OverviewScreenSegment`, `clipSegmentToConvexPolygon`. Builds alone; independent of 2 and 3.
5. `render/hud.cpp`: beam drawing and dot skip; `render/hud.hpp` doc.

Requires PLAN-ended-round-state (the `EndedRound` path) and PLAN-beam-fire-origin (`beamFireOrigin`; ledger origins) merged. Conflicts with plans editing `overview/overview.*`, `render/hud.cpp`, `render/minimap_layout.*` or `shell/frame_assembly.cpp`.

## Open questions

None. Decided with the developer: line only, no muzzle marker; beam colour = the 3D beam's `roundKindColor`; the origin comes from the fire (via `beamFireOrigin` and the ledger), with no per-frame tracking in the app.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; criteria recomputed (1.5 s window from `k_beam_hold_ns + k_beam_fade_ns`; one-tick clock offset from `pose_ns` vs `snapshot_ns`).
- [x] Every "Current state" claim is cited from code read for this plan (post-prerequisite paths marked as such).
- [x] No new geometric premise: screen mapping (`overviewToScreen`) and origin recovery (`beamFireOrigin`, tested in its plan) exist; the clip is a pure function under test. No probe run.
- [x] P-HUD-60 is free (PLAYTEST.md's highest is P-HUD-59); issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (overview -> state, kinematics exist; render:hud -> visuals, minimap_layout exist).
- [x] Blast radius filled in; shared-header edits are step 1 on their own; 9 files.
- [x] Simulation invariants: presentation only.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
