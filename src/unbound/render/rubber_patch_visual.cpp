/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rubber_patch_visual.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"

namespace unbound::render {

namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;

/// \brief The patch centre in world mm as doubles.
Vec3d centerMm(RubberPatch const& patch) {
    return Vec3d{static_cast<double>(patch.center.x.numerical_value_in(mm)),
                 static_cast<double>(patch.center.y.numerical_value_in(mm)),
                 static_cast<double>(patch.center.z.numerical_value_in(mm))};
}

/// \brief Squared distance between two points in mm.
double distanceSq(Vec3d const& a, Vec3d const& b) {
    double const dx = a.x - b.x;
    double const dy = a.y - b.y;
    double const dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

}  // namespace

float rubberPatchBlink(std::int64_t age_ns) {
    std::int64_t const lifetime = toNanos(k_rubber_patch_lifetime_ns);
    std::int64_t const steady = lifetime - toNanos(k_rubber_blink_window_ns);
    if (age_ns < 0 || age_ns >= lifetime) return 0.0f;
    if (age_ns < steady) return 1.0f;
    std::int64_t const t = age_ns - steady;
    std::int64_t const k = t / k_second_ns;
    std::int64_t const period = k_second_ns >> (k + 1);
    if (t % period >= period / 2) return 0.0f;
    return 1.0f / static_cast<float>(std::int64_t{1} << (k + 1));
}

RubberPatchFragUniforms makeRubberPatchFragUniforms(std::span<RubberPatch const> patches,
                                                    Vec3d const& camera_mm, std::int64_t now_ns,
                                                    bool overview) {
    RubberPatchFragUniforms out{};
    Color const color = weapon::describe(weapon::PayloadType::k_rubber).color.value_or(Color{});
    out.color[0] = static_cast<float>(color.r) / 255.0f;
    out.color[1] = static_cast<float>(color.g) / 255.0f;
    out.color[2] = static_cast<float>(color.b) / 255.0f;
    out.color[3] = 1.0f;
    out.params[1] = static_cast<float>(k_rubber_rim_width_mm);
    out.params[2] = k_rubber_fill_strength;
    if (overview) return out;

    std::int64_t const lifetime = toNanos(k_rubber_patch_lifetime_ns);
    std::vector<RubberPatch const*> kept;
    for (RubberPatch const& patch : patches) {
        std::int64_t const age = now_ns - toNanos(patch.spawn_tick);
        if (age >= 0 && age < lifetime) kept.push_back(&patch);
    }
    if (kept.size() > k_max_drawn_rubber_patches) {
        std::ranges::stable_sort(kept, [&camera_mm](RubberPatch const* a, RubberPatch const* b) {
            return distanceSq(centerMm(*a), camera_mm) < distanceSq(centerMm(*b), camera_mm);
        });
        kept.resize(k_max_drawn_rubber_patches);
    }

    float const peak = glowPeak(k_glow_rubber_rim);
    for (std::size_t i = 0; i < kept.size(); ++i) {
        RubberPatch const& patch = *kept[i];
        Vec3d const c = centerMm(patch);
        out.center_radius[i][0] = static_cast<float>(c.x);
        out.center_radius[i][1] = static_cast<float>(c.y);
        out.center_radius[i][2] = static_cast<float>(c.z);
        out.center_radius[i][3] =
            static_cast<float>(rubberPatchRadius(patch).numerical_value_in(mm));
        out.rim[i][0] = peak * rubberPatchBlink(now_ns - toNanos(patch.spawn_tick));
    }
    out.params[0] = static_cast<float>(kept.size());
    return out;
}

std::optional<RubberSliceCircle> rubberPatchSliceCircle(RubberPatch const& patch,
                                                        Slice const& slice) {
    double const length = std::hypot(slice.direction.x, slice.direction.y);
    double const ux = slice.direction.x / length;
    double const uy = slice.direction.y / length;
    Vec3d const c = centerMm(patch);
    double const qx = c.x - slice.origin.x;
    double const qy = c.y - slice.origin.y;
    double const h = std::abs(qx * uy - qy * ux);
    double const radius = static_cast<double>(rubberPatchRadius(patch).numerical_value_in(mm));
    if (h >= radius) return std::nullopt;
    return RubberSliceCircle{.along_mm = qx * ux + qy * uy,
                             .z_mm = c.z,
                             .radius_mm = std::sqrt(radius * radius - h * h)};
}

}  // namespace unbound::render
