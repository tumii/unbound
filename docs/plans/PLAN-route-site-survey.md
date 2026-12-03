# PLAN-route-site-survey: where a flag base can be entered and left, and where a run can build speed

Status: ready
Pair: normal
Backlog source: developer request in a planning session, 2026-12-03: "investigate the enemy flag base first: how can it be approached (dangerous crossing => only side to side, so the inbound route needs to come from the sides, arx => 3 variants, left, right, back etc.) and how it can be exited. this shall shape the leg waypoint generation. for the starts, there shall also be initial "thought" put into where to start: two variants: a) downhill start ... b) jump start: a high elevation in range of a down slope (ideally maximal discjump and jet arcs into a downslope => get a lot of speed)". No backlog file.
Series: part 2 of the route-breadth series (`docs/plans/PLAN-RUNWAY-flag-run-routes.md`, RR-7). It comes after `PLAN-route-spawn-start` and before `PLAN-route-search-breadth`, which turns gates and launches into seed waypoints.
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s; no or only highly visible back-to-front routes); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes). No deviation file touches them.
Owner of the plan: planner + developer.

## Goal

The route search seeds routes as straight lines with lateral offsets, and it knows nothing about the enemy base or the terrain at the spawn. This plan adds a pure geometric survey with two parts:
- the **access gates** of a flag stand: the plan-view directions from which a runner can fly straight into the touch cylinder and back out (DC t2: only along its side-to-side roof tunnel);
- the **launches** of a team's spawn area: where a downhill start or a jump start meets a long downslope.

`route_search --survey` prints both, so the developer can check them against their own knowledge of a map. The next plan builds seeds from them.

## Scope

- In:
  1. `accessFan`: for 32 plan bearings around a stand, whether a vertical-slice flood from the touch cylinder reaches 80 m out.
  2. `accessGates`: the fan's open runs split into sectors of at most 90°, one gate point per sector 120 m from the stand, with its terrain drop.
  3. `spawnLaunches`: downhill and jump launch candidates from the legal 8×8 spawn grid along 16 bearings, ranked by drop, the best 6 per kind with spacing.
  4. `route_search --survey`: prints the fan, the gates of both stands and team `--team`'s launches, then exits without searching.
- Out:
  - Using gates or launches in seeds (`PLAN-route-search-breadth`).
  - Tactical access, meaning defended or slow but open approaches (developer, 2026-12-03, on arx: "tactical, not geometric"; the search decides among open gates).
  - A 3D flood or curved entries. The follower flies straight plan legs into a stand, so a straight-in-plan test is the matching model.
  - Fixing `spawnSurfaceHeight`'s upper-ledge issue (ISSUE 26-07-31-03); the launches read it as it is.

## Current state

- `tools/route_search/route_search.hpp`, `legalSpawnGrid(map, team, k_high)`: the fractions (2i+1)/16 on both axes of each zone's bounding box, legal points only (`spawnPickAllowed`), then the top 20 % by `spawnSurfaceHeight`. The full legal 8×8 set is not exposed.
- `route::routeStands(map, team)` (`src/unbound/route/route_follow.hpp`): own and enemy stand, mm, from `initialFlags`.
- The touch cylinder is radius 1500 mm and half height 3000 mm around the stand point (`RouteScore` doc, `route/route.hpp`).
- `clearanceAlong(map, start, dir, range, step, probe)` (`src/unbound/world/jet_clearance.hpp`) tests samples against the terrain column (`pointInSolidColumn`) and every structure, through the structure grid. With range 0.5 mm, step 1 mm and probe 0, it tests exactly the start point. It is thread-safe and pure.
- `spawnSurfaceHeight(map, x, y)` (`src/unbound/world/spawn_surface.hpp`): the climbed ground or the highest structure top. It is spawn-time only and loops over every structure, which is fine in a tool. `effectivePlayBounds`/`boundsContain` (`world/play_bounds.hpp`, in `:map_data`).
- CLI grammar: `parseRouteArgs` (`tools/route_search/route_io.hpp`). Every flag takes a value; the errors are listed there.
- Issues in the area: 26-12-01-14 (seed bounds; closed by the breadth plan, not here).

## Probe results

Probe route-survey-1, `generated/probe/route-survey-1/`, BASE `b885057`. The sanity check passed: the DC t2 stands are at z 110772 and 104206, equal to the flag floors in `dangerous_crossing_t2_test.cc`, and the plan positions are within 52 mm of the turned base frames. The survey of four maps took about 4 s with `-c opt`.

| Map (enemy of team 1) | Fan (rel 0 = toward the own stand, CCW, 11.25° steps) | Gates |
|---|---|---|
| dangerous_crossing_t2 | `......oooooo..........oooooo....` | 2 × 67.5° at abs 332.1° / 152.1° (tunnel axis 330°/150°) |
| arx_novena_ta | all open (flag on the deck top, z 49 m) | 4 × 90° |
| katabatic_ta | all open | 4 × 90° |
| raindance_t1 | all open | 4 × 90° |

Team 2's stands give the mirror results. Every gate lies inside the play bounds. The gate drops (stand z minus surface at the gate) range from -19.3 m to +36.8 m.

Launches, team 1, 64 legal dense points on every map. All four maps keep both kinds (best drop >= 10 m):

| Map | Downhill candidates, best drop | Jump candidates, best drop | Best bearing relative to own→enemy |
|---|---|---|---|
| dangerous_crossing_t2 | 766, 127.3 m | 604, 127.3 m | 146° |
| arx_novena_ta | 630, 87.9 m | 588, 87.9 m | 151.5° |
| katabatic_ta | 566, 63.5 m | 576, 63.5 m | 348.5° |
| raindance_t1 | 697, 40.1 m | 626, 40.1 m | 210.8° |

The best launches mostly point away from the enemy. That is the "build speed first" pattern the developer described, so the survey does not restrict bearings.

Flick + k_high reach on the flat course, from the jump point to the first landing, with the air start of `PLAN-route-spawn-start` (probe route-survey-2, `generated/probe/route-survey-2/`, BASE `b885057`, sanity passed):

| Suit | Reach | Peak | Landing speed |
|---|---|---|---|
| light | 208.4 m | 12.3 m | 50.0 m/s |
| medium | 99.6 m | 10.0 m | 29.3 m/s |
| heavy | 113.0 m | 7.0 m | 34.9 m/s |

With today's settle, the light run only skimmed (66 m, 1.1 m peak), because the flick fired while the settled body was still sinking. The air start removes that case, so the windows use the air-start reach.

## Design

New testonly library `//tools/route_search:route_site` (`route_site.hpp`, `route_site.cpp`), a leaf beside `:route_search_lib`. Its deps are `//src/unbound/route`, `//src/unbound/route:follow` (routeStands), `//src/unbound/rules:spawn_select`, `//src/unbound/world:jet_clearance`, `//src/unbound/world:map_data` and `//src/unbound/world:spawn_surface`. These are the edges `:route_search_lib` already has, plus `jet_clearance`. `tools/` may depend on `world`, so no new rule is needed in `scripts/dependency_rules.txt`; the coder checks it with `scripts/dependency-graph.sh --check`. `:route_io` and the binary gain the `:route_site` dep.

The implementation is the probe's functions `floodSlice`, `survey`, `denseGrid` and `launches` in `generated/probe/route-survey-1/probe.patch`, reshaped into the API below. The numbers there are the numbers here.

Constants, all in `route_site.hpp` as `inline constexpr`. Each is an engineering choice checked by the probe:
- bearings 32; slice reach 80 m; cell 1000 mm; band 5 cells below to 50 above the stand z;
- body test points at feet + 300 mm and + 1500 mm on the slice line, and ± 500 mm across it at + 900 mm;
- seed cells: s <= 1 m and |dz| <= 3 m (the touch cylinder);
- sector piece at most 8 bearings (90°); gate distance 120000 mm (= `route::k_final_zone_mm`, so the final leg starts where its zone starts);
- launch bearings 16; profile step 4000 mm out to 200 m; downhill: grade > 10 % (a 400 mm fall over one step) starting within 40 m;
- jump: the landing window per suit is [0.4 R, R], with R the air-start reach above, rounded to whole 4 m profile steps: light {84000, 208000}, medium {40000, 100000}, heavy {44000, 112000} mm. The profile ends at 200 m, so light's effective top is 200 m;
- kept per kind: 6; spacing: no kept pair with spawns < 40 m apart and bearings <= 1 step apart.

### Public API sketch

```cpp
namespace unbound::route_search {

/// \brief Plan bearings an access fan tests.
inline constexpr int k_access_bearings = 32;

/// \brief Which bearings around a stand a runner can fly straight in by, and how low.
/// \detail Index k is the bearing front + k * 360/32 deg, counter-clockwise, where front is the
///   plan direction from the stand toward `toward` (accessFan's argument). `rim_dz_m[k]`: the
///   lowest cell (metres relative to the stand z) at which the flood reached the slice's far end;
///   meaningful only where open[k].
struct AccessFan {
    std::array<bool, k_access_bearings> open{};
    std::array<std::int32_t, k_access_bearings> rim_dz_m{};
    friend bool operator==(AccessFan const&, AccessFan const&) = default;
};

/// \brief The access fan of `stand`, front toward `toward` (plan).
/// \pre `toward` differs from the stand in plan; buildRegionIndex has run on `map`.
/// \detail Per bearing, a vertical slice of cells s = 0..80 (1 m along the bearing) x dz = -5..50
///   (1 m, feet height relative to stand.z_mm). A cell is free when none of these is solid: the
///   points at feet + 300 mm and feet + 1500 mm on the slice line, and the points 500 mm to each
///   side across it at feet + 900 mm. "Solid" means clearanceAlong(map, p, up, 0.5, 1.0, 0.0).hit.
///   The flood starts from the free cells with s <= 1 and |dz| <= 3 and spreads 4-connected through
///   free cells. open[k] is true when it reaches s = 80. A stand enclosed except along a tunnel is
///   open only on bearings whose straight plan line runs out through the tunnel; a stand on open
///   ground or a roof is open on every bearing. Pure, thread-safe.
[[nodiscard]] AccessFan accessFan(GameMap const& map, route::StandPoint const& stand,
                                  route::StandPoint const& toward);

/// \brief One way into or out of a stand: a sector of open bearings and the gate point on it.
/// \detail `centre_half`: the sector centre in half bearing steps from front (0..63, i.e.
///   centre_half * 5.625 deg CCW). `width`: open bearings in the sector (1..8). `gate`: stand +
///   k_gate_mm along the centre, rounded to mm. `drop_mm`: stand.z_mm - spawnSurfaceHeight at the
///   gate, rounded (positive: the ground falls away toward the gate).
struct AccessGate {
    std::int32_t centre_half = 0;
    std::int32_t width = 0;
    route::RouteWaypoint gate;
    std::int64_t drop_mm = 0;
    friend bool operator==(AccessGate const&, AccessGate const&) = default;
};

/// \brief Distance of a gate point from its stand, mm.
inline constexpr std::int64_t k_gate_mm = 120000;

/// \brief The gates of the enemy stand of `team` (front toward the own stand).
/// \pre routeStands(map, team) has a value; buildRegionIndex has run.
/// \detail fan = accessFan(map, enemy, own). All 32 bearings open: four sectors of width 8 with
///   centre_half 0, 16, 32, 48 (front, left, back, right). None open: empty. Otherwise every
///   maximal circular run of open bearings, in order of its first bearing counted CCW from the
///   first closed bearing after bearing 0. A run of n bearings is split into p = ceil(n / 8)
///   pieces; piece i covers run offsets [i*n/p, (i+1)*n/p) (integer division), so the widths
///   differ by at most 1 and the sum of widths equals n. Each piece gives one gate at its centre
///   (centre_half = 2 * first + width - 1, modulo 64). Gates outside effectivePlayBounds(map) are
///   dropped. Exits use the same gates (the geometry is reversible). Pure.
[[nodiscard]] std::vector<AccessGate> accessGates(GameMap const& map, std::uint8_t team);

/// \brief How a launch leaves the spawn.
/// \detail k_downhill: the runner jets flat from the airborne spawn into a descent that starts
///   close by. k_jump: the runner lands, flicks a disc jump and arcs onto a downslope inside the
///   suit's jump window.
enum class LaunchKind : std::uint8_t { k_downhill, k_jump };

/// \brief One launch: where it spawns, which bearing it takes, and where its legs end.
/// \detail `bearing`: 0..15, absolute plan angle bearing * 22.5 deg CCW from +x. `drop_mm`: the
///   spawn surface minus the lowest surface reached (see spawnLaunches), > 0. `first`: the first
///   waypoint (k_downhill: the bottom of the descent; k_jump: the landing point). `second`: the
///   bottom of the descent after a jump landing; nullopt for k_downhill.
struct Launch {
    LaunchKind kind = LaunchKind::k_downhill;
    route::RouteWaypoint spawn;
    std::int32_t bearing = 0;
    std::int64_t drop_mm = 0;
    route::RouteWaypoint first;
    std::optional<route::RouteWaypoint> second;
    friend bool operator==(Launch const&, Launch const&) = default;
};

/// \brief Every legal point of the 8x8 grid per zone of `team` (legalSpawnGrid's k_high points
///   before its 20 % cut), in the same zone and grid order. Pure.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGridDense(GameMap const& map,
                                                                    std::uint8_t team);

/// \brief The launches of `team` for `suit`: at most k_launches_per_kind per kind, downhill first.
/// \pre routeStands(map, team) has a value.
/// \detail For every legalSpawnGridDense point P and bearing b = 0..15: the profile H[k] =
///   spawnSurfaceHeight at P + k * 4000 mm along b, k = 0..50, ending before the first sample
///   outside effectivePlayBounds(map); profiles with fewer than 4 samples are skipped (n = sample count).
///   bottom(k) = the largest j >= k with H[i+1] < H[i] for every i in [k, j) and j < n.
///   k_downhill: the first k0 <= 10 with H[k0+1] < H[k0] - 400; drop = H[0] - min(H[0..bottom(k0)]);
///   first = the point at bottom(k0).
///   k_jump: over k in [ceil(lo / 4000), floor(hi / 4000)] with k + 2 < n and H[k] < H[0], the k
///   with the largest H[k] - H[k+2] > 0 (ties to the lower k); drop = H[0] - H[bottom(k)]; first =
///   the point at k, second = the point at bottom(k). [lo, hi] = jumpLandingWindow(suit).
///   Candidates with drop <= 0 are dropped. Per kind: stable sort by drop descending (ties keep
///   point-then-bearing order), then keep greedily, skipping a candidate when a kept one has
///   spawns < 40000 mm apart and bearings at most 1 step apart (circularly), until
///   k_launches_per_kind are kept. Points rounded to mm. Pure.
[[nodiscard]] std::vector<Launch> spawnLaunches(GameMap const& map, std::uint8_t team,
                                                suit::SuitType suit);

/// \brief Launches kept per kind.
inline constexpr std::size_t k_launches_per_kind = 6;

/// \brief The landing window of a jump launch for `suit`, mm from the spawn: {lo, hi}, 0 < lo < hi.
[[nodiscard]] std::pair<std::int64_t, std::int64_t> jumpLandingWindow(suit::SuitType suit);

/// \brief The survey as text lines (no trailing newline each), for `route_search --survey`:
///   for each team t in {team, 3 - team}, "survey fan map=<stem> enemy_of=<t> fan=<32 chars o|.>"
///   then one "survey gate map=<stem> enemy_of=<t> rel_deg=<centre_half*5.625, 2 decimals>
///   width=<n> x_mm=<x> y_mm=<y> drop_mm=<d>" per accessGates(map, t); then per spawnLaunches(map,
///   team, suit) "survey launch map=<stem> team=<team> kind=<downhill|jump> spawn_x_mm=<x>
///   spawn_y_mm=<y> bearing_deg=<b*22.5, 1 decimal> drop_mm=<d> first_x_mm=<x> first_y_mm=<y>"
///   plus " second_x_mm=<x> second_y_mm=<y>" when second is set. Single spaces. Pure.
/// \pre routeStands(map, team) has a value.
[[nodiscard]] std::vector<std::string> surveyLines(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit);

}  // namespace unbound::route_search
```

`route_io.hpp`: `RouteArgs::survey` (bool, default false). Grammar: `[--survey]`, a flag without a value. With `--survey`, the errors after "missing --map" gain "--survey excludes --route" (checked before "--route excludes --out"). `--out`, `--trace` and the search flags are parsed and ignored with `--survey`. `route_search_main.cpp`: with `survey`, print `surveyLines(map, args.map, args.team, args.suit)` to stdout, one per line, and exit 0.

### Blast radius

- New `:route_site` (0 rdeps). `:route_io`: 5 rdeps (`route_io.hpp` gains one bool). Everything is in `tools/route_search/`; nothing in the game.
- Files: `route_site.hpp`, `route_site.cpp`, `route_io.hpp`, `route_io.cpp`, `route_search_main.cpp`, `BUILD.bazel`. That is 6 files and one module, about 50-70 coder turns.

### Derived data

None. The survey reads maps and writes nothing. Map edits change survey output, which no test pins on real maps except the DC smoke below.

## Acceptance criteria

- `accessFan` on `flatFlagCourse()` is open on all 32 bearings for both stands.
- `accessGates` on dangerous_crossing_t2, for both teams: exactly two gates. Each centre is within 12° of the tunnel axis (abs 150° or 330°; the world axis of the base frame's local v, `dangerous_crossing_t2_test.cc`), each width is <= 8.
- `accessGates` on a fully open fan gives centre_half {0, 16, 32, 48}, width 8, in that order.
- Every gate and every launch point lies inside `effectivePlayBounds(map)`. Every launch spawn is a `legalSpawnGridDense` point and `spawnPickAllowed`.
- `spawnLaunches` returns at most 6 per kind, downhill first, each kind sorted by drop descending, with no kept pair breaking the spacing rule.
- `route_search --map dangerous_crossing_t2 --survey` prints two `survey fan` lines, the gate lines and the launch lines in the documented format, and exits 0 without a search line.

## Test contract

- `accessFan`:
  - flat course: all open;
  - a test map with one box enclosing the stand and a straight tunnel through it: open exactly on the bearings whose line stays inside the tunnel;
  - a closed box: all closed;
  - a stand in a pit deeper than 50 m: closed (band limit).
  Build the maps from `flatFlagCourse()` plus structures.
- `accessGates`:
  - all open gives 4 gates in the documented order;
  - one run of 12 bearings gives 2 pieces of 6;
  - a run of 9 gives widths 5 and 4 (integer split);
  - a run wrapping bearing 0 is one run;
  - none open gives empty;
  - a gate outside the play bounds is dropped (a course with tight bounds).
- `spawnLaunches`:
  - flat course: no candidates (nothing falls), so empty;
  - a course with one slope: downhill candidates only on bearings down the slope, `drop_mm` > 0, the spacing rule holds, and the size is <= 6 per kind;
  - jump `first` lies within `jumpLandingWindow(suit)` of its spawn (± one 4 m step for rounding).
- `jumpLandingWindow`: 0 < lo < hi for every suit, and lo and hi are multiples of 4000 mm.
- `parseRouteArgs`: `--survey` with no value; "--survey excludes --route"; repeats allowed.
- `surveyLines`: the format per line kind on the flat course (gates only).
- Smoke: the DC t2 two-gate check above through `surveyLines` or `accessGates` on the real map. It belongs in `route_search_smoke_test.cc` (data dep `//maps:dangerous_crossing_t2_ubdmap`; the label to be checked by the coder with `bazel query`).
- Do not test: candidate counts or drops on real maps, gate coordinates on real maps, constants.

## Playtest steps

- P-MOV-38:
  1. `bazel run //tools/route_search:route_search -- --map <m> --survey` for arx_novena_ta, dangerous_crossing_t2, katabatic_ta and raindance_t1.
  2. Compare the gate directions with the map in `./play --host <m>` free spectating.
  3. Correct: DC gates sit at the two tunnel mouths of each base, and the open maps give front, left, back and right. The top downhill launches start on real crests and run down real slopes.
  4. Wrong: a gate points into a wall, or a launch runs uphill.
  5. Over-corrected: a gate is missing where you know a runner enters straight.

## Sequencing

1. `route_site.hpp/.cpp` with `accessFan`, `accessGates`, `legalSpawnGridDense`; BUILD target `:route_site`.
2. `jumpLandingWindow`, `spawnLaunches`.
3. `surveyLines`; `RouteArgs::survey` and the grammar; the binary's `--survey` path; BUILD deps.

Each step builds on its own. Its window numbers assume `PLAN-route-spawn-start`'s air start. It may be coded in parallel with that plan, since the files are disjoint (only this plan edits `tools/route_search/BUILD.bazel`), but it merges after it. It cannot run in parallel with `PLAN-route-search-breadth`.

## Open questions

None.
