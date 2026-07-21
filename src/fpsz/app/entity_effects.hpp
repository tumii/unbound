#ifndef FPSZ_APP_ENTITY_EFFECTS_HPP
#define FPSZ_APP_ENTITY_EFFECTS_HPP

#include <SDL3/SDL.h>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render3d/entity_renderer.hpp"

// Per-agent 3D entity-pass effects submitted CPU-side each frame: the skiing
// bottom-cap glow and the thruster plume. Both read a snapshot's PlayerState and
// push spheres into the entity renderer; drawn only while the respective flag is
// set. Pure presentation, no history buffer.
namespace fpsz::app {

// Skiing "effect color" glow (mirrors renderer.cpp's drawBottomCapGlow): an
// OPAQUE sphere, slightly inflated past the capsule radius, centered on the
// capsule's bottom cap, drawn only while skiing.
void addSkiingGlow(fpsz::render3d::EntityRenderer& entity_renderer, fpsz::PlayerState const& state,
                   SDL_FColor effect_color);

// Thruster plume: an exhaust cone of fading translucent spheres opposite the
// thrust vector, emitted only while jetting.
void addThrusterPlume(fpsz::render3d::EntityRenderer& entity_renderer,
                      fpsz::PlayerState const& state, SDL_FColor effect_color);

}  // namespace fpsz::app

#endif  // FPSZ_APP_ENTITY_EFFECTS_HPP
