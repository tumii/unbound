/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent_presentation.hpp"

// ISSUE 26-12-08-16 the block flare shows at the wielder, not where the round meets the dome
// The buckler block flash: a raised buckler's dome flares when it absorbs a hit and fades over
// 400 ms; the block that breaks it flashes the dome brighter for 150 ms although the buckler is
// already down. Feedback for "blocked" and "broken" for the wielder and everyone who sees it.
// Pure timing leaf (state + common + two tuning leaves, no ImGui, no GPU); entity_effects (3D) and
// the 2D backend draw the dome by it.
namespace unbound::render {

/// How long one block's flash lasts.
inline constexpr NanosecondI64 k_buckler_flash_duration_ns = 400'000'000 * ns;
/// The outside dome's alpha at the block flash peak (3D).
inline constexpr float k_buckler_flash_dome_alpha = 0.4f;
/// The 2D half disc's alpha at the block flash peak.
inline constexpr float k_buckler_flash_dome_2d_alpha = 0.5f;
/// The factor on every first-person dome tone's alpha at the block flash peak.
inline constexpr float k_buckler_flash_view_gain = 3.0f;
/// The outside dome rim's emissive peak at the block flash peak; below k_bloom_threshold.
inline constexpr float k_glow_peak_buckler_flash_rim = 0.85f;
/// How long the break flash lasts.
inline constexpr NanosecondI64 k_buckler_break_flash_duration_ns = 150'000'000 * ns;
/// The outside dome's alpha at the break flash peak (3D).
inline constexpr float k_buckler_break_dome_alpha = 0.7f;
/// The 2D half disc's alpha at the break flash peak.
inline constexpr float k_buckler_break_dome_2d_alpha = 0.8f;
/// The factor on the first-person dome's tone alphas (k_buckler_view_dome_alphas) at the break
/// flash peak.
inline constexpr float k_buckler_break_view_gain = 5.0f;
/// The outside dome rim's emissive peak at the break flash peak: the faint glow level (blooms).
inline constexpr float k_glow_peak_buckler_break_rim = k_glow_peak_faint;

static_assert(k_buckler_flash_dome_alpha > k_buckler_dome_alpha);
static_assert(k_buckler_flash_dome_2d_alpha > k_buckler_dome_2d_alpha);
static_assert(k_buckler_flash_view_gain >= 1.0f);
static_assert(k_glow_peak_buckler_rim < k_glow_peak_buckler_flash_rim &&
              k_glow_peak_buckler_flash_rim < k_bloom_threshold);
static_assert(k_buckler_break_flash_duration_ns < k_buckler_flash_duration_ns);
static_assert(k_buckler_break_dome_alpha > k_buckler_flash_dome_alpha);
static_assert(k_buckler_break_dome_2d_alpha > k_buckler_flash_dome_2d_alpha);
static_assert(k_buckler_break_view_gain > k_buckler_flash_view_gain);
static_assert(k_glow_peak_buckler_break_rim > k_glow_peak_buckler_flash_rim);

/// \brief The share in [0, 1] of a flash of `duration` stamped at `stamp`, at tick `now`.
/// \detail 0 when `stamp` is unset. Otherwise with `age = now - *stamp`: 1 when `age <= 0`; 0 when
///   `age >= duration`; else `1 - age / duration`. Pure.
[[nodiscard]] inline float flashShare(std::optional<TickPoint> const& stamp, TickPoint now,
                                      NanosecondI64 duration) {
    if (!stamp.has_value()) return 0.0f;
    NanosecondI64 const age = now - *stamp;
    if (age <= 0 * ns) return 1.0f;
    if (age >= duration) return 0.0f;
    return static_cast<float>(1.0 - static_cast<double>(toNanos(age)) /
                                        static_cast<double>(toNanos(duration)));
}

/// \brief The block flash share in [0, 1] of the agent with `presentation` at tick `now`.
/// \detail 0 when `presentation.last_buckler_block` is unset. Otherwise with
///   `age = now - *last_buckler_block`: 1 when `age <= 0` (a stamp later than `now`, a client
///   ahead of a snapshot, counts as age 0); 0 when `age >= k_buckler_flash_duration_ns`;
///   otherwise `1 - age / k_buckler_flash_duration_ns`, strictly decreasing in age. A new block
///   overwrites the stamp, so the next call restarts at 1. Reads nothing but the stamp. Pure.
[[nodiscard]] inline float bucklerFlash(unbound::AgentPresentation const& presentation,
                                        TickPoint now) {
    return flashShare(presentation.last_buckler_block, now, k_buckler_flash_duration_ns);
}

/// \brief The break flash share in [0, 1]: `bucklerFlash`'s rule over
///   `presentation.last_buckler_break` and `k_buckler_break_flash_duration_ns`.
/// \detail 0 when unset; 1 when `age <= 0`; 0 when `age >= k_buckler_break_flash_duration_ns`;
///   otherwise `1 - age / k_buckler_break_flash_duration_ns`. Pure.
[[nodiscard]] inline float bucklerBreakFlash(unbound::AgentPresentation const& presentation,
                                             TickPoint now) {
    return flashShare(presentation.last_buckler_break, now, k_buckler_break_flash_duration_ns);
}

}  // namespace unbound::render
