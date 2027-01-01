/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <imgui.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// \brief The followed player's name announcement's text size, as a multiple of the HUD font
///   ("large"; the KILLCAM label is 1.5x).
inline constexpr float k_follow_announce_font_scale = 2.5f;

/// \brief Fill fraction per arm pip (HUD `weapons` element's arm row), indices
///   `< armCapacity(state.spawn.suit_type, state.live.arm.item)` meaningful, the rest always 0.
///   Pure.
/// \detail Pip `i < state.live.arm.items_ready` -> 1.0 (ready); pip `i ==
/// state.live.arm.items_ready`, only
///   when the pouch isn't already full (`state.live.arm.items_ready <
///   armCapacity(state.spawn.suit_type, state.live.arm.item)`) -> the refill progress `1 -
///   arm.refill_remaining_ns / armReloadNs(state.live.arm.item)` (weapon.hpp); every other pip
///   (including `i == state.live.arm.items_ready` on a full pouch) -> 0.0.
[[nodiscard]] std::array<float, 5> grenadePipFills(PlayerState const& state);

/// \brief The free-floating "Player Debug" window (Player/Timing/Controls tabs).
/// \detail Player: position/velocity/grounded/jetting/equipped weapon and the bird's-eye-mode
///   prompts. Timing: render fps, ping, projectiles, then one line per thread (main, then
///   session): profileHeader of its live summary, or "<thread>: no data" when that profile is
///   null; then one profileHeader line per `worker_profiles` entry, in order. Controls: the
///   static controls reference text.
void drawPlayerDebugPanel(HudState const& hud_state);

/// \brief The F3 "Profile" window: drawn only when `hud_state.show_debug_panel` and at least one of
///   main_profile, session_profile or a worker_profiles entry is set; first placed at
///   profileWindowRect(display_w, display_h), the logical UI viewport (render/ui_scale.hpp). Per
///   thread (main, session, then one per
///   worker_profiles entry labelled with its summary.thread_name, each after a separator):
///   profileHeader, a plot of recent_frame_ms, the profileRows table; a null main or session
///   profile shows "<thread>: no data".
/// \detail The plot spans 0 to twice the thread's budget in ms (unbounded without a budget), 440 x
///   48 px; the table's five columns are label, mean, p99, max (ms, two decimals) and in %. The
///   window is resizable and scrolls. The window starts collapsed (title bar only) the first time
///   it is drawn in a run; an expand or collapse by the player then holds for the rest of the run.
void drawProfilePanel(HudState const& hud_state, int display_w, int display_h);

/// \brief Draws every enabled, gated element of `hud_state.layout` (render/hud_layout.hpp) at its
///   resolved screen rect, in line order (so a later element draws over an earlier one), for a
///   `viewport_w` x `viewport_h` viewport.
/// \detail `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp); every
///   rect, offset and font size is in its logical px. A horizontal `bar` with `label` draws its
///   name only when render::hudBarNameFits(rect.w, name width, value width), the widths measured at
///   the element's own scaled caption and value fonts (`hudRowMetrics`' caption_font_px and
///   value_font_px; the value width is 0 when its text is empty); the least gap between the two,
///   k_hud_row_caption_min_gap_px, does not scale; the value always draws.
///   `eventlog` plates render::eventLogPlateRect(rect, the shown lines' widths, font_px), a line's
///   width being the sum of its text segments' text widths and its glyph segments'
///   render::feedGlyphWidth (a glyph draws as a symbol in its segment colour: an arrow shaft or
///   head on the mid line, a skull or a filled flag at the cell's right, nothing for k_blank; every
///   glyph, the flag's rim and pole included, at the line's alpha); line i is right-aligned
///   k_event_log_plate_pad_x_px inside the plate, its top at rect.y + i * (font_px +
///   k_event_log_line_gap_px) + k_event_log_line_gap_px / 2. `announce` lines are clipped
///   horizontally to the x-extent of the first enabled `score` element of the layout
///   (resolveHudRect at the same viewport), not clipped without one. A `k_chat` element is skipped
///   -- main.cpp draws the chat log/input itself (an interactive ImGui window, not a draw-list
///   overlay) using the first enabled `k_chat` element's own resolved rect; a `k_voice_menu`
///   element is skipped likewise (main.cpp draws the open voice menu). `hud_state.layout ==
///   nullptr` draws nothing. Dispatches by HudElement::type to an internal drawer per type
///   (panel/bar/weapons/fps/ping/debug_vectors/text/line/circle/keymap/minimap/crosshair); `bar`
///   reads
///   `HudElement::stat` (render/hud_bar_values.hpp's `hudBarFraction`/`hudBarValueText`/
///   `hudBarUnitCaption`, the latter two through `hud_state.speed_unit`) to pick and render which
///   of health/shield/energy/speed/arm it shows -- name above (left-aligned), number inside
///   (bottom-right), and for speed only, the unit caption below -- `panel` fills `bg` and outlines
///   in `color` when `border` > 0, `keymap` reads `hud_state.keys`, `weapons` reads
///   `hud_state.weapon_keys` for each row's `keys=1` key label (`HudWeaponKeyLabels`,
///   render/view_state.hpp) and draws the arm row's key cap lit (fill `k_keycap_glow_fill`, label
///   near-black) while `hud_state.keys.arm`; every other row's cap is drawn unlit. `font_px` scales
///   `bar` and `weapons` (render/hud_row_scale.hpp's `hudRowMetrics`; 16 is full size, 0 or less
///   draws as 16): a `bar`'s caption and value text and their gap and inset, its body keeping
///   `size`; a `weapons` element's row pitch, bar height, caption, key column, key caps and the
///   active outline's distance and thickness (above and below the row the outline stays inside
///   the free gap between two rows from about `font=9.4` up), every other line
///   thickness unscaled; the text
///   sizes `font_px` sets never fall below `k_hud_row_min_text_px`, but a weapon name wider than
///   its bar column shrinks further, to the column's width, with no lower limit. With a player
///   state, a `panel` whose group holds an enabled `weapons` element keeps its bottom edge, x and
///   width and takes the height `weaponsBackdropHeight(drawn rows, that first element's font_px)`,
///   not drawn at 0 rows. `minimap` draws `hud_state.overview` (terrain from
///   `hud_state.overview_terrain` when the element's `terrain` is set) through
///   render/minimap_layout.hpp's `minimapFrame` over `hud_state.play_field` (minimapField), with
///   the viewer row's position and `hud_state.viewer_heading_yaw_override` as the `MinimapViewer`
///   (none when no row has `is_viewer`), gated on `hud_state.world_hud && hud_state.overview !=
///   nullptr`; a null `overview_terrain` only drops the terrain layer. When the frame is `round`:
///   disc background, terrain and border, and shots, blasts and structures outside the field are
///   not drawn. With the element's `shots` set, each `overview->beams` entry with
///   beamTrailAlpha(kind, age_ns) > 0 draws, after the blasts and before the shot dots, as a line
///   from start to end (overviewToScreen), `k_overview_beam_width_px * scale` wide, in
///   roundKindColor(palette, owner, owner_team, kind) at that alpha; on a `round` frame the line is
///   clipped to the field outline (clipSegmentToConvexPolygon) and skipped when nothing is left.
///   Shots whose kind is a beam kind (isBeamTrailProjectile) draw no dot. The viewer's FOV wedge
///   draws first among the agents, then the spot-ping rings, then every other agent's symbol over
///   them, then the viewer's own symbol and ring. For each `hud_state.spot_pings` entry with
///   render::spotPingActive whose `target` is an agent of the overview (the youngest such ping per
///   target): a ring (on a `round` frame not when the target lies outside the field; that clause
///   covers the ring only, the pulse below still applies to the symbol) centred on the target,
///   radius render::spotPingRadiusPx(age, the frame's pixels_per_mm, the target's
///   overviewAgentRadiusPx), `1.5 * scale` px, in the ping's `color`, drawn under every symbol so
///   it never hides one; and while render::spotPingPulseOn(age) the target's symbol takes the
///   ping's `color` in place of its team colour. Every drawer draws
///   into ImGui's background draw list (no ImGui::Begin window), so elements never fight over
///   window IDs no matter how many of the same type appear, and every ImGui window (menus, panels,
///   chat, prompts) covers the HUD; the backend draws its world-anchored marks into the same list
///   first, so the HUD covers them. Beyond `enabled`, `fps`/`ping` require `hud_state.world_hud`
///   (hidden under a modal and on the map/spawn screen, whose windows they would otherwise show
///   through); `minimap` requires `hud_state.world_hud && !hud_state.slice_view` (hidden while the
///   frame is a clamped-slice view); `bar` additionally requires
///   `hud_state.bar_stat_visible[stat]`; `panel`/`bar`/`weapons`/`debug_vectors` additionally
///   require `hud_state.gameplay_hud`; `text`/`line`/`circle`/`keymap` additionally require
///   `hud_state.aim_hud` (a strict subset of `gameplay_hud`); `crosshair` requires
///   `hud_state.crosshair_hud` (`aim_hud`, or a first-person follow of another player) -- the
///   caller (each backend's drawFrame) fills
///   gameplay_hud/aim_hud/crosshair_hud/world_hud/slice_view from its FrameScene, reproducing the
///   per-panel/crosshair scene-state gates HudState alone cannot express. A `panel` with a
///   non-empty `group` additionally draws only when at least one other enabled, gated element of
///   that group would draw this frame (so `status_box` hides once its three bars are all hidden).
///   A `keymap` element's `set=auto` resolves to `set=slice` while `hud_state.slice_view` is true,
///   else `set=free` (render/keycaps.hpp's `resolveKeySet`). `crosshair` (gated by
///   `crosshair_hud`) reads `hud_state.crosshair`; with a null set it draws nothing; otherwise it
///   draws, in file order, every enabled element of the set whose `group` equals
///   `resolveCrosshairGroup(*hud_state.crosshair, weapon)` where `weapon` is
///   `render::crosshairWeapon(hud_state.snapshot)` (render/crosshair_weapon.hpp) when
///   `has_player_state` and `std::nullopt` otherwise; the hurt ring draws whenever
///   `has_player_state`, also when no group resolves -- each element positioned as if the viewport
///   centre were `crosshairCentre(rect, hud_state.crosshair_anchor_override)` (its `offset` is
///   relative to that point), through the same text/line/circle drawers an ordinary element uses.
///   `score` requires `(hud_state.gameplay_hud || (hud_state.world_hud &&
///   hud_state.spectator_layout)) && hud_state.match != nullptr && hud_state.match->show` (a
///   free-flying spectator sees it in the spectator layout) and draws the team scores (each in its
///   team colour, `:`-separated), the phase clock (`scorePhaseText`), and, per
///   `hud_state.match->flags`, team 1's flag status on the left and team 2's on the right --
///   carrier name + "has the flag" (the word "flag" tinted) while carried, "dropped" + "back in N
///   s" while free, nothing while home. `compass` requires `hud_state.world_hud &&
///   hud_state.has_player_state && hud_state.compass_yaw_rad && hud_state.flags != nullptr &&
///   !hud_state.slice_view` (hidden in every clamped-slice frame) and draws render/
///   compass_layout.hpp's `compassMarks` (heading ticks plus one target per flag, in its
///   flagTeam's effect colour). `announce` requires `hud_state.gameplay_hud` and draws
///   `hud_state.announcements` (newest first) stacked downward from the element's own anchor, each
///   line's colour by `AnnouncementTone` (its own `HudElement::color` is ignored) with a 1px black
///   halo. `player_list` requires `hud_state.world_hud && hud_state.spectator_rows != nullptr` and
///   draws its `bg` (in the list's own team colour when `team_bg`), its `border` (in the list's own
///   team's effect colour when `team_border`), a title band with the upper-cased `k_team_names`
///   entry of its team in that team's effect colour (team 0: "PLAYERS" in white), then the rows of
///   `render::shownListRows(*spectator_rows, team, render::playerListCapacity(rect, font))` laid
///   out by `render::playerListRows`; when rows are cut off, "+<hidden count>" draws right-aligned
///   in the title band (suit symbol shape in the row team's effect colour, clipped name,
///   health/shield/energy bars in the `bar` element's natural colours, the row's `weapon_badge` and
///   `render::spectatorSpeedText` in `hud_state.speed_unit` through `drawMonospaced`, a skull when
///   dead or the carried flag's pennant centred in the status cell; a dead row leaves the speed
///   blank); a dead row draws at half alpha, the followed row gets a 1 px white outline.
///   `timeline`, `transport` and `speed_dial` require `hud_state.world_hud && hud_state.playback !=
///   nullptr && hud_state.playback->active`: the timeline's track, played part and handle
///   (`render::timelineLayout`) with `render::playbackClockText` of the position left of the rect
///   and of the duration right of it, both outside it by
///   `render::k_timeline_clock_gap_px`, and one tick per `playback->markers` entry (when non-null)
///   in the rect's top third, coloured by kind, filled when exact and outlined otherwise; the
///   marker under the mouse (`markerUnderCursor`, mouse inside the rect's rows and within
///   `k_marker_hit_px` of the bar's span) draws wider with its label placed by
///   `render::timelineLabelOrigin` (above the rect, below it when there is no room above); the five
///   transport buttons ("-30", "-5", play triangle while paused or pause bars while playing, "+5",
///   "+30"); the speed dial's "-", "<percent> %", "+". `queue` requires `hud_state.match != nullptr
///   && match->show && match->spectating`: a backdrop (bg, border) and one centred line in `color`,
///   clipped to the rect, "in queue:
///   #<queue_position>" when queue_position > 0 else "spectating", followed by " | up next:
///   <up_next_name>" when that is non-empty. `banner` and `match_strip` (both content-sized, so
///   their rect is the anchor point) require `hud_state.match != nullptr && match->show`:
///   `banner` draws render::drawMatchBanner at the point with the element's `font_px`,
///   `match_strip` draws render::drawMatchStrip with its top centred on the point; a layout
///   without them draws neither the round banner nor the strip.
///   `voice_timers` (gated on `gameplay_hud || (world_hud && spectator_layout)`) draws, for
///   `team == 0`, the rows of `hud_state.offense_timers` or `defense_timers` (by `timers`) with
///   `team_bg`/`team_border` in `local_team`'s colours; for `team` in 1..k_hud_max_team, the rows
///   of `hud_state.team_offense_timers[team - 1]` or `team_defense_timers[team - 1]` with
///   `team_bg`/`team_border` in that team's colours. It draws them as one-line rows top-down in
///   their given order (soonest end first), in a box at the rect's x, y and width as tall as its
///   rows (`font_px + 3` per row, 4 px padding above and below, at most the rect's height: rows
///   that do not fit are not drawn); no side letter in either box; the offense box keeps a mark
///   cell `font_px` wide at the left padding and starts the text 6 px after it, the defense box
///   starts the text at the left padding; per row the seconds right-aligned (`ceil(remaining_ns /
///   1e9)` + "s" while `remaining_ns > 0`, "0s" after the zero), `what` left of them 6 px apart and
///   the speaker name from the text start; `what` is cut with "..." so it never starts left of the
///   text start, the name cut with "..." to end at least 6 px before `what`
///   (render::fitTextWithEllipsis, whole characters only); the text is light grey (200,200,200),
///   or white and faux-bold (each text drawn twice, at x and x + 1 px, the extra pixel counted in
///   every width it fits or aligns, so the bold seconds still end at the right padding and the
///   ellipsis cuts of `what` and the name include it) for a `bright` row, at the
///   row's alpha times 0.3 on a `blink_off` half and times 1 otherwise; an offense row's mark
///   in its cell at that same alpha: `k_dead` a drawSkullSymbol of size `0.8 * font_px` centred
///   in the cell (x the cell's centre, y the row top + `font_px / 2`) in the text colour,
///   `k_flag` a filled drawOverviewFlagSymbol of height h = `0.9 * font_px`, scale 1, base
///   (centre x - 0.375 h, centre y + 0.5 h) in `paletteTeam(palette, flag_team).effect`;
///   defense rows draw no mark; the box fill and outline at their colours' alpha times the largest
///   drawn row alpha; nothing at all without rows. A
///   `team_border=1` panel/minimap/score/compass/voice_timers draws its border in
///   `paletteTeam(palette, hud_state.local_team).effect` (RGB, at `color`'s alpha) instead of
///   `color`, and a `team_bg=1` panel/minimap/score/compass/voice_timers fills its background with
///   `paletteTeam(palette, hud_state.local_team).team`'s RGB at `bg`'s alpha instead of `bg`; a
///   `voice_timers` with `team` not 0 takes that team in place of `local_team`.
///   Every other team mark looks its colour up in `palette` too: the score's team scores in
///   `paletteTeam(palette, t).effect` for t = 1, 2, ... in `team_scores` order, a carrier's name
///   and the carried flag word in their (numbered) teams' effect colours (white otherwise), the
///   compass flag targets, the minimap's agent rings and flag symbols in their teams' effect
///   colours; an event-log segment with an `outline` draws its halo in that colour. A null
///   `hud_state.layout` draws no element. Then, whatever the layout and with no element gate, when
///   `hud_state.death_prompt` is set and `visible`: in its rect, centred, two lit key caps naming
///   `respawn_key` and `map_key`, each followed by its label ("Respawn", "Spawn select"), and
///   `timer_text` (when non-empty) centred under them. Then, whatever the layout, when
///   `hud_state.follow_announcement` is set with `alpha > 0` and a non-empty `name`: its `name`,
///   centred horizontally on the viewport, its text's vertical centre at
///   `followAnnouncementCentreY(*layout, w, h)` (`h / 4` without a layout),
///   `k_follow_announce_font_scale` times the HUD font, white at that alpha with a 1 px black halo,
///   on top of every element; no element gate (gameplay or spectator) applies to it. Last of all,
///   whatever the layout and with no gate: `hud_state.build_stamp`,
///   `hud_state.build_map` and `hud_state.build_note`, each only when non-empty, line k (1, 2, 3)
///   with its top-left at `render::buildStampOrigin(hud_state.layout, viewport_w, viewport_h)`
///   moved down by (k - 1) * `render::k_build_stamp_line_pitch_px` (fixed slots: an empty line
///   leaves its slot blank), at `render::k_build_stamp_font_px`, opaque white with a 1 px opaque
///   black outline (the text at all eight 1 px neighbour offsets), on top of every other HUD mark.
/// \pre viewport_w > 0 && viewport_h > 0 (resolveHudRect's own precondition; forwarded here
///   unchanged for every element that draws).
void drawHudLayout(HudState const& hud_state, ColorPalette const& palette, float viewport_w,
                   float viewport_h);

/// \brief Whether `element` passes this frame's scene gates (beyond its own `enabled`), as
///   `drawHudLayout` applies them (HudState's gameplay_hud / aim_hud / crosshair_hud / world_hud /
///   slice_view / bar_stat_visible, filled by each backend's drawFrame from its FrameScene). Pure.
/// \detail fps/ping: `world_hud`. text/line/circle: `aim_hud`. keymap: `aim_hud || (gameplay_hud &&
///   keymap_followed)`. crosshair: `crosshair_hud`.
///   minimap: `world_hud && !slice_view` (hidden while the frame is a clamped-slice view).
///   bar: `gameplay_hud && bar_stat_visible[element.stat]`. score: `(gameplay_hud || (world_hud &&
///   spectator_layout)) && match != nullptr && match->show`. compass: `world_hud &&
///   has_player_state && compass_yaw_rad && flags != nullptr && !slice_view` (hidden in every
///   clamped-slice frame, 2D backend and 3D side view alike). player_list: `world_hud &&
///   spectator_rows != nullptr`. queue: `match != nullptr && match->show && match->spectating`.
///   banner/match_strip: `match != nullptr && match->show`.
///   timeline/transport/speed_dial: `world_hud && playback != nullptr
///   && playback->active`. eventlog: `gameplay_hud || world_hud`. voice_timers: `gameplay_hud ||
///   (world_hud && spectator_layout)`. Every other type (panel,
///   weapons, debug_vectors, announce, chat): `gameplay_hud`. `drawHudLayout` applies
///   this gate around two rules of its own: it never draws a `chat` element, and a `panel` with a
///   non-empty `group` draws only when some other enabled non-panel element of that group passes
///   this gate. Only minimap and compass read
///   `slice_view`.
[[nodiscard]] bool hudElementSceneGateOk(HudState const& hud_state,
                                         render::HudElement const& element);

/// \brief Draws one agent's overview symbol at `center`, half-extent `radius_px`
///   (render::overviewAgentRadiusPx): render::overviewSymbolOutline(overviewSymbolShape(suit,
///   sparse), radius_px, (forward_x, forward_y)) offset by `center`. Filled shapes: filled in
///   `team_effect` (opaque), rimmed in grey render::k_overview_agent_fill_luma at
///   `render::k_overview_symbol_rim_px * scale`. `k_ring` (sparse): a closed line in `team_effect`
///   at `render::k_overview_team_ring_px * scale`, no fill. Only for the viewer: a white circle of
///   radius `radius_px + 1.5 * scale`, `render::k_overview_viewer_ring_px * scale` thick, and the
///   heading tick (`heading_dx`, `heading_dy`, already scaled screen offsets from `center`): a
///   white line `1.5 * scale` thick from the disc rim (`radius_px` from `center` along the offset)
///   to `center` plus the offset; an offset no longer than `radius_px` draws none.
/// \detail Shared by the HUD minimap and the 3D map-select screen; (`forward_x`, `forward_y`) is
///   the agent's heading as a screen direction (screen y down), any length, (0, 0) for screen up.
///   The HUD minimap's own caller (`drawMinimapAgent`) passes a (0, 0) tick and draws the two FOV
///   edge rays itself while both `HudState::viewer_heading_yaw_override` and
///   `HudState::viewer_fov_deg` are set.
/// \todo ISSUE 26-09-13-04 Fix minimap glyph, symbol and shot rendering
void drawOverviewAgentSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, float scale,
                             suit::SuitType suit, Color team_effect, bool is_viewer,
                             float heading_dx, float heading_dy, float forward_x, float forward_y,
                             bool sparse);

/// \brief Draws a skull glyph centred at `center`, `size_px` across, in `color`: a round cranium
///   with two black eye holes at `color`'s alpha and a jaw bar below (the spectator HUD's dead
///   status).
void drawSkullSymbol(ImDrawList* draw_list, ImVec2 center, float size_px, ImU32 color);

/// \brief Draws `text` one character per cell of `render::monospaceCellWidth(font_px)`, each
///   character centred in its cell (render/spectator_hud_geometry.hpp's `monospaceCellXs` from
///   `top_left.x`), its top at `top_left.y`; `cells` cells are used: text longer than `cells` is
///   cut, shorter text leaves blank cells at the end, spaces are blank cells. So the same
///   `cells` columns line up whatever the font's own advances.
void drawMonospaced(ImDrawList* draw_list, ImVec2 top_left, float font_px, std::string_view text,
                    std::size_t cells, ImU32 color);

/// \brief Draws one in-flight projectile's overview dot at an already-resolved screen point:
///   a filled circle of `radius_px` in `color` (the caller passes roundKindColor of the shot's
///   owner, team and kind, so the dot takes the viewer's projectile override like every other
///   round drawer).
void drawOverviewShotSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, ImU32 color);

/// \brief Draws one explosion's fading overview ring at an already-resolved screen point.
/// \detail Unfilled ring, colour `projectileColor(kind)` (common/weapon/projectile_palette.hpp) at
///   `alpha` -- the caller fades `alpha` down over the blast's age (1 = just spawned, 0 = about to
///   disappear).
/// \pre 0 <= alpha <= 1.
void drawOverviewBlastSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px,
                             weapon::ProjectileType kind, float alpha);

/// \brief Draws a flag (`filled`) or a flagstand (`!filled`) pennant standing at `base`.
/// \detail Geometry from render::overviewFlagSymbol(base, height_px). Filled: pennant filled with
///   `team_effect` (the flag team's resolved effect colour, opaque), white rim
///   `k_overview_flag_rim_px * scale`, white pole `1.5 * scale` thick. Contour: pennant outline and
///   pole in `team_effect`, same thicknesses, no fill. Every part (cloth, rim, pole) draws at
///   `alpha`; the default 1 is opaque.
/// \pre 0 <= alpha <= 1.
void drawOverviewFlagSymbol(ImDrawList* draw_list, ImVec2 base, float height_px, float scale,
                            Color team_effect, bool filled, float alpha = 1.0f);

/// \brief Draws one structure footprint: `corners` (already screen points, convex) filled with
///   `fill` and outlined with `rim` at `k_overview_structure_outline_px * scale`.
void drawOverviewStructureSymbol(ImDrawList* draw_list, std::array<ImVec2, 4> const& corners,
                                 LayerRgba fill, LayerRgba rim, float scale);

}  // namespace unbound
