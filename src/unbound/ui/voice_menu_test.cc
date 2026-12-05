/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/voice_menu.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/ui/voice_grid.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound::ui {
namespace {

constexpr VoiceCall k_vgs{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};
constexpr VoiceCall k_vvs{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                          VoicePlacement::k_positional};
constexpr VoiceCall k_vbs{VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_radio};

// Every combination of the three poll flags, without a role.
std::vector<VoiceMenuAvailability> everyAvailability() {
    std::vector<VoiceMenuAvailability> all;
    for (int bits = 0; bits < 8; ++bits) {
        all.push_back({(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0});
    }
    return all;
}

// The default grid names: each canonical letter as a string.
std::array<std::string, k_voice_grid_size> defaultGridKeys() {
    std::array<std::string, k_voice_grid_size> keys;
    for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = std::string(1, k_voice_grid_letters[i]);
    return keys;
}

TEST(VoiceMenuOpenTest, TheRootAndTheCategoriesAreOpenAndLeavesAreNot) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        for (std::string_view const path : {"V", "VV", "VG", "VB", "VF", "VT", "VC"}) {
            EXPECT_TRUE(voiceMenuOpen(path, a)) << path;
        }
        for (std::string_view const path : {"", "G", "vg", "VX", "VGS", "VW", "VY", "VR"}) {
            EXPECT_FALSE(voiceMenuOpen(path, a)) << path;
        }
    }
}

TEST(StepVoiceMenuTest, ShazbotSaysItsCallOnEachBasicsPage) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VG", 'S', a)).call, k_vgs);
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VV", 'S', a)).call, k_vvs);
        EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VB", 'S', a)).call, k_vbs);
    }
}

TEST(StepVoiceMenuTest, AtTheRootWYAndNActOnlyWhenAvailable) {
    for (VoiceMenuAvailability const a : everyAvailability()) {
        VoiceMenuStep const w = stepVoiceMenu(k_voice_menu_root, 'W', a);
        EXPECT_EQ(std::holds_alternative<VoiceMenuAct>(w), a.ready);
        VoiceMenuStep const y = stepVoiceMenu(k_voice_menu_root, 'Y', a);
        EXPECT_EQ(std::holds_alternative<VoiceMenuAct>(y), a.vote);
        EXPECT_TRUE(
            std::holds_alternative<VoiceMenuMiss>(stepVoiceMenu(k_voice_menu_root, 'R', a)));
    }
}

TEST(StepVoiceMenuTest, ACapperRoutePageSaysTheTimedRoute) {
    VoiceMenuAvailability a;
    a.role = PlayerRole::k_capper;
    ASSERT_TRUE(voiceMenuOpen("VRWS", a));
    VoiceCall const expected{VoiceLineId::k_grab_route, VoiceAudience::k_team,
                             VoicePlacement::k_radio,   VoiceDirection::k_front,
                             VoiceDirection::k_back,    4};
    EXPECT_EQ(std::get<VoiceMenuSay>(stepVoiceMenu("VRWS", '4', a)).call, expected);
    EXPECT_EQ(voiceMenuPath(expected), std::optional<std::string>{"VRWS4"});
}

TEST(VoiceChatTextTest, PrefixesThePathInBrackets) {
    std::string const text{voiceLineDescription(VoiceLineId::k_shazbot).text};
    EXPECT_EQ(voiceChatText(k_vgs), "[VGS] " + text);
    EXPECT_EQ(voiceChatText(k_vvs), "[VVS] " + text);
    EXPECT_EQ(voiceChatText(
                  {VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_positional}),
              text);
}

// A call of `line` with the arguments its shape requires (first key front, second back).
VoiceCall argumentCall(VoiceLineId line, std::uint8_t time_step) {
    VoiceArgShape const shape = voiceLineDescription(line).shape;
    VoiceCall call{line, VoiceAudience::k_team, VoicePlacement::k_radio};
    if (shape == VoiceArgShape::k_direction || shape == VoiceArgShape::k_direction_time ||
        shape == VoiceArgShape::k_two_directions_time) {
        call.direction = VoiceDirection::k_front;
    }
    if (shape == VoiceArgShape::k_two_directions_time) call.direction2 = VoiceDirection::k_back;
    if (shape != VoiceArgShape::k_none && shape != VoiceArgShape::k_direction) {
        call.time_step = time_step;
    }
    return call;
}

TEST(VoiceChatTextTest, EveryLineIsItsPathInBracketsAndItsCallText) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        for (std::uint8_t step : {std::uint8_t{0}, std::uint8_t{2}}) {
            VoiceCall const call = argumentCall(static_cast<VoiceLineId>(i), step);
            std::optional<std::string> const path = voiceMenuPath(call);
            std::string const text = voiceCallText(call);
            EXPECT_EQ(voiceChatText(call), path ? "[" + *path + "] " + text : text) << i;
        }
    }
}

TEST(VoiceChatTextTest, AParametricLineWithoutAPathIsItsFilledText) {
    VoiceCall const call{VoiceLineId::k_grab_exit, VoiceAudience::k_all,   VoicePlacement::k_radio,
                         VoiceDirection::k_west,   VoiceDirection::k_none, 2};
    ASSERT_FALSE(voiceMenuPath(call).has_value());
    EXPECT_EQ(voiceChatText(call), "Grabbing, exit west, in 10s");
}

TEST(VoiceMenuViewTest, TitlesAndTheReadyRow) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    EXPECT_EQ(voiceMenuView("VB", {}, keys).title, "VB Basics");
    VoiceMenuView const unready = voiceMenuView(k_voice_menu_root, {false, true, true}, keys);
    ASSERT_FALSE(unready.rows.empty());
    EXPECT_EQ(unready.rows.front().label, "Unready");
    EXPECT_EQ(unready.rows.front().key, "W");
}

// --- the full tree against the header -----------------------------------------------------------

using L = VoiceLineId;
using D = VoiceDirection;
constexpr VoiceAudience k_team = VoiceAudience::k_team;
constexpr VoicePlacement k_radio = VoicePlacement::k_radio;

constexpr std::array<PlayerRole, 4> k_page_roles{PlayerRole::k_capper, PlayerRole::k_offense,
                                                 PlayerRole::k_defense, PlayerRole::k_on_flag};

// Every role choice: nullopt and every PlayerRole.
std::vector<std::optional<PlayerRole>> everyRole() {
    return {std::nullopt,          PlayerRole::k_flex,    PlayerRole::k_capper,
            PlayerRole::k_offense, PlayerRole::k_defense, PlayerRole::k_on_flag};
}

VoiceMenuAvailability withRole(std::optional<PlayerRole> role, bool vote = false,
                               bool ready = false) {
    VoiceMenuAvailability a{vote, ready, false};
    a.role = role;
    return a;
}

// The keys a page may be stepped with: 'A'..'Z' and '0'..'9'.
std::vector<char> canonicalKeys() {
    std::vector<char> keys;
    for (char c = 'A'; c <= 'Z'; ++c) keys.push_back(c);
    for (char c = '0'; c <= '9'; ++c) keys.push_back(c);
    return keys;
}

// The direction keys of the role pages and their directions.
struct DirKey {
    char key;
    VoiceDirection dir;
};
constexpr std::array<DirKey, 6> k_dir_keys{{{'Q', D::k_west},
                                            {'W', D::k_front},
                                            {'E', D::k_east},
                                            {'A', D::k_left},
                                            {'S', D::k_back},
                                            {'D', D::k_right}}};

bool isDirKey(char key) {
    for (DirKey const& d : k_dir_keys) {
        if (d.key == key) return true;
    }
    return false;
}

std::optional<VoiceCall> sayOf(VoiceMenuStep const& step) {
    if (auto const* say = std::get_if<VoiceMenuSay>(&step)) return say->call;
    return std::nullopt;
}

bool isMiss(VoiceMenuStep const& step) { return std::holds_alternative<VoiceMenuMiss>(step); }

std::optional<std::string> descendOf(VoiceMenuStep const& step) {
    if (auto const* d = std::get_if<VoiceMenuDescend>(&step)) return d->path;
    return std::nullopt;
}

VoiceCall teamCall(VoiceLineId line, VoiceDirection d1 = D::k_none, VoiceDirection d2 = D::k_none,
                   std::uint8_t step = 0) {
    return VoiceCall{line, k_team, k_radio, d1, d2, step};
}

// A full walk of the tree under `a` from the root: every open page reached and every Say.
struct Walk {
    std::vector<std::string> pages;
    std::vector<VoiceCall> says;
};
Walk walkTree(VoiceMenuAvailability const& a) {
    Walk walk;
    std::vector<std::string> todo{std::string(k_voice_menu_root)};
    while (!todo.empty()) {
        std::string const page = todo.back();
        todo.pop_back();
        walk.pages.push_back(page);
        for (char const key : canonicalKeys()) {
            VoiceMenuStep const step = stepVoiceMenu(page, key, a);
            if (std::optional<std::string> const next = descendOf(step)) todo.push_back(*next);
            if (std::optional<VoiceCall> const call = sayOf(step)) walk.says.push_back(*call);
        }
    }
    return walk;
}

// --- voiceMenuOpen ---

TEST(VoiceMenuOpenTest, TheRootAndEveryCategoryAreOpenForEveryRole) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceMenuAvailability a : everyAvailability()) {
            a.role = role;
            for (std::string_view const path : {"V", "VV", "VG", "VB", "VF", "VT", "VC"}) {
                EXPECT_TRUE(voiceMenuOpen(path, a)) << path;
            }
        }
    }
}

TEST(VoiceMenuOpenTest, TheRolePageIsOpenExactlyForTheFourPageRoles) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        bool const has_page = role.has_value() && *role != PlayerRole::k_flex;
        EXPECT_EQ(voiceMenuOpen("VR", withRole(role)), has_page)
            << (role ? static_cast<int>(*role) : -1);
    }
}

TEST(VoiceMenuOpenTest, OnlyTheCapperHasDirectionSubPages) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        bool const capper = role == PlayerRole::k_capper;
        EXPECT_EQ(voiceMenuOpen("VRW", withRole(role)), capper);
        EXPECT_EQ(voiceMenuOpen("VRWS", withRole(role)), capper);
        EXPECT_FALSE(voiceMenuOpen("VRWW", withRole(role)));
    }
}

TEST(VoiceMenuOpenTest, MalformedPathsAndLeavesAreNotOpen) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceMenuAvailability a : everyAvailability()) {
            a.role = role;
            for (std::string_view const path :
                 {"", "G", "vg", "VX", "VGS", "VW", "VY", "VN", "Vg", "VBSQ"}) {
                EXPECT_FALSE(voiceMenuOpen(path, a)) << path;
            }
        }
    }
    // A leaf on a capper route page, and a role page's line leaf.
    EXPECT_FALSE(voiceMenuOpen("VRWS4", withRole(PlayerRole::k_capper)));
    EXPECT_FALSE(voiceMenuOpen("VRR", withRole(PlayerRole::k_capper)));
    EXPECT_FALSE(voiceMenuOpen("VRW", withRole(PlayerRole::k_offense)));
}

TEST(VoiceMenuOpenTest, EveryWalkedPageIsOpenAndEveryDescendTargetIsOpen) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceMenuAvailability a : everyAvailability()) {
            a.role = role;
            for (std::string const& page : walkTree(a).pages) {
                EXPECT_TRUE(voiceMenuOpen(page, a)) << page;
                for (char const key : canonicalKeys()) {
                    if (std::optional<std::string> const next =
                            descendOf(stepVoiceMenu(page, key, a))) {
                        EXPECT_EQ(*next, page + key);
                    }
                }
            }
        }
    }
}

// --- stepVoiceMenu: root and categories ---

TEST(StepVoiceMenuTest, EachCategoryLetterAtTheRootDescends) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (char const key : {'V', 'G', 'B', 'F', 'T', 'C'}) {
            EXPECT_EQ(descendOf(stepVoiceMenu("V", key, withRole(role))),
                      std::optional<std::string>{std::string("V") + key})
                << key;
        }
    }
}

TEST(StepVoiceMenuTest, RAtTheRootDescendsOnlyWithARolePage) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        bool const has_page = role.has_value() && *role != PlayerRole::k_flex;
        VoiceMenuStep const step = stepVoiceMenu("V", 'R', withRole(role));
        if (has_page) {
            EXPECT_EQ(descendOf(step), std::optional<std::string>{"VR"});
        } else {
            EXPECT_TRUE(isMiss(step));
        }
    }
}

TEST(StepVoiceMenuTest, TheRootActionsCarryTheirPollAction) {
    VoiceMenuAvailability const all{true, true, false};
    EXPECT_EQ(std::get<VoiceMenuAct>(stepVoiceMenu("V", 'W', all)).action,
              PollAction::k_toggle_ready);
    EXPECT_EQ(std::get<VoiceMenuAct>(stepVoiceMenu("V", 'Y', all)).action, PollAction::k_vote_yes);
    EXPECT_EQ(std::get<VoiceMenuAct>(stepVoiceMenu("V", 'N', all)).action, PollAction::k_vote_no);
    for (VoiceMenuAvailability const a : everyAvailability()) {
        EXPECT_EQ(isMiss(stepVoiceMenu("V", 'W', a)), !a.ready);
        EXPECT_EQ(isMiss(stepVoiceMenu("V", 'Y', a)), !a.vote);
        EXPECT_EQ(isMiss(stepVoiceMenu("V", 'N', a)), !a.vote);
    }
}

TEST(StepVoiceMenuTest, NonCanonicalKeysMissAtTheRootAndOnAPage) {
    VoiceMenuAvailability const a = withRole(PlayerRole::k_defense, true, true);
    for (char const key : {'g', 'w', 'y', '\0', ' ', '#', '1'}) {
        EXPECT_TRUE(isMiss(stepVoiceMenu("V", key, a))) << static_cast<int>(key);
    }
    for (char const key : {'s', 'g', '\0', '0', '9'}) {
        EXPECT_TRUE(isMiss(stepVoiceMenu("VB", key, a))) << static_cast<int>(key);
    }
}

struct LetterLine {
    char key;
    VoiceLineId line;
};
constexpr std::array<LetterLine, 15> k_basics{{{'Q', L::k_quiet},
                                               {'W', L::k_wait},
                                               {'E', L::k_move},
                                               {'R', L::k_oops},
                                               {'T', L::k_thanks},
                                               {'A', L::k_anytime},
                                               {'S', L::k_shazbot},
                                               {'D', L::k_dont_know},
                                               {'F', L::k_woohoo},
                                               {'G', L::k_hi},
                                               {'Z', L::k_yes},
                                               {'X', L::k_no},
                                               {'C', L::k_sorry},
                                               {'V', L::k_help},
                                               {'B', L::k_bye}}};

struct BasicsPage {
    std::string_view path;
    VoiceAudience audience;
    VoicePlacement placement;
};
constexpr std::array<BasicsPage, 3> k_basics_pages{
    {{"VV", VoiceAudience::k_nearby, VoicePlacement::k_positional},
     {"VG", VoiceAudience::k_all, VoicePlacement::k_radio},
     {"VB", VoiceAudience::k_team, VoicePlacement::k_radio}}};

TEST(StepVoiceMenuTest, EveryBasicsLetterSaysItsLineWithThePagesAudienceAndPlacement) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (BasicsPage const& page : k_basics_pages) {
            for (LetterLine const& ll : k_basics) {
                EXPECT_EQ(
                    sayOf(stepVoiceMenu(page.path, ll.key, withRole(role))),
                    std::optional<VoiceCall>(VoiceCall{ll.line, page.audience, page.placement}))
                    << page.path << ll.key;
            }
            for (char const key : {'Y', 'N', 'H', 'P', '0', '5'}) {
                EXPECT_TRUE(isMiss(stepVoiceMenu(page.path, key, withRole(role))))
                    << page.path << key;
            }
        }
    }
}

struct LinePage {
    std::string_view path;
    VoiceAudience audience;
    std::vector<LetterLine> lines;
};

std::vector<LinePage> lineCategoryPages() {
    return {
        {"VF",
         VoiceAudience::k_team,
         {{'D', L::k_defend_our_flag},
          {'F', L::k_have_flag},
          {'G', L::k_give_flag},
          {'R', L::k_retrieve_flag},
          {'S', L::k_flag_secure},
          {'T', L::k_take_flag}}},
        {"VT",
         VoiceAudience::k_all,
         {{'A', L::k_too_bad},
          {'B', L::k_best_you_can},
          {'G', L::k_greatest},
          {'T', L::k_graceful},
          {'W', L::k_when_learn}}},
        {"VC",
         VoiceAudience::k_all,
         {{'A', L::k_awesome},
          {'G', L::k_good_game},
          {'C', L::k_nice_move},
          {'S', L::k_great_shot},
          {'R', L::k_you_rock}}},
    };
}

TEST(StepVoiceMenuTest, FlagTauntAndComplimentLettersSayTheirLinesAndOthersMiss) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (LinePage const& page : lineCategoryPages()) {
            for (char const key : canonicalKeys()) {
                VoiceMenuStep const step = stepVoiceMenu(page.path, key, withRole(role));
                std::optional<VoiceCall> expected;
                for (LetterLine const& ll : page.lines) {
                    if (ll.key == key) expected = VoiceCall{ll.line, page.audience, k_radio};
                }
                if (expected) {
                    EXPECT_EQ(sayOf(step), expected) << page.path << key;
                } else {
                    EXPECT_TRUE(isMiss(step)) << page.path << key;
                }
            }
        }
    }
}

// --- stepVoiceMenu: role pages ---

TEST(StepVoiceMenuTest, CapperRolePageDirectionsDescendAndRFCSayTheirLines) {
    VoiceMenuAvailability const a = withRole(PlayerRole::k_capper);
    for (DirKey const& d : k_dir_keys) {
        EXPECT_EQ(descendOf(stepVoiceMenu("VR", d.key, a)),
                  std::optional<std::string>{std::string("VR") + d.key});
    }
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'R', a)), teamCall(L::k_will_capture));
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'F', a)), teamCall(L::k_clear_enemy_stand));
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'C', a)), teamCall(L::k_cover_me));
    for (char const key : {'0', '5', '9', 'T', 'G', 'Y'}) {
        EXPECT_TRUE(isMiss(stepVoiceMenu("VR", key, a))) << key;
    }
}

TEST(StepVoiceMenuTest, CapperToPageSaysTheExitByDigitAndDescendsByAnotherDirection) {
    VoiceMenuAvailability const a = withRole(PlayerRole::k_capper);
    for (DirKey const& to : k_dir_keys) {
        std::string const page = std::string("VR") + to.key;
        ASSERT_TRUE(voiceMenuOpen(page, a)) << page;
        for (DirKey const& from : k_dir_keys) {
            VoiceMenuStep const step = stepVoiceMenu(page, from.key, a);
            if (from.key == to.key) {
                EXPECT_TRUE(isMiss(step)) << page << from.key;
            } else {
                EXPECT_EQ(descendOf(step), std::optional<std::string>{page + from.key});
            }
        }
        for (std::uint8_t d = 0; d <= 9; ++d) {
            EXPECT_EQ(sayOf(stepVoiceMenu(page, static_cast<char>('0' + d), a)),
                      teamCall(L::k_grab_exit, to.dir, D::k_none, d))
                << page << int{d};
        }
        for (char const key : {'R', 'F', 'C', 'T', 'Y'}) {
            EXPECT_TRUE(isMiss(stepVoiceMenu(page, key, a))) << page << key;
        }
    }
}

TEST(StepVoiceMenuTest, CapperRoutePageSaysTheRouteByDigitAndMissesOnLetters) {
    VoiceMenuAvailability const a = withRole(PlayerRole::k_capper);
    for (DirKey const& to : k_dir_keys) {
        for (DirKey const& from : k_dir_keys) {
            if (from.key == to.key) continue;
            std::string const page = std::string("VR") + to.key + from.key;
            ASSERT_TRUE(voiceMenuOpen(page, a)) << page;
            for (std::uint8_t d = 0; d <= 9; ++d) {
                EXPECT_EQ(sayOf(stepVoiceMenu(page, static_cast<char>('0' + d), a)),
                          teamCall(L::k_grab_route, to.dir, from.dir, d))
                    << page << int{d};
            }
            for (char c = 'A'; c <= 'Z'; ++c) {
                EXPECT_TRUE(isMiss(stepVoiceMenu(page, c, a))) << page << c;
            }
        }
    }
}

TEST(StepVoiceMenuTest, OffenseDirectionsSayAttackViaAndDigitsMiss) {
    VoiceMenuAvailability const a = withRole(PlayerRole::k_offense);
    for (DirKey const& d : k_dir_keys) {
        EXPECT_EQ(sayOf(stepVoiceMenu("VR", d.key, a)), teamCall(L::k_attack_via, d.dir));
    }
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'R', a)), teamCall(L::k_will_attack));
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'F', a)), teamCall(L::k_grab_time_query));
    EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'C', a)), teamCall(L::k_enemy_stand_clear));
    for (char c = '0'; c <= '9'; ++c) EXPECT_TRUE(isMiss(stepVoiceMenu("VR", c, a))) << c;
}

TEST(StepVoiceMenuTest, DefenseAndOnFlagDirectionsDigitsAndRFC) {
    struct Case {
        PlayerRole role;
        VoiceLineId direction_line;
        VoiceLineId r_line;
    };
    for (Case const& c :
         {Case{PlayerRole::k_defense, L::k_roaming, L::k_will_defend},
          Case{PlayerRole::k_on_flag, L::k_incoming_from, L::k_will_stay_on_flag}}) {
        VoiceMenuAvailability const a = withRole(c.role);
        for (DirKey const& d : k_dir_keys) {
            EXPECT_EQ(sayOf(stepVoiceMenu("VR", d.key, a)), teamCall(c.direction_line, d.dir));
        }
        for (std::uint8_t d = 0; d <= 9; ++d) {
            EXPECT_EQ(sayOf(stepVoiceMenu("VR", static_cast<char>('0' + d), a)),
                      teamCall(L::k_capper_incoming, D::k_none, D::k_none, d))
                << int{d};
        }
        EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'R', a)), teamCall(c.r_line));
        EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'F', a)), teamCall(L::k_spot_capper));
        EXPECT_EQ(sayOf(stepVoiceMenu("VR", 'C', a)), teamCall(L::k_our_stand_clear));
        for (char const key : {'T', 'G', 'Z', 'Y', 'N'}) {
            EXPECT_TRUE(isMiss(stepVoiceMenu("VR", key, a))) << key;
        }
    }
}

TEST(StepVoiceMenuTest, EverySayOfAFullWalkIsAllowedForItsRole) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceMenuAvailability a : everyAvailability()) {
            a.role = role;
            Walk const walk = walkTree(a);
            EXPECT_FALSE(walk.says.empty());
            for (VoiceCall const& call : walk.says) {
                EXPECT_TRUE(voiceCallWellFormed(call)) << static_cast<int>(call.line);
                EXPECT_TRUE(voiceCallAllowed(call, role)) << static_cast<int>(call.line);
            }
        }
    }
}

TEST(StepVoiceMenuTest, AWalkReachesEveryLineThatTheRoleMaySay) {
    // Every catalogue line is a leaf of the tree, so some role's walk says it.
    std::vector<bool> seen(static_cast<std::size_t>(L::k_count), false);
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceCall const& call : walkTree(withRole(role)).says) {
            seen[static_cast<std::size_t>(call.line)] = true;
        }
    }
    for (std::size_t i = 0; i < seen.size(); ++i) EXPECT_TRUE(seen[i]) << i;
}

// --- voiceMenuPath ---

TEST(VoiceMenuPathTest, TheDocumentedExamples) {
    EXPECT_EQ(voiceMenuPath(k_vgs), std::optional<std::string>{"VGS"});
    EXPECT_EQ(voiceMenuPath(k_vvs), std::optional<std::string>{"VVS"});
    EXPECT_EQ(voiceMenuPath(k_vbs), std::optional<std::string>{"VBS"});
    EXPECT_EQ(voiceMenuPath(teamCall(L::k_defend_our_flag)), std::optional<std::string>{"VFD"});
    EXPECT_EQ(voiceMenuPath(teamCall(L::k_grab_route, D::k_front, D::k_back, 4)),
              std::optional<std::string>{"VRWS4"});
    EXPECT_EQ(voiceMenuPath(teamCall(L::k_grab_exit, D::k_west, D::k_none, 0)),
              std::optional<std::string>{"VRQ0"});
    EXPECT_EQ(voiceMenuPath(teamCall(L::k_attack_via, D::k_east)),
              std::optional<std::string>{"VRE"});
    EXPECT_EQ(voiceMenuPath(teamCall(L::k_capper_incoming, D::k_none, D::k_none, 7)),
              std::optional<std::string>{"VR7"});
    for (VoiceLineId const r :
         {L::k_will_capture, L::k_will_attack, L::k_will_defend, L::k_will_stay_on_flag}) {
        EXPECT_EQ(voiceMenuPath(teamCall(r)), std::optional<std::string>{"VRR"})
            << static_cast<int>(r);
    }
}

TEST(VoiceMenuPathTest, NulloptForAPathlessCall) {
    EXPECT_FALSE(voiceMenuPath({L::k_defend_our_flag, VoiceAudience::k_all, k_radio}).has_value());
    EXPECT_FALSE(voiceMenuPath({L::k_shazbot, VoiceAudience::k_nearby, VoicePlacement::k_radio})
                     .has_value());
    // Malformed: a k_none line with a direction, a route with equal directions.
    EXPECT_FALSE(voiceMenuPath(teamCall(L::k_shazbot, D::k_front)).has_value());
    EXPECT_FALSE(voiceMenuPath(teamCall(L::k_grab_route, D::k_front, D::k_front, 1)).has_value());
}

TEST(VoiceMenuPathTest, EveryReachableLeafRoundTripsThroughItsPath) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        VoiceMenuAvailability const a = withRole(role);
        for (VoiceCall const& call : walkTree(a).says) {
            std::optional<std::string> const path = voiceMenuPath(call);
            ASSERT_TRUE(path.has_value()) << static_cast<int>(call.line);
            ASSERT_GE(path->size(), 2u);
            ASSERT_EQ(path->front(), 'V');
            std::string page = "V";
            for (std::size_t i = 1; i + 1 < path->size(); ++i) {
                std::optional<std::string> const next =
                    descendOf(stepVoiceMenu(page, (*path)[i], a));
                ASSERT_TRUE(next.has_value()) << *path;
                page = *next;
            }
            EXPECT_EQ(sayOf(stepVoiceMenu(page, path->back(), a)), std::optional<VoiceCall>{call})
                << *path;
        }
    }
}

// --- voiceMenuView ---

// The canonical keys a view's rows stand for, digits collapsed to '0'.
std::vector<char> nonMissKeys(std::string_view page, VoiceMenuAvailability const& a) {
    std::vector<char> grid;
    std::vector<char> tail;
    bool digit = false;
    for (char const letter : k_voice_grid_letters) {
        if (!isMiss(stepVoiceMenu(page, letter, a))) grid.push_back(letter);
    }
    for (char const key : {'Y', 'N'}) {
        if (!isMiss(stepVoiceMenu(page, key, a))) tail.push_back(key);
    }
    for (char c = '0'; c <= '9'; ++c) digit = digit || !isMiss(stepVoiceMenu(page, c, a));
    grid.insert(grid.end(), tail.begin(), tail.end());
    if (digit) grid.push_back('0');
    return grid;
}

TEST(VoiceMenuViewTest, RowsAreTheNonMissKeysInGridOrderOnEveryPage) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    for (std::optional<PlayerRole> const role : everyRole()) {
        for (VoiceMenuAvailability a : everyAvailability()) {
            a.role = role;
            for (std::string const& page : walkTree(a).pages) {
                VoiceMenuView const view = voiceMenuView(page, a, keys);
                std::vector<char> letters;
                for (VoiceMenuRow const& row : view.rows) letters.push_back(row.letter);
                EXPECT_EQ(letters, nonMissKeys(page, a)) << page;
                EXPECT_EQ(view.title.rfind(page + " ", 0), 0u) << view.title;
            }
        }
    }
}

TEST(VoiceMenuViewTest, RowKeysFollowTheGridNamesAndTheFixedKeys) {
    std::array<std::string, k_voice_grid_size> keys = defaultGridKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = "k" + std::to_string(i);
    VoiceMenuAvailability const a = withRole(PlayerRole::k_defense, true, true);
    for (std::string_view const page : {"V", "VB", "VR"}) {
        for (VoiceMenuRow const& row : voiceMenuView(page, a, keys).rows) {
            if (std::optional<std::size_t> const index = voiceGridIndex(row.letter)) {
                EXPECT_EQ(row.key, keys[*index]) << page << row.letter;
            } else if (row.letter == '0') {
                EXPECT_EQ(row.key, "0-9");
            } else {
                EXPECT_EQ(row.key, std::string(1, row.letter)) << page;
            }
        }
    }
}

TEST(VoiceMenuViewTest, TheReadyRowKeyIsTheWPositionsNameOrADash) {
    std::array<std::string, k_voice_grid_size> keys = defaultGridKeys();
    VoiceMenuAvailability const a{false, true, false};
    std::size_t const w = *voiceGridIndex('W');
    auto const ready_row = [&](std::array<std::string, k_voice_grid_size> const& k) {
        for (VoiceMenuRow const& row : voiceMenuView("V", a, k).rows) {
            if (row.letter == 'W') return row;
        }
        ADD_FAILURE() << "no W row";
        return VoiceMenuRow{};
    };
    keys[w] = "K";
    EXPECT_EQ(ready_row(keys).key, "K");
    EXPECT_EQ(ready_row(keys).label, "Ready");
    keys[w] = "";
    EXPECT_EQ(ready_row(keys).key, "-");
}

TEST(VoiceMenuViewTest, ReadyReadsUnreadyWithOwnReady) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    for (bool const own : {false, true}) {
        VoiceMenuView const view = voiceMenuView("V", {false, true, own}, keys);
        bool found = false;
        for (VoiceMenuRow const& row : view.rows) {
            if (row.letter != 'W') continue;
            found = true;
            EXPECT_EQ(row.label, own ? "Unready" : "Ready");
        }
        EXPECT_TRUE(found);
    }
}

TEST(VoiceMenuViewTest, TheDocumentedTitles) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    VoiceMenuAvailability const capper = withRole(PlayerRole::k_capper);
    EXPECT_EQ(voiceMenuView("V", capper, keys).title, "V Voice");
    EXPECT_EQ(voiceMenuView("VB", capper, keys).title, "VB Basics");
    EXPECT_EQ(voiceMenuView("VG", capper, keys).title, "VG Global");
    EXPECT_EQ(voiceMenuView("VV", capper, keys).title, "VV Vicinity");
    EXPECT_EQ(voiceMenuView("VF", capper, keys).title, "VF Flag");
    EXPECT_EQ(voiceMenuView("VT", capper, keys).title, "VT Taunt");
    EXPECT_EQ(voiceMenuView("VC", capper, keys).title, "VC Compliment");
    EXPECT_EQ(voiceMenuView("VRWS", capper, keys).title, "VRWS Back to front");
    for (PlayerRole const role : k_page_roles) {
        EXPECT_EQ(voiceMenuView("VR", withRole(role), keys).title,
                  "VR " + std::string(playerRoleName(role)));
    }
}

TEST(VoiceMenuViewTest, LineRowsReadTheirMenuLabel) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    VoiceMenuAvailability const a = withRole(PlayerRole::k_offense);
    for (std::string_view const page : {"VB", "VF", "VR"}) {
        for (VoiceMenuRow const& row : voiceMenuView(page, a, keys).rows) {
            if (std::optional<VoiceCall> const call = sayOf(stepVoiceMenu(page, row.letter, a))) {
                EXPECT_EQ(row.label, voiceMenuLabel(*call)) << page << row.letter;
            }
        }
    }
}

TEST(VoiceMenuViewTest, TheDigitRowIsKeyedZeroToNineWithTheTimeRange) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    constexpr std::string_view k_suffix = " [1-9: 5-45 s]";
    struct Case {
        PlayerRole role;
        std::string_view page;
    };
    for (Case const& c : {Case{PlayerRole::k_capper, "VRW"}, Case{PlayerRole::k_capper, "VRWS"},
                          Case{PlayerRole::k_defense, "VR"}, Case{PlayerRole::k_on_flag, "VR"}}) {
        VoiceMenuAvailability const a = withRole(c.role);
        VoiceMenuView const view = voiceMenuView(c.page, a, keys);
        ASSERT_FALSE(view.rows.empty()) << c.page;
        VoiceMenuRow const& last = view.rows.back();
        EXPECT_EQ(last.letter, '0') << c.page;
        EXPECT_EQ(last.key, "0-9");
        ASSERT_GE(last.label.size(), k_suffix.size());
        EXPECT_EQ(last.label.substr(last.label.size() - k_suffix.size()), k_suffix);
        std::optional<VoiceCall> const zero = sayOf(stepVoiceMenu(c.page, '0', a));
        ASSERT_TRUE(zero.has_value());
        EXPECT_EQ(last.label, voiceMenuLabel(*zero) + std::string(k_suffix));
    }
}

TEST(VoiceChatTextTest, TheDocumentedExamples) {
    EXPECT_EQ(voiceChatText(teamCall(L::k_grab_route, D::k_front, D::k_back, 4)),
              "[VRWS4] Grabbing, back to front, in 20s");
    EXPECT_EQ(voiceChatText(k_vbs), "[VBS] Shazbot");
}

TEST(StepVoiceMenuTest, APathThatIsNotOpenMissesEveryKeyAndHasAnEmptyView) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    struct Case {
        std::optional<PlayerRole> role;
        std::string_view path;
    };
    for (Case const& c : {Case{std::nullopt, "VR"}, Case{PlayerRole::k_flex, "VR"},
                          Case{PlayerRole::k_offense, "VRW"}, Case{PlayerRole::k_defense, "VRWS"},
                          Case{PlayerRole::k_capper, ""}, Case{PlayerRole::k_capper, "VGS"},
                          Case{PlayerRole::k_capper, "VRWW"}, Case{std::nullopt, "X"}}) {
        VoiceMenuAvailability const a = withRole(c.role, true, true);
        ASSERT_FALSE(voiceMenuOpen(c.path, a)) << c.path;
        for (char const key : canonicalKeys()) {
            EXPECT_TRUE(isMiss(stepVoiceMenu(c.path, key, a))) << c.path << key;
        }
        EXPECT_EQ(voiceMenuView(c.path, a, keys), VoiceMenuView{}) << c.path;
    }
}

// Whether some walk from `page` under `a` reaches a Say.
bool reachesSay(std::string const& page, VoiceMenuAvailability const& a) {
    for (char const key : canonicalKeys()) {
        VoiceMenuStep const step = stepVoiceMenu(page, key, a);
        if (sayOf(step)) return true;
        if (std::optional<std::string> const next = descendOf(step)) {
            if (reachesSay(*next, a)) return true;
        }
    }
    return false;
}

TEST(StepVoiceMenuTest, EveryOpenPageHoldsAnAllowedLeaf) {
    for (std::optional<PlayerRole> const role : everyRole()) {
        VoiceMenuAvailability const a = withRole(role);
        for (std::string const& page : walkTree(a).pages) {
            EXPECT_TRUE(reachesSay(page, a)) << page;
        }
    }
}

TEST(VoiceMenuAvailabilityTest, AnEmptyStateOffersNothing) {
    EXPECT_EQ(voiceMenuAvailability(PollState{}), VoiceMenuAvailability{});
}

TEST(VoiceMenuAvailabilityTest, AVoteOffersTheBallotsOnly) {
    PollState state;
    state.vote = VotePoll{.question = "q", .yes = 1, .eligible = 3, .needed = 2};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{true, false, false}));
}

TEST(VoiceMenuAvailabilityTest, ReadyNeedsOwnCounts) {
    PollState state;
    state.ready = ReadyPoll{.rows = {{1, 2, 0}}, .own_ready = false, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{false, true, false}));
    state.ready->own_counts = false;
    EXPECT_FALSE(voiceMenuAvailability(state).ready);
    EXPECT_FALSE(voiceMenuAvailability(state).vote);
}

TEST(VoiceMenuAvailabilityTest, OwnReadyIsCopiedFromTheReadyStanding) {
    PollState state;
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{false, true, true}));
    state.ready->own_ready = false;
    EXPECT_FALSE(voiceMenuAvailability(state).own_ready);
    // own_ready follows the standing even when the viewer does not count.
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = false};
    EXPECT_TRUE(voiceMenuAvailability(state).own_ready);
}

TEST(VoiceMenuAvailabilityTest, AVoteAndAReadyStandingOfferBoth) {
    PollState state;
    state.vote = VotePoll{.question = "q", .eligible = 2, .needed = 2};
    state.ready = ReadyPoll{.rows = {{1, 2, 1}}, .own_ready = true, .own_counts = true};
    EXPECT_EQ(voiceMenuAvailability(state), (VoiceMenuAvailability{true, true, true}));
}

// --- voiceMenuLabel ---

// The seven lines with a short label, each with the audience and placement its page uses.
constexpr std::array<VoiceCall, 7> k_short_label_calls{{
    {L::k_too_bad, VoiceAudience::k_all, k_radio},
    {L::k_best_you_can, VoiceAudience::k_all, k_radio},
    {L::k_will_capture, k_team, k_radio},
    {L::k_clear_enemy_stand, k_team, k_radio},
    {L::k_grab_time_query, k_team, k_radio},
    {L::k_enemy_stand_clear, k_team, k_radio},
    {L::k_spot_capper, k_team, k_radio},
}};

bool isShortLabelLine(VoiceLineId line) {
    for (VoiceCall const& c : k_short_label_calls) {
        if (c.line == line) return true;
    }
    return false;
}

// Well-formed calls of `line`'s shape: each direction, time steps 0 and the largest, and the
// grab route with two different direction pairs.
std::vector<VoiceCall> wellFormedCalls(VoiceLineId line) {
    std::vector<VoiceCall> calls;
    switch (k_voice_lines[static_cast<std::size_t>(line)].shape) {
        case VoiceArgShape::k_none:
            calls.push_back(teamCall(line));
            break;
        case VoiceArgShape::k_direction:
            for (DirKey const& d : k_dir_keys) calls.push_back(teamCall(line, d.dir));
            break;
        case VoiceArgShape::k_direction_time:
            for (DirKey const& d : k_dir_keys) {
                calls.push_back(teamCall(line, d.dir, D::k_none, 0));
                calls.push_back(teamCall(line, d.dir, D::k_none, k_voice_time_steps));
            }
            break;
        case VoiceArgShape::k_two_directions_time:
            for (std::uint8_t const step : {std::uint8_t{0}, k_voice_time_steps}) {
                calls.push_back(teamCall(line, D::k_front, D::k_back, step));
                calls.push_back(teamCall(line, D::k_west, D::k_east, step));
            }
            break;
        case VoiceArgShape::k_time:
            calls.push_back(teamCall(line, D::k_none, D::k_none, 0));
            calls.push_back(teamCall(line, D::k_none, D::k_none, k_voice_time_steps));
            break;
    }
    return calls;
}

TEST(VoiceMenuLabelTest, TheSevenShortLabelLinesDifferFromTheirCallTextAndAreNotEllipsized) {
    for (VoiceCall const& call : k_short_label_calls) {
        ASSERT_TRUE(voiceCallWellFormed(call));
        std::string const label = voiceMenuLabel(call);
        EXPECT_FALSE(label.empty());
        EXPECT_NE(label, voiceCallText(call)) << static_cast<int>(call.line);
        EXPECT_FALSE(label.ends_with("...")) << label;
    }
}

TEST(VoiceMenuLabelTest, TheDocumentedShortLabels) {
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[0]), "Too bad!");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[1]), "Is that your best?");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[2]), "I'll capture!");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[3]), "Clear their stand!");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[4]), "Grab time?");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[5]), "Enemy stand clear");
    EXPECT_EQ(voiceMenuLabel(k_short_label_calls[6]), "Spot the capper!");
}

TEST(VoiceMenuLabelTest, AShortLabelIsIndependentOfAudienceAndPlacement) {
    for (VoiceCall const& call : k_short_label_calls) {
        std::string const label = voiceMenuLabel(call);
        for (VoiceAudience const audience :
             {VoiceAudience::k_team, VoiceAudience::k_all, VoiceAudience::k_nearby}) {
            for (VoicePlacement const placement :
                 {VoicePlacement::k_radio, VoicePlacement::k_positional}) {
                VoiceCall other = call;
                other.audience = audience;
                other.placement = placement;
                EXPECT_EQ(voiceMenuLabel(other), label) << static_cast<int>(call.line);
            }
        }
    }
}

TEST(VoiceMenuLabelTest, EveryOtherLineIsItsCallText) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(L::k_count); ++i) {
        auto const line = static_cast<VoiceLineId>(i);
        if (isShortLabelLine(line)) continue;
        for (VoiceCall const& call : wellFormedCalls(line)) {
            ASSERT_TRUE(voiceCallWellFormed(call)) << i;
            EXPECT_EQ(voiceMenuLabel(call), voiceCallText(call)) << i;
        }
    }
}

TEST(VoiceChatTextTest, TheShortLabelLinesChatTheirFullLineText) {
    for (VoiceCall const& call : k_short_label_calls) {
        std::string const chat = voiceChatText(call);
        EXPECT_NE(chat.find(k_voice_lines[static_cast<std::size_t>(call.line)].text),
                  std::string::npos)
            << chat;
    }
}

TEST(VoiceMenuViewTest, EveryPageOfEveryRoleLabelsItsLineRowsWithTheirMenuLabel) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    for (std::optional<PlayerRole> const role : everyRole()) {
        VoiceMenuAvailability const a = withRole(role);
        for (std::string const& page : walkTree(a).pages) {
            for (VoiceMenuRow const& row : voiceMenuView(page, a, keys).rows) {
                std::optional<VoiceCall> const call = sayOf(stepVoiceMenu(page, row.letter, a));
                if (!call) continue;
                if (row.letter == '0') {
                    EXPECT_TRUE(row.label.starts_with(voiceMenuLabel(*call))) << page;
                    EXPECT_TRUE(row.label.ends_with("[1-9: 5-45 s]")) << page;
                } else {
                    EXPECT_EQ(row.label, voiceMenuLabel(*call)) << page << row.letter;
                }
            }
        }
    }
}

TEST(VoiceMenuViewTest, TheTauntPageShowsTheShortLabelsOfItsShortLabelLines) {
    std::array<std::string, k_voice_grid_size> const keys = defaultGridKeys();
    VoiceMenuAvailability const a = withRole(std::nullopt);
    int short_rows = 0;
    for (VoiceMenuRow const& row : voiceMenuView("VT", a, keys).rows) {
        std::optional<VoiceCall> const call = sayOf(stepVoiceMenu("VT", row.letter, a));
        ASSERT_TRUE(call.has_value()) << row.letter;
        EXPECT_EQ(row.label, voiceMenuLabel(*call)) << row.letter;
        if (isShortLabelLine(call->line)) {
            ++short_rows;
            EXPECT_NE(row.label, voiceCallText(*call)) << row.letter;
        }
    }
    EXPECT_EQ(short_rows, 2);
}

}  // namespace
}  // namespace unbound::ui
