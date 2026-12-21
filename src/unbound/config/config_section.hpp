/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

namespace unbound {

// A config schema section IS a named-config domain
// (configs/<name>.<domain>.cfg). Lives apart from GameConfig/FieldDescriptor
// so both game_config.hpp (domain-scoped parse/serialize, directory/active.cfg
// plumbing) and game_config_fields.hpp (the field table) can name it without
// an include cycle.

/// \brief One named-config domain (configs/<name>.<domain>.cfg): a field belongs to exactly one.
/// \detail Enum order is the canonical domain order (allConfigSections()). `k_player` holds
///   identity (name, player and effect colour, uid, tutorial flag); `k_game` the player gender,
///   colour scheme and overrides, speed unit, kill-cam, FOV, view mode, first-person tilt,
///   third-person cameras and spectator flight; `k_graphics` window, renderer and drawing detail;
///   `k_sound` the volumes; `k_recording` the client's replay recording, replay ring and spectator
///   rewind buffer; `k_server` the hosted session's map, rules, net and server-side recording;
///   `k_input` bindings and mouse; `k_hud` and `k_loadouts` the HUD layout lines and the nine
///   loadouts.
enum class ConfigSection {
    k_player,
    k_game,
    k_graphics,
    k_sound,
    k_hud,
    k_input,
    k_loadouts,
    k_recording,
    k_server
};

}  // namespace unbound
