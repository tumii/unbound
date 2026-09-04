#include "src/unbound/app/config_menu.hpp"

#include <string>
#include <utility>

#include "gtest/gtest.h"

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

// master_volume_percent must apply live despite living in the otherwise
// restart-only `graphics` domain (the other graphics fields -- window size,
// render backend, view mode -- still need a relaunch). It is an INT slider in
// whole percent: a [0,1] float made the menu's drag widget snap between silent
// and full.
TEST(ConfigMenuFieldAppliesLiveTest, MasterVolumeIsLiveDespiteGraphicsSection) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "master_volume_percent") continue;
        EXPECT_EQ(field.section, ConfigSection::k_graphics);
        EXPECT_TRUE(fieldAppliesLive(field));
        EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_slider_int);
        return;
    }
    FAIL() << "master_volume_percent missing from the descriptor table";
}

// PLAN-add-fov: all five fov_* fields apply live, despite living in the otherwise restart-only
// `graphics` domain.
TEST(ConfigMenuFieldAppliesLiveTest, AllFiveFovFieldsAreLive) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_graphics || !field.key.starts_with("fov_")) continue;
        ++found;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 5);
}

// PLAN-add-fov: the five fov_* fields are the other live exception in the otherwise restart-only
// `graphics` domain (read off `config` each frame at the view site, app/fov_input.hpp).
TEST(ConfigMenuFieldAppliesLiveTest, OtherGraphicsFieldsAreNotLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_graphics) continue;
        if (field.key == "master_volume_percent") continue;
        if (field.key.starts_with("fov_")) continue;
        EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
    }
}

// respawn_delay_s is the `server` domain's live exception, same shape as
// master_volume_percent's `graphics` exception: local play and a listen-host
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

TEST(ConfigMenuFieldAppliesLiveTest, OtherServerFieldsAreNotLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_server) continue;
        if (field.key == "respawn_delay_s") continue;
        EXPECT_FALSE(fieldAppliesLive(field)) << field.key;
    }
}

// hud_element_* edits apply live in the running game (main.cpp re-reads the active hud file and
// reparses it into the layout about once a second regardless, but the in-game HUD tab's own edits
// must not wait for that poll -- PLAN-hud-layout's "Edits in the in-game tab apply live").
TEST(ConfigMenuFieldAppliesLiveTest, WholeHudDomainIsLive) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_hud) continue;
        ++found;
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
    EXPECT_EQ(found, 64) << "expected all 64 hud_element_* fields";
}

TEST(ConfigMenuFieldAppliesLiveTest, WholeInputAndPlayerDomainsAreLive) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_input && field.section != ConfigSection::k_player) {
            continue;
        }
        EXPECT_TRUE(fieldAppliesLive(field)) << field.key;
    }
}

// -- feedConfigMenuEvent: mouse-wheel capture (PLAN-housekeep-config-files) --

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

}  // namespace
}  // namespace unbound::app
