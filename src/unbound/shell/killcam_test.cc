/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/killcam.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// killcam.hpp: the input classification, the texts and the SPAWN NOW
// button's place. Scancodes are opaque ints here, as the header takes them.
namespace unbound::app {
namespace {

// --- classifyKillCamInput ---------------------------------------------------------------------

// Distinct scancodes per binding group; `k_letter` and `k_escape` are in none.
constexpr int k_speed_down = 101;
constexpr int k_jump_back = 102;
constexpr int k_spec_next = 201;
constexpr int k_view_first = 202;
constexpr int k_screenshot = 401;
constexpr int k_f11 = 501;
constexpr int k_return = 601;
constexpr int k_letter = 4;
constexpr int k_escape = 41;
constexpr int k_menu = 701;

KillCamBindings bindings() {
    KillCamBindings b;
    b.playback = {k_speed_down, k_jump_back};
    b.camera = {k_spec_next, k_view_first};
    b.screenshot = {k_screenshot};
    b.window_mode = {k_f11};
    b.window_mode_with_alt = {k_return};
    b.screens = {k_escape, k_menu};
    return b;
}

KillCamInputEvent keyDown(int scancode, bool alt = false) {
    return KillCamInputEvent{KillCamInputKind::k_key_down, scancode, false, alt,
                             KillCamMouseButton::k_none};
}

KillCamInputEvent mouse(KillCamInputKind kind, KillCamMouseButton button) {
    return KillCamInputEvent{kind, 0, false, false, button};
}

KillCamInput classify(KillCamInputEvent const& e, bool ready = false, bool over_hud = false,
                      bool over_button = false) {
    return classifyKillCamInput(e, bindings(), ready, over_hud, over_button, /*body_held=*/false,
                                /*skip_allowed=*/true);
}

TEST(ClassifyKillCamInputTest, EachPlaybackKeyInteracts) {
    for (int const key : bindings().playback) {
        EXPECT_EQ(classify(keyDown(key)), KillCamInput::k_interact) << key;
    }
}

TEST(ClassifyKillCamInputTest, EachCameraKeyInteracts) {
    for (int const key : bindings().camera) {
        EXPECT_EQ(classify(keyDown(key)), KillCamInput::k_interact) << key;
    }
}

TEST(ClassifyKillCamInputTest, TheRightButtonAndTheWheelInteract) {
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_right)),
              KillCamInput::k_interact);
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_wheel, KillCamMouseButton::k_none)),
              KillCamInput::k_interact);
}

TEST(ClassifyKillCamInputTest, ALeftClickOnAHudActionInteracts) {
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left),
                       /*ready=*/false, /*over_hud=*/true),
              KillCamInput::k_interact);
}

TEST(ClassifyKillCamInputTest, AClickOnTheSpawnButtonReleasesOnlyWhenReady) {
    KillCamInputEvent const left =
        mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left);
    EXPECT_EQ(classify(left, /*ready=*/true, false, /*over_button=*/true),
              KillCamInput::k_spawn_now);
    EXPECT_EQ(classify(left, /*ready=*/false, false, /*over_button=*/true), KillCamInput::k_ignore);
}

TEST(ClassifyKillCamInputTest, TheSpawnButtonWinsOverAHudActionUnderIt) {
    KillCamInputEvent const left =
        mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left);
    EXPECT_EQ(classify(left, /*ready=*/true, /*over_hud=*/true, /*over_button=*/true),
              KillCamInput::k_spawn_now);
}

TEST(ClassifyKillCamInputTest, UpsMotionAndRepeatsAreIgnored) {
    KillCamInputEvent up = keyDown(k_letter);
    up.kind = KillCamInputKind::k_key_up;
    EXPECT_EQ(classify(up), KillCamInput::k_ignore);
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_up, KillCamMouseButton::k_left)),
              KillCamInput::k_ignore);
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_motion, KillCamMouseButton::k_none)),
              KillCamInput::k_ignore);
    KillCamInputEvent repeat = keyDown(k_letter);
    repeat.repeat = true;
    EXPECT_EQ(classify(repeat), KillCamInput::k_ignore) << "a held key never skips";
}

TEST(ClassifyKillCamInputTest, ScreenshotAndWindowModeKeysAreIgnored) {
    EXPECT_EQ(classify(keyDown(k_screenshot)), KillCamInput::k_ignore);
    EXPECT_EQ(classify(keyDown(k_f11)), KillCamInput::k_ignore);
    EXPECT_EQ(classify(keyDown(k_return, /*alt=*/true)), KillCamInput::k_ignore);
}

TEST(ClassifyKillCamInputTest, AnAltOnlyWindowModeKeyWithoutAltSkips) {
    EXPECT_EQ(classify(keyDown(k_return, /*alt=*/false)), KillCamInput::k_skip);
}

TEST(ClassifyKillCamInputTest, ALetterAndEscapeSkip) {
    EXPECT_EQ(classify(keyDown(k_letter)), KillCamInput::k_skip);
    EXPECT_EQ(classify(keyDown(k_escape)), KillCamInput::k_skip);
}

TEST(ClassifyKillCamInputTest, ALeftClickOnNothingAndOtherButtonsSkip) {
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left)),
              KillCamInput::k_skip);
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_middle)),
              KillCamInput::k_skip);
    EXPECT_EQ(classify(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_other)),
              KillCamInput::k_skip);
}

// With a held body (body_held = true).
KillCamInput classifyHeld(KillCamInputEvent const& e, bool ready = false, bool over_hud = false,
                          bool over_button = false) {
    return classifyKillCamInput(e, bindings(), ready, over_hud, over_button, /*body_held=*/true,
                                /*skip_allowed=*/true);
}

TEST(ClassifyKillCamInputHeldTest, AnOrdinaryKeySkipsAndRequestsTheRelease) {
    EXPECT_EQ(classifyHeld(keyDown(k_letter)), KillCamInput::k_skip_and_release);
    EXPECT_EQ(classifyHeld(keyDown(k_return, /*alt=*/false)), KillCamInput::k_skip_and_release);
}

TEST(ClassifyKillCamInputHeldTest, ReturnWithAReadyBodySkipsAndRequestsTheRelease) {
    EXPECT_EQ(classifyHeld(keyDown(k_return, /*alt=*/false), /*ready=*/true),
              KillCamInput::k_skip_and_release);
}

TEST(ClassifyKillCamInputHeldTest, ScreenKeysOnlySkip) {
    EXPECT_EQ(classifyHeld(keyDown(k_escape)), KillCamInput::k_skip);
    EXPECT_EQ(classifyHeld(keyDown(k_menu)), KillCamInput::k_skip);
}

TEST(ClassifyKillCamInputHeldTest, TheSpawnButtonRequestsTheReleaseBeforeReady) {
    KillCamInputEvent const left =
        mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left);
    EXPECT_EQ(classifyHeld(left, /*ready=*/false, false, /*over_button=*/true),
              KillCamInput::k_skip_and_release);
    EXPECT_EQ(classifyHeld(left, /*ready=*/true, false, /*over_button=*/true),
              KillCamInput::k_spawn_now);
}

TEST(ClassifyKillCamInputHeldTest, ClicksOffTheHudAndOtherButtonsRequestTheRelease) {
    for (KillCamMouseButton const b :
         {KillCamMouseButton::k_left, KillCamMouseButton::k_middle, KillCamMouseButton::k_other}) {
        EXPECT_EQ(classifyHeld(mouse(KillCamInputKind::k_mouse_down, b)),
                  KillCamInput::k_skip_and_release)
            << static_cast<int>(b);
    }
}

TEST(ClassifyKillCamInputHeldTest, KillCamControlsAndIgnoredInputsAreUnchanged) {
    for (int const key : {k_speed_down, k_jump_back, k_spec_next, k_view_first}) {
        EXPECT_EQ(classifyHeld(keyDown(key)), KillCamInput::k_interact) << key;
    }
    EXPECT_EQ(classifyHeld(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left), false,
                           /*over_hud=*/true),
              KillCamInput::k_interact);
    EXPECT_EQ(classifyHeld(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_right)),
              KillCamInput::k_interact);
    EXPECT_EQ(classifyHeld(mouse(KillCamInputKind::k_wheel, KillCamMouseButton::k_none)),
              KillCamInput::k_interact);
    for (int const key : {k_screenshot, k_f11}) {
        EXPECT_EQ(classifyHeld(keyDown(key)), KillCamInput::k_ignore) << key;
    }
    EXPECT_EQ(classifyHeld(keyDown(k_return, /*alt=*/true)), KillCamInput::k_ignore);
    KillCamInputEvent repeat = keyDown(k_letter);
    repeat.repeat = true;
    EXPECT_EQ(classifyHeld(repeat), KillCamInput::k_ignore);
    EXPECT_EQ(classifyHeld(mouse(KillCamInputKind::k_mouse_up, KillCamMouseButton::k_left)),
              KillCamInput::k_ignore);
}

TEST(ClassifyKillCamInputTest, WithoutAHeldBodyScreenKeysAndOtherKeysBothSkip) {
    EXPECT_EQ(classify(keyDown(k_menu)), KillCamInput::k_skip);
    EXPECT_EQ(classify(keyDown(k_letter)), KillCamInput::k_skip);
}

// --- the skip gate -----------------------------------------------------------

KillCamInput classifyGated(KillCamInputEvent const& e, bool body_held, bool ready = false,
                           bool over_hud = false, bool over_button = false) {
    return classifyKillCamInput(e, bindings(), ready, over_hud, over_button, body_held,
                                /*skip_allowed=*/false);
}

TEST(ClassifyKillCamInputGateTest, BeforeTheGateKeysThatWouldSkipAreGated) {
    for (bool const held : {false, true}) {
        for (int const key : {k_letter, k_escape, k_menu}) {
            EXPECT_EQ(classifyGated(keyDown(key), held), KillCamInput::k_gated)
                << key << " held=" << held;
        }
        EXPECT_EQ(classifyGated(keyDown(k_return, /*alt=*/false), held), KillCamInput::k_gated);
    }
}

TEST(ClassifyKillCamInputGateTest, BeforeTheGateClicksThatWouldSkipAreGated) {
    for (bool const held : {false, true}) {
        for (KillCamMouseButton const b : {KillCamMouseButton::k_left, KillCamMouseButton::k_middle,
                                           KillCamMouseButton::k_other}) {
            EXPECT_EQ(classifyGated(mouse(KillCamInputKind::k_mouse_down, b), held),
                      KillCamInput::k_gated)
                << static_cast<int>(b) << " held=" << held;
        }
    }
}

TEST(ClassifyKillCamInputGateTest, BeforeTheGateTheSpawnButtonIsGated) {
    KillCamInputEvent const left =
        mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left);
    for (bool const held : {false, true}) {
        for (bool const ready : {false, true}) {
            KillCamInput const expected =
                held || ready ? KillCamInput::k_gated : KillCamInput::k_ignore;
            EXPECT_EQ(classifyGated(left, held, ready, false, /*over_button=*/true), expected)
                << "held=" << held << " ready=" << ready;
        }
    }
}

TEST(ClassifyKillCamInputGateTest, BeforeTheGateKillCamControlsStillInteract) {
    for (bool const held : {false, true}) {
        for (int const key : {k_speed_down, k_jump_back, k_spec_next, k_view_first}) {
            EXPECT_EQ(classifyGated(keyDown(key), held), KillCamInput::k_interact) << key;
        }
        EXPECT_EQ(classifyGated(mouse(KillCamInputKind::k_wheel, KillCamMouseButton::k_none), held),
                  KillCamInput::k_interact);
        EXPECT_EQ(
            classifyGated(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_right), held),
            KillCamInput::k_interact);
        EXPECT_EQ(classifyGated(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left),
                                held, false, /*over_hud=*/true),
                  KillCamInput::k_interact);
    }
}

TEST(ClassifyKillCamInputGateTest, BeforeTheGateIgnoredInputsStayIgnored) {
    for (bool const held : {false, true}) {
        for (int const key : {k_screenshot, k_f11}) {
            EXPECT_EQ(classifyGated(keyDown(key), held), KillCamInput::k_ignore) << key;
        }
        EXPECT_EQ(classifyGated(keyDown(k_return, /*alt=*/true), held), KillCamInput::k_ignore);
        KillCamInputEvent repeat = keyDown(k_letter);
        repeat.repeat = true;
        EXPECT_EQ(classifyGated(repeat, held), KillCamInput::k_ignore);
        EXPECT_EQ(
            classifyGated(mouse(KillCamInputKind::k_motion, KillCamMouseButton::k_none), held),
            KillCamInput::k_ignore);
    }
}

TEST(ClassifyKillCamInputGateTest, TheGateMapsExactlyTheSkippingVerdictsToGatedAndNothingElse) {
    std::vector<KillCamInputEvent> events;
    for (int const key : {k_speed_down, k_jump_back, k_spec_next, k_view_first, k_screenshot, k_f11,
                          k_return, k_letter, k_escape, k_menu}) {
        for (bool const alt : {false, true}) {
            events.push_back(keyDown(key, alt));
            KillCamInputEvent repeat = keyDown(key, alt);
            repeat.repeat = true;
            events.push_back(repeat);
            KillCamInputEvent up = keyDown(key, alt);
            up.kind = KillCamInputKind::k_key_up;
            events.push_back(up);
        }
    }
    for (KillCamMouseButton const b : {KillCamMouseButton::k_left, KillCamMouseButton::k_right,
                                       KillCamMouseButton::k_middle, KillCamMouseButton::k_other}) {
        events.push_back(mouse(KillCamInputKind::k_mouse_down, b));
        events.push_back(mouse(KillCamInputKind::k_mouse_up, b));
    }
    events.push_back(mouse(KillCamInputKind::k_wheel, KillCamMouseButton::k_none));
    events.push_back(mouse(KillCamInputKind::k_motion, KillCamMouseButton::k_none));

    for (std::size_t i = 0; i < events.size(); ++i) {
        for (int flags = 0; flags < 16; ++flags) {
            bool const ready = (flags & 1) != 0;
            bool const over_hud = (flags & 2) != 0;
            bool const over_button = (flags & 4) != 0;
            bool const held = (flags & 8) != 0;
            KillCamInput const open = classifyKillCamInput(events[i], bindings(), ready, over_hud,
                                                           over_button, held, true);
            KillCamInput const gated = classifyKillCamInput(events[i], bindings(), ready, over_hud,
                                                            over_button, held, false);
            EXPECT_NE(open, KillCamInput::k_gated) << "event " << i << " flags " << flags;
            bool const skipping = open == KillCamInput::k_skip ||
                                  open == KillCamInput::k_skip_and_release ||
                                  open == KillCamInput::k_spawn_now;
            EXPECT_EQ(gated, skipping ? KillCamInput::k_gated : open)
                << "event " << i << " flags " << flags;
        }
    }
}

// --- killCamSkipDelay ---------------------------------------------------------------------------

constexpr NanosecondI64 k_one_ms = NanosecondI64{1'000'000 * ns};

TEST(KillCamSkipDelayTest, ALongRespawnDelayIsCapped) {
    EXPECT_QUANTITY_EQ(killCamSkipDelay(k_killcam_skip_cap_ns + k_killcam_skip_respawn_margin_ns +
                                        (5000 * k_one_ms)),
                       k_killcam_skip_cap_ns);
}

TEST(KillCamSkipDelayTest, ExactlyCapPlusMarginIsTheCap) {
    EXPECT_QUANTITY_EQ(killCamSkipDelay(k_killcam_skip_cap_ns + k_killcam_skip_respawn_margin_ns),
                       k_killcam_skip_cap_ns);
}

TEST(KillCamSkipDelayTest, BetweenMarginAndCapItLeavesTheMarginBeforeTheRespawn) {
    NanosecondI64 const d = k_killcam_skip_respawn_margin_ns + (k_killcam_skip_cap_ns / 2);
    EXPECT_QUANTITY_EQ(killCamSkipDelay(d), d - k_killcam_skip_respawn_margin_ns);
    NanosecondI64 const just_over = k_killcam_skip_respawn_margin_ns + k_one_ms;
    EXPECT_QUANTITY_EQ(killCamSkipDelay(just_over), k_one_ms);
}

TEST(KillCamSkipDelayTest, AtOrBelowTheMarginThereIsNoGate) {
    EXPECT_QUANTITY_EQ(killCamSkipDelay(k_killcam_skip_respawn_margin_ns), NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(killCamSkipDelay(k_killcam_skip_respawn_margin_ns / 2),
                       NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(killCamSkipDelay(NanosecondI64{0 * ns}), NanosecondI64{0 * ns});
}

// --- afterDeathView -----------------------------------------------------------------------------

TEST(AfterDeathViewTest, APublishedHeldRespawnLandsInPlay) {
    EXPECT_EQ(afterDeathView(true), AfterDeathView::k_held_play);
}

TEST(AfterDeathViewTest, WithoutOneItOpensTheSpawnScreen) {
    EXPECT_EQ(afterDeathView(false), AfterDeathView::k_spawn_screen);
}

// --- requestsSpawnRelease -----------------------------------------------------------------------

bool requests(KillCamInputEvent const& e, bool over_hud = false) {
    return requestsSpawnRelease(e, bindings(), over_hud);
}

TEST(RequestsSpawnReleaseTest, AnOrdinaryKeyDownRequests) {
    EXPECT_TRUE(requests(keyDown(k_letter)));
    EXPECT_TRUE(requests(keyDown(k_return, /*alt=*/false)));
}

TEST(RequestsSpawnReleaseTest, ExcludedKeysDoNotRequest) {
    for (int const key : {k_f11, k_screenshot, k_speed_down, k_jump_back, k_spec_next, k_view_first,
                          k_escape, k_menu}) {
        EXPECT_FALSE(requests(keyDown(key))) << key;
    }
    EXPECT_FALSE(requests(keyDown(k_return, /*alt=*/true)));
}

TEST(RequestsSpawnReleaseTest, RepeatsUpsMotionAndTheWheelDoNotRequest) {
    KillCamInputEvent repeat = keyDown(k_letter);
    repeat.repeat = true;
    EXPECT_FALSE(requests(repeat));
    KillCamInputEvent up = keyDown(k_letter);
    up.kind = KillCamInputKind::k_key_up;
    EXPECT_FALSE(requests(up));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_mouse_up, KillCamMouseButton::k_left)));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_motion, KillCamMouseButton::k_none)));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_wheel, KillCamMouseButton::k_none)));
}

TEST(RequestsSpawnReleaseTest, ClicksRequestExceptTheLookButtonAndHudActions) {
    EXPECT_TRUE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left)));
    EXPECT_TRUE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_middle)));
    EXPECT_TRUE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_other)));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_left),
                          /*over_hud=*/true));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_right)));
    EXPECT_FALSE(requests(mouse(KillCamInputKind::k_mouse_down, KillCamMouseButton::k_none)));
}

// --- texts ------------------------------------------------------------------------------------

TEST(KillCamLabelTest, NamesTheKillerAfterAMiddleDot) {
    EXPECT_EQ(killCamLabel("bot_3"), "KILLCAM \xC2\xB7 bot_3");
}

TEST(SpawnButtonTextTest, CountsDownInTenthsRoundedToTheNearest) {
    EXPECT_EQ(spawnButtonText(NanosecondI64{2'430'000'000 * ns}, false), "spawning in 2.4 s");
    EXPECT_EQ(spawnButtonText(NanosecondI64{2'450'000'000 * ns}, false), "spawning in 2.5 s");
}

TEST(SpawnButtonTextTest, ReadyReadsSpawnNowWhateverTheHold) {
    EXPECT_EQ(spawnButtonText(NanosecondI64{0 * ns}, true), "SPAWN NOW");
    EXPECT_EQ(spawnButtonText(NanosecondI64{10'000'000 * ns}, true), "SPAWN NOW");
}

TEST(SpawnButtonTextTest, NoHoldAndNotReadyIsEmpty) {
    EXPECT_EQ(spawnButtonText(NanosecondI64{0 * ns}, false), "");
    EXPECT_EQ(spawnButtonText(NanosecondI64{-5 * ns}, false), "");
}

TEST(SpawnButtonKeyHintTest, NamesEnterOnTheSpawnScreenAndAnyKeyElsewhere) {
    EXPECT_EQ(spawnButtonKeyHint(true), "[Enter]");
    EXPECT_EQ(spawnButtonKeyHint(false), "[any key]");
}

// --- K (respawn) and M (map) ---------------------------------------------------------------

constexpr int k_key_k = 14;
constexpr int k_key_m = 16;
constexpr int k_key_n = 17;
constexpr int k_chat = 702;

KillCamBindings bindingsWithKm() {
    KillCamBindings b = bindings();
    b.screens.push_back(k_chat);
    b.respawn = {k_key_k};
    b.map = {k_key_m};
    return b;
}

KillCamInput classifyKm(KillCamInputEvent const& e, KillCamBindings const& b, bool body_held,
                        bool skip_allowed) {
    return classifyKillCamInput(e, b, /*spawn_ready=*/false, /*over_hud_action=*/false,
                                /*over_spawn_button=*/false, body_held, skip_allowed);
}

TEST(ClassifyKillCamInputKmTest, KReleasesAHeldBodyAndOtherwiseSkipsWhateverTheGate) {
    for (bool const allowed : {false, true}) {
        EXPECT_EQ(classifyKm(keyDown(k_key_k), bindingsWithKm(), true, allowed),
                  KillCamInput::k_skip_and_release)
            << allowed;
        EXPECT_EQ(classifyKm(keyDown(k_key_k), bindingsWithKm(), false, allowed),
                  KillCamInput::k_skip)
            << allowed;
    }
}

TEST(ClassifyKillCamInputKmTest, MSkipsWhateverTheGateAndTheHeldBody) {
    for (bool const allowed : {false, true}) {
        for (bool const held : {false, true}) {
            EXPECT_EQ(classifyKm(keyDown(k_key_m), bindingsWithKm(), held, allowed),
                      KillCamInput::k_skip)
                << allowed << held;
        }
    }
}

TEST(ClassifyKillCamInputKmTest, EscapeNAndChatAreStillGatedBeforeTheGate) {
    for (bool const held : {false, true}) {
        for (int const key : {k_escape, k_key_n, k_chat}) {
            EXPECT_EQ(classifyKm(keyDown(key), bindingsWithKm(), held, false),
                      KillCamInput::k_gated)
                << key;
        }
    }
}

TEST(ClassifyKillCamInputKmTest, AKThatIsAlsoACameraKeyInteracts) {
    KillCamBindings b = bindingsWithKm();
    b.camera.push_back(k_key_k);
    for (bool const allowed : {false, true}) {
        for (bool const held : {false, true}) {
            EXPECT_EQ(classifyKm(keyDown(k_key_k), b, held, allowed), KillCamInput::k_interact);
        }
    }
}

TEST(ClassifyKillCamInputKmTest, RepeatsOfKAndMAreIgnored) {
    for (int const key : {k_key_k, k_key_m}) {
        KillCamInputEvent repeat = keyDown(key);
        repeat.repeat = true;
        for (bool const allowed : {false, true}) {
            for (bool const held : {false, true}) {
                EXPECT_EQ(classifyKm(repeat, bindingsWithKm(), held, allowed),
                          KillCamInput::k_ignore)
                    << key;
            }
        }
    }
}

TEST(RequestsSpawnReleaseKmTest, KRequestsMAndEscapeDoNot) {
    EXPECT_TRUE(requestsSpawnRelease(keyDown(k_key_k), bindingsWithKm(), false));
    EXPECT_FALSE(requestsSpawnRelease(keyDown(k_key_m), bindingsWithKm(), false));
    EXPECT_FALSE(requestsSpawnRelease(keyDown(k_escape), bindingsWithKm(), false));
}

TEST(RequestsSpawnReleaseKmTest, AKRepeatOrAKThatIsAlsoACameraKeyDoesNotRequest) {
    KillCamInputEvent repeat = keyDown(k_key_k);
    repeat.repeat = true;
    EXPECT_FALSE(requestsSpawnRelease(repeat, bindingsWithKm(), false));
    KillCamBindings b = bindingsWithKm();
    b.camera.push_back(k_key_k);
    EXPECT_FALSE(requestsSpawnRelease(keyDown(k_key_k), b, false));
}

// --- killCamLead --------------------------------------------------------------------------------

NanosecondI64 ms(std::int64_t v) { return NanosecondI64{v * 1'000'000 * ns}; }

TEST(KillCamLeadTest, AtOrBelowTheMarginThereIsNoReplay) {
    EXPECT_QUANTITY_EQ(killCamLead(ms(0)), ms(0));
    EXPECT_QUANTITY_EQ(killCamLead(ms(400)), ms(0));
    EXPECT_QUANTITY_EQ(killCamLead(k_killcam_lead_respawn_margin_ns), ms(0));
}

TEST(KillCamLeadTest, BetweenMarginAndCapItLeavesTheMarginBeforeTheRespawn) {
    EXPECT_QUANTITY_EQ(killCamLead(ms(1500)), ms(1500) - k_killcam_lead_respawn_margin_ns);
    NanosecondI64 const d = k_killcam_lead_respawn_margin_ns + (k_killcam_lead_cap_ns / 2);
    EXPECT_QUANTITY_EQ(killCamLead(d), k_killcam_lead_cap_ns / 2);
}

TEST(KillCamLeadTest, ALongRespawnDelayIsCapped) {
    EXPECT_QUANTITY_EQ(killCamLead(k_killcam_lead_cap_ns + k_killcam_lead_respawn_margin_ns),
                       k_killcam_lead_cap_ns);
    EXPECT_QUANTITY_EQ(killCamLead(ms(3000)), k_killcam_lead_cap_ns);
    EXPECT_QUANTITY_EQ(killCamLead(ms(10000)), k_killcam_lead_cap_ns);
}

// --- localDeathCause, killCamViewer, deathZoomFollows -----------------------------------------

constexpr std::uint64_t k_me = 7;
constexpr std::uint64_t k_other = 9;

MatchEventData kill(std::uint64_t victim, std::uint64_t killer, std::uint8_t detail = 2) {
    MatchEventData e;
    e.kind = MatchEventKind::k_kill;
    e.subject_agent = victim;
    e.other_agent = killer;
    e.detail = detail;
    return e;
}

TEST(LocalDeathCauseTest, NotAKillIsNoDeath) {
    MatchEventData e = kill(k_me, k_other);
    e.kind = MatchEventKind::k_round_start;
    EXPECT_FALSE(localDeathCause(e, k_me, false).has_value());
    EXPECT_FALSE(localDeathCause(e, k_me, true).has_value());
}

TEST(LocalDeathCauseTest, AnotherVictimIsNoDeath) {
    EXPECT_FALSE(localDeathCause(kill(k_other, k_me), k_me, false).has_value());
    EXPECT_FALSE(localDeathCause(kill(k_other, k_other), k_me, true).has_value());
}

TEST(LocalDeathCauseTest, AKillerThatIsSomeoneElseIsKilledWhateverTheDetail) {
    for (std::uint8_t const detail :
         {std::uint8_t{2}, k_kill_detail_melee, k_kill_detail_environment, k_kill_detail_collision,
          k_kill_detail_crater}) {
        for (bool const requested : {false, true}) {
            EXPECT_EQ(localDeathCause(kill(k_me, k_other, detail), k_me, requested),
                      DeathCause::k_killed)
                << int{detail};
        }
    }
}

TEST(LocalDeathCauseTest, ASelfKillIsASuicideWithTheRequestAndACraterWithout) {
    for (std::uint8_t const detail : {std::uint8_t{2}, k_kill_detail_environment}) {
        EXPECT_EQ(localDeathCause(kill(k_me, k_me, detail), k_me, true), DeathCause::k_suicide);
        EXPECT_EQ(localDeathCause(kill(k_me, k_me, detail), k_me, false), DeathCause::k_crater);
    }
}

TEST(KillCamViewerTest, TheKillerForAKillTheVictimForACraterNoneForASuicide) {
    EXPECT_EQ(killCamViewer(DeathCause::k_killed, kill(k_me, k_other)), k_other);
    EXPECT_EQ(killCamViewer(DeathCause::k_crater, kill(k_me, k_me)), k_me);
    EXPECT_FALSE(killCamViewer(DeathCause::k_suicide, kill(k_me, k_me)).has_value());
}

TEST(DeathZoomFollowsTest, OnlySelfInflictedDeathsZoomAndOnlyWithTheSetting) {
    EXPECT_TRUE(deathZoomFollows(DeathCause::k_suicide, true));
    EXPECT_TRUE(deathZoomFollows(DeathCause::k_crater, true));
    EXPECT_FALSE(deathZoomFollows(DeathCause::k_killed, true));
    for (DeathCause const c : {DeathCause::k_killed, DeathCause::k_suicide, DeathCause::k_crater}) {
        EXPECT_FALSE(deathZoomFollows(c, false)) << static_cast<int>(c);
    }
}

// --- the death prompt -------------------------------------------------------------------------

TEST(DeathPromptTimerTextTest, CountsDownInTenthsRoundedToTheNearestWhenNotReady) {
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{2'430'000'000 * ns}, false), "spawning in 2.4 s");
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{2'450'000'000 * ns}, false), "spawning in 2.5 s");
}

TEST(DeathPromptTimerTextTest, ReadyReadsReadyWhateverTheHoldLeft) {
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{2'430'000'000 * ns}, true), "ready");
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{10'000'000 * ns}, true), "ready");
}

TEST(DeathPromptTimerTextTest, NoHoldReadsReadyWhenReadyAndNothingOtherwise) {
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{0 * ns}, true), "ready");
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{-5 * ns}, true), "ready");
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{0 * ns}, false), "");
    EXPECT_EQ(deathPromptTimerText(NanosecondI64{-5 * ns}, false), "");
}

TEST(DeathPromptVisibleTest, NotBlinkingIsAlwaysVisible) {
    for (std::int64_t const t : {std::int64_t{0}, k_death_prompt_blink_half_period_ns,
                                 (3 * k_death_prompt_blink_half_period_ns) + 1}) {
        EXPECT_TRUE(deathPromptVisible(false, t)) << t;
    }
}

TEST(DeathPromptVisibleTest, BlinkingAlternatesAcrossHalfPeriodBoundaries) {
    std::int64_t const h = k_death_prompt_blink_half_period_ns;
    EXPECT_TRUE(deathPromptVisible(true, 0));
    EXPECT_TRUE(deathPromptVisible(true, h - 1));
    EXPECT_FALSE(deathPromptVisible(true, h));
    EXPECT_FALSE(deathPromptVisible(true, (2 * h) - 1));
    EXPECT_TRUE(deathPromptVisible(true, 2 * h));
    EXPECT_FALSE(deathPromptVisible(true, 3 * h));
}

// --- the button's place -----------------------------------------------------------------------

TEST(SpawnButtonRectTest, IsCentredHorizontallyAndInsideTheScreen) {
    for (auto const [w, h] : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{640, 360}}) {
        ScreenRect const r = spawnButtonRect(w, h);
        EXPECT_FLOAT_EQ(r.x + (r.width / 2.0f), static_cast<float>(w) / 2.0f) << w;
        EXPECT_GE(r.x, 0.0f);
        EXPECT_GE(r.y, 0.0f);
        EXPECT_LE(r.x + r.width, static_cast<float>(w));
        EXPECT_LE(r.y + r.height, static_cast<float>(h));
        EXPECT_GE(r.width, k_spawn_button_min_width_px);
        EXPECT_GE(r.height, k_spawn_button_min_height_px);
    }
}

TEST(SpawnButtonRectTest, AtTheReferenceHeightItHasItsNominalSize) {
    ScreenRect const r = spawnButtonRect(1920, 1080);
    EXPECT_FLOAT_EQ(r.width, k_spawn_button_width_px);
    EXPECT_FLOAT_EQ(r.height, k_spawn_button_height_px);
    EXPECT_FLOAT_EQ(r.y + (r.height / 2.0f), 1080.0f * k_spawn_button_centre_height_fraction);
}

TEST(SpawnButtonRectTest, GrowsWithTheScreenAndIsFlooredOnATinyOne) {
    EXPECT_GT(spawnButtonRect(3840, 2160).width, spawnButtonRect(1920, 1080).width);
    ScreenRect const tiny = spawnButtonRect(320, 100);
    EXPECT_FLOAT_EQ(tiny.width, k_spawn_button_min_width_px);
    EXPECT_FLOAT_EQ(tiny.height, k_spawn_button_min_height_px);
}

TEST(RectContainsTest, IncludesTheEdgesAndExcludesOutside) {
    ScreenRect const r{10.0f, 20.0f, 100.0f, 50.0f};
    EXPECT_TRUE(rectContains(r, 60.0f, 45.0f));
    EXPECT_TRUE(rectContains(r, 10.0f, 20.0f));
    EXPECT_TRUE(rectContains(r, 110.0f, 70.0f));
    EXPECT_FALSE(rectContains(r, 9.9f, 45.0f));
    EXPECT_FALSE(rectContains(r, 60.0f, 70.1f));
}

TEST(RectContainsTest, TheButtonsCentreIsInsideTheButton) {
    ScreenRect const r = spawnButtonRect(1280, 720);
    EXPECT_TRUE(rectContains(r, r.x + (r.width / 2.0f), r.y + (r.height / 2.0f)));
}

// --- killCamSlowMotionPercent -----------------------------------------------------------------

constexpr NanosecondI64 k_one_ns = NanosecondI64{1 * ns};
constexpr NanosecondI64 k_death_at = NanosecondI64{100'000'000'000 * ns};
constexpr NanosecondI64 k_shot_at = k_death_at - (k_killcam_slow_ramp_down_ns * 2);

int slow(NanosecondI64 position) {
    return killCamSlowMotionPercent(position, k_shot_at, k_death_at);
}

TEST(KillCamSlowMotionPercentTest, FullSpeedWellBeforeTheRampAndUpToItsStart) {
    EXPECT_EQ(slow(k_shot_at - (k_killcam_slow_ramp_down_ns * 2)), 100);
    EXPECT_EQ(slow(k_shot_at - k_killcam_slow_ramp_down_ns), 100);
}

TEST(KillCamSlowMotionPercentTest, SlowFromTheShotToTheDeathInclusive) {
    EXPECT_EQ(slow(k_shot_at), k_killcam_slow_percent);
    EXPECT_EQ(slow(k_shot_at + ((k_death_at - k_shot_at) / 2)), k_killcam_slow_percent);
    EXPECT_EQ(slow(k_death_at), k_killcam_slow_percent);
}

TEST(KillCamSlowMotionPercentTest, FullSpeedFromTheRampUpsEndOn) {
    EXPECT_EQ(slow(k_death_at + k_killcam_slow_ramp_up_ns), 100);
    EXPECT_EQ(slow(k_death_at + (k_killcam_slow_ramp_up_ns * 4)), 100);
}

TEST(KillCamSlowMotionPercentTest, OneNanosecondInsideEachRampEndStaysInTheBand) {
    for (NanosecondI64 const p :
         {k_shot_at - k_killcam_slow_ramp_down_ns + k_one_ns, k_shot_at - k_one_ns,
          k_death_at + k_one_ns, k_death_at + k_killcam_slow_ramp_up_ns - k_one_ns}) {
        int const r = slow(p);
        EXPECT_GE(r, k_killcam_slow_percent);
        EXPECT_LE(r, 100);
        EXPECT_EQ(snappedPlaybackPercent(r), r);
    }
    // Next to the full-speed ends it is not slower than next to the slow ends.
    EXPECT_GE(slow(k_shot_at - k_killcam_slow_ramp_down_ns + k_one_ns), slow(k_shot_at - k_one_ns));
    EXPECT_GE(slow(k_death_at + k_killcam_slow_ramp_up_ns - k_one_ns), slow(k_death_at + k_one_ns));
}

TEST(KillCamSlowMotionPercentTest, RampDownIsNonIncreasingAndRampUpNonDecreasing) {
    NanosecondI64 const down_step = k_killcam_slow_ramp_down_ns / 50;
    int prev = slow(k_shot_at - k_killcam_slow_ramp_down_ns);
    for (NanosecondI64 p = k_shot_at - k_killcam_slow_ramp_down_ns; p <= k_shot_at;
         p += down_step) {
        int const r = slow(p);
        EXPECT_LE(r, prev);
        EXPECT_GE(r, k_killcam_slow_percent);
        EXPECT_EQ(snappedPlaybackPercent(r), r);
        prev = r;
    }
    NanosecondI64 const up_step = k_killcam_slow_ramp_up_ns / 50;
    prev = slow(k_death_at);
    for (NanosecondI64 p = k_death_at; p <= k_death_at + k_killcam_slow_ramp_up_ns; p += up_step) {
        int const r = slow(p);
        EXPECT_GE(r, prev);
        EXPECT_LE(r, 100);
        EXPECT_EQ(snappedPlaybackPercent(r), r);
        prev = r;
    }
}

TEST(KillCamSlowMotionPercentTest, EachRampsMidpointFollowsTheDocumentedFormula) {
    int const s = k_killcam_slow_percent;
    EXPECT_EQ(slow(k_shot_at - (k_killcam_slow_ramp_down_ns / 2)),
              snappedPlaybackPercent(static_cast<int>(std::lround(100 + ((s - 100) * 0.5)))));
    EXPECT_EQ(slow(k_death_at + (k_killcam_slow_ramp_up_ns / 2)),
              snappedPlaybackPercent(static_cast<int>(std::lround(s + ((100 - s) * 0.5)))));
}

TEST(KillCamSlowMotionPercentTest, AShotAtTheDeathIsSlowOnlyAtTheDeathWithRampsOnBothSides) {
    auto at_death = [](NanosecondI64 p) {
        return killCamSlowMotionPercent(p, k_death_at, k_death_at);
    };
    EXPECT_EQ(at_death(k_death_at), k_killcam_slow_percent);
    EXPECT_GT(at_death(k_death_at - (k_killcam_slow_ramp_down_ns / 2)), k_killcam_slow_percent);
    EXPECT_LT(at_death(k_death_at - (k_killcam_slow_ramp_down_ns / 2)), 100);
    EXPECT_GT(at_death(k_death_at + (k_killcam_slow_ramp_up_ns / 2)), k_killcam_slow_percent);
    EXPECT_LT(at_death(k_death_at + (k_killcam_slow_ramp_up_ns / 2)), 100);
    EXPECT_EQ(at_death(k_death_at - k_killcam_slow_ramp_down_ns), 100);
    EXPECT_EQ(at_death(k_death_at + k_killcam_slow_ramp_up_ns), 100);
}

}  // namespace
}  // namespace unbound::app
