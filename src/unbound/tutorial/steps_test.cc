/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/steps.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"

// The course table's contract: one row per phase, the zone names, the unlock fold against the
// gate phases ui::TutorialGates documents, the HUD visibility phases ui::TutorialView documents,
// valid inventories, the checklist groups, entry effects and popups.
namespace unbound::tutorial {
namespace {

Phase phaseAt(std::size_t i) { return static_cast<Phase>(i); }

bool atLeast(Phase p, Phase from) { return static_cast<int>(p) >= static_cast<int>(from); }

TEST(StepsTest, EveryRowCarriesItsOwnPhase) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(step(phaseAt(i)).phase, phaseAt(i)) << i;
    }
}

TEST(StepsTest, TargetZoneNameIsSetExactlyForTheDocumentedPhases) {
    auto const expected = [](Phase p) -> std::optional<std::string_view> {
        switch (p) {
            case Phase::k_move_left:
                return "move_left";
            case Phase::k_move_right:
                return "move_right";
            case Phase::k_step:
                return "step";
            case Phase::k_bowl_exit:
                return "bowl_exit";
            case Phase::k_building:
                return "building";
            case Phase::k_gap:
                return "gap";
            case Phase::k_arena:
                return "room_4";
            case Phase::k_balcony:
                return "balcony_north";
            case Phase::k_roof:
                return "roof_edge";
            case Phase::k_leg_a:
                return "pillar_a";
            case Phase::k_leg_b:
                return "pillar_b";
            case Phase::k_leg_c:
                return "pillar_c";
            case Phase::k_leg_d:
                return "pillar_d";
            case Phase::k_leg_e:
                return "roof";
            case Phase::k_pipe:
                return "pipe_mouth";
            case Phase::k_armory:
                return "top_floor";
            case Phase::k_tunnel:
                return "tunnel_entrance";
            case Phase::k_volcano:
                return "volcano_bottom";
            default:
                return std::nullopt;
        }
    };
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(targetZoneName(phaseAt(i)), expected(phaseAt(i))) << i;
    }
}

TEST(StepsTest, GatesOpenAtTheirDocumentedPhases) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        ui::TutorialGates const g = gatesFor(unlocksAt(p));
        EXPECT_EQ(g.move, atLeast(p, Phase::k_move_left)) << i;
        EXPECT_EQ(g.jump, atLeast(p, Phase::k_jump)) << i;
        EXPECT_EQ(g.ski, atLeast(p, Phase::k_ski)) << i;
        EXPECT_EQ(g.jet, atLeast(p, Phase::k_building)) << i;
        EXPECT_EQ(g.melee, atLeast(p, Phase::k_melee)) << i;
        EXPECT_EQ(g.fire, atLeast(p, Phase::k_fire)) << i;
        EXPECT_EQ(g.weapon_slot_1, atLeast(p, Phase::k_fire)) << i;
        EXPECT_EQ(g.weapon_select, atLeast(p, Phase::k_disc)) << i;
        EXPECT_EQ(g.throw_grenade, atLeast(p, Phase::k_grenades)) << i;
        EXPECT_EQ(g.view_toggle, atLeast(p, Phase::k_view_3d)) << i;
        EXPECT_EQ(g.attach, atLeast(p, Phase::k_leg_a)) << i;
        EXPECT_EQ(g.map_screen, atLeast(p, Phase::k_map)) << i;
        EXPECT_EQ(g.loadout_screen, atLeast(p, Phase::k_loadout)) << i;
        EXPECT_FALSE(g.side_view) << i;
    }
}

void expectAllGates(ui::TutorialGates const& g, bool open) {
    EXPECT_EQ(g.move, open);
    EXPECT_EQ(g.jump, open);
    EXPECT_EQ(g.ski, open);
    EXPECT_EQ(g.jet, open);
    EXPECT_EQ(g.fire, open);
    EXPECT_EQ(g.weapon_slot_1, open);
    EXPECT_EQ(g.weapon_select, open);
    EXPECT_EQ(g.view_toggle, open);
    EXPECT_EQ(g.throw_grenade, open);
    EXPECT_EQ(g.side_view, open);
    EXPECT_EQ(g.attach, open);
    EXPECT_EQ(g.melee, open);
    EXPECT_EQ(g.map_screen, open);
    EXPECT_EQ(g.loadout_screen, open);
}

TEST(StepsTest, AllUnlocksOpenEveryGate) { expectAllGates(gatesFor(k_all_unlocks), true); }

TEST(StepsTest, NoUnlocksCloseEveryGate) { expectAllGates(gatesFor(0), false); }

TEST(StepsTest, HudRowsBecomeVisibleAtTheirDocumentedPhases) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        EXPECT_EQ(meleeVisibleForPhase(p), atLeast(p, Phase::k_melee)) << i;
        EXPECT_EQ(armVisibleForPhase(p), atLeast(p, Phase::k_grenades)) << i;
        EXPECT_EQ(energyBarVisibleForPhase(p), atLeast(p, Phase::k_building)) << i;
        EXPECT_EQ(healthBarsVisibleForPhase(p), atLeast(p, Phase::k_fire)) << i;
    }
}

TEST(StepsTest, EveryPhaseInventoryIsValidInEverySuitWithItsSpawnSlotFilled) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        auto const weapons = weaponsForPhase(p);
        for (suit::SuitType const suit :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            EXPECT_TRUE(validateLoadout(Loadout{suit, weapons}))
                << i << " suit " << static_cast<int>(suit);
        }
        ASSERT_LT(spawnSlotForPhase(p), weapons.size()) << i;
        EXPECT_NE(weapons[spawnSlotForPhase(p)], weapon::WeaponType::k_none) << i;
    }
}

TEST(StepsTest, TaskGroupStartIsTheFirstPhaseOfItsGroup) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        Phase const start = taskGroupStart(p);
        EXPECT_EQ(taskGroup(start), taskGroup(p)) << i;
        EXPECT_LE(static_cast<std::size_t>(start), i) << i;
        if (start != Phase::k_name) {
            Phase const before = phaseAt(static_cast<std::size_t>(start) - 1);
            EXPECT_NE(taskGroup(before), taskGroup(p)) << i;
        }
    }
}

TEST(StepsTest, EntryEffectsSitOnlyOnFireDiscArenaBossAndTheGrantingLegs) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        EntryEffect const expected =
            (p == Phase::k_fire || p == Phase::k_disc || p == Phase::k_leg_b ||
             p == Phase::k_leg_d || p == Phase::k_leg_e)
                ? EntryEffect::k_grant_weapons
            : p == Phase::k_boss   ? EntryEffect::k_spawn_boss
            : p == Phase::k_arena  ? EntryEffect::k_open_group
            : p == Phase::k_booths ? EntryEffect::k_spawn_bots
                                   : EntryEffect::k_none;
        EXPECT_EQ(step(p).entry, expected) << i;
    }
    EXPECT_EQ(step(Phase::k_arena).blocker_group, 4);
}

TEST(StepsTest, NoRowOpensSideViewOrTeamsAndOnlyLegAOpensAttach) {
    UnlockSet const never = unlockBit(Unlock::k_side_view) | unlockBit(Unlock::k_teams);
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        EXPECT_EQ(step(phaseAt(i)).opens & never, 0U) << i;
        EXPECT_EQ((step(phaseAt(i)).opens & unlockBit(Unlock::k_attach)) != 0,
                  phaseAt(i) == Phase::k_leg_a)
            << i;
    }
}

TEST(StepsTest, PopupsSitOnlyOnTheTeachingRows) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        std::optional<ui::TutorialPopupKind> expected;
        if (p == Phase::k_disc) expected = ui::TutorialPopupKind::k_shield;
        if (p == Phase::k_grenades) expected = ui::TutorialPopupKind::k_grenades;
        if (p == Phase::k_map) expected = ui::TutorialPopupKind::k_map_screen;
        if (p == Phase::k_loadout) expected = ui::TutorialPopupKind::k_loadout_screen;
        if (p == Phase::k_done) expected = ui::TutorialPopupKind::k_complete;
        EXPECT_EQ(step(p).popup, expected) << i;
    }
}

bool mentionsMouseWheel(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("mouse wheel") != std::string::npos;
}

bool mentions(std::string_view text, std::string_view word) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find(word) != std::string::npos;
}

TEST(StepsTest, NoRowTextNamesThePistol) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Step const& row = step(phaseAt(i));
        EXPECT_FALSE(mentions(row.task, "pistol")) << i;
        EXPECT_FALSE(mentions(row.message, "pistol")) << i;
        EXPECT_FALSE(mentions(row.hint, "pistol")) << i;
    }
}

TEST(StepsTest, TheFireAndShieldedRowsNameTheRevolver) {
    for (Phase const p : {Phase::k_fire, Phase::k_shielded}) {
        EXPECT_TRUE(mentions(step(p).task, "revolver") || mentions(step(p).message, "revolver"))
            << static_cast<int>(p);
    }
}

TEST(StepsTest, OnlyTheMoveRightRowMentionsTheMouseWheel) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        EXPECT_EQ(mentionsMouseWheel(step(p).message), p == Phase::k_move_right) << i;
    }
}

TEST(StepsTest, GroupRulesNameAnExistingBlockerGroup) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Step const& s = step(phaseAt(i));
        if (s.rule == CompletionRule::k_group_cleared ||
            s.rule == CompletionRule::k_group_hit_or_cleared ||
            s.rule == CompletionRule::k_group_meleed || s.entry == EntryEffect::k_open_group) {
            EXPECT_LT(s.blocker_group, k_blocker_group_count) << i;
        }
    }
}

// isTechniqueRule's own doc: exactly the five k_in_zone_after_* rules.
TEST(StepsTest, IsTechniqueRuleHoldsForExactlyTheFiveTechniqueRules) {
    for (std::uint8_t r = 0; r <= static_cast<std::uint8_t>(CompletionRule::k_in_zone_after_dash);
         ++r) {
        auto const rule = static_cast<CompletionRule>(r);
        bool const expected = rule == CompletionRule::k_in_zone_after_wall_ride ||
                              rule == CompletionRule::k_in_zone_after_blast_jump ||
                              rule == CompletionRule::k_in_zone_after_rubber_bounce ||
                              rule == CompletionRule::k_in_zone_after_grapple ||
                              rule == CompletionRule::k_in_zone_after_dash;
        EXPECT_EQ(isTechniqueRule(rule), expected) << +r;
    }
    EXPECT_FALSE(isTechniqueRule(CompletionRule::k_in_zone));
}

TEST(StepsTest, TheArmoryStepCompletesOnTheTopFloorAfterADashWithAHint) {
    EXPECT_EQ(step(Phase::k_armory).rule, CompletionRule::k_in_zone_after_dash);
    EXPECT_EQ(targetZoneName(Phase::k_armory), std::optional<std::string_view>("top_floor"));
    EXPECT_FALSE(step(Phase::k_armory).hint.empty());
}

// A technique rule completes in the row's target zone and shows the row's hint on a landing
// without the technique, so both must be there.
TEST(StepsTest, EveryTechniqueRowHasATargetZoneAndAHint) {
    std::size_t technique_rows = 0;
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Step const& s = step(phaseAt(i));
        if (!isTechniqueRule(s.rule)) continue;
        ++technique_rows;
        EXPECT_FALSE(s.target_zone.empty()) << i;
        EXPECT_FALSE(s.hint.empty()) << i;
    }
    EXPECT_EQ(technique_rows, 5U);
}

TEST(StepsTest, LegCHasTheBowlHint) { EXPECT_FALSE(step(Phase::k_leg_c).hint.empty()); }

TEST(StepsTest, AttachIsUnlockedFromLegAButNotOnTheRoof) {
    EXPECT_NE(unlocksAt(Phase::k_leg_a) & unlockBit(Unlock::k_attach), 0U);
    EXPECT_EQ(unlocksAt(Phase::k_roof) & unlockBit(Unlock::k_attach), 0U);
}

TEST(StepsTest, TheMapScreenIsUnlockedFromTheMapStepButNotOnLegE) {
    EXPECT_NE(unlocksAt(Phase::k_map) & unlockBit(Unlock::k_map_screen), 0U);
    EXPECT_EQ(unlocksAt(Phase::k_leg_e) & unlockBit(Unlock::k_map_screen), 0U);
    EXPECT_TRUE(gatesFor(unlockBit(Unlock::k_map_screen)).map_screen);
    EXPECT_FALSE(gatesFor(static_cast<UnlockSet>(k_all_unlocks & ~unlockBit(Unlock::k_map_screen)))
                     .map_screen);
}

TEST(StepsTest, PickableIsSetOnExactlyTheRoofTheFiveLegsTheArmoryAndTheVolcano) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        bool const expected = p == Phase::k_roof ||
                              (atLeast(p, Phase::k_leg_a) && !atLeast(p, Phase::k_map)) ||
                              p == Phase::k_armory || p == Phase::k_volcano;
        EXPECT_EQ(step(p).pickable, expected) << i;
    }
}

TEST(StepsTest, TheMapStepCompletesOnASpawnPick) {
    EXPECT_EQ(step(Phase::k_map).rule, CompletionRule::k_spawn_picked);
    EXPECT_EQ(targetZoneName(Phase::k_map), std::nullopt);
}

TEST(StepsTest, TheLoadoutStepFollowsTheBotsInTheirGroupAndCompletesOnTheVisit) {
    EXPECT_EQ(static_cast<std::size_t>(Phase::k_bots) + 1,
              static_cast<std::size_t>(Phase::k_loadout));
    EXPECT_LT(static_cast<std::size_t>(Phase::k_loadout), static_cast<std::size_t>(Phase::k_done));
    EXPECT_EQ(step(Phase::k_loadout).rule, CompletionRule::k_loadout_visited);
    EXPECT_EQ(targetZoneName(Phase::k_loadout), std::nullopt);
    EXPECT_EQ(taskGroup(Phase::k_loadout), taskGroup(Phase::k_bots));
    EXPECT_NE(unlocksAt(Phase::k_loadout) & unlockBit(Unlock::k_loadout_screen), 0U);
    EXPECT_EQ(unlocksAt(Phase::k_bots) & unlockBit(Unlock::k_loadout_screen), 0U);
}

TEST(StepsTest, TheBotsStepFollowsTheBoothsAndCompletesOnTheBotsDestroyed) {
    EXPECT_LT(static_cast<std::size_t>(Phase::k_bots), static_cast<std::size_t>(Phase::k_done));
    EXPECT_EQ(step(Phase::k_bots).rule, CompletionRule::k_bots_destroyed);
    EXPECT_EQ(step(Phase::k_booths).entry, EntryEffect::k_spawn_bots);
    EXPECT_EQ(targetZoneName(Phase::k_bots), std::nullopt);
    EXPECT_EQ(taskGroup(Phase::k_bots), taskGroup(Phase::k_booths));
    EXPECT_EQ(weaponsForPhase(Phase::k_bots), weaponsForPhase(Phase::k_booths));
    EXPECT_FALSE(step(Phase::k_bots).task.empty());
    EXPECT_FALSE(step(Phase::k_bots).message.empty());
    EXPECT_FALSE(isTechniqueRule(CompletionRule::k_bots_destroyed));
}

TEST(StepsTest, TheFinaleFollowsTheLoadoutInOrderThenKDone) {
    auto const at = [](Phase p) { return static_cast<std::size_t>(p); };
    EXPECT_EQ(at(Phase::k_loadout) + 1, at(Phase::k_tunnel));
    EXPECT_EQ(at(Phase::k_tunnel) + 1, at(Phase::k_volcano));
    EXPECT_EQ(at(Phase::k_volcano) + 1, at(Phase::k_grab));
    EXPECT_EQ(at(Phase::k_grab) + 1, at(Phase::k_capture));
    EXPECT_EQ(at(Phase::k_capture) + 1, at(Phase::k_done));
    EXPECT_EQ(at(Phase::k_done) + 1, k_phase_count);
}

TEST(StepsTest, TheFinaleRowsHaveTheirRulesTargetsAndOneGroupWithKDone) {
    EXPECT_EQ(step(Phase::k_tunnel).rule, CompletionRule::k_in_zone);
    EXPECT_EQ(step(Phase::k_volcano).rule, CompletionRule::k_in_zone);
    EXPECT_EQ(step(Phase::k_grab).rule, CompletionRule::k_flag_grabbed);
    EXPECT_EQ(step(Phase::k_capture).rule, CompletionRule::k_flag_captured);
    EXPECT_EQ(step(Phase::k_done).rule, CompletionRule::k_never);
    EXPECT_EQ(targetZoneName(Phase::k_grab), std::nullopt);
    EXPECT_EQ(targetZoneName(Phase::k_capture), std::nullopt);
    EXPECT_EQ(weaponsForPhase(Phase::k_done), weaponsForPhase(Phase::k_loadout));
    for (Phase p : {Phase::k_tunnel, Phase::k_volcano, Phase::k_grab, Phase::k_capture}) {
        EXPECT_EQ(taskGroup(p), taskGroup(Phase::k_tunnel)) << static_cast<int>(p);
        EXPECT_FALSE(step(p).task.empty()) << static_cast<int>(p);
        EXPECT_FALSE(step(p).message.empty()) << static_cast<int>(p);
        auto expected_weapons = weaponsForPhase(Phase::k_loadout);
        expected_weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_none;
        EXPECT_EQ(weaponsForPhase(p), expected_weapons) << static_cast<int>(p);
        EXPECT_FALSE(isTechniqueRule(step(p).rule)) << static_cast<int>(p);
    }
    EXPECT_NE(taskGroup(Phase::k_tunnel), taskGroup(Phase::k_loadout));
    EXPECT_EQ(taskGroup(Phase::k_done), taskGroup(Phase::k_tunnel));
    EXPECT_EQ(taskGroupStart(Phase::k_capture), Phase::k_tunnel);
}

TEST(StepsTest, FlagMarkersUnlockAtTheGrabStepAndStayOpen) {
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        Phase const p = phaseAt(i);
        EXPECT_EQ((unlocksAt(p) & unlockBit(Unlock::k_flags)) != 0U, atLeast(p, Phase::k_grab))
            << i;
    }
}

// -- faceZoneName ---------------------------------------------------------------------------------

TEST(StepsTest, FaceZoneNameNamesTheSixFaceRowsZones) {
    using Name = std::optional<std::string_view>;
    EXPECT_EQ(faceZoneName(Phase::k_map), Name{"pipe_mouth"});
    EXPECT_EQ(faceZoneName(Phase::k_booths), Name{"tunnel_entrance"});
    EXPECT_EQ(faceZoneName(Phase::k_loadout), Name{"tunnel_entrance"});
    EXPECT_EQ(faceZoneName(Phase::k_bots), Name{"bot_ring"});
    EXPECT_EQ(faceZoneName(Phase::k_grab), Name{k_core_stand_zone_name});
    EXPECT_EQ(faceZoneName(Phase::k_capture), Name{k_deep_stand_zone_name});
}

TEST(StepsTest, FaceZoneNameFallsBackToTheTargetZone) {
    EXPECT_EQ(faceZoneName(Phase::k_leg_a), std::optional<std::string_view>{"pillar_a"});
    for (std::size_t i = 0; i < k_phase_count; ++i) {
        if (!step(phaseAt(i)).face_zone.empty()) continue;
        EXPECT_EQ(faceZoneName(phaseAt(i)), targetZoneName(phaseAt(i))) << i;
    }
}

TEST(StepsTest, FaceZoneNameIsNulloptForNameAndDone) {
    EXPECT_FALSE(faceZoneName(Phase::k_name).has_value());
    EXPECT_FALSE(faceZoneName(Phase::k_done).has_value());
}

// Every name bound to a brace-free text, so a `{` left after substitution is a placeholder
// ui::TutorialKeyNames does not know.
TEST(StepsTest, TheLegAAndLegEMessagesUseOnlyKnownPlaceholders) {
    ui::TutorialKeyNames names;
    for (std::string* n :
         {&names.left, &names.right, &names.up, &names.down, &names.jet, &names.fire, &names.slot1,
          &names.slot2, &names.respawn, &names.side_view, &names.toggle_view, &names.chat,
          &names.throw_grenade, &names.melee, &names.map, &names.loadout, &names.forward,
          &names.marker_laser}) {
        *n = "K";
    }
    for (Phase p : {Phase::k_leg_a, Phase::k_leg_e}) {
        std::string_view const message = step(p).message;
        ASSERT_FALSE(message.empty()) << static_cast<int>(p);
        std::string const out = ui::substituteKeyNames(message, names);
        EXPECT_EQ(out.find('{'), std::string::npos) << out;
        EXPECT_EQ(out.find('}'), std::string::npos) << out;
    }
}

}  // namespace
}  // namespace unbound::tutorial
