#include "src/unbound/input/keymap.hpp"

#include <gtest/gtest.h>

#include <numbers>
#include <optional>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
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
TEST(KeyMapperCompositesTest, SkiDownAloneSkisAttachesAndThrustsDownward) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_ski_down}), defaultEgo(), settings, 0);

    EXPECT_TRUE(out.controls.ski_held);
    EXPECT_TRUE(out.controls.attach_held);  // attach_with_ski is on by default in hold mode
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

TEST(KeyMapperAttachEngageTest, SkiWithAttachWithSkiDisabledSkisWithoutAttaching) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_ski = false;

    PlayerInputState const out =
        mapAt(mapper, with({InputAction::k_ski}), defaultEgo(), settings, 0);

    EXPECT_TRUE(out.controls.ski_held);
    EXPECT_FALSE(out.controls.attach_held);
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

// --------------------------------------------------------------------------
// attach_mode == k_side (the default): the side key toward the lock face latches.
// --------------------------------------------------------------------------

// View yaw 0 looks along +x: the right key's world direction is -y, the left key's +y. A wall on
// the left has its outward normal along -y, one on the right along +y.
Vec3d const k_left_wall_normal{0.0, -1.0, 0.0};
Vec3d const k_right_wall_normal{0.0, 1.0, 0.0};

EgoContext egoBeside(std::optional<Vec3d> normal) {
    EgoContext ego = defaultEgo();
    ego.grounded = false;
    ego.skiing = true;
    ego.facing_face_normal = normal;
    return ego;
}

bool sideAttach(KeyMapper& mapper, std::initializer_list<InputAction> actions,
                EgoContext const& ego, std::int64_t ms) {
    return mapAt(mapper, with(actions), ego, KeymapSettings{}, ms).controls.attach_held;
}

TEST(KeyMapperAttachSideTest, SideIsTheDefaultMode) {
    EXPECT_EQ(KeymapSettings{}.attach_mode, AttachMode::k_side);
}

TEST(KeyMapperAttachSideTest, TheLeftKeyLatchesAtALeftWallAndHoldsWhileSkiIsHeld) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 0));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski}, egoBeside(std::nullopt), 30));
}

TEST(KeyMapperAttachSideTest, TheRightKeyLatchesAtARightWall) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_right_wall_normal);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 0));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_right}, ego, 10));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
}

TEST(KeyMapperAttachSideTest, SkiDownIsAlsoTheSkiEngageLevel) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski_down}, ego, 0));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski_down, InputAction::k_move_left}, ego, 10));
}

TEST(KeyMapperAttachSideTest, TheKeyAwayFromTheFaceNeverLatches) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 0));
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_right}, ego, 10));
}

TEST(KeyMapperAttachSideTest, TheAwayKeyClearsTheLatch) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_right}, ego, 30));
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 40));
}

TEST(KeyMapperAttachSideTest, ReleasingSkiClearsTheLatch) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    EXPECT_FALSE(sideAttach(mapper, {}, ego, 20));
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 30));
}

TEST(KeyMapperAttachSideTest, LosingTheLockClearsTheLatch) {
    KeyMapper mapper;
    EgoContext ego = egoBeside(k_left_wall_normal);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    ego.attached = true;
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 30));
    ego.attached = false;
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 40));
}

TEST(KeyMapperAttachSideTest, ANotYetAttachedLatchIsNotClearedByAttachedStayingFalse) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);  // attached false throughout
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski}, ego, 30));
}

TEST(KeyMapperAttachSideTest, NoLockFaceNeverLatches) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(std::nullopt);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    sideAttach(mapper, {InputAction::k_ski}, ego, 20);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_right}, ego, 30));
    // A face with no horizontal part (a floor) is no face either.
    EgoContext const flat = egoBeside(Vec3d{0.0, 0.0, 1.0});
    sideAttach(mapper, {InputAction::k_ski}, flat, 40);
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, flat, 50));
}

TEST(KeyMapperAttachSideTest, AKeyLessThanSixtyDegreesTowardTheFaceLatchesAndOneBeyondDoesNot) {
    // Outward normal rotated `deg` away from the left wall's: the left key's cosine toward the
    // face is cos(deg).
    auto const rotated = [](double deg) {
        double const r = deg * k_pi / 180.0;
        return Vec3d{std::sin(r), -std::cos(r), 0.0};
    };
    ASSERT_DOUBLE_EQ(k_side_attach_min_cos, 0.5);  // the documented 60 degrees
    {
        KeyMapper mapper;
        EgoContext const ego = egoBeside(rotated(50.0));
        sideAttach(mapper, {InputAction::k_ski}, ego, 0);
        EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    }
    {
        KeyMapper mapper;
        EgoContext const ego = egoBeside(rotated(70.0));
        sideAttach(mapper, {InputAction::k_ski}, ego, 0);
        EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    }
}

TEST(KeyMapperAttachSideTest, TheSideKeyFollowsTheViewYaw) {
    // Looking along +y (yaw a quarter turn), the right key points +x: a wall at +x (normal -x)
    // is on the right.
    KeyMapper mapper;
    EgoContext const ego = egoBeside(Vec3d{-1.0, 0.0, 0.0});
    MouseLookAngles const view{k_pi / 2.0, 0.0};
    mapper.map(with({InputAction::k_ski}), ego, KeymapSettings{}, atMs(0), Vec3d{}, view);
    EXPECT_FALSE(mapper
                     .map(with({InputAction::k_ski, InputAction::k_move_left}), ego,
                          KeymapSettings{}, atMs(10), Vec3d{}, view)
                     .controls.attach_held);
    mapper.map(with({InputAction::k_ski}), ego, KeymapSettings{}, atMs(20), Vec3d{}, view);
    EXPECT_TRUE(mapper
                    .map(with({InputAction::k_ski, InputAction::k_move_right}), ego,
                         KeymapSettings{}, atMs(30), Vec3d{}, view)
                    .controls.attach_held);
}

TEST(KeyMapperAttachSideTest, NeedsSkiHeldAndAHeldTowardKey) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    // The toward key without ski does nothing.
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_move_left}, ego, 0));
    // Already held when ski comes on: the held level latches.
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    EXPECT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 20));
}

TEST(KeyMapperAttachSideTest, ClearingWinsOverSettingOnTheSameFrame) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    EXPECT_FALSE(sideAttach(
        mapper, {InputAction::k_ski, InputAction::k_move_left, InputAction::k_move_right}, ego,
        10));
}

TEST(KeyMapperAttachSideTest, TheAttachKeyAndSkiWithAttachDoNotEngageInSideMode) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_with_ski = true;
    settings.attach_with_direction = true;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    EXPECT_FALSE(
        mapAt(mapper, with({InputAction::k_attach}), ego, settings, 0).controls.attach_held);
    EXPECT_FALSE(mapAt(mapper, with({InputAction::k_ski}), ego, settings, 10).controls.attach_held);
    EXPECT_FALSE(
        mapAt(mapper, with({InputAction::k_ski_down, InputAction::k_attach}), ego, settings, 20)
            .controls.attach_held);
}

TEST(KeyMapperAttachSideTest, ResetClearsTheLatch) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_left_wall_normal);
    sideAttach(mapper, {InputAction::k_ski}, ego, 0);
    ASSERT_TRUE(sideAttach(mapper, {InputAction::k_ski, InputAction::k_move_left}, ego, 10));
    mapper.reset();
    EXPECT_FALSE(sideAttach(mapper, {InputAction::k_ski}, ego, 20));
}

// --------------------------------------------------------------------------
// k_side with forward, the held rule's boundaries, clears and the re-arm block. The face's outward
// normal is +x throughout; forward is (cos yaw, sin yaw), the left key (-sin yaw, cos yaw).
// --------------------------------------------------------------------------

Vec3d const k_plus_x_normal{1.0, 0.0, 0.0};
constexpr double k_along_yaw = k_pi / 2.0;  // forward along the face, left key into it
constexpr double k_tiny = 1e-9;

bool sideAt(KeyMapper& mapper, std::initializer_list<InputAction> actions, EgoContext const& ego,
            double yaw, std::int64_t ms, KeymapSettings const& settings = KeymapSettings{}) {
    return mapper.map(with(actions), ego, settings, atMs(ms), Vec3d{}, MouseLookAngles{yaw, 0.0})
        .controls.attach_held;
}

EgoContext attachedBeside(std::optional<Vec3d> normal) {
    EgoContext ego = egoBeside(normal);
    ego.attached = true;
    return ego;
}

TEST(KeyMapperAttachSideForwardTest, SkiAndForwardAlongTheFaceLatch) {
    KeyMapper mapper;
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(k_plus_x_normal), k_along_yaw, 0));
}

TEST(KeyMapperAttachSideForwardTest, SkiAndForwardAtTheFaceLatch) {
    KeyMapper mapper;
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(k_plus_x_normal), k_pi, 0));
}

TEST(KeyMapperAttachSideForwardTest, ForwardLeadingAwayFromTheFaceDoesNotLatch) {
    KeyMapper mapper;
    EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                        egoBeside(k_plus_x_normal), 0.0, 0));
}

TEST(KeyMapperAttachSideForwardTest, ForwardAtTheAwayCosineDoesNotLatchAndJustBelowDoes) {
    {
        KeyMapper mapper;
        EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                            egoBeside(k_plus_x_normal), std::acos(k_side_attach_min_cos + k_tiny),
                            0));
    }
    {
        KeyMapper mapper;
        EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                           egoBeside(k_plus_x_normal), std::acos(k_side_attach_min_cos - k_tiny),
                           0));
    }
}

TEST(KeyMapperAttachSideForwardTest, ForwardWithoutSkiDoesNotLatch) {
    KeyMapper mapper;
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_move_forward}, egoBeside(k_plus_x_normal), k_along_yaw, 0));
}

TEST(KeyMapperAttachSideForwardTest, ForwardWithNoFaceDoesNotLatch) {
    KeyMapper mapper;
    EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                        egoBeside(std::nullopt), k_along_yaw, 0));
}

TEST(KeyMapperAttachSideForwardTest, ForwardWithTheAwayKeyHeldDoesNotLatch) {
    KeyMapper mapper;
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_right},
               egoBeside(k_plus_x_normal), k_along_yaw, 0));
}

TEST(KeyMapperAttachSideForwardTest, TowardKeyAtTheCosineLatchesAndJustBelowDoesNot) {
    {
        KeyMapper mapper;
        EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_left},
                           egoBeside(k_plus_x_normal), std::asin(k_side_attach_min_cos + k_tiny),
                           0));
    }
    {
        KeyMapper mapper;
        EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_left},
                            egoBeside(k_plus_x_normal), std::asin(k_side_attach_min_cos - k_tiny),
                            0));
    }
}

TEST(KeyMapperAttachSideForwardTest, AwayKeyAtTheCosineBlocksForwardAndJustBelowDoesNot) {
    // Yaw past a quarter turn: forward leans into the face, the right key out of it by sin(yaw).
    {
        KeyMapper mapper;
        double const yaw = k_pi - std::asin(k_side_attach_min_cos + k_tiny);
        EXPECT_FALSE(sideAt(
            mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_right},
            egoBeside(k_plus_x_normal), yaw, 0));
    }
    {
        KeyMapper mapper;
        double const yaw = k_pi - std::asin(k_side_attach_min_cos - k_tiny);
        EXPECT_TRUE(sideAt(
            mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_right},
            egoBeside(k_plus_x_normal), yaw, 0));
    }
}

TEST(KeyMapperAttachSideForwardTest, KeysHeldBeforeTheFaceComesInReachLatchOnItsFirstFrame) {
    KeyMapper mapper;
    for (std::int64_t ms = 0; ms < 50; ms += 10) {
        EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                            egoBeside(std::nullopt), k_along_yaw, ms));
    }
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(k_plus_x_normal), k_along_yaw, 50));
}

TEST(KeyMapperAttachSideForwardTest, LosingTheLockWithTheKeysStillHeldClearsTheLatch) {
    KeyMapper mapper;
    std::initializer_list<InputAction> const keys = {InputAction::k_ski,
                                                     InputAction::k_move_forward};
    ASSERT_TRUE(sideAt(mapper, keys, egoBeside(k_plus_x_normal), k_along_yaw, 0));
    ASSERT_TRUE(sideAt(mapper, keys, attachedBeside(k_plus_x_normal), k_along_yaw, 10));
    EXPECT_FALSE(sideAt(mapper, keys, egoBeside(k_plus_x_normal), k_along_yaw, 20));
}

TEST(KeyMapperAttachSideForwardTest, AJumpWhileAttachedClearsTheLatchWithTheKeysStillHeld) {
    KeyMapper mapper;
    ASSERT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       attachedBeside(k_plus_x_normal), k_along_yaw, 0));
    EXPECT_FALSE(sideAt(mapper,
                        {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump},
                        attachedBeside(k_plus_x_normal), k_along_yaw, 10));
}

// Locks with ski + forward, jumps off with them held, and leaves the frame after the jump with the
// ego no longer attached and the same face in reach. Returns whether that frame was blocked.
bool jumpOffSide(KeyMapper& mapper) {
    std::initializer_list<InputAction> const keys = {InputAction::k_ski,
                                                     InputAction::k_move_forward};
    sideAt(mapper, keys, egoBeside(k_plus_x_normal), k_along_yaw, 0);
    sideAt(mapper, keys, attachedBeside(k_plus_x_normal), k_along_yaw, 10);
    sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_jump},
           attachedBeside(k_plus_x_normal), k_along_yaw, 20);
    return !sideAt(mapper, keys, egoBeside(k_plus_x_normal), k_along_yaw, 30);
}

TEST(KeyMapperAttachRearmTest, AfterAJumpOffHeldKeysStayBlockedAtTheSameFace) {
    KeyMapper mapper;
    ASSERT_TRUE(jumpOffSide(mapper));
    for (std::int64_t ms = 40; ms < 100; ms += 10) {
        EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                            egoBeside(k_plus_x_normal), k_along_yaw, ms));
    }
}

TEST(KeyMapperAttachRearmTest, AFrameWithNoFaceLiftsTheBlock) {
    KeyMapper mapper;
    ASSERT_TRUE(jumpOffSide(mapper));
    std::initializer_list<InputAction> const keys = {InputAction::k_ski,
                                                     InputAction::k_move_forward};
    EXPECT_FALSE(sideAt(mapper, keys, egoBeside(std::nullopt), k_along_yaw, 40));
    EXPECT_TRUE(sideAt(mapper, keys, egoBeside(k_plus_x_normal), k_along_yaw, 50));
}

TEST(KeyMapperAttachRearmTest, AnOpposedFaceLiftsTheBlock) {
    KeyMapper mapper;
    ASSERT_TRUE(jumpOffSide(mapper));
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(Vec3d{-1.0, 0.0, 0.0}), k_along_yaw, 40));
}

TEST(KeyMapperAttachRearmTest, ASkiRiseLiftsTheBlock) {
    KeyMapper mapper;
    ASSERT_TRUE(jumpOffSide(mapper));
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_move_forward}, egoBeside(k_plus_x_normal), k_along_yaw, 40));
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(k_plus_x_normal), k_along_yaw, 50));
}

TEST(KeyMapperAttachRearmTest, AForwardRiseLiftsTheBlock) {
    KeyMapper mapper;
    ASSERT_TRUE(jumpOffSide(mapper));
    EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski}, egoBeside(k_plus_x_normal), k_along_yaw, 40));
    EXPECT_TRUE(sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward},
                       egoBeside(k_plus_x_normal), k_along_yaw, 50));
}

TEST(KeyMapperAttachRearmTest, AnAwayKeyRiseBlocksUntilARise) {
    KeyMapper mapper;
    EgoContext const ego = egoBeside(k_plus_x_normal);
    ASSERT_TRUE(
        sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward}, ego, k_along_yaw, 0));
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward, InputAction::k_move_right},
               ego, k_along_yaw, 10));
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward}, ego, k_along_yaw, 20));
    EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski}, ego, k_along_yaw, 30));
    EXPECT_TRUE(
        sideAt(mapper, {InputAction::k_ski, InputAction::k_move_forward}, ego, k_along_yaw, 40));
}

TEST(KeyMapperAttachRearmTest, ResetClearsTheBlock) {
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    ASSERT_TRUE(sideAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_jump},
                        attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    ASSERT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    mapper.reset();
    EXPECT_TRUE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 30, settings));
}

// --------------------------------------------------------------------------
// The re-arm block in k_hold and k_toggle (engage by ski).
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
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    ASSERT_TRUE(sideAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    EXPECT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_jump},
                        attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    EXPECT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 30, settings));
    EXPECT_FALSE(sideAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 40, settings));
    EXPECT_TRUE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 50, settings));
}

TEST(KeyMapperAttachRearmTest, HoldBlockLiftsOnAFrameWithNoFace) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    ASSERT_TRUE(sideAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_FALSE(sideAt(mapper, {InputAction::k_ski, InputAction::k_jump},
                        attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    // The ego leaves the lock here (itself a lost-lock clear), then the face drops out of reach.
    ASSERT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
    sideAt(mapper, ski, egoBeside(std::nullopt), 0.0, 30, settings);
    EXPECT_TRUE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 40, settings));
}

TEST(KeyMapperAttachRearmTest, HoldLostLockBlocksTheHeldEngage) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_hold);
    std::initializer_list<InputAction> const ski = {InputAction::k_ski};
    ASSERT_TRUE(sideAt(mapper, ski, attachedBeside(k_plus_x_normal), 0.0, 0, settings));
    EXPECT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(sideAt(mapper, ski, egoBeside(k_plus_x_normal), 0.0, 20, settings));
}

TEST(KeyMapperAttachRearmTest, ToggleJumpOffClearsTheToggleAndOnePressBothLiftsAndToggles) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_toggle);
    ASSERT_TRUE(sideAt(mapper, {InputAction::k_ski}, egoBeside(k_plus_x_normal), 0.0, 0, settings));
    ASSERT_TRUE(sideAt(mapper, {}, attachedBeside(k_plus_x_normal), 0.0, 10, settings));
    EXPECT_FALSE(
        sideAt(mapper, {InputAction::k_jump}, attachedBeside(k_plus_x_normal), 0.0, 20, settings));
    EXPECT_FALSE(sideAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 30, settings));
    EXPECT_TRUE(
        sideAt(mapper, {InputAction::k_ski}, egoBeside(k_plus_x_normal), 0.0, 40, settings));
}

TEST(KeyMapperAttachRearmTest, ResetClearsTheToggle) {
    KeyMapper mapper;
    KeymapSettings const settings = modeWithSki(AttachMode::k_toggle);
    ASSERT_TRUE(sideAt(mapper, {InputAction::k_ski}, egoBeside(k_plus_x_normal), 0.0, 0, settings));
    mapper.reset();
    EXPECT_FALSE(sideAt(mapper, {}, egoBeside(k_plus_x_normal), 0.0, 10, settings));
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
    ego.weapons = {weapon::WeaponType::k_melee,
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
    ego.weapons = {weapon::WeaponType::k_melee, weapon::WeaponType::k_pistol,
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

    ego.weapons = {weapon::WeaponType::k_melee,  weapon::WeaponType::k_none,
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
    ego.weapons = {weapon::WeaponType::k_melee,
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
    ego.weapons = {weapon::WeaponType::k_melee,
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
// k_melee_attack's rising edge -- melee_pressed is edge-
// detected the same way jump/fire are, independent of fire_pressed/
// select_slot (the ADDITIONAL direct-use shortcut; step()'s own commit rule
// separately treats a fire_pressed edge as a melee request when the melee
// slot is equipped, but that is physics_world.hpp's concern, not the
// mapper's).
// --------------------------------------------------------------------------

TEST(KeyMapperMeleeTest, MeleeAttackHeldThreeFramesPressesOnlyOnTheFirst) {
    KeyMapper mapper;
    ActionLevels const held = with({InputAction::k_melee_attack});

    EXPECT_TRUE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 0).intents.melee_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 10).intents.melee_pressed);
    EXPECT_FALSE(mapAt(mapper, held, defaultEgo(), KeymapSettings{}, 20).intents.melee_pressed);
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

}  // namespace
}  // namespace unbound
