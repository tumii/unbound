#include "src/fpsz/app/config_menu.hpp"

#include "gtest/gtest.h"

// The field-kind -> widget-kind mapping, headless: no ImGui context needed
// since widgetKindForField only inspects the FieldSpec variant's alternative.
namespace fpsz::app {
namespace {

TEST(ConfigMenuWidgetKindTest, MapsEachFieldSpecAlternative) {
    EXPECT_EQ(widgetKindForField(IntField{nullptr, 0, 1}), ConfigWidgetKind::k_slider_int);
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
        EXPECT_EQ(field.section, ConfigSection::k_keys);
        EXPECT_EQ(widgetKindForField(field.spec), ConfigWidgetKind::k_keybind_capture);
        return;
    }
    FAIL() << "bind_open_menu missing from the descriptor table";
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

}  // namespace
}  // namespace fpsz::app
