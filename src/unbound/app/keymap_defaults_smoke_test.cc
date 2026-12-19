/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"

// End to end through the app's own entry points: the shipped input file -> hudKeyLabels, held
// actions -> hudKeyLevelsFromActionLevels, both -> keymapCaps. Each cap carries the key the
// shipped layout binds to its action and lights only while that action is held.
namespace unbound {
namespace {

std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::string labelOf(GameConfig::Binding const& b) {
    return b.primary.empty() ? b.secondary : b.primary;
}

HudKeyLevels levelsHolding(InputAction action) {
    ActionLevels levels{};
    levels[static_cast<std::size_t>(action)] = true;
    return app::hudKeyLevelsFromActionLevels(levels);
}

// k_free draws the bound key big (`label`) and the action tag small (`key_name`); k_slice the
// reverse. Either way the cap of `tag` is found and its bound key returned through `key`.
render::Keycap const* capOfTag(std::vector<render::Keycap> const& caps, render::HudKeySet set,
                               std::string_view tag) {
    for (render::Keycap const& c : caps) {
        if ((set == render::HudKeySet::k_free ? c.key_name : c.label) == tag) return &c;
    }
    return nullptr;
}

std::string_view boundKeyOf(render::Keycap const& c, render::HudKeySet set) {
    return set == render::HudKeySet::k_free ? c.label : c.key_name;
}

TEST(KeymapDefaultsSmokeTest, ShippedLayoutCaptionsAndLightsTheCapsByEffect) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text);
    ASSERT_TRUE(parsed.ok());
    GameConfig const& config = parsed.config;
    HudKeyLabels const labels = app::hudKeyLabels(config);

    std::vector<HudKeyLevels> const frames = {levelsHolding(InputAction::k_down),
                                              levelsHolding(InputAction::k_ski),
                                              levelsHolding(InputAction::k_up_jump)};
    struct Expect {
        std::string_view tag;
        std::string key;
        std::size_t lit_frame;
    };
    std::vector<Expect> const expects = {
        {"DOWN", labelOf(config.bind_down), 0},
        {"SKI", labelOf(config.bind_ski), 1},
        {"UP", labelOf(config.bind_up_jump), 2},
        {"JUMP", labelOf(config.bind_up_jump), 2},
    };

    for (render::HudKeySet const set : {render::HudKeySet::k_free, render::HudKeySet::k_slice}) {
        for (std::size_t f = 0; f < frames.size(); ++f) {
            std::vector<render::Keycap> const caps = render::keymapCaps(set, frames[f], labels);
            for (Expect const& e : expects) {
                SCOPED_TRACE(std::string{e.tag} + " frame " + std::to_string(f));
                render::Keycap const* cap = capOfTag(caps, set, e.tag);
                ASSERT_NE(cap, nullptr);
                EXPECT_FALSE(e.key.empty());
                EXPECT_EQ(boundKeyOf(*cap, set), e.key);
                EXPECT_EQ(cap->lit, f == e.lit_frame);
            }
        }
    }

    // Under the shipped defaults UP and JUMP are the only two caps sharing a key name.
    std::vector<render::Keycap> const caps =
        render::keymapCaps(render::HudKeySet::k_free, HudKeyLevels{}, labels);
    std::map<std::string, std::vector<std::string>> tags_by_key;
    for (render::Keycap const& c : caps) {
        if (!c.label.empty()) tags_by_key[std::string{c.label}].emplace_back(c.key_name);
    }
    for (auto const& [key, tags] : tags_by_key) {
        if (key == labelOf(config.bind_up_jump)) {
            std::vector<std::string> sorted = tags;
            std::sort(sorted.begin(), sorted.end());
            EXPECT_EQ(sorted, (std::vector<std::string>{"JUMP", "UP"})) << key;
        } else {
            EXPECT_EQ(tags.size(), 1u) << key << " is on " << tags.size() << " caps";
        }
    }
}

// The shipped layout with the jet key moved onto bind_up_jet: the UP and JET caps carry that key
// and light while k_up_jet is held; JUMP keeps the shipped jump key and stays dark.
TEST(KeymapDefaultsSmokeTest, UpJetOnTheShippedJetKeyCaptionsAndLightsUpAndJet) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text);
    ASSERT_TRUE(parsed.ok());
    GameConfig config = parsed.config;
    std::string const jet_key = labelOf(config.bind_jet);
    ASSERT_FALSE(jet_key.empty());
    config.bind_up_jet = config.bind_jet;
    config.bind_jet = {"", ""};
    config.bind_up = {"", ""};
    config.bind_up_jump = {"", ""};
    HudKeyLabels const labels = app::hudKeyLabels(config);
    HudKeyLevels const held = levelsHolding(InputAction::k_up_jet);

    for (render::HudKeySet const set : {render::HudKeySet::k_free, render::HudKeySet::k_slice}) {
        std::vector<render::Keycap> const caps = render::keymapCaps(set, held, labels);
        for (std::string_view const tag : {"UP", "JET"}) {
            SCOPED_TRACE(tag);
            render::Keycap const* cap = capOfTag(caps, set, tag);
            ASSERT_NE(cap, nullptr);
            EXPECT_EQ(boundKeyOf(*cap, set), jet_key);
            EXPECT_TRUE(cap->lit);
        }
        render::Keycap const* jump = capOfTag(caps, set, "JUMP");
        if (jump != nullptr) EXPECT_FALSE(jump->lit);
    }
}

}  // namespace
}  // namespace unbound
