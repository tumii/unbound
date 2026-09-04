#include "src/unbound/app/hud_weapon_keys.hpp"

namespace unbound::app {

namespace {

std::string keyLabel(GameConfig::Binding const& binding) {
    if (!binding.primary.empty()) return binding.primary;
    return binding.secondary;
}

}  // namespace

HudWeaponKeyLabels hudWeaponKeyLabels(GameConfig const& config) {
    HudWeaponKeyLabels labels;
    labels.slot[0] = keyLabel(config.bind_weapon_slot_1);
    labels.slot[1] = keyLabel(config.bind_weapon_slot_2);
    labels.slot[2] = keyLabel(config.bind_weapon_slot_3);
    labels.slot[3] = keyLabel(config.bind_weapon_slot_4);
    labels.melee = keyLabel(config.bind_weapon_slot_melee);
    labels.arm = keyLabel(config.bind_weapon_slot_arm);
    return labels;
}

}  // namespace unbound::app
