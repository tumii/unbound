/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Pure glow math: the emissive value each glowing draw passes to EntityRenderer, the bloom strength
// of the `glow_percent` setting, and the bloom chain's level sizes. No SDL, no GPU;
// render/bloom_renderer.cpp and the 3D call sites consume it.
#include <vector>

#include "src/unbound/render/glow_tuning.hpp"

namespace unbound::render {

/// \brief The emissive peak of `level`: the brightest channel's emissive amount of a draw at its
///   nominal alpha, over black.
/// \detail `k_none` returns 0. `k_faint`, `k_bright` and `k_flash` return `k_glow_peak_faint`,
///   `k_glow_peak_bright` and `k_glow_peak_flash`. These are strictly increasing in that order, and
///   every level other than `k_none` has a peak strictly greater than `k_bloom_threshold` (it
///   blooms).
[[nodiscard]] float glowPeak(GlowLevel level);

/// \brief The per-draw `glow` value (EntityRenderer's trailing parameter) that gives a draw of
///   nominal alpha `nominal_alpha` the emissive peak of `level`: `glowPeak(level) / nominal_alpha`,
///   so `nominal_alpha * glowForAlpha(level, nominal_alpha) == glowPeak(level)`.
/// \detail Total over its inputs. `k_none` returns 0 for every alpha. `nominal_alpha <= 0` (or
///   NaN) returns 0 (such a draw is invisible). `nominal_alpha > 1` is treated as 1, so it returns
///   `glowPeak(level)`. The result is capped at the largest finite float, so every positive alpha
///   (subnormals included) returns a finite value; the product identity above holds for every
///   alpha whose quotient does not reach that cap. For fixed
///   `level != k_none` the result is non-increasing in `nominal_alpha` over (0, 1].
/// \todo ISSUE 26-09-29-02 Fix add-glow look issues at high glow levels
[[nodiscard]] float glowForAlpha(GlowLevel level, float nominal_alpha);

/// \brief The bloom strength multiplier for a `glow_percent` setting: `percent / 100`, with
///   `percent` clamped to [0, k_glow_percent_max] first.
/// \detail 0 means "no glow" (the renderer skips the bloom passes). 100 returns 1, the maximum
///   returns `k_glow_percent_max / 100`. Negative inputs return 0; inputs above the maximum return
///   the maximum's value. Non-decreasing in `percent`.
[[nodiscard]] float glowStrength(int glow_percent);

/// \brief One level of the bloom chain, in pixels.
struct BloomMipSize {
    int width = 0;
    int height = 0;
    friend bool operator==(BloomMipSize const&, BloomMipSize const&) = default;
};

/// \brief The bloom chain's level sizes for a `width` x `height` scene target, largest first.
/// \detail Level 0 is a quarter of the target: `(ceil(ceil(width / 2) / 2),
///   ceil(ceil(height / 2) / 2))`. Each next level is the ceil-half of the previous one in both
///   dimensions. A level is appended only while both of its sides are
///   `>= k_bloom_min_mip_side_px`, and at most `k_bloom_max_mips` levels are returned. So the
///   result is empty when `width` or `height` is `<= 0`, or when level 0's shorter side is below
///   `k_bloom_min_mip_side_px` (the renderer then skips bloom). Every target whose shorter side
///   is at least `k_bloom_min_mip_side_px << (k_bloom_max_mips + 1)` (512 px, so 1280x720 and
///   1920x1080) gets exactly `k_bloom_max_mips` levels, so the halo covers the same fraction of
///   the screen at every such resolution.
[[nodiscard]] std::vector<BloomMipSize> bloomMipChain(int width, int height);

}  // namespace unbound::render
