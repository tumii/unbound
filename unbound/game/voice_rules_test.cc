/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/voice_rules.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound {
namespace {

using D = VoiceDirection;
using L = VoiceLineId;

constexpr std::size_t k_line_count = static_cast<std::size_t>(L::k_count);

constexpr std::array<D, 6> k_directions{D::k_front, D::k_back, D::k_left,
                                        D::k_right, D::k_west, D::k_east};

constexpr std::array<PlayerRole, k_player_role_count> k_every_role{
    PlayerRole::k_flex, PlayerRole::k_capper, PlayerRole::k_offense, PlayerRole::k_defense,
    PlayerRole::k_on_flag};

L lineAt(std::size_t i) { return static_cast<L>(i); }

bool hasTime(VoiceArgShape shape) {
    return shape == VoiceArgShape::k_direction_time ||
           shape == VoiceArgShape::k_two_directions_time || shape == VoiceArgShape::k_time;
}
bool takesDirection(VoiceArgShape shape) {
    return shape == VoiceArgShape::k_direction || shape == VoiceArgShape::k_direction_time ||
           shape == VoiceArgShape::k_two_directions_time;
}
bool takesDirection2(VoiceArgShape shape) { return shape == VoiceArgShape::k_two_directions_time; }

// A call of `line` with exactly the arguments its shape requires (no time given).
VoiceCall wellFormedCall(L line) {
    VoiceArgShape const shape = voiceLineDescription(line).shape;
    VoiceCall call{line, VoiceAudience::k_team, VoicePlacement::k_radio};
    if (takesDirection(shape)) call.direction = D::k_front;
    if (takesDirection2(shape)) call.direction2 = D::k_back;
    return call;
}

// Every audience x placement variant of `call`.
std::vector<VoiceCall> everyAudienceAndPlacement(VoiceCall call) {
    std::vector<VoiceCall> out;
    for (int a = 0; a < static_cast<int>(VoiceAudience::k_count); ++a) {
        for (int p = 0; p < static_cast<int>(VoicePlacement::k_count); ++p) {
            call.audience = static_cast<VoiceAudience>(a);
            call.placement = static_cast<VoicePlacement>(p);
            out.push_back(call);
        }
    }
    return out;
}

// voiceCallWellFormed(call) == expected under every audience and placement.
void expectWellFormed(VoiceCall const& call, bool expected, std::string const& what) {
    for (VoiceCall const& c : everyAudienceAndPlacement(call)) {
        EXPECT_EQ(voiceCallWellFormed(c), expected)
            << what << " line " << static_cast<int>(c.line) << " audience "
            << static_cast<int>(c.audience) << " placement " << static_cast<int>(c.placement);
    }
}

// One line of each shape, as the catalogue names them.
constexpr std::array<std::pair<VoiceArgShape, L>, 5> k_shape_lines{{
    {VoiceArgShape::k_none, L::k_shazbot},
    {VoiceArgShape::k_direction, L::k_attack_via},
    {VoiceArgShape::k_direction_time, L::k_grab_exit},
    {VoiceArgShape::k_two_directions_time, L::k_grab_route},
    {VoiceArgShape::k_time, L::k_capper_incoming},
}};

// The roles column of voiceLineRoles' Doxygen; every line not listed is "any".
std::vector<PlayerRole> rolesColumn(L line) {
    using R = PlayerRole;
    switch (line) {
        case L::k_grab_route:
        case L::k_grab_exit:
        case L::k_grab_time:
        case L::k_will_capture:
        case L::k_clear_enemy_stand:
        case L::k_cover_me:
            return {R::k_capper};
        case L::k_attack_via:
        case L::k_will_attack:
        case L::k_grab_time_query:
        case L::k_enemy_stand_clear:
            return {R::k_offense};
        case L::k_roaming:
        case L::k_will_defend:
            return {R::k_defense};
        case L::k_incoming_from:
        case L::k_will_stay_on_flag:
            return {R::k_on_flag};
        case L::k_capper_incoming:
        case L::k_spot_capper:
        case L::k_our_stand_clear:
            return {R::k_defense, R::k_on_flag};
        default:
            return {};
    }
}

std::uint8_t bitOf(PlayerRole role) {
    return static_cast<std::uint8_t>(1U << static_cast<unsigned>(role));
}

// ---- voiceCallWellFormed -------------------------------------------------------------------

TEST(VoiceCallWellFormedTest, TheCatalogueNamesOneLineOfEachShape) {
    for (auto const& [shape, line] : k_shape_lines) {
        EXPECT_EQ(voiceLineDescription(line).shape, shape) << static_cast<int>(line);
    }
}

TEST(VoiceCallWellFormedTest, ExactlyTheRequiredArgumentsAreWellFormed) {
    for (auto const& [shape, line] : k_shape_lines) {
        expectWellFormed(wellFormedCall(line), true, "exact");
        if (hasTime(shape)) {
            VoiceCall timed = wellFormedCall(line);
            timed.time_step = 3;
            expectWellFormed(timed, true, "exact timed");
        }
    }
}

TEST(VoiceCallWellFormedTest, EachMissingArgumentIsMalformed) {
    for (auto const& [shape, line] : k_shape_lines) {
        if (takesDirection(shape)) {
            VoiceCall c = wellFormedCall(line);
            c.direction = D::k_none;
            expectWellFormed(c, false, "missing direction");
        }
        if (takesDirection2(shape)) {
            VoiceCall c = wellFormedCall(line);
            c.direction2 = D::k_none;
            expectWellFormed(c, false, "missing direction2");
            VoiceCall both = wellFormedCall(line);
            both.direction = D::k_none;
            both.direction2 = D::k_none;
            expectWellFormed(both, false, "missing both directions");
        }
    }
}

TEST(VoiceCallWellFormedTest, EachExtraArgumentIsMalformed) {
    for (auto const& [shape, line] : k_shape_lines) {
        if (!takesDirection(shape)) {
            VoiceCall c = wellFormedCall(line);
            c.direction = D::k_east;
            expectWellFormed(c, false, "extra direction");
        }
        if (!takesDirection2(shape)) {
            VoiceCall c = wellFormedCall(line);
            c.direction2 = D::k_west;
            expectWellFormed(c, false, "extra direction2");
        }
        if (!hasTime(shape)) {
            VoiceCall c = wellFormedCall(line);
            c.time_step = 1;
            expectWellFormed(c, false, "extra time_step");
        }
    }
}

TEST(VoiceCallWellFormedTest, TimeStepBoundariesOnEveryTimedLineAndOneOnEveryUntimedLine) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        L const line = lineAt(i);
        VoiceCall c = wellFormedCall(line);
        if (hasTime(voiceLineDescription(line).shape)) {
            c.time_step = 0;
            expectWellFormed(c, true, "time_step 0");
            c.time_step = k_voice_time_steps;
            expectWellFormed(c, true, "time_step max");
            c.time_step = k_voice_time_steps + 1;
            expectWellFormed(c, false, "time_step max + 1");
        } else {
            c.time_step = 1;
            expectWellFormed(c, false, "untimed time_step 1");
        }
    }
}

TEST(VoiceCallWellFormedTest, EveryDirectionIsAcceptedWhereADirectionIsRequired) {
    for (D d : k_directions) {
        VoiceCall c = wellFormedCall(L::k_attack_via);
        c.direction = d;
        expectWellFormed(c, true, "direction");
        VoiceCall route = wellFormedCall(L::k_grab_route);
        route.direction = d;
        route.direction2 = d == D::k_front ? D::k_back : D::k_front;
        expectWellFormed(route, true, "route direction");
        std::swap(route.direction, route.direction2);
        expectWellFormed(route, true, "route direction2");
    }
}

TEST(VoiceCallWellFormedTest, ADirectionAtOrPastCountIsNeverValid) {
    for (std::uint8_t raw : {static_cast<std::uint8_t>(D::k_count), std::uint8_t{200}}) {
        D const bad = static_cast<D>(raw);
        for (L line : {L::k_attack_via, L::k_grab_exit, L::k_grab_route}) {
            VoiceCall c = wellFormedCall(line);
            c.direction = bad;
            expectWellFormed(c, false, "bad direction");
        }
        VoiceCall route = wellFormedCall(L::k_grab_route);
        route.direction2 = bad;
        expectWellFormed(route, false, "bad direction2");
        VoiceCall plain = wellFormedCall(L::k_shazbot);
        plain.direction = bad;
        expectWellFormed(plain, false, "bad direction on a k_none line");
    }
}

TEST(VoiceCallWellFormedTest, ARouteWithTheSameDirectionTwiceIsMalformed) {
    for (D d : k_directions) {
        VoiceCall c = wellFormedCall(L::k_grab_route);
        c.direction = d;
        c.direction2 = d;
        expectWellFormed(c, false, "same direction");
        c.time_step = 2;
        expectWellFormed(c, false, "same direction timed");
    }
}

TEST(VoiceCallWellFormedTest, ALineAtOrPastCountIsMalformed) {
    for (std::uint8_t raw : {static_cast<std::uint8_t>(L::k_count), std::uint8_t{255}}) {
        expectWellFormed(VoiceCall{static_cast<L>(raw)}, false, "bad line");
    }
}

// ---- voiceLineRoles -------------------------------------------------------------------------

TEST(VoiceLineRolesTest, EveryLineMapsToTheBitsOfItsRolesColumn) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        std::uint8_t expected = 0;
        for (PlayerRole r : rolesColumn(lineAt(i))) expected |= bitOf(r);
        EXPECT_EQ(voiceLineRoles(lineAt(i)), expected) << i;
    }
}

TEST(VoiceLineRolesTest, NoLineCarriesTheFlexBit) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        EXPECT_EQ(voiceLineRoles(lineAt(i)) & bitOf(PlayerRole::k_flex), 0) << i;
    }
}

// ---- voiceCallAllowed -----------------------------------------------------------------------

TEST(VoiceCallAllowedTest, AnAnyLineIsAllowedForEveryRoleAndWithoutRoles) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        if (!rolesColumn(lineAt(i)).empty()) continue;
        VoiceCall const call = wellFormedCall(lineAt(i));
        EXPECT_TRUE(voiceCallAllowed(call, std::nullopt)) << i;
        for (PlayerRole r : k_every_role) {
            EXPECT_TRUE(voiceCallAllowed(call, r)) << i << " role " << static_cast<int>(r);
        }
    }
}

TEST(VoiceCallAllowedTest, ARoleLineIsAllowedOnlyForTheRolesOfItsColumn) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        std::vector<PlayerRole> const column = rolesColumn(lineAt(i));
        if (column.empty()) continue;
        VoiceCall const call = wellFormedCall(lineAt(i));
        EXPECT_FALSE(voiceCallAllowed(call, std::nullopt)) << i << " without roles";
        EXPECT_FALSE(voiceCallAllowed(call, PlayerRole::k_flex)) << i << " flex";
        for (PlayerRole r : k_every_role) {
            bool const listed = std::find(column.begin(), column.end(), r) != column.end();
            EXPECT_EQ(voiceCallAllowed(call, r), listed) << i << " role " << static_cast<int>(r);
        }
    }
}

TEST(VoiceCallAllowedTest, AMalformedCallIsRefusedForEveryRole) {
    VoiceCall extra = wellFormedCall(L::k_shazbot);
    extra.time_step = 1;
    VoiceCall missing = wellFormedCall(L::k_grab_route);
    missing.direction2 = D::k_none;
    VoiceCall same = wellFormedCall(L::k_grab_route);
    same.direction2 = same.direction;
    VoiceCall const bad_line{L::k_count};
    for (VoiceCall const& call : {extra, missing, same, bad_line}) {
        EXPECT_FALSE(voiceCallAllowed(call, std::nullopt)) << static_cast<int>(call.line);
        for (PlayerRole r : k_every_role) {
            EXPECT_FALSE(voiceCallAllowed(call, r))
                << static_cast<int>(call.line) << " role " << static_cast<int>(r);
        }
    }
}

// ---- voiceDirectionWord ---------------------------------------------------------------------

TEST(VoiceDirectionWordTest, EachDirectionHasItsWord) {
    EXPECT_EQ(voiceDirectionWord(D::k_front), "front");
    EXPECT_EQ(voiceDirectionWord(D::k_back), "back");
    EXPECT_EQ(voiceDirectionWord(D::k_left), "left");
    EXPECT_EQ(voiceDirectionWord(D::k_right), "right");
    EXPECT_EQ(voiceDirectionWord(D::k_west), "west");
    EXPECT_EQ(voiceDirectionWord(D::k_east), "east");
}

TEST(VoiceDirectionWordTest, NoneAndValuesAtOrPastCountAreEmpty) {
    EXPECT_EQ(voiceDirectionWord(D::k_none), "");
    EXPECT_EQ(voiceDirectionWord(D::k_count), "");
    EXPECT_EQ(voiceDirectionWord(static_cast<D>(200)), "");
}

// ---- voiceCallText --------------------------------------------------------------------------

VoiceCall argsCall(L line, D d1, D d2, std::uint8_t step) {
    return VoiceCall{line, VoiceAudience::k_team, VoicePlacement::k_radio, d1, d2, step};
}

TEST(VoiceCallTextTest, TheDocumentedExamples) {
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_route, D::k_front, D::k_back, 4)),
              "Grabbing, back to front, in 20s");
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_route, D::k_front, D::k_back, 0)),
              "Grabbing, back to front");
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_exit, D::k_west, D::k_none, 2)),
              "Grabbing, exit west, in 10s");
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_exit, D::k_west, D::k_none, 0)),
              "Grabbing, exit west");
    EXPECT_EQ(voiceCallText(argsCall(L::k_attack_via, D::k_east, D::k_none, 0)),
              "Attacking via east");
    EXPECT_EQ(voiceCallText(argsCall(L::k_capper_incoming, D::k_none, D::k_none, 9)),
              "Enemy capper incoming in 45 seconds!");
    EXPECT_EQ(voiceCallText(argsCall(L::k_capper_incoming, D::k_none, D::k_none, 0)),
              "Enemy capper incoming!");
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_time, D::k_none, D::k_none, 4)), "Grabbing in 20s");
    EXPECT_EQ(voiceCallText(argsCall(L::k_grab_time, D::k_none, D::k_none, 0)), "Grabbing!");
}

TEST(VoiceCallTextTest, ALineWithoutArgumentsGivesItsTextUnchanged) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        VoiceLineDescription const& d = voiceLineDescription(lineAt(i));
        if (d.shape != VoiceArgShape::k_none) continue;
        for (VoiceCall const& c : everyAudienceAndPlacement(wellFormedCall(lineAt(i)))) {
            EXPECT_EQ(voiceCallText(c), d.text) << i;
        }
    }
}

bool hasDigit(std::string const& s) {
    for (char ch : s) {
        if (std::isdigit(static_cast<unsigned char>(ch)) != 0) return true;
    }
    return false;
}

TEST(VoiceCallTextTest, ATimedLineNamesItsSecondsOnlyWhenATimeIsGiven) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        if (!hasTime(voiceLineDescription(lineAt(i)).shape)) continue;
        VoiceCall c = wellFormedCall(lineAt(i));
        c.time_step = 0;
        EXPECT_FALSE(hasDigit(voiceCallText(c))) << i << ": " << voiceCallText(c);
        for (std::uint8_t n = 1; n <= k_voice_time_steps; ++n) {
            c.time_step = n;
            std::string const seconds = std::to_string(n * k_voice_time_step_s);
            EXPECT_NE(voiceCallText(c).find(seconds), std::string::npos)
                << i << " step " << int{n} << ": " << voiceCallText(c);
        }
    }
}

TEST(VoiceCallTextTest, TheSecondsAreTheStepTimesTheStepLength) {
    for (std::uint8_t n : {std::uint8_t{1}, k_voice_time_steps}) {
        std::string const text =
            voiceCallText(argsCall(L::k_capper_incoming, D::k_none, D::k_none, n));
        EXPECT_NE(text.find(" " + std::to_string(n * k_voice_time_step_s) + " "), std::string::npos)
            << text;
    }
}

TEST(VoiceCallTextTest, EveryDirectionBearingLineShowsEachDirectionsWord) {
    for (std::size_t i = 0; i < k_line_count; ++i) {
        VoiceArgShape const shape = voiceLineDescription(lineAt(i)).shape;
        if (!takesDirection(shape)) continue;
        for (D d : k_directions) {
            for (std::uint8_t step : {std::uint8_t{0}, std::uint8_t{1}}) {
                if (step != 0 && !hasTime(shape)) continue;
                VoiceCall c = wellFormedCall(lineAt(i));
                c.direction = d;
                c.time_step = step;
                D const other = d == D::k_front ? D::k_back : D::k_front;
                if (takesDirection2(shape)) c.direction2 = other;
                std::string const text = voiceCallText(c);
                EXPECT_NE(text.find(voiceDirectionWord(d)), std::string::npos) << i << ": " << text;
                if (takesDirection2(shape)) {
                    EXPECT_NE(text.find(voiceDirectionWord(other)), std::string::npos)
                        << i << ": " << text;
                    c.direction = other;
                    c.direction2 = d;
                    EXPECT_NE(voiceCallText(c).find(voiceDirectionWord(d)), std::string::npos)
                        << i << " direction2: " << voiceCallText(c);
                }
            }
        }
    }
}

// ---- k_grab_time ------------------------------------------------------------------------------

TEST(VoiceGrabTimeTest, IsATimedLineWithoutDirections) {
    EXPECT_EQ(voiceLineDescription(L::k_grab_time).shape, VoiceArgShape::k_time);
    for (std::uint8_t step = 0; step <= k_voice_time_steps; ++step) {
        expectWellFormed(argsCall(L::k_grab_time, D::k_none, D::k_none, step), true, "step");
    }
    expectWellFormed(argsCall(L::k_grab_time, D::k_none, D::k_none, k_voice_time_steps + 1), false,
                     "step max + 1");
    expectWellFormed(argsCall(L::k_grab_time, D::k_front, D::k_none, 1), false, "direction");
    expectWellFormed(argsCall(L::k_grab_time, D::k_none, D::k_back, 1), false, "direction2");
}

TEST(VoiceGrabTimeTest, AllowedForTheCapperOnly) {
    VoiceCall const call = argsCall(L::k_grab_time, D::k_none, D::k_none, 4);
    EXPECT_TRUE(voiceCallAllowed(call, PlayerRole::k_capper));
    for (PlayerRole const role : {PlayerRole::k_offense, PlayerRole::k_defense,
                                  PlayerRole::k_on_flag, PlayerRole::k_flex}) {
        EXPECT_FALSE(voiceCallAllowed(call, role)) << static_cast<int>(role);
    }
    EXPECT_FALSE(voiceCallAllowed(call, std::nullopt));
}

// ---- voiceGrabCallSeconds ---------------------------------------------------------------------

// The three grab lines, each well formed with its own directions (route: two different ones).
std::vector<VoiceCall> grabCalls(std::uint8_t step) {
    return {argsCall(L::k_grab_route, D::k_front, D::k_back, step),
            argsCall(L::k_grab_route, D::k_west, D::k_east, step),
            argsCall(L::k_grab_exit, D::k_left, D::k_none, step),
            argsCall(L::k_grab_time, D::k_none, D::k_none, step)};
}

TEST(VoiceGrabCallSecondsTest, AGrabCallAtStepNGivesNTimesTheStepLength) {
    for (std::uint8_t step = 1; step <= k_voice_time_steps; ++step) {
        for (VoiceCall const& call : grabCalls(step)) {
            EXPECT_EQ(voiceGrabCallSeconds(call),
                      std::optional<std::int64_t>{std::int64_t{step} * k_voice_time_step_s})
                << static_cast<int>(call.line) << " step " << int{step};
        }
    }
}

TEST(VoiceGrabCallSecondsTest, StepZeroAndStepPastTheMaximumGiveNullopt) {
    for (std::uint8_t const step :
         {std::uint8_t{0}, static_cast<std::uint8_t>(k_voice_time_steps + 1)}) {
        for (VoiceCall const& call : grabCalls(step)) {
            EXPECT_EQ(voiceGrabCallSeconds(call), std::nullopt)
                << static_cast<int>(call.line) << " step " << int{step};
        }
    }
}

TEST(VoiceGrabCallSecondsTest, EveryOtherLineGivesNullopt) {
    EXPECT_EQ(voiceGrabCallSeconds(argsCall(L::k_capper_incoming, D::k_none, D::k_none, 3)),
              std::nullopt);
    for (std::size_t i = 0; i < k_line_count; ++i) {
        L const line = lineAt(i);
        if (line == L::k_grab_route || line == L::k_grab_exit || line == L::k_grab_time) continue;
        VoiceCall call = wellFormedCall(line);
        if (hasTime(voiceLineDescription(line).shape)) call.time_step = 3;
        EXPECT_EQ(voiceGrabCallSeconds(call), std::nullopt) << i;
    }
}

TEST(VoiceGrabCallSecondsTest, ALineAtCountOrAMalformedShapeGivesNullopt) {
    VoiceCall at_count = argsCall(L::k_grab_time, D::k_none, D::k_none, 3);
    at_count.line = L::k_count;
    EXPECT_EQ(voiceGrabCallSeconds(at_count), std::nullopt);
    EXPECT_EQ(voiceGrabCallSeconds(argsCall(L::k_grab_time, D::k_front, D::k_none, 3)),
              std::nullopt);
    EXPECT_EQ(voiceGrabCallSeconds(argsCall(L::k_grab_route, D::k_front, D::k_front, 3)),
              std::nullopt);
    EXPECT_EQ(voiceGrabCallSeconds(argsCall(L::k_grab_exit, D::k_none, D::k_none, 3)),
              std::nullopt);
}

TEST(VoiceGrabCallSecondsTest, AudienceAndPlacementDoNotChangeTheResult) {
    for (std::uint8_t const step : {std::uint8_t{0}, std::uint8_t{3}}) {
        for (VoiceCall const& call : grabCalls(step)) {
            std::optional<std::int64_t> const expected = voiceGrabCallSeconds(call);
            for (VoiceCall const& variant : everyAudienceAndPlacement(call)) {
                EXPECT_EQ(voiceGrabCallSeconds(variant), expected)
                    << static_cast<int>(variant.line) << " audience "
                    << static_cast<int>(variant.audience) << " placement "
                    << static_cast<int>(variant.placement);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
