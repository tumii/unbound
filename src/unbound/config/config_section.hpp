#pragma once

namespace unbound {

// A config schema section IS a named-config domain
// (configs/<name>.<domain>.cfg). Lives apart from GameConfig/FieldDescriptor
// so both game_config.hpp (domain-scoped parse/serialize, directory/active.cfg
// plumbing) and game_config_fields.hpp (the field table) can name it without
// an include cycle.
//
// k_server collapses the old video/world/net/serve split; k_input holds the
// key bindings plus the mouse-look settings; k_hud and k_loadouts are valid
// domains with no fields yet (placeholders ahead of the HUD layout language
// and loadout data model).
enum class ConfigSection { k_graphics, k_input, k_player, k_server, k_hud, k_loadouts };

}  // namespace unbound
