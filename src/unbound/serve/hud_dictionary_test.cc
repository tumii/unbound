/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"

// The configure page's HUD dictionary against its markup contract (the comment at the top of
// #hud-dictionary in config_page.html): the ids exist, every example line parses and together
// they name every type, every counterexample fails with the error printed after it.
namespace unbound::serve {
namespace {

using render::HudElement;
using render::HudParseError;

std::string const& page() {
    static std::string const k_page = [] {
        std::ifstream file("src/unbound/serve/config_page/config_page.html");
        std::ostringstream text;
        text << file.rdbuf();
        return text.str();
    }();
    return k_page;
}

// Decodes the four entities the contract allows inside the dictionary's pre elements.
std::string decode(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        bool matched = false;
        for (auto [ent, ch] : {std::pair{"&lt;", '<'}, std::pair{"&gt;", '>'},
                               std::pair{"&quot;", '"'}, std::pair{"&amp;", '&'}}) {
            std::string_view const e = ent;
            if (s.substr(i, e.size()) == e) {
                out += ch;
                i += e.size();
                matched = true;
                break;
            }
        }
        if (!matched) out += s[i++];
    }
    return out;
}

struct Pre {
    std::string body;   ///< entity-decoded
    std::string after;  ///< entity-decoded text of the next element after the pre
};

// Every `<pre class="<cls>">` body of the page, with the text of the element that follows it.
std::vector<Pre> pres(std::string_view cls) {
    std::string const open = "<pre class=\"" + std::string(cls) + "\">";
    std::vector<Pre> out;
    std::string const& p = page();
    for (std::size_t at = p.find(open); at != std::string::npos; at = p.find(open, at + 1)) {
        std::size_t const start = at + open.size();
        std::size_t const end = p.find("</pre>", start);
        if (end == std::string::npos) break;
        Pre pre{decode(std::string_view(p).substr(start, end - start)), ""};
        std::size_t const next_open = p.find('<', end + 6);
        std::size_t const next_text = p.find('>', next_open);
        std::size_t const next_close = p.find('<', next_text);
        if (next_open != std::string::npos && next_text != std::string::npos &&
            next_close != std::string::npos) {
            pre.after =
                decode(std::string_view(p).substr(next_text + 1, next_close - next_text - 1));
        }
        out.push_back(pre);
    }
    return out;
}

bool hasId(std::string_view id) {
    return page().find("id=\"" + std::string(id) + "\"") != std::string::npos;
}

// The type words of HudElementType, as the grammar's `type=` token spells them.
std::vector<std::string> const k_types = {
    "panel",         "bar",        "weapons",    "chat",       "fps",          "ping",
    "debug_vectors", "text",       "line",       "circle",     "keymap",       "minimap",
    "crosshair",     "score",      "compass",    "announce",   "eventlog",     "player_list",
    "timeline",      "transport",  "speed_dial", "voice_menu", "voice_timers", "queue",
    "banner",        "match_strip"};

// Every key parseHudElement's \detail and HudElement's members name.
std::vector<std::string> const k_keys = {
    "type",   "enabled", "anchor", "pivot",       "offset", "size",        "color",     "bg",
    "fill",   "border",  "font",   "orientation", "label",  "box",         "keys",      "name",
    "group",  "file",    "stat",   "text",        "from",   "to",          "thickness", "radius",
    "range",  "terrain", "shots",  "heading_up",  "set",    "team_border", "team_bg",   "team",
    "timers", "when",    "mirror", "extend"};

TEST(HudDictionaryPageTest, SwitchAndDictionaryIdsExist) {
    ASSERT_FALSE(page().empty()) << "config_page.html missing";
    EXPECT_TRUE(hasId("hud-kind-dictionary"));
    EXPECT_TRUE(hasId("hud-dictionary"));
}

TEST(HudDictionaryPageTest, EveryKeyHasARow) {
    for (std::string const& key : k_keys) EXPECT_TRUE(hasId("hud-key-" + key)) << key;
}

TEST(HudDictionaryPageTest, EveryTypeHasARow) {
    for (std::string const& type : k_types) EXPECT_TRUE(hasId("hud-type-" + type)) << type;
    // k_types names every HudElementType: the page's examples spell exactly its words and parse
    // to every enumerator of the contiguous enum.
    std::set<std::string> words;
    std::set<render::HudElementType> parsed_types;
    for (Pre const& ex : pres("hud-example")) {
        auto const parsed = render::parseHudElement(ex.body, 0);
        auto const* e = std::get_if<HudElement>(&parsed);
        if (e == nullptr) continue;
        parsed_types.insert(e->type);
        std::string_view const body = ex.body;
        if (body.starts_with("type=")) {
            words.insert(std::string(body.substr(5, body.find(' ') - 5)));
        }
    }
    EXPECT_EQ(parsed_types.size(),
              static_cast<std::size_t>(render::HudElementType::k_match_strip) + 1);
    EXPECT_EQ(words, std::set<std::string>(k_types.begin(), k_types.end()));
}

TEST(HudDictionaryPageTest, EveryExampleParsesAndTheExamplesCoverEveryType) {
    std::vector<Pre> const examples = pres("hud-example");
    ASSERT_FALSE(examples.empty());
    std::set<std::string> seen;
    for (Pre const& ex : examples) {
        auto const parsed = render::parseHudElement(ex.body, 0);
        if (auto const* err = std::get_if<HudParseError>(&parsed)) {
            ADD_FAILURE() << ex.body << " -> " << err->message;
            continue;
        }
        std::string_view const body = ex.body;
        ASSERT_TRUE(body.starts_with("type=")) << body;
        seen.insert(std::string(body.substr(5, body.find(' ') - 5)));
    }
    for (std::string const& type : k_types) EXPECT_TRUE(seen.contains(type)) << type;
}

// One example shows an element that exists only for the followed player's team.
TEST(HudDictionaryPageTest, AnExampleShowsAListOfTheFollowedPlayersTeam) {
    bool found = false;
    for (Pre const& ex : pres("hud-example")) {
        auto const parsed = render::parseHudElement(ex.body, 0);
        auto const* e = std::get_if<HudElement>(&parsed);
        found = found || (e != nullptr && e->type == render::HudElementType::k_player_list &&
                          e->team_follow && e->when == render::HudShowWhen::k_follow);
    }
    EXPECT_TRUE(found);
}

TEST(HudDictionaryPageTest, EveryCounterexampleFailsWithTheErrorPrintedAfterIt) {
    std::vector<Pre> const bad = pres("hud-counterexample");
    EXPECT_GE(bad.size(), 3u);
    for (Pre const& ce : bad) {
        auto const parsed = render::parseHudElement(ce.body, 0);
        auto const* err = std::get_if<HudParseError>(&parsed);
        if (err == nullptr) {
            ADD_FAILURE() << "parses but is listed as a counterexample: " << ce.body;
            continue;
        }
        EXPECT_EQ(ce.after, err->message) << ce.body;
    }
}

// Smoke: the page's minimap example, taken through the parser and serializer the configure page
// and the game share, comes back with all four minimap keys.
TEST(HudDictionaryPageTest, MinimapExampleReserializesWithAllFourMinimapKeys) {
    bool found = false;
    for (Pre const& ex : pres("hud-example")) {
        auto const parsed = render::parseHudElement(ex.body, 0);
        auto const* e = std::get_if<HudElement>(&parsed);
        if (e == nullptr || e->type != render::HudElementType::k_minimap) continue;
        found = true;
        std::string const s = render::serializeHudElement(*e);
        for (char const* key : {" range=", " terrain=", " shots=", " heading_up="}) {
            EXPECT_NE(s.find(key), std::string::npos) << key << " missing in " << s;
        }
    }
    EXPECT_TRUE(found);
}

}  // namespace
}  // namespace unbound::serve
