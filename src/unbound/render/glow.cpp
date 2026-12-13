/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/glow.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace unbound::render {

namespace {

constexpr float k_percent_per_unit = 100.0f;

/// \brief Half of `side` rounded up: the next bloom mip's side for a level `side` pixels wide.
int ceilHalf(int side) { return (side + 1) / 2; }

}  // namespace

float glowPeak(GlowLevel level) {
    switch (level) {
        case GlowLevel::k_none:
            return 0.0f;
        case GlowLevel::k_faint:
            return k_glow_peak_faint;
        case GlowLevel::k_bright:
            return k_glow_peak_bright;
        case GlowLevel::k_flash:
            return k_glow_peak_flash;
    }
    return 0.0f;
}

float glowForAlpha(GlowLevel level, float nominal_alpha) {
    if (std::isnan(nominal_alpha) || nominal_alpha <= 0.0f) {
        return 0.0f;
    }
    return std::min(glowPeak(level) / std::min(nominal_alpha, 1.0f),
                    std::numeric_limits<float>::max());
}

float glowStrength(int glow_percent) {
    return static_cast<float>(std::clamp(glow_percent, 0, k_glow_percent_max)) / k_percent_per_unit;
}

std::vector<BloomMipSize> bloomMipChain(int width, int height) {
    std::vector<BloomMipSize> chain;
    if (width <= 0 || height <= 0) {
        return chain;
    }
    BloomMipSize level{ceilHalf(ceilHalf(width)), ceilHalf(ceilHalf(height))};
    while (static_cast<int>(chain.size()) < k_bloom_max_mips &&
           std::min(level.width, level.height) >= k_bloom_min_mip_side_px) {
        chain.push_back(level);
        level = {ceilHalf(level.width), ceilHalf(level.height)};
    }
    return chain;
}

}  // namespace unbound::render
