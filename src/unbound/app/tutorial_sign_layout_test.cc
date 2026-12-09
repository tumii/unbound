/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_tutorial.map.ubd's booth name tags laid out as the 3D view lays them out
// (game/sign_text.hpp's signLines, render/sign_mesh.hpp's signStrokes): no two tags' drawn text
// blocks come within 1.5 m of their row neighbours' seen from the south, the side they face.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "src/unbound/render/sign_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/sign_content.hpp"
#include "unbound/game/sign_text.hpp"

namespace unbound {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.map.ubd");
    return k_map;
}

/// \brief A name tag's drawn text block in the world x/z plane, mm.
struct TagBlock {
    std::string text;
    double min_x, max_x, min_z, max_z, y;
};

TagBlock blockOf(MapSign const& s) {
    std::vector<std::string> const lines = signLines(s.content);
    std::vector<render::SignStroke> const strokes = render::signStrokes(lines, s.height_mm);
    double half_u = 0.0;
    double half_v = 0.0;
    for (render::SignStroke const& st : strokes) {
        half_u =
            std::max({half_u, std::abs(st.u0) + st.width / 2.0, std::abs(st.u1) + st.width / 2.0});
        half_v =
            std::max({half_v, std::abs(st.v0) + st.width / 2.0, std::abs(st.v1) + st.width / 2.0});
    }
    std::string text;
    for (std::string const& l : lines) text += l + "|";
    return TagBlock{text,  s.x_mm - half_u, s.x_mm + half_u, s.z_mm - half_v, s.z_mm + half_v,
                    s.y_mm};
}

TEST(TutorialSignLayoutTest, EveryBoothNameTagClearsItsRowNeighboursSeenFromTheSouth) {
    std::vector<TagBlock> tags;
    for (MapSign const& s : tutorialMap().signs) {
        if (s.content.source == SignSource::k_weapon_name ||
            s.content.source == SignSource::k_suit_name) {
            tags.push_back(blockOf(s));
        }
    }
    ASSERT_FALSE(tags.empty());
    for (std::size_t i = 0; i < tags.size(); ++i) {
        for (std::size_t j = i + 1; j < tags.size(); ++j) {
            TagBlock const& a = tags[i];
            TagBlock const& b = tags[j];
            // Neighbours in one row only: tags in rows at different depths separate in a
            // perspective view from in front, which an orthographic x/z test would not show.
            if (std::abs(a.y - b.y) > 1000.0) continue;
            // A clear horizontal gap keeps each name over its own pad instead of running into the
            // next one.
            constexpr double k_min_gap_mm = 1500.0;
            bool const overlap = a.min_x < b.max_x + k_min_gap_mm &&
                                 b.min_x < a.max_x + k_min_gap_mm && a.min_z < b.max_z &&
                                 b.min_z < a.max_z;
            EXPECT_FALSE(overlap) << a.text << " x[" << a.min_x << ", " << a.max_x << "] z["
                                  << a.min_z << ", " << a.max_z << "] y " << a.y << " / " << b.text
                                  << " x[" << b.min_x << ", " << b.max_x << "] z[" << b.min_z
                                  << ", " << b.max_z << "] y " << b.y;
        }
    }
}

}  // namespace
}  // namespace unbound
