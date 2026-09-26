# PLAN-hud-findings: tinted flag words, grapple pips, rail green, FOV wedge, dash markers, no empty box

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - hud.csv rows "colors,also a lot of 'world-colors' are configurable here ...", "minimap,freely scaleble ...", "etc.,usual things like health/energy/...-bars are to be distributed by the user"; ISSUES "CTF HUD leftovers" (a).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog lines, quoted:

> * hud
>   * event messages: the announcer message still reads enemy flag rather than <colored>flag</colored>
>   * fov indicator: slighly tint the space between the bars (fade from ego to max range, bars may also fade to be less invasive, but shall still be much much more visible than the tint)
>   * grapple pips are grenade-colored, not grapple-colored
>   * add white dashed vertical line to energy bar for minimum energy needed to dash (or multiple lines if multiple dashes are possible with the current settings)
>   * bug: there is an empty dark square below the score box?
> * greens of rail and mortar could be a bit more differentiatable, consider mixing some blue into the bright green

(The kill-feed item "pistol kills read chaingun" is fixed on `main` by PLAN-projectile-weapon-identity: `DeathEvent::weapon` is the round's firing weapon and `killWeaponName` shows it. It needs only a playtest, step 7 below.)

## Precondition: runs after PLAN-client-actions

Client-actions renames `PlayerState` fields that the HUD reads (`arm_item` → `arm.item`, `arm_weapon` → `arm.weapon` per its run-log D14, `energy` → `vitals.energy`, `suit_type` stays). **Step 0:** on that `main`, re-read `render/hud.cpp` (arm row, bar element, score element, minimap agent), `render/hud_common.cpp` (`drawMatchHud`), `ui/flag_announcement.hpp`, `ui/session_derivations.cpp`, `render/hud_bar_values.hpp` and `render/minimap_layout.hpp`, and map names. Record any mapping in the first commit message.

## Goal

Six small HUD corrections from the latest playtests. Each makes the HUD say one thing in one way: the flag's team shows as a tint, never a colour word; the grapple's pips wear its own pink; rail and mortar are told apart; the FOV cone reads at a glance; the energy bar shows when a dash is affordable; and no empty panel sits under the score.

## Scope

- In:
  1. Announcer feed lines use a team-tinted "flag" word instead of "your/enemy/<colour> flag". The score bar's "has the <colour> flag" becomes "has the " + tinted "flag" (closes ISSUES "CTF HUD leftovers" (a)).
  2. Arm-row pip colour: the grapple's pips use the grapple weapon's colour (`armPipColor`).
  3. The rail slug's colour moves toward blue-green.
  4. Minimap FOV: a filled wedge between the two rays, fading from the ego outward, and rays that fade outward (`minimapFovAlpha`).
  5. Energy bar: white dashed markers at every multiple of the suit's dash cost that fits the suit's energy (`dashMarkerFractions`).
  6. The empty "Match" window is not drawn when it has no content (`matchStripHasContent`).
- Out: any other announcement wording, colour configurability (backlog NEXT--4), protector pip colour (unchanged), other minimap symbols, the art critic's older HUD leftovers.

## Current state

- `ui/flag_announcement.hpp` `flagAnnouncementFor(event, viewer_team, subject_name, flag_team_name)`: own "your flag was taken by", enemy "enemy flag ...", neutral "<colour> flag ...". Tone own/enemy/neutral. Called from `ui/session_derivations.cpp` ~220. `ui/event_log.hpp` already builds a tinted flag word: `TextSegment{"flag", 0, SegmentTint::k_team, team}`.
- `render/hud.cpp` ~1392: `row2_text = "has the " + k_team_names[flag.team_id] + " flag"`, drawn with `addTextWithHalo`. The event log's segment drawing in `hud.cpp` already renders `SegmentTint::k_team`.
- `render/hud.cpp` ~796: `pip_item_color` is the grenade payload colour for `k_grenade`, the railgun colour for `k_weapon`, else `imColorForWeapon(weapon::k_default_arm_throw)`. The grapple and the protector therefore show grenade orange.
- `unbound/common/weapon/projectiles.hpp`: `k_rail_slug` `Color{140, 255, 89}`, `k_mortar_shell` `Color{64, 204, 89}`, `k_grapple_hook` `Color{255, 51, 204}`. `weapon::color(w)` mixes in the payload (kinetic tints); the browser palette derives from this table.
- `render/hud.cpp` ~1170: two white `AddLine` rays from `render::minimapFovRays(heading, fov, inner, outer)` (`render/minimap_layout.hpp`); `outer = k_overview_fov_ray_length_factor × disc radius`.
- The energy `bar` element (`configs/default.hud.cfg` `hud_element_6 ... stat=energy`), drawn in `render/hud.cpp` with values from `render/hud_bar_values.hpp`.
- `render/hud_common.cpp` `drawMatchHud` ~268: whenever `match.show`, it `Begin`s the "Match" window at `(width/2, k_match_hud_top_px = 72)` with `k_hud_panel_bg_alpha` and `AlwaysAutoResize`. Its only content is `front_label` (slice wars) or the spectator strip. In any other mode it is an empty dark box right under the `score` element (anchor top, offset 8, height 56). **This is the "empty dark square".**
- `suit::describe(t).energy`, `.dash_energy_cost` (`unbound/common/suit/suits.hpp`); `suits.hpp` asserts `0 < dash_energy_cost <= energy`.

## Design

Files: `ui/flag_announcement.hpp`, `ui/session_derivations.cpp`, `ui/event_log.hpp` (new helper), `render/hud.cpp`, `render/hud_common.cpp`, `render/hud_bar_values.{hpp,cpp}`, `render/minimap_layout.{hpp,cpp}`, `unbound/common/weapon/projectiles.hpp`. No new dependency edge (`render:hud_bar_values` already depends on `//unbound/common`; if `armPipColor` needs `weapon::color`, it already includes `weapons.hpp`, otherwise add the direct `//unbound/common:weapon` dep).

### 1. Tinted flag word

New texts (concatenation of segments; `[flag]` = `TextSegment{"flag", 0, SegmentTint::k_team, event.winner_team}`):
- taken: `"the " [flag] " was taken by " <name>`
- returned: `"the " [flag] " was returned by " <name>`; with `subject_agent == 0`: `"the " [flag] " was returned"`
- captured: `"the " [flag] " was captured by " <name>`

The same text for every viewer. Tone is unchanged (own k_bad/k_good, enemy the opposite, no numbered team k_neutral). `flagAnnouncementFor` loses its `flag_team_name` parameter; update the caller. Score bar row 2: segments `"has the " [flag of flag.team_id]`, drawn with the existing segment drawer (halo as today). New pure helper `ui::flagWordSegment(std::uint8_t team)` used by both files and the event log's three existing sites.

### 2. Arm pip colour

`render::armPipColor(ArmItem item, weapon::WeaponType arm_weapon) -> Color` (in `render/hud_bar_values.hpp`, pure):
- `k_grenade` → the payload colour (`weapon::describe(weapon::payload(arm_weapon)).color`, white if none; today's `imColorForGrenadePayload` source);
- `k_weapon` → `weapon::color(k_railgun)`;
- `k_grapple` → `weapon::color(k_grapple)`;
- every other item → `weapon::color(weapon::k_default_arm_throw)`.
`hud.cpp` converts it to `ImU32` and keeps the dim grey for crossed-out and overcharged pips.

### 3. Rail colour

`k_rail_slug` → `Color{90, 255, 190, 255}` (bright green with blue mixed in, per the draft; mortar unchanged). Engineering value; the art critic judges it against the mortar on `rolling_hills` and `dangerous_crossing_t2`.

### 4. FOV wedge

`render::minimapFovAlpha(double radius_fraction) -> FovAlpha{ray, fill}` (in `minimap_layout.hpp`, pure). With `f` = `radius_fraction` clamped to [0, 1] (0 at the ego disc edge `inner`, 1 at `outer`): `ray = 1 − 0.65 f`, `fill = 0.22 (1 − f)`. Constants `k_fov_ray_far_alpha = 0.35`, `k_fov_fill_near_alpha = 0.22` (engineering values: the draft's "much much more visible than the tint" means `ray >= 3 × fill` everywhere, since 1 ≥ 0.66 at f = 0 and it only grows outward).
Drawing: split the radial span into `k_fov_bands = 8` bands. Each band is a quad between the two rays, filled white with per-vertex alpha from `fill` at its inner and outer radius (`ImDrawList::PrimReserve` or `AddConvexPolyFilled` per band with the band's mean alpha; per-vertex is preferred). Each ray is drawn as 8 segments, each with alpha `ray` at its midpoint, width as today. The wedge is drawn before the rays and before the agent symbol.

### 5. Dash markers

`render::dashMarkerFractions(suit::SuitType t) -> std::vector<float>` (in `hud_bar_values.hpp`, pure): `k × dash_energy_cost / energy` for `k = 1 .. floor(energy / dash_energy_cost)`, ascending, all in (0, 1]. The energy bar (only `stat=energy`) draws, for each fraction, a white (alpha 220) dashed line 1 px wide across the bar's short axis at that fraction of the fill axis: 2 px dash, 2 px gap, vertical for a horizontal bar and horizontal for `orientation=v`. The suit is the displayed agent's `suit_type`. Markers are drawn above the fill and below the border.

### 6. Match strip

`render::matchStripHasContent(MatchHudView const&) -> bool` = `!front_label.empty() || spectating`. `drawMatchHud` skips the window's `Begin`/`End` when it is false. The banner below still draws as today.

### Public API sketch

```cpp
// ui/event_log.hpp
/// \brief The word "flag" tinted in `team`'s colour: `TextSegment{"flag", 0, SegmentTint::k_team,
///   team}`. The one way every feed and HUD line names a flag.
[[nodiscard]] TextSegment flagWordSegment(std::uint8_t team);

// ui/flag_announcement.hpp (changed)
/// \brief The feed line `event` shows a viewer on `viewer_team`, or nullopt for every kind other
///   than k_flag_taken/k_flag_returned/k_flag_captured. `subject_name` is the acting agent's
///   display name (its own segment carrying `event.subject_agent`; ignored when that is 0).
/// \detail The text is the same for every viewer; only the tone differs. With `[flag]` =
///   `flagWordSegment(event.winner_team)`, the segments concatenate to:
///   taken "the [flag] was taken by <name>"; returned "the [flag] was returned by <name>", or
///   "the [flag] was returned" when `subject_agent == 0` (no name segment); captured "the [flag]
///   was captured by <name>". Tone: `own = viewer on a numbered team == winner_team`; taken
///   own k_bad / enemy k_good; returned own k_good / enemy k_bad; captured own k_bad / enemy
///   k_good; a viewer on no numbered team (0 or the spectator sentinel) k_neutral.
[[nodiscard]] std::optional<FlagAnnouncement> flagAnnouncementFor(
    MatchEventData const& event, std::uint8_t viewer_team, std::string_view subject_name);

// render/hud_bar_values.hpp
/// \brief The fill colour of the arm row's pips: the payload's colour for `k_grenade` (white when
///   the payload has none), `weapon::color(k_railgun)` for `k_weapon`, `weapon::color(k_grapple)`
///   for `k_grapple`, `weapon::color(weapon::k_default_arm_throw)` otherwise. Pure.
[[nodiscard]] Color armPipColor(ArmItem item, weapon::WeaponType arm_weapon);

/// \brief Where the energy bar marks "enough for k dashes": `k * dash_energy_cost / energy` of
///   suit `t` for k = 1 .. floor(energy / dash_energy_cost), ascending.
/// \pre `t` valid.
/// \detail Never empty (the suit table guarantees `dash_energy_cost <= energy`); every value in
///   (0, 1]; the last is 1 exactly when `energy` is a multiple of the cost. Pure.
[[nodiscard]] std::vector<float> dashMarkerFractions(suit::SuitType t);

// render/minimap_layout.hpp
/// \brief Opacity of the minimap FOV rays and of the wedge between them.
struct FovAlpha { float ray; float fill; };
/// \brief `ray = 1 - (1 - k_fov_ray_far_alpha) f`, `fill = k_fov_fill_near_alpha (1 - f)`, with
///   `f` = `radius_fraction` clamped to [0, 1] (0 at the ego disc, 1 at the rays' outer end).
/// \detail Both non-increasing in `f`; `fill` is 0 at `f = 1`; `ray >= 3 * fill` for every `f`.
///   Pure.
[[nodiscard]] FovAlpha minimapFovAlpha(double radius_fraction);

// render/hud_common.hpp (or wherever drawMatchHud is declared)
/// \brief Whether the top-centre match strip has anything to show: a slice-wars front label or
///   the spectator line. `drawMatchHud` draws no window when false (its banner still draws).
[[nodiscard]] bool matchStripHasContent(MatchHudView const& match);
```

## Acceptance criteria

1. No announcer line and no score-bar line contains "your flag", "enemy flag" or a team colour word followed by "flag" (grep the two headers and `hud.cpp`); every flag word is `flagWordSegment`.
2. A grapple arm row's live pips are drawn in `weapon::color(k_grapple)`; the grenade, railgun and protector rows are unchanged.
3. `weapon::color(k_railgun) != weapon::color(k_mortar)`; the browser palette and every HUD use follow the table (no second literal).
4. The minimap shows the wedge and fading rays at 720p and 1080p, for every suit's disc size.
5. The energy bar shows `floor(energy / dash_energy_cost)` markers for each suit (light 3, medium 2, heavy 1 on today's table: an example, not a test value), at 720p and 1080p, in both bar orientations.
6. In any non-slice-wars mode, as a player (not spectating), nothing is drawn between the score box and the announce line; the spectator strip still appears when spectating.
7. `bazel test //...` green after each step.

## Test contract

Names the tester may use: `flagWordSegment`, `SegmentTint`, `AnnouncementTone`, `weapon::color`, `weapon::describe`, `weapon::k_default_arm_throw`, `suit::describe(t).energy/.dash_energy_cost`, `k_fov_ray_far_alpha`, `k_fov_fill_near_alpha`.

- `flagWordSegment(t)`: text "flag", tint `k_team`, team `t`, agent 0.
- `flagAnnouncementFor`: for each of taken/returned/captured × viewer own/enemy/team 0/spectator sentinel: the concatenated text equals the documented string (identical across viewers), the flag segment equals `flagWordSegment(winner_team)`, the name segment carries `subject_agent`, and the tone follows the table. Returned with `subject_agent == 0` has no name segment. Every other kind → nullopt.
- `armPipColor`: equals the stated source for each `ArmItem`, parameterised over every arm-throwable weapon for `k_grenade` (payload colour, or white when absent).
- `dashMarkerFractions`: for every suit, size == `floor(energy / cost)`, ascending, each equals `k × cost / energy`, all in (0, 1].
- `minimapFovAlpha`: at f = 0 `ray == 1` and `fill == k_fov_fill_near_alpha`; at f = 1 `ray == k_fov_ray_far_alpha` and `fill == 0`; below 0 and above 1 clamp; both non-increasing over a grid; `ray >= 3 × fill` on the grid.
- `matchStripHasContent`: false for a default `MatchHudView` with `show = true`; true with a front label; true when spectating.
- Do not test: colour literals (rail), pixel output, dash length, band count.

## Playtest steps

1. CTF on `rolling_hills` with bots: take, return and capture flags. Correct: "the flag was taken by X" with "flag" in the flag team's colour, green or red line tone as before. The score bar says "has the flag" with the tinted word.
2. Grapple arm: pips pink like the rope. Protector and grenade arms unchanged.
3. Fire rail and mortar side by side: two clearly different greens (rail minty). Check both 3D and the browser watch view.
4. Minimap in 3D first person: a faint wedge between the FOV lines, lines bright at the ego and fading outward, still far stronger than the wedge.
5. Each suit: energy bar markers (light 3, medium 2, heavy 1). Dash exactly as energy passes a marker: it works at the marker, not before.
6. TDM/CTF as a player: no dark box under the score. As a spectator: the queue strip still shows there.
7. Kill a bot with the pistol: the kill feed reads "Pistol" (landed on main, confirm only).

## Sequencing

1. `flagWordSegment`, the new `flagAnnouncementFor` and its caller, and the score bar row.
2. `armPipColor` and the arm row.
3. Rail colour.
4. `minimapFovAlpha` and the wedge and ray drawing.
5. `dashMarkerFractions` and the energy bar markers.
6. `matchStripHasContent` and `drawMatchHud`.

Each step builds alone. Parallel-safe with every sim plan and with PLAN-client-session-fixes, PLAN-loadout-weapon-cards and PLAN-server-view-policy. Not parallel with PLAN-tracer-visibility (`visuals.hpp`, renderers) or PLAN-projectile-map-edge step 3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
