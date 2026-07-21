#ifndef FPSZ_APP_SUIT_RENDER_HPP
#define FPSZ_APP_SUIT_RENDER_HPP

#include <cstdint>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/render3d/entity_renderer.hpp"

// The 3D entity-pass boundary: runtime SuitType -> that suit's own static table
// data (capsule shape, max armor), converted to the plain floats the untyped
// render3d layer speaks, plus the typed authoritative-position -> render Vec3
// crossings and the shield display gates. Call-site dispatch (a small switch),
// preferred over a shared runtime bridge in suit.hpp; one source of truth: the
// dimensions come from the suit table via volumeOf(), never restated.
namespace fpsz::app {

// Nameplate for an agent with no roster entry -- an uncontrolled bot, named
// identically on every machine without any transmission.
[[nodiscard]] char const* botName(fpsz::SuitType suit_type);

// Runtime SuitType -> that suit's static capsule shape, as the plain floats the
// render3d layer speaks.
[[nodiscard]] fpsz::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(
    fpsz::SuitType suit_type);

// Runtime SuitType -> that suit's max armor (health), for the health bar's
// filled fraction.
[[nodiscard]] std::int32_t armorMaxForSuitType(fpsz::SuitType suit_type);

// Which of the EntityRenderer's canonical capsule meshes a suit uses -- must
// match the construction order of the CapsuleDims array in main() (light,
// medium, heavy).
[[nodiscard]] int suitMeshIndex(fpsz::SuitType suit_type);

// Typed authoritative position -> render3d's plain-double mm Vec3 (via the same
// toRenderVec3i boundary the trails use), plus the raw-Vec3i overload for trail
// entries that already crossed it.
[[nodiscard]] fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3i const& p);
[[nodiscard]] fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3Point<fpsz::ExactLength> const& p);

// Shield fraction in [0, 1] for the display bar.
[[nodiscard]] float shieldFraction(fpsz::PlayerState const& state);

// Same solid/blink gate as renderer.cpp's drawPlayer: solid while a shield
// remains; while regenerating it blinks keyed on the tick timestamp.
[[nodiscard]] bool shieldDrawBorder(fpsz::PlayerState const& state);

}  // namespace fpsz::app

#endif  // FPSZ_APP_SUIT_RENDER_HPP
