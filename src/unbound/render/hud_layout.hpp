/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "unbound/common/weapon/weapon_table.hpp"

// The HUD-as-data grammar: one line of `key=value` tokens per HUD element
// (anchor, pivot, offset, size, colours, per-type options), a pure parser/
// serializer round-tripping the same text a hand edit, the in-game HUD tab
// and the browser panel all write, and the anchor+pivot+offset -> screen-rect
// resolver both render backends draw from. No ImGui, no SDL: this is the
// renderer-agnostic *shape* of a HUD, consumed by render:api's HudState and
// by app (parsing/serializing raw config lines) alike -- it lives in `render`
// rather than `app` because render:api (where HudState lives) may not depend
// on `app`.
// ISSUE 26-09-03-02 HUD layout and crosshair editor postponed work and nits
namespace unbound::render {

/// \brief The eight edge/corner/center screen references a HUD element's `anchor` and `pivot`
///   tokens name.
enum class HudAnchor : std::uint8_t {
    k_top_left,
    k_top,
    k_top_right,
    k_left,
    k_center,
    k_right,
    k_bottom_left,
    k_bottom,
    k_bottom_right,
};

/// \brief Every element type the grammar's `type=` token accepts. `k_panel` is a plain backdrop:
///   a `bg`-filled rectangle with an optional `color` outline `border` px thick (draws nothing when
///   `bg` is transparent and `border` is 0).
enum class HudElementType : std::uint8_t {
    k_panel,
    k_bar,
    k_weapons,
    k_chat,
    k_fps,
    k_ping,
    k_debug_vectors,
    k_text,
    k_line,
    k_circle,
    k_keymap,
    k_minimap,    ///< top-down overview of the live world (render/hud.cpp's drawMinimapElement)
    k_crosshair,  ///< the per-weapon crosshair drawn from a `configs/<file>.crosshair.cfg` set
    k_score,     ///< the match score bar (render/hud.cpp's drawScoreElement; reads HudState::match)
    k_compass,   ///< the navigation bar (drawCompassElement; render/compass_layout.hpp)
    k_announce,  ///< the flag announcement feed (drawAnnounceElement; HudState::announcements)
    k_eventlog,  ///< the kill/join/flag event feed (drawEventLogElement; HudState::event_log)
    k_player_list,   ///< spectator player list of one team (HudState::spectator_rows)
    k_timeline,      ///< replay timeline with a seek handle (HudState::playback)
    k_transport,     ///< replay jump and play/pause buttons (HudState::playback)
    k_speed_dial,    ///< replay speed minus / percent / plus (HudState::playback)
    k_voice_menu,    ///< the open voice-command menu; drawn by the app, never by render:hud
    k_voice_timers,  ///< the O or D voice-timer box (drawVoiceTimersElement; HudState::
                     ///< offense_timers / defense_timers, or the team_ pair for team 1..4)
    k_queue,         ///< the spectator queue line (drawQueueElement; HudState::match)
    k_banner,        ///< the transient centre match banner, e.g. "ROUND OVER" (HudState::match)
    k_match_strip,   ///< the slice-wars front and shootout "next round" strip (HudState::match)
};

/// \brief Which voice-timer box a `voice_timers` element draws; `timers=offense|defense`.
enum class HudTimerSide : std::uint8_t { k_offense, k_defense };

/// \brief When an element draws besides its own gates; the grammar's `when=` words are `always`
///   | `follow`, in this order.
/// \detail k_follow: only while the HUD shows a followed agent (resolveFollowElement).
enum class HudShowWhen : std::uint8_t { k_always, k_follow };

/// \brief The highest team number `team=` accepts (`player_list`, `voice_timers`); equal to
/// game/game_mode.hpp's
///   `k_max_teams` (render/hud.cpp static_asserts it; this leaf may not depend on `world`).
inline constexpr std::uint8_t k_hud_max_team = 4;

/// \brief Which player reading a `bar` element shows; the grammar's `stat=` words are
///   `health` | `shield` | `energy` | `speed` | `arm`, in this order.
enum class HudBarStat : std::uint8_t { k_health, k_shield, k_energy, k_speed, k_arm };

/// \brief Which key-cap layout a `keymap` element draws; the grammar's `set=` words are
///   `free` | `slice` | `auto`, in this order. `k_free` is the free-heading WASD-style 4x2 grid;
///   `k_slice` is the clamped-slice inverted-T (up/left/down/right) plus jet; `k_auto` resolves at
///   draw time to `k_slice` while the frame is a slice view (`HudState::slice_view`) and `k_free`
///   otherwise (render/keycaps.hpp's `resolveKeySet`).
enum class HudKeySet : std::uint8_t { k_free, k_slice, k_auto };

/// \brief An 8-bit RGBA colour; a `#RRGGBB` token leaves `a` at its parsed default (255).
/// \detail Memberwise `==`/`!=` (C++20 defaulted hidden friend): two colours are equal exactly
///   when every one of r/g/b/a matches.
struct HudColor {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;

    [[nodiscard]] friend bool operator==(HudColor const&, HudColor const&) = default;
};

/// \brief Default `range=` of a `minimap` element in metres: above every shipped play field's
///   half-size, so the default frames the whole field (render/minimap_layout.hpp's minimapFrame).
inline constexpr float k_minimap_default_range_m = 2000.0f;

/// \brief One parsed HUD element line: every token the grammar accepts. Type-specific tokens a
///   given `type` does not use are left at their default. `width`/`height` of 0 means "no `size=`
///   token was given" -- resolveHudRect falls back to the caller's content size for the nine
///   types that always draw content-sized (fps, ping, text, line, circle, crosshair, announce,
///   banner, match_strip -- the last four REJECT `size=` outright, "unknown key: size"); every
///   other type (panel, bar,
///   weapons, chat, voice_menu, voice_timers, debug_vectors, keymap, minimap, score, compass,
///   eventlog, player_list, timeline, transport, speed_dial, queue) requires `size=` at parse time
///   (parseHudElement errors if it is missing).
struct HudElement {
    HudElementType type = HudElementType::k_text;
    bool enabled = true;
    HudAnchor anchor = HudAnchor::k_top_left;
    HudAnchor pivot = HudAnchor::k_top_left;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    /// Opaque white default -- the drawer's own natural colour when this token is absent.
    HudColor color{255, 255, 255, 255};
    /// Transparent default (alpha 0) -- "no background fill" when this token is absent.
    HudColor bg{0, 0, 0, 0};
    /// Transparent default (alpha 0) -- "no interior fill" when this token is absent (circle).
    HudColor fill{0, 0, 0, 0};
    float border_px = 0.0f;
    float font_px = 16.0f;
    float thickness_px = 1.0f;
    float radius_px = 0.0f;
    float from_x = 0.0f;
    float from_y = 0.0f;
    float to_x = 0.0f;
    float to_y = 0.0f;
    /// \brief `line` only (`extend=max_range`): while the frame has a max-range drop
    ///   (`HudState::crosshair_reach_drop_px`), the line's end is drawn at
    ///   `render::crosshairShaftEnd(to_y, drop, viewport_h).to_y` below the drawn crosshair centre
    ///   (the drop, capped at a quarter of the viewport height, never above `to_y`), with a
    ///   downward chevron when capped; otherwise as authored. False by default; never set on
    ///   another type (the parser refuses it).
    bool extend_max_range = false;
    bool horizontal = true;
    bool label = true;
    bool box = true;
    bool keys = true;
    /// \brief `keymap` only: which cap layout to draw (default k_free).
    HudKeySet keyset = HudKeySet::k_free;
    /// \brief `minimap` only: how far the view reaches, in metres -- the world distance from the
    ///   view centre to the nearer edge of the drawn rect, capped so the view never shows less
    ///   than it would at the whole-field fit (render/minimap_layout.hpp's minimapFrame). Always
    ///   > 0; default k_minimap_default_range_m.
    float range_m = k_minimap_default_range_m;
    /// \brief `minimap` only: draw the height-shaded terrain under the symbols (default true).
    bool terrain = true;
    /// \brief `minimap` only: draw projectiles and explosions (default true).
    bool shots = true;
    /// \brief `minimap` only: turn the map so the viewer's facing points up (default false:
    ///   world +y up).
    bool heading_up = false;
    std::string text;
    /// `bar`'s reading; meaningless for every other type (left at k_health).
    HudBarStat stat = HudBarStat::k_health;
    /// \brief Optional label the browser preview shows instead of the type; empty = none. Only
    ///   `[A-Za-z0-9_-]` characters (parseHudElement rejects anything else). Never drawn in game.
    std::string name;
    /// \brief Optional group tag; the browser preview drags every element sharing a non-empty
    ///   tag together (and, for a crosshair file's own lines, selects which equipped weapon draws
    ///   the line -- see hud_layout.hpp's crosshair selector grammar). Letters, digits, `_`, `-`
    ///   or `:` (the crosshair selector's own separator); never drawn in game.
    std::string group;
    /// \brief `crosshair` only: the crosshair file's name (`configs/<file>.crosshair.cfg`); the
    ///   config-name character rule (`[A-Za-z0-9_-]+`). Required for `crosshair`; empty otherwise.
    std::string file;
    /// \brief `panel`/`minimap`/`score`/`compass`/`player_list`/`voice_menu`/`voice_timers`
    ///   only: draw the `border` in the local team's resolved effect colour (`paletteTeam(palette,
    ///   team).effect`, with the palette and `HudState::local_team` `drawHudLayout` is given, or
    ///   for `voice_menu` the palette and team passed to voiceBoxStyle; MERC's colours on team 0)
    ///   instead of `color`, at `color`'s alpha; for `player_list`, and for `voice_timers` whose
    ///   `team` is not 0, the effect colour of the element's own `team`.
    bool team_border = false;
    /// \brief `panel`/`minimap`/`score`/`compass`/`player_list`/`voice_menu`/`voice_timers`
    ///   only: draw the background with the RGB of the viewer's team colour (`paletteTeam(palette,
    ///   team).team`, with the palette and `HudState::local_team` `drawHudLayout` is given, or for
    ///   `voice_menu` the palette and team passed to voiceBoxStyle; for `player_list`, and for
    ///   `voice_timers` whose `team` is not 0, the element's own `team`) and the alpha of `bg`.
    ///   Serialized as `team_bg=1` only when true; `team_bg=` on any other type is "unknown key:
    ///   team_bg".
    bool team_bg = false;
    /// \brief `player_list` and `voice_timers` only (0..k_hud_max_team). `player_list`: 0 = every
    ///   player, else the team listed. `voice_timers`: 0 = the viewer's own side, else the team
    ///   whose timers are meant. Stays 0 while `team_follow` is set.
    std::uint8_t team = 0;
    /// \brief `voice_timers` only: which box (HudState::offense_timers or defense_timers; with
    ///   `team` 1..k_hud_max_team, team_offense_timers or team_defense_timers).
    ///   Required on voice_timers ("missing required key: timers"); "timers must be offense or
    ///   defense" for any other word; "unknown key: timers" on every other type. Serialized
    ///   always on voice_timers, never elsewhere.
    HudTimerSide timers = HudTimerSide::k_offense;
    /// \brief `when=` (any type): k_follow draws only while the HUD shows a followed agent.
    ///   Default k_always; serialized only as `when=follow`.
    HudShowWhen when = HudShowWhen::k_always;
    /// \brief `mirror=follow` (any type): mirrored left to right while the followed agent is on
    ///   team 2 (resolveFollowElement). Default false; serialized only when true.
    bool mirror_follow = false;
    /// \brief `team=follow` (`player_list` and `voice_timers` only): the followed agent's team
    ///   replaces `team` (which stays 0). Default false.
    bool team_follow = false;
};

/// \brief One line that failed to parse: its index into the 64-line array and a human-readable
///   reason naming the offending key/value.
struct HudParseError {
    std::size_t line_index = 0;
    std::string message;
};

/// \brief Parses one `key=value ...` HUD element line.
/// \detail Tokens are space-separated `key=value` pairs; a value containing a space must be
///   double-quoted (`text="two words"` keeps the space, `text=two words` fails to tokenize and
///   is an error). The first token must be `type=<type>`, `<type>` one of the words `panel`,
///   `bar`, `weapons`, `chat`, `fps`, `ping`, `debug_vectors`, `text`, `line`, `circle`,
///   `keymap`, `minimap`, `crosshair`, `score`, `compass`, `announce`, `eventlog`,
///   `player_list`, `timeline`, `transport`, `speed_dial`, `voice_menu`, `voice_timers`,
///   `queue`, `banner` and `match_strip` (one per HudElementType enumerator; anything else is
///   "unknown type: <word>"); `anchor=<ref>` is required on every line; `offset=<dx>,<dy>` is
///   optional and defaults to `0,0` (the element's pivot sits on its anchor's screen reference);
///   every other generic token
///   (`enabled`, `pivot`, `size`, `color`, `bg`, `fill`, `border`, `font`, `orientation`, `label`,
///   `box`, `keys`, `name`, `group`) is optional and defaults as documented on HudElement's
///   members. `name=` and `group=` are optional on every type; their value must be non-empty and
///   consist of letters, digits, `_` or `-` (error "name must be letters, digits, _ or -"), except
///   `group=` additionally allows `:` (a crosshair file's selector syntax, e.g.
///   `family:disc_launcher`; error "group must be letters, digits, _, - or :"). `file=` is required
///   for `crosshair` ("missing required key: file" otherwise), must be letters, digits, `_` or `-`
///   ("file must be letters, digits, _ or -"), and is the "unknown key: file" error on every other
///   type; `crosshair` never takes `size=` ("unknown key: size"). `size=` is additionally required
///   (not just optional) for `panel`, `bar`, `weapons`, `chat`, `voice_menu`, `voice_timers`,
///   `debug_vectors`, `keymap` and `minimap`; `bar` also requires `stat=`; `text` requires `text=`;
///   `line` requires `from=`, `to=` and `thickness=`; `circle` requires `radius=` and `border=`.
///   `stat=` maps its five words (`health`, `shield`, `energy`, `speed`, `arm`) onto HudBarStat;
///   any other word is the error "stat must be health, shield, energy, speed or arm". `minimap`
///   additionally accepts `range=<number > 0>` (error "range must be a number > 0", default
///   `k_minimap_default_range_m`), `terrain=0|1`, `shots=0|1` and `heading_up=0|1` (the `enabled`
///   0/1 rule; `heading_up` errors "heading_up must be 0 or 1"; terrain and shots default true,
///   heading_up false); any of these four on a line whose (possibly later-overridden) `type` is not
///   `minimap` is "unknown key: <key>". `keymap` additionally accepts `set=free|slice|auto`
///   (HudKeySet, default `free`), the same "unknown key" error on a non-`keymap` line, and "set
///   must be free, slice or auto" for any other value. `type=status_bars` is an "unknown type"
///   error (use a `panel` plus three `bar`s). A colour token is `#RRGGBB` or `#RRGGBBAA` (alpha
///   defaults to 255 when omitted); anything else -- wrong digit count, no `#`, an `offset`/`size`
///   that isn't exactly two comma-separated numbers, an unknown `anchor`/`pivot` reference, an
///   unknown `type`, an unknown key, a missing required key -- is an error naming the offending
///   token. Never throws: every failure returns a HudParseError instead. Pure.
/// \detail `score`, `compass` and `eventlog` require `size=`, like `panel`; `announce`, `banner`
///   and `match_strip` never take `size=` ("unknown key: size"), like `crosshair`.
///   `team_border=0|1` and `team_bg=0|1` (the `enabled` 0/1 rule; any other value is "team_border
///   must be 0 or 1" / "team_bg must be 0 or 1") are accepted on `panel`, `minimap`, `score`,
///   `compass`, `player_list`, `voice_menu` and `voice_timers`, and are "unknown key: team_border"
///   / "unknown key: team_bg" on every other type.
/// \detail `player_list`, `timeline`, `transport` and `speed_dial` require `size=` ("missing
///   required key: size"). `player_list` requires `team=<n>` or `team=follow` ("missing required
///   key: team"), `n` 1 to 3 decimal digits (leading zeros allowed, e.g. "02") whose value is in
///   0..k_hud_max_team (anything else, including a non-integer, a sign, more than 3 digits such as
///   "0004" or an out-of-range value, is "team must be 0..4"); `follow` sets `team_follow` and
///   leaves `team` 0. `voice_timers` accepts an optional `team=` with the same value rule; absent
///   is 0, the viewer's own side. `team=` on any other type is "unknown key: team".
/// \detail `when=always|follow` and `mirror=none|follow` are optional on every type (any other
///   value: "when must be always or follow" / "mirror must be none or follow"); absent is
///   `always` / `none`. When a line repeats `when=`, `mirror=` or `team=`, the last one wins.
/// \detail `voice_timers` requires `timers=offense|defense` ("missing required key: timers");
///   any other word is "timers must be offense or defense"; `timers=` on any other type is
///   "unknown key: timers".
/// \detail `extend=max_range` is valid on `line` only (sets `extend_max_range`). Any other value
///   is "extend must be max_range"; on another type it is "extend only applies to line". The value
///   check runs while the tokens are read and the type check after all of them, so `extend=foo` on
///   a non-line reports "extend must be max_range".
/// \detail `type=queue` requires `size` ("missing required key: size"); it accepts the generic
///   tokens and `bg`, `border`, `color`, `font`; any other key is the usual unknown-key error.
[[nodiscard]] std::variant<HudElement, HudParseError> parseHudElement(std::string_view line,
                                                                      std::size_t line_index);

/// \brief Serializes an element to the canonical single-line form parseHudElement accepts.
/// \detail Token order is fixed: `type`, `name` (only if non-empty), `group` (only if non-empty),
///   `enabled=0` (only if false), `when=follow` (only if k_follow), `mirror=follow` (only if
///   `mirror_follow`), `anchor`, `pivot` (only if different from `anchor`), `offset`,
///   `size` (whenever the type requires it, or width/height are both nonzero), `color`/`bg`/`fill`
///   (each only if different from its default), `file=` (emitted only for `crosshair`, right
///   after the generic tokens -- it is the type's only specific token), then every other
///   type-specific token in the order HudElement declares them, each omitted when it still equals
///   its HudElement default (so a value parseHudElement would already reconstruct without the
///   token is never spelled out), with one exception: a `minimap` line always carries all four of
///   its own tokens, `range=<range_m> terrain=<0|1> shots=<0|1> heading_up=<0|1>` in that order
///   and at that position (after `set=`'s slot, before `text=`'s), defaults included (at the
///   defaults: `range=2000 terrain=1 shots=1 heading_up=0`); no other type ever carries them.
///   `stat=` is emitted only for `bar`; `set=` is emitted whenever `keyset != HudKeySet::k_free`
///   (so `set=auto` round-trips the same as `set=slice`); `team_border=1` is emitted right after
///   `border=` only when true, then `team_bg=1` only when true; `team=<n>` is emitted right after
///   `size=` for `player_list` (always, 0 included; `team=follow` instead with `team_follow`);
///   `timers=<side>` is emitted right after `size=` for `voice_timers` (always) and never for any
///   other type, followed there by `team=<n>` only when `team != 0`, or `team=follow` with
///   `team_follow`; no other type ever carries `team=`.
///   Round-trip identity holds: parseHudElement(serializeHudElement(e)) == e for any `e` a real
///   parse could have produced.
[[nodiscard]] std::string serializeHudElement(HudElement const& e);

/// \brief The whole layout parsed from the 64 config lines, in line order, skipping empty
///   (whitespace-only) lines entirely -- they are neither an element nor an error.
struct HudLayout {
    std::vector<HudElement> elements;
    std::vector<HudParseError> errors;
};

/// \brief Parses every non-empty line of `lines` via parseHudElement, in order. A line that fails
///   to parse contributes its HudParseError (with `line_index` set to its position in `lines`) and
///   no element; a line that parses contributes its HudElement, in the same relative order the
///   lines appear in. Pure.
[[nodiscard]] HudLayout parseHudLayout(std::array<std::string, 64> const& lines);

/// \brief One element's resolved screen-space rectangle.
struct HudRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

/// \brief A point of the logical UI viewport (render/ui_scale.hpp), in logical px from its
///   top-left corner.
struct HudPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief The point the `crosshair` element centres its shapes and its hurt ring on:
///   `*anchor_override` when set, else the element's resolved anchor point `{rect.x, rect.y}`.
/// \detail `rect.w`/`rect.h` are ignored. Pure.
[[nodiscard]] HudPoint crosshairCentre(HudRect const& rect,
                                       std::optional<HudPoint> anchor_override);

/// \brief Whether `layout` holds at least one element with `type == HudElementType::k_crosshair`
///   and `enabled`. Pure.
[[nodiscard]] bool hasEnabledCrosshair(HudLayout const& layout);

/// \brief Whether `layout` holds at least one element with `enabled`. Pure.
/// \detail A layout whose every element is disabled, or that has no element (every line empty,
///   as `configs/no.hud.cfg`, or only parse errors), is false: the renderers then draw a clean
///   picture (no world-anchored marks, see HudState::layout).
[[nodiscard]] bool hasEnabledElement(HudLayout const& layout);

/// \brief Resolves `e`'s screen rect for a `viewport_w` x `viewport_h` window.
/// \detail The anchor point is `e.anchor`'s screen reference (a corner, an edge midpoint, or the
///   center) plus `e.offset_x`/`e.offset_y`. The element's own `e.pivot` point (same eight
///   references, but as a fraction of the element's own w/h) is placed exactly there, so the rect's
///   top-left is `anchor_point - pivot_fraction * size`. `size` is `e.width`/`e.height` when both
///   are positive; otherwise (including every one of `k_fps`, `k_ping`, `k_text`, `k_line`,
///   `k_circle`, `k_crosshair`, whose extent the grammar always derives from content) it is
///   `content_w`/`content_h`, letting the caller measure the actual text/line/circle before
///   placing it (a `k_crosshair` element's content is always 0x0, so its resolved rect's `x,y`
///   IS its anchor point). Never
///   clamps the result to the viewport -- an element positioned off-screen is the author's choice,
///   not an error.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] HudRect resolveHudRect(HudElement const& e, float viewport_w, float viewport_h,
                                     float content_w, float content_h);

/// \brief `e` as it draws for this frame's followed team, or nullopt when it does not draw.
/// \detail `followed_team`: the team of the agent the HUD shows in place of the local player, or
///   nullopt when it shows the local player or no agent; a value above k_hud_max_team is read as
///   nullopt. nullopt result when `e.when == k_follow` or `e.team_follow` and there is no followed
///   team. Otherwise a copy of `e` in which:
///   - with `e.team_follow`: `team = *followed_team`, `team_follow = false`;
///   - with `e.mirror_follow` and `*followed_team == 2`: `anchor` and `pivot` mirrored (k_top_left
///     <-> k_top_right, k_left <-> k_right, k_bottom_left <-> k_bottom_right; k_top, k_center,
///     k_bottom unchanged) and `offset_x`, `from_x`, `to_x` negated.
///   Every other member is copied unchanged (`when` and `mirror_follow` included; `enabled` is
///   not consulted). Pure.
[[nodiscard]] std::optional<HudElement> resolveFollowElement(
    HudElement const& e, std::optional<std::uint8_t> followed_team);

/// \brief The vertical centre (px from the top) of the followed-player name announcement
///   on a `viewport_w` x `viewport_h` viewport: midway between the crosshair (the viewport centre,
///   `viewport_h / 2`) and `b`, the bottom edge (`y + h`) of the first enabled `k_score` element of
///   `layout` resolved with `resolveHudRect(e, viewport_w, viewport_h, 0, 0)`. Disabled score
///   elements are skipped; `b = 0` (the top edge) when `layout` has no enabled score element, so
///   the result is then `viewport_h / 4`. Result `(viewport_h / 2 + b) / 2`. Pure.
/// \pre `viewport_w > 0 && viewport_h > 0`.
[[nodiscard]] float followAnnouncementCentreY(HudLayout const& layout, float viewport_w,
                                              float viewport_h);

/// \brief Horizontal padding, logical px, between the event log's plate edge and its widest line.
inline constexpr float k_event_log_plate_pad_x_px = 6.0f;
/// \brief Vertical gap, logical px, added to `font_px` per event-log line (half above, half below
///   the text).
inline constexpr float k_event_log_line_gap_px = 6.0f;

/// \brief The event log's backing plate inside its element rect `rect` for lines of the given
///   rendered widths at `font_px`.
/// \detail No lines: `{rect.x + rect.w, rect.y, 0, 0}`. Otherwise, with n lines and widest line
///   W: `w = min(rect.w, W + 2 * k_event_log_plate_pad_x_px)`, `h = min(rect.h, n * (font_px +
///   k_event_log_line_gap_px))`, `x = rect.x + rect.w - w` (right edges flush), `y = rect.y`.
///   The plate never leaves `rect`. Pure.
/// \pre font_px > 0; every width >= 0.
[[nodiscard]] HudRect eventLogPlateRect(HudRect const& rect, std::span<float const> line_widths,
                                        float font_px);

/// \brief A HUD layout re-fitted to a viewport, plus what could not be fitted.
struct HudFit {
    std::array<std::string, 64> lines;  ///< the input lines with only fitted elements rewritten
    /// \brief One "<name>: no room at <w>x<h>" per rule that left an element's length unchanged:
    ///   at most one per element, except `eventlog`, which can get two (height rule and
    ///   centre-column width rule).
    std::vector<std::string> warnings;
};

/// \brief Re-sizes and re-places the named elements of a player HUD layout so they fill the free
///   space of a `viewport_w` x `viewport_h` screen without overlapping their neighbours.
/// \detail `viewport_w`/`viewport_h` are the logical viewport (render/ui_scale.hpp's uiViewport
///   of the screen). Every non-empty line is parsed with parseHudElement; only enabled elements
///   that parse take part, and rects are `resolveHudRect(e, viewport_w, viewport_h, 0, 0)`. An
///   element "named N" is the first enabled element (in line order) whose `name` is N. "Group X" is
///   every enabled element whose `group` is X. The anchor point of an element is its anchor's
///   screen reference plus its offset (the point resolveHudRect places its pivot on). g = 16 px. In
///   every edge computation below (L, R, T, B), an enabled `panel` that shares a non-empty `group`
///   with an enabled `weapons` element counts with height `max(h, k_hud_weapons_max_rows *
///   k_hud_row_pitch_px + 2 * k_hud_row_backdrop_margin_px)`, its bottom edge fixed (the height
///   weaponsBackdropRect gives a weapons backdrop for the heavy's six rows).
///   - `compass`: width = 2*min(cx - L, R - cx) - 2g, where cx is its anchor point's x, L the max
///     right edge (x + w) of group `status` (0 if the group is empty) and R the min left edge of
///     group `weapons` (viewport_w if empty). Height unchanged.
///   - `speed_l` and `speed_r` (each one that is present) both get height = 2*min(cy - T, B - cy)
///     - 2g - 2c, c = k_hud_row_caption_font_px + k_hud_row_caption_gap_px when the lead bar's
///     `label` is true, else 0 (its name caption above and unit caption below; the lead bar is
///     `speed_l`, else `speed_r`), where cy is `speed_l`'s anchor point y (`speed_r`'s if `speed_l`
///     is absent), T the bottom edge (y + h) of `minimap` (0 if absent) and B the min top edge of
///     groups `status` and `weapons` together and of the first enabled `voice_menu` element (by
///     type, in line order) when its rect overlaps the bar's input rect horizontally (`speed_l`'s,
///     else `speed_r`'s; touching edges do not overlap), viewport_h if none of these exists. Width
///     unchanged. The voice menu itself is never changed.
///   - `chat`: offset_x moves so its rect's left edge = the fitted `speed_l` rect's right edge + g
///     (only when `speed_l` is present). Height unchanged.
///   - `eventlog`: only when `speed_r` is present, the event log's pivot is `top-left`, `top`
///     or `top-right`, and its rect's right edge is greater than the fitted `speed_r` rect's
///     left edge - g (it stands above the bar's column): its height becomes the fitted
///     `speed_r` rect's top edge - c_r - g - its own rect's top edge, c_r the same caption band
///     for `speed_r`'s `label`. A height this would make below
///     32 leaves the height unchanged and appends "eventlog: no room at <w>x<h>". Its offset
///     never changes.
///   - Centre column: with an enabled element named `score` (rect S), after chat's move its
///     width becomes `min(w, S.x - g - chat.x)`, and the event log's width becomes
///     `min(w, eventlog.x + eventlog.w - (S.x + S.w + g))`, its offset and pivot unchanged (with a
///     right-edge pivot that keeps its right edge). A width
///     this step would make below 32 leaves that width unchanged and appends "<name>: no room
///     at <w>x<h>". Without `score` neither width changes.
///   Anything a rule names but the layout lacks or has disabled is skipped silently. Compass and
///   bar lengths are computed from the input layout. A computed length below 32 px leaves that
///   element unchanged (for the bars: both bars) and appends "<name>: no room at <w>x<h>" (w, h
///   the viewport rounded to integers), one per rule that left a length unchanged: at most one per
///   element, except the event log, which can get two (its height rule and the centre-column width
///   rule). Chat is then placed against the unchanged `speed_l` bar, and the event log's height
///   rule uses the unchanged `speed_r` bar. An element whose fitted values equal its input
///   values keeps its input line; a changed one is rewritten as `serializeHudElement` of the
///   changed element at its own line index. Every other line, including empty and unparsable
///   ones, is returned byte for byte. Idempotent: fitting the result again at the same viewport
///   returns the same lines. Pure.
///   Guarantee, for the hud_element lines of the shipped file configs/default.hud.cfg (and so for
///   defaultHudLines()): for that layout (status/weapons groups, minimap,
///   `speed_l`/`speed_r`, chat, eventlog in the top-right corner, keys above the compass, the voice
///   menu at the left edge), fitted
///   at any viewport of at least 1280x720 (any aspect), and also unfitted at any such viewport, no
///   two enabled sized elements that share no group intersect, with every weapons backdrop panel
///   taken at the height of the edge rule above.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] HudFit fitHudLines(std::array<std::string, 64> const& lines, float viewport_w,
                                 float viewport_h);

/// \brief Whether `group` is a crosshair selector: exactly `default`, or `kind:<t>` with `t` a
///   weapon::name, `family:<t>` with `t` the `weapon::describe(w).family` of some
///   weapon::WeaponType `w` other than k_none, or `weapon:<t>` with `t` a weapon::name other than
///   "none". Case-sensitive, no whitespace tolerance; "" is false. Pure.
[[nodiscard]] bool isCrosshairSelector(std::string_view group);

/// \brief The selector groups that may draw for `weapon`, most specific first:
///   `weapon:<weapon::name>`, `family:<weapon::describe(t).family>`, `kind:<weapon::name of
///   weapon::projectile(w)>` (this one only when `weapon::describe(w).firing.pellets > 0`; a
///   `k_launcher_grenade` weapon -- thumper, grenade launcher s/m/l -- adds `kind:grenade` right
///   after it, so the grenade group draws for the launchers too), then `default`, except for a
///   melee-category weapon (`weapon::isMeleeWeapon`): its list is exactly {`weapon:<name>`,
///   `family:<family>`}, without `default`, so it draws nothing unless the set carries one of
///   those groups. For `std::nullopt` (no body) or `weapon::WeaponType::k_none` the list is just
///   {"default"}. Pure.
[[nodiscard]] std::vector<std::string> crosshairCandidates(
    std::optional<weapon::WeaponType> weapon);

/// \brief One parsed crosshair file: every element that parsed, in file order (each with
///   `type` in {k_line, k_circle, k_text}, `anchor == pivot == k_center`, and `group` a crosshair
///   selector), plus one error per line that did not.
struct CrosshairSet {
    std::vector<HudElement> elements;
    std::vector<HudParseError> errors;
};

/// \brief Parses the text of a `configs/<name>.crosshair.cfg`.
/// \detail Lines are split on `\n` (a trailing `\r` is stripped); a line that is empty or
///   whitespace-only, or whose first non-space character is `#`, is skipped and contributes
///   neither an element nor an error. Every other line goes through parseHudElement with
///   `line_index` = its 0-based line number in `text` (skipped lines count, so `line_index + 1`
///   is the editor's line number), then is rejected with its own HudParseError when: its type is
///   not line/circle/text ("crosshair lines must be type line, circle or text"); its anchor or
///   pivot is not center ("crosshair lines must use anchor=center"); `group` is empty ("missing
///   required key: group") or not a selector ("group must be default, kind:<projectile>,
///   family:<weapon family> or weapon:<weapon>"). A rejected line never contributes an element.
///   `when=` and `mirror=` parse as on any HUD line (a bad value is parseHudElement's error) but
///   are ignored here: no crosshair element is resolved for a followed team, so such a line draws
///   as if the keys were absent.
///   `text` == "" yields an empty set with no errors. Never throws. Pure.
[[nodiscard]] CrosshairSet parseCrosshairFile(std::string_view text);

/// \brief The group `drawHudLayout` draws for `weapon`: the first entry of
///   crosshairCandidates(weapon) that at least one ENABLED element of `set` carries as its
///   `group`; "" when none does (nothing draws). Disabled elements never satisfy a candidate.
///   Pure.
[[nodiscard]] std::string resolveCrosshairGroup(CrosshairSet const& set,
                                                std::optional<weapon::WeaponType> weapon);

/// \brief The lines the shipped `configs/default.crosshair.cfg` carries (a default crosshair per
///   projectile family). Every `line` is `anchor=center offset=0,0 color=#EBEBEBDC`, thickness 1.5
///   unless stated; coordinates are px, +y down. In this order:
///   - `group=default`: the four arms `left`/`right`/`top`/`bottom` from ±3 to ±11 px.
///   - `group=kind:disc`: the four L-brackets of a 24x14 px horizontal box, for sx, sy in {-1, +1}:
///     `disc_<corner>_h` (sx·12, sy·7) -> (sx·7, sy·7) and `disc_<corner>_v` (sx·12, sy·7) ->
///     (sx·12, sy·2); corners `top_left`, `top_right`, `bottom_left`, `bottom_right` in that
///     order, `_h` before `_v`.
///   - `group=family:shuriken_launcher`: the eight disc lines renamed `shuriken_<corner>_h/_v`,
///     plus `shuriken_dot` from -1.5,-0.5 to 0.5,-0.5, thickness 2 (after ImGui AddLine's +0.5 px
///     offset, a solid 2x2 px block on the aim point).
///   - `group=kind:bolt` (the imploder lands here): the four L-brackets of a 14x24 px vertical
///     box: `bolt_<corner>_h` (sx·7, sy·12) -> (sx·2, sy·12) and `bolt_<corner>_v` (sx·7, sy·12)
///     -> (sx·7, sy·7) -- the disc group with x and y swapped.
///   - `group=family:impaler`: the eight bolt lines renamed `impaler_<corner>_h/_v`, plus
///     `impaler_center` 0,-5 -> 0,5.
///   - `group=kind:grenade`: `grenade_shaft` 0,-4 -> 0,28 (`extend=max_range`) and
///     `grenade_tick_1..5` at y = 4, 10, 16, 22, 28 with half-widths 4, 4, 3, 3, 2 (from -hw,y to
///     hw,y).
///   - `group=kind:mortar` (the mortar shell projectile's name): `mortar_shaft` 0,-6 -> 0,46
///     (`extend=max_range`) and `mortar_tick_1..6` at y = 6, 14, 22, 30, 38, 46 with half-widths
///     7, 6, 6, 5, 5, 4, all thickness 2.
///   - `group=weapon:railgun` ("a dot and empty circle around it"): two circles, `rail_ring`
///     (radius 11 px, `border=1.5`) and `rail_dot` (radius 1 px, `border=2`, a solid ~4 px dot).
///     Groups never combine (resolveCrosshairGroup draws one), hence the duplicated bracket lines.
///     Each line is already in serializeHudElement's canonical form. Parses through
///     parseCrosshairFile (joined by "\n") with zero errors. Pure.
[[nodiscard]] std::vector<std::string> defaultCrosshairLines();

/// \brief The 64 lines of the compiled-in default HUD: exactly the `hud_element_1..64` values of
///   the shipped configs/default.hud.cfg, in the same order, each in serializeHudElement's
///   canonical form; lines without an element are empty. Parses with zero errors.
/// \detail It is that file's layout, so fitHudLines' no-overlap guarantee for the shipped file
///   holds for these lines too. GameConfig's hud_element defaults are the same text.
[[nodiscard]] std::array<std::string, 64> defaultHudLines();

/// \brief A weapons backdrop panel's rect for `row_count` drawn rows: `rect` with its bottom
///   edge, x and width kept and its height set to `row_count * k_hud_row_pitch_px + 2 *
///   k_hud_row_backdrop_margin_px` (render/hud_row_geometry.hpp).
/// \detail The height may be smaller or larger than `rect.h`. `row_count == 0` gives height 0
///   at the bottom edge: `{rect.x, rect.y + rect.h, rect.w, 0}`. Pure.
/// \pre row_count <= k_hud_weapons_max_rows.
[[nodiscard]] HudRect weaponsBackdropRect(HudRect const& rect, std::size_t row_count);

/// \brief The shipped voice-menu element line, the same as configs/default.hud.cfg's.
inline constexpr std::string_view k_default_voice_menu_line =
    "type=voice_menu name=voice_menu anchor=bottom-left offset=8,-136 size=408,124 "
    "bg=#00000070 border=1 team_border=1 team_bg=1";

/// \brief The element the voice menu draws in: the first enabled k_voice_menu element of
///   `layout`; else its first k_voice_menu element (disabled); else the parse of
///   k_default_voice_menu_line. Pure.
[[nodiscard]] HudElement voiceMenuElement(HudLayout const& layout);

}  // namespace unbound::render
