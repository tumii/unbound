#include "src/unbound/app/key_picker.hpp"

#include <gtest/gtest.h>

#include <array>
#include <set>
#include <string>
#include <string_view>
#include <variant>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"

// key_picker.hpp's own contract: the walkthrough's two step tables, its stage machine
// (keyPickerBegin/AnswerOffer/AnswerOfferRest/Assign/Keep/Back), and feedKeyPickerEvent's
// dispatch on top of app:binding_capture.
namespace unbound::app {
namespace {

bool isInputBindingFieldKey(std::string_view key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == key) {
            return field.section == ConfigSection::k_input &&
                   std::holds_alternative<BindingField>(field.spec);
        }
    }
    return false;
}

// -- keyPickerEssentials / keyPickerExtras: table shape ---------------------------------------

TEST(KeyPickerTableTest, EssentialsHasTwelveRowsEachNamingAnInputBindingField) {
    std::span<KeyPickerStep const> const steps = keyPickerEssentials();
    ASSERT_EQ(steps.size(), 12u);
    for (KeyPickerStep const& step : steps) {
        EXPECT_TRUE(isInputBindingFieldKey(step.config_key)) << step.config_key;
    }
}

TEST(KeyPickerTableTest, ExtrasHasThirteenRowsEachNamingAnInputBindingField) {
    std::span<KeyPickerStep const> const steps = keyPickerExtras();
    ASSERT_EQ(steps.size(), 13u);
    for (KeyPickerStep const& step : steps) {
        EXPECT_TRUE(isInputBindingFieldKey(step.config_key)) << step.config_key;
    }
}

TEST(KeyPickerTableTest, EssentialsAreInTheDocumentedAskOrder) {
    std::array<std::string_view, 12> const expected = {
        "bind_move_forward",  "bind_move_back",     "bind_move_left", "bind_move_right",
        "bind_up_jump",       "bind_ski_down",      "bind_jet",       "bind_fire",
        "bind_weapon_slot_1", "bind_weapon_slot_2", "bind_throw",     "bind_melee"};
    std::span<KeyPickerStep const> const steps = keyPickerEssentials();
    ASSERT_EQ(steps.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(steps[i].config_key, expected[i]) << i;
    }
}

TEST(KeyPickerTableTest, ExtrasAreInTheDocumentedAskOrder) {
    std::array<std::string_view, 13> const expected = {
        "bind_weapon_slot_3", "bind_weapon_slot_4",     "bind_weapon_last",
        "bind_toggle_view",   "bind_toggle_slice_view", "bind_respawn",
        "bind_map",           "bind_loadout_screen",    "bind_chat",
        "bind_chat_team",     "bind_fov_hold_in",       "bind_fov_hold_out",
        "bind_screenshot"};
    std::span<KeyPickerStep const> const steps = keyPickerExtras();
    ASSERT_EQ(steps.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(steps[i].config_key, expected[i]) << i;
    }
}

TEST(KeyPickerTableTest, TheTwentyFiveConfigKeysAreDistinctAndExcludeBindOpenMenu) {
    std::set<std::string_view> keys;
    for (KeyPickerStep const& s : keyPickerEssentials()) keys.insert(s.config_key);
    for (KeyPickerStep const& s : keyPickerExtras()) keys.insert(s.config_key);
    EXPECT_EQ(keys.size(), 25u) << "a config_key repeats across essentials/extras";
    EXPECT_EQ(keys.count("bind_open_menu"), 0u);
}

// Acceptance criterion: the union of the 25 config_keys plus bind_open_menu and bind_reload
// equals exactly the set of input-domain BindingFields that are non-empty (primary or secondary)
// in a default-constructed GameConfig -- so a future default binding cannot silently fall out of
// the walkthrough. bind_reload (PLAN-impaler) is deliberately excluded from the walkthrough
// itself (like bind_open_menu) -- see that plan's Scope, "Out"; so are bind_trajectory_preview
// and bind_marker_laser (PLAN-trajectory-preview's Scope, "Out"), and the four development
// time-scale bindings (PLAN-dev-time-scale), the two replay keys (PLAN-replay-recording), and the
// four replay playback jumps (PLAN-replay-playback), and the ten spectator camera keys
// (PLAN-spectator-cameras), and the nine loadout picks (PLAN-numpad-loadouts-and-flag-unearth).
TEST(KeyPickerTableTest, TheTwentyFiveKeysPlusBindOpenMenuEqualEveryDefaultBoundInputBinding) {
    std::set<std::string_view> walkthrough_keys;
    for (KeyPickerStep const& s : keyPickerEssentials()) walkthrough_keys.insert(s.config_key);
    for (KeyPickerStep const& s : keyPickerExtras()) walkthrough_keys.insert(s.config_key);
    walkthrough_keys.insert("bind_open_menu");
    walkthrough_keys.insert("bind_reload");
    walkthrough_keys.insert("bind_trajectory_preview");
    walkthrough_keys.insert("bind_marker_laser");
    walkthrough_keys.insert("bind_time_faster");
    walkthrough_keys.insert("bind_time_slower");
    walkthrough_keys.insert("bind_time_reset");
    walkthrough_keys.insert("bind_time_pause");
    walkthrough_keys.insert("bind_replay_record");
    walkthrough_keys.insert("bind_replay_save_ring");
    walkthrough_keys.insert("bind_replay_back");
    walkthrough_keys.insert("bind_replay_forward");
    walkthrough_keys.insert("bind_replay_start");
    walkthrough_keys.insert("bind_replay_end");
    walkthrough_keys.insert("bind_spec_next_team_1");
    walkthrough_keys.insert("bind_spec_next_team_2");
    walkthrough_keys.insert("bind_spec_prev_team_1");
    walkthrough_keys.insert("bind_spec_prev_team_2");
    walkthrough_keys.insert("bind_spec_top_view");
    walkthrough_keys.insert("bind_spec_first_person");
    walkthrough_keys.insert("bind_spec_third_person");
    walkthrough_keys.insert("bind_spec_freelook");
    walkthrough_keys.insert("bind_spec_toggle_free");
    walkthrough_keys.insert("bind_spec_next");
    walkthrough_keys.insert("bind_spawn_now");
    walkthrough_keys.insert("bind_loadout_1");
    walkthrough_keys.insert("bind_loadout_2");
    walkthrough_keys.insert("bind_loadout_3");
    walkthrough_keys.insert("bind_loadout_4");
    walkthrough_keys.insert("bind_loadout_5");
    walkthrough_keys.insert("bind_loadout_6");
    walkthrough_keys.insert("bind_loadout_7");
    walkthrough_keys.insert("bind_loadout_8");
    walkthrough_keys.insert("bind_loadout_9");

    GameConfig const defaults;
    std::set<std::string_view> default_bound_input_bindings;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input) continue;
        auto const* binding_field = std::get_if<BindingField>(&field.spec);
        if (binding_field == nullptr) continue;
        GameConfig::Binding const& binding = defaults.*(binding_field->member);
        if (!binding.primary.empty() || !binding.secondary.empty()) {
            default_bound_input_bindings.insert(field.key);
        }
    }
    EXPECT_EQ(walkthrough_keys, default_bound_input_bindings);
}

// -- keyPickerCurrentStep / keyPickerCapturing / keyPickerOpen: every stage -------------------

TEST(KeyPickerQueryTest, IdleIsNeitherCapturingNorOpenAndHasNoCurrentStep) {
    KeyPickerState state;
    EXPECT_EQ(state.stage, KeyPickerStage::k_idle);
    EXPECT_FALSE(keyPickerCapturing(state));
    EXPECT_FALSE(keyPickerOpen(state));
    EXPECT_EQ(keyPickerCurrentStep(state), nullptr);
}

TEST(KeyPickerQueryTest, OfferIsOpenButNotCapturingAndHasNoCurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer;
    EXPECT_FALSE(keyPickerCapturing(state));
    EXPECT_TRUE(keyPickerOpen(state));
    EXPECT_EQ(keyPickerCurrentStep(state), nullptr);
}

TEST(KeyPickerQueryTest, EssentialsIsOpenAndCapturingWithACurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 3;
    EXPECT_TRUE(keyPickerCapturing(state));
    EXPECT_TRUE(keyPickerOpen(state));
    KeyPickerStep const* step = keyPickerCurrentStep(state);
    ASSERT_NE(step, nullptr);
    EXPECT_EQ(step->config_key, keyPickerEssentials()[3].config_key);
}

TEST(KeyPickerQueryTest, EssentialsOutOfRangeIndexHasNoCurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = keyPickerEssentials().size();
    EXPECT_EQ(keyPickerCurrentStep(state), nullptr);
}

TEST(KeyPickerQueryTest, OfferRestIsOpenButNotCapturingAndHasNoCurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer_rest;
    EXPECT_FALSE(keyPickerCapturing(state));
    EXPECT_TRUE(keyPickerOpen(state));
    EXPECT_EQ(keyPickerCurrentStep(state), nullptr);
}

TEST(KeyPickerQueryTest, RestIsOpenAndCapturingWithACurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_rest;
    state.index = 1;
    EXPECT_TRUE(keyPickerCapturing(state));
    EXPECT_TRUE(keyPickerOpen(state));
    KeyPickerStep const* step = keyPickerCurrentStep(state);
    ASSERT_NE(step, nullptr);
    EXPECT_EQ(step->config_key, keyPickerExtras()[1].config_key);
}

TEST(KeyPickerQueryTest, DoneIsNeitherCapturingNorOpen) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_done;
    EXPECT_FALSE(keyPickerCapturing(state));
    EXPECT_FALSE(keyPickerOpen(state));
    EXPECT_EQ(keyPickerCurrentStep(state), nullptr);
}

// -- keyPickerBegin --------------------------------------------------------------------------

TEST(KeyPickerBeginTest, StartsAtOfferIndexZeroWithNoStolenNote) {
    KeyPickerState state;
    state.index = 7;
    state.stolen_from = "leftover";
    keyPickerBegin(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
    EXPECT_EQ(state.index, 0u);
    EXPECT_TRUE(state.stolen_from.empty());
}

// -- keyPickerAnswerOffer --------------------------------------------------------------------

TEST(KeyPickerAnswerOfferTest, FalseCopiesTheWholeDefaultInputDomainAndReachesDone) {
    KeyPickerState state;
    keyPickerBegin(&state);
    GameConfig config;
    config.bind_melee = GameConfig::Binding{"CustomKey", ""};
    config.player_name = "Someone";  // a non-input field, must survive untouched

    keyPickerAnswerOffer(&state, &config, /*choose_own=*/false);

    EXPECT_EQ(state.stage, KeyPickerStage::k_done);
    GameConfig const defaults;
    EXPECT_EQ(config.bind_melee.primary, defaults.bind_melee.primary);
    EXPECT_EQ(config.bind_melee.secondary, defaults.bind_melee.secondary);
    EXPECT_EQ(config.bind_move_forward.primary, defaults.bind_move_forward.primary);
    EXPECT_EQ(config.player_name, "Someone") << "a non-input field must not be touched";
}

TEST(KeyPickerAnswerOfferTest, TrueEntersEssentialsIndexZeroAndTouchesNoBinding) {
    KeyPickerState state;
    keyPickerBegin(&state);
    GameConfig config;
    config.bind_melee = GameConfig::Binding{"CustomKey", ""};

    keyPickerAnswerOffer(&state, &config, /*choose_own=*/true);

    EXPECT_EQ(state.stage, KeyPickerStage::k_essentials);
    EXPECT_EQ(state.index, 0u);
    EXPECT_EQ(config.bind_melee.primary, "CustomKey") << "must not touch any binding";
}

TEST(KeyPickerAnswerOfferTest, NoOpUnlessStageIsOffer) {
    KeyPickerState state;  // stage k_idle
    GameConfig config;
    GameConfig const before = config;
    keyPickerAnswerOffer(&state, &config, /*choose_own=*/true);
    EXPECT_EQ(state.stage, KeyPickerStage::k_idle);
    EXPECT_EQ(config.bind_move_forward.primary, before.bind_move_forward.primary);
}

// -- keyPickerAnswerOfferRest -----------------------------------------------------------------

TEST(KeyPickerAnswerOfferRestTest, FalseJumpsToDone) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer_rest;
    keyPickerAnswerOfferRest(&state, /*set_rest=*/false);
    EXPECT_EQ(state.stage, KeyPickerStage::k_done);
}

TEST(KeyPickerAnswerOfferRestTest, TrueEntersRestAtIndexZero) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer_rest;
    keyPickerAnswerOfferRest(&state, /*set_rest=*/true);
    EXPECT_EQ(state.stage, KeyPickerStage::k_rest);
    EXPECT_EQ(state.index, 0u);
}

TEST(KeyPickerAnswerOfferRestTest, NoOpUnlessStageIsOfferRest) {
    KeyPickerState state;  // stage k_idle
    keyPickerAnswerOfferRest(&state, /*set_rest=*/true);
    EXPECT_EQ(state.stage, KeyPickerStage::k_idle);
}

// -- keyPickerAssign: walking every essential then every extra --------------------------------

TEST(KeyPickerAssignTest, WalkingAllTwelveEssentialsReachesOfferRest) {
    KeyPickerState state;
    keyPickerBegin(&state);
    GameConfig config;
    keyPickerAnswerOffer(&state, &config, /*choose_own=*/true);

    for (std::size_t i = 0; i < keyPickerEssentials().size(); ++i) {
        ASSERT_EQ(state.stage, KeyPickerStage::k_essentials) << i;
        ASSERT_EQ(state.index, i) << i;
        std::string const key_name = "EssentialKey" + std::to_string(i);
        keyPickerAssign(&state, &config, key_name);
    }
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer_rest);
    EXPECT_EQ(state.index, 0u);
}

TEST(KeyPickerAssignTest, WalkingAllThirteenExtrasReachesDone) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_rest;
    state.index = 0;
    GameConfig config;

    for (std::size_t i = 0; i < keyPickerExtras().size(); ++i) {
        ASSERT_EQ(state.stage, KeyPickerStage::k_rest) << i;
        ASSERT_EQ(state.index, i) << i;
        std::string const key_name = "ExtraKey" + std::to_string(i);
        keyPickerAssign(&state, &config, key_name);
    }
    EXPECT_EQ(state.stage, KeyPickerStage::k_done);
}

TEST(KeyPickerAssignTest, AssignsPrimaryAndClearsSecondaryOfTheCurrentStep) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 4;  // bind_up_jump, default "Up" / "Left Ctrl"
    GameConfig config;
    ASSERT_EQ(keyPickerEssentials()[4].config_key, "bind_up_jump");

    keyPickerAssign(&state, &config, "NewJumpKey");

    EXPECT_EQ(config.bind_up_jump.primary, "NewJumpKey");
    EXPECT_TRUE(config.bind_up_jump.secondary.empty());
    EXPECT_EQ(state.index, 5u);
}

// -- Duplicate handling (test contract's own example) -----------------------------------------

// Fields other than `exclude` in the input domain, scanned for whether any still carries
// `key_name` in either slot.
bool anyOtherInputFieldHolds(GameConfig const& config, std::string_view key_name,
                             std::string_view exclude) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input || field.key == exclude) continue;
        auto const* binding_field = std::get_if<BindingField>(&field.spec);
        if (binding_field == nullptr) continue;
        GameConfig::Binding const& binding = config.*(binding_field->member);
        if (binding.primary == key_name || binding.secondary == key_name) return true;
    }
    return false;
}

TEST(KeyPickerAssignTest, BindingTheSameKeyToASecondActionStealsItFromTheFirst) {
    KeyPickerState state;
    keyPickerBegin(&state);
    GameConfig config;
    keyPickerAnswerOffer(&state, &config, /*choose_own=*/true);

    // bind_move_left is essentials[2].
    ASSERT_EQ(keyPickerEssentials()[2].config_key, "bind_move_left");
    ASSERT_EQ(state.index, 0u);
    keyPickerAssign(&state, &config, "AK");  // index 0 (forward)
    keyPickerAssign(&state, &config, "BK");  // index 1 (back)
    ASSERT_EQ(state.index, 2u);
    keyPickerAssign(&state, &config, "K");  // index 2: bind_move_left <- "K"
    ASSERT_EQ(config.bind_move_left.primary, "K");
    ASSERT_EQ(state.index, 3u);

    // Walk (keep, not assign) up to bind_fire (essentials[7]) without disturbing "K".
    ASSERT_EQ(keyPickerEssentials()[7].config_key, "bind_fire");
    while (state.index < 7) keyPickerKeep(&state);
    ASSERT_EQ(state.index, 7u);
    ASSERT_EQ(config.bind_move_left.primary, "K") << "keeping other steps must not touch K";

    keyPickerAssign(&state, &config, "K");  // index 7: bind_fire <- "K", stolen from move_left

    EXPECT_TRUE(config.bind_move_left.primary.empty()) << "move-left must end unbound";
    EXPECT_TRUE(config.bind_move_left.secondary.empty());
    EXPECT_EQ(config.bind_fire.primary, "K");
    EXPECT_EQ(state.stolen_from, keyPickerEssentials()[2].title);
    EXPECT_FALSE(anyOtherInputFieldHolds(config, "K", "bind_fire"))
        << "K must live on bind_fire and nowhere else";
}

// -- Precondition violations: no-ops -----------------------------------------------------------

TEST(KeyPickerAssignTest, EmptyKeyNameIsANoOp) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 0;
    GameConfig config;
    GameConfig::Binding const before = config.bind_move_forward;
    keyPickerAssign(&state, &config, "");
    EXPECT_EQ(state.stage, KeyPickerStage::k_essentials);
    EXPECT_EQ(state.index, 0u);
    EXPECT_EQ(config.bind_move_forward.primary, before.primary);
    EXPECT_EQ(config.bind_move_forward.secondary, before.secondary);
}

TEST(KeyPickerAssignTest, CallDuringOfferStageIsANoOp) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer;
    GameConfig config;
    GameConfig const before = config;
    keyPickerAssign(&state, &config, "SomeKey");
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
    EXPECT_EQ(config.bind_move_forward.primary, before.bind_move_forward.primary);
}

// -- keyPickerKeep -----------------------------------------------------------------------------

TEST(KeyPickerKeepTest, LeavesTheCurrentBindingByteIdenticalButAdvances) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 0;
    state.stolen_from = "leftover note";
    GameConfig config;
    GameConfig::Binding const before = config.bind_move_forward;

    keyPickerKeep(&state);

    EXPECT_EQ(config.bind_move_forward.primary, before.primary);
    EXPECT_EQ(config.bind_move_forward.secondary, before.secondary);
    EXPECT_EQ(state.index, 1u);
    EXPECT_TRUE(state.stolen_from.empty());
}

TEST(KeyPickerKeepTest, NoOpWhileNotCapturing) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer;
    keyPickerKeep(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
}

TEST(KeyPickerKeepTest, PastTheLastEssentialEntersOfferRest) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = keyPickerEssentials().size() - 1;
    keyPickerKeep(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer_rest);
}

TEST(KeyPickerKeepTest, PastTheLastExtraEntersDone) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_rest;
    state.index = keyPickerExtras().size() - 1;
    keyPickerKeep(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_done);
}

// -- keyPickerBack -----------------------------------------------------------------------------

TEST(KeyPickerBackTest, AtIndexZeroOfEssentialsReturnsToOffer) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 0;
    state.stolen_from = "note";
    keyPickerBack(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
    EXPECT_TRUE(state.stolen_from.empty());
}

TEST(KeyPickerBackTest, AtIndexZeroOfRestReturnsToOfferRest) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_rest;
    state.index = 0;
    keyPickerBack(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer_rest);
}

TEST(KeyPickerBackTest, AtIndexThreeStepsBackOneWithinTheSameStage) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 3;
    keyPickerBack(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_essentials);
    EXPECT_EQ(state.index, 2u);
}

TEST(KeyPickerBackTest, LeavesAnAlreadyAssignedBindingAsIs) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_essentials;
    state.index = 1;
    GameConfig config;
    config.bind_move_forward = GameConfig::Binding{"AlreadySet", ""};
    keyPickerBack(&state);
    EXPECT_EQ(config.bind_move_forward.primary, "AlreadySet");
}

TEST(KeyPickerBackTest, NoOpWhileNotCapturing) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer;
    keyPickerBack(&state);
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
}

// -- feedKeyPickerEvent -------------------------------------------------------------------------

SDL_Event keyDownEvent(SDL_Scancode scancode) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = scancode;
    return event;
}

TEST(FeedKeyPickerEventTest, AssignsCancelsAndGoesBackPerCaptureBindingsDispatch) {
    KeyPickerState state;
    keyPickerBegin(&state);
    GameConfig config;
    keyPickerAnswerOffer(&state, &config, /*choose_own=*/true);
    ASSERT_EQ(state.stage, KeyPickerStage::k_essentials);
    ASSERT_EQ(state.index, 0u);

    // A named key assigns and advances.
    EXPECT_TRUE(feedKeyPickerEvent(&state, &config, keyDownEvent(SDL_SCANCODE_G)));
    EXPECT_EQ(config.bind_move_forward.primary, SDL_GetScancodeName(SDL_SCANCODE_G));
    EXPECT_EQ(state.index, 1u);

    // Escape means "keep this one" here (unlike the settings menu's own capture widget).
    GameConfig::Binding const before = config.bind_move_back;
    EXPECT_TRUE(feedKeyPickerEvent(&state, &config, keyDownEvent(SDL_SCANCODE_ESCAPE)));
    EXPECT_EQ(config.bind_move_back.primary, before.primary);
    EXPECT_EQ(state.index, 2u);

    // Backspace means "go back one".
    EXPECT_TRUE(feedKeyPickerEvent(&state, &config, keyDownEvent(SDL_SCANCODE_BACKSPACE)));
    EXPECT_EQ(state.index, 1u);
}

TEST(FeedKeyPickerEventTest, ReturnsFalseAndChangesNothingWhileNotCapturing) {
    KeyPickerState state;
    state.stage = KeyPickerStage::k_offer;
    GameConfig config;
    GameConfig const before = config;
    EXPECT_FALSE(feedKeyPickerEvent(&state, &config, keyDownEvent(SDL_SCANCODE_G)));
    EXPECT_EQ(state.stage, KeyPickerStage::k_offer);
    EXPECT_EQ(config.bind_move_forward.primary, before.bind_move_forward.primary);
}

}  // namespace
}  // namespace unbound::app
