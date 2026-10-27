#include "src/unbound/shell/hud_weapon_keys.hpp"

namespace unbound::app {

std::string bindingKeyLabel(GameConfig::Binding const& binding) {
    if (!binding.primary.empty()) return binding.primary;
    return binding.secondary;
}

namespace {

std::string keyLabelWithFallback(GameConfig::Binding const& direct_use_binding,
                                 GameConfig::Binding const& slot_binding) {
    std::string const direct_use_label = bindingKeyLabel(direct_use_binding);
    if (!direct_use_label.empty()) return direct_use_label;
    return bindingKeyLabel(slot_binding);
}

}  // namespace

HudWeaponKeyLabels hudWeaponKeyLabels(GameConfig const& config) {
    HudWeaponKeyLabels labels;
    labels.slot[0] = bindingKeyLabel(config.bind_weapon_slot_1);
    labels.slot[1] = bindingKeyLabel(config.bind_weapon_slot_2);
    labels.slot[2] = bindingKeyLabel(config.bind_weapon_slot_3);
    labels.slot[3] = bindingKeyLabel(config.bind_weapon_slot_4);
    labels.melee = keyLabelWithFallback(config.bind_melee, config.bind_weapon_slot_melee);
    labels.arm = keyLabelWithFallback(config.bind_throw, config.bind_weapon_slot_arm);
    return labels;
}

HudKeyLabels hudKeyLabels(GameConfig const& config) {
    HudKeyLabels labels;
    labels.move_left = bindingKeyLabel(config.bind_move_left);
    labels.move_right = bindingKeyLabel(config.bind_move_right);
    labels.move_forward = bindingKeyLabel(config.bind_move_forward);
    labels.move_back = bindingKeyLabel(config.bind_move_back);
    // bind_up_jump_jet (the only composite binding that includes jet -- config/
    // game_config_fields.cpp) is the last-resort fallback for BOTH the UP and JET caps
    // a player who binds only that composite still sees its key under both.
    std::string const up_jump_jet_label = bindingKeyLabel(config.bind_up_jump_jet);
    std::string const jump_label = keyLabelWithFallback(config.bind_up_jump, config.bind_jump);
    labels.jump = !jump_label.empty() ? jump_label : up_jump_jet_label;
    labels.ski = keyLabelWithFallback(config.bind_ski_down, config.bind_ski);
    std::string const jet_label = bindingKeyLabel(config.bind_jet);
    labels.jet = !jet_label.empty() ? jet_label : up_jump_jet_label;
    labels.attach = bindingKeyLabel(config.bind_attach);
    labels.fire = bindingKeyLabel(config.bind_fire);
    return labels;
}

ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config) {
    ui::TutorialKeyNames names;
    names.left = bindingKeyLabel(config.bind_move_left);
    names.right = bindingKeyLabel(config.bind_move_right);
    names.up = keyLabelWithFallback(config.bind_up_jump, config.bind_jump);
    names.down = keyLabelWithFallback(config.bind_ski_down, config.bind_ski);
    std::string const jet_label = bindingKeyLabel(config.bind_jet);
    names.jet = !jet_label.empty() ? jet_label : bindingKeyLabel(config.bind_up_jump_jet);
    names.fire = bindingKeyLabel(config.bind_fire);
    names.slot1 = bindingKeyLabel(config.bind_weapon_slot_1);
    names.slot2 = bindingKeyLabel(config.bind_weapon_slot_2);
    names.respawn = bindingKeyLabel(config.bind_respawn);
    names.side_view = bindingKeyLabel(config.bind_toggle_slice_view);
    names.toggle_view = bindingKeyLabel(config.bind_toggle_view);
    names.chat = bindingKeyLabel(config.bind_chat);
    names.throw_grenade = bindingKeyLabel(config.bind_throw);
    names.melee = bindingKeyLabel(config.bind_melee);
    names.map = bindingKeyLabel(config.bind_map);
    names.loadout = bindingKeyLabel(config.bind_loadout_screen);
    names.forward = bindingKeyLabel(config.bind_move_forward);
    return names;
}

}  // namespace unbound::app
