/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/render/local_light.hpp"
#include "unbound/common/types.hpp"

// The frame's local lights: the lights explosions, rounds and thrusters emit, which of them a frame
// draws and how they are packed for the shaders, the written definition of the shaders' light term,
// and the development grid of test lights. Pure.
namespace unbound::render {

/// \todo ISSUE 26-12-14-04 An explosion's light shows before its blast
/// \todo ISSUE 26-12-14-07 An explosion's light reaches surfaces its burst cannot see
/// \brief An explosion's light radius per blast radius.
inline constexpr double k_explosion_light_reach = 2.0;
/// \brief An explosion's light colour at age 0, as a multiple of its hue.
inline constexpr float k_explosion_light_intensity = 2.0f;
/// \brief A round's light radius per drawn head radius, before the clamp.
inline constexpr double k_projectile_light_reach = 25.0;
/// \brief The smallest light radius of a round, so even a bullet is a light.
inline constexpr double k_projectile_light_min_radius_mm = 1500.0;
/// \brief The largest light radius of a round.
inline constexpr double k_projectile_light_max_radius_mm = 5000.0;
/// \brief A round's light colour as a multiple of its hue.
inline constexpr float k_projectile_light_intensity = 0.8f;
/// \brief The radius of a thruster light.
inline constexpr double k_thruster_light_radius_mm = 6000.0;
/// \brief A thruster light's colour at `k_thruster_light_full_flames` firing pods, as a multiple of
///   its hue.
inline constexpr float k_thruster_light_intensity = 1.2f;
/// \brief The firing pod count from which a thruster light stops getting brighter (the heavy suit's
///   pod count).
inline constexpr std::size_t k_thruster_light_full_flames = 16;
/// \brief The factor on a thruster light's colour while the agent's dash flash is on.
inline constexpr float k_thruster_light_dash_gain = 2.0f;
/// \brief Columns of the test light grid (12 x 11 cells hold `k_max_local_lights`).
inline constexpr int k_test_light_side = 12;
/// \brief Distance between neighbouring test lights; below their radius, so several reach every
///   fragment.
inline constexpr double k_test_light_spacing_mm = 4000.0;
/// \brief Height of the test lights above the grid centre.
inline constexpr double k_test_light_height_mm = 1500.0;
/// \brief Radius of every test light.
inline constexpr double k_test_light_radius_mm = 6000.0;

/// \brief `rgb` scaled so its largest channel is 1, or nullopt when the largest channel is not
///   greater than 0 or any channel is not finite. Channel ratios are kept. Pure.
[[nodiscard]] std::optional<std::array<float, 3>> lightHue(std::array<float, 3> const& rgb);

/// \brief The light of an explosion at `centre_mm` drawn in `rgb`, with blast radius
///   `blast_radius_mm`, at `age_fraction` of its visual lifetime.
/// \detail nullopt when `age_fraction` is outside [0, 1) or not finite, when `blast_radius_mm <= 0`
///   and when `lightHue(rgb)` is nullopt. Otherwise position `centre_mm`, radius
///   `k_explosion_light_reach * blast_radius_mm`, colour `lightHue(rgb) *
///   k_explosion_light_intensity * (1 - age_fraction)`: brightest at age 0, strictly dimmer with
///   age, the radius constant over the lifetime. Pure.
[[nodiscard]] std::optional<LocalLight> explosionLight(Vec3d const& centre_mm,
                                                       std::array<float, 3> const& rgb,
                                                       double blast_radius_mm, float age_fraction);

/// \brief The light of a round whose head is drawn at `head_mm` in `rgb` with drawn radius
///   `drawn_radius_mm`, faded by `fade` (the round's out-of-map fade).
/// \detail nullopt when `fade <= 0` or not finite, when `drawn_radius_mm <= 0` and when
///   `lightHue(rgb)` is nullopt. Otherwise position `head_mm`, radius `clamp(
///   k_projectile_light_reach * drawn_radius_mm, k_projectile_light_min_radius_mm,
///   k_projectile_light_max_radius_mm)`, colour `lightHue(rgb) * k_projectile_light_intensity *
///   min(fade, 1)`. So the radius is non-decreasing in `drawn_radius_mm` and never outside the two
///   bounds. Pure.
[[nodiscard]] std::optional<LocalLight> projectileLight(Vec3d const& head_mm,
                                                        std::array<float, 3> const& rgb,
                                                        double drawn_radius_mm, float fade);

/// \brief The one light of an agent's firing thrusters: `firing_mm` are the centres (world mm) of
///   the pods that fire this frame, `rgb` the agent's effect colour, `dash` whether its dash flash
///   is on.
/// \detail nullopt when `firing_mm` is empty, when any coordinate is not finite and when
///   `lightHue(rgb)` is nullopt. Otherwise position the arithmetic mean of `firing_mm`, radius
///   `k_thruster_light_radius_mm`, colour `lightHue(rgb) * k_thruster_light_intensity * sqrt(n /
///   k_thruster_light_full_flames) * g` with `n = min(firing_mm.size(),
///   k_thruster_light_full_flames)` and `g = k_thruster_light_dash_gain` when `dash`, else 1. So
///   the colour is strictly brighter with each further pod up to `k_thruster_light_full_flames`
///   and the same beyond, `dash` scales it by the gain and changes nothing else, and neither the
///   order of `firing_mm` nor the scale of `rgb` changes the result. Pure.
[[nodiscard]] std::optional<LocalLight> thrusterLight(std::span<Vec3d const> firing_mm,
                                                      std::array<float, 3> const& rgb, bool dash);

/// \brief How much `light` matters to a camera at `camera_mm`: `peak * radius_mm / max(distance,
///   radius_mm)`, `peak` the largest colour channel, `distance` from the camera to the light.
/// \pre `light.radius_mm > 0`; every field finite.
/// \detail Equals `peak` for a camera within the light's radius and falls as `1 / distance`
///   beyond it. Non-decreasing in `peak` and in `radius_mm`, non-increasing in `distance`. Pure.
[[nodiscard]] double localLightImportance(LocalLight const& light, Vec3d const& camera_mm);

/// \brief Packs the lights drawn this frame.
/// \detail `overview` packs none. Otherwise a light is dropped when its radius is not greater than
///   0, when its largest colour channel is not greater than 0 or when any of its fields is not
///   finite. `limit` is clamped to [0, k_max_local_lights]. When more than `limit` lights remain,
///   the `limit` with the greatest `localLightImportance` are kept, most important first (ties:
///   earlier in `lights` first); otherwise all remain in `lights` order. Kept light `i` fills
///   `position_radius[i]` and `color[i]` as `LocalLightFragUniforms` documents; every other entry
///   is zero. So `limit <= 0` and an empty span give an all-zero block. Pure.
[[nodiscard]] LocalLightFragUniforms packLocalLights(std::span<LocalLight const> lights,
                                                     Vec3d const& camera_mm, int limit,
                                                     bool overview);

/// \brief The local light the terrain and structure shaders add at a fragment: the written
///   definition of their `localLight` function. The fragment's colour is `base * (key + result)`
///   where without local lights it is `base * key`.
/// \pre `normal` unit; `point_mm`, `camera_mm` and `block` finite.
/// \detail `m = normal`, negated when `dot(normal, camera_mm - point_mm) < 0`. Entries of `block`
///   are read from index 0 up to, not including, the first whose radius is `<= 0` (all
///   `k_max_local_lights` when none is). Per entry with position `x`, radius `r`, colour `c`:
///   `d = |x - point_mm|`; it adds nothing when `d >= r`; otherwise `c * (1 - (d/r)^2)^2 * facing`
///   with `facing = 0.5 + 0.5 * dot(m, (x - point_mm) / d)` for `d > 0` and 1 for `d == 0`. The
///   result is the per-channel sum, in float. So an all-zero block gives (0, 0, 0); a light in the
///   fragment's own plane gives half of what the same light gives straight above it at that
///   distance; a light straight behind the seen side gives 0; and the result does not change when
///   `normal` is negated. Pure.
[[nodiscard]] std::array<float, 3> localLightAt(LocalLightFragUniforms const& block,
                                                Vec3d const& point_mm, Vec3d const& normal,
                                                Vec3d const& camera_mm);

/// \brief The environment variable that adds test lights to every played 3D frame.
inline constexpr char const* k_test_lights_env = "UNBOUND_TEST_LIGHTS";

/// \brief The number of test lights `value` (the variable's value, null when unset) asks for: the
///   integer it spells when the whole string is a decimal integer in [0, k_max_local_lights],
///   else 0 (null, empty, other characters, a sign, out of range). Pure.
[[nodiscard]] int testLightCount(char const* value);

/// \brief `count` test lights on a grid around `centre_mm`, for measuring and for pictures.
/// \detail `count` is clamped to [0, k_max_local_lights], giving `n`. Light `i` has column `i %
///   k_test_light_side` and row `i / k_test_light_side`; there are `rows = ceil(n /
///   k_test_light_side)` rows, and a row holding `w` lights (`k_test_light_side`, or fewer for the
///   last row) has position `centre_mm + ((column - (w - 1) / 2) * k_test_light_spacing_mm, (row -
///   (rows - 1) / 2) * k_test_light_spacing_mm, k_test_light_height_mm)`, radius
///   `k_test_light_radius_mm` and colour red (1, 0.25, 0.1), green (0.2, 1, 0.3) or blue (0.2, 0.4,
///   1) for `i % 3` 0, 1, 2. So for every `n` the horizontal bounding box of the positions is
///   centred on `centre_mm` (each row is centred in x, the rows are centred in y), no two lights
///   share a position, and every light passes `packLocalLights`' drop rule. Pure.
[[nodiscard]] std::vector<LocalLight> testLightGrid(int count, Vec3d const& centre_mm);

}  // namespace unbound::render
