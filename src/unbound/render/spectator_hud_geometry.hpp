/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"

// The spectator HUD's rectangles (player-list rows and their parts, the timeline bar and handle,
// the transport buttons, the speed dial) and the click hit-test. Pure, no ImGui: render/hud.cpp
// draws from exactly these rectangles, so drawing and hit-testing agree.
namespace unbound::render {

/// \brief Characters the weapon badge occupies ("DIS M").
inline constexpr std::size_t k_weapon_badge_cells = 5;

/// \brief Characters the speed reading occupies ("%3d", clamped to 999).
inline constexpr std::size_t k_speed_cells = 3;

/// \brief A player-list row's height (and its title band's) as a multiple of the element's font.
inline constexpr float k_player_row_height_em = 1.6f;

/// \brief A monospace cell's width as a multiple of the font size, at least the advance of the
///   widest HUD glyph used in a badge or speed ("M" in ImGui's default font is about 0.54 em).
inline constexpr float k_monospace_cell_em = 0.65f;

/// \brief The width of one monospace cell at `font_px`: `k_monospace_cell_em * font_px`. Pure.
[[nodiscard]] constexpr float monospaceCellWidth(float font_px) {
    return k_monospace_cell_em * font_px;
}

/// \brief The x offsets of `cells` monospace cells of width `cell_w` starting at `x`: cell i at
///   `x + i * cell_w`; empty for 0 cells. Pure.
[[nodiscard]] std::vector<float> monospaceCellXs(float x, float cell_w, std::size_t cells);

/// \brief The speed reading of a row: `speedInUnit(speed_mm_s, unit)` rounded to the nearest
///   integer, clamped to [0, 999], printed `%3d` (right-aligned in 3 characters, e.g. "  7",
///   " 42", "999"). Pure.
[[nodiscard]] std::string spectatorSpeedText(double speed_mm_s, SpeedUnit unit);

/// \brief The playback clock text of a duration: "m:ss" (whole minutes unpadded, whole seconds
///   rounded down as two digits); a negative duration shows as "0:00". Pure.
[[nodiscard]] std::string playbackClockText(std::int64_t duration_ns);

/// \brief One player-list row's rectangles.
struct RowLayout {
    HudRect row;
    HudRect suit;
    HudRect name;
    HudRect health;
    HudRect shield;
    HudRect energy;
    HudRect weapon;
    HudRect speed;
    HudRect status;
};

/// \brief The rows of a `player_list` at `rect`: a title band of height `row_h = font_px *
///   k_player_row_height_em` at the top of `rect`, then up to `row_count` consecutive rows of
///   height `row_h`, the i-th at `rect.y + (i + 1) * row_h`, only those whose bottom is not below
///   `rect.y + rect.h` (so the count is capped by the height). Each `row` spans the full width of
///   `rect`.
/// \detail Within a row, left to right, separated by gaps of `0.2 * row_h`: `suit` (square,
///   side `row_h`); `name` (the remaining width, never negative); the bar block (`0.2 * rect.w`
///   wide) holding `health`, `shield` and `energy` stacked top to bottom, each `0.2 * row_h` tall
///   with `0.1 * row_h` between them, the stack vertically centred; `weapon`
///   (`k_weapon_badge_cells * monospaceCellWidth(font_px)` wide); then a gap of
///   `max(0.2 * row_h, monospaceCellWidth(font_px))` (at least one blank monospace cell, so the
///   badge and the speed digits never run together); `speed`
///   (`k_speed_cells * monospaceCellWidth(font_px)` wide); `status` (square, side `row_h`), its
///   right edge on the row's. `name`, `weapon` and `speed` span the row's full height. When the
///   row is narrower than the fixed parts plus gaps, `name` has width 0 and the parts right of it
///   extend past the row's right edge. Empty when `font_px <= 0` or `row_count == 0`. Pure.
[[nodiscard]] std::vector<RowLayout> playerListRows(HudRect const& rect, float font_px,
                                                    std::size_t row_count);

/// \brief The gap between a `timeline` element's rect and each of its two clocks, which draw left
///   and right of the rect, in px.
inline constexpr float k_timeline_clock_gap_px = 8.0f;

/// \brief The timeline's bar and handle.
struct TimelineLayout {
    /// \brief The rect's full width and its vertical middle third.
    HudRect bar;
    /// \brief `bar.x + fraction * bar.w`, fraction clamped to [0, 1].
    float handle_x = 0.0f;
    /// \brief The inverse of `handle_x`: `(x - bar.x) / bar.w` clamped to [0, 1]; 0 when `bar.w`
    ///   is not positive.
    [[nodiscard]] double fractionAt(float x) const;
};

/// \brief The timeline of a `timeline` element at `rect` for a playback `fraction` (clamped to
///   [0, 1]; a NaN counts as 0). Pure.
[[nodiscard]] TimelineLayout timelineLayout(HudRect const& rect, double fraction);

/// \brief Gap in pixels between the timeline element's rect and its hovered-marker label.
inline constexpr float k_timeline_label_gap_px = 4.0f;

/// \brief The top-left corner of the timeline's hovered-marker label of size `label_w` x
///   `label_h`, for a marker at `marker_x` over the timeline element `rect`, in a `display_w` x
///   `display_h` display.
/// \detail x = clamp(marker_x - label_w / 2, 0, max(0, display_w - label_w)). y = rect.y -
///   k_timeline_label_gap_px - label_h when that is >= 0 (above the rect); else rect.y + rect.h +
///   k_timeline_label_gap_px (below it), then clamped to [0, max(0, display_h - label_h)]. So the
///   label is inside the display whenever it fits (label_w <= display_w, label_h <= display_h),
///   and starts at 0 on an axis where it does not. Pure.
[[nodiscard]] HudPoint timelineLabelOrigin(float marker_x, float label_w, float label_h,
                                           HudRect const& rect, float display_w, float display_h);

/// \brief Five equal square buttons, side `min(rect.h, rect.w / 5)`, adjacent, centred in `rect`
///   both ways, left to right: -30 s, -5 s, play/pause, +5 s, +30 s. Pure.
[[nodiscard]] std::array<HudRect, 5> transportButtons(HudRect const& rect);

/// \brief The speed dial's minus button, label and plus button: squares of side `rect.h` at the
///   left and right ends of `rect`, the label the width between them (never negative), all
///   `rect.h` tall at `rect.y`. Pure.
[[nodiscard]] std::array<HudRect, 3> speedDialParts(HudRect const& rect);

/// \brief The share of a `speed_dial` element's height its button row takes; the speed bar takes
///   the rest, below it.
inline constexpr float k_speed_dial_row_share = 0.6f;

/// \brief A `speed_dial` element's parts: the minus button, label and plus button row on top, and a
///   draggable speed bar below it. The bar spans the full speed range, fraction 0 at its left edge
///   (full reverse) to 1 at its right edge (full forward); the caller maps a fraction to a speed
///   and back (unbound/common/playback_speed.hpp's `playbackPercentAtFraction` /
///   `playbackFractionOfPercent`, `PlaybackView::speed_fraction`), so render holds no speed range.
struct SpeedDialLayout {
    /// \brief `speedDialParts` of the top `k_speed_dial_row_share` of the rect's height.
    std::array<HudRect, 3> buttons{};
    /// \brief The rect's full width and its remaining height below the button row.
    HudRect bar;
    /// \brief The bar fraction at screen x: `(x - bar.x) / bar.w` clamped to [0, 1]; 0 when
    ///   `bar.w` is not positive.
    [[nodiscard]] double fractionAt(float x) const;
    /// \brief The handle's screen x for bar fraction `fraction`: `bar.x + clamp(fraction, 0, 1) *
    ///   bar.w` (a NaN counts as 0).
    [[nodiscard]] float handleX(double fraction) const;
};

/// \brief The parts of a `speed_dial` element at `rect`: `row = (rect.x, rect.y, rect.w, rect.h *
///   k_speed_dial_row_share)`, `buttons = speedDialParts(row)`, `bar = (rect.x, rect.y + row.h,
///   rect.w, rect.h - row.h)`. Pure.
/// \detail Hit testing (`spectatorHudHit`) uses half-open rects and checks the buttons before
///   the bar, so the row/bar boundary line belongs to the bar (the row ends there) and a point on
///   a shared edge goes to the button; a point on the bar's left edge gives fraction 0, the right
///   edge (`bar.x + bar.w`) is outside the element.
[[nodiscard]] SpeedDialLayout speedDialLayout(HudRect const& rect);

/// \brief The speed-bar fraction under screen x on a `speed_dial` element `e` of a `w` x `h`
///   viewport: `speedDialLayout(resolveHudRect(e, w, h, 0, 0)).fractionAt(x)` (the speed-bar
///   drag, like `timelineSeekNs` for the timeline scrub). Does not look at `e.type`, y or any
///   playback state. Pure.
/// \pre w > 0 && h > 0.
[[nodiscard]] double speedBarFraction(HudElement const& e, int w, int h, float x);

/// \brief The rows a `player_list` of `team` lists, in `rows` order: every row for team 0, else
///   the rows whose `team` equals it. Pure.
[[nodiscard]] std::vector<SpectatorRow> rowsForTeam(std::vector<SpectatorRow> const& rows,
                                                    std::uint8_t team);

/// \brief The spectator layout of a teamless session (every player on team 0): `layout` with its
///   `player_list` elements reduced to one list of every player.
/// \detail Let L be the last element of `layout.elements` (in order) with `type ==
///   HudElementType::k_player_list` and `enabled == true`. In the result, L has `team = 0`,
///   `team_bg = false` and `team_border = false`, every other field as in `layout`; every other
///   `k_player_list` element has `enabled = false`, every other field as in `layout`; every other
///   element is equal to its input. The result has the same number of elements in the same order,
///   and `errors` equal to `layout.errors`. With no enabled `k_player_list` the result equals
///   `layout`. Pure.
[[nodiscard]] HudLayout teamlessSpectatorLayout(HudLayout const& layout);

/// \brief How many rows a `player_list` at `rect` lays out: `floor(rect.h / row_h) - 1` with
///   `row_h = font_px * k_player_row_height_em` (the title band takes one), 0 when `rect.h <
///   2 * row_h` or `font_px <= 0`. Equals `playerListRows(rect, font_px, n).size()` for any
///   `n >= capacity`. Pure.
[[nodiscard]] std::size_t playerListCapacity(HudRect const& rect, float font_px);

/// \brief The rows a `player_list` of `team` shows given room for `capacity`: `rowsForTeam(rows,
///   team)` when it fits; otherwise its first `capacity` rows, except that when the `followed`
///   row (the first one with `followed == true` among `rowsForTeam(rows, team)`; a followed row of
///   another team is never shown) would be cut off it replaces the last shown row
///   (so the followed player stays visible). `capacity == 0` gives an empty list. The drawer's
///   overflow hint counts `rowsForTeam(rows, team).size() - result.size()` hidden rows. Pure.
[[nodiscard]] std::vector<SpectatorRow> shownListRows(std::vector<SpectatorRow> const& rows,
                                                      std::uint8_t team, std::size_t capacity);

/// \brief What a click on the spectator HUD does.
enum class SpectatorHudActionKind : std::uint8_t {
    k_follow,
    k_seek,
    k_jump_by,
    k_toggle_pause,
    k_faster,
    k_slower,
    k_reset_speed,
    k_set_speed,
};

/// \brief A spectator HUD click's action and its argument.
struct SpectatorHudAction {
    SpectatorHudActionKind kind = SpectatorHudActionKind::k_follow;
    /// \brief `k_follow`: the row's agent.
    std::uint64_t agent_id = 0;
    /// \brief `k_seek`: the recording time; `k_jump_by`: the signed delta.
    std::int64_t ns = 0;
    /// \brief `k_set_speed`: the bar fraction under the press (`SpeedDialLayout::fractionAt`, in
    ///   [0, 1]); the caller turns it into a speed.
    double fraction = 0.0;
    /// \brief The index into `HudLayout::elements` of the element hit (the timeline a `k_seek`
    ///   scrubs on, or the speed dial a `k_set_speed` drags on, while the button stays down, see
    ///   `timelineSeekNs` and `speedBarFraction`).
    std::size_t element_index = 0;
};

/// \brief The recording time under screen x on a `timeline` element `e` of a `w` x `h` viewport:
///   `playback.start_ns + llround(timelineLayout(rect, 0).fractionAt(x) * (end_ns - start_ns))`
///   with `rect = resolveHudRect(e, w, h, 0, 0)`; x outside the rect clamps to the start or end.
///   When `end_ns < start_ns` the same formula runs unclamped, so the result lies in
///   [end_ns, start_ns], moving backwards as x grows (the timeline drawer then shows the handle at
///   the start, fraction 0).
///   Does not look at `e.type` or `playback.active`. Pure.
/// \pre w > 0 && h > 0.
[[nodiscard]] std::int64_t timelineSeekNs(HudElement const& e, PlaybackView const& playback, int w,
                                          int h, float x);

/// \brief The jump of each transport button, left to right (the middle one, play/pause, is 0).
inline constexpr std::array<std::int64_t, 5> k_transport_jump_ns = {
    -30'000'000'000, -5'000'000'000, 0, 5'000'000'000, 30'000'000'000};

/// \brief The action under the point (x, y) of a `w` x `h` viewport.
/// \detail Walks `layout.elements` from last to first and returns the first hit among the ENABLED
///   `player_list`, `timeline`, `transport` and `speed_dial` elements; other element types never
///   hit and never block. Each element's rect is `resolveHudRect(e, w, h, 0, 0)`; a rect contains
///   a point when `x in [rect.x, rect.x + rect.w)` and `y in [rect.y, rect.y + rect.h)`.
///   - `player_list` (only while `hud_state.spectator_rows` is non-null): the rows are
///     `shownListRows(*spectator_rows, e.team, playerListCapacity(rect, e.font_px))` laid out
///     by `playerListRows(rect, e.font_px, n)`; a
///     point inside a laid-out row's `row` gives `k_follow` of that row's agent. The title band,
///     the empty space below the rows and the rows cut off by the height do not hit.
///   - `timeline`: a point anywhere in the element's rect gives `k_seek` with `ns =
///     timelineSeekNs(e, *playback, w, h, x)`, i.e. `start_ns + llround(timelineLayout(rect,
///     0).fractionAt(x) * (end_ns - start_ns))`.
///   - `transport`: a point in button i of `transportButtons(rect)` gives `k_toggle_pause` for the
///     middle button, else `k_jump_by` with `ns = k_transport_jump_ns[i]`.
///   - `speed_dial`: with `l = speedDialLayout(rect)`: `l.buttons` minus -> `k_slower`, label ->
///     `k_reset_speed`, plus -> `k_faster`; a point in `l.bar` -> `k_set_speed` with `fraction =
///     l.fractionAt(x)` (the
///     element index lets the caller keep dragging, see `speedBarFraction`).
///   `timeline`, `transport` and `speed_dial` hit only while `hud_state.playback` is non-null and
///   `active`. Every action carries `element_index`, the hit element's index in
///   `layout.elements`. nullopt when nothing hits. Pure; reads only `spectator_rows` and `playback`
///   of `hud_state`.
/// \pre w > 0 && h > 0.
/// \todo ISSUE 26-09-30-06 Spectator HUD lists, config menu errors and hit-test size
[[nodiscard]] std::optional<SpectatorHudAction> spectatorHudHit(HudLayout const& layout,
                                                                HudState const& hud_state, int w,
                                                                int h, float x, float y);

}  // namespace unbound::render
