/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/controls.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;

bool level(ActionLevels const& levels, InputAction action) {
    return levels[static_cast<std::size_t>(action)];
}

class ControlsTest : public ::testing::Test {
   protected:
    ControlsTest() {
        m_config.fov_min_deg = 60;
        m_config.fov_deg = 90;
        m_config.fov_max_deg = 110;
        m_config.fov_step_deg = 5;
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        setBody(false);
        m_state = makeControlsState(m_config);
    }

    void setBody(bool has_body) {
        auto view = std::make_shared<SessionView>();
        view->local.has_body = has_body;
        view->tutorial = m_tutorial;
        m_in.view = view;
    }

    void setTutorial(std::optional<ui::TutorialView> tutorial) {
        m_tutorial = std::move(tutorial);
        setBody(m_in.view->local.has_body);
    }

    void look(double yaw_radians, double pitch_radians) {
        m_cameras.look_heading_yaw = yaw_radians;
        m_cameras.look_view_pitch = pitch_radians;
    }

    void hold(InputAction action, bool down = true) {
        m_in.levels[static_cast<std::size_t>(action)] = down;
    }

    [[nodiscard]] render::FovRange fovRange() const {
        return render::normalizeFovRange(m_config.fov_min_deg, m_config.fov_deg,
                                         m_config.fov_max_deg);
    }

    ControlsOutput frame() {
        ControlsOutput out = updateControls(m_state, m_in, m_cameras, m_context);
        m_in.now_ns += k_frame_ns;
        return out;
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    std::optional<ui::TutorialView> m_tutorial;
    FrameInputs m_in;
    CameraState m_cameras;
    ControlsContext m_context;
    ControlsState m_state;
};

// --- input_live and the modal gate ---

TEST_F(ControlsTest, PlayingWithoutModalIsLiveAndPassesLevels) {
    hold(InputAction::k_move_left);
    ControlsOutput const out = frame();
    EXPECT_TRUE(out.input_live);
    EXPECT_TRUE(level(out.levels, InputAction::k_move_left));
    EXPECT_TRUE(out.input.controls.move_left);
}

TEST_F(ControlsTest, EveryModalAndNonPlayingScreenKillsInput) {
    auto const expect_dead = [this](char const* what) {
        ControlsState fresh = makeControlsState(m_config);
        ControlsOutput const out = updateControls(fresh, m_in, m_cameras, m_context);
        EXPECT_FALSE(out.input_live) << what;
        EXPECT_EQ(out.levels, ActionLevels{}) << what;
        EXPECT_FALSE(out.input.controls.move_left) << what;
        EXPECT_FALSE(out.input.controls.fire_held) << what;
        EXPECT_FALSE(out.input.intents.fire_pressed) << what;
        EXPECT_FALSE(out.input.controls.laser_held) << what;
    };
    hold(InputAction::k_move_left);
    hold(InputAction::k_fire);
    hold(InputAction::k_marker_laser);

    ControlsContext const base = m_context;
    m_context.panels.settings_open = true;
    expect_dead("settings");
    m_context = base;
    m_context.chat_input_open = true;
    expect_dead("chat");
    m_context = base;
    m_context.panels.loadout_screen_open = true;
    expect_dead("loadout screen");
    m_context = base;
    m_context.panels.tutorial_dialog_open = true;
    expect_dead("tutorial dialog");
    m_context = base;
    m_context.panels.match_summary_focused = true;
    expect_dead("match summary");
    m_context = base;
    m_context.app_mode = AppMode::k_connecting;
    expect_dead("connecting");
    m_context = base;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    expect_dead("spawn select");
}

TEST_F(ControlsTest, DeadInputHidesThePreviewKey) {
    hold(InputAction::k_trajectory_preview);
    m_context.chat_input_open = true;
    EXPECT_FALSE(frame().trajectory_preview_on);
}

// --- weapon-select masking ---

TEST_F(ControlsTest, WatchingFunnelDropsWeaponSelectButKeepsMovement) {
    m_context.funnel_watching = true;
    InputAction const selects[] = {
        InputAction::k_weapon_slot_1,     InputAction::k_weapon_slot_2,
        InputAction::k_weapon_slot_3,     InputAction::k_weapon_slot_4,
        InputAction::k_weapon_slot_melee, InputAction::k_weapon_slot_arm,
        InputAction::k_weapon_next,       InputAction::k_weapon_prev,
        InputAction::k_weapon_last,
    };
    for (InputAction action : selects) hold(action);
    hold(InputAction::k_move_right);

    ControlsOutput const out = frame();
    EXPECT_TRUE(out.input_live);
    for (InputAction action : selects) {
        EXPECT_FALSE(level(out.levels, action)) << static_cast<int>(action);
    }
    EXPECT_FALSE(out.input.intents.select_slot.has_value());
    EXPECT_TRUE(level(out.levels, InputAction::k_move_right));
}

TEST_F(ControlsTest, PlayingWithoutWatchingKeepsWeaponSelect) {
    hold(InputAction::k_weapon_slot_melee);
    ControlsOutput const out = frame();
    EXPECT_TRUE(level(out.levels, InputAction::k_weapon_slot_melee));
    ASSERT_TRUE(out.input.intents.select_slot.has_value());
}

// --- the open large scoreboard ---

TEST_F(ControlsTest, TheLargeScoreboardDropsFireThrowAndMeleeAndKeepsEveryOtherLevel) {
    m_in.levels.fill(true);
    ControlsOutput const closed = frame();
    EXPECT_EQ(closed.levels, m_in.levels) << "nothing is dropped without the board";

    m_state = makeControlsState(m_config);
    m_context.panels.large_scoreboard_open = true;
    ActionLevels expected = m_in.levels;
    for (InputAction const action :
         {InputAction::k_fire, InputAction::k_throw, InputAction::k_melee_attack}) {
        expected[static_cast<std::size_t>(action)] = false;
    }
    ControlsOutput const open = frame();
    EXPECT_EQ(open.levels, expected);
    EXPECT_TRUE(open.input_live);
    EXPECT_FALSE(open.input.controls.fire_held);
    EXPECT_FALSE(open.input.intents.fire_pressed);
}

TEST_F(ControlsTest, MovementAndJetReachTheBodyUnderTheLargeScoreboard) {
    m_context.panels.large_scoreboard_open = true;
    hold(InputAction::k_move_left);
    hold(InputAction::k_jet);
    ControlsOutput const out = frame();
    EXPECT_TRUE(out.input.controls.move_left);
    EXPECT_TRUE(out.input.controls.jet_held);
}

// --- the body edge resets the key mapper ---

TEST_F(ControlsTest, JetDoubleTapWithinWindowDashesWithoutBodyChange) {
    hold(InputAction::k_move_left);
    hold(InputAction::k_jet);
    (void)frame();
    hold(InputAction::k_jet, false);
    (void)frame();
    hold(InputAction::k_jet);
    EXPECT_TRUE(frame().input.intents.dash_pressed);
}

TEST_F(ControlsTest, BodyChangeBetweenTapsForgetsTheFirstTap) {
    hold(InputAction::k_move_left);
    hold(InputAction::k_jet);
    (void)frame();
    hold(InputAction::k_jet, false);
    (void)frame();
    setBody(true);
    hold(InputAction::k_jet);
    EXPECT_FALSE(frame().input.intents.dash_pressed);
}

TEST_F(ControlsTest, HeldFireAcrossBodyChangeDoesNotFireAgain) {
    hold(InputAction::k_fire);
    EXPECT_TRUE(frame().input.intents.fire_pressed);
    setBody(true);
    EXPECT_FALSE(frame().input.intents.fire_pressed);
    hold(InputAction::k_fire, false);
    (void)frame();
    hold(InputAction::k_fire);
    EXPECT_TRUE(frame().input.intents.fire_pressed);
}

// --- hold or toggle: C and V ---

TEST_F(ControlsTest, TrajectoryPreviewHoldModeFollowsTheKey) {
    m_config.trajectory_preview_toggle = false;
    hold(InputAction::k_trajectory_preview);
    EXPECT_TRUE(frame().trajectory_preview_on);
    EXPECT_TRUE(frame().trajectory_preview_on);
    hold(InputAction::k_trajectory_preview, false);
    EXPECT_FALSE(frame().trajectory_preview_on);
}

TEST_F(ControlsTest, TrajectoryPreviewToggleModeFlipsOnEachPress) {
    m_config.trajectory_preview_toggle = true;
    hold(InputAction::k_trajectory_preview);
    EXPECT_TRUE(frame().trajectory_preview_on);
    EXPECT_TRUE(frame().trajectory_preview_on);  // held: no second flip
    hold(InputAction::k_trajectory_preview, false);
    EXPECT_TRUE(frame().trajectory_preview_on);
    hold(InputAction::k_trajectory_preview);
    EXPECT_FALSE(frame().trajectory_preview_on);
}

TEST_F(ControlsTest, MarkerLaserHoldModeDrivesLaserHeld) {
    m_config.marker_laser_toggle = false;
    hold(InputAction::k_marker_laser);
    EXPECT_TRUE(frame().input.controls.laser_held);
    hold(InputAction::k_marker_laser, false);
    EXPECT_FALSE(frame().input.controls.laser_held);
}

TEST_F(ControlsTest, MarkerLaserToggleModeLatchesAcrossRelease) {
    m_config.marker_laser_toggle = true;
    hold(InputAction::k_marker_laser);
    EXPECT_TRUE(frame().input.controls.laser_held);
    hold(InputAction::k_marker_laser, false);
    EXPECT_TRUE(frame().input.controls.laser_held);
    hold(InputAction::k_marker_laser);
    EXPECT_FALSE(frame().input.controls.laser_held);
}

TEST_F(ControlsTest, LargeCarrierLaserPassesTheRawLevelInToggleMode) {
    m_config.marker_laser_toggle = true;
    auto view = std::make_shared<SessionView>();
    view->local.has_body = true;
    view->local.state.spawn.suit_type = suit::SuitType::k_heavy;
    view->local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    view->local.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    m_in.view = view;
    (void)frame();
    hold(InputAction::k_marker_laser);
    EXPECT_TRUE(frame().input.controls.laser_held);
    EXPECT_TRUE(frame().input.controls.laser_held);
    hold(InputAction::k_marker_laser, false);
    EXPECT_FALSE(frame().input.controls.laser_held) << "the release reaches the sim";
}

std::shared_ptr<SessionView> heavyMortarView(InventorySlot current) {
    auto view = std::make_shared<SessionView>();
    view->local.has_body = true;
    view->local.state.spawn.suit_type = suit::SuitType::k_heavy;
    view->local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    view->local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    view->local.state.live.slots.current = static_cast<std::uint8_t>(current);
    return view;
}

TEST_F(ControlsTest, ALaserKeyHeldAcrossASpawnNeedsAFreshPress) {
    for (bool const toggle : {false, true}) {
        m_config.marker_laser_toggle = toggle;
        m_state = makeControlsState(m_config);
        setBody(false);
        hold(InputAction::k_marker_laser, false);
        (void)frame();
        hold(InputAction::k_marker_laser);
        (void)frame();
        m_in.view = heavyMortarView(InventorySlot::k_weapon_4);
        EXPECT_FALSE(frame().input.controls.laser_held) << toggle;
        EXPECT_FALSE(frame().input.controls.laser_held) << toggle;
        hold(InputAction::k_marker_laser, false);
        EXPECT_FALSE(frame().input.controls.laser_held) << toggle;
        hold(InputAction::k_marker_laser);
        EXPECT_TRUE(frame().input.controls.laser_held) << toggle << ": the fresh press passes";
    }
}

TEST_F(ControlsTest, APressWithASwitchToTheLargeCarrierLeavesTheSmallToggleAlone) {
    m_config.marker_laser_toggle = true;
    m_in.view = heavyMortarView(InventorySlot::k_weapon_3);
    (void)frame();
    hold(InputAction::k_marker_laser);
    hold(InputAction::k_weapon_slot_4);
    ControlsOutput const out = frame();
    ASSERT_EQ(out.input.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    EXPECT_TRUE(out.input.controls.laser_held) << "the raw press reaches the large latch";
    hold(InputAction::k_marker_laser, false);
    hold(InputAction::k_weapon_slot_4, false);
    m_in.view = heavyMortarView(InventorySlot::k_weapon_4);
    EXPECT_FALSE(frame().input.controls.laser_held);
    m_in.view = heavyMortarView(InventorySlot::k_weapon_3);
    EXPECT_FALSE(frame().input.controls.laser_held) << "the small laser was not toggled on";
}

TEST_F(ControlsTest, APressWithASwitchAwayFromTheLargeCarrierTogglesTheSmallLaser) {
    m_config.marker_laser_toggle = true;
    m_in.view = heavyMortarView(InventorySlot::k_weapon_4);
    (void)frame();
    hold(InputAction::k_marker_laser);
    hold(InputAction::k_weapon_slot_3);
    ControlsOutput const out = frame();
    ASSERT_EQ(out.input.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_3));
    EXPECT_TRUE(out.input.controls.laser_held);
    hold(InputAction::k_marker_laser, false);
    hold(InputAction::k_weapon_slot_3, false);
    m_in.view = heavyMortarView(InventorySlot::k_weapon_3);
    EXPECT_TRUE(frame().input.controls.laser_held) << "the small laser stays toggled on";
}

// --- FOV ---

TEST_F(ControlsTest, FreshStateTargetsTheConfiguredRest) {
    ControlsOutput const out = frame();
    EXPECT_DOUBLE_EQ(out.fov_target_deg, static_cast<double>(m_config.fov_deg));
}

TEST_F(ControlsTest, StepInNarrowsAndStepOutWidens) {
    double const rest = frame().fov_target_deg;
    hold(InputAction::k_fov_step_in);
    double const in = frame().fov_target_deg;
    EXPECT_DOUBLE_EQ(in, rest - m_config.fov_step_deg);
    hold(InputAction::k_fov_step_in, false);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, in);  // the step persists
    hold(InputAction::k_fov_step_out);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, rest);
}

TEST_F(ControlsTest, HeldStepKeyStepsOnce) {
    hold(InputAction::k_fov_step_out);
    double const once = frame().fov_target_deg;
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, once);
}

TEST_F(ControlsTest, WheelStepsMoveTheFov) {
    double const rest = frame().fov_target_deg;
    m_context.wheel_fov_step_in = true;
    double const in = frame().fov_target_deg;
    EXPECT_DOUBLE_EQ(in, rest - m_config.fov_step_deg);
    m_context.wheel_fov_step_in = false;
    m_context.wheel_fov_step_out = true;
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, rest);
}

TEST_F(ControlsTest, HoldZoomNarrowsAndReleaseReturnsToBase) {
    double const rest = frame().fov_target_deg;
    hold(InputAction::k_fov_hold_in);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, fovRange().lo_deg);
    hold(InputAction::k_fov_hold_in, false);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, rest);
    hold(InputAction::k_fov_hold_out);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, fovRange().hi_deg);
}

TEST_F(ControlsTest, ChangedConfiguredRestReseedsTheBase) {
    hold(InputAction::k_fov_step_in);
    (void)frame();
    hold(InputAction::k_fov_step_in, false);
    m_config.fov_deg = (m_config.fov_deg + m_config.fov_max_deg) / 2;
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, fovRange().rest_deg);
}

TEST_F(ControlsTest, WheelStepsApplyWhileInputIsNotLive) {
    double const rest = frame().fov_target_deg;
    m_context.panels.settings_open = true;
    m_context.wheel_fov_step_in = true;
    ControlsOutput const out = frame();
    EXPECT_FALSE(out.input_live);
    EXPECT_DOUBLE_EQ(out.fov_target_deg, rest - m_config.fov_step_deg);
}

TEST_F(ControlsTest, DeadInputIgnoresFovKeys) {
    double const rest = frame().fov_target_deg;
    m_context.panels.settings_open = true;
    hold(InputAction::k_fov_step_in);
    hold(InputAction::k_fov_hold_in);
    EXPECT_DOUBLE_EQ(frame().fov_target_deg, rest);
}

// --- tutorial gates ---

TEST_F(ControlsTest, TutorialClosedGateMasksTheAction) {
    m_session.tutorial_active = true;
    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.gates.move = false;
    tutorial.gates.jet = true;
    setTutorial(tutorial);
    hold(InputAction::k_move_left);
    hold(InputAction::k_jet);
    ControlsOutput const out = frame();
    EXPECT_FALSE(level(out.levels, InputAction::k_move_left));
    EXPECT_FALSE(out.input.controls.move_left);
    EXPECT_TRUE(level(out.levels, InputAction::k_jet));
}

TEST_F(ControlsTest, TutorialSessionWithoutTutorialViewClosesEveryGate) {
    m_session.tutorial_active = true;
    setTutorial(std::nullopt);
    hold(InputAction::k_move_left);
    hold(InputAction::k_fire);
    ControlsOutput const out = frame();
    EXPECT_FALSE(level(out.levels, InputAction::k_move_left));
    EXPECT_FALSE(level(out.levels, InputAction::k_fire));
}

TEST_F(ControlsTest, CompletedTutorialPassesEverything) {
    m_session.tutorial_active = true;
    ui::TutorialView tutorial;
    tutorial.completed = true;
    setTutorial(tutorial);
    hold(InputAction::k_move_left);
    hold(InputAction::k_reload);
    ControlsOutput const out = frame();
    EXPECT_TRUE(level(out.levels, InputAction::k_move_left));
    EXPECT_TRUE(level(out.levels, InputAction::k_reload));
}

TEST_F(ControlsTest, NonTutorialSessionIgnoresTheViewsGates) {
    m_session.tutorial_active = false;
    ui::TutorialView tutorial;  // every gate closed
    setTutorial(tutorial);
    hold(InputAction::k_move_left);
    EXPECT_TRUE(level(frame().levels, InputAction::k_move_left));
}

// --- view angles and aim ---

TEST_F(ControlsTest, MouselookViewTakesLookYawAndPitch) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.4);
    m_context.side_view_yaw = 0.0;
    ControlsOutput const out = frame();
    EXPECT_NE(out.input.controls.view_yaw, 0);
    EXPECT_GT(out.input.controls.view_pitch, 0);
}

TEST_F(ControlsTest, SideViewTakesSliceYawAndZeroPitch) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.4);
    std::uint16_t const mouselook_yaw = frame().input.controls.view_yaw;

    m_cameras.view_mode = ViewMode::k_side;
    look(2.5, 0.4);
    m_context.side_view_yaw = 1.0;
    ControlsOutput const out = frame();
    EXPECT_EQ(out.input.controls.view_yaw, mouselook_yaw);
    EXPECT_EQ(out.input.controls.view_pitch, 0);
}

TEST_F(ControlsTest, AimPointIsAlwaysPresentAndFollowsTheBackend) {
    ControlsOutput const unset = frame();
    ASSERT_TRUE(unset.input.controls.aim_target.has_value());
    m_in.aim_world = Vec3d{1000.0, 0.0, 500.0};
    ControlsOutput const set = frame();
    ASSERT_TRUE(set.input.controls.aim_target.has_value());
    EXPECT_NE(set.input.controls.aim_target->x, unset.input.controls.aim_target->x);
}

// --- debug spectate body route ---

TEST_F(ControlsTest, WithoutABodyRouteTheMappedInputPassesThrough) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.2);
    std::uint16_t const yaw1 = frame().input.controls.view_yaw;
    look(2.0, 0.2);
    EXPECT_NE(frame().input.controls.view_yaw, yaw1);
}

TEST_F(ControlsTest, KeysRouteHoldsTheLastViewAndAimAndPassesTheKeys) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.2);
    m_in.aim_world = Vec3d{1000.0, 0.0, 500.0};
    ControlsOutput const before = frame();

    m_context.body_route = app::BodyInputRoute::k_keys;
    look(2.0, -0.3);
    m_in.aim_world = Vec3d{-3000.0, 2000.0, 100.0};
    hold(InputAction::k_move_left);
    for (int i = 0; i < 3; ++i) {
        ControlsOutput const out = frame();
        EXPECT_TRUE(out.input.controls.move_left) << i;
        EXPECT_EQ(out.input.controls.view_yaw, before.input.controls.view_yaw) << i;
        EXPECT_EQ(out.input.controls.view_pitch, before.input.controls.view_pitch) << i;
        ASSERT_TRUE(out.input.controls.aim_target.has_value());
        EXPECT_QUANTITY_EQ(before.input.controls.aim_target->x, out.input.controls.aim_target->x)
            << i;
        EXPECT_QUANTITY_EQ(before.input.controls.aim_target->y, out.input.controls.aim_target->y)
            << i;
    }
}

TEST_F(ControlsTest, NoneRouteGivesTheBodyNoKeysNoIntentsAndTheHeldView) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.2);
    ControlsOutput const before = frame();

    m_context.body_route = app::BodyInputRoute::k_none;
    look(2.0, -0.3);
    hold(InputAction::k_move_left);
    hold(InputAction::k_fire);
    ControlsOutput const out = frame();
    EXPECT_FALSE(out.input.controls.move_left);
    EXPECT_FALSE(out.input.controls.fire_held);
    EXPECT_FALSE(out.input.intents.fire_pressed);
    EXPECT_EQ(out.input.controls.view_yaw, before.input.controls.view_yaw);
    EXPECT_EQ(out.input.controls.view_pitch, before.input.controls.view_pitch);
}

TEST_F(ControlsTest, ReturnToFullResumesFromTheLiveInputWithoutReplayingHeldKeys) {
    m_cameras.view_mode = ViewMode::k_first;
    look(1.0, 0.2);
    std::uint16_t const held_yaw = frame().input.controls.view_yaw;

    m_context.body_route = app::BodyInputRoute::k_none;
    look(2.0, 0.2);
    hold(InputAction::k_fire);
    (void)frame();

    m_context.body_route = app::BodyInputRoute::k_full;
    ControlsOutput const out = frame();
    EXPECT_NE(out.input.controls.view_yaw, held_yaw);
    EXPECT_TRUE(out.input.controls.fire_held);
    EXPECT_FALSE(out.input.intents.fire_pressed);
}

// --- ego context ---

TEST_F(ControlsTest, BodilessEgoTurnsUpJumpJetIntoJetUp) {
    setBody(false);
    hold(InputAction::k_up_jump_jet);
    ControlsOutput const out = frame();
    EXPECT_TRUE(out.input.controls.jet_held);
    EXPECT_EQ(out.input.controls.thrust_z, 1);
    EXPECT_FALSE(out.input.intents.jump_pressed);
}

// --- melee deploy toggle ---

TEST_F(ControlsTest, MeleeDeployToggleRaisesLowersAndFollowsASimDrop) {
    m_context.keymap_settings.melee_deploy_toggle = true;
    auto set_view = [this](bool deployed) {
        auto view = std::make_shared<SessionView>();
        view->local.has_body = true;
        view->local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
            weapon::WeaponType::k_buckler;
        view->local.state.live.melee.deployed = deployed;
        m_in.view = view;
    };
    set_view(false);
    (void)frame();

    // 1. Press and release: the latch holds the buckler out.
    hold(InputAction::k_melee_attack);
    EXPECT_TRUE(frame().input.controls.melee_held);
    hold(InputAction::k_melee_attack, false);
    EXPECT_TRUE(frame().input.controls.melee_held);

    // 2. The view shows the raise, then a press lowers.
    set_view(true);
    EXPECT_TRUE(frame().input.controls.melee_held);
    hold(InputAction::k_melee_attack);
    EXPECT_FALSE(frame().input.controls.melee_held);
    hold(InputAction::k_melee_attack, false);
    set_view(false);
    EXPECT_FALSE(frame().input.controls.melee_held);

    // 3. Press again: raised.
    hold(InputAction::k_melee_attack);
    EXPECT_TRUE(frame().input.controls.melee_held);
    hold(InputAction::k_melee_attack, false);
    EXPECT_TRUE(frame().input.controls.melee_held);

    // 4. A sim drop (deployed true, then false, no key) clears the latch.
    set_view(true);
    EXPECT_TRUE(frame().input.controls.melee_held);
    set_view(false);
    EXPECT_FALSE(frame().input.controls.melee_held);
}

// --- masked_keys (the voice menu's captured keys) ---

TEST_F(ControlsTest, AMaskedKeysActionStaysOffUntilTheKeyIsReleased) {
    constexpr KeyCode k_s = 22;
    m_input_bindings.actions[static_cast<std::size_t>(InputAction::k_move_back)].keys[0] = k_s;
    setBody(true);
    hold(InputAction::k_move_back);
    hold(InputAction::k_move_left);
    m_context.masked_keys = {k_s};
    ControlsOutput const masked = frame();
    EXPECT_FALSE(level(masked.levels, InputAction::k_move_back));
    EXPECT_FALSE(masked.input.controls.move_back);
    EXPECT_TRUE(level(masked.levels, InputAction::k_move_left)) << "other actions are kept";

    m_context.masked_keys.clear();
    ControlsOutput const released = frame();
    EXPECT_TRUE(level(released.levels, InputAction::k_move_back));
    EXPECT_TRUE(released.input.controls.move_back);
}

}  // namespace
}  // namespace unbound::shell
