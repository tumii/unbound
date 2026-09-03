#ifndef UNBOUND_APP_ENTITY_EFFECTS_HPP
#define UNBOUND_APP_ENTITY_EFFECTS_HPP

#include <SDL3/SDL.h>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/entity_renderer.hpp"

namespace unbound {
struct GameMap;
}  // namespace unbound

// Per-agent 3D entity-pass effects submitted CPU-side each frame: the skiing
// bottom-cap glow and the modelled thrusters (bodies, outlets, flames, dash
// flash, backfire). Both read a snapshot's PlayerState and push spheres/cones
// into the entity renderer; drawn only while the respective flag is set. Pure
// presentation, no history buffer.
namespace unbound::render {

/// \brief Skiing "effect color" glow (mirrors renderer.cpp's drawBottomCapGlow): an OPAQUE sphere,
///   slightly inflated past the capsule radius, centered on the capsule's bottom cap, drawn only
///   while skiing.
void addSkiingGlow(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color);

/// \brief Modelled thrusters (`render/thruster_layout.hpp`): bodies and glowing outlets (always,
///   `body_color` darkened / `effect_color` respectively), cone flames while `state.jetting` for
///   every thruster `thrusterFires` allows (brighter and fatter while `state.dash_flash_ticks >
///   0`), and a backfire sphere per firing thruster from `world::clearanceAlong` along the exhaust
///   -- the render-side counterpart of `physics/jet_ground_effect.hpp`'s own cast, so what is
///   drawn is what the sim used for the ground-effect gain.
/// \pre `view_yaw_rad` is the agent's heading in the sim's yaw convention (0 => world +x,
///   increasing turns toward world +y -- `render/camera3d.hpp`'s convention).
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, double view_yaw_rad, SDL_FColor body_color,
                  SDL_FColor effect_color);

/// \brief The melee wedge: apex at the capsule centre, range and arc read from `meleeSpec` of the
///   weapon in `state`'s own melee inventory slot, fading with the swing's remaining time. Drawn
///   only while `state.melee_swing_remaining_ns > 0`, from state alone (so a joined client draws a
///   remote swing identically). A fan of translucent spheres along the arc's outer edge plus one
///   at the apex.
void addMeleeWedge(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor effect_color);

/// \brief The equipped weapon's held box plus one holstered box per occupied non-current
///   inventory slot (PLAN-weapon-models.md's Phase B): poses from
///   `physics/weapon_pose.hpp`'s `heldWeaponPose`/`holsteredWeaponPose`. `aim_dir` drives both the
///   held box's orientation and the holstered boxes' yaw (`holsteredWeaponPose` reads only its
///   horizontal component) -- the caller supplies it (the ego's own input-derived aim for itself;
///   a remote agent has no authoritative aim direction on the wire, so the call site derives a
///   presentation-only proxy, see renderer3d_impl.cpp). `color_for_weapon` resolves each box's
///   colour (the caller passes `render/visuals.hpp`'s `weaponColor` -- this file stays decoupled
///   from the colour palette, same as `effect_color` above being a parameter rather than a lookup
///   here). A slot holding `WeaponType::k_none` (including the current slot, drawn as the held box
///   instead) draws nothing.
void addWeaponBoxes(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state, unbound::Vec3<double> const& aim_dir,
                    SDL_FColor (*color_for_weapon)(unbound::WeaponType));

}  // namespace unbound::render

#endif  // UNBOUND_APP_ENTITY_EFFECTS_HPP
