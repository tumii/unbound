/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/tutorial_input.hpp"

#include <gtest/gtest.h>

// shell/tutorial_input.hpp's applyTutorialGates: masks exactly per its own \detail -- one gate
// flag per group of actions, the always-masked trio, fov pass-through, and the completed
// identity.
namespace unbound::app {
namespace {

ActionLevels allTrue() {
    ActionLevels levels;
    levels.fill(true);
    return levels;
}

bool at(ActionLevels const& levels, InputAction action) {
    return levels[static_cast<std::size_t>(action)];
}

TEST(ApplyTutorialGatesTest, MoveGateControlsTheFourElementalMoveActions) {
    ui::TutorialGates gates;
    gates.move = false;
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_FALSE(at(masked, InputAction::k_move_left));
    EXPECT_FALSE(at(masked, InputAction::k_move_right));
    EXPECT_FALSE(at(masked, InputAction::k_move_forward));
    EXPECT_FALSE(at(masked, InputAction::k_move_back));

    gates.move = true;
    ActionLevels const allowed = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(allowed, InputAction::k_move_left));
    EXPECT_TRUE(at(allowed, InputAction::k_move_right));
    EXPECT_TRUE(at(allowed, InputAction::k_move_forward));
    EXPECT_TRUE(at(allowed, InputAction::k_move_back));
}

TEST(ApplyTutorialGatesTest, JumpGateControlsUpJumpAndUpJumpButUpJumpJetAlsoNeedsJet) {
    ui::TutorialGates gates;
    gates.jump = false;
    gates.jet = true;  // jet alone is not enough for k_up_jump_jet
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_FALSE(at(masked, InputAction::k_up));
    EXPECT_FALSE(at(masked, InputAction::k_jump));
    EXPECT_FALSE(at(masked, InputAction::k_up_jump));
    EXPECT_FALSE(at(masked, InputAction::k_up_jump_jet));

    gates.jump = true;
    gates.jet = false;  // jump alone is not enough for k_up_jump_jet either
    ActionLevels const jump_only = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(jump_only, InputAction::k_up));
    EXPECT_TRUE(at(jump_only, InputAction::k_jump));
    EXPECT_TRUE(at(jump_only, InputAction::k_up_jump));
    EXPECT_FALSE(at(jump_only, InputAction::k_up_jump_jet));

    gates.jump = true;
    gates.jet = true;
    ActionLevels const both = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(both, InputAction::k_up_jump_jet));
}

TEST(ApplyTutorialGatesTest, UpJetNeedsBothJumpAndJet) {
    for (bool const jump : {false, true}) {
        for (bool const jet : {false, true}) {
            ui::TutorialGates gates;
            gates.jump = jump;
            gates.jet = jet;
            ActionLevels const out = applyTutorialGates(allTrue(), gates, /*completed=*/false);
            EXPECT_EQ(at(out, InputAction::k_up_jet), jump && jet) << jump << jet;
        }
    }
}

TEST(ApplyTutorialGatesTest, CompletedPassesUpJet) {
    ui::TutorialGates gates;
    gates.jump = false;
    gates.jet = false;
    EXPECT_TRUE(
        at(applyTutorialGates(allTrue(), gates, /*completed=*/true), InputAction::k_up_jet));
}

TEST(ApplyTutorialGatesTest, SkiGateControlsDownSkiAndSkiDown) {
    ui::TutorialGates gates;
    gates.ski = false;
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_FALSE(at(masked, InputAction::k_down));
    EXPECT_FALSE(at(masked, InputAction::k_ski));
    EXPECT_FALSE(at(masked, InputAction::k_ski_down));

    gates.ski = true;
    ActionLevels const allowed = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(allowed, InputAction::k_down));
    EXPECT_TRUE(at(allowed, InputAction::k_ski));
    EXPECT_TRUE(at(allowed, InputAction::k_ski_down));
}

TEST(ApplyTutorialGatesTest, JetGateControlsJetAndParticipatesInUpJumpJet) {
    ui::TutorialGates gates;
    gates.jet = false;
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_FALSE(at(masked, InputAction::k_jet));

    gates.jet = true;
    gates.jump = true;
    ActionLevels const allowed = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(allowed, InputAction::k_jet));
}

TEST(ApplyTutorialGatesTest, FireGateControlsFire) {
    ui::TutorialGates gates;
    gates.fire = false;
    EXPECT_FALSE(at(applyTutorialGates(allTrue(), gates, false), InputAction::k_fire));
    gates.fire = true;
    EXPECT_TRUE(at(applyTutorialGates(allTrue(), gates, false), InputAction::k_fire));
}

// weapon_slot_1 (new: lets the granted ball launcher be re-selected from k_fire, before
// weapon_select opens the rest of the cycle at k_disc) passes k_weapon_slot_1 on its own, while
// every other selection/cycle action stays masked.
TEST(ApplyTutorialGatesTest, WeaponSlot1GateAloneLetsOnlySlotOneThroughWhileWeaponSelectIsClosed) {
    ui::TutorialGates gates;
    gates.weapon_slot_1 = true;
    gates.weapon_select = false;
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(masked, InputAction::k_weapon_slot_1));
    for (InputAction const a :
         {InputAction::k_weapon_slot_2, InputAction::k_weapon_slot_3, InputAction::k_weapon_slot_4,
          InputAction::k_weapon_slot_melee, InputAction::k_weapon_slot_arm,
          InputAction::k_weapon_next, InputAction::k_weapon_prev, InputAction::k_weapon_last}) {
        EXPECT_FALSE(at(masked, a)) << static_cast<int>(a);
    }
}

TEST(ApplyTutorialGatesTest, WeaponSelectGateControlsEverySlotAndCycleAction) {
    ui::TutorialGates gates;
    gates.weapon_select = false;
    ActionLevels const masked = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    for (InputAction const a :
         {InputAction::k_weapon_slot_1, InputAction::k_weapon_slot_2, InputAction::k_weapon_slot_3,
          InputAction::k_weapon_slot_4, InputAction::k_weapon_slot_melee,
          InputAction::k_weapon_slot_arm, InputAction::k_weapon_next, InputAction::k_weapon_prev,
          InputAction::k_weapon_last}) {
        EXPECT_FALSE(at(masked, a)) << static_cast<int>(a);
    }

    gates.weapon_select = true;
    ActionLevels const allowed = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    for (InputAction const a :
         {InputAction::k_weapon_slot_1, InputAction::k_weapon_slot_2, InputAction::k_weapon_slot_3,
          InputAction::k_weapon_slot_4, InputAction::k_weapon_slot_melee,
          InputAction::k_weapon_slot_arm, InputAction::k_weapon_next, InputAction::k_weapon_prev,
          InputAction::k_weapon_last}) {
        EXPECT_TRUE(at(allowed, a)) << static_cast<int>(a);
    }
}

// k_melee_attack follows gates.melee; k_attach follows gates.attach on its own.
TEST(ApplyTutorialGatesTest, MeleeAttackFollowsMeleeAndAttachFollowsItsOwnGate) {
    ui::TutorialGates gates;
    ActionLevels const all_other_gates_on = [&] {
        ui::TutorialGates g;
        g.move = g.jump = g.ski = g.jet = g.fire = g.view_toggle = g.throw_grenade = true;
        g.weapon_select = g.weapon_slot_1 = true;
        return applyTutorialGates(allTrue(), g, /*completed=*/false);
    }();
    EXPECT_FALSE(at(all_other_gates_on, InputAction::k_melee_attack))
        << "melee off must still mask melee_attack";
    EXPECT_FALSE(at(all_other_gates_on, InputAction::k_attach))
        << "attach off must still mask k_attach";

    gates.melee = true;
    ActionLevels const melee_open = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(melee_open, InputAction::k_melee_attack));
    EXPECT_FALSE(at(melee_open, InputAction::k_attach));

    gates = ui::TutorialGates{};
    gates.attach = true;
    ActionLevels const attach_open = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    EXPECT_TRUE(at(attach_open, InputAction::k_attach));
    EXPECT_FALSE(at(attach_open, InputAction::k_melee_attack));
}

// gates.melee alone decides k_melee_attack before completion; completion opens it regardless.
TEST(ApplyTutorialGatesTest, MeleeAttackIgnoresWeaponSelectAndOpensOnCompletion) {
    ui::TutorialGates gates;
    gates.weapon_select = true;
    EXPECT_FALSE(
        at(applyTutorialGates(allTrue(), gates, /*completed=*/false), InputAction::k_melee_attack));
    EXPECT_TRUE(at(applyTutorialGates(allTrue(), ui::TutorialGates{}, /*completed=*/true),
                   InputAction::k_melee_attack));
}

// throw_grenade (true from k_grenades on) gates
// k_throw on its own, independent of every other gate.
TEST(ApplyTutorialGatesTest, ThrowGrenadeGateControlsThrow) {
    ui::TutorialGates gates;
    gates.throw_grenade = false;
    EXPECT_FALSE(at(applyTutorialGates(allTrue(), gates, false), InputAction::k_throw));
    gates.throw_grenade = true;
    EXPECT_TRUE(at(applyTutorialGates(allTrue(), gates, false), InputAction::k_throw));
}

TEST(ApplyTutorialGatesTest, FovLevelsAlwaysPassThroughUntouched) {
    ui::TutorialGates const gates;  // every gate false
    ActionLevels input = allTrue();
    ActionLevels const masked = applyTutorialGates(input, gates, /*completed=*/false);
    for (InputAction const a :
         {InputAction::k_fov_hold_in, InputAction::k_fov_hold_out, InputAction::k_fov_step_in,
          InputAction::k_fov_step_out, InputAction::k_fov_set_min, InputAction::k_fov_set_max,
          InputAction::k_fov_reset}) {
        EXPECT_TRUE(at(masked, a)) << static_cast<int>(a);
    }

    input.fill(false);
    ActionLevels const still_false = applyTutorialGates(input, gates, /*completed=*/false);
    for (InputAction const a :
         {InputAction::k_fov_hold_in, InputAction::k_fov_hold_out, InputAction::k_fov_step_in,
          InputAction::k_fov_step_out, InputAction::k_fov_set_min, InputAction::k_fov_set_max,
          InputAction::k_fov_reset}) {
        EXPECT_FALSE(at(still_false, a)) << static_cast<int>(a);
    }
}

TEST(ApplyTutorialGatesTest, CompletedReturnsLevelsEntirelyUnchangedEvenWithEveryGateOff) {
    ui::TutorialGates const gates;  // every gate false
    ActionLevels const input = allTrue();
    ActionLevels const result = applyTutorialGates(input, gates, /*completed=*/true);
    EXPECT_EQ(result, input);
}

TEST(ApplyTutorialGatesTest, AllGatesFalseLeavesOnlyFovAndPreviewLevelsSurviving) {
    ui::TutorialGates const gates;  // every gate false
    ActionLevels const result = applyTutorialGates(allTrue(), gates, /*completed=*/false);
    for (std::size_t i = 0; i < result.size(); ++i) {
        auto const action = static_cast<InputAction>(i);
        bool const passes_through =
            action == InputAction::k_fov_hold_in || action == InputAction::k_fov_hold_out ||
            action == InputAction::k_fov_step_in || action == InputAction::k_fov_step_out ||
            action == InputAction::k_fov_set_min || action == InputAction::k_fov_set_max ||
            action == InputAction::k_fov_reset || action == InputAction::k_trajectory_preview ||
            action == InputAction::k_marker_laser;
        EXPECT_EQ(result[i], passes_through) << "action index " << i;
    }
}

}  // namespace
}  // namespace unbound::app
