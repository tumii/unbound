/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/config_menu.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/suit_model.hpp"

// The field-kind -> widget-kind mapping, headless: no ImGui context needed
// since widgetKindForField only inspects the FieldSpec variant's alternative.
namespace unbound::app {
namespace {

TEST(ConfigMenuWidgetKindTest, MapsEachFieldSpecAlternative) {
    EXPECT_EQ(widgetKindForField(IntField{nullptr, 0, 1}), ConfigWidgetKind::k_slider_int);
    EXPECT_EQ(widgetKindForField(BoolField{nullptr}), ConfigWidgetKind::k_checkbox);
    EXPECT_EQ(widgetKindForField(DoubleField{nullptr, 0.0, 1.0}), ConfigWidgetKind::k_slider_float);
    EXPECT_EQ(widgetKindForField(StringField{nullptr}), ConfigWidgetKind::k_input_text);
    EXPECT_EQ(widgetKindForField(EnumField{nullptr, {}}), ConfigWidgetKind::k_combo);
    EXPECT_EQ(widgetKindForField(ColorField{nullptr, nullptr, nullptr}),
              ConfigWidgetKind::k_color_edit);
    EXPECT_EQ(widgetKindForField(BindingField{nullptr}), ConfigWidgetKind::k_keybind_capture);
}

// Every row in the real descriptor table maps to a widget kind; the switch
// below has no default case, so a FieldSpec alternative added without a
// mapping fails to COMPILE rather than silently falling through.
TEST(ConfigMenuWidgetKindTest, CoversEveryRealDescriptor) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        switch (widgetKindForField(field.spec)) {
            case ConfigWidgetKind::k_slider_int:
            case ConfigWidgetKind::k_checkbox:
            case ConfigWidgetKind::k_slider_float:
            case ConfigWidgetKind::k_input_text:
            case ConfigWidgetKind::k_combo:
            case ConfigWidgetKind::k_color_edit:
            case ConfigWidgetKind::k_keybind_capture:
                break;
        }
    }
    SUCCEED();
}

TEST(ConfigMenuWidgetKindTest, BindOpenMenuIsAKeybindField) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "bind_open_menu") continue;
        EXPECT_EQ(field.section, ConfigSection::k_input);
        EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_keybind_capture);
        return;
    }
    FAIL() << "bind_open_menu missing from the descriptor table";
}

// The mouse sensitivity pair sits in the input domain and renders as sliders,
// so the descriptor min/max double as the drag range.
TEST(ConfigMenuWidgetKindTest, MouseSensitivityFieldsAreInputDomainSliders) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "mouse_dpi") {
            ++found;
            EXPECT_EQ(field.section, ConfigSection::k_input);
            EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_slider_int);
        } else if (field.key == "mouse_cm_per_360") {
            ++found;
            EXPECT_EQ(field.section, ConfigSection::k_input);
            EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_slider_float);
        }
    }
    EXPECT_EQ(found, 2);
}

// The FOV mouse-scaling tick is a plain input-domain checkbox in the settings menu and a plain
// bool in the browser panel's schema.
TEST(ConfigMenuWidgetKindTest, MouseFovScalingIsACheckboxInTheMenuAndTheSchema) {
    bool found = false;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "mouse_fov_scaling") continue;
        found = true;
        EXPECT_EQ(field.section, ConfigSection::k_input);
        EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_checkbox);
        EXPECT_TRUE(fieldShownInMenu(field, /*show_advanced=*/false));
    }
    ASSERT_TRUE(found) << "mouse_fov_scaling missing from the descriptor table";

    std::string const schema = configSchemaJson();
    std::size_t const pos = schema.find("\"key\":\"mouse_fov_scaling\"");
    ASSERT_NE(pos, std::string::npos) << schema;
    std::size_t const next = schema.find("\"key\":\"", pos + 1);
    std::string const entry =
        schema.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
    EXPECT_NE(entry.find("\"kind\":\"bool\""), std::string::npos) << entry;
    EXPECT_EQ(entry.find("\"hidden\":true"), std::string::npos) << entry;
}

// "save as" defaults to the currently-selected config name when the user
// hasn't typed one: selecting `myname` then hitting save overwrites `myname`
// without retyping it.
TEST(ConfigMenuSaveAsNameTest, EmptyTextFallsBackToActiveName) {
    EXPECT_EQ(resolveSaveAsName("", "myname"), "myname");
}

TEST(ConfigMenuSaveAsNameTest, TypedTextWins) {
    EXPECT_EQ(resolveSaveAsName("othername", "myname"), "othername");
}

TEST(ConfigMenuSaveAsNameTest, BothEmptyStaysEmpty) { EXPECT_EQ(resolveSaveAsName("", ""), ""); }

// master_volume_percent applies live with the rest of the sound domain. It is an
// INT slider in whole percent: a [0,1] float made the menu's drag widget snap
// between silent and full.
TEST(ConfigMenuFieldAppliesLiveTest, MasterVolumeIsLiveInTheSoundSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "master_volume_percent") continue;
        EXPECT_EQ(field.section, ConfigSection::k_sound);
        EXPECT_TRUE(fieldAppliesLive(field));
        EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_slider_int);
        return;
    }
    FAIL() << "master_volume_percent missing from the descriptor table";
}

// All five fov_* fields apply live, despite living in the partly restart-only
// `game` domain.
TEST(ConfigMenuFieldAppliesLiveTest, AllFiveFovFieldsAreLive) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_game || !field.key.starts_with("fov_")) continue;
        ++found;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 5);
}

TEST(ConfigMenuFieldAppliesLiveTest, AutoCloseSpawnScreenIsLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "auto_close_spawn_screen") continue;
        EXPECT_EQ(field.section, ConfigSection::k_game);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "auto_close_spawn_screen missing from the descriptor table";
}

// window_mode is live despite living in the otherwise restart-only
// `graphics` domain -- re-applied to the live SDL_Window* the moment it changes and written
// back to the active graphics config (app/window_mode_apply.hpp, fieldAppliesLive's own \detail).
TEST(ConfigMenuFieldAppliesLiveTest, WindowModeIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "window_mode") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "window_mode missing from the descriptor table";
}

// suit_model is live despite the graphics section (read off `config`
// into every frame's scene, fieldAppliesLive's own \detail).
TEST(ConfigMenuFieldAppliesLiveTest, SuitModelIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "suit_model") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "suit_model missing from the descriptor table";
}

// body_motion is read off `config` into every frame's scene, so it is live
// despite the graphics section (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, BodyMotionIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "body_motion") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "body_motion missing from the descriptor table";
}

// death_debris is read off `config` into every frame's scene, so it is live
// despite the graphics section (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, DeathDebrisIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "death_debris") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "death_debris missing from the descriptor table";
}

// glow_percent is read off `config` into every frame's scene, so it is live
// despite the graphics section (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, GlowPercentIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "glow_percent") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "glow_percent missing from the descriptor table";
}

// bounds_grid_distance_m is listed among the live graphics fields (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, BoundsGridDistanceIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "bounds_grid_distance_m") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "bounds_grid_distance_m missing from the descriptor table";
}

// local_lights is listed among the live graphics fields (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, LocalLightsIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "local_lights") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "local_lights missing from the descriptor table";
}

// first_person_tilt_percent is read off `config` into every frame's
// scene: a live game field, shown without the advanced tick.
TEST(ConfigMenuFieldAppliesLiveTest, FirstPersonTiltPercentIsALivePlainGameField) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "first_person_tilt_percent") continue;
        EXPECT_EQ(field.section, ConfigSection::k_game);
        EXPECT_TRUE(fieldAppliesLive(field));
        EXPECT_TRUE(fieldShownInMenu(field, false));
        return;
    }
    FAIL() << "first_person_tilt_percent missing from the descriptor table";
}

// The config's suit_model choices and render::suitModelToken spell the same words, in the
// SuitModel order (render/suit_model.hpp: config and render may not depend on each other, so the
// app keeps the two spellings in step).
TEST(SuitModelTokensTest, ConfigChoicesAreTheRenderTokensInOrder) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "suit_model") continue;
        EnumField const* const enum_field = std::get_if<EnumField>(&field.spec);
        ASSERT_NE(enum_field, nullptr);
        std::vector<std::string_view> const expected = {
            render::suitModelToken(render::SuitModel::k_body),
            render::suitModelToken(render::SuitModel::k_capsule),
            render::suitModelToken(render::SuitModel::k_mesh)};
        EXPECT_EQ(enum_field->choices, expected);
        return;
    }
    FAIL() << "suit_model missing from the descriptor table";
}

// self_view is read off `config` into every frame's scene, so it is live despite the graphics
// section (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, SelfViewIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "self_view") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "self_view missing from the descriptor table";
}

// The config's self_view choices and render::selfViewToken spell the same words, in the
// SelfView order (render/self_view.hpp: config and render may not depend on each other).
TEST(SelfViewTokensTest, ConfigChoicesAreTheRenderTokensInOrder) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "self_view") continue;
        EnumField const* const enum_field = std::get_if<EnumField>(&field.spec);
        ASSERT_NE(enum_field, nullptr);
        std::vector<std::string_view> const expected = {
            render::selfViewToken(render::SelfView::k_none),
            render::selfViewToken(render::SelfView::k_low),
            render::selfViewToken(render::SelfView::k_med),
            render::selfViewToken(render::SelfView::k_high)};
        EXPECT_EQ(enum_field->choices, expected);
        return;
    }
    FAIL() << "self_view missing from the descriptor table";
}

// The five fov_* fields are another live exception in the otherwise restart-only
// `graphics` domain (read off `config` each frame at the view site, shell/fov_input.hpp).
// window_mode is the domain's other live exception (re-applied to the
// live SDL_Window* the moment it changes, app/window_mode_apply.hpp).
// suit_model is read off `config` into every frame's scene; body_motion,
// death_debris, first_person_tilt_percent and self_view likewise.
TEST(ConfigMenuFieldAppliesLiveTest, TheCueSoundPercentsAreLive) {
    std::set<std::string_view> const live = {"hit_sound_percent", "hit_confirm_sound_percent",
                                             "getting_hit_sound_percent",
                                             "voice_line_sound_percent"};
    std::size_t seen = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!live.contains(field.key)) continue;
        ++seen;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(seen, live.size());
}

// vsync and the frame cap are read every frame by the render loop, so both are live despite the
// graphics section (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, VsyncAndMaxRenderFpsAreLiveDespiteGraphicsSection) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "vsync" && field.key != "max_render_fps") continue;
        ++found;
        EXPECT_EQ(field.section, ConfigSection::k_graphics) << field.key;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 2);
}

TEST(ConfigMenuFieldAppliesLiveTest, OtherGraphicsFieldsAreNotLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_graphics) continue;
        if (field.key == "window_mode") continue;
        if (field.key == "suit_model") continue;
        if (field.key == "body_motion") continue;
        if (field.key == "death_debris") continue;
        if (field.key == "glow_percent") continue;
        if (field.key == "local_lights") continue;
        if (field.key == "bounds_grid_distance_m") continue;
        if (field.key == "self_view") continue;
        if (field.key == "vsync") continue;
        if (field.key == "max_render_fps") continue;
        if (field.key == "screenshot_dir") continue;
        EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
    }
}

TEST(ConfigMenuFieldAppliesLiveTest, RenderModeAndWindowWidthNeedARelaunch) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "render_mode" && field.key != "window_width") continue;
        ++found;
        EXPECT_EQ(field.section, ConfigSection::k_graphics) << field.key;
        EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 2);
}

TEST(ConfigMenuFieldAppliesLiveTest, SoundExceptVoicePackAndWholeRecordingDomainAreLive) {
    int sound = 0;
    int recording = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_sound) {
            if (field.key == "voice_pack") continue;
            ++sound;
        } else if (field.section == ConfigSection::k_recording) {
            ++recording;
        } else {
            continue;
        }
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_GT(sound, 0);
    EXPECT_GT(recording, 0);
}

// The game domain is live except view_mode, the view the game starts in.
TEST(ConfigMenuFieldAppliesLiveTest, GameDomainIsLiveExceptViewMode) {
    bool saw_live = false;
    bool saw_restart = false;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_game) continue;
        bool const restart = field.key == "view_mode";
        EXPECT_EQ(fieldAppliesLive(field), !restart) << field.key;
        (restart ? saw_restart : saw_live) = true;
    }
    EXPECT_TRUE(saw_live);
    EXPECT_TRUE(saw_restart);
}

// respawn_delay_s is a `server` domain live exception, same shape as window_mode's
// `graphics` exception: local play and a listen-host
// read it off `config` at confirm time (app/main.cpp), even though the rest
// of `server` needs a restart/rejoin to take effect.
TEST(ConfigMenuFieldAppliesLiveTest, RespawnDelayIsLiveDespiteServerSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "respawn_delay_s") continue;
        EXPECT_EQ(field.section, ConfigSection::k_server);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "respawn_delay_s missing from the descriptor table";
}

// spawn_reservation_distance_m is read live at confirm time the same way (rules/spawn_select.hpp
// via app/main.cpp's session_reservation_distance_mm), so it is the `server` domain's other live
// exception.
TEST(ConfigMenuFieldAppliesLiveTest, SpawnReservationDistanceIsLiveDespiteServerSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "spawn_reservation_distance_m") continue;
        EXPECT_EQ(field.section, ConfigSection::k_server);
        EXPECT_TRUE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "spawn_reservation_distance_m missing from the descriptor table";
}

TEST(ConfigMenuFieldAppliesLiveTest, OtherServerFieldsAreNotLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_server) continue;
        if (field.key == "respawn_delay_s" || field.key == "spawn_reservation_distance_m") continue;
        EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
    }
}

// hud_element_* and spectator_element_* edits apply live in the running game (main.cpp re-reads the
// active hud file and reparses it into the layout about once a second regardless, but the in-game
// HUD tab's own edits must not wait for that poll).
TEST(ConfigMenuFieldAppliesLiveTest, WholeHudDomainIsLive) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_hud) continue;
        ++found;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 128) << "expected all 64 hud_element_* and all 64 spectator_element_* fields";
}

TEST(ConfigMenuFieldAppliesLiveTest, WholeInputAndPlayerDomainsAreLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input && field.section != ConfigSection::k_player) {
            continue;
        }
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
}

// -- feedConfigMenuEvent: mouse-wheel capture --

SDL_Event wheelEvent(float y, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = y;
    event.wheel.direction = direction;
    return event;
}

TEST(ConfigMenuCaptureWheelTest, PositiveYAssignsMouseWheelUpAndEndsCapture) {
    ConfigMenuState menu;
    menu.capturing = std::make_pair(std::string("bind_open_menu"), 0);
    GameConfig config;
    EXPECT_TRUE(feedConfigMenuEvent(&menu, &config, wheelEvent(1.0f)));
    EXPECT_EQ(config.bind_open_menu.primary, "Mouse Wheel Up");
    EXPECT_FALSE(menu.capturing.has_value());
}

TEST(ConfigMenuCaptureWheelTest, NegativeYAssignsMouseWheelDownAndEndsCapture) {
    ConfigMenuState menu;
    menu.capturing = std::make_pair(std::string("bind_open_menu"), 0);
    GameConfig config;
    EXPECT_TRUE(feedConfigMenuEvent(&menu, &config, wheelEvent(-1.0f)));
    EXPECT_EQ(config.bind_open_menu.primary, "Mouse Wheel Down");
    EXPECT_FALSE(menu.capturing.has_value());
}

// SDL_MOUSEWHEEL_FLIPPED inverts the sign before the up/down decision, so the
// same raw y = +1 that means "up" when SDL_MOUSEWHEEL_NORMAL means "down"
// once flipped.
TEST(ConfigMenuCaptureWheelTest, FlippedDirectionInvertsWhichNameAPositiveYAssigns) {
    ConfigMenuState menu;
    menu.capturing = std::make_pair(std::string("bind_open_menu"), 0);
    GameConfig config;
    EXPECT_TRUE(feedConfigMenuEvent(&menu, &config, wheelEvent(1.0f, SDL_MOUSEWHEEL_FLIPPED)));
    EXPECT_EQ(config.bind_open_menu.primary, "Mouse Wheel Down");
}

TEST(ConfigMenuCaptureWheelTest, ZeroYIsIgnoredAndCaptureContinues) {
    ConfigMenuState menu;
    menu.capturing = std::make_pair(std::string("bind_open_menu"), 0);
    GameConfig config;
    std::string const before = config.bind_open_menu.primary;
    EXPECT_FALSE(feedConfigMenuEvent(&menu, &config, wheelEvent(0.0f)));
    EXPECT_EQ(config.bind_open_menu.primary, before);
    EXPECT_TRUE(menu.capturing.has_value());
}

TEST(ConfigMenuCaptureWheelTest, WheelEventWhenNothingIsCapturingReturnsFalse) {
    ConfigMenuState menu;  // capturing left at nullopt
    GameConfig config;
    std::string const before = config.bind_open_menu.primary;
    EXPECT_FALSE(feedConfigMenuEvent(&menu, &config, wheelEvent(1.0f)));
    EXPECT_EQ(config.bind_open_menu.primary, before);
}

// -- saveConfigDomain (the tutorial's completion write and the
// in-game menu's "save as" both go through it) --------------------------------------------

std::string tempConfigMenuDir(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return dir;
}

std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream out;
    out << file.rdbuf();
    return out.str();
}

TEST(SaveConfigDomainTest, WritesOnlyThatDomainsFieldsAndCreatesTheDirectory) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_creates_dir");
    ASSERT_FALSE(std::filesystem::exists(dir));

    GameConfig config;
    config.tutorial_completed = true;
    config.player_name = "Save Domain Enjoyer";
    config.window_width = 1600;  // graphics domain -- must not leak into the player file

    saveConfigDomain(dir, ConfigSection::k_player, "myset", config);

    std::string const path = dir + "/" + domainFileName("myset", ConfigSection::k_player);
    ASSERT_TRUE(std::filesystem::exists(path));
    std::string const text = readFile(path);
    EXPECT_NE(text.find("tutorial_completed = true"), std::string::npos) << text;
    EXPECT_NE(text.find("player_name = Save Domain Enjoyer"), std::string::npos) << text;
    EXPECT_EQ(text.find("window_width"), std::string::npos) << text;
}

TEST(SaveConfigDomainTest, WrittenFileRoundTripsThroughParseGameConfigDomain) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_round_trip");
    GameConfig config;
    config.tutorial_completed = true;
    saveConfigDomain(dir, ConfigSection::k_player, "myset", config);

    std::string const path = dir + "/" + domainFileName("myset", ConfigSection::k_player);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_player, readFile(path));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty()) << (result.warnings.empty() ? "" : result.warnings[0]);
    EXPECT_TRUE(result.config.tutorial_completed);
}

TEST(SaveConfigDomainTest, OverwritesAnExistingFileForTheSameNameAndDomain) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_overwrites");
    GameConfig first;
    first.tutorial_completed = false;
    saveConfigDomain(dir, ConfigSection::k_player, "myset", first);

    GameConfig second;
    second.tutorial_completed = true;
    saveConfigDomain(dir, ConfigSection::k_player, "myset", second);

    std::string const path = dir + "/" + domainFileName("myset", ConfigSection::k_player);
    DomainParseResult const result = parseGameConfigDomain(ConfigSection::k_player, readFile(path));
    EXPECT_TRUE(result.config.tutorial_completed);
}

TEST(SaveConfigDomainTest, ProtectedDefaultNameWritesNothing) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_protected");
    std::filesystem::create_directories(dir);
    GameConfig config;
    config.player_name = "Overwriter";
    for (ConfigSection const domain : allConfigSections()) {
        saveConfigDomain(dir, domain, std::string(k_protected_config_name), config);
        EXPECT_FALSE(std::filesystem::exists(dir + "/" + domainFileName("default", domain)))
            << configSectionName(domain);
    }

    // An existing default file keeps its content.
    std::string const path = dir + "/" + domainFileName("default", ConfigSection::k_player);
    std::ofstream(path) << "player_name = sentinel\n";
    saveConfigDomain(dir, ConfigSection::k_player, "default", config);
    EXPECT_EQ(readFile(path), "player_name = sentinel\n");
}

TEST(SaveConfigDomainTest, TutorialLoadoutsWriteNothing) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_tutorial");
    std::filesystem::create_directories(dir);
    std::string const name(k_tutorial_loadouts_name);
    std::string const path = dir + "/" + domainFileName(name, ConfigSection::k_loadouts);
    std::ofstream(path) << "loadout_1_name = sentinel\n";
    GameConfig config;
    config.loadout_1_name = "Overwriter";
    saveConfigDomain(dir, ConfigSection::k_loadouts, name, config);
    EXPECT_EQ(readFile(path), "loadout_1_name = sentinel\n");
}

// -- loadoutHintText --------------------------------------------------

TEST(ConfigMenuLoadoutHintTextTest, NamesTheConfiguredPrimaryBinding) {
    GameConfig config;
    config.bind_loadout_screen.primary = "N";
    EXPECT_EQ(loadoutHintText(config), "Raw loadout fields. Edit them in the loadout screen (N).");
}

TEST(ConfigMenuLoadoutHintTextTest, NamesADifferentConfiguredPrimaryBinding) {
    GameConfig config;
    config.bind_loadout_screen.primary = "F6";
    EXPECT_EQ(loadoutHintText(config), "Raw loadout fields. Edit them in the loadout screen (F6).");
}

// An empty primary binding falls back to the literal word "unbound", per loadoutHintText's own
// \brief -- not the empty string itself.
TEST(ConfigMenuLoadoutHintTextTest, EmptyPrimaryBindingFallsBackToTheWordUnbound) {
    GameConfig config;
    config.bind_loadout_screen.primary = "";
    EXPECT_EQ(loadoutHintText(config),
              "Raw loadout fields. Edit them in the loadout screen (unbound).");
}

TEST(SaveConfigDomainTest, NeverDisturbsADifferentDomainsFileForTheSameName) {
    std::string const dir = tempConfigMenuDir("config_menu_save_domain_leaves_other_domains");
    std::filesystem::create_directories(dir);
    std::string const graphics_path =
        dir + "/" + domainFileName("myset", ConfigSection::k_graphics);
    {
        GameConfig marker;
        marker.window_width = 999;
        std::ofstream(graphics_path)
            << serializeGameConfigDomain(ConfigSection::k_graphics, marker);
    }

    GameConfig player_edit;
    player_edit.player_name = "Someone Else";
    saveConfigDomain(dir, ConfigSection::k_player, "myset", player_edit);

    DomainParseResult const graphics_after =
        parseGameConfigDomain(ConfigSection::k_graphics, readFile(graphics_path));
    EXPECT_EQ(graphics_after.config.window_width, 999)
        << "saveConfigDomain(k_player, ...) must not touch the graphics domain's file";
}

// -- fieldShownInMenu and the advanced options tick --------------------

FieldDescriptor const& descriptorFor(std::string_view key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == key) return field;
    }
    ADD_FAILURE() << "no descriptor " << key;
    return fieldDescriptors().front();
}

TEST(ConfigMenuFieldShownTest, HiddenFieldIsNeverShown) {
    FieldDescriptor const& uid = descriptorFor("player_uid");
    EXPECT_FALSE(fieldShownInMenu(uid, false));
    EXPECT_FALSE(fieldShownInMenu(uid, true));
}

TEST(ConfigMenuFieldShownTest, AdvancedFieldShowsOnlyWithTheTick) {
    FieldDescriptor const& glow = descriptorFor("glow_percent");
    EXPECT_FALSE(fieldShownInMenu(glow, false));
    EXPECT_TRUE(fieldShownInMenu(glow, true));
}

TEST(ConfigMenuFieldShownTest, PlainGraphicsFieldAlwaysShows) {
    FieldDescriptor const& mode = descriptorFor("window_mode");
    EXPECT_TRUE(fieldShownInMenu(mode, false));
    EXPECT_TRUE(fieldShownInMenu(mode, true));
}

TEST(ConfigMenuFieldShownTest, HudElementLineShowsOnlyWithTheTick) {
    FieldDescriptor const& line = descriptorFor("hud_element_1");
    EXPECT_FALSE(fieldShownInMenu(line, false));
    EXPECT_TRUE(fieldShownInMenu(line, true));
}

TEST(ConfigMenuFieldShownTest, LoadoutLineShowsOnlyWithTheTick) {
    FieldDescriptor const& line = descriptorFor("loadout_1_name");
    EXPECT_FALSE(fieldShownInMenu(line, false));
    EXPECT_TRUE(fieldShownInMenu(line, true));
}

TEST(ConfigMenuFieldShownTest, RuleHoldsForEveryDescriptor) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        bool const raw_line =
            field.section == ConfigSection::k_hud || field.section == ConfigSection::k_loadouts;
        EXPECT_EQ(fieldShownInMenu(field, true), !field.hidden) << field.key;
        EXPECT_EQ(fieldShownInMenu(field, false), !field.hidden && !field.advanced && !raw_line)
            << field.key;
    }
}

TEST(ConfigMenuStateTest, AdvancedTickDefaultsOffAndSurvivesReopen) {
    ConfigMenuState menu;
    EXPECT_FALSE(menu.show_advanced);
    menu.show_advanced = true;
    std::string const dir = tempConfigMenuDir("config_menu_advanced_survives_reopen");
    std::filesystem::create_directories(dir);
    openConfigMenu(&menu, dir);
    EXPECT_TRUE(menu.show_advanced);
}

std::map<std::string, std::string> snapshotConfigDir(std::string const& dir) {
    std::map<std::string, std::string> files;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        files[entry.path().filename().string()] = readFile(entry.path().string());
    }
    return files;
}

// A menu over `dir` with every domain on "default" and seeded default.<domain>.cfg files.
ConfigMenuState defaultGuardMenu(std::string const& dir, GameConfig const& defaults) {
    std::filesystem::create_directories(dir);
    for (ConfigSection const domain : allConfigSections()) {
        std::ofstream(dir + "/" + domainFileName("default", domain))
            << serializeGameConfigDomain(domain, defaults);
    }
    ConfigMenuState menu;
    menu.config_dir = dir;
    for (ConfigSection const domain : allConfigSections())
        menu.active_selection[domain] = "default";
    return menu;
}

TEST(CommitSaveAsPromptTest, RejectsProtectedAndInvalidNamesWritingNothing) {
    std::string const dir = tempConfigMenuDir("config_menu_commit_rejects");
    GameConfig const defaults;
    ConfigMenuState menu = defaultGuardMenu(dir, defaults);
    GameConfig changed;
    changed.window_width = defaults.window_width + 64;
    auto const before = snapshotConfigDir(dir);

    for (char const* bad : {"default", "Bad Name!", ""}) {
        menu.save_prompt = SaveAsPrompt{{ConfigSection::k_graphics}, bad, ""};
        EXPECT_FALSE(commitSaveAsPrompt(&menu, changed)) << bad;
        ASSERT_TRUE(menu.save_prompt.has_value()) << bad;
        EXPECT_FALSE(menu.save_prompt->error.empty()) << bad;
        EXPECT_EQ(snapshotConfigDir(dir), before) << bad;
    }
}

TEST(CommitSaveAsPromptTest, RejectsTheTutorialNameForTheLoadoutsWritingNothing) {
    std::string const dir = tempConfigMenuDir("config_menu_commit_rejects_tutorial");
    GameConfig const defaults;
    ConfigMenuState menu = defaultGuardMenu(dir, defaults);
    GameConfig changed;
    changed.loadout_1_name = "Changed";
    auto const before = snapshotConfigDir(dir);

    std::string const name(k_tutorial_loadouts_name);
    menu.save_prompt =
        SaveAsPrompt{{ConfigSection::k_graphics, ConfigSection::k_loadouts}, name, ""};
    EXPECT_FALSE(commitSaveAsPrompt(&menu, changed));
    ASSERT_TRUE(menu.save_prompt.has_value());
    EXPECT_EQ(menu.save_prompt->error, name + " is read-only; choose another name");
    EXPECT_EQ(snapshotConfigDir(dir), before);
}

TEST(CommitSaveAsPromptTest, ValidNameWritesThePromptDomainsOnly) {
    std::string const dir = tempConfigMenuDir("config_menu_commit_valid");
    GameConfig const defaults;
    ConfigMenuState menu = defaultGuardMenu(dir, defaults);
    menu.active_selection[ConfigSection::k_player] = "mine";

    GameConfig changed;
    changed.window_width = defaults.window_width + 64;               // prompt domain
    changed.player_name = "Mine Holder";                             // not in prompt
    changed.hud_element_4 = "type=fps anchor=top-left offset=8,28";  // not in prompt
    menu.save_prompt = SaveAsPrompt{{ConfigSection::k_graphics}, "foo", ""};
    auto const before = snapshotConfigDir(dir);

    EXPECT_TRUE(commitSaveAsPrompt(&menu, changed));
    EXPECT_FALSE(menu.save_prompt.has_value());

    auto const after = snapshotConfigDir(dir);
    std::string const foo_graphics = domainFileName("foo", ConfigSection::k_graphics);
    ASSERT_TRUE(after.contains(foo_graphics));
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_graphics, after.at(foo_graphics))
                  .config.window_width,
              changed.window_width);
    EXPECT_FALSE(after.contains(domainFileName("mine", ConfigSection::k_player)));
    EXPECT_FALSE(after.contains(domainFileName("foo", ConfigSection::k_hud)));
    for (ConfigSection const domain : allConfigSections()) {
        std::string const file = domainFileName("default", domain);
        EXPECT_EQ(after.at(file), before.at(file)) << file;
    }

    std::map<ConfigSection, std::string> const active = readActiveSelection(dir);
    EXPECT_EQ(active.at(ConfigSection::k_graphics), "foo");
    EXPECT_EQ(active.at(ConfigSection::k_player), "mine");
    EXPECT_EQ(menu.active_selection.at(ConfigSection::k_graphics), "foo");
    std::vector<ConfigSection> const unsaved = unsavedDomains(changed, menu.saved);
    EXPECT_EQ(std::ranges::find(unsaved, ConfigSection::k_graphics), unsaved.end());

    auto const& names = menu.discovered_names[ConfigSection::k_graphics];
    EXPECT_NE(std::find(names.begin(), names.end(), "foo"), names.end());
}

// -- The quit confirm ------------------------------------------------

TEST(QuitConfirmTextTest, NotHostingAsksOnly) {
    EXPECT_EQ(quitConfirmText(false, {}), "Quit the game?");
}

TEST(QuitConfirmTextTest, HostingAlsoWarnsAboutDroppedPlayers) {
    EXPECT_EQ(quitConfirmText(true, {}),
              "Quit the game?\nPlayers connected to you will be dropped.");
}

TEST(OpenConfigMenuTest, ClosesTheQuitConfirmAndKeepsHosting) {
    for (bool const hosting : {false, true}) {
        ConfigMenuState menu;
        menu.hosting = hosting;
        menu.quit_confirm_open = true;
        std::string const dir = tempConfigMenuDir("config_menu_quit_confirm_reopen");
        std::filesystem::create_directories(dir);
        openConfigMenu(&menu, dir);
        EXPECT_FALSE(menu.quit_confirm_open);
        EXPECT_EQ(menu.hosting, hosting);
    }
}

// The UI scale is fixed at launch: fieldAppliesLive's \detail lists it among the graphics keys that
// need a relaunch.
TEST(ConfigMenuFieldAppliesLiveTest, UiScalePercentNeedsARelaunch) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "ui_scale_percent") continue;
        EXPECT_FALSE(fieldAppliesLive(field));
        return;
    }
    FAIL() << "ui_scale_percent missing from the descriptor table";
}

// mesh_quality is read once when the renderer is created, so it needs a relaunch, and it is a
// plain graphics row (fieldAppliesLive's \detail).
TEST(ConfigMenuFieldAppliesLiveTest, MeshQualityNeedsARelaunchAndIsShownByDefault) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "mesh_quality") continue;
        EXPECT_FALSE(fieldAppliesLive(field));
        EXPECT_TRUE(fieldShownInMenu(field, false));
        return;
    }
    FAIL() << "mesh_quality missing from the descriptor table";
}

// The config's mesh_quality choices and its default spell render::meshQualityToken's words, in
// the MeshQuality order.
TEST(MeshQualityTokensTest, ConfigChoicesAreTheRenderTokensInOrder) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "mesh_quality") continue;
        EnumField const* const enum_field = std::get_if<EnumField>(&field.spec);
        ASSERT_NE(enum_field, nullptr);
        std::vector<std::string_view> const expected = {
            render::meshQualityToken(render::MeshQuality::k_high),
            render::meshQualityToken(render::MeshQuality::k_ultra)};
        EXPECT_EQ(enum_field->choices, expected);
        return;
    }
    FAIL() << "mesh_quality missing from the descriptor table";
}

// -- The live rule: every restart-only field is in the documented restart set --

TEST(ConfigMenuFieldAppliesLiveTest, EveryRestartFieldIsInTheDocumentedSet) {
    std::set<std::string_view> const restart = {"view_mode",        "window_width", "window_height",
                                                "ui_scale_percent", "render_mode",  "mesh_quality",
                                                "voice_pack"};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        bool const server_restart = field.section == ConfigSection::k_server &&
                                    field.key != "respawn_delay_s" &&
                                    field.key != "spawn_reservation_distance_m";
        bool const expected_live = !restart.contains(field.key) && !server_restart;
        EXPECT_EQ(fieldAppliesLive(field), expected_live) << field.key;
    }
}

TEST(ConfigMenuFieldAppliesLiveTest, NamedLiveFieldsOfMixedDomainsAreLive) {
    for (std::string_view const key : {"third_2_side_m", "spectator_fly_boost", "screenshot_dir",
                                       "window_mode", "respawn_delay_s"}) {
        EXPECT_TRUE(fieldAppliesLive(descriptorFor(key))) << key;
    }
}

TEST(ConfigMenuFieldAppliesLiveTest, NamedRestartFieldsAreNotLive) {
    for (std::string_view const key :
         {"view_mode", "window_width", "window_height", "ui_scale_percent", "render_mode",
          "mesh_quality", "game_mode"}) {
        EXPECT_FALSE(fieldAppliesLive(descriptorFor(key))) << key;
    }
}

TEST(ConfigMenuFieldAppliesLiveTest, VoicePackIsRestartOnlyWhileTheVoiceVolumeIsLive) {
    EXPECT_FALSE(fieldAppliesLive(descriptorFor("voice_pack")));
    EXPECT_TRUE(fieldAppliesLive(descriptorFor("voice_line_sound_percent")));
}

TEST(ConfigMenuFieldAppliesLiveTest, EveryFieldOfTheWhollyLiveDomainsIsLive) {
    std::set<ConfigSection> const live = {ConfigSection::k_input, ConfigSection::k_player,
                                          ConfigSection::k_hud, ConfigSection::k_recording,
                                          ConfigSection::k_loadouts};
    std::set<ConfigSection> seen;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!live.contains(field.section)) continue;
        seen.insert(field.section);
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(seen, live);
}

// -- unsavedDomains --------------------------------------------------

TEST(UnsavedDomainsTest, EqualConfigsHaveNoUnsavedDomain) {
    GameConfig const config;
    EXPECT_TRUE(unsavedDomains(config, config).empty());
}

TEST(UnsavedDomainsTest, OneGraphicsChangeListsOnlyGraphics) {
    GameConfig const saved;
    GameConfig config = saved;
    config.window_width = saved.window_width + 64;
    EXPECT_EQ(unsavedDomains(config, saved), std::vector<ConfigSection>{ConfigSection::k_graphics});
}

TEST(UnsavedDomainsTest, SeveralChangedDomainsFollowAllConfigSectionsOrder) {
    GameConfig const saved;
    GameConfig config = saved;
    config.bind_open_menu.primary = saved.bind_open_menu.primary == "F9" ? "F8" : "F9";  // input
    config.respawn_delay_s = saved.respawn_delay_s + 1.0;                                // server
    std::vector<ConfigSection> expected;
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_input || domain == ConfigSection::k_server)
            expected.push_back(domain);
    }
    EXPECT_EQ(unsavedDomains(config, saved), expected);
    EXPECT_EQ(unsavedDomains(saved, config), expected);
}

// A value read back from its own serialization serializes the same (domainDiffers compares
// serializations), so a bit-level difference that does not survive serialization is not unsaved.
TEST(UnsavedDomainsTest, AChangeThatSerializesTheSameIsNotUnsaved) {
    GameConfig config;
    config.respawn_delay_s = 1.23456789012345678;
    DomainParseResult const parsed = parseGameConfigDomain(
        ConfigSection::k_server, serializeGameConfigDomain(ConfigSection::k_server, config));
    ASSERT_TRUE(parsed.ok());
    GameConfig round_trip = config;
    round_trip.respawn_delay_s = parsed.config.respawn_delay_s;
    ASSERT_NE(round_trip.respawn_delay_s, config.respawn_delay_s);
    EXPECT_TRUE(unsavedDomains(config, round_trip).empty());
}

// -- quitConfirmText with unsaved domains ----------------------------

TEST(QuitConfirmTextTest, UnsavedDomainsAreNamedInSpanOrder) {
    std::vector<ConfigSection> const unsaved = {ConfigSection::k_server, ConfigSection::k_graphics};
    EXPECT_EQ(quitConfirmText(false, unsaved),
              "Quit the game?\nUnsaved changes in: " +
                  std::string(configSectionName(ConfigSection::k_server)) + ", " +
                  std::string(configSectionName(ConfigSection::k_graphics)) +
                  ". Save them in their tabs first.");
}

TEST(QuitConfirmTextTest, HostingWithUnsavedHasAllThreeLines) {
    std::vector<ConfigSection> const unsaved = {ConfigSection::k_graphics};
    EXPECT_EQ(quitConfirmText(true, unsaved),
              "Quit the game?\nPlayers connected to you will be dropped.\nUnsaved changes in: " +
                  std::string(configSectionName(ConfigSection::k_graphics)) +
                  ". Save them in their tabs first.");
}

// -- openConfigMenu fills `saved` from the active files ---------------

// A named set "mine" for every domain with a non-default graphics and player value, active.cfg
// naming it for every domain.
void seedNamedSet(std::string const& dir) {
    std::filesystem::create_directories(dir);
    GameConfig config;
    config.window_width = GameConfig{}.window_width + 64;
    config.player_name = "Mine Holder";
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) {
        saveConfigDomain(dir, domain, "mine", config);
        selection[domain] = "mine";
    }
    writeActiveSelection(dir, selection);
}

TEST(OpenConfigMenuTest, SavedMatchesTheActiveFiles) {
    std::string const dir = tempConfigMenuDir("config_menu_open_fills_saved");
    seedNamedSet(dir);
    GameConfig const loaded = loadGameConfigFromDomains(dir);
    ConfigMenuState menu;
    openConfigMenu(&menu, dir);
    EXPECT_TRUE(unsavedDomains(loaded, menu.saved).empty());
    EXPECT_EQ(menu.saved.player_name, "Mine Holder");
}

TEST(OpenConfigMenuTest, AnEditAfterOpenListsItsDomain) {
    std::string const dir = tempConfigMenuDir("config_menu_open_then_edit");
    seedNamedSet(dir);
    GameConfig config = loadGameConfigFromDomains(dir);
    ConfigMenuState menu;
    openConfigMenu(&menu, dir);
    config.player_name = "Someone Else";
    EXPECT_EQ(unsavedDomains(config, menu.saved),
              std::vector<ConfigSection>{ConfigSection::k_player});
}

TEST(OpenConfigMenuTest, ADomainActiveCfgDoesNotNameReadsDefault) {
    std::string const dir = tempConfigMenuDir("config_menu_open_missing_domain");
    seedNamedSet(dir);
    // default.graphics.cfg holds a third width; active.cfg loses its graphics line.
    GameConfig default_graphics;
    default_graphics.window_width = GameConfig{}.window_width + 128;
    std::ofstream(dir + "/" + domainFileName("default", ConfigSection::k_graphics))
        << serializeGameConfigDomain(ConfigSection::k_graphics, default_graphics);
    std::string const active_path = dir + "/active.cfg";
    std::istringstream lines(readFile(active_path));
    std::string kept;
    for (std::string line; std::getline(lines, line);) {
        if (line.find(configSectionName(ConfigSection::k_graphics)) == std::string::npos)
            kept += line + "\n";
    }
    std::ofstream(active_path) << kept;
    ASSERT_EQ(readActiveSelection(dir).at(ConfigSection::k_graphics), "default");
    ASSERT_EQ(readActiveSelection(dir).at(ConfigSection::k_player), "mine");

    ConfigMenuState menu;
    openConfigMenu(&menu, dir);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, menu.saved, default_graphics));
    EXPECT_EQ(menu.saved.player_name, "Mine Holder");
}

TEST(OpenConfigMenuTest, AnActiveNameWithoutItsFileReadsDefaultLikeTheGameLoad) {
    std::string const dir = tempConfigMenuDir("config_menu_open_missing_named_file");
    seedNamedSet(dir);
    GameConfig default_graphics;
    default_graphics.window_width = GameConfig{}.window_width + 128;
    std::ofstream(dir + "/" + domainFileName("default", ConfigSection::k_graphics))
        << serializeGameConfigDomain(ConfigSection::k_graphics, default_graphics);
    std::filesystem::remove(dir + "/" + domainFileName("mine", ConfigSection::k_graphics));
    ASSERT_EQ(readActiveSelection(dir).at(ConfigSection::k_graphics), "mine");

    GameConfig const loaded = loadGameConfigFromDomains(dir);
    ConfigMenuState menu;
    openConfigMenu(&menu, dir);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, menu.saved, default_graphics));
    EXPECT_TRUE(unsavedDomains(loaded, menu.saved).empty());
}

TEST(RecordDomainSavedTest, CopiesOnlyThatDomainIntoSaved) {
    ConfigMenuState menu;
    menu.saved.player_name = "Kept";
    GameConfig on_disk;
    on_disk.window_width = GameConfig{}.window_width + 64;
    on_disk.player_name = "Not Copied";
    recordDomainSaved(&menu, ConfigSection::k_graphics, on_disk);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, menu.saved, on_disk));
    EXPECT_EQ(menu.saved.player_name, "Kept");
}

TEST(OpenConfigMenuTest, AMissingActiveFileGivesSchemaDefaults) {
    std::string const dir = tempConfigMenuDir("config_menu_open_missing_file");
    std::filesystem::create_directories(dir);
    ConfigMenuState menu;
    menu.saved.window_width = GameConfig{}.window_width + 64;
    openConfigMenu(&menu, dir);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, menu.saved, GameConfig{}));
}

TEST(OpenConfigMenuTest, KeepsSelectTab) {
    std::string const dir = tempConfigMenuDir("config_menu_open_keeps_select_tab");
    std::filesystem::create_directories(dir);
    ConfigMenuState menu;
    menu.select_tab = "graphics";
    openConfigMenu(&menu, dir);
    EXPECT_EQ(menu.select_tab, "graphics");
}

// -- commitSaveAsPrompt leaves other domains' files and saved state alone --

TEST(CommitSaveAsPromptTest, OtherDomainsFilesActiveNamesAndSavedAreUntouched) {
    std::string const dir = tempConfigMenuDir("config_menu_commit_other_domains");
    seedNamedSet(dir);
    ConfigMenuState menu;
    openConfigMenu(&menu, dir);
    GameConfig config = loadGameConfigFromDomains(dir);
    config.window_width += 8;        // prompt domain
    config.player_name = "Unsaved";  // not in the prompt
    auto const before = snapshotConfigDir(dir);
    menu.save_prompt = SaveAsPrompt{{ConfigSection::k_graphics}, "fresh", ""};

    ASSERT_TRUE(commitSaveAsPrompt(&menu, config));

    auto const after = snapshotConfigDir(dir);
    for (auto const& [file, text] : before) {
        if (file == "active.cfg") continue;
        ASSERT_TRUE(after.contains(file)) << file;
        EXPECT_EQ(after.at(file), text) << file;
    }
    for (auto const& [file, text] : after) {
        if (before.contains(file)) continue;
        EXPECT_EQ(file, domainFileName("fresh", ConfigSection::k_graphics));
    }
    std::map<ConfigSection, std::string> const active = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(active.at(domain), domain == ConfigSection::k_graphics ? "fresh" : "mine")
            << configSectionName(domain);
    }
    EXPECT_EQ(unsavedDomains(config, menu.saved),
              std::vector<ConfigSection>{ConfigSection::k_player});
}

TEST(MeshQualityTokensTest, TheConfigDefaultIsTheHighToken) {
    EXPECT_EQ(GameConfig{}.mesh_quality, render::meshQualityToken(render::MeshQuality::k_high));
}

// Smoke: the app's path from config text to the renderer's level.
TEST(MeshQualityTokensTest, AnUltraConfigLineReachesTheUltraLevel) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig("mesh_quality = ultra\n", &warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(render::meshQualityFromToken(config.mesh_quality), render::MeshQuality::k_ultra);
}

}  // namespace
}  // namespace unbound::app
