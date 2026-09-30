#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "src/unbound/config/game_config.hpp"

// The tutorial's key-setup walkthrough (PLAN-tutorial-key-setup): a small stage machine over
// GameConfig's input domain plus one SDL event at a time, with no rendering or SDL event pump of
// its own -- app/shell_panels.hpp draws it, main.cpp feeds it events and owns its state. Depends
// on config (the field table it walks) and app:binding_capture (the event-to-name reader it
// shares with the settings menu's capture widget).
namespace unbound::app {

/// \brief One action the tutorial's key walkthrough asks the player to press a key for.
struct KeyPickerStep {
    std::string_view config_key;  ///< A `fieldDescriptors()` key whose spec is a BindingField.
    std::string_view title;
    std::string_view detail;
};

/// \brief Where the walkthrough is.
/// \detail k_idle: not running. k_offer: the "keep the recommended keys / choose my own"
///   question. k_essentials and k_rest: capturing, `index` naming the step inside
///   keyPickerEssentials() / keyPickerExtras(). k_offer_rest: the "set the remaining keys too?"
///   question. k_done: finished -- the shell writes the config and closes the panel.
enum class KeyPickerStage : std::uint8_t {
    k_idle,
    k_offer,
    k_essentials,
    k_offer_rest,
    k_rest,
    k_done,
};

/// \brief The walkthrough's whole state. `stolen_from` is the title of the action a
///   just-assigned key was taken away from, for the panel's note; empty when the key was free.
struct KeyPickerState {
    KeyPickerStage stage = KeyPickerStage::k_idle;
    std::size_t index = 0;
    std::string stolen_from;
};

/// \brief The twelve essential actions, in ask order: bind_move_forward, bind_move_back,
///   bind_move_left, bind_move_right, bind_up_jump, bind_ski_down, bind_jet, bind_fire,
///   bind_weapon_slot_1, bind_weapon_slot_2, bind_throw, bind_melee.
/// \detail `detail` carries the one line the panel prints under the title -- the composite
///   binds say what they do in both states ("jump on the ground, jet upward while jetting" /
///   "ski on the ground, jet downward while jetting", `csvs/unbound - movement.csv`), jet says
///   it costs energy, the grenade says it is a limited supply you hold to cook, and melee says
///   it is always ready. Every `config_key` names a BindingField in the input domain.
[[nodiscard]] std::span<KeyPickerStep const> keyPickerEssentials();

/// \brief The thirteen further actions, in ask order: bind_weapon_slot_3, bind_weapon_slot_4,
///   bind_weapon_last, bind_toggle_view, bind_toggle_slice_view, bind_respawn, bind_map,
///   bind_loadout_screen, bind_chat, bind_chat_team, bind_fov_hold_in, bind_fov_hold_out,
///   bind_screenshot.
/// \detail Together with keyPickerEssentials() this is every action the shipped
///   `configs/default.input.cfg` binds, minus `bind_trajectory_preview` and `bind_marker_laser`
///   (PLAN-trajectory-preview keeps them out of the walkthrough), minus the four development
///   time-scale bindings `bind_time_faster`, `bind_time_slower`, `bind_time_reset` and
///   `bind_time_pause` (PLAN-dev-time-scale), minus the two replay keys `bind_replay_record` and
///   `bind_replay_save_ring` (PLAN-replay-recording), minus the four replay playback jumps
///   `bind_replay_back`, `bind_replay_forward`, `bind_replay_start` and `bind_replay_end`
///   (PLAN-replay-playback), minus the ten spectator camera keys `bind_spec_next_team_1`,
///   `bind_spec_next_team_2`, `bind_spec_prev_team_1`, `bind_spec_prev_team_2`,
///   `bind_spec_top_view`, `bind_spec_first_person`, `bind_spec_third_person`,
///   `bind_spec_freelook`, `bind_spec_toggle_free` and `bind_spec_next`
///   (PLAN-spectator-cameras), minus `bind_spawn_now` (PLAN-kill-cam), minus the nine loadout
///   picks `bind_loadout_1` ... `bind_loadout_9` (PLAN-numpad-loadouts-and-flag-unearth), and minus
///   `bind_open_menu`: Escape
///   is the walkthrough's own "keep this key" answer, so asking for it would make the question
///   unanswerable. The menu key stays whatever the config says and is editable in the settings menu
///   like any other.
[[nodiscard]] std::span<KeyPickerStep const> keyPickerExtras();

/// \brief The step `state` is asking for, or nullptr when `state.stage` is not a capturing
///   stage or `state.index` is out of that stage's range.
[[nodiscard]] KeyPickerStep const* keyPickerCurrentStep(KeyPickerState const& state);

/// \brief Whether the walkthrough owns the keyboard right now (stage k_essentials or k_rest):
///   the shell must route every key/mouse/wheel event to feedKeyPickerEvent and to nothing else.
[[nodiscard]] bool keyPickerCapturing(KeyPickerState const& state);

/// \brief Whether the walkthrough owns the screen at all: any stage but k_idle and k_done.
///   The shell's modal gates (sim input, mouse capture, the settings/loadout/chat keys) read this.
[[nodiscard]] bool keyPickerOpen(KeyPickerState const& state);

/// \brief Starts the walkthrough at its first question (stage k_offer, index 0, no steal note).
/// \pre `state != nullptr`. Call once, on the rising edge of `TutorialView::awaiting_keys`.
void keyPickerBegin(KeyPickerState* state);

/// \brief Answers the k_offer question.
/// \detail `choose_own == false` copies the whole `input` domain of a default-constructed
///   `GameConfig` onto `config` -- the recommended keys exactly as shipped, discarding whatever
///   the player had -- and jumps to k_done. `choose_own == true` enters k_essentials at index 0
///   and changes no binding. No-op unless `state->stage == k_offer`.
/// \pre `state != nullptr && config != nullptr`.
void keyPickerAnswerOffer(KeyPickerState* state, GameConfig* config, bool choose_own);

/// \brief Answers the k_offer_rest question: `true` enters k_rest at index 0, `false` jumps to
///   k_done leaving every extra action bound as it already is. No-op unless
///   `state->stage == k_offer_rest`.
/// \pre `state != nullptr`.
void keyPickerAnswerOfferRest(KeyPickerState* state, bool set_rest);

/// \brief Binds `key_name` to the current step and advances one step.
/// \detail First clears `key_name` (exact, case-sensitive match) from BOTH slots of EVERY
///   BindingField in the input domain, so the walkthrough can never leave one key on two
///   actions; the title of the first step it was taken from -- searched over
///   keyPickerEssentials() then keyPickerExtras() -- lands in `state->stolen_from`, which is
///   cleared when the key was free or belonged to an action the walkthrough does not list.
///   Then writes `key_name` into the step's binding as `primary` and clears its `secondary`.
///   Advancing past the last essential enters k_offer_rest (index 0); past the last extra
///   enters k_done.
/// \pre `state != nullptr && config != nullptr`, `keyPickerCapturing(*state)`, and `key_name`
///   non-empty. A violated precondition is a no-op: nothing is written and the stage stands.
void keyPickerAssign(KeyPickerState* state, GameConfig* config, std::string_view key_name);

/// \brief Advances one step without touching any binding -- the player answered "keep what I
///   have" (Escape). Same stage transitions as keyPickerAssign; clears `stolen_from`.
/// \pre `state != nullptr`. A call while `!keyPickerCapturing(*state)` is a no-op.
void keyPickerKeep(KeyPickerState* state);

/// \brief Steps back one question, leaving every binding as it is (a key already assigned stays
///   assigned; the player simply gets asked again).
/// \detail At index 0 of k_essentials it returns to k_offer; at index 0 of k_rest it returns to
///   k_offer_rest. Clears `stolen_from`.
/// \pre `state != nullptr`. A call while `!keyPickerCapturing(*state)` is a no-op.
void keyPickerBack(KeyPickerState* state);

/// \brief Routes one SDL event into the walkthrough.
/// \detail `captureBinding` (app/binding_capture.hpp) decides: k_assign -> keyPickerAssign,
///   k_cancel (Escape) -> keyPickerKeep, k_clear (Backspace) -> keyPickerBack, k_none -> nothing.
///   Note the deliberate difference from the settings menu's capture widget, where Escape
///   cancels and Backspace clears the slot: the walkthrough has no "unbound" answer, so its two
///   control keys mean "keep this one" and "go back one".
///   Returns true when the event was consumed, so the shell drops it before its own key handlers.
/// \pre `state != nullptr && config != nullptr`. A call while `!keyPickerCapturing(*state)`
///   returns false and changes nothing.
[[nodiscard]] bool feedKeyPickerEvent(KeyPickerState* state, GameConfig* config,
                                      SDL_Event const& event);

}  // namespace unbound::app
