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
        if (field.key == "self_view") continue;
        if (field.key == "vsync") continue;
        if (field.key == "max_render_fps") continue;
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

TEST(ConfigMenuFieldAppliesLiveTest, WholeSoundAndRecordingDomainsAreLive) {
    int sound = 0;
    int recording = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_sound) {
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

// The game domain splits by key: colours, speed unit, kill-cam, auto-close of the spawn screen,
// tilt and FOV are live; view mode, third-person cameras and spectator flight need a relaunch.
TEST(ConfigMenuFieldAppliesLiveTest, GameDomainIsLiveExceptViewModeThirdAndSpectatorKeys) {
    bool saw_live = false;
    bool saw_restart = false;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_game) continue;
        bool const restart = field.key == "view_mode" || field.key.starts_with("third_") ||
                             field.key.starts_with("spectator_");
        EXPECT_EQ(fieldAppliesLive(field), !restart) << field.key;
        (restart ? saw_restart : saw_live) = true;
    }
    EXPECT_TRUE(saw_live);
    EXPECT_TRUE(saw_restart);
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key == "view_mode" || field.key == "third_2_side_m" ||
            field.key == "spectator_fly_boost") {
            EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
        }
        if (field.key == "speed_unit" || field.key == "kill_cam" || field.key == "color_scheme") {
            EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
        }
    }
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

// -- The default guard ---------------------------------------------

TEST(DomainSaveVerdictTest, NonProtectedNameAlwaysWrites) {
    GameConfig const defaults;
    GameConfig changed;
    changed.window_width = defaults.window_width + 64;
    EXPECT_EQ(domainSaveVerdict("myset", ConfigSection::k_graphics, changed, defaults),
              DomainSaveVerdict::k_write);
    EXPECT_EQ(domainSaveVerdict("myset", ConfigSection::k_graphics, defaults, defaults),
              DomainSaveVerdict::k_write);
}

TEST(DomainSaveVerdictTest, ProtectedNameUnchangedIsSkipped) {
    GameConfig const defaults;
    GameConfig changed;
    changed.window_width = defaults.window_width + 64;  // another domain: ignored for input
    EXPECT_EQ(domainSaveVerdict("default", ConfigSection::k_input, changed, defaults),
              DomainSaveVerdict::k_skip_unchanged);
}

TEST(DomainSaveVerdictTest, ProtectedNameChangedNeedsAName) {
    GameConfig const defaults;
    GameConfig changed;
    changed.window_width = defaults.window_width + 64;
    EXPECT_EQ(domainSaveVerdict("default", ConfigSection::k_graphics, changed, defaults),
              DomainSaveVerdict::k_needs_name);
}

TEST(ChangedProtectedDomainsTest, ListsChangedDomainsOnDefaultInSectionOrder) {
    GameConfig const defaults;
    GameConfig changed;
    changed.player_name = "Changed";
    changed.window_width = defaults.window_width + 64;
    changed.hud_element_4 = "type=fps anchor=top-left offset=8,28";
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "default";
    selection[ConfigSection::k_player] = "mine";  // changed, but not protected
    std::vector<ConfigSection> const expected = {ConfigSection::k_graphics, ConfigSection::k_hud};
    EXPECT_EQ(changedProtectedDomains(selection, changed, defaults), expected);
}

TEST(ChangedProtectedDomainsTest, AMissingDomainCountsAsDefault) {
    GameConfig const defaults;
    GameConfig changed;
    changed.window_width = defaults.window_width + 64;
    std::map<ConfigSection, std::string> const empty;
    std::vector<ConfigSection> const expected = {ConfigSection::k_graphics};
    EXPECT_EQ(changedProtectedDomains(empty, changed, defaults), expected);
}

TEST(ChangedProtectedDomainsTest, NothingChangedIsEmpty) {
    GameConfig const defaults;
    EXPECT_TRUE(changedProtectedDomains({}, defaults, defaults).empty());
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
        EXPECT_FALSE(commitSaveAsPrompt(&menu, changed, defaults)) << bad;
        ASSERT_TRUE(menu.save_prompt.has_value()) << bad;
        EXPECT_FALSE(menu.save_prompt->error.empty()) << bad;
        EXPECT_EQ(snapshotConfigDir(dir), before) << bad;
    }
}

TEST(CommitSaveAsPromptTest, ValidNameWritesPromptAndWriteDomainsOnly) {
    std::string const dir = tempConfigMenuDir("config_menu_commit_valid");
    GameConfig const defaults;
    ConfigMenuState menu = defaultGuardMenu(dir, defaults);
    menu.active_selection[ConfigSection::k_player] = "mine";  // a k_write domain

    GameConfig changed;
    changed.window_width = defaults.window_width + 64;               // prompt domain
    changed.player_name = "Mine Holder";                             // k_write domain
    changed.hud_element_4 = "type=fps anchor=top-left offset=8,28";  // k_needs_name, not in prompt
    menu.save_prompt = SaveAsPrompt{{ConfigSection::k_graphics}, "foo", ""};
    auto const before = snapshotConfigDir(dir);

    EXPECT_TRUE(commitSaveAsPrompt(&menu, changed, defaults));
    EXPECT_FALSE(menu.save_prompt.has_value());

    auto const after = snapshotConfigDir(dir);
    // The prompt domain is written under the new name and becomes active.
    std::string const foo_graphics = domainFileName("foo", ConfigSection::k_graphics);
    ASSERT_TRUE(after.contains(foo_graphics));
    EXPECT_EQ(parseGameConfigDomain(ConfigSection::k_graphics, after.at(foo_graphics))
                  .config.window_width,
              changed.window_width);
    // The non-protected active domain is written to its active file.
    std::string const mine_player = domainFileName("mine", ConfigSection::k_player);
    ASSERT_TRUE(after.contains(mine_player));
    EXPECT_EQ(
        parseGameConfigDomain(ConfigSection::k_player, after.at(mine_player)).config.player_name,
        "Mine Holder");
    // No default file changes; the un-prompted hud change goes nowhere.
    for (ConfigSection const domain : allConfigSections()) {
        std::string const file = domainFileName("default", domain);
        EXPECT_EQ(after.at(file), before.at(file)) << file;
    }
    EXPECT_FALSE(after.contains(domainFileName("foo", ConfigSection::k_hud)));

    std::map<ConfigSection, std::string> const active = readActiveSelection(dir);
    EXPECT_EQ(active.at(ConfigSection::k_graphics), "foo");
    EXPECT_EQ(active.at(ConfigSection::k_player), "mine");
    EXPECT_EQ(active.at(ConfigSection::k_hud), "default");
    EXPECT_EQ(active.at(ConfigSection::k_input), "default");
    EXPECT_EQ(menu.active_selection.at(ConfigSection::k_graphics), "foo");

    auto const& names = menu.discovered_names[ConfigSection::k_graphics];
    EXPECT_NE(std::find(names.begin(), names.end(), "foo"), names.end());
}

// -- The quit confirm ------------------------------------------------

TEST(QuitConfirmTextTest, NotHostingAsksOnly) {
    EXPECT_EQ(quitConfirmText(false), "Quit the game?");
}

TEST(QuitConfirmTextTest, HostingAlsoWarnsAboutDroppedPlayers) {
    EXPECT_EQ(quitConfirmText(true), "Quit the game?\nPlayers connected to you will be dropped.");
    EXPECT_EQ(quitConfirmText(true).rfind(quitConfirmText(false), 0), 0u);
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
