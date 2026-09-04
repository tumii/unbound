#include "src/unbound/render/skybox_renderer.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

constexpr std::uint32_t k_k_n = 4;

// An NxN RGBA8 face whose R/G channels carry its own (row, col) so a
// permutation can be read back exactly; B/A are constants, to also pin that
// every channel (not just the indexed ones) survives the re-index.
std::vector<std::uint8_t> buildIndexedFace(std::uint32_t n) {
    std::vector<std::uint8_t> src(static_cast<std::size_t>(n) * n * 4);
    for (std::uint32_t row = 0; row < n; ++row) {
        for (std::uint32_t col = 0; col < n; ++col) {
            std::size_t const p = (static_cast<std::size_t>(row) * n + col) * 4;
            src[p + 0] = static_cast<std::uint8_t>(row);
            src[p + 1] = static_cast<std::uint8_t>(col);
            src[p + 2] = 7;
            src[p + 3] = 255;
        }
    }
    return src;
}

std::uint8_t at(std::vector<std::uint8_t> const& buf, std::uint32_t n, std::uint32_t row,
                std::uint32_t col, int channel) {
    return buf[(static_cast<std::size_t>(row) * n + col) * 4 + static_cast<std::size_t>(channel)];
}

// Checks buildFaceUploadBuffer(face_index) against dst(r, c) = src(map(r, c)),
// per skybox_renderer.hpp's documented per-face permutation table.
void expectPermutation(int face_index,
                       std::pair<std::uint32_t, std::uint32_t> (*map)(std::uint32_t,
                                                                      std::uint32_t)) {
    std::vector<std::uint8_t> const src = buildIndexedFace(k_k_n);
    std::vector<std::uint8_t> const dst = buildFaceUploadBuffer(src, k_k_n, face_index);
    ASSERT_EQ(dst.size(), src.size());
    for (std::uint32_t r = 0; r < k_k_n; ++r) {
        for (std::uint32_t c = 0; c < k_k_n; ++c) {
            auto const [sr, sc] = map(r, c);
            EXPECT_EQ(at(dst, k_k_n, r, c, 0), static_cast<std::uint8_t>(sr))
                << "face " << face_index << " (" << r << "," << c << ")";
            EXPECT_EQ(at(dst, k_k_n, r, c, 1), static_cast<std::uint8_t>(sc))
                << "face " << face_index << " (" << r << "," << c << ")";
            EXPECT_EQ(at(dst, k_k_n, r, c, 2), 7);
            EXPECT_EQ(at(dst, k_k_n, r, c, 3), 255);
        }
    }
}

// Face order is Skybox's own: +X,-X,+Y,-Y,+Z,-Z (indices 0..5).

TEST(SkyboxRendererTest, PlusXIsTranspose) {
    expectPermutation(0, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{c, r};
    });
}

TEST(SkyboxRendererTest, MinusXIsAntiTranspose) {
    expectPermutation(1, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{k_k_n - 1 - c, k_k_n - 1 - r};
    });
}

TEST(SkyboxRendererTest, PlusYIsHorizontalMirror) {
    expectPermutation(2, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{r, k_k_n - 1 - c};
    });
}

TEST(SkyboxRendererTest, MinusYIsVerticalMirror) {
    expectPermutation(3, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{k_k_n - 1 - r, c};
    });
}

TEST(SkyboxRendererTest, PlusZIsVerticalMirror) {
    expectPermutation(4, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{k_k_n - 1 - r, c};
    });
}

TEST(SkyboxRendererTest, MinusZIsHorizontalMirror) {
    expectPermutation(5, [](std::uint32_t r, std::uint32_t c) {
        return std::pair<std::uint32_t, std::uint32_t>{r, k_k_n - 1 - c};
    });
}

TEST(SkyboxRendererTest, OutputSizeMatchesInputForEveryFace) {
    std::vector<std::uint8_t> const src = buildIndexedFace(k_k_n);
    for (int face = 0; face < 6; ++face) {
        EXPECT_EQ(buildFaceUploadBuffer(src, k_k_n, face).size(), src.size());
    }
}

// The header's own claim: "identity is never it" -- every face's permutation
// actually moves at least one pixel (this buffer has no fixed points under
// any of the six documented permutations at N = 4).
TEST(SkyboxRendererTest, NoFacePermutationIsIdentity) {
    std::vector<std::uint8_t> const src = buildIndexedFace(k_k_n);
    for (int face = 0; face < 6; ++face) {
        EXPECT_NE(buildFaceUploadBuffer(src, k_k_n, face), src) << "face " << face;
    }
}

}  // namespace
}  // namespace unbound::render3d
