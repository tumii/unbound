# PLAN-projectile-team-tint: every round, rail beams included, tints by side through the projectile override

Status: ready
Pair: normal
Backlog source: the art critic's call on the merged minimap rail beam (relayed by the orchestrator, 12-07): "the default rail hue is nearly the minimap's team-1 teal and rim colour, so an enemy beam reads as 'ours'". Developer decisions in the planning session:
- tinting applies to the rail and all other projectiles;
- it is done through the existing own/enemy projectile override, not a new setting;
- the override's colours default to CORE's (own) and DEEP's (enemy) player colours, for a red-v-blue, warm-v-cold read;
- the strength is the player's override percentage (0 by default, so off);
- it stays gated on the `override` scheme.
Concept sources: guidance/unbound - hud.csv row 7 "colors, also a lot of 'world-colors' are configurable here. ... e.g. enemy heavy armor dark red, ..."; no deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player who wants rounds coloured by side sets the `override` scheme and a projectile percentage; every round then mixes the own or enemy colour into its weapon colour. That covers 3D heads, tracers, trails, the rail beam, 2D, the minimap and the top views.
Today three gaps stop that from working:
- the overview's shot dots (minimap, 3D top view, 2D bird's-eye) ignore the palette;
- rounds the client reconstructs from remote fire events carry `owner_team = 0`, so an enemy's round reads as no team's;
- the override colours default to white, so a player who only raises the percentage gets washed-out rounds, not sides.

## Scope

- In:
  - Defaults: `color_own_projectile` = CORE player colour, `color_enemy_projectile` = DEEP player colour (`GameConfig`, `configs/default.game.cfg`, `configs/tester.game.cfg`). Percentages stay 0.
  - `OverviewShot` carries `owner` and `owner_team`. The minimap, the 3D top view and the 2D bird's-eye draw shot dots in `roundKindColor(palette, owner, owner_team, kind)`.
  - `RemoteProjectileReconstructor` publishes each remote round with its owner's team.
- Out (non-goals and follow-ups):
  - Explosions and blast rings keep the weapon colour: `Explosion` (`unbound/state/explosion.hpp`) has no owner. Follow-up if wanted: an owner on `Explosion` (a state and snapshot change).
  - No change to the `default` or `canonical` schemes (developer decision: tint only under `override`).
  - No migration of installed `game.cfg` files. A player's existing file keeps `#FFFFFF` until edited; `configs/tumi.game.cfg` is the developer's own and is not touched.
  - The browser watch view (`serve/config_server.cpp:616`) has no viewer and so no own/enemy; it keeps `projectileHue`. The overview codec does not carry the new shot fields.
  - Rail colour itself (`unbound/common/weapon/projectiles.hpp` rail row, ISSUE 26-09-07-02) is unchanged.

## Current state

- `world/color_resolve.cpp:76` `resolveProjectileColor`: returns the weapon colour unless `settings.scheme == k_override`. Otherwise it mixes `side->projectile.color` at `side->projectile.percent` into it, where `side` comes from `colorRelation(viewer, owner_agent, owner_team)`:
  - own when `owner_agent` is the viewer's agent, or the team equals the viewer's numbered team;
  - enemy for another numbered team;
  - when the viewer is team 0, enemy for team 0;
  - otherwise neutral, which gives no mix (`color_resolve.cpp:35–44`).
- `render/visuals.hpp:84` `roundColor` and `:92` `roundKindColor` route through `paletteProjectile`. 3D heads, tracers and the beam, and 2D trails, already use them.
- Drawers that bypass the palette:
  - `render/hud.cpp:2695` `drawOverviewShotSymbol` (`projectileHue(kind)`; declared `render/hud.hpp:266`), used by the minimap (`hud.cpp`, shot loop) and the 3D top view (`renderer3d_impl.cpp` around 1488);
  - `render/renderer.cpp:295` 2D bird's-eye shots (`colorForProjectileKind`).
  - (Blasts at `renderer.cpp:286`, `hud.cpp:2700` and explosions at `renderer.cpp:2102`, `renderer3d_impl.cpp:2665` are out of scope, see above.)
- `overview/overview.hpp` `OverviewShot { x_mm, y_mm, kind }`; `buildOverviewFrame` fills it from each live non-flag projectile. Target `//src/unbound/overview:overview`, 379 dependents. `net/messages.hpp` `encodeOverview` writes `{i32 x_mm, i32 y_mm, u8 kind}` per shot and promises round-trip identity within the caps (for frames with empty beams).
- `client/remote_projectile_reconstructor.cpp:43–52`: a `k_fire` builds the round with `owner`, `weapon`, position, velocity and spawn tick, but no `owner_team` (stays 0). `step(now_tick, map, constraint, deployables, agents, rubber_patches)` receives the client's latest agents (`remote_projectile_reconstructor.hpp:153`).
- Config:
  - `config/game_config.hpp:226–229` and `:242–245` (`color_own_projectile_r/g/b = 255`, `_percent = 0`; enemy likewise), keys `color_own_projectile`, `color_enemy_projectile` (`#RRGGBB`) and their `_percent` (`config/game_config_fields.hpp:102–105`);
  - `shell/color_settings.cpp:28–37` maps them into `ColorSettings`;
  - `configs/default.game.cfg:33,41` and `configs/tester.game.cfg:33,41` hold `#FFFFFF`.
  - Target `//src/unbound/config:config`, 118 dependents.
- Canonical colours (`world/team_palette.hpp:35`): CORE = team 1, player `Color{85, 205, 235}` (#55CDEB); DEEP = team 2, player `Color{240, 120, 60}` (#F0783C).

## Design

- Config defaults:
  - `GameConfig::color_own_projectile_{r,g,b}` = 85, 205, 235 and `color_enemy_projectile_{r,g,b}` = 240, 120, 60, each documented as "CORE's player colour (`canonicalTeamColors(1).player`)" / "DEEP's player colour (`canonicalTeamColors(2).player`)". Percentages stay 0.
  - `configs/default.game.cfg` and `configs/tester.game.cfg`: `color_own_projectile = #55CDEB`, `color_enemy_projectile = #F0783C`.
  - The config page shows the new defaults through the existing field descriptors; no code change there.
- `OverviewShot`: add `std::uint64_t owner = 0; std::uint8_t owner_team = 0;`.
  - `buildOverviewFrame` copies `p.spawn.owner` / `p.spawn.owner_team`.
  - The codec stays as is; the docs of `encodeOverview`/`decodeOverview` say the two fields are not encoded and decode as 0, and that round-trip identity holds for frames whose shots have zero `owner` and `owner_team` (and empty beams).
- `drawOverviewShotSymbol(ImDrawList*, ImVec2 center, float radius_px, ImU32 color)`: the caller resolves the colour.
  - The minimap passes `colorU32` of `roundKindColor(palette, shot.owner, shot.owner_team, shot.kind)`; the 3D top view does the same with its palette.
  - `renderer.cpp:295` uses `roundKindColor(palette, shot.owner, shot.owner_team, shot.kind)`.
  - Every caller already has a `ColorPalette`; if the 3D top-view function lacks one, pass the member palette the rest of the 3D draw uses.
- Reconstructor:
  - when a tracked round is published for the first time, `owner_team` = the `spawn.team_id` of the agent in `agents` whose `spawn.agent_id == owner`, or 0 when there is none;
  - the value is kept from then on;
  - the unseen-ended list copies it as today (`.owner_team = t.state.spawn.owner_team`).
  - `owner_team` is also read by `applyExplosionForce` for friendly fire; a reconstructed round now carries the server's value.
- No new dependency edge: overview, render, client and config already reach what they read.

### Public API sketch

`overview/overview.hpp`:

```cpp
/// \brief One in-flight projectile.
struct OverviewShot {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    /// The projectile's body (`weapon::projectile` of its weapon).
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// The round's `spawn.owner` and `spawn.owner_team`, so a drawer can resolve its side colour
    /// (paletteProjectile). Not carried by the overview codec.
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(OverviewShot const&, OverviewShot const&) = default;
};
```

`render/hud.hpp`:

```cpp
/// \brief Draws one in-flight projectile's overview dot at an already-resolved screen point:
///   a filled circle of `radius_px` in `color` (the caller passes roundKindColor of the shot's
///   owner, team and kind, so the dot takes the viewer's projectile override like every other
///   round drawer).
void drawOverviewShotSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, ImU32 color);
```

`client/remote_projectile_reconstructor.hpp`, `step` `\detail`, added:

```
///   A round's `spawn.owner_team` is set when it is first published: the `spawn.team_id` of the
///   agent in `agents` whose `spawn.agent_id` equals its `spawn.owner`, else 0; it is kept after.
```

`config/game_config.hpp`: the six default ints and their docs as above.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `overview/overview.hpp` | `//src/unbound/overview:overview` | 379 |
| `net/messages.hpp` (doc) | `//src/unbound/net:messages` | 193 |
| `config/game_config.hpp` | `//src/unbound/config:config` | 118 |
| `render/hud.hpp` | `//src/unbound/render:hud` | 19 |
| `client/remote_projectile_reconstructor.hpp` (doc) | `//src/unbound/client:remote_projectile_reconstructor` | 15 |

`overview.hpp` and `messages.hpp` change in step 1 alone (two defaulted fields plus doc).
Files: `overview/overview.{hpp,cpp}`, `net/messages.hpp`, `render/hud.{hpp,cpp}`, `render/renderer.cpp`, `render/renderer3d_impl.cpp`, `client/remote_projectile_reconstructor.{hpp,cpp}`, `config/game_config.hpp`, `configs/default.game.cfg`, `configs/tester.game.cfg`: 12 files.
Modules: overview, render, client and config (one-line defaults). This exceeds three modules, but the config part is a value change with no logic; splitting it off would ship a tint whose default colours are white. About 50 coder turns.

### Derived data

None in maps, holds, layouts or the snapshot (reconstructed rounds are client-side; `owner_team` is already serialized and unchanged on the server).
`configs/default.game.cfg` changes with `GameConfig{}`. STATUS's colour line (`docs/status/config.md` or `presentation.md`, wherever the override scheme is described): the orchestrator notes the new defaults and that all round drawers, overview dots included, follow the projectile override.

## Acceptance criteria

- `GameConfig{}` has own projectile colour equal to `canonicalTeamColors(1).player` and enemy equal to `canonicalTeamColors(2).player`, percentages 0. `configs/default.game.cfg` and `configs/tester.game.cfg` carry `#55CDEB` / `#F0783C` (test or diff).
- `OverviewShot` carries `owner`/`owner_team` copied from the round (test); the codec docs state they are not encoded, and a frame with non-zero owner fields decodes with them 0 and everything else equal (test).
- Minimap, 3D top view and 2D bird's-eye shot dots use `roundKindColor` (diff); `grep -n 'projectileHue\|colorForProjectileKind(shot' src/unbound/render/hud.cpp src/unbound/render/renderer.cpp` shows no shot-dot use.
- A reconstructed remote round's `owner_team` equals its owner's team in the client's agents, and 0 when the owner is unknown (test).
- With `override`, own percent 50 and enemy percent 50, an own round and an enemy round resolve to different colours through `paletteProjectile`, and with percent 0 both equal the weapon colour (test over `resolveProjectileColor`, every projectile kind).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- Config: `GameConfig{}` projectile colours equal the CORE and DEEP player colours (relation, not literals); serializing `GameConfig{}` and parsing `configs/default.game.cfg` agree on the six fields.
- `resolveProjectileColor` (existing tests extended):
  - for each scheme × relation, with the new defaults: `default`/`canonical` give the weapon colour; `override` at 0% gives the weapon colour; `override` at p > 0 gives `mixPercent(weapon, side colour, p)`;
  - an own and an enemy round differ at p > 0 for every projectile kind;
  - a neutral relation (spectator viewer) gives the weapon colour.
- `buildOverviewFrame`: `owner`/`owner_team` copied for every shot.
- Codec: round trip of a frame with owner fields set, as in the acceptance line.
- Reconstructor:
  - ingest a `k_fire` from owner A, step with agents containing A on team 2: the published round has `owner_team == 2`;
  - owner missing from `agents`: 0;
  - A changing team later (a second step with A on team 1) does not change the round's `owner_team`;
  - the unseen-ended entry carries the same team.
- Do not test: pixel colours of drawn dots, exact mix results beyond `mixPercent`.

## Playtest steps

P-HUD-61 Side tint on rounds (`./play --host`, 3D, 1280x720 and 1920x1080, `/force map ubdev_rolling_hills`, `/force mode tdm`, you on team 1, `/force bot spawn 2 2 m`; a second client `./play --connect 127.0.0.1` on team 2 with the railgun as arm weapon).
- On the host open `--configure` (or the in-game colour settings): scheme `override`, own projectile 40%, enemy projectile 40%, colours at their new defaults.
- Fire discs, the chaingun and the railgun on both clients.
- Correct, on the host: own rounds lean cyan-blue, enemy rounds (bots and the second client) lean orange-red, in the world, as trails, as the rail beam, and as minimap dots and the minimap rail line; the weapon's own hue is still recognisable. The same holds mirrored on the second client.
- Then set both percentages to 0. Correct: every round is in its plain weapon colour.
- Wrong: enemy rounds from the second client untinted while bots' rounds are tinted (remote team missing), minimap dots in plain weapon colour while world rounds are tinted, tint visible with scheme `default`.
- Over-corrected: weapon hues no longer distinguishable at 40%.

## Sequencing

1. `overview/overview.hpp` (`OverviewShot` fields), `net/messages.hpp` doc. Builds alone.
2. `overview.cpp` fills the fields.
3. `render/hud.{hpp,cpp}` `drawOverviewShotSymbol` takes a colour; minimap, `renderer3d_impl.cpp` top view and `renderer.cpp` bird's-eye pass `roundKindColor`. One commit (signature and callers).
4. Reconstructor `owner_team`.
5. Config defaults and the two shipped `.cfg` files.

Steps 4 and 5 are independent of 1–3. Not held: no kernel or snapshot change, so it can run before or during the advent series. Conflicts with PLAN-beam-3d-stateless only in `renderer3d_impl.cpp` (different functions) and in the reconstructor's `step` (different lines); the orchestrator should not run them in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch has `\brief`; no precondition.
- [x] Every number has a source (CORE/DEEP player colours from `team_palette.hpp:35`; percentages 0 by decision).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed (`default.game.cfg`).
- [x] P-HUD-61 is free (P-HUD-60 is the minimap rail beam, the highest); issue 26-09-07-02 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; widely included headers change in step 1 alone; the module count is justified.
- [x] Simulation invariants: no sim change; the client's reconstructed rounds gain the server's `owner_team`.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
