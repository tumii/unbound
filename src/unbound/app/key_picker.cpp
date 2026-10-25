#include "src/unbound/app/key_picker.hpp"

#include <array>
#include <type_traits>
#include <variant>

#include "src/unbound/app/binding_capture.hpp"
#include "src/unbound/config/game_config_fields.hpp"

namespace unbound::app {

namespace {

std::array<KeyPickerStep, 12> const& essentialsTable() {
    static std::array<KeyPickerStep, 12> const k_steps = {{
        {"bind_move_forward", "Move forward", "Moves you forward."},
        {"bind_move_back", "Move backward", "Moves you backward."},
        {"bind_move_left", "Move left", "Moves you left."},
        {"bind_move_right", "Move right", "Moves you right."},
        {"bind_up_jump", "Jump / jet up", "Jump on the ground, jet upward while jetting."},
        {"bind_ski_down", "Ski / jet down", "Ski on the ground, jet downward while jetting."},
        {"bind_jet", "Jet", "Hold to jet -- costs energy."},
        {"bind_fire", "Fire", "Fires the weapon in your hand."},
        {"bind_weapon_slot_1", "Weapon slot 1", "Selects your first weapon slot."},
        {"bind_weapon_slot_2", "Weapon slot 2", "Selects your second weapon slot."},
        {"bind_throw", "Throw grenade",
         "You hold a limited supply -- hold to cook it, release to throw."},
        {"bind_melee", "Melee", "A direct-use swing, always ready."},
    }};
    return k_steps;
}

std::array<KeyPickerStep, 13> const& extrasTable() {
    static std::array<KeyPickerStep, 13> const k_steps = {{
        {"bind_weapon_slot_3", "Weapon slot 3", "Selects your third weapon slot."},
        {"bind_weapon_slot_4", "Weapon slot 4", "Selects your fourth weapon slot."},
        {"bind_weapon_last", "Last weapon", "Switches back to your previously held weapon."},
        {"bind_toggle_view", "Toggle first/third person",
         "Switches between first- and third-person view (3D, local play only)."},
        // ISSUE 26-10-25-15 Decide: should the key walkthrough still ask the side-view and zoom-out
        // keys?
        {"bind_toggle_slice_view", "Toggle slice view",
         "Switches between the classic slice view and mouselook."},
        {"bind_respawn", "Respawn", "Kills your current body and opens the map/loadout picker."},
        {"bind_map", "Map / loadout picker", "Opens the map and loadout picker without dying."},
        {"bind_loadout_screen", "Loadout screen", "Opens the loadout screen."},
        {"bind_chat", "Chat (all)", "Opens chat, sent to everyone."},
        {"bind_chat_team", "Chat (team)", "Opens chat, sent to your team only."},
        {"bind_fov_hold_in", "Zoom in", "Holds a narrower field of view while pressed."},
        {"bind_fov_hold_out", "Zoom out", "Holds a wider field of view while pressed."},
        {"bind_screenshot", "Screenshot", "Saves a screenshot to your screenshot folder."},
    }};
    return k_steps;
}

KeyPickerStep const* stepForConfigKey(std::string_view config_key) {
    for (KeyPickerStep const& step : essentialsTable()) {
        if (step.config_key == config_key) return &step;
    }
    for (KeyPickerStep const& step : extrasTable()) {
        if (step.config_key == config_key) return &step;
    }
    return nullptr;
}

GameConfig::Binding* bindingForConfigKey(GameConfig* config, std::string_view config_key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != config_key) continue;
        if (auto const* binding_field = std::get_if<BindingField>(&field.spec)) {
            return &(config->*(binding_field->member));
        }
        return nullptr;
    }
    return nullptr;
}

// Every field of ConfigSection::k_input, copied whole from `src` onto `dst` -- the "keep the
// recommended keys" answer, which resets input to schema defaults (every field type, not just
// the bindings).
void copyInputDomain(GameConfig const& src, GameConfig* dst) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input) continue;
        std::visit(
            [&](auto const& spec) {
                using Field = std::decay_t<decltype(spec)>;
                if constexpr (std::is_same_v<Field, ColorField>) {
                    dst->*spec.r = src.*spec.r;
                    dst->*spec.g = src.*spec.g;
                    dst->*spec.b = src.*spec.b;
                } else {
                    dst->*spec.member = src.*spec.member;
                }
            },
            field.spec);
    }
}

// k_essentials -> k_offer_rest at its own end; k_rest -> k_done at its own end. No-op in any
// other stage.
void advanceStep(KeyPickerState* state) {
    if (state->stage == KeyPickerStage::k_essentials) {
        if (state->index + 1 < essentialsTable().size()) {
            ++state->index;
        } else {
            state->stage = KeyPickerStage::k_offer_rest;
            state->index = 0;
        }
    } else if (state->stage == KeyPickerStage::k_rest) {
        if (state->index + 1 < extrasTable().size()) {
            ++state->index;
        } else {
            state->stage = KeyPickerStage::k_done;
            state->index = 0;
        }
    }
}

}  // namespace

std::span<KeyPickerStep const> keyPickerEssentials() { return essentialsTable(); }

std::span<KeyPickerStep const> keyPickerExtras() { return extrasTable(); }

KeyPickerStep const* keyPickerCurrentStep(KeyPickerState const& state) {
    if (state.stage == KeyPickerStage::k_essentials) {
        auto const& table = essentialsTable();
        return state.index < table.size() ? &table[state.index] : nullptr;
    }
    if (state.stage == KeyPickerStage::k_rest) {
        auto const& table = extrasTable();
        return state.index < table.size() ? &table[state.index] : nullptr;
    }
    return nullptr;
}

bool keyPickerCapturing(KeyPickerState const& state) {
    return state.stage == KeyPickerStage::k_essentials || state.stage == KeyPickerStage::k_rest;
}

bool keyPickerOpen(KeyPickerState const& state) {
    return state.stage != KeyPickerStage::k_idle && state.stage != KeyPickerStage::k_done;
}

void keyPickerBegin(KeyPickerState* state) {
    if (state == nullptr) return;
    *state = KeyPickerState{};
    state->stage = KeyPickerStage::k_offer;
}

void keyPickerAnswerOffer(KeyPickerState* state, GameConfig* config, bool choose_own) {
    if (state == nullptr || config == nullptr) return;
    if (state->stage != KeyPickerStage::k_offer) return;
    state->stolen_from.clear();
    if (!choose_own) {
        copyInputDomain(GameConfig{}, config);
        state->stage = KeyPickerStage::k_done;
        state->index = 0;
        return;
    }
    state->stage = KeyPickerStage::k_essentials;
    state->index = 0;
}

void keyPickerAnswerOfferRest(KeyPickerState* state, bool set_rest) {
    if (state == nullptr) return;
    if (state->stage != KeyPickerStage::k_offer_rest) return;
    state->stolen_from.clear();
    state->stage = set_rest ? KeyPickerStage::k_rest : KeyPickerStage::k_done;
    state->index = 0;
}

void keyPickerAssign(KeyPickerState* state, GameConfig* config, std::string_view key_name) {
    if (state == nullptr || config == nullptr) return;
    if (!keyPickerCapturing(*state)) return;
    if (key_name.empty()) return;
    KeyPickerStep const* current = keyPickerCurrentStep(*state);
    if (current == nullptr) return;

    std::string stolen_from;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input) continue;
        auto const* binding_field = std::get_if<BindingField>(&field.spec);
        if (binding_field == nullptr) continue;
        GameConfig::Binding& binding = config->*(binding_field->member);
        bool const had_primary = binding.primary == key_name;
        bool const had_secondary = binding.secondary == key_name;
        if (had_primary) binding.primary.clear();
        if (had_secondary) binding.secondary.clear();
        if ((had_primary || had_secondary) && stolen_from.empty() &&
            field.key != current->config_key) {
            if (KeyPickerStep const* stolen_step = stepForConfigKey(field.key)) {
                stolen_from = std::string(stolen_step->title);
            }
        }
    }
    state->stolen_from = stolen_from;

    GameConfig::Binding* target = bindingForConfigKey(config, current->config_key);
    if (target != nullptr) {
        target->primary = std::string(key_name);
        target->secondary.clear();
    }

    advanceStep(state);
}

void keyPickerKeep(KeyPickerState* state) {
    if (state == nullptr) return;
    if (!keyPickerCapturing(*state)) return;
    state->stolen_from.clear();
    advanceStep(state);
}

void keyPickerBack(KeyPickerState* state) {
    if (state == nullptr) return;
    if (!keyPickerCapturing(*state)) return;
    state->stolen_from.clear();
    if (state->stage == KeyPickerStage::k_essentials) {
        if (state->index == 0) {
            state->stage = KeyPickerStage::k_offer;
        } else {
            --state->index;
        }
    } else if (state->stage == KeyPickerStage::k_rest) {
        if (state->index == 0) {
            state->stage = KeyPickerStage::k_offer_rest;
        } else {
            --state->index;
        }
    }
}

bool feedKeyPickerEvent(KeyPickerState* state, GameConfig* config, SDL_Event const& event) {
    if (state == nullptr || config == nullptr) return false;
    if (!keyPickerCapturing(*state)) return false;
    BindingCapture const capture = captureBinding(event);
    switch (capture.kind) {
        case BindingCaptureKind::k_assign:
            keyPickerAssign(state, config, capture.name);
            return true;
        case BindingCaptureKind::k_cancel:
            keyPickerKeep(state);
            return true;
        case BindingCaptureKind::k_clear:
            keyPickerBack(state);
            return true;
        case BindingCaptureKind::k_none:
            return false;
    }
    return false;
}

}  // namespace unbound::app
