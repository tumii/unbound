#include "src/unbound/app/killcam.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/match_event.hpp"
#include "unbound/common/units.hpp"

// killcam.hpp (PLAN-kill-cam): the trigger, the input classification, the texts and the SPAWN NOW
// button's place. Scancodes are opaque ints here, as the header takes them.
namespace unbound::app {
namespace {

constexpr std::uint64_t k_me = 7;
constexpr std::uint64_t k_bot = 12;
constexpr std::uint8_t k_weapon_byte = 0;  // a raw weapon::WeaponType byte

MatchEventData kill(std::uint64_t victim, std::uint64_t killer, std::uint8_t detail) {
    MatchEventData e;
    e.kind = MatchEventKind::k_kill;
    e.subject_agent = victim;
    e.other_agent = killer;
    e.detail = detail;
    return e;
}

// --- startsKillCam ----------------------------------------------------------------------------

TEST(StartsKillCamTest, AKillByAnotherWithAWeaponStartsOne) {
    EXPECT_TRUE(startsKillCam(kill(k_me, k_bot, k_weapon_byte), k_me));
}

TEST(StartsKillCamTest, AMeleeKillByAnotherStartsOne) {
    EXPECT_TRUE(startsKillCam(kill(k_me, k_bot, k_kill_detail_melee), k_me));
}

TEST(StartsKillCamTest, TheListenHostsEgoIdZeroCanBeTheVictim) {
    EXPECT_TRUE(startsKillCam(kill(0, k_bot, k_weapon_byte), 0));
}

TEST(StartsKillCamTest, ASuicideDoesNot) {
    EXPECT_FALSE(startsKillCam(kill(k_me, k_me, k_weapon_byte), k_me));
    EXPECT_FALSE(startsKillCam(kill(k_me, k_me, k_kill_detail_environment), k_me));
}

TEST(StartsKillCamTest, EnvironmentAndCollisionDeathsDoNot) {
    EXPECT_FALSE(startsKillCam(kill(k_me, k_bot, k_kill_detail_environment), k_me));
    EXPECT_FALSE(startsKillCam(kill(k_me, k_bot, k_kill_detail_collision), k_me));
}

TEST(StartsKillCamTest, AnotherVictimDoesNot) {
    EXPECT_FALSE(startsKillCam(kill(k_bot, k_me, k_weapon_byte), k_me));
    EXPECT_FALSE(startsKillCam(kill(99, k_bot, k_weapon_byte), k_me));
}

TEST(StartsKillCamTest, OtherEventKindsDoNot) {
    for (MatchEventKind const kind :
         {MatchEventKind::k_round_start, MatchEventKind::k_round_end, MatchEventKind::k_match_end,
          MatchEventKind::k_up_next, MatchEventKind::k_elimination, MatchEventKind::k_flag_taken,
          MatchEventKind::k_flag_returned, MatchEventKind::k_flag_captured,
          MatchEventKind::k_player_joined, MatchEventKind::k_player_left,
          MatchEventKind::k_team_joined, MatchEventKind::k_flag_dropped,
          MatchEventKind::k_overtime}) {
        MatchEventData e = kill(k_me, k_bot, k_weapon_byte);
        e.kind = kind;
        EXPECT_FALSE(startsKillCam(e, k_me)) << static_cast<int>(kind);
    }
}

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

// --- the skip gate (PLAN-respawn-flow) -----------------------------------------------------------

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

}  // namespace
}  // namespace unbound::app
