# PLAN-guided-crosshair: link line, out-of-reach X and the max-range shaft

Status: ready
Pair: normal (recommended: a large share is plumbing and grammar, and the art-critic judges the shots after the reviewer; choose `art-ultra` if you want the marks' look iterated by the art pair)
Backlog source: docs/backlog/ZZZ-housekeeping.md, "heavy weapon/utility arm weapon update":
> - the crosshair of auto-up-tilted weapons shall show a line from the current aiming point to the usual crosshair position (screen center)
> - if a target is out of reach, it stays at maximum-range tilt, but the center crosshair becomes an X instead
> - another part: the grenade launcher and mortar crosshair shall be extended to point so long down as the up-tilt would put them on maximum range (on flat ground)
Concept sources: guidance/unbound - hud.csv row 11 "crosshair: by default this changes by weapon (all weapons' crosshairs can ofc. be modified ...)". The shaft extension is a crosshair-file key, so custom crosshairs keep control. No deviation or under-playtest file touches it.
Owner of the plan: planner + developer.

Part 4 of 4 of the guided-shoulder-weapons series (PLAN-guided-arm-frame, PLAN-guided-toggle, PLAN-guided-reach, **PLAN-guided-crosshair**). Needs PLAN-guided-reach merged first: it reads `BallisticLaunch::reaches` and `levelMaxRangeElevation`.

## Goal

While a guided shoulder weapon is tilted, the player sees three things:
- where the barrel points (the moved crosshair, as today);
- a line from it to the screen centre, where the laser mark is;
- at the centre, a small tick, or an X when the mark is out of reach.

The grenade and mortar shaft hangs down from the crosshair by the level max-range elevation:
- Unguided: put the shaft's bottom on a ground target and the shot flies at max range.
- Guided: the crosshair rises by the tilt, and the shaft's bottom reaches the centre exactly when the mark is at max range on level ground.

## Scope

- In:
  - `BallisticTilt::reaches`;
  - `app::crosshairOutOfReach`;
  - `app::MaxRangeElevationCache` and `app::crosshairMaxRangeElevation`;
  - two `FrameScene` fields and three `HudState` fields, filled in the 3D backend;
  - a new leaf `render/crosshair_tilt.hpp/.cpp` (shaft drop and the link/tick/X segments);
  - drawing in `drawCrosshairElement`;
  - crosshair-file key `extend=max_range` on `line` elements;
  - `grenade_shaft` and `mortar_shaft` carry it in all three copies of the default crosshair.
- Out:
  - Crosshair contrast and halo (ISSUE 26-09-12-00 (a)-(d)).
  - 2D backend (no tilt there).
  - Third-person follow (draws no crosshair, `crosshairOwner`).
  - A user crosshair file without the key keeps its fixed shaft. No migration: playtesters get a fresh copy.

## Current state

- `src/unbound/app/ballistic_tilt.hpp/.cpp`:
  - `tiltOf(agent, launch)` builds `BallisticTilt{agent_id, aim_point_mm, elevation_rad, agent_position_mm}`;
  - `crosshairOwner(scene)` gives the ego, or the agent followed in first person;
  - `crosshairLaunchElevation(tilts, owner)` gives the owner's `elevation_rad`.
  - Call sites that set `scene.crosshair_launch_elevation_rad`: `src/unbound/app/main.cpp:2311`, `tools/scene_viewer/scene_viewer.cpp:808`, `tools/bench/client_frame_work.cpp:164`.
- `src/unbound/render/renderer_api.hpp`: `struct BallisticTilt` (~line 259); `FrameScene::ballistic_tilts`, `FrameScene::crosshair_launch_elevation_rad` (~507-513).
- `src/unbound/render/view_state.hpp` `HudState::crosshair_offset_y_px` (~344): how far below the centre the crosshair's shapes draw (negative = above). `crosshair_anchor_override` (2D mouse).
- `src/unbound/render/renderer3d_impl.cpp:722-727` fills `crosshair_offset_y_px = crosshairOffsetYPx(elevation, cam.pitch, cam.vertical_fov, m_ui.height)` while `crosshair_hud` holds.
- `src/unbound/render/fov.hpp:104` `crosshairOffsetYPx(e, pitch, vfov, H) = -(H/2) tan(clamp(e - pitch)) / tan(vfov/2)`, clamped to ±H/2.
- `src/unbound/render/hud.cpp:1154-1210` `drawCrosshairElement`:
  - it resolves the group (`resolveCrosshairGroup(set, crosshairWeapon(snapshot))`);
  - it draws the hurt ring at `centre` (not moved);
  - it draws each enabled element of the group with `offset_y += centre.y - H/2 + crosshair_offset_y_px`;
  - lines go through `drawLineElement` (ImGui `AddLine`).
- `src/unbound/render/hud_layout.hpp/.cpp`: the HUD/crosshair line grammar (`parseHudLine` keys at hud_layout.cpp:431-630, serializer ~722-740). `HudElement` (hud_layout.hpp:116ff) has `from_x/from_y/to_x/to_y/thickness_px/color`. `defaultCrosshairLines()` (hud_layout.cpp:1194 area, Doxygen at hud_layout.hpp:478-505).
- `src/unbound/config/game_config.cpp:783` `defaultCrosshairFileText()` is a second copy (config may not depend on render). `configs/default.crosshair.cfg` is the third copy:
  - `grenade_shaft`: `from=0,-4 to=0,28` (thickness 1.5);
  - `mortar_shaft`: `from=0,-6 to=0,46` (thickness 2).
- ISSUE 26-09-12-00 (e): "While the ladder is moved by the laser tilt ... nothing marks the laser's landing point or the screen centre; whether the ladder's drop ticks still mean anything when moved is unclear." In first person the laser mark lies on the screen centre (`ballisticMark` casts the eye ray).
- Level max-range elevations (probe guided-arm-1, `generated/probe/guided-arm-1/`, BASE `298d2bcf356b13837f1fbecaf559c7c6e8f070a5`, from 1.6 m above the plane, flight capped by the fuse; the level-launch values of `levelMaxRangeElevation` differ slightly):
  - grenade launchers: 7.75° (air burst at the 2 s fuse);
  - mortar: 35.5°.

  So at vertical FOV `v` and viewport height `H`, the unguided shaft reaches `(H/2)·tan(e_max)/tan(v/2)` below the centre: at v = 90°, about 49 px (GL) and 257 px (mortar) at 720p, 73 and 386 px at 1080p. All are inside the half-height clamp.

## Design

- Modules: render (`:api`, new `:crosshair_tilt`, `:hud_layout`, hud.cpp, renderer3d_impl.cpp), app (`:ballistic_tilt`, main.cpp), config (`game_config.cpp`), tools (scene_viewer, bench), configs.
- New edge: `//src/unbound/render:crosshair_tilt` → `//src/unbound/render:fov` (render-internal, allowed). The 3D backend and `hud.cpp`'s target depend on it.
- app already depends on physics (`ballistic_tilt` includes ballistic_aim.hpp), so `levelMaxRangeElevation` is reachable there. render never calls physics (assertion 11 holds: the value arrives as a double in `FrameScene`).
- Threads: everything runs on the main thread where `crosshair_launch_elevation_rad` is set today. The cache is owned by that loop (main.cpp, scene viewer, bench each own one). The first use of a weapon costs at most ~130 capped flights (about 1-2 ms, PLAN-guided-reach), later uses a table lookup.
- Marks, all in logical px, with colour and thickness taken from the resolved group's **first enabled `line` element**, or `#EBEBEBDC` and 1.5 when the group has no line:
  - link: `(cx, cy + offset_y)` to `(cx, cy)`, only when `|offset_y| >= 1`;
  - centre tick (in reach): `(cx - 3, cy)` to `(cx + 3, cy)`;
  - out-of-reach X: `(cx - 4, cy - 4)` to `(cx + 4, cy + 4)` and `(cx - 4, cy + 4)` to `(cx + 4, cy - 4)`.

  Half-lengths 3 and 4 px are engineering choices (`k_crosshair_centre_tick_px`, `k_crosshair_out_of_reach_px` in crosshair_tilt.hpp). The marks are drawn only while the crosshair is tilted (`crosshair_launch_elevation_rad` has a value). The centre marks are not moved by `offset_y`.
- Shaft: a `line` element with `extend_max_range` draws with `to_y = max(authored to_y, reach_drop_px)` while `HudState::crosshair_reach_drop_px` has a value, otherwise as authored. `from`, `to_x` and the ticks never move relative to the crosshair. The tick semantics are decided: the ticks are fixed-pixel range marks, meaningful unguided; the shaft's bottom is the max-range mark in both modes.
- Drop: `crosshairReachDropPx(c, m, pitch, vfov, H) = crosshairOffsetYPx(c - m, pitch, vfov, H) - crosshairOffsetYPx(c, pitch, vfov, H)`, with `c` the crosshair's elevation:
  - guided: the launch elevation;
  - unguided: `cam.pitch`, which in first person is the view pitch.

  It is set only when `crosshairMaxRangeElevation` has a value. `m` is that elevation.
- Grammar: `extend=max_range` is valid on `type=line` only, in a crosshair file or a HUD file. Any other value fails with "extend must be max_range". On another type it fails with "extend only applies to line". The serializer emits ` extend=max_range` after `to=` when set. Shipped: `grenade_shaft` and `mortar_shaft` in `configs/default.crosshair.cfg`, `render::defaultCrosshairLines()` and `config::defaultCrosshairFileText()`, kept equal (an existing test compares them).

### Public API sketch

```cpp
// src/unbound/render/renderer_api.hpp
struct BallisticTilt {
    // ... existing fields ...
    /// The launch passes through the laser mark (`BallisticLaunch::reaches`); false: the mark is
    ///   out of this weapon's reach and the launch is the max-range fallback.
    bool reaches = true;
};

// FrameScene, next to crosshair_launch_elevation_rad:
/// Whether the crosshair's owner's tilt is out of reach (`app::crosshairOutOfReach`); false
///   when `crosshair_launch_elevation_rad` is nullopt. 3D only: the HUD draws an X at the
///   screen centre instead of the centre tick.
bool crosshair_out_of_reach = false;
/// The level max-range elevation of the crosshair owner's crosshair weapon
///   (`app::crosshairMaxRangeElevation`), radians; nullopt when the owner has none or the weapon
///   has no ballistic aim. 3D only: sets how far an `extend=max_range` line reaches down.
std::optional<double> crosshair_max_range_elevation_rad;

// src/unbound/render/view_state.hpp, HudState
/// \brief Whether the crosshair draws its tilt marks this frame: the link from the moved
///   crosshair to the viewport centre and the centre tick or X (`render::crosshairTiltMarks`).
///   The 3D backend sets it to `crosshair_hud && scene.crosshair_launch_elevation_rad`;
///   `buildHudState` and the 2D backend leave it false.
bool crosshair_tilted = false;
/// \brief With `crosshair_tilted`: the centre mark is the out-of-reach X, not the tick. False
///   otherwise.
bool crosshair_out_of_reach = false;
/// \brief How far below the drawn crosshair centre (the anchor moved by
///   `crosshair_offset_y_px`) an `extend=max_range` line's end reaches, px, or nullopt (lines
///   draw as authored). The 3D backend sets it from `render::crosshairReachDropPx` while
///   `crosshair_hud` and the scene's max-range elevation are set; others leave it nullopt.
std::optional<float> crosshair_reach_drop_px;

// src/unbound/render/crosshair_tilt.hpp (new leaf, target //src/unbound/render:crosshair_tilt)
/// \brief Half length of the centre tick, px. Engineering choice.
inline constexpr float k_crosshair_centre_tick_px = 3.0f;
/// \brief Half size of the out-of-reach X, px. Engineering choice.
inline constexpr float k_crosshair_out_of_reach_px = 4.0f;

/// \brief One straight segment in HUD px (+y down).
struct CrosshairSegment {
    HudPoint from;
    HudPoint to;
};

/// \brief The tilt marks of a crosshair centred at `centre` whose shapes are moved down by
///   `offset_y_px` (negative = up), in drawing order.
/// \detail First the link `{centre.x, centre.y + offset_y_px} -> centre` when `|offset_y_px| >=
///   1` (none below that). Then, with `out_of_reach` false, the tick `{centre.x - t, centre.y} ->
///   {centre.x + t, centre.y}` (`t = k_crosshair_centre_tick_px`); with it true, the X:
///   `{centre.x - x, centre.y - x} -> {centre.x + x, centre.y + x}` and `{centre.x - x, centre.y +
///   x} -> {centre.x + x, centre.y - x}` (`x = k_crosshair_out_of_reach_px`). So the result has 1
///   to 3 segments; the centre marks never move with `offset_y_px`. Pure.
/// \pre `offset_y_px` finite.
[[nodiscard]] std::vector<CrosshairSegment> crosshairTiltMarks(HudPoint centre, float offset_y_px,
                                                               bool out_of_reach);

/// \brief How far below a crosshair drawn at elevation `crosshair_elevation_rad` a direction
///   `max_range_elevation_rad` lower projects, px: `crosshairOffsetYPx(crosshair_elevation_rad -
///   max_range_elevation_rad, camera_pitch_rad, vertical_fov_rad, viewport_h_px) -
///   crosshairOffsetYPx(crosshair_elevation_rad, camera_pitch_rad, vertical_fov_rad,
///   viewport_h_px)`.
/// \pre as `crosshairOffsetYPx`; `max_range_elevation_rad >= 0`.
/// \detail With the crosshair on the view (`crosshair_elevation_rad == camera_pitch_rad`) this is
///   `(viewport_h_px / 2) * tan(max_range_elevation_rad) / tan(vertical_fov_rad / 2)`, clamped at
///   `viewport_h_px / 2`. With the crosshair raised by a tilt equal to
///   `max_range_elevation_rad` it is the crosshair's own distance above the centre, so the end
///   sits on the centre. Never negative. Monotone non-decreasing in `max_range_elevation_rad`.
///   Pure.
[[nodiscard]] double crosshairReachDropPx(double crosshair_elevation_rad,
                                          double max_range_elevation_rad, double camera_pitch_rad,
                                          double vertical_fov_rad, double viewport_h_px);

// src/unbound/render/hud_layout.hpp, HudElement
/// \brief `line` only (`extend=max_range`): while the frame has a max-range drop
///   (`HudState::crosshair_reach_drop_px`), the line's end is drawn at `to_y = max(to_y, drop)`
///   below the drawn crosshair centre; otherwise as authored. False by default; never set on
///   another type (the parser refuses it).
bool extend_max_range = false;

// src/unbound/app/ballistic_tilt.hpp
/// \brief Whether the crosshair's owner's tilt is out of reach: the first entry of `tilts` whose
///   `agent_id` is `owner_id` has `reaches == false`; false when there is none or `owner_id` is
///   nullopt. Pure.
[[nodiscard]] bool crosshairOutOfReach(std::span<BallisticTilt const> tilts,
                                       std::optional<std::uint64_t> owner_id);

/// \brief `levelMaxRangeElevation` per weapon, computed on first use and kept.
class MaxRangeElevationCache {
   public:
    /// \brief `levelMaxRangeElevation(weapon)` (physics/ballistic_aim.hpp) when
    ///   `hasBallisticAim(weapon)`, else nullopt; the first call per weapon computes it, later
    ///   calls return the stored value (equal bits).
    [[nodiscard]] std::optional<double> elevation(weapon::WeaponType weapon);
   private:
    std::array<std::optional<std::optional<double>>, toUnderlying(weapon::WeaponType::k_count)>
        m_values{};
};

/// \brief The max-range elevation the crosshair's shaft reads: with `s` the owner's state
///   (`scene.follow_state` when `scene.follow_active && scene.follow_first_person`, else
///   `scene.ego` when `scene.ego_has_body`, else none, as `crosshairOwner`),
///   `cache.elevation(render::crosshairWeapon(s))`; nullopt when there is no owner.
[[nodiscard]] std::optional<double> crosshairMaxRangeElevation(FrameScene const& scene,
                                                               MaxRangeElevationCache& cache);
```

`tiltOf` copies `launch.reaches` into the entry. `BallisticTiltCache` keeps it through reuse: the stored `BallisticLaunch` carries it.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| src/unbound/render/renderer_api.hpp, view_state.hpp | //src/unbound/render:api | 249 |
| src/unbound/render/hud_layout.hpp | //src/unbound/render:hud_layout | 269 |
| src/unbound/render/fov.hpp | //src/unbound/render:fov | 34 (unchanged, only depended on) |
| src/unbound/app/ballistic_tilt.hpp | //src/unbound/app:ballistic_tilt | 17 |
| new src/unbound/render/crosshair_tilt.hpp | //src/unbound/render:crosshair_tilt | 0 |

This plan is over the size guideline:
- About 16 changed files plus 2 new ones, in render, app, config, tools and configs.
- Splitting the shaft from the link/X would edit `renderer_api.hpp`, `view_state.hpp`, `renderer3d_impl.cpp` and `hud.cpp` twice for the same frame plumbing.

The two shared headers (`:api`, `:hud_layout`) change only in sequencing step 1 (fields, no behaviour). After that the work is in leaf files. About 100 coder turns.

### Derived data

- Kernel hash, snapshot version, replays, maps: unchanged (presentation only).
- Shipped crosshair: three copies change together (cfg, `defaultCrosshairLines`, `defaultCrosshairFileText`). An installed `default.crosshair.cfg` keeps the old shaft until replaced (no migration, by policy).
- ISSUE 26-09-12-00 (e): screen centre marked and tick semantics decided by this plan. "Reads on light ground" stays with (a). The orchestrator rewrites (e).

## Acceptance criteria

- `crosshairTiltMarks` and `crosshairReachDropPx` exist with the Doxygen above, in a new `//src/unbound/render:crosshair_tilt`.
- The parser accepts `extend=max_range` on `line` and refuses it on every other type and with any other value. A parse → serialize → parse round trip keeps it.
- The three shipped crosshair copies are equal, and `grenade_shaft` and `mortar_shaft` carry `extend=max_range`.
- Scene-viewer shots in `generated/sv/guided_crosshair/` at 1280x720 and 1920x1080, from a script `tools/scene_viewer/scenes/guided_crosshair.sh` (heavy, mortar on the large carrier, first person, `--map testbed`; shot times multiples of 10 ms; guided switched with a `laser:` tap at least 100 ms before the shot):
  1. unguided, level view: the mortar shaft reaches far below the centre, its bottom about `(H/2)·tan(e_max)/tan(v/2)` down;
  2. guided at a mark ~150 m out on level ground: crosshair above the centre, a link line to the centre, a tick at the centre, the shaft's bottom below the centre;
  3. guided at a mark ~400 m out: the X at the centre, the shaft's bottom near the centre (within a few px: the mark lies a little below eye level).

  The same three for grenade launcher L, with marks ~80 m and ~200 m.
- At both sizes no mark leaves the viewport, and the X and tick sit on the viewport centre within 1 px.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` are green.

## Test contract

- `crosshairTiltMarks`:
  - `offset_y_px` in {0, 0.99, 1, -1, -250}: link present iff `|offset| >= 1`, link from the moved point to the centre;
  - `out_of_reach` false gives one horizontal segment centred on `centre`; true gives two diagonals crossing at `centre`;
  - the centre marks are independent of `offset_y_px`.
  - Do not pin the half lengths beyond "tick is horizontal through the centre, X is symmetric about it".
- `crosshairReachDropPx`:
  - crosshair on the view equals the documented tan formula (to float tolerance) for a small and a large `m`;
  - clamp at `H/2` for `m` near 90°;
  - a crosshair raised by `m` puts the end on the centre (the drop equals minus the crosshair's own offset);
  - monotone in `m`; `m = 0` gives 0;
  - `vertical_fov` boundaries as in `crosshairOffsetYPx`'s `\pre`.
- Parser and serializer: `extend=max_range` on line (ok), on circle/text (error text "extend only applies to line"), `extend=foo` (error "extend must be max_range"), round trip; the three default copies equal.
- `crosshairOutOfReach`: no owner, owner without entry, owner with `reaches` true/false, several entries (first match wins).
- `MaxRangeElevationCache`: a non-ballistic weapon gives nullopt; a ballistic one equals `levelMaxRangeElevation` and the second call returns equal bits.
- `crosshairMaxRangeElevation`: ego with body; first-person follow uses `follow_state`; third-person follow and no body give nullopt; melee/buckler cases follow `crosshairWeapon`.
- `tiltOf` / `ballisticTilts`: an out-of-reach mark gives an entry with `reaches == false`; an in-reach one `true`.
- Smoke: the scene script above runs and writes its 12 PNGs (exit 0). The art-critic judges them.
- Must not be tested: pixel colours, exact px of the shaft for a given FOV beyond the formula's relation, the cache's cost.

## Playtest steps

- **P-HUD-63** (guided crosshair marks): heavy, mortar, guided, first person, `/dev_test_map testbed`, at 1280x720 and 1920x1080.
  - Sweep the laser from 30 m to 400 m.
  - Correct: the crosshair rises with the barrel. A thin line joins it to the screen centre, where a short tick sits. Past ~280 m the tick becomes an X, and the shaft's bottom touches or rises above the centre. Shells land on the mark wherever the tick shows.
  - Wrong: the X shows while shells still land on the mark; the line flickers when standing still; the tick or X drifts off the beam's end.
  - Then grenade launcher L: the X appears at roughly 130 m.
- **P-HUD-64** (max-range shaft, unguided): heavy, mortar, unguided, open level ground. Put the shaft's bottom end on a ground point far away and fire.
  - Correct: the shell lands near that point, at about its farthest range, and moving the shaft's bottom closer makes shells fall short of it.
  - Then the grenade launcher: short shaft, and the grenade bursts near the ground point.
  - Wrong: the shaft reaches the screen edge on a 90° view; the shaft length changes when looking up or down.

## Sequencing

1. **Shared fields (one commit, no behaviour):**
   - `BallisticTilt::reaches`;
   - the two `FrameScene` fields;
   - the three `HudState` fields;
   - `HudElement::extend_max_range`.

   Builds alone.
2. New leaf `render/crosshair_tilt.hpp/.cpp` with its BUILD target (dep on `:fov`, `:hud_layout` for `HudPoint`).
3. Grammar: parse and serialize `extend=max_range` (hud_layout.cpp). Add the key to the two shafts in `configs/default.crosshair.cfg`, `defaultCrosshairLines()` (and its Doxygen) and `defaultCrosshairFileText()`.
4. app:
   - `tiltOf` copies `reaches`;
   - `crosshairOutOfReach`, `MaxRangeElevationCache` and `crosshairMaxRangeElevation`;
   - set the two new `FrameScene` fields at the three call sites (main.cpp owns a cache next to the overlay worker's state, the scene viewer and the bench one each).
5. 3D backend: fill `crosshair_tilted`, `crosshair_out_of_reach` and `crosshair_reach_drop_px` next to `crosshair_offset_y_px` (renderer3d_impl.cpp:722). hud.cpp `drawCrosshairElement`: apply `extend_max_range`, then draw `crosshairTiltMarks` with the group's first line's colour and thickness.
6. Scene script `tools/scene_viewer/scenes/guided_crosshair.sh` and its shots.

Depends on PLAN-guided-reach. Disjoint from everything else in the series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe guided-arm-1, `crosshairOffsetYPx`, engineering choices named), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise (drop formula) follows from `crosshairOffsetYPx`; the range premise carries probe guided-arm-1.
- [x] Playtest IDs P-HUD-63/64 free; scene shot times 10 ms multiples; no "with tests" in coder steps.
- [x] New edge render:crosshair_tilt → render:fov is render-internal; render never reaches physics.
- [x] Blast radius filled in; shared-header edits are step 1; size overrun stated with its reason.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria hold at 720p and 1080p and for both GL and mortar.
- [x] Open questions empty.
