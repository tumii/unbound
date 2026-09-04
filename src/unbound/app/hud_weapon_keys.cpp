#include "src/unbound/app/hud_weapon_keys.hpp"

namespace unbound::app {

namespace {

std::string keyLabel(GameConfig::Binding const& binding) {
    if (!binding.primary.empty()) return binding.primary;
    return binding.secondary;
}

std::string keyLabelWithFallback(GameConfig::Binding const& direct_use_binding,
                                 GameConfig::Binding const& slot_binding) {
    std::string const direct_use_label = keyLabel(direct_use_binding);
    if (!direct_use_label.empty()) return direct_use_label;
    return keyLabel(slot_binding);
}

}  // namespace

HudWeaponKeyLabels hudWeaponKeyLabels(GameConfig const& config) {
    HudWeaponKeyLabels labels;
    labels.slot[0] = keyLabel(config.bind_weapon_slot_1);
    labels.slot[1] = keyLabel(config.bind_weapon_slot_2);
    labels.slot[2] = keyLabel(config.bind_weapon_slot_3);
    labels.slot[3] = keyLabel(config.bind_weapon_slot_4);
    labels.melee = keyLabelWithFallback(config.bind_melee, config.bind_weapon_slot_melee);
    labels.arm = keyLabelWithFallback(config.bind_throw, config.bind_weapon_slot_arm);
    return labels;
}

}  // namespace unbound::app
