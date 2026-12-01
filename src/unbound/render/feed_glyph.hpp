/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// The drawn symbols a feed line (the event log) can carry in place of text, and the width each
// takes in a line. A dependency-free leaf so render:api (HudTextSegment), ui:event_log
// (TextSegment) and render:hud (drawing) share one vocabulary.
namespace unbound::render {

/// \brief A drawn symbol a feed line segment can be instead of text.
enum class FeedGlyph : std::uint8_t {
    k_none,         ///< a text segment
    k_arrow_shaft,  ///< the arrow's tail, left of a kill line's weapon tag
    k_arrow_head,   ///< the arrow's line and head, right of the tag
    k_skull,        ///< a skull, the end cell of a kill line
    k_flag,         ///< a flag, the end cell of a flag line
    k_blank,        ///< an empty cell as wide as k_skull and k_flag
};

/// \brief The width, in px, a glyph segment takes in a line drawn at `font_px`: 0 for k_none,
///   `font_px` for k_arrow_shaft and k_arrow_head, `1.25 * font_px` for k_skull, k_flag and
///   k_blank (a quarter font of lead, then the symbol). Pure.
/// \pre font_px > 0.
[[nodiscard]] constexpr float feedGlyphWidth(FeedGlyph glyph, float font_px) {
    switch (glyph) {
        case FeedGlyph::k_none:
            return 0.0f;
        case FeedGlyph::k_arrow_shaft:
        case FeedGlyph::k_arrow_head:
            return font_px;
        case FeedGlyph::k_skull:
        case FeedGlyph::k_flag:
        case FeedGlyph::k_blank:
            return 1.25f * font_px;
    }
    return 0.0f;
}

}  // namespace unbound::render
