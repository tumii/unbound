#ifndef UNBOUND_APP_SUIT_RENDER_HPP
#define UNBOUND_APP_SUIT_RENDER_HPP

#include <cstdint>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render3d/camera3d.hpp"
#include "src/unbound/render3d/entity_renderer.hpp"

// The 3D entity-pass boundary: runtime SuitType -> that suit's own static table
// data (capsule shape, max armor), converted to the plain floats the untyped
// render3d layer speaks, plus the typed authoritative-position -> render Vec3
// crossings and the shield display gates. Call-site dispatch (a small switch),
// preferred over a shared runtime bridge in suit.hpp; one source of truth: the
// dimensions come from the suit table via volumeOf(), never restated.
namespace unbound::render {

// Nameplate for an agent with no roster entry -- an uncontrolled bot, named
// identically on every machine without any transmission.
[[nodiscard]] char const* botName(unbound::SuitType suit_type);

// Runtime SuitType -> that suit's static capsule shape, as the plain floats the
// render3d layer speaks.
[[nodiscard]] unbound::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(
    unbound::SuitType suit_type);

// Feet -> capsule-center lift for a suit: half the straight cylinder section
// plus the cap radius, mirroring EntityRenderer's own private mesh-center
// offset (entity_renderer.cpp) so a caller outside the renderer -- e.g. the
// spawn ghost shell -- can center something on the same point a drawn capsule
// actually occupies, without a getter into EntityRenderer's mesh table.
[[nodiscard]] double capsuleCenterUpMm(unbound::SuitType suit_type);

// Radius of the sphere, centered at capsuleCenterUpMm() above the feet, that
// encloses this suit's own capsule (ISSUES.md "Spawn sphere must ENCLOSE the
// capsule, not sit next to it"): a capsule's tightest bounding sphere about
// its own center reaches exactly its pole tip, i.e. capsuleCenterUpMm()
// itself -- scaled by `margin_scale` (>1) so the shell clears the capsule
// surface with daylight instead of grazing it.
[[nodiscard]] double spawnGhostShellRadiusMm(unbound::SuitType suit_type, double margin_scale);

// Runtime SuitType -> that suit's max armor (health), for the health bar's
// filled fraction.
[[nodiscard]] std::int32_t armorMaxForSuitType(unbound::SuitType suit_type);

// Which of the EntityRenderer's canonical capsule meshes a suit uses -- must
// match the construction order of the CapsuleDims array in main() (light,
// medium, heavy).
[[nodiscard]] int suitMeshIndex(unbound::SuitType suit_type);

// Typed authoritative position -> render3d's plain-double mm Vec3 (via the same
// toRenderVec3i boundary the trails use), plus the raw-Vec3i overload for trail
// entries that already crossed it.
[[nodiscard]] unbound::render3d::Vec3 toRenderVec3(unbound::Vec3i const& p);
[[nodiscard]] unbound::render3d::Vec3 toRenderVec3(
    unbound::Vec3Point<unbound::ExactLength> const& p);

// Shield fraction in [0, 1] for the display bar.
[[nodiscard]] float shieldFraction(unbound::PlayerState const& state);

// Same solid/blink gate as renderer.cpp's drawPlayer: solid while a shield
// remains; while regenerating it blinks keyed on the tick timestamp.
[[nodiscard]] bool shieldDrawBorder(unbound::PlayerState const& state);

}  // namespace unbound::render

#endif  // UNBOUND_APP_SUIT_RENDER_HPP
