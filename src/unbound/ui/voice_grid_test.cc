/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/voice_grid.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

// voiceGridIndex: the canonical grid letter -> grid position, the inverse of k_voice_grid_letters.
namespace unbound::ui {
namespace {

TEST(VoiceGridIndexTest, EachCanonicalLetterGivesItsOwnIndex) {
    for (std::size_t i = 0; i < k_voice_grid_size; ++i) {
        EXPECT_EQ(voiceGridIndex(k_voice_grid_letters[i]), std::optional<std::size_t>{i})
            << k_voice_grid_letters[i];
    }
}

TEST(VoiceGridIndexTest, CharsOutsideTheGridHaveNoIndex) {
    for (char const c : {'0', '9', 'Y', 'N', 'H', 'q', '\0'}) {
        EXPECT_FALSE(voiceGridIndex(c).has_value()) << static_cast<int>(c);
    }
}

TEST(VoiceGridIndexTest, IsUsableAtCompileTime) {
    static_assert(voiceGridIndex(k_voice_grid_letters[k_voice_grid_columns]) ==
                  std::optional<std::size_t>{k_voice_grid_columns});
    SUCCEED();
}

TEST(VoiceGridTest, GridIsThreeRowsOfColumns) {
    EXPECT_EQ(k_voice_grid_size, 3 * k_voice_grid_columns);
}

}  // namespace
}  // namespace unbound::ui
