/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/sign_mesh.hpp"

#include <cstddef>

#include "src/unbound/render/segment_font.hpp"

namespace unbound::render {

std::vector<SignStroke> signStrokes(std::span<std::string const> lines, double height_mm) {
    std::vector<SignStroke> out;
    if (lines.empty()) return out;
    double const h = height_mm;
    double const cell_w = k_sign_glyph_aspect * h;
    double const advance = k_sign_advance_ratio * h;
    double const pitch = k_sign_line_pitch_ratio * h;
    double const width = k_sign_stroke_ratio * h;
    double const block_h = static_cast<double>(lines.size() - 1) * pitch + h;
    double const top_baseline = block_h / 2.0 - h;
    for (std::size_t row = 0; row < lines.size(); ++row) {
        std::string const& line = lines[row];
        if (line.empty()) continue;
        double const baseline = top_baseline - static_cast<double>(row) * pitch;
        double const line_w = static_cast<double>(line.size() - 1) * advance + cell_w;
        double const left = -line_w / 2.0;
        for (std::size_t col = 0; col < line.size(); ++col) {
            double const cell_left = left + static_cast<double>(col) * advance;
            for (GlyphStroke const& g : glyphStrokes(line[col])) {
                out.push_back(SignStroke{.u0 = cell_left + g.x0 * cell_w,
                                         .v0 = baseline + g.y0 * h,
                                         .u1 = cell_left + g.x1 * cell_w,
                                         .v1 = baseline + g.y1 * h,
                                         .width = width});
            }
        }
    }
    return out;
}

}  // namespace unbound::render
