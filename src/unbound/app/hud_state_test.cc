#include "src/unbound/app/hud_state.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"

// hud_state.hpp's own doc contract: hudLinesFromConfig's index mapping, hudKeyLevelsFrom*'s
// field-by-field rules, and buildHudState's spectate/follow rule plus its field-copy promise.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;

// HudKeyLevels has no operator== (it lives in render/view_state.hpp, not owned by this test) --
// compare field by field.
bool sameKeyLevels(HudKeyLevels const& a, HudKeyLevels const& b) {
    return a.move_left == b.move_left && a.move_right == b.move_right &&
           a.move_forward == b.move_forward && a.move_back == b.move_back && a.jump == b.jump &&
           a.ski == b.ski && a.jet == b.jet && a.attach == b.attach;
}

PlayerState makeSnapshot(std::uint64_t agent_id, std::int64_t x_mm) {
    PlayerState s;
    s.agent_id = agent_id;
    s.position = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), 0 * mm, 0 * mm};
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

TEST(HudKeyLevelsFromActionLevelsTest, EachOfTheEightActionsAloneSetsOnlyItsOwnField) {
    struct Case {
        InputAction action;
        HudKeyLevels expected;
    };
    std::vector<Case> const cases = {
        {InputAction::k_move_left, HudKeyLevels{.move_left = true}},
        {InputAction::k_move_right, HudKeyLevels{.move_right = true}},
        {InputAction::k_move_forward, HudKeyLevels{.move_forward = true}},
        {InputAction::k_move_back, HudKeyLevels{.move_back = true}},
        {InputAction::k_jump, HudKeyLevels{.jump = true}},
        {InputAction::k_ski, HudKeyLevels{.ski = true}},
        {InputAction::k_jet, HudKeyLevels{.jet = true}},
        {InputAction::k_attach, HudKeyLevels{.attach = true}},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(static_cast<int>(c.action));
        ActionLevels levels{};
        levels[static_cast<std::size_t>(c.action)] = true;
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), c.expected));
    }
}

TEST(HudKeyLevelsFromActionLevelsTest, UnrelatedFireActionYieldsAllFalse) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_fire)] = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromActionLevels(levels), HudKeyLevels{}));
}

// Root-cause regression for "up and down keys are not properly highlighted in HUD" (PLAN-
// tutorial-playtest-findings finding 3): configs/default.input.cfg leaves bind_jump/bind_ski EMPTY
// and binds Up/Left Ctrl to the composite bind_up_jump and Down/Space to bind_ski_down instead --
// exactly the sources hudKeyLabels already reads for those two caps' bound-key labels (see
// hud_weapon_keys.cpp). Reading only the elemental InputAction::k_jump/k_ski left the keymap
// element's UP/DOWN caps unlit under the out-of-the-box bindings even while held, while LEFT/
// RIGHT/JET (no composite alternative) lit correctly -- matching the developer's report precisely.
TEST(HudKeyLevelsFromActionLevelsTest, DefaultBindingsCompositeUpJumpAndSkiDownLightTheirCaps) {
    ActionLevels up_jump_levels{};
    up_jump_levels[static_cast<std::size_t>(InputAction::k_up_jump)] = true;
    EXPECT_TRUE(
        sameKeyLevels(hudKeyLevelsFromActionLevels(up_jump_levels), HudKeyLevels{.jump = true}))
        << "the default bind_up_jump binding must light the UP/JUMP cap";

    ActionLevels ski_down_levels{};
    ski_down_levels[static_cast<std::size_t>(InputAction::k_ski_down)] = true;
    EXPECT_TRUE(
        sameKeyLevels(hudKeyLevelsFromActionLevels(ski_down_levels), HudKeyLevels{.ski = true}))
        << "the default bind_ski_down binding must light the DOWN/SKI cap";
}

// -- hudKeyLevelsFromInput -------------------------------------------------------------------

TEST(HudKeyLevelsFromInputTest, DefaultInputYieldsAllFalse) {
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(PlayerInputState{}), HudKeyLevels{}));
}

TEST(HudKeyLevelsFromInputTest, EachOfTheEightFieldsAloneSetsOnlyItsOwnLevel) {
    struct Case {
        std::function<void(PlayerInputState&)> set;
        HudKeyLevels expected;
        char const* label;
    };
    std::vector<Case> const cases = {
        {[](PlayerInputState& s) { s.move_left = true; }, HudKeyLevels{.move_left = true},
         "move_left"},
        {[](PlayerInputState& s) { s.move_right = true; }, HudKeyLevels{.move_right = true},
         "move_right"},
        {[](PlayerInputState& s) { s.move_forward = true; }, HudKeyLevels{.move_forward = true},
         "move_forward"},
        {[](PlayerInputState& s) { s.move_back = true; }, HudKeyLevels{.move_back = true},
         "move_back"},
        {[](PlayerInputState& s) { s.jump_pressed = true; }, HudKeyLevels{.jump = true},
         "jump_pressed"},
        {[](PlayerInputState& s) { s.ski_held = true; }, HudKeyLevels{.ski = true}, "ski_held"},
        {[](PlayerInputState& s) { s.jet_held = true; }, HudKeyLevels{.jet = true}, "jet_held"},
        {[](PlayerInputState& s) { s.attach_held = true; }, HudKeyLevels{.attach = true},
         "attach_held"},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.label);
        PlayerInputState input;
        c.set(input);
        EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), c.expected));
    }
}

TEST(HudKeyLevelsFromInputTest, ThrustZAndDashPressedHaveNoKeyCapAndAreIgnored) {
    PlayerInputState input;
    input.thrust_z = 1;
    input.dash_pressed = true;
    EXPECT_TRUE(sameKeyLevels(hudKeyLevelsFromInput(input), HudKeyLevels{}));
}

// -- crosshairNameFromLayout (PLAN-hud-crosshair-file) ------------------------------------------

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
    EXPECT_EQ(state.snapshot.agent_id, input.snapshot.agent_id);
    EXPECT_EQ(state.snapshot.position.x, input.snapshot.position.x);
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
    EXPECT_EQ(state.snapshot.agent_id, other.agent_id);
    EXPECT_EQ(state.snapshot.position.x, other.position.x);
}

TEST(BuildHudStateTest, FollowedWinsEvenWhenNotSpectating) {
    PlayerState const other = makeSnapshot(42, 2000);
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.spectating = false;
    input.followed = &other;

    EXPECT_EQ(buildHudState(input).snapshot.agent_id, other.agent_id);
}

// -- buildHudState: everything else is a field copy -------------------------------------------

TEST(BuildHudStateTest, EveryOtherFieldIsCopiedThrough) {
    render::HudLayout const layout;
    OverviewFrame const overview;
    OverviewTerrain const terrain;

    HudStateInput input;
    input.app_mode = AppMode::k_birds_eye_select_spawn;
    input.pending_suit_type = SuitType::k_heavy;
    input.fps = 120.0;
    input.max_fps = 240.0;
    input.timing.total_us = 555;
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
    EXPECT_EQ(state.timing.total_us, input.timing.total_us);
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
    HudStateInput const input;  // layout/overview/overview_terrain default nullptr

    HudState const state = buildHudState(input);

    EXPECT_EQ(state.layout, nullptr);
    EXPECT_EQ(state.overview, nullptr);
    EXPECT_EQ(state.overview_terrain, nullptr);
}

TEST(BuildHudStateTest, FieldsNotInHudStateInputAreLeftAtTheirHudStateDefaults) {
    HudState const state = buildHudState(HudStateInput{});

    EXPECT_FALSE(state.gameplay_hud);
    EXPECT_FALSE(state.aim_hud);
    EXPECT_FALSE(state.world_hud);
    EXPECT_EQ(state.viewer_heading_yaw_override, std::nullopt);
}

// -- buildHudState: crosshair (PLAN-hud-crosshair-file) --------------------------------------

TEST(BuildHudStateTest, CrosshairPointerCopiesThroughByIdentity) {
    render::CrosshairSet const set;
    HudStateInput input;
    input.crosshair = &set;

    EXPECT_EQ(buildHudState(input).crosshair, &set);
}

TEST(BuildHudStateTest, CrosshairDefaultsToNull) {
    EXPECT_EQ(buildHudState(HudStateInput{}).crosshair, nullptr);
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

TEST(BuildHudStateTest, ModalOpenFalseStaysFalse) {
    HudStateInput input;
    input.modal_open = false;
    EXPECT_FALSE(buildHudState(input).modal_open);
}

// -- buildHudState: speed_unit (PLAN-hud-polish) -----------------------------------------------

TEST(BuildHudStateTest, SpeedUnitCopiesThrough) {
    HudStateInput input;
    input.speed_unit = render::SpeedUnit::k_mph;

    EXPECT_EQ(buildHudState(input).speed_unit, render::SpeedUnit::k_mph);
}

TEST(BuildHudStateTest, SpeedUnitDefaultsToKmhWhenNotSet) {
    EXPECT_EQ(buildHudState(HudStateInput{}).speed_unit, render::SpeedUnit::k_kmh);
}

// -- buildHudState: bar_stat_visible (PLAN-improve-first-half-of-tutorial) ---------------------

TEST(BuildHudStateTest, BarStatVisibleDefaultsToAllTrue) {
    std::array<bool, 5> const expected{true, true, true, true, true};
    EXPECT_EQ(buildHudState(HudStateInput{}).bar_stat_visible, expected);
}

TEST(BuildHudStateTest, BarStatVisibleCopiesThroughFieldByField) {
    HudStateInput input;
    input.bar_stat_visible = {false, true, false, true, false};

    EXPECT_EQ(buildHudState(input).bar_stat_visible, input.bar_stat_visible);
}

// -- buildHudState: compass_yaw_rad (PLAN-ctf-hud) -----------------------------------------------

TEST(BuildHudStateTest, CompassYawRadEqualsYawFromQuantumOfTheEgosOwnSnapshotWithABody) {
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.snapshot.view_yaw = 16384;  // pi/2
    input.spectating = false;
    input.followed = nullptr;

    HudState const state = buildHudState(input);

    ASSERT_TRUE(state.compass_yaw_rad.has_value());
    EXPECT_EQ(*state.compass_yaw_rad, yawFromQuantum(input.snapshot.view_yaw));
}

TEST(BuildHudStateTest, CompassYawRadUsesTheFollowedAgentsOwnYawWhileSpectating) {
    PlayerState other = makeSnapshot(42, 2000);
    other.view_yaw = 8192;  // pi/4
    HudStateInput input;
    input.snapshot = makeSnapshot(7, 1000);
    input.snapshot.view_yaw = 16384;  // must NOT be read while a followed agent is present
    input.spectating = true;
    input.followed = &other;

    HudState const state = buildHudState(input);

    ASSERT_TRUE(state.compass_yaw_rad.has_value());
    EXPECT_EQ(*state.compass_yaw_rad, yawFromQuantum(other.view_yaw));
}

TEST(BuildHudStateTest, CompassYawRadIsNulloptWhileFreeFlying) {
    HudStateInput input;
    input.spectating = true;
    input.followed = nullptr;

    EXPECT_EQ(buildHudState(input).compass_yaw_rad, std::nullopt);
}

// -- buildHudState: match/local_team/flags/fov_deg/announcements (PLAN-ctf-hud) ------------------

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

}  // namespace
}  // namespace unbound::app
