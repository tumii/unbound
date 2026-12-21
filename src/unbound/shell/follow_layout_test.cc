/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_layout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"

namespace unbound::shell {
namespace {

using Team = std::optional<std::uint8_t>;

// No followed agent, every team class and the first value above the highest team.
std::vector<Team> const k_teams{
    std::nullopt, 0, 1, 2, render::k_hud_max_team, render::k_hud_max_team + 1};

render::HudLayout parsed(std::vector<std::string> const& lines) {
    std::array<std::string, 64> all;
    for (std::size_t i = 0; i < lines.size(); ++i) all.at(i) = lines[i];
    render::HudLayout layout = render::parseHudLayout(all);
    EXPECT_TRUE(layout.errors.empty());
    EXPECT_EQ(layout.elements.size(), lines.size());
    return layout;
}

std::string show(Team team) { return team ? std::to_string(*team) : "none"; }

// Element by element against resolveFollowElement; HudElement has no operator==, so elements
// compare by their serialized line, which carries `enabled` and the follow keys.
void expectResolved(render::HudLayout const& layout, Team team) {
    render::HudLayout const got = resolveFollowLayout(layout, team);
    ASSERT_EQ(got.elements.size(), layout.elements.size()) << show(team);
    for (std::size_t i = 0; i < layout.elements.size(); ++i) {
        render::HudElement want = layout.elements[i];
        if (auto const resolved = render::resolveFollowElement(want, team)) {
            want = *resolved;
        } else {
            want.enabled = false;
        }
        EXPECT_EQ(render::serializeHudElement(got.elements[i]), render::serializeHudElement(want))
            << "team " << show(team) << " element " << i;
    }
}

TEST(ResolveFollowLayout, AnEmptyLayoutStaysEmpty) {
    for (Team const team : k_teams) {
        render::HudLayout const got = resolveFollowLayout({}, team);
        EXPECT_TRUE(got.elements.empty()) << show(team);
        EXPECT_TRUE(got.errors.empty()) << show(team);
    }
}

TEST(ResolveFollowLayout, WithoutFollowKeysEveryElementIsUnchanged) {
    render::HudLayout const layout =
        parsed({"type=chat anchor=left offset=12,0 size=300,120",
                "type=player_list anchor=right offset=-12,0 size=300,180 team=1",
                "type=voice_timers anchor=top offset=0,80 size=220,40 timers=offense"});
    for (Team const team : k_teams) {
        render::HudLayout const got = resolveFollowLayout(layout, team);
        ASSERT_EQ(got.elements.size(), layout.elements.size());
        for (std::size_t i = 0; i < layout.elements.size(); ++i) {
            EXPECT_EQ(render::serializeHudElement(got.elements[i]),
                      render::serializeHudElement(layout.elements[i]))
                << show(team) << " " << i;
        }
    }
}

TEST(ResolveFollowLayout, FollowKeysResolveInPlacePerElement) {
    render::HudLayout const layout =
        parsed({"type=text anchor=top offset=0,90 text=watching when=follow",
                "type=chat anchor=bottom-left offset=12,-40 size=300,120 mirror=follow",
                "type=player_list anchor=right offset=-44,0 size=300,180 team=follow",
                "type=voice_timers anchor=top offset=0,80 size=220,40 timers=defense team=follow",
                "type=fps anchor=top-left offset=8,8"});
    for (Team const team : k_teams) expectResolved(layout, team);

    render::HudLayout const none = resolveFollowLayout(layout, std::nullopt);
    std::vector<bool> enabled;
    for (render::HudElement const& e : none.elements) enabled.push_back(e.enabled);
    EXPECT_EQ(enabled, (std::vector<bool>{false, true, false, false, true}));
}

TEST(ResolveFollowLayout, ATeamAboveTheHighestReadsAsNoFollowedAgent) {
    render::HudLayout const layout =
        parsed({"type=text anchor=top offset=0,90 text=watching when=follow",
                "type=player_list anchor=right offset=-44,0 size=300,180 team=follow"});
    render::HudLayout const got = resolveFollowLayout(layout, render::k_hud_max_team + 1);
    ASSERT_EQ(got.elements.size(), 2U);
    EXPECT_FALSE(got.elements[0].enabled);
    EXPECT_FALSE(got.elements[1].enabled);
}

TEST(ResolveFollowLayout, ADisabledElementStaysDisabled) {
    render::HudLayout const layout =
        parsed({"type=fps enabled=0 anchor=top-left offset=8,8",
                "type=text enabled=0 anchor=top offset=0,90 text=watching when=follow",
                "type=player_list enabled=0 anchor=right offset=-44,0 size=300,180 team=follow "
                "mirror=follow"});
    for (Team const team : k_teams) {
        expectResolved(layout, team);
        for (render::HudElement const& e : resolveFollowLayout(layout, team).elements) {
            EXPECT_FALSE(e.enabled) << show(team);
        }
    }
}

TEST(ResolveFollowLayout, ParseErrorsAreCopied) {
    std::array<std::string, 64> lines;
    lines[1] = "type=nonsense anchor=center";
    lines[2] = "type=fps anchor=top-left when=follow";
    lines[5] = "type=fps anchor=top-left when=never";
    render::HudLayout const layout = render::parseHudLayout(lines);
    ASSERT_EQ(layout.errors.size(), 2U);
    for (Team const team : k_teams) {
        render::HudLayout const got = resolveFollowLayout(layout, team);
        ASSERT_EQ(got.errors.size(), layout.errors.size());
        for (std::size_t i = 0; i < layout.errors.size(); ++i) {
            EXPECT_EQ(got.errors[i].line_index, layout.errors[i].line_index);
            EXPECT_EQ(got.errors[i].message, layout.errors[i].message);
        }
    }
}

}  // namespace
}  // namespace unbound::shell
