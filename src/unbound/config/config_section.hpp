#pragma once

namespace unbound {

// A config schema section IS a named-config domain
// (configs/<name>.<domain>.cfg). Lives apart from GameConfig/FieldDescriptor
// so both game_config.hpp (domain-scoped parse/serialize, directory/active.cfg
// plumbing) and game_config_fields.hpp (the field table) can name it without
// an include cycle.

/// \brief One named-config domain (configs/<name>.<domain>.cfg): a field belongs to exactly one.
/// \detail `k_server` collapses the old video/world/net/serve split; `k_input` holds the key
///   bindings plus the mouse-look settings; `k_hud` and `k_loadouts` were once placeholders and now
///   carry the HUD layout lines and the nine named loadouts respectively.
enum class ConfigSection { k_graphics, k_input, k_player, k_server, k_hud, k_loadouts };

}  // namespace unbound
