/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/color_palette.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "src/unbound/world/color_resolve.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

constexpr Color k_own_player{200, 10, 10, 255};
constexpr Color k_own_effect{10, 200, 10, 255};
constexpr Color k_mix_a{255, 0, 255, 255};
constexpr Color k_mix_b{0, 255, 0, 255};
constexpr Color k_weapon{120, 130, 140, 77};
constexpr std::uint8_t k_out_of_range_team = k_max_teams + 1;

constexpr ColorScheme k_all_schemes[] = {ColorScheme::k_default, ColorScheme::k_canonical,
                                         ColorScheme::k_override};

ResolvedColors canon(std::uint8_t team) {
    TeamColors const c = canonicalTeamColors(team);
    return ResolvedColors{c.team, c.player, c.effect};
}

ColorOverride full(Color c) { return ColorOverride{c, 100}; }

SideOverrides sideAll(Color c) { return SideOverrides{full(c), full(c), full(c), full(c)}; }

ColorSettings settings(ColorScheme scheme, SideOverrides own = {}, SideOverrides enemy = {}) {
    ColorSettings s;
    s.scheme = scheme;
    s.own = own;
    s.enemy = enemy;
    return s;
}

ColorIdentity human(std::uint64_t id, std::uint8_t team) {
    return ColorIdentity{id, team, k_own_player, k_own_effect};
}
ColorIdentity bot(std::uint64_t id, std::uint8_t team) {
    return ColorIdentity{id, team, std::nullopt, std::nullopt};
}

bool between(int v, int a, int b) { return v >= std::min(a, b) && v <= std::max(a, b); }

// ---- colorSchemeFromName / colorSchemeName

TEST(ColorSchemeNameTest, EverySchemeRoundTripsThroughItsName) {
    for (ColorScheme s : k_all_schemes) {
        EXPECT_EQ(colorSchemeFromName(colorSchemeName(s)), s);
    }
}

TEST(ColorSchemeNameTest, UnknownEmptyAndWrongCaseWordsAreNullopt) {
    EXPECT_EQ(colorSchemeFromName(""), std::nullopt);
    EXPECT_EQ(colorSchemeFromName("Default"), std::nullopt);
    EXPECT_EQ(colorSchemeFromName("canon"), std::nullopt);
}

// ---- colorRelation

TEST(ColorRelationTest, SelfMatchBeatsTeam) {
    EXPECT_EQ(colorRelation(ColorViewer{5, 1}, 5, 2), ColorRelation::k_own);
}

TEST(ColorRelationTest, NumberedViewerSameTeamOwnOtherTeamEnemy) {
    EXPECT_EQ(colorRelation(ColorViewer{5, 1}, 6, 1), ColorRelation::k_own);
    EXPECT_EQ(colorRelation(ColorViewer{5, 1}, 6, 2), ColorRelation::k_enemy);
    EXPECT_EQ(colorRelation(ColorViewer{5, 1}, 6, 0), ColorRelation::k_enemy);
}

TEST(ColorRelationTest, TeamZeroViewerSeesTeamZeroAsEnemyAndNumberedAsNeutral) {
    EXPECT_EQ(colorRelation(ColorViewer{5, 0}, 6, 0), ColorRelation::k_enemy);
    EXPECT_EQ(colorRelation(ColorViewer{5, 0}, 6, 1), ColorRelation::k_neutral);
}

TEST(ColorRelationTest, SpectatorAndOutOfRangeViewersAreNeutralToOthers) {
    for (std::uint8_t vt : {k_spectator_team, k_out_of_range_team}) {
        EXPECT_EQ(colorRelation(ColorViewer{5, vt}, 6, 1), ColorRelation::k_neutral);
        EXPECT_EQ(colorRelation(ColorViewer{5, vt}, 6, 0), ColorRelation::k_neutral);
        EXPECT_EQ(colorRelation(ColorViewer{5, vt}, 6, vt), ColorRelation::k_neutral);
    }
}

// ---- teamRelation

TEST(TeamRelationTest, NumberedViewerSameOwnOtherNumberedAndTeamZeroEnemy) {
    EXPECT_EQ(teamRelation(ColorViewer{5, 1}, 1), ColorRelation::k_own);
    EXPECT_EQ(teamRelation(ColorViewer{5, 1}, 2), ColorRelation::k_enemy);
    EXPECT_EQ(teamRelation(ColorViewer{5, 1}, 0), ColorRelation::k_enemy);
}

TEST(TeamRelationTest, TeamZeroAndSpectatorViewersAreAlwaysNeutral) {
    for (std::uint8_t vt : {std::uint8_t{0}, k_spectator_team}) {
        for (std::uint8_t t : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, vt}) {
            EXPECT_EQ(teamRelation(ColorViewer{5, vt}, t), ColorRelation::k_neutral);
        }
    }
}

// ---- resolveAgentColors

constexpr ColorViewer k_viewer{7, 1};

TEST(ResolveAgentColorsTest, DefaultReturnsConfiguredColoursAndCanonicalTeamRole) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{0}}) {
        ResolvedColors const r =
            resolveAgentColors(settings(ColorScheme::k_default), k_viewer, human(9, team));
        EXPECT_EQ(r.player, k_own_player);
        EXPECT_EQ(r.effect, k_own_effect);
        EXPECT_EQ(r.team, canon(team).team);
    }
}

TEST(ResolveAgentColorsTest, DefaultBotTakesCanonicalColours) {
    for (std::uint8_t team : {std::uint8_t{2}, std::uint8_t{0}}) {
        EXPECT_EQ(resolveAgentColors(settings(ColorScheme::k_default), k_viewer, bot(9, team)),
                  canon(team));
    }
}

TEST(ResolveAgentColorsTest, CanonicalNumberedIgnoresEffectAndMixesPlayerTowardOwn) {
    ResolvedColors const r =
        resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, human(9, 2));
    ResolvedColors const c = canon(2);
    EXPECT_EQ(r.team, c.team);
    EXPECT_EQ(r.effect, c.effect);
    EXPECT_TRUE(between(r.player.r, c.player.r, k_own_player.r));
    EXPECT_TRUE(between(r.player.g, c.player.g, k_own_player.g));
    EXPECT_TRUE(between(r.player.b, c.player.b, k_own_player.b));
    EXPECT_NE(r.player, c.player);
    EXPECT_EQ(r.player, mixPercent(c.player, k_own_player, k_canonical_own_player_percent));
}

TEST(ResolveAgentColorsTest, CanonicalNumberedBotEqualsCanonical) {
    EXPECT_EQ(resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, bot(9, 2)),
              canon(2));
}

TEST(ResolveAgentColorsTest, CanonicalOnTeamZeroBotIsMercAndHumanPlayerIsMixed) {
    EXPECT_EQ(resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, bot(9, 0)),
              canon(k_merc_team));
    ResolvedColors const h =
        resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, human(9, 0));
    EXPECT_EQ(h.team, k_merc_colors.team);
    EXPECT_EQ(h.effect, k_merc_colors.effect);
    EXPECT_EQ(h.player,
              mixPercent(k_merc_colors.player, k_own_player, k_canonical_own_player_percent));
}

TEST(ResolveAgentColorsTest, OverridesAreIgnoredUnderDefaultAndCanonical) {
    for (ColorScheme s : {ColorScheme::k_default, ColorScheme::k_canonical}) {
        for (ColorIdentity const& who : {human(7, 1), human(8, 1), human(9, 2), bot(10, 2)}) {
            EXPECT_EQ(
                resolveAgentColors(settings(s, sideAll(k_mix_a), sideAll(k_mix_b)), k_viewer, who),
                resolveAgentColors(settings(s), k_viewer, who));
        }
    }
}

TEST(ResolveAgentColorsTest, OverrideAtZeroPercentEqualsCanonical) {
    for (ColorIdentity const& who : {human(7, 1), human(9, 2), bot(10, 2), human(11, 0)}) {
        EXPECT_EQ(resolveAgentColors(settings(ColorScheme::k_override), k_viewer, who),
                  resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, who));
    }
}

TEST(ResolveAgentColorsTest, OwnOverrideAtHundredRecoloursOwnSideOnly) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a));
    ResolvedColors const all_a{k_mix_a, k_mix_a, k_mix_a};
    EXPECT_EQ(resolveAgentColors(s, k_viewer, human(7, 1)), all_a);
    EXPECT_EQ(resolveAgentColors(s, k_viewer, bot(8, 1)), all_a);
    for (ColorIdentity const& who : {human(9, 2), bot(10, 2)}) {
        EXPECT_EQ(resolveAgentColors(s, k_viewer, who),
                  resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, who));
    }
}

TEST(ResolveAgentColorsTest, EnemyOverrideAtHundredRecoloursEnemySideOnly) {
    ColorSettings const s = settings(ColorScheme::k_override, {}, sideAll(k_mix_b));
    ResolvedColors const all_b{k_mix_b, k_mix_b, k_mix_b};
    EXPECT_EQ(resolveAgentColors(s, k_viewer, human(9, 2)), all_b);
    EXPECT_EQ(resolveAgentColors(s, k_viewer, bot(10, 2)), all_b);
    for (ColorIdentity const& who : {human(7, 1), bot(8, 1)}) {
        EXPECT_EQ(resolveAgentColors(s, k_viewer, who),
                  resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, who));
    }
}

TEST(ResolveAgentColorsTest, NeutralRelationIsUntouchedByOverrides) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a), sideAll(k_mix_b));
    ColorViewer const spectator{std::nullopt, k_spectator_team};
    for (ColorIdentity const& who : {human(9, 2), bot(10, 1), human(11, 0)}) {
        EXPECT_EQ(resolveAgentColors(s, spectator, who),
                  resolveAgentColors(settings(ColorScheme::k_canonical), spectator, who));
    }
}

// ---- resolveTeamColors

TEST(ResolveTeamColorsTest, DefaultAndCanonicalGiveTheCanonicalTriple) {
    for (ColorScheme s : {ColorScheme::k_default, ColorScheme::k_canonical}) {
        for (std::uint8_t t : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2},
                               std::uint8_t{k_max_teams}, k_out_of_range_team, k_spectator_team}) {
            EXPECT_EQ(
                resolveTeamColors(settings(s, sideAll(k_mix_a), sideAll(k_mix_b)), k_viewer, t),
                canon(t))
                << static_cast<int>(t);
        }
    }
}

TEST(ResolveTeamColorsTest, OverrideFollowsTeamRelation) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a), sideAll(k_mix_b));
    EXPECT_EQ(resolveTeamColors(s, k_viewer, 1), (ResolvedColors{k_mix_a, k_mix_a, k_mix_a}));
    EXPECT_EQ(resolveTeamColors(s, k_viewer, 2), (ResolvedColors{k_mix_b, k_mix_b, k_mix_b}));
    ColorViewer const spectator{std::nullopt, k_spectator_team};
    for (std::uint8_t t : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_EQ(resolveTeamColors(s, spectator, t), canon(t));
    }
}

// ---- resolveProjectileColor

TEST(ResolveProjectileColorTest, DefaultAndCanonicalReturnTheWeaponColour) {
    for (ColorScheme s : {ColorScheme::k_default, ColorScheme::k_canonical}) {
        ColorSettings const st = settings(s, sideAll(k_mix_a), sideAll(k_mix_b));
        EXPECT_EQ(resolveProjectileColor(st, k_viewer, 7, 1, k_weapon), k_weapon);
        EXPECT_EQ(resolveProjectileColor(st, k_viewer, 9, 2, k_weapon), k_weapon);
    }
}

TEST(ResolveProjectileColorTest, OverrideMixesTheSidesProjectileKeepingAlpha) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a), sideAll(k_mix_b));
    EXPECT_EQ(resolveProjectileColor(s, k_viewer, 7, 1, k_weapon),
              (Color{k_mix_a.r, k_mix_a.g, k_mix_a.b, k_weapon.a}));
    EXPECT_EQ(resolveProjectileColor(s, k_viewer, 9, 2, k_weapon),
              (Color{k_mix_b.r, k_mix_b.g, k_mix_b.b, k_weapon.a}));
    EXPECT_EQ(
        resolveProjectileColor(s, ColorViewer{std::nullopt, k_spectator_team}, 9, 2, k_weapon),
        k_weapon);
}

TEST(ResolveProjectileColorTest, OnlyTheProjectileOverrideApplies) {
    SideOverrides own = sideAll(k_mix_a);
    own.projectile = ColorOverride{};
    EXPECT_EQ(
        resolveProjectileColor(settings(ColorScheme::k_override, own), k_viewer, 7, 1, k_weapon),
        k_weapon);
}

// ---- palette

TEST(ColorPaletteTest, DefaultConstructedEqualsBuildFromDefaults) {
    EXPECT_EQ(ColorPalette{}, buildColorPalette(ColorSettings{}, ColorViewer{}));
}

TEST(ColorPaletteTest, PaletteTeamEqualsResolveTeamColorsForEveryIdSchemeAndViewer) {
    for (ColorScheme scheme : k_all_schemes) {
        ColorSettings const s = settings(scheme, sideAll(k_mix_a), sideAll(k_mix_b));
        for (ColorViewer v : {k_viewer, ColorViewer{std::nullopt, k_spectator_team}}) {
            ColorPalette const p = buildColorPalette(s, v);
            for (int t = 0; t <= 255; ++t) {
                auto const id = static_cast<std::uint8_t>(t);
                EXPECT_EQ(paletteTeam(p, id), resolveTeamColors(s, v, id)) << t;
            }
        }
    }
}

TEST(ColorPaletteTest, PaletteAgentAndProjectileEqualTheirResolvers) {
    for (ColorScheme scheme : k_all_schemes) {
        ColorSettings const s = settings(scheme, sideAll(k_mix_a), sideAll(k_mix_b));
        ColorPalette const p = buildColorPalette(s, k_viewer);
        for (ColorIdentity const& who :
             {human(7, 1), human(8, 1), human(9, 2), bot(10, 2), human(11, 0), bot(12, 0)}) {
            EXPECT_EQ(paletteAgent(p, who), resolveAgentColors(s, k_viewer, who));
            EXPECT_EQ(paletteProjectile(p, who.agent_id, who.team_id, k_weapon),
                      resolveProjectileColor(s, k_viewer, who.agent_id, who.team_id, k_weapon));
        }
    }
}

TEST(RefreshColorPaletteTest, SameInputsReturnFalseAndLeaveThePalette) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a));
    ColorPalette p = buildColorPalette(s, k_viewer);
    ColorPalette const before = p;
    EXPECT_FALSE(refreshColorPalette(p, s, k_viewer));
    EXPECT_EQ(p, before);
}

TEST(RefreshColorPaletteTest, ChangedOverrideSchemeOrViewerTeamRebuilds) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a));
    ColorSettings changed_override = s;
    changed_override.enemy.effect = ColorOverride{k_mix_b, 40};
    ColorSettings const changed_scheme = settings(ColorScheme::k_canonical, sideAll(k_mix_a));
    struct Case {
        ColorSettings settings;
        ColorViewer viewer;
    };
    for (Case const& c : {Case{changed_override, k_viewer}, Case{changed_scheme, k_viewer},
                          Case{s, ColorViewer{k_viewer.agent_id, 2}}}) {
        ColorPalette p = buildColorPalette(s, k_viewer);
        EXPECT_TRUE(refreshColorPalette(p, c.settings, c.viewer));
        EXPECT_EQ(p, buildColorPalette(c.settings, c.viewer));
    }
}

TEST(ColorRelationTest, ASetViewerIdMatchesOnlyThatIdAndZeroIsARealId) {
    EXPECT_EQ(colorRelation(ColorViewer{0, 1}, 0, 2), ColorRelation::k_own);
    EXPECT_EQ(colorRelation(ColorViewer{0, 0}, 0, 0), ColorRelation::k_own);
    EXPECT_EQ(colorRelation(ColorViewer{0, 1}, 1, 2), ColorRelation::k_enemy);
}

TEST(ColorRelationTest, ANulloptViewerIdNeverSelfMatchesAndFallsToTheTeamRule) {
    EXPECT_EQ(colorRelation(ColorViewer{std::nullopt, 1}, 0, 2), ColorRelation::k_enemy);
    EXPECT_EQ(colorRelation(ColorViewer{std::nullopt, 1}, 0, 1), ColorRelation::k_own);
    EXPECT_EQ(colorRelation(ColorViewer{std::nullopt, 0}, 0, 0), ColorRelation::k_enemy);
}

TEST(ResolveAgentColorsTest, SinglePlayerFfaViewerGetsTheOwnOverrideForItsSuitAndRounds) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a), sideAll(k_mix_b));
    ColorViewer const ffa{0, 0};
    EXPECT_EQ(resolveAgentColors(s, ffa, human(0, 0)), (ResolvedColors{k_mix_a, k_mix_a, k_mix_a}));
    // the own projectile path, reached by a self match on a numbered viewer
    Color const own_round = resolveProjectileColor(s, ColorViewer{5, 1}, 5, 2, k_weapon);
    EXPECT_EQ(resolveProjectileColor(s, ffa, 0, 0, k_weapon), own_round);
    EXPECT_NE(resolveProjectileColor(s, ColorViewer{std::nullopt, 0}, 0, 0, k_weapon), own_round);
}

TEST(RefreshColorPaletteTest, AChangeOfOnlyTheViewerAgentIdRebuilds) {
    ColorSettings const s = settings(ColorScheme::k_override, sideAll(k_mix_a), sideAll(k_mix_b));
    for (auto [from, to] : {std::pair{ColorViewer{std::nullopt, 1}, ColorViewer{0, 1}},
                            std::pair{ColorViewer{0, 1}, ColorViewer{std::nullopt, 1}},
                            std::pair{ColorViewer{0, 1}, ColorViewer{3, 1}}}) {
        ColorPalette p = buildColorPalette(s, from);
        EXPECT_TRUE(refreshColorPalette(p, s, to));
        EXPECT_EQ(p, buildColorPalette(s, to));
    }
}

// ---- MERC (team 0)

TEST(ResolveAgentColorsTest, CanonicalTeamZeroHumanPlayerLiesStrictlyOffBothEnds) {
    ASSERT_NE(k_merc_colors.player, k_own_player);
    ResolvedColors const h =
        resolveAgentColors(settings(ColorScheme::k_canonical), k_viewer, human(9, k_merc_team));
    EXPECT_NE(h.player, k_merc_colors.player);
    EXPECT_NE(h.player, k_own_player);
    EXPECT_TRUE(between(h.player.r, k_merc_colors.player.r, k_own_player.r));
    EXPECT_TRUE(between(h.player.g, k_merc_colors.player.g, k_own_player.g));
    EXPECT_TRUE(between(h.player.b, k_merc_colors.player.b, k_own_player.b));
}

// Under k_override the relation also depends on the team id, so only C is shared there.
TEST(ResolveAgentColorsTest, NonNumberedAgentsResolveLikeTeamZeroUnderDefaultAndCanonical) {
    ColorViewer const ffa{0, 0};
    for (ColorScheme scheme : {ColorScheme::k_default, ColorScheme::k_canonical}) {
        ColorSettings const s = settings(scheme, sideAll(k_mix_a), sideAll(k_mix_b));
        for (ColorViewer v : {k_viewer, ffa}) {
            for (std::uint8_t t : {k_spectator_team, k_out_of_range_team}) {
                EXPECT_EQ(resolveAgentColors(s, v, bot(9, t)), resolveAgentColors(s, v, bot(9, 0)))
                    << int{t};
                EXPECT_EQ(resolveAgentColors(s, v, human(9, t)),
                          resolveAgentColors(s, v, human(9, 0)))
                    << int{t};
            }
        }
    }
}

TEST(ResolveAgentColorsTest, DefaultTeamZeroHumanWearsMercArmourWithItsOwnColours) {
    ResolvedColors const h =
        resolveAgentColors(settings(ColorScheme::k_default), k_viewer, human(9, k_merc_team));
    EXPECT_EQ(h.team, k_merc_colors.team);
    EXPECT_EQ(h.player, k_own_player);
    EXPECT_EQ(h.effect, k_own_effect);
}

TEST(ResolveAgentColorsTest, OverrideAtZeroPercentEqualsCanonicalOnTeamZero) {
    ColorViewer const ffa{0, 0};
    for (ColorViewer v : {k_viewer, ffa}) {
        for (ColorIdentity const& who : {human(9, 0), bot(10, 0)}) {
            EXPECT_EQ(resolveAgentColors(settings(ColorScheme::k_override), v, who),
                      resolveAgentColors(settings(ColorScheme::k_canonical), v, who));
        }
    }
}

TEST(ResolveAgentColorsTest, FfaViewerEnemyOverrideAtHundredRecoloursAnotherMercFully) {
    ColorSettings const s = settings(ColorScheme::k_override, {}, sideAll(k_mix_b));
    ColorViewer const ffa{0, 0};
    ResolvedColors const all_b{k_mix_b, k_mix_b, k_mix_b};
    EXPECT_EQ(resolveAgentColors(s, ffa, human(5, k_merc_team)), all_b);
    EXPECT_EQ(resolveAgentColors(s, ffa, bot(6, k_merc_team)), all_b);
}

TEST(ResolveTeamColorsTest, TeamZeroIsTheMercTripleUnderDefaultAndCanonical) {
    ResolvedColors const merc{k_merc_colors.team, k_merc_colors.player, k_merc_colors.effect};
    for (ColorScheme s : {ColorScheme::k_default, ColorScheme::k_canonical}) {
        EXPECT_EQ(resolveTeamColors(settings(s), k_viewer, k_merc_team), merc);
        EXPECT_EQ(resolveTeamColors(settings(s), ColorViewer{0, 0}, k_merc_team), merc);
    }
}

TEST(ColorPaletteTest, NonNumberedIdsShareTeamZerosSlotForEverySchemeAndViewer) {
    for (ColorScheme scheme : k_all_schemes) {
        ColorSettings const s = settings(scheme, sideAll(k_mix_a), sideAll(k_mix_b));
        for (ColorViewer v : {k_viewer, ColorViewer{0, 0}}) {
            ColorPalette const p = buildColorPalette(s, v);
            EXPECT_EQ(paletteTeam(p, k_spectator_team), paletteTeam(p, 0));
            EXPECT_EQ(paletteTeam(p, k_out_of_range_team), paletteTeam(p, 0));
        }
    }
}

TEST(ColorPaletteTest, DefaultConstructedTeamZeroIsMerc) {
    EXPECT_EQ(ColorPalette{}.teams[0], canon(k_merc_team));
    EXPECT_EQ(canonicalPaletteTeams()[0], canon(k_merc_team));
}

TEST(ColorPaletteSmokeTest, CanonicalFfaPaletteDrawsABotMercAsTheMercTriple) {
    ColorPalette const palette =
        buildColorPalette(ColorSettings{.scheme = ColorScheme::k_canonical}, ColorViewer{0, 0});
    ResolvedColors const& team = paletteTeam(palette, k_merc_team);
    EXPECT_EQ(paletteAgent(palette, ColorIdentity{7, k_merc_team, std::nullopt, std::nullopt}),
              team);
    EXPECT_EQ(team, canon(k_merc_team));
    std::string const merc = teamDisplayName(k_merc_team);
    EXPECT_FALSE(merc.empty());
    for (std::uint8_t t = 1; t <= k_max_teams; ++t) EXPECT_NE(merc, teamDisplayName(t));
}

}  // namespace
}  // namespace unbound
