/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hud_weapon_keys.hpp"

#include <initializer_list>
#include <string>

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
    auto const first_bound = [](std::initializer_list<GameConfig::Binding const*> bindings) {
        for (GameConfig::Binding const* binding : bindings) {
            std::string label = bindingKeyLabel(*binding);
            if (!label.empty()) return label;
        }
        return std::string{};
    };
    HudKeyLabels labels;
    labels.up = first_bound(
        {&config.bind_up, &config.bind_up_jump, &config.bind_up_jet, &config.bind_up_jump_jet});
    labels.jump = first_bound({&config.bind_jump, &config.bind_up_jump, &config.bind_up_jump_jet});
    labels.down = first_bound({&config.bind_down, &config.bind_ski_down});
    labels.ski = first_bound({&config.bind_ski, &config.bind_ski_down});
    labels.jet = first_bound({&config.bind_jet, &config.bind_up_jet, &config.bind_up_jump_jet});
    labels.move_left = bindingKeyLabel(config.bind_move_left);
    labels.move_right = bindingKeyLabel(config.bind_move_right);
    labels.move_forward = bindingKeyLabel(config.bind_move_forward);
    labels.move_back = bindingKeyLabel(config.bind_move_back);
    labels.fire = bindingKeyLabel(config.bind_fire);
    labels.reload = bindingKeyLabel(config.bind_reload);
    labels.mark = bindingKeyLabel(config.bind_marker_laser);
    return labels;
}

ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config) {
    ui::TutorialKeyNames names;
    names.left = bindingKeyLabel(config.bind_move_left);
    names.right = bindingKeyLabel(config.bind_move_right);
    HudKeyLabels const caps = hudKeyLabels(config);
    names.up = caps.jump;
    names.down = caps.ski;
    names.jet = caps.jet;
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
    names.marker_laser = bindingKeyLabel(config.bind_marker_laser);
    return names;
}

}  // namespace unbound::app
