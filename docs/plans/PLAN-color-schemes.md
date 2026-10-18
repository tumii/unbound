# PLAN-color-schemes: team, player and effect colour roles with default, canonical and override schemes

Status: ready
High pair: no
Backlog source: docs/backlog/add-advanced-customizable-color-handling.md
Concept sources: guidance/unbound - hud.csv row `colors`: "also a lot of 'world-colors' are configurable here. Emissives of armors/weapons can be locally modified in great detail. e.g. enemy heavy armor dark red, light armor light red, or enemy cappers cyan, enemy offenders yellow, ... weapons can be shown emiting their 'size' (s/m/l) or their carriers etc."; guidance/unbound - armors - public summary.csv row `commonalities`: "... furthermore all armors have a fair amount of emissive highlights." No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every drawn colour comes from one of three roles: **team** (armour base, deployable base, HUD backgrounds), **effect** (thrusters, shields, flag cloth, HUD outlines, overview spawn zones and every other "which team is this" mark) and **player** (targeting lasers, armour emissives, names in the event log).
A local `color_scheme` setting picks how the roles resolve: `default` (each player's own colours), `canonical` (the team's colours for CORE/DEEP) or `override` (canonical plus per-role mixins, separately for own and enemy side, including rounds).
The teams become CORE and DEEP with the developer's palette.
This is the HUD concept's "world-colors are configurable", and it replaces the absolute red/blue palette that issue 26-08-04-00 says paints the game into a corner.

## Scope

- In:
  - The three-role colour model, the canonical palette and team names for CORE (team 1) and DEEP (team 2), placeholder colours and names for teams 3 and 4, and a no-team triple for team 0.
  - A pure, SDL-free resolver: `(settings, viewer, identity) -> {team, player, effect}`, team-owned things (flag, zone, HUD) and rounds.
  - One resolved `ColorPalette`, owned by the shell and rebuilt only when the colour settings or the viewer change. Renderers, HUD, ui and the few `main.cpp` readers get it as `ColorPalette const&` and only look colours up in it; none of them reads a colour key or interprets the scheme.
  - The `player`-domain config keys `color_scheme` and 16 override keys, all applied live.
  - Both renderers and the HUD draw from the roles as listed under "Role map". `teamTinted`, `markerTeamColor`, `k_team_tint_strength`, the dulled team plates and the fixed shield blue go away.
  - A new HUD token `team_bg=1`: the element's background RGB is the viewer's team colour, keeping the `bg=` alpha. `default.hud.cfg` uses it wherever it uses `team_border=1`.
  - Every user-facing text that names a numbered team uses the team name (`CORE`, `DEEP`, `team 3`, `team 4`).
  - The SDL-free copies of the palette move to canonical effect colours: the browser watch view, the map editor's `views.js` and `maps/skatepark_source/gen_skatepark.py`.
- Out (non-goals and follow-ups):
  - Team-owned buildings: map-format team marking, 50 % team colour in the fill, effect-coloured grid and outlines. The backlog draft defers this to the next plan. Issue 26-10-11-15 stays open for it.
  - Per-projectile-kind, per-suit or per-role-of-player overrides (the CSV's "enemy heavy armor dark red, enemy cappers cyan"). One colour per side covers rounds here.
  - Explosion flashes keep their weapon colour, because `Explosion` carries no owner.
  - Server-announced or per-map team palettes, and a change to the wire format or the roster (player and effect colours already ride `k_roster`).
  - The visor colour (issue 26-09-28-06 (a)) and the event-feed collisions (issue 26-09-15-02). Both stay open.
  - HUD shield bar colour (`k_shield_bar_color`), debug and banner tones, the chat "all"/spectator colours and the grapple line. All unchanged.
  - Sim, snapshot and kernel hash: untouched (presentation only).

## Current state

- `src/unbound/world/team_palette.hpp` (`//src/unbound/world:team_palette`, deps `//unbound/game:game_mode`): `TeamHue` (float RGB), `k_no_team_hue`, `teamHue(team_id)` (1 red, 2 blue, 3 gold, 4 green), `k_team_names = {"", "red", "blue", "gold", "green"}`. Tests in `team_palette_test.cc`.
- `unbound/common/color.hpp` (`//unbound/common:color`): `Color` (U8 RGBA), `ColorF32`, `toFloat`, `mix` (50/50).
- `src/unbound/render/visuals.hpp`: `teamColor` (SDL wrapper over `teamHue`), `markerTeamColor`, `teamTinted` (60 % toward team, `k_team_tint_strength`), `k_spawn_zone_unbound_color`, `spawnZoneColor(zone_team, serves_viewer)`/`spawnZoneOutlineColor`, `k_shield_border_color`, `k_deployable_full_color`/`k_deployable_empty_color` and `deployableColor(hitpoint_fraction)` (grey to red), `k_bot_effect_color`, `chatLineColor(scope, sender_team, own_team)`, `opaqueSdlColor(Color)`, and `isNumberedTeam` (beside `MatchBannerViewer`).
- Private copies of the numbered-team test: `ui/event_log.hpp` `eventLogNumberedTeam`, `ui/flag_highlight.hpp` (inline `viewer_team >= 1 && viewer_team <= k_max_teams`).
- `src/unbound/render/entity_visual_tuning.hpp`: `dulledArmorColor`, `suitArmorColor(team, player)`, `suitMeshPalette(armor, identity, effect)` (primary armour, secondary effect, undersuit = armour × `k_undersuit_tone_scale`, emissive identity), `mannequinPalette`, `eyeOrbColor`, `k_shield_shell_color` (from `k_shield_border_color`).
- The frame shell (`//src/unbound/shell`, SDL- and ImGui-free, MAP assertion 14) owns the per-frame logic; `main.cpp` pumps, calls `stepShell` once and applies its outputs.
  - `stepShell(ShellState&, FrameInputs const&)` reads the live config through `FrameInputs::config` every frame; the local agent id is `ShellState::funnel.local_agent_id`, the local team `SessionView::local.server_team`, replay playback `ShellSession::replay_mode`.
  - `shell/frame_scene.cpp` (target `//src/unbound/shell:frame_scene`, namespace still `unbound::app`): `buildFrameScene(FrameSceneInput)`. `RenderAgent::body_color/effect_color` come from the roster tag (`AgentIdentity::body_color`/`effect_color`, `Color`); bots get `k_bot_body_color` `{0.6,0.6,0.68}` / `k_bot_effect_color` `{0.7,0.7,0.78}`. `FrameScene::ego_body_color/ego_effect_color` are copied from `FrameSceneInput`.
  - `shell/frame_assembly.cpp` fills `FrameSceneInput` (~335, ego colours ~375 from the `EgoContext` that `shell.cpp` ~644 copies from `FrameInputs::ego_body_color/ego_effect_color`) and calls `buildFrameScene` (~434).
  - `shell/hud_state.cpp`: `buildHudState`, shared with `tools/scene_viewer`; sets `HudState::local_team` (~125, from `server_team` ~174).
  - `shell/shell.hpp` `SpawnButtonView::team` (the button takes that team's hue in `main.cpp`), `FrameLabels::chat_own_team`.
  - `shell.cpp` and `frame_assembly.cpp` call `ui/session_derivations` (announce and event-log feeds).
- What `main.cpp` still does with colours today (each is a step this plan removes or reduces to one read):
  - Locals `player_color`/`player_effect_color` (~502, re-set on config apply ~1685) copied into `FrameInputs::ego_body_color/ego_effect_color` (~1306) and into `PreviewFrame::effect_color` (~1830).
  - Score bar: per team `teamColor(team)` into `MatchHudView::team_colors` (~1745); `hud.cpp` ~1517 reads it.
  - Spawn button hue: `teamColor(button.team)` (~1887).
  - `chatScopeColor` (~152), the `ui::ScopeColorFn` adapter over `chatLineColor`, passed to `ui::chatOverlayLinesFrom` (~1477).
- `app/preview_overlays.{hpp,cpp}` (main-owned, builds `FrameScene::marker_beams`/`trajectory_tubes`): `markerBeamColor(turret)`, `markerTeamColor` at ~149 (other agents' V laser) and ~232 (turret beam); `PreviewFrame::effect_color`, `viewer_id`, `viewer_team`.
- Callers of the team palette, all of which this plan rewrites (`grep -rn 'teamColor\|teamTinted\|teamHue\|markerTeamColor\|k_team_names\|k_no_team_hue\|k_shield_border_color\|k_bot_body_color\|k_bot_effect_color\|isNumberedTeam' src unbound tools maps`; line numbers are approximate):
  - 3D: `renderer3d_impl.cpp` (119 `k_flag_stand_color = deployableColor(1.0)`, ~390-393 ego, 568 flag, 663-665 agents, 1269 shield shell, 1343 flag, 1377-1380 agents).
  - Effects: `entity_effects.cpp:579` (marker emitter), thruster/laser box/arm palettes; Doxygen in `entity_effects.hpp`.
  - 2D: `renderer.cpp` (246 overview flag, 316 overview agent ring, 577 nameplate, 1132/1648 shield border, 1251 flag patch), `renderer2d_impl.cpp` (143, 224); Doxygen in `renderer.hpp`.
  - HUD: `hud_overlays_3d.cpp:81`, `hud.cpp` (273-277 team border, 1478/1555 flag marks, 1517 score bar, 1633 compass target, 1750 `teamHueU32`, 1803/1848/1853 player list, 2072/2136 minimap rings), `hud_common.cpp` (147 comment, 218/233 scoreboard header "team %u"); Doxygen in `hud.hpp`, `hud_layout.hpp`, `view_state.hpp:359`, `hud_overlay_tuning.hpp:140`.
  - ui: `session_derivations.cpp` (50/69 score rows, 77/89 `k_team` tint, 188 winner name) and `.hpp`; `flag_announcement.hpp` `flagWordSegment`.
  - shell: `frame_scene.cpp` (16-17, 93-100).
  - app: `preview_overlays.cpp/.hpp`, `main.cpp` (152, 1745, 1887), `shell_panels.cpp` (team pick labels, ~106-113).
  - Tools and browser: `tools/scene_viewer/scene_viewer.cpp` (471, 495, 525 comment, 708-709 ego colours), `serve/config_server.cpp` (2984-2989, browser watch view), `maps/tools/editor/views.js` (`teamColor`), `maps/skatepark_source/gen_skatepark.py` (`TEAM_HUES`, `muted_team_grid`; test `EachTowerGridIsTintedTowardItsTeam`).
- HUD grammar (`render/hud_layout.hpp`, `HudElement`): `bg`, `border`, `color`, `team_border` (border in `teamColor(HudState::local_team)`). `defaultHudLines()` seeds `configs/default.hud.cfg`, which is pinned line for line. The 7 `team_border=1` lines are `status_box`, `weapons_box`, `minimap`, `score`, `compass` and the player lists.
- Config: `player_color`, `effect_color` are `ColorField`s in the `player` domain (`config/game_config_fields.cpp` ~385; `GameConfig::player_color_r/g/b`, `effect_color_r/g/b`). The whole `player` domain applies live (`app/config_menu.hpp`). `k_advanced_keys` (`game_config_fields.cpp` ~272) lists 25 keys (the comment on `FieldDescriptor::advanced` repeats them). `//src/unbound/config` depends on `//unbound/game:game_mode`, not on world.
- STATUS "Rendering 3D", "HUD, menus, UI" and "Config" describe the palette as it is today.
- Issues touched:
  - Closed by this plan: `low-26-08-04-00-team-colour-palette-model.md` (all of (a) the model, (b) deployable faction colour, (c) marker beam colour).
  - Edited by this plan: `low-26-09-28-06-visor-undersuit-colour-roles.md` loses item (b), because the undersuit tone is decided here as team colour × `k_undersuit_tone_scale`.
  - Left open: 26-09-15-02, 26-09-30-19, 26-10-11-15, 26-09-20-02.

## Design

### Model

Three roles per drawn agent: `team`, `player`, `effect` (`ResolvedColors`).
A team-owned thing (flag, spawn zone, HUD element, the team marks on overview, compass, scoreboard and chat) resolves through its team alone.
A round resolves through its owner.

Canonical palette (`TeamColors{team, effect, player}`, source: backlog draft for teams 1-2, developer decision for 3-4 and 0):

| team | name | team | effect | player |
|---|---|---|---|---|
| 1 | `CORE` | `#303E55` Dark Slate Blue | `#35B6A4` Glacial Teal | `#55CDEB` Ice Cyan |
| 2 | `DEEP` | `#383B40` Dark Gunmetal | `#F2C14E` Molten Gold | `#F0783C` Forge Orange |
| 3 | `team 3` | `#3A3A3A` | `#F2CC33` (today's gold hue) | `#F8E599` (gold 50 % toward white) |
| 4 | `team 4` | `#3A3A3A` | `#59D973` (today's green hue) | `#ACECB9` (green 50 % toward white) |
| 0 / other | `""` | `#4A4E57` (engineering: neutral gunmetal) | `#B3B3C7` (today's bot effect grey) | `#9999AD` (today's bot body grey) |

All entries have alpha 255.
`k_no_team_hue` is removed, and `k_no_team_colors.effect` takes its place everywhere (zone fill for "unbound", teamless HUD border, overview neutral).

Relation of a viewer to an agent (`colorRelation`), in order:
1. A viewer agent id that is non-zero and equal to the agent's id gives `k_own`.
2. Viewer on a numbered team: same team gives `k_own`, anything else gives `k_enemy`.
3. Viewer on team 0 (teamless play, FFA): an agent on team 0 gives `k_enemy`, an agent on a numbered team gives `k_neutral`.
4. Viewer on `k_spectator_team` or any other value gives `k_neutral`.

Relation of a viewer to a team (`teamRelation`): a viewer on a numbered team gets `k_own` for the same team and `k_enemy` for any other. Every other viewer gets `k_neutral`.

The viewer is the local player: `{ShellState::funnel.local_agent_id, SessionView::local.server_team}`.
A replay and the scene viewer use `ColorViewer{0, k_spectator_team}`.
A spectator (also while following someone), a replay and the scene viewer have relation `k_neutral` to everyone, so `override` looks like `canonical` for them.

Resolution per scheme, where `C` is `canonicalTeamColors(team)` or `k_no_team_colors` for a team that is not numbered, `own_player`/`own_effect` are the identity's configured colours (nullopt for a bot), and `side` is the override set picked by the relation (none for `k_neutral`):

| role | `default` | `canonical` | `override` |
|---|---|---|---|
| team | `C.team` | `C.team` | canonical, then `mixPercent(·, side.team)` |
| player | `own_player` or `C.player` | numbered team: `mixPercent(C.player, own_player, 25)` (`C.player` for a bot); team 0: as `default` | canonical, then `mixPercent(·, side.player)` |
| effect | `own_effect` or `C.effect` | numbered team: `C.effect`; team 0: as `default` | canonical, then `mixPercent(·, side.effect)` |
| round | weapon colour | weapon colour | `mixPercent(weapon colour, side.projectile)` |

Team-owned things use `resolveTeamColors`: `C` in `default` and `canonical`, and in `override` the mixins of the side `teamRelation` picks.
Rationale for team 0 in `canonical`: FFA has no team canon, so own colours keep players apart.
`k_canonical_own_player_percent = 25` (developer decision) lives in `world/color_resolve.hpp`.

### Data flow: one persisted palette, rebuilt on change, passed by const reference

The palette changes rarely: on a config edit, a team switch or spectate, or entering a replay. The shell already reads the live config every frame (`FrameInputs::config`) and knows the viewer, so it owns the palette and is its only writer:

1. `ShellState::palette` (`world::ColorPalette`) persists from frame to frame; `makeShellState` builds it from the launch config and viewer.
2. Each frame, before routing, `stepShell` computes `colorSettingsFromConfig(*in.config)` and the viewer and calls `refreshColorPalette(state.palette, settings, viewer)`, which rebuilds the palette only when either differs from what it holds. This compares a few dozen bytes a frame and needs no "config changed" signal; it is the same diff-each-frame pattern `main.cpp` uses for the live identity. The ego's configured colours (`player_color_*`, `effect_color_*`) are read from the same config.
3. Every consumer receives `world::ColorPalette const&` as a function parameter, never as a copy and never as a struct member (a reference member would make `FrameScene`, `HudState` and `ShellOutputs` non-default-constructible and non-assignable):
   - `buildFrameScene(input, palette)` resolves `RenderAgent::colors` and `FrameScene::ego_colors` with `paletteAgent`. Agent colours are resolved every frame, because agents join, leave and switch teams between palette changes (one resolve per visible agent).
   - `Renderer::drawFrame(scene, hud, palette)`; inside both backends and the HUD (`drawHudLayout(hud_state, palette, w, h)`), every helper that draws a team, round or owner colour takes `ColorPalette const&`.
   - The ui feeds, `assembleFrame` and the preview overlays take it the same way.
   - `main.cpp` passes `shell.palette` (it already owns and reads the `ShellState`) to `drawFrame`, `chatOverlayLinesFrom` and the preview cache.
4. Renderers, HUD, ui and `preview_overlays` only call the palette lookups (`paletteTeam`, `paletteAgent`, `paletteProjectile`) or read `RenderAgent::colors`. None of them includes `color_resolve.hpp`, reads a `color_*` config key or a `ColorSettings` field.

`main.cpp` therefore loses its colour work: the `player_color`/`player_effect_color` locals and their re-set on config apply, `FrameInputs::ego_body_color/ego_effect_color`, the score-bar colour loop and the spawn-button hue lookup. What stays is passing `shell.palette` along in three calls.
A config edit applies on the next frame without any apply code.

### Role map (what each renderer draws in which role)

- **team**:
  - Suit armour primary tone, used as is with no `dulledArmorColor`. `dulledArmorColor` and `suitArmorColor` are deleted.
  - Undersuit tone = team × `k_undersuit_tone_scale` (`suitMeshPalette`'s rule, unchanged).
  - Mannequin primary.
  - Deployable body at full hit points: `deployableColor(base, hp)` lerps from the owner's team colour to `k_deployable_empty_color`. The `k_deployable_full_color` constant is deleted.
  - 2D capsule fill.
  - HUD `team_bg=1` background RGB.
  - Event-log name outline.
- **effect**:
  - Thruster emissive, idle glow, flames and backfire (already the `effect_color` parameter).
  - Agent shield shell (3D `k_shield_shell_color` RGB becomes the agent's effect, alpha stays 0.3) and the 2D shield border.
  - Deployable shield shell (owner's effect).
  - Melee swing slabs, ski dish (already effect).
  - Suit mesh secondary tone (unchanged rule).
  - Through `paletteTeam(palette, team).effect`:
    - flag cloth (3D) and flag patch (2D)
    - HUD flag marks
    - the `flagWordSegment` team tint
    - `team_border=1` outlines and the player-list border and title
    - spawn-zone fill and outline (`spawnZoneColor(zone_team, ...)`)
    - overview and minimap agent rings and flag symbols
    - compass target marks
    - scoreboard team header, score bar team colours (`hud.cpp` from the palette parameter; `MatchHudView::team_colors` is deleted)
    - chat team-line colour, spawn-button hue (`SpawnButtonView::hue`, resolved by the shell)
    - the `k_team` segment tint in `session_derivations`
- **player**:
  - Suit mesh emissive tone, mannequin secondary and emissive, eye orbs, hands and arms (`body_color` today).
  - Wrist-laser box and its beam: `preview_overlays.cpp` ~149 uses the lasering agent's player colour (`sceneAgentColors(scene, palette, ...)`).
  - Marker turret emitter, beam and path tube: the owner's player colour (`preview_overlays.cpp` ~232, `entity_effects.cpp` ~579), through `sceneAgentColors(scene, palette, deployable.spawn.owner, deployable.spawn.team_id)`.
  - 2D nameplate text.
  - Event-log name fill.
- **round**: projectile head and trail colour (both backends) through `paletteProjectile(palette, p.spawn.owner, p.spawn.owner_team, weapon colour)` (`ProjectileSpawn::owner`/`owner_team`). Explosion flashes are unchanged.

### Modules and files

- `unbound/common/color.hpp`: add `mixPercent`.
- `src/unbound/world/team_palette.hpp` (target `:team_palette`, deps `//unbound/game:game_mode`, `//unbound/common:color`):
  - Replace `TeamHue`/`teamHue`/`k_no_team_hue` with `TeamColors`, `canonicalTeamColors`, `k_no_team_colors`.
  - `k_team_names` gets the new names.
  - `isNumberedTeam` (moved here from `render/visuals.hpp`). `visuals.hpp`, `ui/event_log.hpp` (`eventLogNumberedTeam` deleted) and `ui/flag_highlight.hpp` call it instead of their private copies.
- New `src/unbound/world/color_scheme.hpp` (target `:color_scheme`, deps `//unbound/common:color`): data only (`ColorScheme`, `ColorOverride`, `SideOverrides`, `ColorSettings`, `ColorViewer`, `ColorIdentity`, `ColorRelation`, `ResolvedColors`, `colorSchemeFromName`/`colorSchemeName`).
- New `src/unbound/world/color_resolve.hpp/.cpp` (target `:color_resolve`, deps `:color_scheme`, `:team_palette`, `//unbound/game:game_mode`, `//unbound/common:color`): the algorithms. Test `color_resolve_test.cc`. Only `:color_palette` and tests include it.
- New `src/unbound/world/color_palette.hpp/.cpp` (target `:color_palette`, deps `:color_resolve`, `:color_scheme`, `:team_palette`, `//unbound/game:game_mode`): `ColorPalette`, `buildColorPalette`, `refreshColorPalette`, the lookups `paletteTeam`, `paletteAgent`, `paletteProjectile`. Test `color_palette_test.cc`. This is the one colour header every consumer includes.
- `config`: 17 new `GameConfig` members and descriptors. No new edge: config keeps strings and ints and depends on nothing new.
- New `src/unbound/shell/color_settings.hpp/.cpp` (target `//src/unbound/shell:color_settings`, deps `//src/unbound/config`, `//src/unbound/world:color_scheme`): `colorSettingsFromConfig`. Test `color_settings_test.cc` beside it. The shell already depends on `//src/unbound/config`; no new package edge.
- `shell`:
  - `ShellState` gains `world::ColorPalette palette`; `makeShellState` builds it, `stepShell` refreshes it as described under "Data flow", with `ColorViewer{state.funnel.local_agent_id, view.local.server_team}`, or `{0, k_spectator_team}` when `in.session->replay_mode`. `stepShell`'s `\detail` names the refresh in its step 1. It also takes the ego's colours from `in.config` (`EgoContext::ego_body_color/ego_effect_color` filled from the config instead of `FrameInputs`).
  - `ShellOutputs` gets no palette field; `main.cpp` reads `shell.palette`.
  - `FrameInputs::ego_body_color/ego_effect_color` are deleted.
  - `SpawnButtonView::team` becomes `Color hue` (`paletteTeam(palette, local team).effect`); the button's doc says so.
  - `FrameLabels::chat_own_team` stays (the chat scope rule still needs it).
  - `assembleFrame` takes `world::ColorPalette const&` and passes it to `buildFrameScene`. `buildHudState` is unchanged (the HUD gets the palette at draw time). `tools/scene_viewer` owns one `ColorPalette const palette = buildColorPalette(ColorSettings{}, ColorViewer{0, k_spectator_team})` and passes it to `buildFrameScene` and `drawFrame`.
  - `frame_scene.cpp`: `buildFrameScene(FrameSceneInput const&, world::ColorPalette const&)`. `FrameSceneInput::ego_body_color/ego_effect_color` become `ego_player`/`ego_effect` (`Color`, the configured colours); `buildFrameScene` resolves `FrameScene::ego_colors` and every `RenderAgent::colors` with `paletteAgent`. Identity: the roster tag's `AgentIdentity::body_color`/`effect_color` (nullopt for an agent with no tag, which is a bot). `k_bot_body_color`/`k_bot_effect_color` are deleted (now `k_no_team_colors` and the canon).
  - `shell.cpp`/`frame_assembly.cpp` pass `state.palette` to the `ui/session_derivations` feeds they call.
  - Edges: `shell:frame_scene`, `shell:frame_assembly`, `shell:shell` gain `//src/unbound/world:color_palette`; `shell:shell` gains `:color_settings`.
- `render:api`:
  - `RenderAgent::body_color/effect_color` become `RenderAgent::colors` (`RenderAgentColors{RenderColor team, player, effect}`).
  - `FrameScene::ego_body_color/ego_effect_color` become `FrameScene::ego_colors`.
  - `Renderer::drawFrame(FrameScene const&, HudState const&, world::ColorPalette const&)`. `FrameScene` and `HudState` get no palette member.
  - `MatchHudView::team_colors` is deleted (the HUD reads the palette parameter).
  - New lookup beside `scenePresentationOf`: `sceneAgentColors(scene, palette, agent_id, team_id)`.
  - Edge `render:api -> world:color_palette` (render already depends on world; no new package edge).
- `render/visuals.hpp`:
  - Delete `teamColor`, `teamTinted`, `markerTeamColor`, `k_team_tint_strength`, `k_spawn_zone_unbound_color`, `k_shield_border_color`, `k_bot_effect_color`, `k_deployable_full_color`, `isNumberedTeam` (moved to world).
  - Reuse `opaqueSdlColor(Color)` for every palette colour.
  - `spawnZoneColor`/`spawnZoneOutlineColor` take the resolved zone effect colour instead of a team id: `spawnZoneColor(SDL_FColor zone_effect, bool serves_viewer)`.
  - `deployableColor(SDL_FColor base, double hitpoint_fraction)`. `renderer3d_impl.cpp`'s `k_flag_stand_color` keeps today's grey as its own literal (`{0.55f, 0.58f, 0.62f, 1.0f}`), because a flag stand has no owner.
  - `chatLineColor` takes the resolved sender team effect (nullopt for no numbered team).
- `render/hud_layout`: new boolean token `team_bg` (types `panel`, `minimap`, `score`, `compass`, `player_list`; same type rule as `team_border`). It round-trips, and `team_bg=` on any other type is the same "unknown key" error class as `team_border`.
- HUD, 2D and 3D backends: every call site in "Current state" moves to the role map, reading the `drawFrame` palette parameter (threaded as `ColorPalette const&` into the helpers that need it, including `drawHudLayout`), `RenderAgent::colors` and `sceneAgentColors`.
- `ui`:
  - `session_derivations`: `scoreRowsFrom`, `eventLogFrom`, `announcementsFrom` and `chatOverlayLinesFrom` take `world::ColorPalette const&`; the `k_team` tint and team colours read `paletteTeam(palette, t).effect`, the winner text `k_team_names`.
  - `ui::ScopeColorFn` gains a trailing `world::ColorPalette const&` argument, which `chatOverlayLinesFrom` forwards.
  - `flagWordSegment` tints through the palette it is given.
  - Edge `ui -> world:color_palette` (ui already depends on world; no new package edge).
- `app` (`main.cpp` keeps only reads):
  - Delete the `player_color`/`player_effect_color` locals, their config-apply re-set and the `FrameInputs` copy (the shell reads the config). `local_identity` is unchanged.
  - Delete the score-bar colour lines in the match-view loop (~1745).
  - The spawn button converts `button.hue` (no lookup).
  - `chatScopeColor` gains the palette argument and calls `chatLineColor` with `paletteTeam(palette, sender_team).effect` for a numbered sender; `main.cpp` passes `shell.palette` to `chatOverlayLinesFrom` and `drawFrame`.
  - `preview_overlays`: `PreviewFrame::effect_color` is deleted. `PreviewOverlayCache::update(PreviewFrame const&, FrameScene const&, world::ColorPalette const&)` and `buildPreviewOverlays(inputs, scene, palette)` take the frame's built scene and the palette; the ego's laser uses `scene.ego_colors`, other agents and turrets `sceneAgentColors`, and `markerBeamColor(turret, scene, palette)` likewise. The cache keeps a copy of the palette it last built with and rebuilds when the passed palette differs (`operator==`), so a palette change recolours cached beams on the next frame.
  - `shell_panels.cpp` team pick labels read `k_team_names`.
- Browser watch view (`serve/config_server.cpp` ~2984) uses `canonicalTeamColors(team).effect` (`k_no_team_colors.effect` for other teams).
- `maps/tools/editor/views.js` `teamColor` mirrors the canonical effect column (comment points at `world/team_palette.hpp` `canonicalTeamColors`).
- `gen_skatepark.py` `TEAM_HUES` mirrors the canonical effect colours of teams 1-2. Re-bake `skatepark`, and update `EachTowerGridIsTintedTowardItsTeam` to assert the grid leans toward `canonicalTeamColors(team).effect` (a relation, not the literal).
- `docs/MAP.md`: the world section names `team_palette`, `color_scheme`, `color_resolve`, `color_palette`; the shell section names `color_settings` and that the shell builds the frame's palette.
- Dependency rules: no new package edge. Confirm with `scripts/dependency-graph.sh --check`.

### Config keys (`player` domain, live; `configs/default.player.cfg` lists all)

- `color_scheme` = `default` | `canonical` | `override` (EnumField; default `default`; not advanced).
- For each `<side>` in `own`, `enemy` and each `<role>` in `team`, `player`, `effect`, `projectile`:
  - `color_<side>_<role>` (ColorField, default `#FFFFFF`)
  - `color_<side>_<role>_percent` (IntField 0..100, default 0)
  - These 16 keys are advanced: append them to `k_advanced_keys` (25 to 41) and to the list in `FieldDescriptor::advanced`'s comment.
- `docs/KEYS.md`: no change (no bindings).

### Numbers

| value | where | source |
|---|---|---|
| CORE/DEEP triples, names | `world/team_palette.hpp` | backlog draft |
| teams 3/4 triples and names, team-0 triple | `world/team_palette.hpp` | developer decision (placeholders); team-0 effect/player = today's bot greys |
| `k_canonical_own_player_percent` 25 | `world/color_resolve.hpp` | developer decision |
| override defaults `#FFFFFF`, 0 % | `config/game_config.hpp` | engineering: 0 % is a no-op |
| shield shell alpha 0.3, deployable shell alpha 0.35, `k_undersuit_tone_scale` 0.5 | unchanged | existing |

### Public API sketch

```cpp
// unbound/common/color.hpp
/// \brief `base` moved `percent` % of the way toward `over`, per RGB channel, rounded to nearest
///   (half up): `(base * (100 - p) + over * p + 50) / 100` with `p = clamp(percent, 0, 100)`.
///   Alpha is `base`'s. 0 returns `base` exactly; 100 returns `over`'s RGB with `base`'s alpha.
[[nodiscard]] constexpr Color mixPercent(Color const& base, Color const& over, int percent) noexcept;

// src/unbound/world/team_palette.hpp
/// \brief A team's three colour roles: `team` (armour, deployables, HUD backgrounds), `effect`
///   (thrusters, shields, flag, outlines, team marks), `player` (emissives, lasers, names).
struct TeamColors { Color team; Color effect; Color player; };

/// \brief The colours of anything without a numbered team (team 0, the spectator sentinel, any
///   out-of-range id): a neutral grey triple, distinct from every numbered team's in each role.
inline constexpr TeamColors k_no_team_colors{...};

/// \brief `team_id`'s canonical colours: CORE (1), DEEP (2), placeholders for 3 and 4; nullopt
///   for 0, `k_spectator_team` and every other value. Every numbered team's `effect` differs from
///   every other numbered team's `effect` and from `k_no_team_colors.effect`; all alphas are 255.
[[nodiscard]] constexpr std::optional<TeamColors> canonicalTeamColors(std::uint8_t team_id);

/// \brief Display name per team id: index 0 is "" ("no team"), 1..k_max_teams non-empty and
///   pairwise distinct ("CORE", "DEEP", "team 3", "team 4"). Every text naming a team reads it.
inline constexpr std::array<std::string_view, k_max_teams + 1> k_team_names;

/// \brief Whether `team_id` is a numbered team, `1..k_max_teams` (not 0, not the spectator
///   sentinel).
[[nodiscard]] constexpr bool isNumberedTeam(std::uint8_t team_id);

// src/unbound/world/color_scheme.hpp
/// \brief How roles resolve for this viewer: own colours, team canon, or canon plus mixins.
enum class ColorScheme : std::uint8_t { k_default, k_canonical, k_override };

/// \brief `name` ("default" | "canonical" | "override") as a scheme; nullopt for anything else
///   (case-sensitive).
[[nodiscard]] std::optional<ColorScheme> colorSchemeFromName(std::string_view name);
/// \brief The config word of `scheme`; `colorSchemeFromName(colorSchemeName(s)) == s` for all.
[[nodiscard]] std::string_view colorSchemeName(ColorScheme scheme);

/// \brief One override: mix `percent` % of `color` into the resolved role (0 = no change).
struct ColorOverride { Color color{255, 255, 255, 255}; int percent = 0; };
/// \brief The overrides of one side (own or enemy).
struct SideOverrides { ColorOverride team, player, effect, projectile; };
/// \brief The local colour settings; value-initialised = `k_default`, every override 0 %.
struct ColorSettings { ColorScheme scheme = ColorScheme::k_default; SideOverrides own, enemy; };
/// \brief Who is looking: the local agent id (0 = none) and its team (0, numbered, or the
///   spectator sentinel).
struct ColorViewer { std::uint64_t agent_id = 0; std::uint8_t team_id = 0; };
/// \brief Whose colours are resolved: agent id (non-zero), team, and the agent's configured
///   player/effect colours (nullopt for an agent without configured colours: a bot).
struct ColorIdentity { std::uint64_t agent_id = 0; std::uint8_t team_id = 0;
                       std::optional<Color> player; std::optional<Color> effect; };
enum class ColorRelation : std::uint8_t { k_own, k_enemy, k_neutral };
/// \brief The three resolved roles of one agent or team.
struct ResolvedColors { Color team; Color player; Color effect; };

// src/unbound/world/color_resolve.hpp
/// \brief The canonical player colour's share of a player's own colour in `k_canonical`.
inline constexpr int k_canonical_own_player_percent = 25;

/// \brief `viewer`'s relation to agent `agent_id` on `agent_team`.
/// \detail In order: non-zero `viewer.agent_id == agent_id` -> own; viewer on a numbered team ->
///   own for `agent_team == viewer.team_id`, else enemy; viewer on team 0 -> enemy for
///   `agent_team == 0`, neutral for a numbered `agent_team`; any other viewer team (spectator
///   sentinel, out of range) -> neutral.
[[nodiscard]] ColorRelation colorRelation(ColorViewer viewer, std::uint64_t agent_id,
                                          std::uint8_t agent_team);

/// \brief `viewer`'s relation to team `team_id` itself (flags, zones, HUD): viewer on a numbered
///   team -> own for the same team, enemy for any other value; every other viewer -> neutral.
[[nodiscard]] ColorRelation teamRelation(ColorViewer viewer, std::uint8_t team_id);

/// \brief `who`'s three roles as `viewer` sees them under `settings`.
/// \pre `who.agent_id != 0` (0 is "no agent"; the result is then computed as for any id, but
///   `viewer.agent_id == 0` never matches it).
/// \detail C = `canonicalTeamColors(who.team_id)`, or `k_no_team_colors` when nullopt.
///   k_default: team C.team; player `who.player` else C.player; effect `who.effect` else C.effect.
///   k_canonical, numbered team: team C.team; player `mixPercent(C.player, *who.player,
///   k_canonical_own_player_percent)` (C.player when `who.player` is nullopt); effect C.effect.
///   k_canonical, team not numbered: as k_default.
///   k_override: the k_canonical result, then each role `mixPercent(role, o.color, o.percent)`
///   with `o` from `settings.own` (relation own) or `settings.enemy` (relation enemy) per
///   `colorRelation(viewer, who.agent_id, who.team_id)`; relation neutral applies none.
///   The overrides in `settings` are ignored under k_default and k_canonical.
[[nodiscard]] ResolvedColors resolveAgentColors(ColorSettings const& settings, ColorViewer viewer,
                                                ColorIdentity const& who);

/// \brief Team `team_id`'s own roles (flag, zone, HUD, team marks) as `viewer` sees them.
/// \detail C as in resolveAgentColors. k_default and k_canonical: C. k_override: C with each role
///   mixed by the side `teamRelation(viewer, team_id)` picks (neutral: C).
[[nodiscard]] ResolvedColors resolveTeamColors(ColorSettings const& settings, ColorViewer viewer,
                                               std::uint8_t team_id);

/// \brief A round's draw colour: `weapon_color` under k_default and k_canonical; under
///   k_override `mixPercent(weapon_color, o.color, o.percent)` with `o` the `projectile`
///   override of the side `colorRelation(viewer, owner_agent, owner_team)` picks (neutral:
///   `weapon_color`). Alpha is `weapon_color`'s.
[[nodiscard]] Color resolveProjectileColor(ColorSettings const& settings, ColorViewer viewer,
                                           std::uint64_t owner_agent, std::uint8_t owner_team,
                                           Color weapon_color);

// src/unbound/world/color_palette.hpp
/// \brief The frame's resolved colours for one viewer: everything a renderer, the HUD or ui needs
///   to colour a team-owned thing, an agent or a round without interpreting the scheme.
/// \detail `teams[t]` is `resolveTeamColors(settings, viewer, t)` for every numbered `t`;
///   `teams[0]` serves every team that is not numbered (0, the spectator sentinel, out of range),
///   which all resolve alike. A default-constructed palette equals
///   `buildColorPalette(ColorSettings{}, ColorViewer{})`: the canonical triples, no overrides.
struct ColorPalette {
    ColorSettings settings;
    ColorViewer viewer;
    std::array<ResolvedColors, k_max_teams + 1> teams = /* canonical triples, k_no_team_colors at 0 */;
    friend bool operator==(ColorPalette const&, ColorPalette const&) = default;
};
// ColorSettings, SideOverrides, ColorOverride, ColorViewer and ResolvedColors get defaulted
// operator== too (color_scheme.hpp).

/// \brief The palette `viewer` sees under `settings`.
[[nodiscard]] ColorPalette buildColorPalette(ColorSettings const& settings, ColorViewer viewer);

/// \brief Rebuilds `palette` as `buildColorPalette(settings, viewer)` when `settings` or `viewer`
///   differ from `palette.settings`/`palette.viewer`; otherwise leaves it untouched.
/// \return Whether it was rebuilt.
bool refreshColorPalette(ColorPalette& palette, ColorSettings const& settings, ColorViewer viewer);

/// \brief Team `team_id`'s resolved roles: `palette.teams[team_id]` for a numbered team, else
///   `palette.teams[0]`. Equals `resolveTeamColors(palette.settings, palette.viewer, team_id)`.
[[nodiscard]] ResolvedColors const& paletteTeam(ColorPalette const& palette, std::uint8_t team_id);

/// \brief `who`'s roles: `resolveAgentColors(palette.settings, palette.viewer, who)`.
[[nodiscard]] ResolvedColors paletteAgent(ColorPalette const& palette, ColorIdentity const& who);

/// \brief A round's draw colour: `resolveProjectileColor(palette.settings, palette.viewer,
///   owner_agent, owner_team, weapon_color)`.
[[nodiscard]] Color paletteProjectile(ColorPalette const& palette, std::uint64_t owner_agent,
                                      std::uint8_t owner_team, Color weapon_color);

// src/unbound/render/renderer_api.hpp
/// \brief The drawn roles of agent `agent_id`: its `RenderAgent::colors` (`ego_colors` for the
///   ego); for an agent not in the scene (a departed owner), `paletteTeam(palette, team_id)`
///   converted.
[[nodiscard]] RenderAgentColors sceneAgentColors(FrameScene const& scene,
                                                 world::ColorPalette const& palette,
                                                 std::uint64_t agent_id, std::uint8_t team_id);

/// (Renderer::drawFrame)
/// \brief Draws one frame: `scene` and the HUD from `hud`, every team, round and owner colour
///   looked up in `palette`.
virtual void drawFrame(FrameScene const& scene, HudState const& hud,
                       world::ColorPalette const& palette) = 0;

// src/unbound/shell/frame_scene.hpp
/// (buildFrameScene gains the palette; its \detail adds: every RenderAgent::colors and ego_colors
///  is paletteAgent(palette, identity), identity from the roster tag, nullopt colours for a bot.)
[[nodiscard]] FrameScene buildFrameScene(FrameSceneInput const& input,
                                         world::ColorPalette const& palette);

// src/unbound/shell/color_settings.hpp
/// \brief The colour settings a config holds: `color_scheme` via colorSchemeFromName (an unknown
///   word cannot reach here: the descriptor rejects it at parse, so the field holds a valid
///   word), each `color_<side>_<role>` with alpha 255 and its `_percent`.
[[nodiscard]] world::ColorSettings colorSettingsFromConfig(GameConfig const& config);

// src/unbound/shell/shell.hpp, SpawnButtonView
Color hue;  ///< the local team's resolved effect colour (paletteTeam(palette, team).effect)

// src/unbound/shell/shell.hpp, ShellState
/// The resolved colours for the local viewer: built by makeShellState, refreshed by stepShell
/// (refreshColorPalette, rebuilt only when the config's colour settings or the viewer change).
/// Only stepShell writes it; consumers get it as `world::ColorPalette const&`.
world::ColorPalette palette;

// src/unbound/render/hud_layout.hpp, HudElement
/// \brief `panel`/`minimap`/`score`/`compass`/`player_list` only: draw the background with the
///   RGB of the viewer's team colour (`paletteTeam(palette, HudState::local_team).team`, the palette `drawHudLayout` is given;
///   for `player_list` the list's own `team`)
///   and the alpha of `bg`. Serialized as `team_bg=1` only when true; `team_bg=` on any other
///   type is "unknown key: team_bg".
bool team_bg = false;
/// (team_border's doc changes to: the border draws in the same paletteTeam(...).effect.)

// src/unbound/render/visuals.hpp
/// \brief A deployable's body colour: `base` (its owner's resolved team colour) at full hit
///   points, linear to `k_deployable_empty_color` at 0; `hitpoint_fraction` is clamped to [0, 1].
[[nodiscard]] constexpr SDL_FColor deployableColor(SDL_FColor base, double hitpoint_fraction);
/// \brief A spawn zone's fill: `zone_effect` (the zone team's resolved effect) for a zone that
///   serves the viewer, else `zone_effect` dimmed by `k_spawn_zone_foreign_dim`. Same rule as
///   today with the colour passed in instead of looked up.
[[nodiscard]] constexpr SDL_FColor spawnZoneColor(SDL_FColor zone_effect, bool serves_viewer);
```

`spawnZoneOutlineColor` and `chatLineColor` change their colour source the same way (colour in, not team id); their other rules are unchanged.

## Acceptance criteria

1. With `color_scheme = default`, a human's armour plates are their team colour on every suit (light, medium, heavy) and every `suit_model` (`mesh`, `body`, `capsule`). Thrusters and the shield shell are their own `effect_color`, and emissives, eye orbs and wrist laser are their own `player_color`.
2. With `canonical`, every agent of CORE draws `#35B6A4` thrusters and shield and every agent of DEEP draws `#F2C14E`, whatever their configured effect colour. Their player-role parts differ from the team's canonical player colour by at most the 25 % own-colour mix.
3. With `override`, own-side and enemy-side mixins change only the agents, team marks and rounds of that side. At 0 % on all 16 keys the frame is identical to `canonical`. A spectator, a replay and the scene viewer see `canonical` under `override`.
4. In FFA (team 0), `canonical` keeps every player's own player and effect colours, and armour is `k_no_team_colors.team`.
5. Bots have no configured colours. They draw their team's canonical player and effect colours, and `k_no_team_colors` on team 0.
6. Flag cloth (3D), flag patch (2D), HUD flag marks, the "flag" word tint, spawn zones, overview and minimap rings, compass targets, scoreboard headers, score bar, chat team lines, the spawn-button hue and `team_border=1` outlines all draw the team's resolved effect colour. No `teamColor`, `teamHue`, `teamTinted`, `markerTeamColor`, `k_no_team_hue` or `k_team_tint_strength` identifier remains in the tree.
7. `team_bg=1` elements fill with the viewer's team colour at the element's `bg` alpha at 720p and at 1080p. `configs/default.hud.cfg` carries `team_bg=1` on exactly the lines that carry `team_border=1`, and `defaultHudLines()` matches it line for line.
8. A deployable at full hit points draws its owner's team colour and reddens as it is damaged (on every deployable kind: box, mine, protector, marker).
9. The marker turret emitter, beam and path tube and the V wrist beam draw the owner's player colour.
10. Rounds and their trails draw the weapon colour in `default` and `canonical`. In `override` they mix the side's projectile override (every projectile kind, both backends).
11. Event-log names draw in the actor's resolved player colour with a 1 px outline in the actor's resolved team colour.
12. Every in-game text that names a numbered team uses `k_team_names`: the scoreboard header, the player-list title, the winner text, the team pick labels in `shell_panels.cpp`, and the HUD text that today reads "team <n>" / "TEAM <n>".
13. The 2D view draws the capsule in the team role, the nameplate in the player role, and the shield border in the effect role.
14. The browser watch view, the map editor and the skatepark tower grids use the canonical effect colours. The re-baked `skatepark` passes its map test.
15. All 17 config keys parse, serialize, appear in `GET /schema` and in `default.player.cfg`, and apply without restart. Exactly the 16 override keys are advanced.
16. The palette is built only in the shell: `refreshColorPalette` and `colorSettingsFromConfig` are called only from `shell.cpp`, `buildColorPalette` only from `color_palette.cpp`, `makeShellState` and the scene viewer's default palette. No file under `src/unbound/render`, `src/unbound/ui` or `src/unbound/app` includes `color_resolve.hpp` or reads a `color_*` config key or `player_color_*`/`effect_color_*` for drawing. `main.cpp` has no `player_color`/`player_effect_color` local and no team colour lookup; it only passes `shell.palette` on. Consumers take `world::ColorPalette const&` parameters; no struct holds a palette pointer, reference or copy except `ShellState` (owner) and the preview cache (change detection).
17. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `unused_deps.py --check` and `check_docs_refs.py --check` pass. Snapshot version and kernel hash are unchanged.
18. Issue 26-08-04-00 and its code links are deleted. Issue 26-09-28-06 no longer has item (b). STATUS "Rendering 3D", "HUD, menus, UI" and "Config, front end" describe the roles and keys; MAP names the new targets.

## Test contract

- `mixPercent`:
  - Classes: percent 0 (returns `base` exactly), 100 (`over` RGB, `base` alpha), interior (each channel between the two, monotone in percent).
  - Out-of-range percent (< 0, > 100) behaves as clamped.
  - Symmetry: `mixPercent(a, b, p)` and `mixPercent(b, a, 100 - p)` agree in RGB within 1.
  - Identical inputs give the input for any percent.
- `canonicalTeamColors` / `k_no_team_colors` / `k_team_names` / `isNumberedTeam`:
  - `has_value` exactly for 1..`k_max_teams`.
  - Effect colours pairwise distinct across numbered teams and distinct from `k_no_team_colors.effect`.
  - Team 1 and team 2 differ in every role.
  - Names non-empty and distinct for numbered teams, empty at 0.
  - `isNumberedTeam` false for 0, `k_spectator_team`, `k_max_teams + 1`.
  - Do not pin hex literals or name strings.
- `colorSchemeFromName` / `colorSchemeName`: round trip for all three, nullopt for `""`, `"Default"`, `"canon"`.
- `colorRelation`, one case per rule plus the boundaries:
  - self match beats team (viewer and agent on different numbered teams, same id: own)
  - viewer id 0 never self-matches agent id 0's rule but follows the team rules
  - numbered same and different teams
  - viewer on team 0 against agent team 0 and a numbered agent team
  - spectator viewer, out-of-range viewer team
- `teamRelation`: numbered viewer same, other numbered, team 0 target. Viewer 0 and spectator always neutral.
- `resolveAgentColors`, per scheme × {numbered team, team 0} × {configured colours, bot}:
  - default returns the configured colours, or the canonical ones when nullopt.
  - canonical on a numbered team ignores the configured effect, and its player lies between canonical and own (equals canonical for a bot). Team 0 equals default.
  - The team role equals the canonical team role in default and canonical.
  - override at 0 % equals canonical. Override at 100 % for own sets each role to the override RGB for an own agent and leaves an enemy agent untouched, and the reverse for enemy. A neutral relation is untouched.
  - The override fields are ignored under default and canonical (set them to 100 % and compare).
- `resolveTeamColors`: equals the canonical triple in default and canonical (non-numbered: `k_no_team_colors`). Override follows `teamRelation` (own and enemy as above; spectator viewer unaffected).
- `resolveProjectileColor`: default and canonical return the input with any override set. Override own/enemy/neutral as above. Alpha is the input's.
- `buildColorPalette` / `paletteTeam` / `paletteAgent` / `paletteProjectile`:
  - A default-constructed `ColorPalette` equals `buildColorPalette(ColorSettings{}, ColorViewer{})`.
  - `paletteTeam` equals `resolveTeamColors` for every team id 0..255 under each scheme, for a numbered viewer and a spectator viewer (this also pins that every non-numbered id resolves alike).
  - `paletteAgent` and `paletteProjectile` equal their resolver for a sample of identities and owners.
  - `refreshColorPalette`: same settings and viewer return false and leave the palette equal; a changed override, scheme or viewer team returns true and equals `buildColorPalette` of the new inputs.
- `colorSettingsFromConfig`: a default `GameConfig` gives a value-initialised `ColorSettings`. Each of the 17 keys set in the text form reaches its field (round trip through `parse` then `colorSettingsFromConfig`). Percent out of range is rejected or clamped at parse as every `IntField` is.
- Config:
  - `default_config_files_test` covers the new keys through the existing pin.
  - `color_scheme` rejects an unknown word (warn and default).
  - The advanced set contains exactly the 16 override keys plus the existing 25.
- HUD grammar: `team_bg=1` parses on the five types and round-trips. It is rejected on `text`/`bar`/`line` with the unknown-key error. `defaultHudLines()` equals `configs/default.hud.cfg` (existing pin).
- `deployableColor(base, hp)`: hp 1 returns base, hp 0 returns the empty colour, hp outside [0, 1] clamps, monotone between.
- `spawnZoneColor(effect, serves)`: serving returns the effect RGB, foreign is dimmer in every channel.
- Shell (`shell_test.cc` / `shell_smoke_test.cc`, through `stepShell`):
  - With `color_scheme = canonical` in the config, `ShellState::palette` resolves team 1's effect to the canonical one after the first `stepShell`.
  - Two frames with an unchanged config and viewer leave `ShellState::palette` unchanged; changing a `color_*` key, or the local team, changes it on the next frame with no other call.
  - Changing `effect_color` between two frames changes the next frame's `FrameScene::ego_colors`.
  - `replay_mode` gives a neutral viewer: under `override` at 100 % the palette equals the `canonical` one.
  - The spawn button's `hue` is the local team's palette effect.
- `sceneAgentColors`: the ego, a listed agent, and an absent id (falls back to the team's palette triple).
- Preview cache: an unchanged frame reuses the cached beams; the same frame with a different palette rebuilds them with the new owner colours.
- Smoke: a `shell/frame_scene_test.cc` test builds a `FrameScene` for a viewer on team 1 with three agents (own human, enemy human, enemy bot) under each scheme and checks the `RenderAgent::colors` relations above. One case checks that `override` at 100 % enemy effect paints only the two enemies.
- Must not be tested: canonical hex values, names' literal text, `k_canonical_own_player_percent`'s value (test "between", not "25 %"), shader output, alpha constants, draw order.

## Playtest steps

Each step runs at 1920×1080 and 1280×720, with `suit_model = mesh` unless stated.

- **P-COLOR-01 default scheme:**
  - Setup: `./play --host`, `game_mode = ctf`, `team_count = 2`, `bots = 3`, your `player_color = #FF00FF`, `effect_color = #00FF00`, `color_scheme = default`. Join CORE as heavy, look at yourself in third person (Z) and at a bot.
  - Correct: your plates are dark slate blue, thrusters and shield green, emissive seams, eye orbs and wrist laser magenta. Bots show canonical teal/cyan (CORE) or gold/orange (DEEP) on dark plates.
  - Wrong: plates tinted magenta, or the shield still the fixed blue.
  - Over-corrected: plates so dark that the suit silhouette is lost against the terrain at 30 m.
- **P-COLOR-02 canonical:** same setup, `color_scheme = canonical`.
  - Correct: all CORE thrusters, shields and flag teal, all DEEP gold. Your emissives read as Ice Cyan with a faint magenta lean.
  - Wrong: your green thrusters remain, or the emissives are fully magenta.
- **P-COLOR-03 override:** `color_scheme = override`, `color_enemy_effect = #FF0000` at `100`, `color_enemy_projectile = #FF0000` at `60`, `color_own_team = #FFFFFF` at `30`.
  - Correct: enemy thrusters, shields, flag and enemy spawn zones red. Enemy discs and chaingun tracers read reddish but still carry their weapon hue. Your team's plates are lighter slate.
  - Wrong: your own rounds turn red, or nothing changes for a spectator in F8 (spectators must see canonical, so that case is correct when it shows canonical).
- **P-COLOR-04 HUD:**
  - Correct: the status, weapons, minimap, score and compass panels have a dark slate (CORE) or gunmetal (DEEP) translucent fill with teal or gold outlines, readable at 720p.
  - Correct in the event log: kill lines show names in player colours with a thin team-coloured outline that stays readable on terrain and sky.
  - Wrong: the outline makes 12 px names blurry at 720p.
- **P-COLOR-05 deployables and laser:** as heavy, place a protector and a marker turret, then shoot your own protector.
  - Correct: both read in your team colour at full health and redden as damaged. The marker beam and your V wrist beam are your player colour.
- **P-COLOR-06 2D:** `--//src/unbound/render:backend=2d`, CTF as above.
  - Correct: capsules in team colours, nameplates in player colours, shield border in effect colour; capsules readable against the slice background.
- **P-COLOR-07 FFA:** `game_mode = roam`, `color_scheme = canonical`, two humans with different colours.
  - Correct: each keeps their own thrusters and emissives on gunmetal plates.

## Sequencing

Every step builds and passes `tools/run_tests.sh` on its own.

1. **Palette data.**
   - Add `mixPercent` to `color.hpp` with tests.
   - Rewrite `team_palette.hpp` (`TeamColors`, `canonicalTeamColors`, `k_no_team_colors`, `k_team_names`, `isNumberedTeam`). Keep `teamHue` and `k_no_team_hue` as thin shims for this step only: `teamHue(t)` returns `toFloat` of `canonicalTeamColors(t)->effect`, and `k_no_team_hue` returns `k_no_team_colors.effect`. Add the BUILD dep on `//unbound/common:color` and update `team_palette_test.cc`.
   - The whole game now shows teal and gold team marks.
2. **Scheme data, resolver and palette:** `color_scheme.hpp`, `color_resolve.hpp/.cpp`, `color_palette.hpp/.cpp`, BUILD targets, `color_resolve_test.cc`, `color_palette_test.cc`. Nothing uses them yet.
3. **Config:** 17 fields, descriptors, advanced list and its comment, `default.player.cfg`, `shell:color_settings` with test. Parallel with step 2 once step 1 has landed.
4. **Shell builds the palette, frame scene and both backends (one step, because the `RenderAgent` field change breaks both):**
   - `ShellState::palette`, built in `makeShellState`, refreshed in `stepShell`; the ego colours from the config; `FrameInputs::ego_*` deleted; `main.cpp` loses the `player_color`/`player_effect_color` locals.
   - `RenderAgentColors`, `FrameScene::ego_colors`, `sceneAgentColors`, the `drawFrame` and `buildFrameScene` palette parameters; `frame_assembly`, `main.cpp` and `tools/scene_viewer` pass the palette.
   - `buildFrameScene` resolves agent colours.
   - 3D: suit palettes, thrusters, shields, deployables, flags, marker and laser, projectiles, zones. Delete `dulledArmorColor`/`suitArmorColor`.
   - 2D: capsule, nameplate, shield, flag, overview.
   - `deployableColor`/`spawnZoneColor` signatures; `preview_overlays` takes the scene and the palette.
   - Shell and `frame_scene` tests.
5. **HUD, ui and team names:**
   - `team_bg` token, parser and serializer, `defaultHudLines()` and `default.hud.cfg`.
   - The `team_border` source, player list, compass, minimap, flag marks, score bar (`MatchHudView::team_colors` deleted with its `main.cpp` loop lines), scoreboard, event-log name outline.
   - `drawHudLayout` takes the palette. `SpawnButtonView::hue`, `chatLineColor`/`ScopeColorFn` with the palette, `main.cpp` passes `shell.palette` to `chatOverlayLinesFrom`.
   - `session_derivations` and `flagWordSegment` take the palette.
   - All team texts move to `k_team_names`.
   - Delete the step-1 shims and `teamColor`, `teamTinted`, `markerTeamColor`, `k_team_tint_strength`, `k_spawn_zone_unbound_color`, `k_shield_border_color`, `k_bot_effect_color`, `k_deployable_full_color`, `eventLogNumberedTeam`. The tree must grep clean (acceptance 6).
6. **SDL-free mirrors:** browser watch view, `views.js`, `gen_skatepark.py` with re-bake and test update.
7. **Docs:**
   - Delete issue 26-08-04-00 and its `ISSUE 26-08-04-00` links, and remove item (b) from 26-09-28-06.
   - Update the 26-10-11-15 text: the palette copy now mirrors the canonical effect colours, and the issue stays open for the team-building plan.
   - Rewrite the STATUS bullets and the MAP world and shell entries.
   - Hand the orchestrator the P-COLOR steps for `PLAYTEST.md`.

Steps 4 and 5 touch `shell/shell.{hpp,cpp}`, `shell/frame_assembly.{hpp,cpp}`, `render/visuals.hpp`, `render/renderer_api.hpp` (the `Renderer` interface), `hud.{hpp,cpp}` and `main.cpp`, so they cannot run in parallel with any plan editing those files.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (render, ui and shell already depend on world; shell already on config).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
