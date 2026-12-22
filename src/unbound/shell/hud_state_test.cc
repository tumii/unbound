/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hud_state.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"

// hud_state.hpp's own doc contract: hudLinesFromConfig's index mapping, hudKeyLevelsFrom*'s
// field-by-field rules, and buildHudState's spectate/follow rule plus its field-copy promise.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;

// HudKeyLevels has no operator== (it lives in render/view_state.hpp, not owned by this test) --
// compare field by field.
bool sameKeyLevels(HudKeyLevels const& a, HudKeyLevels const& b) {
    return a.up == b.up && a.jump == b.jump && a.down == b.down && a.ski == b.ski &&
           a.jet == b.jet && a.move_left == b.move_left && a.move_right == b.move_right &&
           a.move_forward == b.move_forward && a.move_back == b.move_back && a.fire == b.fire &&
           a.reload == b.reload && a.mark == b.mark && a.arm == b.arm;
}

PlayerState makeSnapshot(std::uint64_t agent_id, std::int64_t x_mm) {
    PlayerState s;
    s.spawn.agent_id = agent_id;
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), 0 * mm, 0 * mm};
    return s;
}

// -- hudLinesFromConfig -------------------------------------------------------------------------

TEST(HudLinesFromConfigTest, OverriddenIndicesReflectTheirElementsOthersKeepTheDefault) {
    GameConfig config;
    config.hud_element_1 = "a";
    config.hud_element_37 = "b";
    config.hud_element_64 = "c";

    std::array<std::string, 64> expected = render::defaultHudLines();
    expected[0] = "a";
    expected[36] = "b";
    expected[63] = "c";

    EXPECT_EQ(hudLinesFromConfig(config), expected);
}

TEST(HudLinesFromConfigTest, DefaultConfigMatchesDefaultHudLines) {
    EXPECT_EQ(hudLinesFromConfig(GameConfig{}), render::defaultHudLines());
}

// -- hudKeyLevelsFromActionLevels -----------------------------------------------------------

TEST(HudKeyLevelsFromActionLevelsTest, AllFalseLevelsYieldAllFalse) {
    ActionLevels const levels{};
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{}));
}

TEST(HudKeyLevelsFromActionLevelsTest, EachElementalActionAloneSetsOnlyItsOwnField) {
    struct Case {
        InputAction action;
        HudKeyLevels expected;
    };
    std::vector<Case> const cases = {
        {InputAction::k_up, HudKeyLevels{.up = true}},
        {InputAction::k_jump, HudKeyLevels{.jump = true}},
        {InputAction::k_down, HudKeyLevels{.down = true}},
        {InputAction::k_ski, HudKeyLevels{.ski = true}},
        {InputAction::k_jet, HudKeyLevels{.jet = true}},
        {InputAction::k_move_left, HudKeyLevels{.move_left = true}},
        {InputAction::k_move_right, HudKeyLevels{.move_right = true}},
        {InputAction::k_move_forward, HudKeyLevels{.move_forward = true}},
        {InputAction::k_move_back, HudKeyLevels{.move_back = true}},
        {InputAction::k_fire, HudKeyLevels{.fire = true}},
        {InputAction::k_reload, HudKeyLevels{.reload = true}},
        {InputAction::k_marker_laser, HudKeyLevels{.mark = true}},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(static_cast<int>(c.action));
        ActionLevels levels{};
        levels[static_cast<std::size_t>(c.action)] = true;
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), c.expected));
    }
}

TEST(HudKeyLevelsFromActionLevelsTest, UnrelatedAttachActionYieldsAllFalse) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_attach)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{}));
}

TEST(HudKeyLevelsFromActionLevelsTest, MeleeNumberedWeaponFovAndTrajectoryActionsYieldAllFalse) {
    for (InputAction const action :
         {InputAction::k_melee_attack, InputAction::k_weapon_slot_1, InputAction::k_fov_hold_in,
          InputAction::k_trajectory_preview}) {
        SCOPED_TRACE(static_cast<int>(action));
        ActionLevels levels{};
        levels[static_cast<std::size_t>(action)] = true;
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{}));
    }
}

TEST(HudKeyLevelsFromActionLevelsTest, TwoHeldActionsLightTheUnionOfTheirFields) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_ski_down)] = true;
    levels[static_cast<std::size_t>(InputAction::k_fire)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels),
                              HudKeyLevels{.down = true, .ski = true, .fire = true}));

    ActionLevels overlapping{};
    overlapping[static_cast<std::size_t>(InputAction::k_up_jump)] = true;
    overlapping[static_cast<std::size_t>(InputAction::k_jet)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(overlapping),
                              HudKeyLevels{.up = true, .jump = true, .jet = true}));
}

TEST(HudKeyLevelsFromActionLevelsTest, ThrowAloneLightsOnlyArm) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_throw)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{.arm = true}));
}

TEST(HudKeyLevelsFromActionLevelsTest, ArmSlotSelectAloneLightsOnlyArm) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_weapon_slot_arm)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{.arm = true}));
}

TEST(HudKeyLevelsFromActionLevelsTest, EveryActionButThrowAndArmSlotHeldLeavesArmUnlit) {
    ActionLevels levels{};
    levels.fill(true);
    levels[static_cast<std::size_t>(InputAction::k_throw)] = false;
    levels[static_cast<std::size_t>(InputAction::k_weapon_slot_arm)] = false;
    HudKeyLevels const keys = hudKeyLevelsFromActionLevels(levels);
    EXPECT_FALSE(keys.arm);
    EXPECT_TRUE(keys.fire);  // the other caps still light: the input is not ignored wholesale
}

// Lit by effect: a composite action lights every cap whose effect it includes.
TEST(HudKeyLevelsFromActionLevelsTest, CompositeActionsLightEveryCapTheyFeed) {
    ActionLevels up_jump_levels{};
    up_jump_levels[static_cast<std::size_t>(InputAction::k_up_jump)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(up_jump_levels),
                              HudKeyLevels{.up = true, .jump = true}));

    ActionLevels ski_down_levels{};
    ski_down_levels[static_cast<std::size_t>(InputAction::k_ski_down)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(ski_down_levels),
                              HudKeyLevels{.down = true, .ski = true}));

    ActionLevels up_jump_jet_levels{};
    up_jump_jet_levels[static_cast<std::size_t>(InputAction::k_up_jump_jet)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(up_jump_jet_levels),
                              HudKeyLevels{.up = true, .jump = true, .jet = true}));
}

TEST(HudKeyLevelsFromActionLevelsTest, UpJetLightsUpAndJetButNotJump) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_up_jet)] = true;
    EXPECT_TRUE(
        sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{.up = true, .jet = true}));
}

// -- hudKeyLevelsFromInput -------------------------------------------------------------------

TEST(HudKeyLevelsFromInputTest, DefaultInputYieldsAllFalse) {
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(PlayerInputState{}), HudKeyLevels{}));
}

TEST(HudKeyLevelsFromInputTest, EachMappedFieldAloneSetsOnlyItsOwnLevel) {
    struct Case {
        std::function<void(PlayerInputState&)> set;
        HudKeyLevels expected;
        char const* label;
    };
    std::vector<Case> const cases = {
        {[](PlayerInputState& s) { s.controls.thrust_z = 1; }, HudKeyLevels{.up = true},
         "thrust_z up"},
        {[](PlayerInputState& s) { s.intents.jump_pressed = true; }, HudKeyLevels{.jump = true},
         "jump_pressed"},
        {[](PlayerInputState& s) { s.controls.thrust_z = -1; }, HudKeyLevels{.down = true},
         "thrust_z down"},
        {[](PlayerInputState& s) { s.controls.ski_held = true; }, HudKeyLevels{.ski = true},
         "ski_held"},
        {[](PlayerInputState& s) { s.controls.jet_held = true; }, HudKeyLevels{.jet = true},
         "jet_held"},
        {[](PlayerInputState& s) { s.controls.move_left = true; }, HudKeyLevels{.move_left = true},
         "move_left"},
        {[](PlayerInputState& s) { s.controls.move_right = true; },
         HudKeyLevels{.move_right = true}, "move_right"},
        {[](PlayerInputState& s) { s.controls.move_forward = true; },
         HudKeyLevels{.move_forward = true}, "move_forward"},
        {[](PlayerInputState& s) { s.controls.move_back = true; }, HudKeyLevels{.move_back = true},
         "move_back"},
        {[](PlayerInputState& s) { s.controls.fire_held = true; }, HudKeyLevels{.fire = true},
         "fire_held"},
        {[](PlayerInputState& s) { s.intents.reload_pressed = true; }, HudKeyLevels{.reload = true},
         "reload_pressed"},
        {[](PlayerInputState& s) { s.controls.laser_held = true; }, HudKeyLevels{.mark = true},
         "laser_held"},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.label);
        PlayerInputState input;
        c.set(input);
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), c.expected));
    }
}

TEST(HudKeyLevelsFromInputTest, ThrowHeldAloneLightsOnlyArm) {
    PlayerInputState input;
    input.intents.throw_held = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{.arm = true}));
}

TEST(HudKeyLevelsFromInputTest, SelectingTheArmSlotAloneLightsOnlyArm) {
    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{.arm = true}));
}

TEST(HudKeyLevelsFromInputTest, SelectingAnyOtherSlotIsIgnored) {
    for (InventorySlot const slot :
         {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
          InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        SCOPED_TRACE(static_cast<int>(slot));
        PlayerInputState input;
        input.intents.select_slot = static_cast<std::uint8_t>(slot);
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{}));
    }
}

TEST(HudKeyLevelsFromInputTest, NoSelectAndNoThrowLeavesArmUnlit) {
    PlayerInputState input;
    input.intents.select_slot = std::nullopt;
    input.intents.throw_held = false;
    input.controls.jet_held = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{.jet = true}));
}

TEST(HudKeyLevelsFromInputTest, ThrowHeldWithFireHeldLightsBothArmAndFire) {
    PlayerInputState input;
    input.intents.throw_held = true;
    input.controls.fire_held = true;
    EXPECT_TRUE(
        sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{.fire = true, .arm = true}));
}

TEST(HudKeyLevelsFromInputTest, AttachHeldAndDashPressedHaveNoKeyCapAndAreIgnored) {
    PlayerInputState input;
    input.controls.attach_held = true;
    input.intents.dash_pressed = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{}));
}

// -- crosshairNameFromLayout ------------------------------------------

render::HudElement crosshairElement(std::string const& file, bool enabled = true) {
    render::HudElement e;
    e.type = render::HudElementType::k_crosshair;
    e.enabled = enabled;
    e.anchor = render::HudAnchor::k_center;
    e.pivot = render::HudAnchor::k_center;
    e.file = file;
    return e;
}

TEST(CrosshairNameFromLayoutTest, EmptyLayoutYieldsEmptyString) {
    EXPECT_EQ(crosshairNameFromLayout(render::HudLayout{}), "");
}

TEST(CrosshairNameFromLayoutTest, ALayoutWithNoCrosshairElementYieldsEmptyString) {
    render::HudLayout layout;
    layout.elements = {render::HudElement{}};  // a plain (non-crosshair) element
    EXPECT_EQ(crosshairNameFromLayout(layout), "");
}

TEST(CrosshairNameFromLayoutTest, OneEnabledCrosshairElementYieldsItsFile) {
    render::HudLayout layout;
    layout.elements = {crosshairElement("mine")};
    EXPECT_EQ(crosshairNameFromLayout(layout), "mine");
}

TEST(CrosshairNameFromLayoutTest, FirstDisabledSecondEnabledYieldsTheEnabledOnesFile) {
    render::HudLayout layout;
    layout.elements = {crosshairElement("a", /*enabled=*/false), crosshairElement("b")};
    EXPECT_EQ(crosshairNameFromLayout(layout), "b");
}

// -- buildHudState: the spectate/follow rule --------------------------------------------------

TEST(BuildHudStateTest, NotSpectatingWithNoFollowedShowsTheEgosOwnSnapshot) {
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.spectating = false;
    input.followed = nullptr;

    HudState const state = buildHudState(input);

    EXPECT_TRUE(state.has_player_state);
    EXPECT_EQ(state.snapshot.spawn.agent_id, input.snapshot.spawn.agent_id);
    EXPECT_EQ(state.snapshot.live.body.position.x, input.snapshot.live.body.position.x);
}

TEST(BuildHudStateTest, SpectatingWithNoFollowedHasNoPlayerState) {
    HudStateInput input;
    input.spectating = true;
    input.followed = nullptr;

    EXPECT_FALSE(buildHudState(input).has_player_state);
}

TEST(BuildHudStateTest, SpectatingAndFollowingShowsTheFollowedAgent) {
    PlayerState const other = makeSnapshot(42, 2000);
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.spectating = true;
    input.followed = &other;

    HudState const state = buildHudState(input);

    EXPECT_TRUE(state.has_player_state);
    EXPECT_EQ(state.snapshot.spawn.agent_id, other.spawn.agent_id);
    EXPECT_EQ(state.snapshot.live.body.position.x, other.live.body.position.x);
}

TEST(BuildHudStateTest, FollowedWinsEvenWhenNotSpectating) {
    PlayerState const other = makeSnapshot(42, 2000);
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.spectating = false;
    input.followed = &other;

    EXPECT_EQ(buildHudState(input).snapshot.spawn.agent_id, other.spawn.agent_id);
}

// -- buildHudState: everything else is a field copy -------------------------------------------

TEST(BuildHudStateTest, EveryOtherFieldIsCopiedThrough) {
    render::HudLayout const layout;
    OverviewFrame const overview;
    OverviewTerrain const terrain;

    HudStateInput input;
    input.app_mode = AppMode::k_birds_eye_select_spawn;
    input.pending_suit_type = suit::SuitType::k_heavy;
    input.fps = 120.0;
    input.max_fps = 240.0;
    input.session_profile = std::make_shared<profile::LiveProfile const>();
    input.projectile_count = 3;
    input.ping = NetworkPing{.available = true, .rtt_ms = 25.0};
    input.hide_melee_slot = true;
    input.hide_arm_slot = true;
    input.show_debug_panel = false;
    input.keys.jet = true;
    input.weapon_keys.melee = "E";
    input.key_labels.jump = "Space";
    input.layout = &layout;
    input.overview = &overview;
    input.overview_terrain = &terrain;

    HudState const state = buildHudState(input);

    EXPECT_EQ(state.app_mode, input.app_mode);
    EXPECT_EQ(state.pending_suit_type, input.pending_suit_type);
    EXPECT_EQ(state.fps, input.fps);
    EXPECT_EQ(state.max_fps, input.max_fps);
    EXPECT_EQ(state.session_profile, input.session_profile);
    EXPECT_EQ(state.main_profile, nullptr);
    EXPECT_EQ(state.projectile_count, input.projectile_count);
    EXPECT_EQ(state.ping.available, input.ping.available);
    EXPECT_EQ(state.ping.rtt_ms, input.ping.rtt_ms);
    EXPECT_EQ(state.hide_melee_slot, input.hide_melee_slot);
    EXPECT_EQ(state.hide_arm_slot, input.hide_arm_slot);
    EXPECT_EQ(state.show_debug_panel, input.show_debug_panel);
    EXPECT_TRUE(sameKeyLevels(state.keys, input.keys));
    EXPECT_EQ(state.weapon_keys.melee, input.weapon_keys.melee);
    EXPECT_EQ(state.key_labels.jump, input.key_labels.jump);
    EXPECT_EQ(state.layout, &layout);
    EXPECT_EQ(state.overview, &overview);
    EXPECT_EQ(state.overview_terrain, &terrain);
}

TEST(BuildHudStateTest, NullPointersStayNull) {
    HudStateInput const input;  // layout/overview/overview_terrain/crosshair default nullptr

    HudState const state = buildHudState(input);

    EXPECT_EQ(state.layout, nullptr);
    EXPECT_EQ(state.overview, nullptr);
    EXPECT_EQ(state.overview_terrain, nullptr);
    EXPECT_EQ(state.crosshair, nullptr);
}

TEST(BuildHudStateTest, FieldsNotInHudStateInputAreLeftAtTheirHudStateDefaults) {
    HudState const state = buildHudState(HudStateInput{});

    EXPECT_FALSE(state.gameplay_hud);
    EXPECT_FALSE(state.aim_hud);
    EXPECT_FALSE(state.world_hud);
    EXPECT_EQ(state.viewer_heading_yaw_override, std::nullopt);
}

// -- buildHudState: crosshair --------------------------------------

TEST(BuildHudStateTest, CrosshairPointerCopiesThroughByIdentity) {
    render::CrosshairSet const set;
    HudStateInput input;
    input.crosshair = &set;

    EXPECT_EQ(buildHudState(input).crosshair, &set);
}

// -- buildHudState: modal_open ------------------------------------------------------------------

// modal_open is copied straight from HudStateInput (buildHudState's own \detail) and, unlike
// gameplay_hud/aim_hud/world_hud, is the caller's own decision rather than something buildHudState
// derives -- those three stay at their defaults regardless of modal_open here; it is each backend's
// own drawFrame that ANDs modal_open into them before drawing (HudState::modal_open's own \detail).
TEST(BuildHudStateTest, ModalOpenCopiesThroughWithoutDerivingTheGates) {
    HudStateInput input;
    input.modal_open = true;

    HudState const state = buildHudState(input);

    EXPECT_TRUE(state.modal_open);
    EXPECT_FALSE(state.gameplay_hud);
    EXPECT_FALSE(state.aim_hud);
    EXPECT_FALSE(state.world_hud);
}

// -- buildHudState: speed_unit -----------------------------------------------

TEST(BuildHudStateTest, SpeedUnitCopiesThrough) {
    HudStateInput input;
    input.speed_unit = render::SpeedUnit::k_mph;

    EXPECT_EQ(buildHudState(input).speed_unit, render::SpeedUnit::k_mph);
}

TEST(BuildHudStateTest, SpeedUnitDefaultsToKmhWhenNotSet) {
    EXPECT_EQ(buildHudState(HudStateInput{}).speed_unit, render::SpeedUnit::k_kmh);
}

// -- buildHudState: bar_stat_visible ---------------------

TEST(BuildHudStateTest, BarStatVisibleDefaultsToAllTrue) {
    std::array<bool, 5> const expected{true, true, true, true, true};
    EXPECT_EQ(buildHudState(HudStateInput{}).bar_stat_visible, expected);
}

TEST(BuildHudStateTest, BarStatVisibleCopiesThroughFieldByField) {
    HudStateInput input;
    input.bar_stat_visible = {false, true, false, true, false};

    EXPECT_EQ(buildHudState(input).bar_stat_visible, input.bar_stat_visible);
}

// -- buildHudState: compass_yaw_rad -----------------------------------------------

TEST(BuildHudStateTest, CompassYawRadEqualsYawFromQuantumOfTheEgosOwnSnapshotWithABody) {
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.snapshot.live.look.view_yaw = 16384;  // pi/2
    input.spectating = false;
    input.followed = nullptr;

    HudState const state = buildHudState(input);

    ASSERT_TRUE(state.compass_yaw_rad.has_value());
    EXPECT_EQ(*state.compass_yaw_rad, yawFromQuantum(input.snapshot.live.look.view_yaw));
}

TEST(BuildHudStateTest, CompassYawRadUsesTheFollowedAgentsOwnYawWhileSpectating) {
    PlayerState other = makeSnapshot(42, 2000);
    other.live.look.view_yaw = 8192;  // pi/4
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.snapshot.live.look.view_yaw =
        16384;  // must NOT be read while a followed agent is present
    input.spectating = true;
    input.followed = &other;

    HudState const state = buildHudState(input);

    ASSERT_TRUE(state.compass_yaw_rad.has_value());
    EXPECT_EQ(*state.compass_yaw_rad, yawFromQuantum(other.live.look.view_yaw));
}

TEST(BuildHudStateTest, CompassYawRadIsNulloptWhileFreeFlying) {
    HudStateInput input;
    input.spectating = true;
    input.followed = nullptr;

    EXPECT_EQ(buildHudState(input).compass_yaw_rad, std::nullopt);
}

// -- buildHudState: match/local_team/flags/fov_deg/announcements ------------------

TEST(BuildHudStateTest, MatchLocalTeamFlagsFovDegAnnouncementsAndEventLogCopyThrough) {
    MatchHudView const match;
    std::vector<FlagState> const flags(2);
    std::vector<HudAnnouncement> const announcements = {
        HudAnnouncement{{{"enemy flag was taken by "}, {"guy", SegmentColor{1, 2, 3}}},
                        AnnouncementTone::k_good,
                        1.0f}};
    std::vector<HudAnnouncement> const event_log = {
        HudAnnouncement{{{"guy"}, {" connected"}}, AnnouncementTone::k_neutral, 1.0f}};

    HudStateInput input;
    input.match = &match;
    input.local_team = 2;
    input.flags = &flags;
    input.fov_deg = 110.0;
    input.announcements = announcements;
    input.event_log = event_log;

    HudState const state = buildHudState(input);

    EXPECT_EQ(state.match, &match);
    EXPECT_EQ(state.local_team, 2);
    EXPECT_EQ(state.flags, &flags);
    EXPECT_EQ(state.fov_deg, 110.0);
    ASSERT_EQ(state.announcements.size(), 1u);
    ASSERT_EQ(state.announcements[0].segments.size(), announcements[0].segments.size());
    EXPECT_EQ(state.announcements[0].segments[1].text, announcements[0].segments[1].text);
    EXPECT_EQ(state.announcements[0].tone, announcements[0].tone);
    EXPECT_EQ(state.announcements[0].alpha, announcements[0].alpha);
    ASSERT_EQ(state.event_log.size(), 1u);
    EXPECT_EQ(state.event_log[0].segments.size(), event_log[0].segments.size());
}

TEST(BuildHudStateTest,
     MatchAndFlagsDefaultToNullFovDegDefaultsToNinetyAnnouncementsAndEventLogDefaultEmpty) {
    HudState const state = buildHudState(HudStateInput{});

    EXPECT_EQ(state.match, nullptr);
    EXPECT_EQ(state.flags, nullptr);
    EXPECT_EQ(state.fov_deg, 90.0);
    EXPECT_TRUE(state.announcements.empty());
    EXPECT_TRUE(state.event_log.empty());
}

// -- buildHudState: local_team follows the followed agent -------------------------------------

PlayerState onTeam(std::uint64_t agent_id, std::uint8_t team_id) {
    PlayerState s = makeSnapshot(agent_id, 0);
    s.spawn.team_id = team_id;
    return s;
}

TEST(BuildHudStateTest, LocalTeamIsTheFollowedAgentsTeamWhateverTheViewersOwnTeam) {
    for (std::uint8_t const followed_team : {std::uint8_t{1}, std::uint8_t{2}}) {
        for (std::uint8_t const viewer_team : {std::uint8_t{0}, std::uint8_t{1}}) {
            for (bool const spectating : {true, false}) {
                SCOPED_TRACE(::testing::Message()
                             << "followed=" << int{followed_team} << " viewer=" << int{viewer_team}
                             << " spectating=" << spectating);
                PlayerState const other = onTeam(42, followed_team);
                HudStateInput input;
                input.snapshot = onTeam(7, viewer_team);
                input.local_team = viewer_team;
                input.spectating = spectating;
                input.followed = &other;
                EXPECT_EQ(buildHudState(input).local_team, followed_team);
            }
        }
    }
}

TEST(BuildHudStateTest, FollowingAMercAgentGivesMercLocalTeamEvenForATeamOneViewer) {
    PlayerState const merc = onTeam(42, 0);
    HudStateInput input;
    input.local_team = 1;
    input.spectating = true;
    input.followed = &merc;
    EXPECT_EQ(buildHudState(input).local_team, 0);
}

TEST(BuildHudStateTest, WithoutAFollowedAgentLocalTeamIsTheViewersOwnSpectatingOrNot) {
    for (std::uint8_t const viewer_team : {std::uint8_t{0}, std::uint8_t{1}, k_spectator_team}) {
        for (bool const spectating : {true, false}) {
            SCOPED_TRACE(::testing::Message()
                         << "viewer=" << int{viewer_team} << " spectating=" << spectating);
            HudStateInput input;
            input.snapshot = onTeam(7, 2);  // the ego body's own team_id is not read
            input.local_team = viewer_team;
            input.spectating = spectating;
            input.followed = nullptr;
            EXPECT_EQ(buildHudState(input).local_team, viewer_team);
        }
    }
}

// -- hudStateInputFrom -------------------------------------------------------

SessionView bodiedView() {
    SessionView view;
    view.local.has_body = true;
    return view;
}

// hudStateInputFrom's own doc contract: for a mine arm, live_owned_placed counts view.deployables
// for kind == k_mine, owner == view.local.state.agent_id, hitpoints > 0 -- another owner's mine, a
// dead mine of the local agent's own, and a non-mine deployable must all be excluded.
TEST(HudStateInputFromTest, LiveOwnedMinesCountsOnlyTheLocalAgentsOwnLiveMines) {
    SessionView view = bodiedView();
    view.local.state.spawn.agent_id = 5;
    view.local.state.live.arm.item = ArmItem::k_grenade;
    view.local.state.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);

    DeployableState own_live;
    own_live.spawn.kind = DeployableKind::k_mine;
    own_live.spawn.owner = 5;
    own_live.live.hitpoints = 1;
    DeployableState own_dead;
    own_dead.spawn.kind = DeployableKind::k_mine;
    own_dead.spawn.owner = 5;
    own_dead.live.hitpoints = 0;
    DeployableState other_live;
    other_live.spawn.kind = DeployableKind::k_mine;
    other_live.spawn.owner = 9;
    other_live.live.hitpoints = 1;
    DeployableState own_box;
    own_box.spawn.kind = DeployableKind::k_box;
    own_box.spawn.owner = 5;
    own_box.live.hitpoints = 1;
    view.deployables = std::make_shared<std::vector<DeployableState> const>(
        std::vector<DeployableState>{own_live, own_dead, other_live, own_box});

    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).live_owned_placed, 1);
}

// live_owned_placed is livePlacedCountForArm for the shown agent's arm -- a
// marker arm counts its own live marker turrets (not its mines), a grapple arm counts nothing.
TEST(HudStateInputFromTest, LiveOwnedPlacedCountsTheLocalAgentsLiveMarkersForAMarkerArm) {
    SessionView view = bodiedView();
    view.local.state.spawn.agent_id = 5;
    view.local.state.live.arm.item = ArmItem::k_marker_turret;
    view.local.state.spawn.arm_weapon = weapon::WeaponType::k_marker;

    auto owned = [](DeployableKind kind, std::uint64_t owner, std::int32_t hitpoints) {
        DeployableState d;
        d.spawn.kind = kind;
        d.spawn.owner = owner;
        d.live.hitpoints = hitpoints;
        return d;
    };
    std::vector<DeployableState> const deployables{
        owned(DeployableKind::k_marker_turret, 5, 100),
        owned(DeployableKind::k_marker_turret, 5, 1), owned(DeployableKind::k_marker_turret, 5, 0),
        owned(DeployableKind::k_marker_turret, 9, 100), owned(DeployableKind::k_mine, 5, 1)};
    view.deployables = std::make_shared<std::vector<DeployableState> const>(deployables);
    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).live_owned_placed,
              livePlacedCountForArm(deployables, 5, ArmItem::k_marker_turret,
                                    weapon::WeaponType::k_marker));
    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).live_owned_placed, 2);

    view.local.state.live.arm.item = ArmItem::k_grapple;
    view.local.state.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).live_owned_placed, 0);
}

// local_team is view.local.server_team, NOT the body's own (possibly stale, e.g. while
// spectating) team_id.
TEST(HudStateInputFromTest, LocalTeamComesFromServerTeamNotFromTheBodysOwnTeamId) {
    SessionView view = bodiedView();
    view.local.server_team = 3;
    view.local.state.spawn.team_id = 9;  // must NOT be read

    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).local_team, 3);
}

TEST(HudStateInputFromTest, TutorialAbsentLeavesHideMeleeAndHideArmFalse) {
    SessionView view = bodiedView();
    view.tutorial = std::nullopt;

    HudStateInput const input = hudStateInputFrom(view, ShellHudInputs{});
    EXPECT_FALSE(input.hide_melee_slot);
    EXPECT_FALSE(input.hide_arm_slot);
}

TEST(HudStateInputFromTest, TutorialPresentCopiesItsHideMeleeAndHideArmFlags) {
    SessionView view = bodiedView();
    ui::TutorialView tutorial;
    tutorial.hide_melee = true;
    tutorial.hide_arm = false;
    view.tutorial = tutorial;

    HudStateInput const input = hudStateInputFrom(view, ShellHudInputs{});
    EXPECT_TRUE(input.hide_melee_slot);
    EXPECT_FALSE(input.hide_arm_slot);
}

TEST(HudStateInputFromTest, SnapshotProfilePingProjectileCountAndFlagsComeFromTheView) {
    SessionView view = bodiedView();
    view.local.state = makeSnapshot(7, 1234);
    view.session_profile = std::make_shared<profile::LiveProfile const>();
    view.ping = NetworkPing{.available = true, .rtt_ms = 12.5};
    view.projectiles =
        std::make_shared<std::vector<ProjectileState> const>(std::vector<ProjectileState>(3));
    view.flags = std::make_shared<std::vector<FlagState> const>(std::vector<FlagState>(2));

    HudStateInput const input = hudStateInputFrom(view, ShellHudInputs{});

    EXPECT_EQ(input.snapshot.spawn.agent_id, 7u);
    EXPECT_EQ(input.session_profile, view.session_profile);
    EXPECT_TRUE(input.ping.available);
    EXPECT_EQ(input.ping.rtt_ms, 12.5);
    EXPECT_EQ(input.projectile_count, 3);
    EXPECT_EQ(input.flags, view.flags.get());
}

// Every ShellHudInputs field not otherwise derived from the view is copied straight through.
TEST(HudStateInputFromTest, EveryShellOnlyFieldIsCopiedThroughUnchanged) {
    SessionView const view = bodiedView();
    render::HudLayout const layout;
    render::CrosshairSet const crosshair;
    OverviewFrame const overview;
    OverviewTerrain const terrain;
    OverviewStructures const structures;
    PlayerState const followed = makeSnapshot(42, 500);
    MatchHudView const match;

    ShellHudInputs shell;
    shell.app_mode = AppMode::k_birds_eye_select_spawn;
    shell.pending_suit_type = suit::SuitType::k_heavy;
    shell.fps = 120.0;
    shell.max_fps = 200.0;
    shell.layout = &layout;
    shell.crosshair = &crosshair;
    shell.keys.jet = true;
    shell.weapon_keys.melee = "E";
    shell.key_labels.jump = "Space";
    shell.show_debug_panel = false;
    shell.overview = &overview;
    shell.overview_terrain = &terrain;
    shell.overview_structures = &structures;
    shell.modal_open = true;
    shell.speed_unit = render::SpeedUnit::k_mph;
    shell.bar_stat_visible = {false, true, false, true, false};
    shell.fov_deg = 110.0;
    shell.spectating = true;
    shell.followed = &followed;
    shell.match = &match;
    shell.announcements = {HudAnnouncement{{{"a"}}, AnnouncementTone::k_good, 1.0f}};
    shell.event_log = {HudAnnouncement{{{"b"}}, AnnouncementTone::k_bad, 1.0f}};

    HudStateInput const input = hudStateInputFrom(view, shell);

    EXPECT_EQ(input.app_mode, shell.app_mode);
    EXPECT_EQ(input.pending_suit_type, shell.pending_suit_type);
    EXPECT_EQ(input.fps, shell.fps);
    EXPECT_EQ(input.max_fps, shell.max_fps);
    EXPECT_EQ(input.layout, shell.layout);
    EXPECT_EQ(input.crosshair, shell.crosshair);
    EXPECT_TRUE(sameKeyLevels(input.keys, shell.keys));
    EXPECT_EQ(input.weapon_keys.melee, shell.weapon_keys.melee);
    EXPECT_EQ(input.key_labels.jump, shell.key_labels.jump);
    EXPECT_EQ(input.show_debug_panel, shell.show_debug_panel);
    EXPECT_EQ(input.overview, shell.overview);
    EXPECT_EQ(input.overview_terrain, shell.overview_terrain);
    EXPECT_EQ(input.overview_structures, shell.overview_structures);
    EXPECT_EQ(input.modal_open, shell.modal_open);
    EXPECT_EQ(input.speed_unit, shell.speed_unit);
    EXPECT_EQ(input.bar_stat_visible, shell.bar_stat_visible);
    EXPECT_EQ(input.fov_deg, shell.fov_deg);
    EXPECT_EQ(input.spectating, shell.spectating);
    EXPECT_EQ(input.followed, shell.followed);
    EXPECT_EQ(input.match, shell.match);
    ASSERT_EQ(input.announcements.size(), 1u);
    EXPECT_EQ(input.announcements[0].segments[0].text, "a");
    ASSERT_EQ(input.event_log.size(), 1u);
    EXPECT_EQ(input.event_log[0].segments[0].text, "b");
}

// -- spectator layout ---------------------------------------------------

TEST(SpectatorHudLinesFromConfigTest, IndicesMapOntoSpectatorElementsInOrder) {
    GameConfig config;
    config.spectator_element_1 = "a";
    config.spectator_element_37 = "b";
    config.spectator_element_64 = "c";
    std::array<std::string, 64> const lines = spectatorHudLinesFromConfig(config);
    EXPECT_EQ(lines[0], "a");
    EXPECT_EQ(lines[36], "b");
    EXPECT_EQ(lines[63], "c");
    EXPECT_EQ(lines[1], GameConfig{}.spectator_element_2);
}

TEST(DefaultSpectatorLayoutTest, ParsesWithZeroErrors) {
    render::HudLayout const layout =
        render::parseHudLayout(spectatorHudLinesFromConfig(GameConfig{}));
    for (render::HudParseError const& e : layout.errors) {
        ADD_FAILURE() << "line " << e.line_index << ": " << e.message;
    }
    EXPECT_FALSE(layout.elements.empty());
}

TEST(DefaultSpectatorLayoutTest, HasTwoTeamListsAndThePlaybackControls) {
    render::HudLayout const layout =
        render::parseHudLayout(spectatorHudLinesFromConfig(GameConfig{}));
    std::vector<int> list_teams;
    int timelines = 0;
    int transports = 0;
    int dials = 0;
    for (render::HudElement const& e : layout.elements) {
        if (e.type == render::HudElementType::k_player_list) list_teams.push_back(e.team);
        if (e.type == render::HudElementType::k_timeline) ++timelines;
        if (e.type == render::HudElementType::k_transport) ++transports;
        if (e.type == render::HudElementType::k_speed_dial) ++dials;
    }
    EXPECT_EQ(list_teams, (std::vector<int>{1, 2}));
    EXPECT_EQ(timelines, 1);
    EXPECT_EQ(transports, 1);
    EXPECT_EQ(dials, 1);
}

// For no followed player and one of either team, at the logical viewports of a 1280x720 and a
// 1920x1080 window and at an unscaled 1920x1080: no two elements that share no group overlap, and
// every sized one keeps the shipped 8 px border.
TEST(DefaultSpectatorLayoutTest, NoOverlapAndTheBorderIsKeptForAnyFollowedTeam) {
    constexpr float k_border = 8.0f;
    render::HudLayout const layout =
        render::parseHudLayout(spectatorHudLinesFromConfig(GameConfig{}));
    for (auto const& [w, h] :
         {std::pair{1280.0f, 720.0f}, std::pair{1536.0f, 864.0f}, std::pair{1920.0f, 1080.0f}}) {
        for (std::optional<std::uint8_t> const team :
             {std::optional<std::uint8_t>{}, std::optional<std::uint8_t>{1},
              std::optional<std::uint8_t>{2}}) {
            SCOPED_TRACE(::testing::Message()
                         << w << "x" << h << " team " << int{team.value_or(0)});
            std::vector<std::pair<render::HudElement, render::HudRect>> placed;
            for (render::HudElement const& authored : layout.elements) {
                std::optional<render::HudElement> const e =
                    render::resolveFollowElement(authored, team);
                if (!e || !e->enabled) continue;
                render::HudRect const r = render::resolveHudRect(*e, w, h, 0.0f, 0.0f);
                if (r.w <= 0.0f || r.h <= 0.0f) continue;
                EXPECT_GE(r.x, k_border) << e->name;
                EXPECT_GE(r.y, k_border) << e->name;
                EXPECT_LE(r.x + r.w, w - k_border) << e->name;
                EXPECT_LE(r.y + r.h, h - k_border) << e->name;
                placed.emplace_back(*e, r);
            }
            ASSERT_FALSE(placed.empty());
            for (std::size_t i = 0; i < placed.size(); ++i) {
                for (std::size_t j = i + 1; j < placed.size(); ++j) {
                    auto const& [ea, a] = placed[i];
                    auto const& [eb, b] = placed[j];
                    if (!ea.group.empty() && ea.group == eb.group) continue;
                    bool const overlap =
                        a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
                    EXPECT_FALSE(overlap) << ea.name << " vs " << eb.name;
                }
            }
        }
    }
}

// -- the queue line in both default layouts -------------------------------------------------

// The rects at 1280x720 of the enabled elements of `type` in `layout`, in order.
std::vector<render::HudRect> enabledRects(render::HudLayout const& layout,
                                          render::HudElementType type) {
    std::vector<render::HudRect> rects;
    for (render::HudElement const& e : layout.elements) {
        if (e.enabled && e.type == type) {
            rects.push_back(render::resolveHudRect(e, 1280.0f, 720.0f, 0.0f, 0.0f));
        }
    }
    return rects;
}

// One enabled queue line sits strictly between the minimap and the score, bottom-aligned with
// the score.
void expectQueueBetweenMinimapAndScore(render::HudLayout const& layout, char const* which) {
    auto const queues = enabledRects(layout, render::HudElementType::k_queue);
    ASSERT_EQ(queues.size(), 1u) << which;
    auto const minimaps = enabledRects(layout, render::HudElementType::k_minimap);
    auto const scores = enabledRects(layout, render::HudElementType::k_score);
    ASSERT_EQ(minimaps.size(), 1u) << which;
    ASSERT_EQ(scores.size(), 1u) << which;
    render::HudRect const& q = queues[0];
    EXPECT_GT(q.x, minimaps[0].x + minimaps[0].w) << which;
    EXPECT_LT(q.x + q.w, scores[0].x) << which;
    EXPECT_FLOAT_EQ(q.y + q.h, scores[0].y + scores[0].h) << which;
}

TEST(DefaultQueueLineTest, SpectatorLayoutHoldsOneQueueBetweenMinimapAndScore) {
    expectQueueBetweenMinimapAndScore(
        render::parseHudLayout(spectatorHudLinesFromConfig(GameConfig{})), "spectator");
}

TEST(DefaultQueueLineTest, PlayerLayoutHoldsOneQueueBetweenMinimapAndScore) {
    expectQueueBetweenMinimapAndScore(render::parseHudLayout(hudLinesFromConfig(GameConfig{})),
                                      "player");
}

TEST(DefaultQueueLineTest, PlayerQueueClearsTheFpsAndPingAnchorsAndSitsAboveTheVoiceTimers) {
    render::HudLayout const layout = render::parseHudLayout(hudLinesFromConfig(GameConfig{}));
    auto const queues = enabledRects(layout, render::HudElementType::k_queue);
    ASSERT_EQ(queues.size(), 1u);
    render::HudRect const& q = queues[0];
    auto const fps = enabledRects(layout, render::HudElementType::k_fps);
    auto const ping = enabledRects(layout, render::HudElementType::k_ping);
    ASSERT_FALSE(fps.empty());
    ASSERT_FALSE(ping.empty());
    for (render::HudRect const& anchor : {fps[0], ping[0]}) {
        EXPECT_GT(q.y, anchor.y + 20.0f);
    }
    auto const timers = enabledRects(layout, render::HudElementType::k_voice_timers);
    ASSERT_FALSE(timers.empty());
    for (render::HudRect const& t : timers) EXPECT_LT(q.y + q.h, t.y);
}

TEST(HudStateInputFromTest, PlaybackPointsAtTheViewsPlaybackOnlyWhileActive) {
    SessionView view;
    view.replay_playback.active = false;
    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).playback, nullptr);
    view.replay_playback.active = true;
    EXPECT_EQ(hudStateInputFrom(view, ShellHudInputs{}).playback, &view.replay_playback);
}

TEST(HudStateInputFromTest, SpectatorLayoutAndRowsAreCopiedFromTheShell) {
    std::vector<render::SpectatorRow> const rows(2);
    ShellHudInputs shell;
    shell.spectator_layout = true;
    shell.spectator_rows = &rows;
    HudStateInput const input = hudStateInputFrom(SessionView{}, shell);
    EXPECT_TRUE(input.spectator_layout);
    EXPECT_EQ(input.spectator_rows, &rows);
}

TEST(HudStateInputFromTest, PlayFieldFlowsThroughToTheHudState) {
    ShellHudInputs shell;
    shell.play_field = circleBounds(1000.0, -2000.0, 200'000.0);
    EXPECT_EQ(buildHudState(hudStateInputFrom(bodiedView(), shell)).play_field, shell.play_field);
}

TEST(HudStateInputFromTest, UnsetPlayFieldStaysUnset) {
    EXPECT_EQ(buildHudState(hudStateInputFrom(bodiedView(), ShellHudInputs{})).play_field,
              std::nullopt);
}

// -- followedReplayKeys -----------------------------------------------------------------------

// A replay view whose recorded inputs are `entries`, playback active.
SessionView replayView(std::vector<ReplayAgentInput> entries, bool active = true) {
    SessionView view;
    view.replay_playback.active = active;
    view.replay_inputs = std::make_shared<std::vector<ReplayAgentInput> const>(std::move(entries));
    return view;
}

ReplayAgentInput jettingEntry(std::uint64_t agent_id) {
    ReplayAgentInput e;
    e.agent_id = agent_id;
    e.input.controls.jet_held = true;
    return e;
}

TEST(FollowedReplayKeysTest, InactivePlaybackYieldsNulloptEvenWithAMatchingEntry) {
    PlayerState const followed = makeSnapshot(4, 0);
    SessionView const view = replayView({jettingEntry(4)}, false);
    EXPECT_EQ(followedReplayKeys(view, &followed), std::nullopt);
}

TEST(FollowedReplayKeysTest, NullFollowedYieldsNullopt) {
    SessionView const view = replayView({jettingEntry(4)});
    EXPECT_EQ(followedReplayKeys(view, nullptr), std::nullopt);
}

TEST(FollowedReplayKeysTest, NoEntryForTheFollowedAgentYieldsNullopt) {
    PlayerState const followed = makeSnapshot(4, 0);
    EXPECT_EQ(followedReplayKeys(replayView({jettingEntry(3), jettingEntry(5)}), &followed),
              std::nullopt);
    EXPECT_EQ(followedReplayKeys(replayView({}), &followed), std::nullopt);
}

TEST(FollowedReplayKeysTest, AMatchingEntryGivesTheSameLevelsAsHudKeyLevelsFromInput) {
    struct Case {
        std::function<void(PlayerInputState&)> set;
        char const* label;
    };
    std::vector<Case> const cases = {
        {[](PlayerInputState&) {}, "nothing held"},
        {[](PlayerInputState& s) { s.controls.jet_held = true; }, "jet_held"},
        {[](PlayerInputState& s) { s.controls.thrust_z = 1; }, "thrust_z up"},
        {[](PlayerInputState& s) { s.controls.thrust_z = -1; }, "thrust_z down"},
        {[](PlayerInputState& s) { s.controls.thrust_z = 0; }, "thrust_z zero"},
        {[](PlayerInputState& s) { s.controls.move_left = true; }, "move_left"},
        {[](PlayerInputState& s) { s.controls.move_right = true; }, "move_right"},
        {[](PlayerInputState& s) { s.controls.move_forward = true; }, "move_forward"},
        {[](PlayerInputState& s) { s.controls.move_back = true; }, "move_back"},
        {[](PlayerInputState& s) { s.controls.ski_held = true; }, "ski_held"},
        {[](PlayerInputState& s) { s.controls.laser_held = true; }, "laser_held"},
        {[](PlayerInputState& s) { s.intents.jump_pressed = true; }, "jump_pressed"},
        {[](PlayerInputState& s) { s.intents.reload_pressed = true; }, "reload_pressed"},
        {[](PlayerInputState& s) { s.intents.throw_held = true; }, "throw_held"},
        {[](PlayerInputState& s) {
             s.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
         },
         "select_slot arm"},
        {[](PlayerInputState& s) {
             s.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
         },
         "select_slot weapon 2"},
        {[](PlayerInputState& s) {
             s.controls.jet_held = true;
             s.controls.thrust_z = 1;
             s.controls.move_forward = true;
             s.controls.move_left = true;
         },
         "jet, up, forward and left together"},
    };
    PlayerState const followed = makeSnapshot(7, 0);
    for (Case const& c : cases) {
        SCOPED_TRACE(c.label);
        ReplayAgentInput e;
        e.agent_id = 7;
        c.set(e.input);
        std::optional<HudKeyLevels> const keys = followedReplayKeys(replayView({e}), &followed);
        ASSERT_TRUE(keys.has_value());
        EXPECT_TRUE(sameKeyLevels(*keys, hudKeyLevelsFromInput(e.input)));
    }
}

TEST(FollowedReplayKeysTest, FireLightsForFireHeldFirePressedOrBothAndNotForNeither) {
    struct Case {
        bool held;
        bool pressed;
        bool lit;
    };
    PlayerState const followed = makeSnapshot(2, 0);
    for (Case const c : {Case{false, false, false}, Case{true, false, true},
                         Case{false, true, true}, Case{true, true, true}}) {
        SCOPED_TRACE(::testing::Message() << "held=" << c.held << " pressed=" << c.pressed);
        ReplayAgentInput e;
        e.agent_id = 2;
        e.input.controls.fire_held = c.held;
        e.input.intents.fire_pressed = c.pressed;
        std::optional<HudKeyLevels> const keys = followedReplayKeys(replayView({e}), &followed);
        ASSERT_TRUE(keys.has_value());
        EXPECT_EQ(keys->fire, c.lit);
        HudKeyLevels others = *keys;
        others.fire = false;
        EXPECT_TRUE(sameKeyLevels(others, HudKeyLevels{}));
    }
}

TEST(FollowedReplayKeysTest, TheFirstOfTwoEntriesWithTheSameIdWins) {
    PlayerState const followed = makeSnapshot(9, 0);
    ReplayAgentInput first;
    first.agent_id = 9;
    first.input.controls.move_left = true;
    ReplayAgentInput second;
    second.agent_id = 9;
    second.input.controls.move_right = true;
    std::optional<HudKeyLevels> const keys =
        followedReplayKeys(replayView({first, second}), &followed);
    ASSERT_TRUE(keys.has_value());
    EXPECT_TRUE(sameKeyLevels(*keys, HudKeyLevels{.move_left = true}));
}

// -- hudStateInputFrom: the keymap's keys -------------------------------------------------------

TEST(HudStateInputFromTest, AMatchingReplayEntryReplacesTheShellKeysAndMarksThemFollowed) {
    PlayerState const followed = makeSnapshot(3, 0);
    ShellHudInputs shell;
    shell.followed = &followed;
    shell.keys = HudKeyLevels{.down = true, .reload = true};
    ReplayAgentInput e = jettingEntry(3);
    HudStateInput const input = hudStateInputFrom(replayView({e}), shell);
    EXPECT_TRUE(sameKeyLevels(input.keys, HudKeyLevels{.jet = true}));
    EXPECT_TRUE(input.keymap_followed);
}

TEST(HudStateInputFromTest, WithoutAMatchingReplayEntryTheShellKeysStayAndAreNotFollowed) {
    PlayerState const followed = makeSnapshot(3, 0);
    ShellHudInputs shell;
    shell.followed = &followed;
    shell.keys = HudKeyLevels{.down = true, .reload = true};
    for (SessionView const& view :
         {replayView({jettingEntry(8)}), replayView({jettingEntry(3)}, false), SessionView{}}) {
        HudStateInput const input = hudStateInputFrom(view, shell);
        EXPECT_TRUE(sameKeyLevels(input.keys, shell.keys));
        EXPECT_FALSE(input.keymap_followed);
    }
}

TEST(BuildHudStateTest, KeymapFollowedIsCarriedToTheHudState) {
    for (bool const followed : {false, true}) {
        HudStateInput input;
        input.keymap_followed = followed;
        EXPECT_EQ(buildHudState(input).keymap_followed, followed);
    }
}

// Smoke: drop's round play field reaches the default layout's minimap through the shell entry
// points.
TEST(MinimapPlayFieldSmokeTest, DropsCircleFieldDrawsTheDefaultMinimapRoundAndFitted) {
    GameMap const map = loadMap("maps/ubd_drop.map.ubd");
    ShellHudInputs shell;
    shell.play_field = effectivePlayBounds(map);
    ASSERT_EQ(shell.play_field->shape, PlayBoundsShape::k_circle);
    HudState const state = buildHudState(hudStateInputFrom(bodiedView(), shell));
    ASSERT_TRUE(state.play_field.has_value());

    render::HudLayout const layout = render::parseHudLayout(hudLinesFromConfig(GameConfig{}));
    auto const it = std::ranges::find_if(layout.elements, [](render::HudElement const& e) {
        return e.type == render::HudElementType::k_minimap;
    });
    ASSERT_NE(it, layout.elements.end());

    PlayBoundsMm const field =
        render::minimapField(state.play_field, map.width_m * 1000.0, map.depth_m * 1000.0);
    render::MinimapViewer const viewer{field.center_x_mm, field.center_y_mm, 1.0};
    render::MinimapFrame const frame = render::minimapFrame(*it, 1280.0f, 720.0f, field, viewer);
    EXPECT_TRUE(frame.round);
    render::HudRect const& d = frame.rect;
    EXPECT_NEAR(d.w, d.h, 1e-3);
    render::OverviewScreenPoint const east = render::overviewToScreen(
        frame.view, field.center_x_mm + field.radius_mm, field.center_y_mm);
    EXPECT_NEAR(east.x, d.x + d.w, 1e-3);

    render::HudElement zoomed = *it;
    zoomed.range_m = 50.0f;
    zoomed.heading_up = true;
    render::MinimapViewer const facing_east{field.center_x_mm, field.center_y_mm, 0.0};
    render::MinimapFrame const turned =
        render::minimapFrame(zoomed, 1280.0f, 720.0f, field, facing_east);
    EXPECT_FALSE(turned.round);
    render::HudRect const configured = render::resolveHudRect(zoomed, 1280.0f, 720.0f, 0, 0);
    EXPECT_FLOAT_EQ(turned.rect.x, configured.x);
    EXPECT_FLOAT_EQ(turned.rect.y, configured.y);
    EXPECT_FLOAT_EQ(turned.rect.w, configured.w);
    EXPECT_FLOAT_EQ(turned.rect.h, configured.h);
    render::OverviewScreenPoint const ahead = render::overviewToScreen(
        turned.view, field.center_x_mm + field.radius_mm, field.center_y_mm);
    EXPECT_NEAR(ahead.x, turned.rect.x + turned.rect.w / 2.0f, 1e-2);
    EXPECT_LT(ahead.y, turned.rect.y + turned.rect.h / 2.0f);
}

}  // namespace
}  // namespace unbound::app
