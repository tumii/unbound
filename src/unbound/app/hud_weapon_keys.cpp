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

HudKeyLabels hudKeyLabels(GameConfig const& config) {
    HudKeyLabels labels;
    labels.move_left = keyLabel(config.bind_move_left);
    labels.move_right = keyLabel(config.bind_move_right);
    labels.move_forward = keyLabel(config.bind_move_forward);
    labels.move_back = keyLabel(config.bind_move_back);
    // bind_up_jump_jet (the only composite binding that includes jet -- config/
    // game_config_fields.cpp) is the last-resort fallback for BOTH the UP and JET caps
    // (PLAN-ctf-hud): a player who binds only that composite still sees its key under both.
    std::string const up_jump_jet_label = keyLabel(config.bind_up_jump_jet);
    std::string const jump_label = keyLabelWithFallback(config.bind_up_jump, config.bind_jump);
    labels.jump = !jump_label.empty() ? jump_label : up_jump_jet_label;
    labels.ski = keyLabelWithFallback(config.bind_ski_down, config.bind_ski);
    std::string const jet_label = keyLabel(config.bind_jet);
    labels.jet = !jet_label.empty() ? jet_label : up_jump_jet_label;
    labels.attach = keyLabel(config.bind_attach);
    labels.fire = keyLabel(config.bind_fire);
    return labels;
}

ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config) {
    ui::TutorialKeyNames names;
    names.left = keyLabel(config.bind_move_left);
    names.right = keyLabel(config.bind_move_right);
    names.up = keyLabelWithFallback(config.bind_up_jump, config.bind_jump);
    names.down = keyLabelWithFallback(config.bind_ski_down, config.bind_ski);
    names.jet = keyLabel(config.bind_jet);
    names.fire = keyLabel(config.bind_fire);
    names.slot1 = keyLabel(config.bind_weapon_slot_1);
    names.slot2 = keyLabel(config.bind_weapon_slot_2);
    names.respawn = keyLabel(config.bind_respawn);
    names.side_view = keyLabel(config.bind_toggle_slice_view);
    names.toggle_view = keyLabel(config.bind_toggle_view);
    names.chat = keyLabel(config.bind_chat);
    names.throw_grenade = keyLabel(config.bind_throw);
    return names;
}

}  // namespace unbound::app
