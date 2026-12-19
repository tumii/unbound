/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/keymap.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <vector>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;

// Builds one frame's ActionLevels with exactly `actions` held.
ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

// The test contract's own baseline: a body, standing on the ground.
EgoContext defaultEgo() {
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = true;
    return ego;
}

TickPoint atMs(std::int64_t ms) { return tickFromNanos(ms * 1'000'000); }

PlayerInputState mapAt(KeyMapper& mapper, ActionLevels const& levels, EgoContext const& ego,
                       KeymapSettings const& settings, std::int64_t ms) {
    return mapper.map(levels, ego, settings, atMs(ms), Vec3d{}, MouseLookAngles{});
}

// --------------------------------------------------------------------------
// Composites: expansion into thrust/jump/ski/attach.
// --------------------------------------------------------------------------

// thrust_z is a pure function of up/down (the header's own \detail: "+1 for
// up-only, -1 for down-only, 0 for neither or both") -- it does not require
// k_jet to also be held; only the sim's own "jetting" gate (state/controls.hpp
// PlayerInputState::thrust_z) decides whether it is ever acted on.
TEST(KeyMapperCompositesTest, SkiDownAloneSkisAndThrustsDownwardWithoutAttaching) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_ski_down}), defaultEgo(), settings, 0);

    EXPECT_TRUE(out.controls.ski_held);
    EXPECT_FALSE(out.controls.attach_held);  // attach_with_ski also needs forward held
    EXPECT_EQ(out.controls.thrust_z, -1);
    EXPECT_FALSE(out.controls.jet_held);
}

TEST(KeyMapperCompositesTest, SkiDownPlusJetThrustsDownward) {
    KeyMapper mapper;
    PlayerInputState const out = mapAt(mapper, with({InputAction::k_ski_down, InputAction::k_jet}),
                                       defaultEgo(), KeymapSettings{}, 0);

    EXPECT_TRUE(out.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, -1);
}

TEST(KeyMapperCompositesTest, SkiDownPlusJetWithJetDownDisabledZerosThrustButKeepsSkiing) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.jet_down_enabled = false;

    PlayerInputState const out = mapAt(mapper, with({InputAction::k_ski_down, InputAction::k_jet}),
                                       defaultEgo(), settings, 0);

    EXPECT_EQ(out.controls.thrust_z, 0);
    EXPECT_TRUE(out.controls.ski_held);
}

TEST(KeyMapperCompositesTest, UpJumpAloneJumpsAndThrustsUpwardEvenWithoutJetHeld) {
    KeyMapper mapper;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_up_jump}), defaultEgo(), KeymapSettings{}, 0);

    EXPECT_TRUE(out.intents.jump_pressed);  // first frame: a rising edge
    EXPECT_FALSE(out.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, 1);
}

TEST(KeyMapperCompositesTest, UpJumpPlusJetThrustsUpward) {
    KeyMapper mapper;
    PlayerInputState const out = mapAt(mapper, with({InputAction::k_up_jump, InputAction::k_jet}),
                                       defaultEgo(), KeymapSettings{}, 0);

    EXPECT_TRUE(out.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, 1);
}

TEST(KeyMapperCompositesTest, UpAndDownTogetherCancelToZeroThrust) {
    KeyMapper mapper;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_up_jump, InputAction::k_ski_down, InputAction::k_jet}),
              defaultEgo(), KeymapSettings{}, 0);

    EXPECT_EQ(out.controls.thrust_z, 0);
}

// --------------------------------------------------------------------------
// k_up_jump_jet: context-sensitive jump-or-jet-up.
// --------------------------------------------------------------------------

TEST(KeyMapperUpJumpJetTest, GroundedEgoJumpsWithoutJetting) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();  // grounded = true

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0);

    EXPECT_TRUE(out.intents.jump_pressed);
    EXPECT_FALSE(out.controls.jet_held);
}

TEST(KeyMapperUpJumpJetTest, AirborneEgoJetsUpInsteadOfJumping) {
    KeyMapper mapper;
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = false;
    ego.attached = false;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0);

    EXPECT_TRUE(out.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, 1);
    EXPECT_FALSE(out.intents.jump_pressed);
}

TEST(KeyMapperUpJumpJetTest, AttachedButNotGroundedStillJumps) {
    KeyMapper mapper;
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = false;
    ego.attached = true;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0);

    EXPECT_TRUE(out.intents.jump_pressed);
}

TEST(KeyMapperUpJumpJetTest, WithoutABodyItIsAJetUpEvenWhenGroundedOrAttached) {
    for (bool const grounded : {false, true}) {
        for (bool const attached : {false, true}) {
            KeyMapper mapper;
            EgoContext ego;
            ego.has_body = false;
            ego.grounded = grounded;
            ego.attached = attached;

            PlayerInputState const out =
                mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0);

            EXPECT_TRUE(out.controls.jet_held) << grounded << attached;
            EXPECT_EQ(out.controls.thrust_z, 1) << grounded << attached;
            EXPECT_FALSE(out.intents.jump_pressed) << grounded << attached;
        }
    }
}

// --------------------------------------------------------------------------
// k_up_jet: a jet with up in every ego class, never a jump; level attach drops the
// composite up of k_up_jet and the composite down of k_ski_down.
// --------------------------------------------------------------------------

struct EgoClass {
    char const* name;
    EgoContext ego;
    bool level_attach;  // has_body && attached
};

std::vector<EgoClass> egoClasses() {
    EgoContext const none;  // no body
    EgoContext const grounded = defaultEgo();
    EgoContext airborne;
    airborne.has_body = true;
    EgoContext attached_grounded = defaultEgo();
    attached_grounded.attached = true;
    EgoContext attached_airborne = airborne;
    attached_airborne.attached = true;
    return {{"no body", none, false},
            {"grounded", grounded, false},
            {"airborne", airborne, false},
            {"attached grounded", attached_grounded, true},
            {"attached airborne", attached_airborne, true}};
}

TEST(KeyMapperUpJetTest, AloneJetsWithoutJumpingAndThrustsUpUnlessAttached) {
    for (EgoClass const& c : egoClasses()) {
        SCOPED_TRACE(c.name);
        KeyMapper mapper;
        ActionLevels const held = with({InputAction::k_up_jet});
        PlayerInputState const press = mapAt(mapper, held, c.ego, KeymapSettings{}, 0);
        PlayerInputState const hold = mapAt(mapper, held, c.ego, KeymapSettings{}, 10);
        for (PlayerInputState const& out : {press, hold}) {
            EXPECT_TRUE(out.controls.jet_held);
            EXPECT_FALSE(out.intents.jump_pressed);
            EXPECT_EQ(out.controls.thrust_z, c.level_attach ? 0 : 1);
        }
    }
}

TEST(KeyMapperUpJetTest, WithoutABodyTheAttachedFlagDoesNotLevel) {
    for (bool const attached : {false, true}) {
        KeyMapper mapper;
        EgoContext ego;
        ego.attached = attached;
        ego.grounded = attached;
        PlayerInputState const out =
            mapAt(mapper, with({InputAction::k_up_jet}), ego, KeymapSettings{}, 0);
        EXPECT_EQ(out.controls.thrust_z, 1) << attached;
    }
}

EgoContext attachedEgo(bool grounded) {
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = grounded;
    ego.attached = true;
    return ego;
}

int thrustOnce(std::initializer_list<InputAction> actions, EgoContext const& ego,
               KeymapSettings const& settings = KeymapSettings{}) {
    KeyMapper mapper;
    return mapAt(mapper, with(actions), ego, settings, 0).controls.thrust_z;
}

TEST(KeyMapperLevelAttachTest, SkiDownPlusJetHoldsLevelAndKeepsSkiing) {
    for (bool const grounded : {false, true}) {
        KeyMapper mapper;
        PlayerInputState const out =
            mapAt(mapper, with({InputAction::k_ski_down, InputAction::k_jet}),
                  attachedEgo(grounded), KeymapSettings{}, 0);
        EXPECT_EQ(out.controls.thrust_z, 0) << grounded;
        EXPECT_TRUE(out.controls.ski_held) << grounded;
        EXPECT_TRUE(out.controls.jet_held) << grounded;
    }
}

TEST(KeyMapperLevelAttachTest, ElementalDownStillThrustsDown) {
    for (bool const grounded : {false, true}) {
        EXPECT_EQ(thrustOnce({InputAction::k_down, InputAction::k_jet}, attachedEgo(grounded)), -1)
            << grounded;
    }
}

TEST(KeyMapperLevelAttachTest, ElementalUpWithUpJetStillThrustsUp) {
    for (bool const grounded : {false, true}) {
        EXPECT_EQ(thrustOnce({InputAction::k_up, InputAction::k_up_jet}, attachedEgo(grounded)), 1)
            << grounded;
    }
}

TEST(KeyMapperLevelAttachTest, UpJumpStillJumpsAndThrustsUp) {
    for (bool const grounded : {false, true}) {
        KeyMapper mapper;
        PlayerInputState const out = mapAt(mapper, with({InputAction::k_up_jump}),
                                           attachedEgo(grounded), KeymapSettings{}, 0);
        EXPECT_TRUE(out.intents.jump_pressed) << grounded;
        EXPECT_EQ(out.controls.thrust_z, 1) << grounded;
    }
}

TEST(KeyMapperLevelAttachTest, UpJetPlusSkiDownHoldsLevel) {
    for (bool const grounded : {false, true}) {
        EXPECT_EQ(
            thrustOnce({InputAction::k_up_jet, InputAction::k_ski_down}, attachedEgo(grounded)), 0)
            << grounded;
    }
}

TEST(KeyMapperLevelAttachTest, NotAttachedEveryCompositeSourceCounts) {
    EgoContext airborne;
    airborne.has_body = true;
    for (EgoContext const& ego : {defaultEgo(), airborne}) {
        SCOPED_TRACE(ego.grounded ? "grounded" : "airborne");
        EXPECT_EQ(thrustOnce({InputAction::k_ski_down, InputAction::k_jet}, ego), -1);
        EXPECT_EQ(thrustOnce({InputAction::k_up_jet, InputAction::k_ski_down}, ego), 0);
        EXPECT_EQ(thrustOnce({InputAction::k_up_jet}, ego), 1);
    }
}

TEST(KeyMapperLevelAttachTest, JetDownDisabledLeavesUpJetUpAgainstSkiDown) {
    KeymapSettings settings;
    settings.jet_down_enabled = false;
    EgoContext airborne;
    airborne.has_body = true;
    EXPECT_EQ(thrustOnce({InputAction::k_up_jet, InputAction::k_ski_down}, airborne, settings), 1);
}

TEST(KeyMapperLevelAttachTest, AttachmentFlipChangesThrustWithNoCarryOver) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_up_jet});
    EgoContext detached = attachedEgo(false);
    detached.attached = false;
    EXPECT_EQ(mapAt(mapper, held, attachedEgo(false), KeymapSettings{}, 0).controls.thrust_z, 0);
    EXPECT_EQ(mapAt(mapper, held, detached, KeymapSettings{}, 10).controls.thrust_z, 1);
    EXPECT_EQ(mapAt(mapper, held, attachedEgo(false), KeymapSettings{}, 20).controls.thrust_z, 0);
}

// --------------------------------------------------------------------------
// Rising-edge behavior: jump_pressed/fire_pressed fire once per press, and
// reset() suppresses a fresh edge for an action still held across it.
// --------------------------------------------------------------------------

TEST(KeyMapperEdgesTest, HoldingUpJumpFiresPressedOnlyOnTheFirstFrame) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_up_jump});

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.jump_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.jump_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 20).intents.jump_pressed);
}

TEST(KeyMapperEdgesTest, ReleasingThenPressingUpJumpFiresAgain) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_up_jump});
    ActionLevels const released{};

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.jump_pressed);
    EXPECT_FALSE(mapAt(mapper, released, defaultEgo(), KeymapSettings{}, 10).intents.jump_pressed);
    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 20).intents.jump_pressed);
}

TEST(KeyMapperEdgesTest, ResetSuppressesAFreshEdgeUntilReleasedAndRepressed) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_up_jump});

    ASSERT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.jump_pressed);
    mapper.reset();
    // Still held across reset(): no fresh edge yet.
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.jump_pressed);
    // Released, then pressed again: a genuine fresh edge.
    EXPECT_FALSE(
        mapAt(mapper, ActionLevels{}, defaultEgo(), KeymapSettings{}, 20).intents.jump_pressed);
    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 30).intents.jump_pressed);
}

TEST(KeyMapperEdgesTest, FireHeldIsLevelWhileFirePressedIsTheRisingEdge) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_fire});
    ActionLevels const released{};

    PlayerInputState const first = mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0);
    EXPECT_TRUE(first.controls.fire_held);
    EXPECT_TRUE(first.intents.fire_pressed);

    PlayerInputState const second = mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10);
    EXPECT_TRUE(second.controls.fire_held);
    EXPECT_FALSE(second.intents.fire_pressed);

    PlayerInputState const off = mapAt(mapper, released, defaultEgo(), KeymapSettings{}, 20);
    EXPECT_FALSE(off.controls.fire_held);
    EXPECT_FALSE(off.intents.fire_pressed);

    PlayerInputState const again = mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 30);
    EXPECT_TRUE(again.controls.fire_held);
    EXPECT_TRUE(again.intents.fire_pressed);
}

TEST(KeyMapperEdgesTest, MeleeHeldIsLevelWhileMeleePressedIsTheRisingEdge) {
    KeyMapper mapper;
    ActionLevels const down = with({InputAction::k_melee_attack});
    ActionLevels const up{};
    struct Frame {
        ActionLevels const* levels;
        bool held;
        bool pressed;
    };
    Frame const frames[] = {
        {&up, false, false}, {&down, true, true}, {&down, true, false}, {&up, false, false}};
    std::int64_t ms = 0;
    for (Frame const& f : frames) {
        PlayerInputState const out = mapAt(mapper, *f.levels, defaultEgo(), KeymapSettings{}, ms);
        EXPECT_EQ(out.controls.melee_held, f.held) << ms;
        EXPECT_EQ(out.intents.melee_pressed, f.pressed) << ms;
        ms += 10;
    }
}

TEST(KeyMapperEdgesTest, FireAloneLeavesMeleeHeldFalse) {
    KeyMapper mapper;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_fire}), defaultEgo(), KeymapSettings{}, 0);
    EXPECT_TRUE(out.controls.fire_held);
    EXPECT_FALSE(out.controls.melee_held);
}

TEST(KeyMapperEdgesTest, MeleeAloneLeavesFireHeldFalse) {
    KeyMapper mapper;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_melee_attack}), defaultEgo(), KeymapSettings{}, 0);
    EXPECT_TRUE(out.controls.melee_held);
    EXPECT_FALSE(out.controls.fire_held);
}

// --------------------------------------------------------------------------
// Dash: a jet rising edge within dash_double_tap_window of the previous one.
// --------------------------------------------------------------------------

TEST(KeyMapperDashTest, FirstEverJetPressNeverDashes) {
    KeyMapper mapper;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_jet}), defaultEgo(), KeymapSettings{}, 0);
    EXPECT_FALSE(out.intents.dash_pressed);
}

TEST(KeyMapperDashTest, SecondPressWithinTheWindowDashes) {
    KeyMapper mapper;
    KeymapSettings const settings;  // default 300ms window
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, defaultEgo(), settings, 0);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
    PlayerInputState const second = mapAt(mapper, pressed, defaultEgo(), settings, 200);

    EXPECT_TRUE(second.intents.dash_pressed);
}

TEST(KeyMapperDashTest, SecondPressAfterTheWindowDoesNotDash) {
    KeyMapper mapper;
    KeymapSettings const settings;  // default 300ms window
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, defaultEgo(), settings, 0);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
    PlayerInputState const second = mapAt(mapper, pressed, defaultEgo(), settings, 400);

    EXPECT_FALSE(second.intents.dash_pressed);
}

TEST(KeyMapperDashTest, ThreeRapidPressesDashOnTheSecondAndThird) {
    KeyMapper mapper;
    KeymapSettings const settings;  // default 300ms window
    ActionLevels const pressed = with({InputAction::k_jet});

    PlayerInputState const first = mapAt(mapper, pressed, defaultEgo(), settings, 0);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 50);
    PlayerInputState const second = mapAt(mapper, pressed, defaultEgo(), settings, 100);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 150);
    PlayerInputState const third = mapAt(mapper, pressed, defaultEgo(), settings, 200);

    EXPECT_FALSE(first.intents.dash_pressed);
    EXPECT_TRUE(second.intents.dash_pressed);
    EXPECT_TRUE(third.intents.dash_pressed);
}

TEST(KeyMapperDashTest, ANarrowerCustomWindowRejectsA200MsGap) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.dash_double_tap_window = 50'000'000 * ns;  // 50ms
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, defaultEgo(), settings, 0);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
    PlayerInputState const second = mapAt(mapper, pressed, defaultEgo(), settings, 200);

    EXPECT_FALSE(second.intents.dash_pressed);
}

TEST(KeyMapperDashTest, UpJetDoubleTapDashesLikeJet) {
    for (InputAction const key : {InputAction::k_jet, InputAction::k_up_jet}) {
        KeyMapper mapper;
        KeymapSettings const settings;  // default 300ms window
        ActionLevels const pressed = with({key});
        PlayerInputState const first = mapAt(mapper, pressed, defaultEgo(), settings, 0);
        mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
        PlayerInputState const second = mapAt(mapper, pressed, defaultEgo(), settings, 200);
        EXPECT_FALSE(first.intents.dash_pressed) << static_cast<int>(key);
        EXPECT_TRUE(second.intents.dash_pressed) << static_cast<int>(key);
    }
}

TEST(KeyMapperDashTest, UpJetTapsOutsideTheWindowDoNotDash) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.dash_double_tap_window = 50'000'000 * ns;  // 50ms
    ActionLevels const pressed = with({InputAction::k_up_jet});
    mapAt(mapper, pressed, defaultEgo(), settings, 0);
    mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
    EXPECT_FALSE(mapAt(mapper, pressed, defaultEgo(), settings, 200).intents.dash_pressed);
}

// --------------------------------------------------------------------------
// dash_while_carrying -- with the setting off (default) and
// ego.arm_item == k_flag, a would-be dash never sets dash_pressed at all; the double-tap is
// consumed, not deferred.
// --------------------------------------------------------------------------

TEST(KeyMapperDashWhileCarryingTest, DefaultSettingSuppressesADashWhileCarryingTheFlag) {
    KeyMapper mapper;
    KeymapSettings const settings;  // dash_while_carrying defaults to false
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_flag;
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, ego, settings, 0);
    mapAt(mapper, ActionLevels{}, ego, settings, 50);
    PlayerInputState const second = mapAt(mapper, pressed, ego, settings, 200);

    EXPECT_FALSE(second.intents.dash_pressed);
}

TEST(KeyMapperDashWhileCarryingTest, SettingOnAllowsTheDashWhileCarryingTheFlag) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.dash_while_carrying = true;
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_flag;
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, ego, settings, 0);
    mapAt(mapper, ActionLevels{}, ego, settings, 50);
    PlayerInputState const second = mapAt(mapper, pressed, ego, settings, 200);

    EXPECT_TRUE(second.intents.dash_pressed);
}

TEST(KeyMapperDashWhileCarryingTest, DefaultSettingNeverSuppressesADashWhileNotCarryingTheFlag) {
    KeyMapper mapper;
    KeymapSettings const settings;  // default, off
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_grenade;  // not carrying
    ActionLevels const pressed = with({InputAction::k_jet});

    mapAt(mapper, pressed, ego, settings, 0);
    mapAt(mapper, ActionLevels{}, ego, settings, 50);
    PlayerInputState const second = mapAt(mapper, pressed, ego, settings, 200);

    EXPECT_TRUE(second.intents.dash_pressed);
}

// The header's own \detail: "m_last_jet_rise still advances to now exactly as it would
// otherwise" -- a suppressed press still counts as a rise for the NEXT press's own window check,
// so dropping the flag right after a suppressed press still lets a soon-after press dash (rather
// than reading as a stale/fresh first tap against some earlier baseline).
TEST(KeyMapperDashWhileCarryingTest,
     ASuppressedPressStillAdvancesTheRiseTimeForTheNextPressOnceTheFlagIsDropped) {
    KeyMapper mapper;
    KeymapSettings const settings;  // off
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_flag;
    ActionLevels const pressed = with({InputAction::k_jet});

    PlayerInputState const first = mapAt(mapper, pressed, ego, settings, 0);
    mapAt(mapper, ActionLevels{}, ego, settings, 50);
    // Within the 300ms window of the first press -- would dash, but the flag suppresses it.
    PlayerInputState const second = mapAt(mapper, pressed, ego, settings, 250);
    mapAt(mapper, ActionLevels{}, ego, settings, 300);

    ego.arm_item = ArmItem::k_grenade;  // the flag is not held
    // 150ms after the suppressed press's own rise (250) -- within ITS window, but more than
    // 300ms after the very first press (0), so only a correctly-advanced rise time dashes here.
    PlayerInputState const third = mapAt(mapper, pressed, ego, settings, 400);

    EXPECT_FALSE(first.intents.dash_pressed);
    EXPECT_FALSE(second.intents.dash_pressed) << "suppressed while carrying with the setting off";
    EXPECT_TRUE(third.intents.dash_pressed)
        << "the suppressed press's own rise time must still count toward the next window";
}

// --------------------------------------------------------------------------
// Attach engage: by key, by ski (attach_with_ski), or by a movement
// direction into a facing face normal (attach_with_direction).
// --------------------------------------------------------------------------

TEST(KeyMapperAttachEngageTest, AttachKeyAloneEngages) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_attach}), defaultEgo(), settings, 0);
    EXPECT_TRUE(out.controls.attach_held);
}

TEST(KeyMapperAttachEngageTest, MovingIntoTheFacingNormalEngagesWhenEnabled) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_direction = true;
    EgoContext ego = defaultEgo();
    ego.facing_face_normal = Vec3d{-1.0, 0.0, 0.0};

    PlayerInputState const out = mapper.map(with({InputAction::k_move_forward}), ego, settings,
                                            atMs(0), Vec3d{}, MouseLookAngles{0.0, 0.0});

    EXPECT_TRUE(out.controls.attach_held);
}

TEST(KeyMapperAttachEngageTest, MovingAwayFromTheFacingNormalDoesNotEngage) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_direction = true;
    EgoContext ego = defaultEgo();
    ego.facing_face_normal = Vec3d{-1.0, 0.0, 0.0};

    PlayerInputState const out = mapper.map(with({InputAction::k_move_back}), ego, settings,
                                            atMs(0), Vec3d{}, MouseLookAngles{0.0, 0.0});

    EXPECT_FALSE(out.controls.attach_held);
}

TEST(KeyMapperAttachEngageTest, NoFacingNormalNeverEngagesByDirection) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_direction = true;
    EgoContext ego = defaultEgo();
    ego.facing_face_normal = std::nullopt;

    PlayerInputState const out = mapper.map(with({InputAction::k_move_forward}), ego, settings,
                                            atMs(0), Vec3d{}, MouseLookAngles{0.0, 0.0});

    EXPECT_FALSE(out.controls.attach_held);
}

// --------------------------------------------------------------------------
// attach_mode == k_toggle.
// --------------------------------------------------------------------------

TEST(KeyMapperAttachToggleTest, PressAndReleaseLatchesOnThenAPressAndReleaseLatchesOff) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_toggle;
    EgoContext const ego = defaultEgo();

    EXPECT_TRUE(
        mapAt(mapper, with({InputAction::k_attach}), ego, settings, 0).controls.attach_held);
    EXPECT_TRUE(mapAt(mapper, ActionLevels{}, ego, settings, 10).controls.attach_held);
    EXPECT_TRUE(mapAt(mapper, ActionLevels{}, ego, settings, 20).controls.attach_held);

    EXPECT_FALSE(
        mapAt(mapper, with({InputAction::k_attach}), ego, settings, 30).controls.attach_held);
    EXPECT_FALSE(mapAt(mapper, ActionLevels{}, ego, settings, 40).controls.attach_held);
}

TEST(KeyMapperAttachToggleTest, ClearsItselfTheFrameTheEgoStopsBeingAttached) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_toggle;
    EgoContext ego = defaultEgo();

    ASSERT_TRUE(
        mapAt(mapper, with({InputAction::k_attach}), ego, settings, 0).controls.attach_held);

    ego.attached = true;  // the ride actually took
    EXPECT_TRUE(mapAt(mapper, ActionLevels{}, ego, settings, 10).controls.attach_held);

    ego.attached = false;  // rode off the end
    EXPECT_FALSE(mapAt(mapper, ActionLevels{}, ego, settings, 20).controls.attach_held);
}

EgoContext egoBeside(std::optional<Vec3d> normal) {
    EgoContext ego = defaultEgo();
    ego.grounded = false;
    ego.facing_face_normal = normal;
    return ego;
}

EgoContext attachedBeside(std::optional<Vec3d> normal) {
    EgoContext ego = egoBeside(normal);
    ego.attached = true;
    return ego;
}

// The face's outward normal is +x throughout.
Vec3d const k_plus_x_normal{1.0, 0.0, 0.0};

bool attachHeldAt(KeyMapper& mapper, std::initializer_list<InputAction> actions,
                  EgoContext const& ego, double yaw, std::int64_t ms,
                  KeymapSettings const& settings = KeymapSettings{}) {
    return mapper.map(with(actions), ego, settings, atMs(ms), Vec3d{}, MouseLookAngles{yaw, 0.0})
        .controls.attach_held;
}

TEST(KeyMapperAttachRearmTest, ResetClearsTheBlock) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    std::initializer_list<InputAction> const ski = {InputAction::k_ski,
                                                    InputAction::k_move_forward};
    ASSERT_TRUE(attachHeldAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_FALSE(
        attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump},
                     attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    ASSERT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    mapper.reset();
    EXPECT_TRUE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 30, settings));
}

// --------------------------------------------------------------------------
// The re-arm block in k_hold and k_toggle (engage by ski with forward held).
// --------------------------------------------------------------------------

KeymapSettings modeWithSki(AttachMode mode) {
    KeymapSettings settings;
    settings.attach_mode = mode;
    settings.attach_with_ski = true;
    return settings;
}

TEST(KeyMapperAttachRearmTest, HoldJumpOffBlocksTheHeldEngageUntilItRisesAgain) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski,
                                                    InputAction::k_move_forward};
    ASSERT_TRUE(attachHeldAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    EXPECT_FALSE(
        attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump},
                     attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 30, settings));
    EXPECT_FALSE(attachHeldAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 40, settings));
    EXPECT_TRUE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 50, settings));
}

TEST(KeyMapperAttachRearmTest, HoldBlockLiftsOnAFrameWithNoFace) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski,
                                                    InputAction::k_move_forward};
    ASSERT_TRUE(attachHeldAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_FALSE(
        attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump},
                     attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    // The ego leaves the lock here (itself a lost-lock clear), then the face drops out of reach.
    ASSERT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    attachHeldAt(mapper, ski, egoBeside(std::nullopt), 0.0, 30, settings);
    EXPECT_TRUE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 40, settings));
}

TEST(KeyMapperAttachRearmTest, HoldLostLockBlocksTheHeldEngage) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski,
                                                    InputAction::k_move_forward};
    ASSERT_TRUE(attachHeldAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
}

TEST(KeyMapperAttachRearmTest, ToggleJumpOffClearsTheToggleAndOnePressBothLiftsAndToggles) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_toggle);
    ASSERT_TRUE(attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                             egoBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_TRUE(attachHeldAt(mapper, {}, attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(attachHeldAt(mapper, {InputAction::k_jump}, attachedBeside(k_plus_x_normal), 0.0,
                              20, settings));
    EXPECT_FALSE(attachHeldAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 30, settings));
    EXPECT_TRUE(attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                             egoBeside(k_plus_x_normal), 0.0, 40, settings));
}

TEST(KeyMapperAttachRearmTest, ResetClearsTheToggle) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_toggle);
    ASSERT_TRUE(attachHeldAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                             egoBeside(k_plus_x_normal), 0.0, 0, settings));
    mapper.reset();
    EXPECT_FALSE(attachHeldAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 10, settings));
}

// --------------------------------------------------------------------------
// The default settings and the k_hold engage classes.
// --------------------------------------------------------------------------

TEST(KeymapSettingsTest, DefaultsToHoldWithSkiEngaging) {
    KeymapSettings const settings;
    EXPECT_EQ(settings.attach_mode, AttachMode::k_hold);
    EXPECT_TRUE(settings.attach_with_ski);
}

// One way to engage in k_hold. The lock face's outward normal is -x, so at yaw 0 forward moves
// into it.
struct EngageClass {
    char const* name;
    KeymapSettings settings;
    ActionLevels engage;
};

std::vector<EngageClass> engageClasses() {
    KeymapSettings by_ski;
    by_ski.attach_with_ski = true;
    KeymapSettings by_key;
    by_key.attach_with_ski = false;
    KeymapSettings by_direction;
    by_direction.attach_with_ski = false;
    by_direction.attach_with_direction = true;
    return {{"ski", by_ski, with({InputAction::k_ski, InputAction::k_move_forward})},
            {"key", by_key, with({InputAction::k_attach})},
            {"direction", by_direction, with({InputAction::k_move_forward})}};
}

Vec3d const k_minus_x_normal{-1.0, 0.0, 0.0};

ActionLevels plusJump(ActionLevels levels) {
    levels[static_cast<std::size_t>(InputAction::k_jump)] = true;
    return levels;
}

bool heldAt(KeyMapper& mapper, ActionLevels const& levels, EgoContext const& ego,
            KeymapSettings const& settings, std::int64_t ms) {
    return mapAt(mapper, levels, ego, settings, ms).controls.attach_held;
}

/// \brief Locks on the -x face with `c`'s engage held, jumps and comes off it, with the engage
///   held throughout; leaves the mapper with the re-arm block set at that face.
void blockAtTheFace(KeyMapper& mapper, EngageClass const& c) {
    ASSERT_TRUE(heldAt(mapper, c.engage, egoBeside(k_minus_x_normal), c.settings, 0)) << c.name;
    ASSERT_TRUE(heldAt(mapper, c.engage, attachedBeside(k_minus_x_normal), c.settings, 10))
        << c.name;
    ASSERT_FALSE(
        heldAt(mapper, plusJump(c.engage), attachedBeside(k_minus_x_normal), c.settings, 20))
        << c.name;
    ASSERT_FALSE(heldAt(mapper, c.engage, egoBeside(k_minus_x_normal), c.settings, 30)) << c.name;
}

TEST(KeyMapperAttachHoldTest, EachEngageClassReportsItsLevelWithNoBlock) {
    for (EngageClass const& c : engageClasses()) {
        KeyMapper mapper;
        EgoContext const ego = egoBeside(k_minus_x_normal);
        EXPECT_FALSE(heldAt(mapper, ActionLevels{}, ego, c.settings, 0)) << c.name;
        EXPECT_TRUE(heldAt(mapper, c.engage, ego, c.settings, 10)) << c.name;
        EXPECT_TRUE(heldAt(mapper, c.engage, ego, c.settings, 20)) << c.name;
        EXPECT_FALSE(heldAt(mapper, ActionLevels{}, ego, c.settings, 30)) << c.name;
    }
}

TEST(KeyMapperAttachHoldTest, ASideKeyNeverEngagesWithTheSkiEngageOff) {
    KeymapSettings settings;
    settings.attach_with_ski = false;
    for (InputAction const key : {InputAction::k_move_left, InputAction::k_move_right}) {
        for (Vec3d const normal : {Vec3d{0.0, 1.0, 0.0}, Vec3d{0.0, -1.0, 0.0}}) {
            KeyMapper mapper;
            EXPECT_FALSE(heldAt(mapper, with({key}), egoBeside(normal), settings, 0));
            EXPECT_FALSE(
                heldAt(mapper, with({key, InputAction::k_ski}), egoBeside(normal), settings, 10));
        }
    }
}

TEST(KeyMapperAttachHoldTest, ASideKeyWithSkiHeldLeavesALockAttached) {
    KeymapSettings const settings;
    for (InputAction const key : {InputAction::k_move_left, InputAction::k_move_right}) {
        for (Vec3d const normal : {Vec3d{0.0, 1.0, 0.0}, Vec3d{0.0, -1.0, 0.0}}) {
            KeyMapper mapper;
            EgoContext const locked = attachedBeside(normal);
            ASSERT_TRUE(heldAt(mapper, with({InputAction::k_ski, InputAction::k_move_forward}),
                               locked, settings, 0));
            EXPECT_TRUE(heldAt(mapper, with({InputAction::k_ski, InputAction::k_move_forward, key}),
                               locked, settings, 10));
            EXPECT_TRUE(heldAt(mapper, with({InputAction::k_ski, InputAction::k_move_forward, key}),
                               locked, settings, 20));
        }
    }
}

TEST(KeyMapperAttachHoldTest, AfterAJumpOffTheHeldEngageStaysBlockedAtTheSameFace) {
    for (EngageClass const& c : engageClasses()) {
        KeyMapper mapper;
        blockAtTheFace(mapper, c);
        for (std::int64_t ms = 40; ms < 100; ms += 10) {
            EXPECT_FALSE(heldAt(mapper, c.engage, egoBeside(k_minus_x_normal), c.settings, ms))
                << c.name;
        }
    }
}

TEST(KeyMapperAttachHoldTest, ARisingEngageLiftsTheBlockAndEngagesOnTheSameFrame) {
    for (EngageClass const& c : engageClasses()) {
        KeyMapper mapper;
        blockAtTheFace(mapper, c);
        EgoContext const ego = egoBeside(k_minus_x_normal);
        ASSERT_FALSE(heldAt(mapper, ActionLevels{}, ego, c.settings, 40)) << c.name;
        EXPECT_TRUE(heldAt(mapper, c.engage, ego, c.settings, 50)) << c.name;
    }
}

TEST(KeyMapperAttachHoldTest, AnOpposedFaceLiftsTheBlock) {
    for (EngageClass const& c : engageClasses()) {
        if (c.settings.attach_with_direction) continue;  // the engage needs the original face
        KeyMapper mapper;
        blockAtTheFace(mapper, c);
        EXPECT_TRUE(heldAt(mapper, c.engage, egoBeside(k_plus_x_normal), c.settings, 40)) << c.name;
    }
}

TEST(KeyMapperAttachHoldTest, ANormalWithNoHorizontalPartLiftsTheBlock) {
    EngageClass const c = engageClasses().front();
    KeyMapper mapper;
    blockAtTheFace(mapper, c);
    EXPECT_TRUE(heldAt(mapper, c.engage, egoBeside(Vec3d{0.0, 0.0, 1.0}), c.settings, 40));
}

// The face turned from the stored -x so that dot(n_h, stored) is `cosine`.
Vec3d turnedFromMinusX(double cosine) {
    return Vec3d{-cosine, std::sqrt(1.0 - cosine * cosine), 0.0};
}

// Rounding in the normal's horizontal unit vector is far below the margin; the test does not
// depend on which side of the comparison an exact tie lands through that rounding.
constexpr double k_cosine_margin = 1e-9;

TEST(KeyMapperAttachHoldTest, AFaceTurnedJustPastTheSameFaceLimitLiftsTheBlock) {
    EngageClass const c = engageClasses().front();
    KeyMapper mapper;
    blockAtTheFace(mapper, c);
    Vec3d const turned = turnedFromMinusX(k_rearm_face_min_cos - k_cosine_margin);
    EXPECT_TRUE(heldAt(mapper, c.engage, egoBeside(turned), c.settings, 40));
}

TEST(KeyMapperAttachHoldTest, AFaceTurnedToTheSameFaceLimitKeepsTheBlock) {
    EngageClass const c = engageClasses().front();
    KeyMapper mapper;
    blockAtTheFace(mapper, c);
    Vec3d const turned = turnedFromMinusX(k_rearm_face_min_cos + k_cosine_margin);
    EXPECT_FALSE(heldAt(mapper, c.engage, egoBeside(turned), c.settings, 40));
}

// --------------------------------------------------------------------------
// Weapon selection.
// --------------------------------------------------------------------------

TEST(KeyMapperWeaponsTest, SlotPressSelectsTheNthOccupiedNonMeleeSlotThenSelectsNothing) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();  // every slot occupied by default (see defaultEgo)
    ego.current_slot = 0;

    // k_weapon_slot_2 -> the 2nd occupied non-melee slot -- slot index 2 (small).
    PlayerInputState const pressed =
        mapAt(mapper, with({InputAction::k_weapon_slot_2}), ego, KeymapSettings{}, 0);
    EXPECT_EQ(pressed.intents.select_slot, 2);

    PlayerInputState const next_frame =
        mapAt(mapper, ActionLevels{}, ego, KeymapSettings{}, 10);  // ego.current_slot unchanged
    EXPECT_FALSE(next_frame.intents.select_slot.has_value());
}

TEST(KeyMapperWeaponsTest, SlotPressWithNoNthOccupiedNonMeleeSlotIsANoOp) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    // A light-style loadout: only sidearm (index 1) and small (index 2) occupied.
    ego.weapons = {weapon::WeaponType::k_sword,
                   weapon::WeaponType::k_pistol,
                   weapon::WeaponType::k_disc_launcher_s,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none};
    ego.current_slot = 0;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_slot_3}), ego, KeymapSettings{}, 0);
    EXPECT_FALSE(out.intents.select_slot.has_value());
}

// A gap between occupied slots shifts the "n-th occupied" indexing: the 2nd
// occupied non-melee slot is the medium slot (index 3) here, not index 2,
// since the small slot (index 2) is empty.
TEST(KeyMapperWeaponsTest, SlotPressOnALoadoutWithAGapSkipsTheEmptySlot) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    ego.weapons = {weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
                   weapon::WeaponType::k_none,  weapon::WeaponType::k_disc_launcher_m,
                   weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    ego.current_slot = 0;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_slot_2}), ego, KeymapSettings{}, 0);
    EXPECT_EQ(out.intents.select_slot, 3);
}

// Holding a slot key across two frames must select only on the rising edge,
// not re-fire every frame it's held: change the ego's own inventory under a
// still-held key and confirm the second frame selects nothing rather than
// re-running nthWeaponSlot against
// the new weapons.
TEST(KeyMapperWeaponsTest, HoldingASlotKeyAcrossTwoFramesSelectsOnlyOnTheFirst) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();  // every slot occupied by default
    ego.current_slot = 0;
    ActionLevels const held = with({InputAction::k_weapon_slot_2});

    PlayerInputState const first = mapAt(mapper, held, ego, KeymapSettings{}, 0);
    EXPECT_EQ(first.intents.select_slot, 2);

    ego.weapons = {weapon::WeaponType::k_sword,  weapon::WeaponType::k_none,
                   weapon::WeaponType::k_pistol, weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    PlayerInputState const second = mapAt(mapper, held, ego, KeymapSettings{}, 10);
    EXPECT_FALSE(second.intents.select_slot.has_value());
}

TEST(KeyMapperWeaponsTest, SlotMeleeAlwaysSelectsSlotZero) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    ego.current_slot = 2;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_slot_melee}), ego, KeymapSettings{}, 0);
    EXPECT_EQ(out.intents.select_slot, 0);
}

TEST(KeyMapperWeaponsTest, SlotArmChangesNothing) {
    KeyMapper mapper_a;
    KeyMapper mapper_b;
    EgoContext ego = defaultEgo();
    ego.current_slot = 1;

    PlayerInputState const with_arm =
        mapAt(mapper_a, with({InputAction::k_weapon_slot_arm}), ego, KeymapSettings{}, 0);
    PlayerInputState const without = mapAt(mapper_b, ActionLevels{}, ego, KeymapSettings{}, 0);
    EXPECT_EQ(with_arm.intents.select_slot, without.intents.select_slot);
}

// --------------------------------------------------------------------------
// With the arm a weapon slot (ego.arm_item == k_weapon and the arm slot
// occupied), F (k_throw) and k_weapon_slot_arm both select InventorySlot::k_arm instead of
// driving throw_held; with the utility arm (any other arm_item), both keep their usual
// behaviour.
// --------------------------------------------------------------------------

EgoContext armWeaponEgo() {
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_weapon;
    ego.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    return ego;
}

TEST(KeyMapperArmWeaponTest, ThrowRisingEdgeSelectsTheArmSlotAndNeverSetsThrowHeld) {
    KeyMapper mapper;
    EgoContext const ego = armWeaponEgo();

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_throw}), ego, KeymapSettings{}, 0);

    EXPECT_EQ(out.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_arm));
    EXPECT_FALSE(out.intents.throw_held);
}

TEST(KeyMapperArmWeaponTest, WeaponSlotArmRisingEdgeAlsoSelectsTheArmSlot) {
    KeyMapper mapper;
    EgoContext const ego = armWeaponEgo();

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_slot_arm}), ego, KeymapSettings{}, 0);

    EXPECT_EQ(out.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_arm));
}

// A held throw key (no fresh rising edge) must not repeatedly re-select the arm slot away from
// whatever the ego has since switched to -- only the edge itself sets select_slot.
TEST(KeyMapperArmWeaponTest, HoldingThrowPastTheFirstFrameSelectsNothing) {
    KeyMapper mapper;
    EgoContext ego = armWeaponEgo();
    ActionLevels const held = with({InputAction::k_throw});

    PlayerInputState const first = mapAt(mapper, held, ego, KeymapSettings{}, 0);
    EXPECT_EQ(first.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_arm));

    ego.current_slot =
        static_cast<std::uint8_t>(InventorySlot::k_arm);  // the sim actually switched
    PlayerInputState const second = mapAt(mapper, held, ego, KeymapSettings{}, 10);
    EXPECT_FALSE(second.intents.select_slot.has_value());
    EXPECT_FALSE(second.intents.throw_held);
}

// The utility arm (the default, non-weapon arm_item): F still drives throw_held with no edge of
// its own, and nothing is selected -- exactly ThrowHeldTracksTheLevelDirectlyWithNoEdgeGating
// above, restated with an explicit select_slot check.
TEST(KeyMapperArmWeaponTest, UtilityArmThrowSetsThrowHeldAndSelectsNothing) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();  // arm_item defaults to k_grenade
    ego.current_slot = 2;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_throw}), ego, KeymapSettings{}, 0);

    EXPECT_TRUE(out.intents.throw_held);
    EXPECT_FALSE(out.intents.select_slot.has_value());
}

// arm_item == k_weapon with an EMPTY arm slot (weapons[k_arm] == k_none, e.g. mid-loadout-edit)
// is documented as NOT arm_is_weapon -- F must behave like the utility arm, not select an empty
// slot.
TEST(KeyMapperArmWeaponTest, WeaponArmItemWithAnEmptyArmSlotBehavesLikeTheUtilityArm) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    ego.arm_item = ArmItem::k_weapon;
    ego.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    ego.current_slot = 1;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_throw}), ego, KeymapSettings{}, 0);

    EXPECT_TRUE(out.intents.throw_held);
    EXPECT_FALSE(out.intents.select_slot.has_value());
}

TEST(KeyMapperWeaponsTest, WeaponNextSkipsEmptySlots) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    ego.weapons = {weapon::WeaponType::k_sword,
                   weapon::WeaponType::k_pistol,
                   weapon::WeaponType::k_disc_launcher_s,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none};
    ego.current_slot = 0;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_next}), ego, KeymapSettings{}, 0);
    EXPECT_EQ(out.intents.select_slot, 1);

    // Release the key so the next press is a fresh rising edge, not the same
    // held level.
    mapAt(mapper, ActionLevels{}, ego, KeymapSettings{}, 5);

    // Cycling next from the last occupied slot wraps back to slot 0, skipping
    // the two empty slots -- a real cycle, not a same-slot no-op.
    ego.current_slot = 2;
    PlayerInputState const wrapped =
        mapAt(mapper, with({InputAction::k_weapon_next}), ego, KeymapSettings{}, 10);
    EXPECT_EQ(wrapped.intents.select_slot, 0);
}

TEST(KeyMapperWeaponsTest, WeaponPrevWrapsBackwardSkippingEmptySlots) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();
    ego.weapons = {weapon::WeaponType::k_sword,
                   weapon::WeaponType::k_pistol,
                   weapon::WeaponType::k_disc_launcher_s,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none,
                   weapon::WeaponType::k_none};
    ego.current_slot = 0;

    // Cycling prev from the first occupied slot wraps backward past the two
    // empty slots to the last occupied one (slot 2), not to slot 4 (empty)
    // and not a same-slot no-op.
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_prev}), ego, KeymapSettings{}, 0);
    EXPECT_EQ(out.intents.select_slot, 2);
}

TEST(KeyMapperWeaponsTest, WeaponLastRecallsWhatWasEquippedBeforeTheMostRecentChange) {
    KeyMapper mapper;
    EgoContext ego = defaultEgo();

    ego.current_slot = 0;  // establish a baseline frame
    mapAt(mapper, ActionLevels{}, ego, KeymapSettings{}, 0);

    ego.current_slot = 2;  // the ego actually switched
    mapAt(mapper, ActionLevels{}, ego, KeymapSettings{}, 10);

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_weapon_last}), ego, KeymapSettings{}, 20);

    EXPECT_EQ(out.intents.select_slot, 0);
}

// --------------------------------------------------------------------------
// Aim/view quantization.
// --------------------------------------------------------------------------

TEST(KeyMapperAimViewTest, AimTargetRoundsToTheNearestMillimetre) {
    KeyMapper mapper;
    PlayerInputState const out = mapper.map(ActionLevels{}, defaultEgo(), KeymapSettings{}, atMs(0),
                                            Vec3d{1234.4, -0.6, 7.0}, MouseLookAngles{});

    EXPECT_QUANTITY_EQ(1234 * mm, out.controls.aim_target->x);
    EXPECT_QUANTITY_EQ(-1 * mm, out.controls.aim_target->y);
    EXPECT_QUANTITY_EQ(7 * mm, out.controls.aim_target->z);
}

TEST(KeyMapperAimViewTest, ViewYawQuantizesAQuarterTurn) {
    KeyMapper mapper;
    PlayerInputState const out = mapper.map(ActionLevels{}, defaultEgo(), KeymapSettings{}, atMs(0),
                                            Vec3d{}, MouseLookAngles{k_pi / 2.0, 0.0});
    EXPECT_EQ(out.controls.view_yaw, 16384);
}

TEST(KeyMapperAimViewTest, ViewPitchClampsAtAQuarterTurnBothWays) {
    KeyMapper mapper;
    PlayerInputState const up = mapper.map(ActionLevels{}, defaultEgo(), KeymapSettings{}, atMs(0),
                                           Vec3d{}, MouseLookAngles{0.0, k_pi});
    EXPECT_EQ(up.controls.view_pitch, 16384);

    KeyMapper mapper2;
    PlayerInputState const down = mapper2.map(ActionLevels{}, defaultEgo(), KeymapSettings{},
                                              atMs(0), Vec3d{}, MouseLookAngles{0.0, -k_pi});
    EXPECT_EQ(down.controls.view_pitch, -16384);
}

// --------------------------------------------------------------------------
// Determinism: two fresh mappers fed the same sequence agree, field by field.
// --------------------------------------------------------------------------

bool commandsEqual(PlayerInputState const& a, PlayerInputState const& b) {
    return toNanos(a.controls.tick) == toNanos(b.controls.tick) &&
           a.controls.move_left == b.controls.move_left &&
           a.controls.move_right == b.controls.move_right &&
           a.controls.move_forward == b.controls.move_forward &&
           a.controls.move_back == b.controls.move_back &&
           a.controls.jet_held == b.controls.jet_held &&
           a.controls.thrust_z == b.controls.thrust_z &&
           a.intents.jump_pressed == b.intents.jump_pressed &&
           a.controls.ski_held == b.controls.ski_held &&
           a.controls.attach_held == b.controls.attach_held &&
           a.intents.dash_pressed == b.intents.dash_pressed &&
           toMillimeters(a.controls.aim_target->x) == toMillimeters(b.controls.aim_target->x) &&
           toMillimeters(a.controls.aim_target->y) == toMillimeters(b.controls.aim_target->y) &&
           toMillimeters(a.controls.aim_target->z) == toMillimeters(b.controls.aim_target->z) &&
           a.controls.fire_held == b.controls.fire_held &&
           a.intents.fire_pressed == b.intents.fire_pressed &&
           a.intents.select_slot == b.intents.select_slot &&
           a.controls.view_yaw == b.controls.view_yaw &&
           a.controls.view_pitch == b.controls.view_pitch;
}

TEST(KeyMapperDeterminismTest, TheSameSequenceOnTwoFreshMappersProducesIdenticalOutputs) {
    KeyMapper mapper_a;
    KeyMapper mapper_b;

    struct Frame {
        ActionLevels levels;
        EgoContext ego;
        std::int64_t ms;
    };
    EgoContext grounded_ego = defaultEgo();
    EgoContext airborne_ego;
    airborne_ego.has_body = true;
    airborne_ego.grounded = false;

    std::vector<Frame> const frames = {
        {with({InputAction::k_up_jump}), grounded_ego, 0},
        {with({InputAction::k_jet}), airborne_ego, 16},
        {ActionLevels{}, airborne_ego, 32},
        {with({InputAction::k_jet, InputAction::k_move_right}), airborne_ego, 200},
        {with({InputAction::k_ski_down, InputAction::k_attach}), grounded_ego, 216},
        {with({InputAction::k_weapon_slot_1}), grounded_ego, 232},
    };

    std::vector<PlayerInputState> outputs_a;
    std::vector<PlayerInputState> outputs_b;
    for (Frame const& f : frames) {
        outputs_a.push_back(mapper_a.map(f.levels, f.ego, KeymapSettings{}, atMs(f.ms), Vec3d{},
                                         MouseLookAngles{}));
        outputs_b.push_back(mapper_b.map(f.levels, f.ego, KeymapSettings{}, atMs(f.ms), Vec3d{},
                                         MouseLookAngles{}));
    }

    ASSERT_EQ(outputs_a.size(), outputs_b.size());
    for (std::size_t i = 0; i < outputs_a.size(); ++i) {
        EXPECT_TRUE(commandsEqual(outputs_a[i], outputs_b[i])) << "frame " << i << " diverged";
    }
}

// --------------------------------------------------------------------------
// throw_held is levels[k_throw] passed straight through,
// with no edge of its own -- the sim's arm charge (PlayerState, see
// physics_world.hpp's stepArm) is the edge detector.
// --------------------------------------------------------------------------

TEST(KeyMapperThrowTest, ThrowHeldTracksTheLevelDirectlyWithNoEdgeGating) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_throw});
    ActionLevels const released{};

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.throw_held);
    // Still held next frame -- unlike fire_pressed/jump_pressed, this stays
    // true every frame the key is down (no rising-edge gate).
    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.throw_held);
    EXPECT_FALSE(mapAt(mapper, released, defaultEgo(), KeymapSettings{}, 20).intents.throw_held);
}

// The keymap header's own \detail is explicit: "this is unaffected by
// reset() -- a still-held throw key reads throw_held == true on the very
// next map() after a reset()", unlike every edge-detected command (jump,
// fire, dash), which reset() does suppress until release+repress.
TEST(KeyMapperThrowTest, ResetDoesNotSuppressAStillHeldThrowKey) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_throw});
    ASSERT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.throw_held);

    mapper.reset();

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.throw_held);
}

// --------------------------------------------------------------------------
// k_reload's rising edge -- reload_pressed is edge-detected the same way melee_
// attack/jump/fire are, independent of every other action.
// --------------------------------------------------------------------------

TEST(KeyMapperReloadTest, ReloadHeldThreeFramesPressesOnlyOnTheFirst) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_reload});

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.reload_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.reload_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 20).intents.reload_pressed);
}

TEST(KeyMapperReloadTest, ReleasingThenPressingReloadFiresAgain) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_reload});
    ActionLevels const released{};

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.reload_pressed);
    EXPECT_FALSE(
        mapAt(mapper, released, defaultEgo(), KeymapSettings{}, 10).intents.reload_pressed);
    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 20).intents.reload_pressed);
}

TEST(KeyMapperReloadTest, ResetSuppressesAFreshEdgeUntilReleasedAndRepressed) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_reload});

    ASSERT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.reload_pressed);
    mapper.reset();
    // Still held across reset(): no fresh edge yet.
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.reload_pressed);
    // Released, then pressed again: a genuine fresh edge.
    EXPECT_FALSE(
        mapAt(mapper, ActionLevels{}, defaultEgo(), KeymapSettings{}, 20).intents.reload_pressed);
    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 30).intents.reload_pressed);
}

// --------------------------------------------------------------------------
// The k_fov_* actions are VIEW commands (consumed by
// shell/fov_input.hpp), never read by KeyMapper::map -- the enum's own \detail.
// --------------------------------------------------------------------------

TEST(KeyMapperFovActionsTest, EveryFovLevelHeldProducesTheIdenticalOutputAsNoneHeld) {
    ActionLevels const all_fov_levels =
        with({InputAction::k_fov_hold_in, InputAction::k_fov_hold_out, InputAction::k_fov_step_in,
              InputAction::k_fov_step_out, InputAction::k_fov_set_min, InputAction::k_fov_set_max,
              InputAction::k_fov_reset});

    KeyMapper mapper_with_fov;
    KeyMapper mapper_without_fov;
    PlayerInputState const with_fov =
        mapAt(mapper_with_fov, all_fov_levels, defaultEgo(), KeymapSettings{}, 0);
    PlayerInputState const without_fov =
        mapAt(mapper_without_fov, ActionLevels{}, defaultEgo(), KeymapSettings{}, 0);

    EXPECT_TRUE(commandsEqual(with_fov, without_fov));
}

// --------------------------------------------------------------------------
// attach_with_ski: the ski key engages attach only together with a held forward.
// --------------------------------------------------------------------------

bool defaultAttachHeld(std::initializer_list<InputAction> actions,
                       KeymapSettings const& settings = KeymapSettings{}) {
    KeyMapper mapper;
    return mapAt(mapper, with(actions), defaultEgo(), settings, 0).controls.attach_held;
}

TEST(KeyMapperSkiForwardAttachTest, SkiAloneDoesNotAttach) {
    EXPECT_FALSE(defaultAttachHeld({InputAction::k_ski}));
    EXPECT_FALSE(defaultAttachHeld({InputAction::k_ski_down}));
}

TEST(KeyMapperSkiForwardAttachTest, SkiWithForwardAttaches) {
    EXPECT_TRUE(defaultAttachHeld({InputAction::k_ski, InputAction::k_move_forward}));
    EXPECT_TRUE(defaultAttachHeld({InputAction::k_ski_down, InputAction::k_move_forward}));
}

TEST(KeyMapperSkiForwardAttachTest, SkiWithForwardAndBackStillAttaches) {
    EXPECT_TRUE(defaultAttachHeld(
        {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_back}));
}

TEST(KeyMapperSkiForwardAttachTest, ForwardAloneDoesNotAttachByDefault) {
    EXPECT_FALSE(defaultAttachHeld({InputAction::k_move_forward}));
}

TEST(KeyMapperSkiForwardAttachTest, WithoutAttachWithSkiSkiAndForwardDoNotAttach) {
    KeymapSettings settings;
    settings.attach_with_ski = false;
    EXPECT_FALSE(defaultAttachHeld({InputAction::k_ski, InputAction::k_move_forward}, settings));
}

TEST(KeyMapperSkiForwardAttachTest, ToggleTogglesOnForwardPressedWhileSkiIsHeld) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_toggle);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    std::initializer_list<InputAction> const ski_fwd = {InputAction::k_ski,
                                                        InputAction::k_move_forward};
    EgoContext const ego = egoBeside(k_plus_x_normal);
    EXPECT_FALSE(attachHeldAt(mapper, ski, ego, 0.0, 0, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, ego, 0.0, 10, settings));
    EXPECT_TRUE(attachHeldAt(mapper, ski_fwd, ego, 0.0, 20, settings)) << "the rising edge";
    EXPECT_TRUE(attachHeldAt(mapper, ski, ego, 0.0, 30, settings)) << "latched";
    EXPECT_TRUE(attachHeldAt(mapper, {}, ego, 0.0, 40, settings)) << "latched";
    EXPECT_FALSE(attachHeldAt(mapper, ski_fwd, ego, 0.0, 50, settings)) << "toggled off";
    EXPECT_FALSE(attachHeldAt(mapper, ski_fwd, ego, 0.0, 60, settings));
}

TEST(KeyMapperSkiForwardAttachTest, HoldReleasingForwardWhileAttachedReArmsOnTheNextForwardPress) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    std::initializer_list<InputAction> const ski_fwd = {InputAction::k_ski,
                                                        InputAction::k_move_forward};
    ASSERT_TRUE(attachHeldAt(mapper, ski_fwd, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(attachHeldAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings))
        << "the lost lock";
    EXPECT_TRUE(attachHeldAt(mapper, ski_fwd, egoBeside(k_plus_x_normal), 0.0, 30, settings))
        << "forward pressed again lifts the block and engages";
}

// --------------------------------------------------------------------------
// Melee deploy toggle: KeymapSettings::melee_deploy_toggle and the KeyMapper
// rule for hold-to-deploy melee weapons (buckler, speed lance).
// --------------------------------------------------------------------------

using weapon::WeaponType;

EgoContext meleeEgo(WeaponType melee, bool deployed) {
    EgoContext ego = defaultEgo();
    ego.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = melee;
    ego.melee_deployed = deployed;
    return ego;
}

KeymapSettings toggleSettings(bool on) {
    KeymapSettings settings;
    settings.melee_deploy_toggle = on;
    return settings;
}

// Drives one KeyMapper frame by frame with a non-decreasing clock.
class MeleeDriver {
   public:
    MeleeDriver(WeaponType melee, bool toggle)
        : m_melee(melee), m_settings(toggleSettings(toggle)) {}

    PlayerInputState step(bool key, bool deployed) {
        ActionLevels const levels = key ? with({InputAction::k_melee_attack}) : ActionLevels{};
        PlayerInputState out =
            mapAt(m_mapper, levels, meleeEgo(m_melee, deployed), m_settings, m_ms);
        m_ms += 10;
        return out;
    }

    void setMelee(WeaponType melee) { m_melee = melee; }
    KeyMapper& mapper() { return m_mapper; }

   private:
    KeyMapper m_mapper;
    WeaponType m_melee;
    KeymapSettings m_settings;
    std::int64_t m_ms = 0;
};

constexpr WeaponType k_deploy_weapons[] = {WeaponType::k_buckler, WeaponType::k_speed_lance};
constexpr WeaponType k_swung_weapons[] = {WeaponType::k_sword, WeaponType::k_shock_baton};
constexpr WeaponType k_all_melee[] = {WeaponType::k_sword, WeaponType::k_shock_baton,
                                      WeaponType::k_buckler, WeaponType::k_speed_lance};

// Hold behaviour: held is the level, pressed the rising edge, whatever the view's deployed says.
void expectHoldBehaviour(WeaponType melee, bool toggle) {
    MeleeDriver d(melee, toggle);
    struct Frame {
        bool key;
        bool deployed;
        bool held;
        bool pressed;
    };
    Frame const frames[] = {{false, false, false, false}, {true, false, true, true},
                            {true, true, true, false},    {false, true, false, false},
                            {true, true, true, true},     {false, false, false, false}};
    int i = 0;
    for (Frame const& f : frames) {
        PlayerInputState const out = d.step(f.key, f.deployed);
        EXPECT_EQ(out.controls.melee_held, f.held) << static_cast<int>(melee) << " frame " << i;
        EXPECT_EQ(out.intents.melee_pressed, f.pressed)
            << static_cast<int>(melee) << " frame " << i;
        ++i;
    }
}

TEST(KeyMapperMeleeToggleTest, SettingOffEveryMeleeWeaponHolds) {
    for (WeaponType w : k_all_melee) expectHoldBehaviour(w, false);
}

TEST(KeyMapperMeleeToggleTest, SettingOnSwungWeaponsStillHold) {
    for (WeaponType w : k_swung_weapons) expectHoldBehaviour(w, true);
}

TEST(KeyMapperMeleeToggleTest, PressRaisesAndTheLatchStaysUpAfterRelease) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        PlayerInputState out = d.step(true, false);
        EXPECT_TRUE(out.controls.melee_held);
        EXPECT_TRUE(out.intents.melee_pressed);
        out = d.step(false, false);
        EXPECT_TRUE(out.controls.melee_held) << "released before the view shows the raise";
        EXPECT_FALSE(out.intents.melee_pressed);
        for (int i = 0; i < 4; ++i) {
            out = d.step(false, true);
            EXPECT_TRUE(out.controls.melee_held) << static_cast<int>(w) << " " << i;
            EXPECT_FALSE(out.intents.melee_pressed);
        }
    }
}

TEST(KeyMapperMeleeToggleTest, PressWhileDeployedLowersWithoutPressed) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        (void)d.step(true, false);
        (void)d.step(false, true);
        PlayerInputState out = d.step(true, true);
        EXPECT_FALSE(out.controls.melee_held) << static_cast<int>(w);
        EXPECT_FALSE(out.intents.melee_pressed);
        out = d.step(true, true);
        EXPECT_FALSE(out.controls.melee_held) << "held key: no second toggle";
        EXPECT_FALSE(out.intents.melee_pressed);
        out = d.step(false, false);
        EXPECT_FALSE(out.controls.melee_held);
    }
}

TEST(KeyMapperMeleeToggleTest, SimDropClearsTheLatchAndTheNextPressRaises) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        (void)d.step(true, false);
        ASSERT_TRUE(d.step(false, true).controls.melee_held);
        PlayerInputState out = d.step(false, false);
        EXPECT_FALSE(out.controls.melee_held) << static_cast<int>(w);
        EXPECT_FALSE(out.intents.melee_pressed);
        out = d.step(true, false);
        EXPECT_TRUE(out.controls.melee_held);
        EXPECT_TRUE(out.intents.melee_pressed);
    }
}

TEST(KeyMapperMeleeToggleTest, RefusedRaiseKeepsTheLatchAndTheNextPressRaisesAgain) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        ASSERT_TRUE(d.step(true, false).intents.melee_pressed);
        for (int i = 0; i < 4; ++i) {
            EXPECT_TRUE(d.step(false, false).controls.melee_held)
                << static_cast<int>(w) << " " << i;
        }
        PlayerInputState const out = d.step(true, false);
        EXPECT_TRUE(out.controls.melee_held);
        EXPECT_TRUE(out.intents.melee_pressed) << "another raising press";
    }
}

TEST(KeyMapperMeleeToggleTest, DropAndPressOnTheSameFrameIsARaisingPress) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        (void)d.step(true, false);
        ASSERT_TRUE(d.step(false, true).controls.melee_held);
        PlayerInputState const out = d.step(true, false);
        EXPECT_TRUE(out.controls.melee_held) << static_cast<int>(w);
        EXPECT_TRUE(out.intents.melee_pressed);
    }
}

TEST(KeyMapperMeleeToggleTest, KeyHeldAcrossFramesTogglesOnce) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        ASSERT_TRUE(d.step(true, false).intents.melee_pressed);
        for (int i = 0; i < 5; ++i) {
            PlayerInputState const out = d.step(true, i > 0);
            EXPECT_TRUE(out.controls.melee_held) << static_cast<int>(w) << " " << i;
            EXPECT_FALSE(out.intents.melee_pressed);
        }
    }
}

TEST(KeyMapperMeleeToggleTest, ResetClearsTheLatchAndAHeldKeyNeedsANewPress) {
    for (WeaponType w : k_deploy_weapons) {
        MeleeDriver d(w, true);
        ASSERT_TRUE(d.step(true, false).controls.melee_held);
        d.mapper().reset();
        PlayerInputState out = d.step(true, false);
        EXPECT_FALSE(out.controls.melee_held) << static_cast<int>(w);
        EXPECT_FALSE(out.intents.melee_pressed) << "a still-held key is no edge";
        out = d.step(false, false);
        EXPECT_FALSE(out.controls.melee_held);
        out = d.step(true, false);
        EXPECT_TRUE(out.controls.melee_held);
        EXPECT_TRUE(out.intents.melee_pressed);
    }
}

TEST(KeyMapperMeleeToggleTest, SwitchingToASwungWeaponWhileLatchedHoldsAndClearsTheLatch) {
    MeleeDriver d(WeaponType::k_buckler, true);
    (void)d.step(true, false);
    ASSERT_TRUE(d.step(false, true).controls.melee_held);
    d.setMelee(WeaponType::k_sword);
    EXPECT_FALSE(d.step(false, false).controls.melee_held) << "hold behaviour: key up";
    PlayerInputState out = d.step(true, false);
    EXPECT_TRUE(out.controls.melee_held);
    EXPECT_TRUE(out.intents.melee_pressed);
    (void)d.step(false, false);
    d.setMelee(WeaponType::k_buckler);
    for (int i = 0; i < 3; ++i) {
        EXPECT_FALSE(d.step(false, false).controls.melee_held) << "latch cleared " << i;
    }
    out = d.step(true, false);
    EXPECT_TRUE(out.controls.melee_held);
    EXPECT_TRUE(out.intents.melee_pressed);
}

TEST(KeyMapperMeleeToggleTest, FireIsIdenticalWithToggleOnAndOff) {
    for (WeaponType w : k_all_melee) {
        KeyMapper on;
        KeyMapper off;
        bool const fire_levels[] = {false, true, true, false, true, false};
        bool const melee_levels[] = {true, false, true, true, false, true};
        std::int64_t ms = 0;
        for (std::size_t i = 0; i < 6; ++i) {
            ActionLevels levels{};
            levels[static_cast<std::size_t>(InputAction::k_fire)] = fire_levels[i];
            levels[static_cast<std::size_t>(InputAction::k_melee_attack)] = melee_levels[i];
            EgoContext const ego = meleeEgo(w, i % 2 == 1);
            PlayerInputState const a = mapAt(on, levels, ego, toggleSettings(true), ms);
            PlayerInputState const b = mapAt(off, levels, ego, toggleSettings(false), ms);
            EXPECT_EQ(a.controls.fire_held, b.controls.fire_held)
                << static_cast<int>(w) << " " << i;
            EXPECT_EQ(a.intents.fire_pressed, b.intents.fire_pressed)
                << static_cast<int>(w) << " " << i;
            ms += 10;
        }
    }
}

// --------------------------------------------------------------------------
// compositeJumpAgainstSlope: a jump off the ski surface against an uphill travel.
// --------------------------------------------------------------------------

// The outward unit normal of a plane of slope `s` falling along -x (so uphill is +x).
Vec3d slopeNormal(double s) {
    double const len = std::sqrt(s * s + 1.0);
    return Vec3d{-s / len, 0.0, 1.0 / len};
}

// The slope whose fall-line steepness `s / sqrt(1 + s^2)` is `steepness`.
double slopeForSteepness(double steepness) {
    return steepness / std::sqrt(1.0 - steepness * steepness);
}

// A skiing ego with a body on a slope `s`, travelling at `speed_mm_s` in the horizontal direction
// `deg_from_up` degrees from straight up the slope (+x).
EgoContext skiingEgo(double s, double speed_mm_s, double deg_from_up = 0.0, double vz = 0.0) {
    EgoContext ego = defaultEgo();
    ego.ski_normal = slopeNormal(s);
    double const a = deg_from_up * k_pi / 180.0;
    ego.velocity_mm_s = Vec3d{speed_mm_s * std::cos(a), speed_mm_s * std::sin(a), vz};
    return ego;
}

TEST(CompositeJumpAgainstSlopeTest, TravelStraightUpASteepSlopeIsAgainst) {
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0)));
}

TEST(CompositeJumpAgainstSlopeTest, NoBodyIsNeverAgainst) {
    EgoContext ego = skiingEgo(0.4, 10000.0);
    ego.has_body = false;
    EXPECT_FALSE(compositeJumpAgainstSlope(ego));
}

TEST(CompositeJumpAgainstSlopeTest, AttachedIsNeverAgainst) {
    EgoContext ego = skiingEgo(0.4, 10000.0);
    ego.attached = true;
    EXPECT_FALSE(compositeJumpAgainstSlope(ego));
}

TEST(CompositeJumpAgainstSlopeTest, NotSkiingZeroNormalIsNeverAgainst) {
    EgoContext ego = skiingEgo(0.4, 10000.0);
    ego.ski_normal = Vec3d{};
    EXPECT_FALSE(compositeJumpAgainstSlope(ego));
}

TEST(CompositeJumpAgainstSlopeTest, FlatSkiNormalIsNeverAgainst) {
    EgoContext ego = skiingEgo(0.4, 10000.0);
    ego.ski_normal = Vec3d{0.0, 0.0, 1.0};
    EXPECT_FALSE(compositeJumpAgainstSlope(ego));
}

TEST(CompositeJumpAgainstSlopeTest, SpeedFloorIsInclusive) {
    double const floor = k_composite_jump_min_speed_mm_s;
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.4, 0.0)));
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.4, floor - 1.0)));
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, floor)));
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, floor + 1.0)));
}

TEST(CompositeJumpAgainstSlopeTest, DownhillAndAcrossTheFallLineAreNeverAgainst) {
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.7, 10000.0, 180.0)));
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.7, 10000.0, 90.0)));
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.7, 10000.0, -90.0)));
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.7, 10000.0, 135.0)));
}

TEST(CompositeJumpAgainstSlopeTest, DiagonalUphillTravelIsAgainst) {
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, 45.0)));
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, -45.0)));
}

TEST(CompositeJumpAgainstSlopeTest, SteepnessBoundaryStraightUpTheSlope) {
    double const t = k_composite_jump_uphill_min;
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(slopeForSteepness(t - 0.0001), 10000.0)));
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(slopeForSteepness(t + 0.0001), 10000.0)));
}

// On slope 0.4 the fall-line steepness is about 0.371; at 60 degrees off straight up its
// along-travel part is half that (above the threshold), at 75 degrees about a quarter (below).
TEST(CompositeJumpAgainstSlopeTest, TravelAngleScalesTheSteepnessByItsCosine) {
    EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, 60.0)));
    EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, 75.0)));
}

TEST(CompositeJumpAgainstSlopeTest, VerticalVelocityDoesNotMatter) {
    for (double const vz : {-20000.0, -1000.0, 0.0, 1000.0, 20000.0}) {
        EXPECT_TRUE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, 0.0, vz))) << vz;
        EXPECT_FALSE(compositeJumpAgainstSlope(skiingEgo(0.4, 10000.0, 180.0, vz))) << vz;
        EXPECT_FALSE(compositeJumpAgainstSlope(
            skiingEgo(0.4, k_composite_jump_min_speed_mm_s - 1.0, 0.0, vz)))
            << vz;
    }
}

TEST(CompositeJumpAgainstSlopeTest, GroundedIsNotRead) {
    EgoContext ego = skiingEgo(0.4, 10000.0);
    ego.grounded = false;
    EXPECT_TRUE(compositeJumpAgainstSlope(ego));
}

// --------------------------------------------------------------------------
// k_up_jump_jet under the slope gate and the jump cooldown.
// --------------------------------------------------------------------------

constexpr NanosecondI64 k_tick_ns = k_physics_tick_ns * ns;
constexpr NanosecondI64 k_one_ns = std::int64_t{1} * ns;

void expectJetUp(PlayerInputState const& out, std::int8_t thrust_z = 1) {
    EXPECT_TRUE(out.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, thrust_z);
    EXPECT_FALSE(out.intents.jump_pressed);
}

void expectJumpNoJet(PlayerInputState const& out) {
    EXPECT_TRUE(out.intents.jump_pressed);
    EXPECT_FALSE(out.controls.jet_held);
}

TEST(KeyMapperUpJumpJetCooldownTest, ClosedCooldownJetsUpOpenCooldownJumps) {
    EgoContext ego = defaultEgo();
    ego.jump_cooldown_remaining = k_tick_ns + k_one_ns;
    {
        KeyMapper mapper;
        expectJetUp(mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0));
    }
    ego.jump_cooldown_remaining = k_tick_ns;
    {
        KeyMapper mapper;
        expectJumpNoJet(
            mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0));
    }
}

TEST(KeyMapperUpJumpJetCooldownTest, HeldKeyJumpsOnTheFrameTheCooldownOpensWithoutADash) {
    KeyMapper mapper;
    KeymapSettings const settings;
    ActionLevels const held = with({InputAction::k_up_jump_jet});
    EgoContext ego = defaultEgo();
    ego.jump_cooldown_remaining = k_jump_min_interval;
    expectJetUp(mapAt(mapper, held, ego, settings, 0));
    ego.jump_cooldown_remaining = k_tick_ns + k_one_ns;
    expectJetUp(mapAt(mapper, held, ego, settings, 16));
    ego.jump_cooldown_remaining = 0 * ns;
    PlayerInputState const opening = mapAt(mapper, held, ego, settings, 33);
    EXPECT_TRUE(opening.intents.jump_pressed);
    EXPECT_FALSE(opening.intents.dash_pressed);
}

TEST(KeyMapperUpJumpJetCooldownTest, AttachedClosedCooldownJetsLevelOpenCooldownJumps) {
    EgoContext ego = defaultEgo();
    ego.grounded = false;
    ego.attached = true;
    ego.jump_cooldown_remaining = k_tick_ns + k_one_ns;
    {
        KeyMapper mapper;
        expectJetUp(mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0), 0);
    }
    ego.jump_cooldown_remaining = 0 * ns;
    {
        KeyMapper mapper;
        EXPECT_TRUE(mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0)
                        .intents.jump_pressed);
    }
}

TEST(KeyMapperUpJumpJetCooldownTest, ElementalJumpsIgnoreTheCooldown) {
    EgoContext ego = defaultEgo();
    ego.jump_cooldown_remaining = k_jump_min_interval;
    for (InputAction const key : {InputAction::k_jump, InputAction::k_up_jump}) {
        KeyMapper mapper;
        EXPECT_TRUE(mapAt(mapper, with({key}), ego, KeymapSettings{}, 0).intents.jump_pressed)
            << static_cast<int>(key);
    }
}

TEST(KeyMapperUpJumpJetSlopeTest, AgainstTheSlopeJetsUpInsteadOfJumping) {
    KeyMapper mapper;
    EgoContext const ego = skiingEgo(0.4, 10000.0);
    ASSERT_TRUE(compositeJumpAgainstSlope(ego));
    expectJetUp(mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0));
}

TEST(KeyMapperUpJumpJetSlopeTest, EachUngatedClassJumpsWithoutJetting) {
    struct Case {
        char const* name;
        EgoContext ego;
    };
    EgoContext zero_normal = skiingEgo(0.4, 10000.0);
    zero_normal.ski_normal = Vec3d{};
    EgoContext flat = skiingEgo(0.4, 10000.0);
    flat.ski_normal = Vec3d{0.0, 0.0, 1.0};
    std::vector<Case> const cases = {
        {"zero normal", zero_normal},
        {"flat normal", flat},
        {"below speed floor", skiingEgo(0.4, k_composite_jump_min_speed_mm_s - 1.0)},
        {"downhill", skiingEgo(0.4, 10000.0, 180.0)},
        {"across", skiingEgo(0.4, 10000.0, 90.0)},
        {"gentle slope",
         skiingEgo(slopeForSteepness(k_composite_jump_uphill_min - 0.0001), 10000.0)},
    };
    for (Case const& c : cases) {
        ASSERT_FALSE(compositeJumpAgainstSlope(c.ego)) << c.name;
        KeyMapper mapper;
        PlayerInputState const out =
            mapAt(mapper, with({InputAction::k_up_jump_jet}), c.ego, KeymapSettings{}, 0);
        EXPECT_TRUE(out.intents.jump_pressed) << c.name;
        EXPECT_FALSE(out.controls.jet_held) << c.name;
    }
}

TEST(KeyMapperUpJumpJetSlopeTest, AttachedIsNeverSlopeGated) {
    for (bool const grounded : {false, true}) {
        KeyMapper mapper;
        EgoContext ego = skiingEgo(0.4, 10000.0);
        ego.grounded = grounded;
        ego.attached = true;
        EXPECT_TRUE(mapAt(mapper, with({InputAction::k_up_jump_jet}), ego, KeymapSettings{}, 0)
                        .intents.jump_pressed)
            << grounded;
    }
}

TEST(KeyMapperUpJumpJetSlopeTest, ElementalJumpsIgnoreTheSlopeGate) {
    EgoContext const ego = skiingEgo(0.4, 10000.0);
    ASSERT_TRUE(compositeJumpAgainstSlope(ego));
    for (InputAction const key : {InputAction::k_jump, InputAction::k_up_jump}) {
        KeyMapper mapper;
        EXPECT_TRUE(mapAt(mapper, with({key}), ego, KeymapSettings{}, 0).intents.jump_pressed)
            << static_cast<int>(key);
    }
}

// --------------------------------------------------------------------------
// Dash taps need a rise of the jet key itself.
// --------------------------------------------------------------------------

EgoContext airborneEgo() {
    EgoContext ego = defaultEgo();
    ego.grounded = false;
    return ego;
}

std::int64_t windowMs(KeymapSettings const& settings) {
    return settings.dash_double_tap_window.numerical_value_in(ns) / 1'000'000;
}

// (a): held up_jump_jet, airborne (a tap), lands for two frames (a jump, jet off) and takes off
// again within the window: the jet coming back on under the held key is no tap.
// The last frame is at 60 ms.
void heldAcrossALanding(KeyMapper& mapper, KeymapSettings const& settings) {
    ActionLevels const held = with({InputAction::k_up_jump_jet});
    PlayerInputState const first = mapAt(mapper, held, airborneEgo(), settings, 0);
    EXPECT_TRUE(first.controls.jet_held);
    EXPECT_FALSE(first.intents.dash_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), settings, 20).controls.jet_held);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), settings, 40).controls.jet_held);
    PlayerInputState const again = mapAt(mapper, held, airborneEgo(), settings, 60);
    EXPECT_TRUE(again.controls.jet_held);
    EXPECT_FALSE(again.intents.dash_pressed);
}

TEST(KeyMapperDashTapTest, HeldUpJumpJetAcrossALandingDoesNotDash) {
    KeyMapper mapper;
    KeymapSettings const settings;
    ASSERT_GT(windowMs(settings), 100);
    heldAcrossALanding(mapper, settings);
}

TEST(KeyMapperDashTapTest, ARealSecondPressAfterALandingDashesAgainstTheFirstKeyRise) {
    KeyMapper mapper;
    KeymapSettings const settings;
    ASSERT_GT(windowMs(settings), 100);
    heldAcrossALanding(mapper, settings);
    mapAt(mapper, ActionLevels{}, airborneEgo(), settings, 80);
    EXPECT_TRUE(mapAt(mapper, with({InputAction::k_up_jump_jet}), airborneEgo(), settings, 100)
                    .intents.dash_pressed);
}

TEST(KeyMapperDashTapTest, ResetForgetsThePreviousTap) {
    KeyMapper mapper;
    KeymapSettings const settings;
    ASSERT_GT(windowMs(settings), 100);
    heldAcrossALanding(mapper, settings);
    mapper.reset();
    mapAt(mapper, ActionLevels{}, airborneEgo(), settings, 80);
    EXPECT_FALSE(mapAt(mapper, with({InputAction::k_up_jump_jet}), airborneEgo(), settings, 100)
                     .intents.dash_pressed);
}

TEST(KeyMapperDashTapTest, TwoJetPressesDashInsideTheDefaultWindowOnly) {
    KeymapSettings const settings;
    std::int64_t const w = windowMs(settings);
    ActionLevels const pressed = with({InputAction::k_jet});
    {
        KeyMapper mapper;
        mapAt(mapper, pressed, defaultEgo(), settings, 0);
        mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
        EXPECT_TRUE(mapAt(mapper, pressed, defaultEgo(), settings, w * 2 / 3).intents.dash_pressed);
    }
    {
        KeyMapper mapper;
        mapAt(mapper, pressed, defaultEgo(), settings, 0);
        mapAt(mapper, ActionLevels{}, defaultEgo(), settings, 10);
        EXPECT_FALSE(
            mapAt(mapper, pressed, defaultEgo(), settings, w * 4 / 3).intents.dash_pressed);
    }
}

TEST(KeyMapperDashTapTest, APressThatResolvesToAJumpIsNoTap) {
    KeyMapper mapper;
    KeymapSettings const settings;
    ASSERT_GT(windowMs(settings), 100);
    ActionLevels const pressed = with({InputAction::k_up_jump_jet});
    PlayerInputState const jump = mapAt(mapper, pressed, defaultEgo(), settings, 0);
    ASSERT_TRUE(jump.intents.jump_pressed);
    ASSERT_FALSE(jump.controls.jet_held);
    mapAt(mapper, ActionLevels{}, airborneEgo(), settings, 20);
    PlayerInputState const jet = mapAt(mapper, pressed, airborneEgo(), settings, 100);
    EXPECT_TRUE(jet.controls.jet_held);
    EXPECT_FALSE(jet.intents.dash_pressed);
}

}  // namespace
}  // namespace unbound
