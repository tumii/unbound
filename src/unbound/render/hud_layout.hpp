#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The HUD-as-data grammar: one line of `key=value` tokens per HUD element
// (anchor, pivot, offset, size, colours, per-type options), a pure parser/
// serializer round-tripping the same text a hand edit, the in-game HUD tab
// and the browser panel all write, and the anchor+pivot+offset -> screen-rect
// resolver both render backends draw from. No ImGui, no SDL: this is the
// renderer-agnostic *shape* of a HUD, consumed by render:api's HudState and
// by app (parsing/serializing raw config lines) alike -- it lives in `render`
// rather than `app` because render:api (where HudState lives) may not depend
// on `app` (see docs/MAP.md's dependency direction).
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
    k_minimap,  ///< top-down overview of the live world (render/hud.cpp's drawMinimapElement)
};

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

    friend bool operator==(HudColor const&, HudColor const&) = default;
};

/// \brief One parsed HUD element line: every token the grammar accepts. Type-specific tokens a
///   given `type` does not use are left at their default. `width`/`height` of 0 means "no `size=`
///   token was given" -- resolveHudRect falls back to the caller's content size for the five types
///   that draw content-sized (fps, ping, text, line, circle); every other type requires `size=` at
///   parse time (parseHudElement errors if it is missing).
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
    bool horizontal = true;
    bool label = true;
    bool box = true;
    bool keys = true;
    /// \brief `keymap` only: which cap layout to draw (default k_free).
    HudKeySet keyset = HudKeySet::k_free;
    /// \brief `minimap` only: metres of world shown across the element's WIDTH, centred on the
    ///   viewer; 0 (default) = the whole map letterboxed into the element.
    float range_m = 0.0f;
    /// \brief `minimap` only: draw the height-shaded terrain under the symbols (default true).
    bool terrain = true;
    /// \brief `minimap` only: draw projectiles and explosions (default true).
    bool shots = true;
    std::string text;
    /// `bar`'s reading; meaningless for every other type (left at k_health).
    HudBarStat stat = HudBarStat::k_health;
    /// \brief Optional label the browser preview shows instead of the type; empty = none. Only
    ///   `[A-Za-z0-9_-]` characters (parseHudElement rejects anything else). Never drawn in game.
    std::string name;
    /// \brief Optional group tag; the browser preview drags every element sharing a non-empty
    ///   tag together. Same character rule as `name`. Never drawn in game.
    std::string group;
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
///   is an error). The first token must be `type=<type>`; `anchor=<ref>` and `offset=<dx>,<dy>`
///   are required on every line; every other generic token (`enabled`, `pivot`, `size`, `color`,
///   `bg`, `border`, `font`, `orientation`, `label`, `box`, `keys`, `name`, `group`) is optional
///   and defaults as documented on HudElement's members. `name=` and `group=` are optional on
///   every type; their value must be non-empty and consist of letters, digits, `_` or `-` only
///   (error "name must be letters, digits, _ or -" / same for group). `size=` is additionally
///   required (not just optional) for `panel`, `bar`, `weapons`, `chat`, `debug_vectors`,
///   `keymap` and `minimap`; `bar` also requires `stat=`; `text` requires `text=`; `line` requires
///   `from=`, `to=` and `thickness=`; `circle` requires `radius=` and `border=`. `stat=` maps its
///   five words (`health`, `shield`, `energy`, `speed`, `arm`) onto HudBarStat; any other word is
///   the error "stat must be health, shield, energy, speed or arm". `minimap` additionally
///   accepts `range=<number >= 0>` (error "range must be a number >= 0" otherwise, default 0),
///   `terrain=0|1` and `shots=0|1` (the same 0/1 rule as `enabled`, defaulting to true); any of
///   these three keys given to a line whose (possibly later-overridden) `type` is not `minimap`
///   is the same "unknown key" error as any other unrecognised key. `keymap` additionally accepts
///   `set=free|slice|auto` (HudKeySet, default `free`), the same "unknown key" error on a
///   non-`keymap` line, and "set must be free, slice or auto" for any other value.
///   `type=status_bars` is an "unknown type" error (the type was removed; a `panel` plus three
///   `bar`s replaces it). A colour token is `#RRGGBB` or `#RRGGBBAA` (alpha defaults to 255 when
///   omitted); anything else -- wrong digit count, no `#`, an `offset`/`size` that isn't exactly
///   two comma-separated numbers, an unknown `anchor`/`pivot` reference, an unknown `type`, an
///   unknown key, a missing required key
///   -- is an error naming the offending token. Never throws: every failure returns a
///   HudParseError instead. Pure.
[[nodiscard]] std::variant<HudElement, HudParseError> parseHudElement(std::string_view line,
                                                                      std::size_t line_index);

/// \brief Serializes an element to the canonical single-line form parseHudElement accepts.
/// \detail Token order is fixed: `type`, `name` (only if non-empty), `group` (only if non-empty),
///   `enabled=0` (only if false), `anchor`, `pivot` (only if different from `anchor`), `offset`,
///   `size` (whenever the type requires it, or width/height are both nonzero), `color`/`bg`/`fill`
///   (each only if different from its default), then every type-specific token in the order
///   HudElement declares them, each omitted when it still equals its HudElement default (so a
///   value parseHudElement would already reconstruct without the token is never spelled out);
///   `stat=` is emitted only for `bar`; `range=` is emitted only when non-zero, `terrain=0`/
///   `shots=0` only when false (both default true, so a `minimap` line with the defaults emits
///   neither); `set=` is emitted whenever `keyset != HudKeySet::k_free` (so `set=auto` round-trips
///   the same as `set=slice`). Round-trip identity holds: parseHudElement(serializeHudElement(e))
///   == e for any `e` a real parse could have produced.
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

/// \brief Resolves `e`'s screen rect for a `viewport_w` x `viewport_h` window.
/// \detail The anchor point is `e.anchor`'s screen reference (a corner, an edge midpoint, or the
///   center) plus `e.offset_x`/`e.offset_y`. The element's own `e.pivot` point (same eight
///   references, but as a fraction of the element's own w/h) is placed exactly there, so the rect's
///   top-left is `anchor_point - pivot_fraction * size`. `size` is `e.width`/`e.height` when both
///   are positive; otherwise (including every one of `k_fps`, `k_ping`, `k_text`, `k_line`,
///   `k_circle`, whose extent the grammar always derives from content) it is `content_w`/
///   `content_h`, letting the caller measure the actual text/line/circle before placing it. Never
///   clamps the result to the viewport -- an element positioned off-screen is the author's choice,
///   not an error.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] HudRect resolveHudRect(HudElement const& e, float viewport_w, float viewport_h,
                                     float content_w, float content_h);

/// \brief The 64 lines `default.hud.cfg` seeds from: 17 elements -- ping/fps top-right; a
///   `status` group of one panel and shield/health/energy bars bottom-left, each bar sized and
///   pitched exactly like a weapons row's own bar (render/hud_row_geometry.hpp); a vertical speed
///   bar right-centre (`anchor=right offset=-16,0`), leaving room for its own unit caption below
///   it; a `weapons` group of one backdrop panel and the `weapons` element bottom-right; chat
///   top-left, below the minimap; a `crosshair` group of four center lines; a disabled
///   `debug_vectors` top-right below fps/ping; an enabled 180x180 `minimap` top-left; and a
///   `keymap` named `keys` bottom-right (`set=auto`), 16px left of the weapons box -- every one
///   carrying a `name=`; lines 18..64 empty. Parses with zero errors.
[[nodiscard]] std::array<std::string, 64> defaultHudLines();

}  // namespace unbound::render
