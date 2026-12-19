/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/human_arm_pose.hpp"

#include "src/unbound/animation/arm_bust.hpp"

namespace unbound {

namespace {

/// \brief `v` turned by the rotation vector `turn` (axis times angle, radians, components along
///   `chest`'s `right`, `forward`, `up`; Rodrigues' formula); `v` itself when `turn` is zero.
/// \pre `chest`'s axes unit and orthogonal.
Vec3<double> turnedInChest(Vec3<double> const& v, Vec3<double> const& turn,
                           BoneFrame const& chest) {
    double const angle = magnitude(turn);
    if (angle == 0.0) return v;
    Vec3<double> const axis =
        (chest.right * turn.x + chest.forward * turn.y + chest.up * turn.z) / angle;
    double const c = std::cos(angle);
    return v * c + cross(axis, v) * std::sin(angle) + axis * (dot(axis, v) * (1.0 - c));
}

/// \brief `target` moved by `offset` in `chest`'s frame: its palm by `chest.right * o.x +
///   chest.forward * o.y + chest.up * o.z` mm (`o = offset.palm`), its `forward` and `up` turned
///   by `offset.turn`; its grip unchanged. A zero vector changes nothing of its part.
/// \pre `chest`'s axes unit and orthogonal.
detail::HandTarget offsetHand(detail::HandTarget target, HandOffset const& offset,
                              BoneFrame const& chest) {
    Vec3<double> const o = offset.palm;
    if (o.x != 0.0 || o.y != 0.0 || o.z != 0.0) {
        target.palm = target.palm +
                      (chest.right * o.x + chest.forward * o.y + chest.up * o.z) * Length{1.0 * mm};
    }
    target.forward = turnedInChest(target.forward, offset.turn, chest);
    target.up = turnedInChest(target.up, offset.turn, chest);
    return target;
}

}  // namespace

namespace detail {

HoldTargets settledHoldTargets(PlayerState const& state, WeaponAim const& aim,
                               WeaponBoxPose const& held, SkeletonPose const& torso,
                               SteadyPitchInterval steady_pitch, Vec3<Length> const& right_pole) {
    using Category = weapon::WeaponCategoryType;
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    HumanArmPose const ready_left = readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = readyArmPose(torso, BodySide::k_right);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const held_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(current)];
    Category const carrier = carrierClass(suit, state.spawn.loadout.weapons, current);
    HoldTargets targets{.left = readyHand(suit, ready_left), .right = readyHand(suit, ready_right)};
    // ISSUE 26-11-28-20 Heavy switch and steady: second gun in the hand, yellow grip fingers, left
    // arm across the helmet
    targets.left_ready_share = 1.0;
    switch (carrier) {
        case Category::k_side_arm:
        case Category::k_small:
        case Category::k_medium: {
            targets.grip_box = held;
            targets.grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(held_weapon));
            targets.right_hold = HandHold::k_grip;
            targets.right = gripTarget(targets.grip_box, held_weapon, suit, BodySide::k_right);
            targets.right_hint = poleBendHint(ready_right.shoulder, right_pole,
                                              defaultElbowHint(chest, BodySide::k_right));
            if (carrier == Category::k_side_arm) {
                // ISSUE 26-11-28-17 The released and half-released left hand reads badly
                double const support_weight =
                    std::min(steadyWeight(supportMargin(suit, targets.grip_box, held_weapon,
                                                        ready_left.shoulder)),
                             steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)));
                if (support_weight <= 0.0) break;
                HandTarget const support = supportHandTarget(suit, targets.grip_box, held_weapon);
                if (support_weight >= 1.0) {
                    targets.left_hold = HandHold::k_support;
                    targets.left = support;
                    targets.left_ready_share = 0.0;
                    break;
                }
                targets.left =
                    turnedHand(targets.left, support, support_weight, chest.right, -chest.right);
                targets.left_hold = support_weight >= 0.5 ? HandHold::k_support : HandHold::k_ready;
                targets.left_eased = support_weight < 0.5;
                targets.left_ready_share = std::max(0.0, 1.0 - (2.0 * support_weight));
                break;
            }
            double const weight = std::min(
                steadyWeight(steadyMargin(suit, held, held_weapon, carrier, ready_left.shoulder)),
                steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)));
            if (weight <= 0.0) break;
            std::optional<Vec3<Length>> const steady =
                leftSteadyPoint(steadyBox(suit, targets.grip_box, held_weapon, carrier),
                                ready_left.shoulder, reach * k_steady_reach_fraction);
            if (!steady.has_value()) break;
            double const tilt = steadyTilt(suit);
            Vec3<double> const steady_forward =
                targets.grip_box.forward * std::cos(tilt) + targets.grip_box.up * std::sin(tilt);
            Vec3<double> const steady_up =
                targets.grip_box.forward * std::sin(tilt) - targets.grip_box.up * std::cos(tilt);
            HandTarget const steady_target =
                handFromWrist(suit, *steady, steady_forward, steady_up, HandGrip::k_cradle);
            if (weight >= 1.0) {
                targets.left_hold = HandHold::k_steady;
                targets.left = steady_target;
                targets.left_ready_share = 0.0;
                break;
            }
            targets.left =
                turnedHand(targets.left, steady_target, weight, chest.right, -chest.right);
            targets.left_hold = weight >= 0.5 ? HandHold::k_steady : HandHold::k_ready;
            targets.left_eased = weight < 0.5;
            targets.left_ready_share = std::max(0.0, 1.0 - (2.0 * weight));
            break;
        }
        case Category::k_large:
        case Category::k_arm:
        case Category::k_melee:
        case Category::k_none:
        case Category::k_count:
            break;
    }
    if (laserShown(state) || carrier == Category::k_arm) {
        targets.left_hold = HandHold::k_laser;
        targets.left_eased = false;
        targets.left_ready_share = 0.0;
        targets.left =
            handFromWrist(suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction),
                          aim.frame, levelUp(aim.frame, chest.right), HandGrip::k_fist);
    }
    return targets;
}

HumanArmPoses solvedHoldArms(PlayerState const& state, SkeletonPose const& torso,
                             HoldTargets const& targets, Vec3<double> const& left_hint,
                             double ready_elbow_share) {
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    HumanArmPose const ready_left = readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = readyArmPose(torso, BodySide::k_right);
    HumanArmPoses poses{.left = ready_left, .right = ready_right};
    if (targets.left_hold != HandHold::k_ready || targets.left_eased) {
        Vec3<double> hint =
            targets.left_hold == HandHold::k_reload
                ? left_hint
                : targets.left_hint.value_or(targets.left_hold == HandHold::k_steady ||
                                                     targets.left_hold == HandHold::k_support ||
                                                     targets.left_hold == HandHold::k_ready
                                                 ? supportElbowHint(chest)
                                                 : -chest.right - chest.up);
        if (targets.left_hold != HandHold::k_reload && targets.left_ready_share > 0.0) {
            Vec3<double> const usual = normalized(hint);
            hint = blendedHint(readyElbowHint(ready_left, usual), usual,
                               1.0 - std::min(targets.left_ready_share, 1.0));
        }
        poses.left =
            solvedArmPose(state, ready_left, targets.left, hint, targets.left_hold, chest.right);
        if (targets.left_hold == HandHold::k_reload && ready_elbow_share > 0.0) {
            poses.left.elbow =
                poses.left.elbow + (ready_left.elbow - poses.left.elbow) * ready_elbow_share;
        }
    }
    if (targets.right_hold != HandHold::k_ready) {
        poses.right = solvedArmPose(state, ready_right, targets.right,
                                    targets.right_hint.value_or(chest.right - chest.up),
                                    targets.right_hold, chest.right);
        poses.right.open_share = targets.right_open_share;
    }
    double const swivel = bustClearSwivelDeg(state.spawn.suit_type, poses.right, torso);
    if (swivel != 0.0) poses.right = swivelledElbow(poses.right, swivel);
    return poses;
}

}  // namespace detail

HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                              WeaponBoxPose const& held, SteadyPitchInterval steady_pitch,
                              Vec3<Length> const& right_pole, BodyMotion const& motion) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    return detail::solvedHoldArms(
        state, torso, detail::settledHoldTargets(state, aim, held, torso, steady_pitch, right_pole),
        -chest.right - chest.up, 0.0);
}

HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                              WeaponBoxPose const& held, SteadyPitchInterval steady_pitch,
                              BodyMotion const& motion) {
    return settledHoldArms(
        state, aim, held, steady_pitch,
        holdElbowPole(state, aim.frame,
                      holdClassForSlot(state.spawn.suit_type,
                                       static_cast<InventorySlot>(state.live.slots.current),
                                       state.spawn.loadout.weapons)),
        motion);
}

HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                              WeaponBoxPose const& held, BodyMotion const& motion) {
    return settledHoldArms(
        state, aim, held,
        steadyPitchInterval(
            state.spawn.suit_type,
            state.spawn.loadout.weapons[static_cast<std::size_t>(state.live.slots.current)]),
        motion);
}

HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                            BodyMotion const& motion, AgentPresentation const& presentation) {
    using Category = weapon::WeaponCategoryType;
    using detail::HandTarget;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    HandGeometry const& hand = suitHand(suit);
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    Length const to_palm = MilliMeterF64{hand.wrist_to_palm};
    HumanArmPose const ready_left = detail::readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = detail::readyArmPose(torso, BodySide::k_right);
    if (speedLanceOut(state)) {
        SpeedLanceHands const lance = speedLanceHands(state, ready_left.shoulder);
        HumanArmPoses const held{
            .left = detail::solvedArmPose(
                state, ready_left,
                HandTarget{lance.left.palm, lance.left.forward, lance.left.up, HandGrip::k_fist},
                -chest.right - chest.up, HandHold::k_lance, chest.right),
            .right = detail::solvedArmPose(state, ready_right,
                                           HandTarget{lance.right.palm, lance.right.forward,
                                                      lance.right.up, HandGrip::k_cradle},
                                           detail::defaultElbowHint(chest, BodySide::k_right),
                                           HandHold::k_lance, chest.right)};
        return held;
    }
    HandTarget const ready_left_hand = detail::readyHand(suit, ready_left);
    HandTarget const ready_right_hand = detail::readyHand(suit, ready_right);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const held_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(current)];
    Category const carrier = carrierClass(suit, state.spawn.loadout.weapons, current);
    auto const blend = [&](HandTarget const& from, HandTarget const& to, double s) {
        return detail::blendedHand(from, to, s, chest.right);
    };
    auto const turn = [&](HandTarget const& from, HandTarget const& to, double s) {
        return detail::turnedHand(from, to, s, chest.right, -chest.right);
    };
    auto const own_targets = [&](InventorySlot slot) {
        PlayerState as_held = state;
        as_held.live.slots.current = static_cast<std::uint8_t>(slot);
        return detail::settledHoldTargets(
            as_held, aim, firingWeaponPose(state, aim, slot), torso,
            steadyPitchInterval(suit, state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]),
            holdElbowPole(as_held, aim.frame,
                          holdClassForSlot(suit, slot, state.spawn.loadout.weapons)));
    };
    auto const grip_on = [&](WeaponBoxPose const& box, weapon::WeaponType type, BodySide side) {
        return detail::gripTarget(box, type, suit, side);
    };
    auto const fist_along = [&](Vec3<Length> const& wrist, Vec3<double> const& forward) {
        return detail::handFromWrist(suit, wrist, forward, detail::levelUp(forward, chest.right),
                                     HandGrip::k_fist);
    };
    WeaponAim const reload_aim = reloadHoldAim(state, aim, now);
    WeaponBoxPose held{};
    if (carrier == Category::k_side_arm || carrier == Category::k_small ||
        carrier == Category::k_medium) {
        held = firingWeaponPose(state, reload_aim, current);
    }
    detail::HoldTargets targets = detail::settledHoldTargets(
        state, reload_aim, held, torso, steadyPitchInterval(suit, held_weapon),
        holdElbowPole(state, reload_aim.frame,
                      holdClassForSlot(suit, current, state.spawn.loadout.weapons)));
    Vec3<double> const right_default =
        targets.right_hint.value_or(detail::defaultElbowHint(chest, BodySide::k_right));
    HandHold& left_hold = targets.left_hold;
    HandHold& right_hold = targets.right_hold;
    HandTarget& left = targets.left;
    HandTarget& right = targets.right;
    bool const left_off_ready = left_hold != HandHold::k_ready || targets.left_eased;

    TubeSwitchPoses const tube = tubeSwitchPoses(state, aim, now, motion, presentation);
    TubeGunPaths const tube_paths = tubeGunPaths(state, now, presentation);
    double const stow_progress = slotStowProgress(state, presentation, now);
    auto const previous = static_cast<InventorySlot>(presentation.previous_slot);
    weapon::WeaponType const previous_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(previous)];
    std::optional<InventorySlot> const kept = carriedHandSlot(state, presentation);
    bool const raised = drawnFromCarry(state, presentation);
    double const switch_progress = tube.incoming.has_value() ? tube.incoming->p
                                   : tubeSlotOf(state, current).has_value() && !raised
                                       ? 1.0
                                       : slotSwitchProgress(state, now);
    auto const weapon_of = [&](InventorySlot slot) {
        return state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    };
    auto const keys_of = [&](InventorySlot slot) {
        return *tubeSwitchKeys(suit, *tubeSlotOf(state, slot), weapon_of(slot));
    };
    auto const incoming_at = [&](InventorySlot slot, double p) {
        return tubeIncomingPoseOn(state, aim, slot, keys_of(slot), p, motion).box;
    };
    std::optional<WeaponBoxPose> outgoing_start;
    if (tube_paths.outgoing.has_value() && tube_paths.outgoing->from_carry) {
        outgoing_start = handCarryPose(state, aim, tube_paths.outgoing->slot, motion);
    }
    auto const outgoing_at = [&](double p) {
        InventorySlot const slot = tube.outgoing->slot;
        return tubeOutgoingPoseOn(state, aim, slot, keys_of(slot), p, motion, outgoing_start).box;
    };
    bool const drawing_sidearm =
        carrier == Category::k_side_arm && switch_progress < 1.0 && !raised;
    bool const putting_away_sidearm =
        presentation.previous_slot != state.live.slots.current &&
        previous_weapon != weapon::WeaponType::k_none && stow_progress < 1.0 &&
        carrierClass(suit, state.spawn.loadout.weapons, previous) == Category::k_side_arm &&
        kept != previous;
    std::optional<InventorySlot> const carry_put_away = carryPutAwaySlot(state, presentation);
    double const carry_put_away_progress = handPutAwayProgress(state, now);
    bool const putting_away_carried_sidearm =
        carry_put_away.has_value() && carry_put_away_progress < 1.0 &&
        carrierClass(suit, state.spawn.loadout.weapons, *carry_put_away) == Category::k_side_arm;
    auto const share_of = [](double p, double from, double to) {
        return std::clamp((p - from) / (to - from), 0.0, 1.0);
    };
    if (tube.incoming.has_value()) {
        right_hold = HandHold::k_grip;
        Vec3<double> const key_hint = detail::keyElbowHint(chest);
        Vec3<double> const lift_hint = detail::liftElbowHint(chest);
        double const leg_share = switch_progress / k_tube_in_end;
        if (switch_progress >= k_tube_in_end) {
            targets.right_hint = detail::blendedHint(key_hint, right_default,
                                                     share_of(switch_progress, k_tube_in_end, 1.0));
        } else if (leg_share < k_tube_lift_hint_out_share) {
            targets.right_hint = detail::blendedHint(right_default, lift_hint,
                                                     leg_share / k_tube_lift_hint_out_share);
        } else if (leg_share < k_tube_lift_hint_back_share) {
            targets.right_hint = lift_hint;
        } else {
            targets.right_hint = detail::blendedHint(
                lift_hint, key_hint,
                (leg_share - k_tube_lift_hint_back_share) / (1.0 - k_tube_lift_hint_back_share));
        }
        if (switch_progress < k_tube_in_end) {
            WeaponBoxPose const hand_over = incoming_at(tube.incoming->slot, k_tube_in_end);
            right = blend(ready_right_hand, grip_on(hand_over, held_weapon, BodySide::k_right),
                          switch_progress / k_tube_in_end);
            if (left_off_ready) {
                left = ready_left_hand;
                targets.left_ready_share = 1.0;
            }
            if (left_hold == HandHold::k_ready) targets.left_eased = false;
        } else {
            right = grip_on(tube.incoming->box, held_weapon, BodySide::k_right);
            if (left_off_ready) {
                double const s = share_of(switch_progress, k_tube_in_end, 1.0);
                left = turn(ready_left_hand, left, s);
                targets.left_ready_share = (1.0 - s) + (s * targets.left_ready_share);
            }
        }
    } else if (switch_progress < 1.0) {
        if (left_off_ready) {
            left = blend(ready_left_hand, left, switch_progress);
            targets.left_ready_share =
                (1.0 - switch_progress) + (switch_progress * targets.left_ready_share);
        }
        if (drawing_sidearm) {
            HandTarget const start =
                tube.outgoing.has_value()
                    ? grip_on(outgoing_at(0.0), weapon_of(tube.outgoing->slot), BodySide::k_right)
                    : ready_right_hand;
            HandTarget const held_grip = right;
            HandTarget const link = detail::sidearmLinkTarget(
                state, torso, held_grip, targets.right_hint.value_or(chest.right - chest.up),
                chest.right);
            if (switch_progress < k_sidearm_reach_end) {
                right = detail::slerpedHand(
                    start, link, armReadyEase(switch_progress / k_sidearm_reach_end), chest.right);
                right.grip = start.grip;
            } else if (switch_progress < k_sidearm_draw_arc_end) {
                right = link;
            } else {
                right = detail::slerpedHand(link, held_grip,
                                            sidearmDrawSettleShare(switch_progress), chest.right);
            }
            targets.right_open_share = sidearmDrawGripOpenShare(switch_progress);
        } else if (right_hold != HandHold::k_ready) {
            right = blend(ready_right_hand, right, switch_progress);
        }
    }
    bool const switching_back = tube.outgoing.has_value() && tube.outgoing->slot == current;
    if (switching_back) {
        right = ready_right_hand;
        right_hold = HandHold::k_ready;
        left = ready_left_hand;
        left_hold = HandHold::k_ready;
        targets.left_eased = false;
        targets.left_ready_share = 1.0;
    }
    std::optional<SwitchGunPose> returning;
    for (std::optional<SwitchGunPose> const& gun : tube.returning) {
        if (!gun.has_value() || gun->p < k_tube_in_end) continue;
        if (!returning.has_value() || gun->slot == previous) returning = gun;
    }
    bool const incoming_in_hand = tube.incoming.has_value() && tube.incoming->p >= k_tube_in_end;
    if (returning.has_value() && !incoming_in_hand && carrier != Category::k_side_arm) {
        right_hold = HandHold::k_grip;
        right = grip_on(returning->box, weapon_of(returning->slot), BodySide::k_right);
        targets.right_hint = detail::blendedHint(detail::keyElbowHint(chest), right_default,
                                                 share_of(returning->p, k_tube_in_end, 1.0));
    }
    if (tube.outgoing.has_value()) {
        weapon::WeaponType const outgoing_weapon = weapon_of(tube.outgoing->slot);
        double const outgoing_progress = tube.outgoing->p;
        WeaponBoxPose const& box = tube.outgoing->box;
        if (carrier != Category::k_side_arm && outgoing_progress < k_take_over_end) {
            right_hold = HandHold::k_grip;
            right = grip_on(box, outgoing_weapon, BodySide::k_right);
        } else if (carrier != Category::k_side_arm && outgoing_progress < k_tube_in_end) {
            right = blend(grip_on(outgoing_at(k_take_over_end), outgoing_weapon, BodySide::k_right),
                          right, share_of(outgoing_progress, k_take_over_end, k_tube_in_end));
            if (right_hold == HandHold::k_ready) right_hold = HandHold::k_grip;
        }
        if (outgoing_progress < k_take_over_end) {
            bool const from_own = tube.outgoing->slot == previous || switching_back;
            detail::HoldTargets const own =
                from_own ? own_targets(tube.outgoing->slot) : detail::HoldTargets{};
            HandTarget const from = from_own ? own.left : left;
            double const from_share = from_own ? own.left_ready_share : targets.left_ready_share;
            double const s = outgoing_progress / k_take_over_end;
            left = turn(from, detail::frontAttachTarget(box, outgoing_weapon, suit), s);
            targets.left_ready_share = (1.0 - s) * from_share;
            left_hold = HandHold::k_grip;
        } else if (outgoing_progress < k_hand_back_end) {
            left = detail::frontAttachTarget(box, outgoing_weapon, suit);
            targets.left_ready_share = 0.0;
            left_hold = HandHold::k_grip;
        } else {
            double const s = share_of(outgoing_progress, k_hand_back_end, 1.0);
            left =
                turn(detail::frontAttachTarget(outgoing_at(k_hand_back_end), outgoing_weapon, suit),
                     left, s);
            targets.left_ready_share = s * targets.left_ready_share;
            if (left_hold == HandHold::k_ready) left_hold = HandHold::k_grip;
        }
        targets.left_hint.reset();
    }
    if (putting_away_sidearm && !putting_away_carried_sidearm) {
        double const swing_share = share_of(stow_progress, 0.0, k_sidearm_swing_back_end);
        if (swing_share < 1.0) {
            detail::HoldTargets const own = own_targets(previous);
            bool const own_off_ready = own.left_hold != HandHold::k_ready || own.left_eased;
            bool const rules_off_ready = left_hold != HandHold::k_ready || targets.left_eased;
            left = turn(own.left, left, swing_share);
            targets.left_ready_share = ((1.0 - swing_share) * own.left_ready_share) +
                                       (swing_share * targets.left_ready_share);
            if (swing_share < 0.5) {
                left_hold = own.left_hold;
                targets.left_hint = own.left_hint;
            }
            targets.left_eased =
                (own_off_ready || rules_off_ready) && left_hold == HandHold::k_ready;
        }
    }
    if (putting_away_sidearm || putting_away_carried_sidearm) {
        InventorySlot const leaving = putting_away_sidearm ? previous : *carry_put_away;
        weapon::WeaponType const leaving_weapon =
            state.spawn.loadout.weapons[static_cast<std::size_t>(leaving)];
        double const leaving_progress =
            putting_away_sidearm ? stow_progress : carry_put_away_progress;
        double const end = tube.incoming.has_value() ? k_tube_in_end : 1.0;
        if (leaving_progress < end) {
            HandTarget const from =
                grip_on(putting_away_sidearm ? firingWeaponPose(state, aim, leaving)
                                             : handCarryPose(state, aim, leaving, motion),
                        leaving_weapon, BodySide::k_right);
            HandTarget const to = tube.incoming.has_value()
                                      ? grip_on(incoming_at(tube.incoming->slot, k_tube_in_end),
                                                held_weapon, BodySide::k_right)
                                      : ready_right_hand;
            double const share = leaving_progress < k_sidearm_leave_start
                                     ? 0.0
                                     : armReadyEase((leaving_progress - k_sidearm_leave_start) /
                                                    (end - k_sidearm_leave_start));
            Vec3<double> const sidearm_hint =
                putting_away_sidearm
                    ? poleBendHint(ready_right.shoulder,
                                   holdElbowPole(state, aim.frame,
                                                 holdClassForSlot(suit, previous,
                                                                  state.spawn.loadout.weapons)),
                                   detail::defaultElbowHint(chest, BodySide::k_right))
                    : detail::defaultElbowHint(chest, BodySide::k_right);
            Vec3<double> const incoming_hint =
                tube.incoming.has_value()
                    ? targets.right_hint.value_or(right_default)
                    : detail::readyElbowHint(ready_right,
                                             detail::defaultElbowHint(chest, BodySide::k_right));
            targets.right_hint = detail::blendedHint(sidearm_hint, incoming_hint, share);
            HandTarget const link = detail::sidearmLinkTarget(
                state, torso, from, detail::blendedHint(sidearm_hint, incoming_hint, 0.0),
                chest.right);
            right_hold = HandHold::k_grip;
            if (leaving_progress < k_sidearm_straighten_end) {
                right = detail::slerpedHand(
                    from, link, sidearmPutAwayStraightenShare(leaving_progress), chest.right);
            } else if (share <= 0.0) {
                right = link;
            } else {
                right = detail::slerpedHand(link, to, share, chest.right);
            }
            targets.right_open_share = sidearmPutAwayOpenShare(leaving_progress, end);
        }
    }
    if (std::optional<HandCarryBox> const carry =
            handCarryBox(state, aim, now, motion, presentation)) {
        weapon::WeaponType const carry_weapon =
            state.spawn.loadout.weapons[static_cast<std::size_t>(carry->slot)];
        Vec3<double> const carry_hint = detail::defaultElbowHint(chest, BodySide::k_right);
        right_hold = HandHold::k_grip;
        right = grip_on(carry->box, carry_weapon, BodySide::k_right);
        targets.right_open_share = 0.0;
        targets.right_hint = kept.has_value()
                                 ? carry_hint
                                 : detail::blendedHint(carry_hint, right_default, switch_progress);
        if (kept == previous && stow_progress < 1.0) {
            detail::HoldTargets const own = own_targets(previous);
            targets.right_hint =
                detail::blendedHint(own.right_hint.value_or(carry_hint), carry_hint, stow_progress);
            bool const own_off_ready = own.left_hold != HandHold::k_ready || own.left_eased;
            bool const rules_off_ready = left_hold != HandHold::k_ready || targets.left_eased;
            left = turn(own.left, left, stow_progress);
            targets.left_ready_share = ((1.0 - stow_progress) * own.left_ready_share) +
                                       (stow_progress * targets.left_ready_share);
            if (stow_progress < 0.5) {
                left_hold = own.left_hold;
                targets.left_hint = own.left_hint;
            }
            targets.left_eased =
                (own_off_ready || rules_off_ready) && left_hold == HandHold::k_ready;
        }
    }
    std::optional<ReloadMotion> const reload = reloadMotion(state, now);
    Vec3<double> left_hint = left_hold == HandHold::k_steady || left_hold == HandHold::k_support
                                 ? detail::supportElbowHint(chest)
                                 : -chest.right - chest.up;
    double ready_elbow_share = 0.0;
    if (reload.has_value()) {
        WeaponBoxPose const reload_held = firingWeaponPose(state, reload_aim, current);
        double const progress = reload->progress;
        HandTarget const normal = left;
        bool const shotgun = reload->kind == ReloadKind::k_shotgun_break;
        HandTarget planned{};
        if (reload->kind == ReloadKind::k_pistol_magazine) {
            planned = detail::pistolMagazineHand(reload_held, suit, progress);
        } else if (reload->kind == ReloadKind::k_revolver_drum) {
            planned = detail::revolverDrumHand(reload_held, suit, progress);
        } else {
            Vec3<Length> const breech = detail::shotgunBreechPoint(
                reload_held, detail::shotgunBreakShare(progress) * detail::shotgunBreakMaxRad());
            planned = HandTarget{.palm = breech,
                                 .forward = reload_held.forward,
                                 .up = reload_held.up,
                                 .grip = HandGrip::k_fist};
        }
        Vec3<Length> const wrist = detail::clampedToReach(
            ready_left.shoulder, planned.palm - planned.forward * to_palm, reach);
        HandTarget const on =
            detail::handFromWrist(suit, wrist, planned.forward, planned.up, planned.grip);
        if (left_hold == HandHold::k_ready) {
            left_hint = detail::readyElbowHint(ready_left, left_hint);
            ready_elbow_share = progress < k_reload_hand_in ? 1.0 - (progress / k_reload_hand_in)
                                : progress >= k_reload_hand_out
                                    ? (progress - k_reload_hand_out) / (1.0 - k_reload_hand_out)
                                    : 0.0;
        }
        left_hold = HandHold::k_reload;
        if (progress < k_reload_hand_in) {
            left = blend(normal, on, progress / k_reload_hand_in);
        } else if (progress < k_reload_hand_out) {
            left = on;
        } else {
            left = blend(on, normal, (progress - k_reload_hand_out) / (1.0 - k_reload_hand_out));
        }
        if (shotgun) {
            left.grip = HandGrip::k_fist;
        }
    }
    std::optional<double> const swing = meleeSwingProgress(state);
    std::optional<double> const stow = meleeStowProgress(state);
    bool const swinging = swing.has_value() && *swing < 1.0;
    bool const stowing = stow.has_value() && *stow < 1.0;
    bool const follows =
        motion.hand_follow.has_value() && !bucklerUp(state) && !swinging && !stowing;
    bool const follow_left = follows && !(motion.hand_follow->left == HandOffset{});
    bool const follow_right = follows && !(motion.hand_follow->right == HandOffset{});
    bool const left_ready = left_hold == HandHold::k_ready && !targets.left_eased;
    bool const right_ready = right_hold == HandHold::k_ready;
    if (follow_left) left = offsetHand(left, motion.hand_follow->left, chest);
    if (follow_right) right = offsetHand(right, motion.hand_follow->right, chest);
    HumanArmPoses arms =
        detail::solvedHoldArms(state, torso, targets, left_hint, ready_elbow_share);
    if (follow_left && left_ready) {
        arms.left = detail::solvedArmPose(
            state, ready_left, left,
            detail::readyElbowHint(ready_left, detail::defaultElbowHint(chest, BodySide::k_left)),
            HandHold::k_ready, chest.right);
    }
    if (follow_right && right_ready) {
        arms.right = detail::solvedArmPose(
            state, ready_right, right,
            detail::readyElbowHint(ready_right, detail::defaultElbowHint(chest, BodySide::k_right)),
            HandHold::k_ready, chest.right);
    }
    if (bucklerUp(state)) {
        arms.left = detail::solvedArmPose(
            state, ready_left,
            detail::handFromWrist(
                suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction), aim.frame,
                detail::levelUp(aim.frame, chest.right), HandGrip::k_fist),
            -chest.right - chest.up, HandHold::k_buckler, chest.right);
        return arms;
    }
    if (!swinging && !stowing) return arms;
    if (swinging && left_hold == HandHold::k_grip && tube.outgoing.has_value() &&
        tube.outgoing->p < k_melee_outgoing_release && state.live.slots.switched_at.has_value()) {
        weapon::WeaponType const blade =
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        std::int64_t const swing_elapsed_ns =
            toNanos(meleeCooldown(blade) - state.live.melee.cooldown_remaining);
        std::int64_t const switch_elapsed_ns = toNanos(now - *state.live.slots.switched_at);
        if (swing_elapsed_ns <= switch_elapsed_ns) return arms;
    }
    HumanArmPose const hold = arms.left;
    HandAxes const grab_axes = meleeGrabHandAxes(suit, forearmBone(torso, hold, BodySide::k_left));
    HandTarget const grab{.palm = hold.wrist + grab_axes.forward * to_palm,
                          .forward = grab_axes.forward,
                          .up = grab_axes.up,
                          .grip = HandGrip::k_fist};
    HandTarget const hold_hand{.palm = palmCenter(suit, hold),
                               .forward = hold.hand_forward,
                               .up = hold.hand_up,
                               .grip = hold.grip};
    auto const on_hold_joints = [&](HandTarget const& hand, HandGrip grip, double open_share) {
        HumanArmPose arm = hold;
        arm.hand_forward = hand.forward;
        arm.hand_up = hand.up;
        arm.hold = HandHold::k_melee;
        arm.grip = grip;
        arm.open_share = open_share;
        return arm;
    };
    auto const solved_toward = [&](HandTarget const& target) {
        return detail::solvedArmPose(state, ready_left, target, -chest.right - chest.up,
                                     HandHold::k_melee, chest.right);
    };
    auto const arc_target = [&](double arc_progress) {
        return fist_along(meleeHandPoint(state, arc_progress, motion),
                          detail::meleeHandDirection(state, arc_progress));
    };
    if (swinging && *swing < k_melee_grab_end) {
        double const g = *swing / k_melee_grab_end;
        HandTarget const turned = detail::slerpedHand(
            hold_hand, grab, armReadyEase(std::min(1.0, g / k_sidearm_reach_end)), chest.right);
        arms.left = on_hold_joints(turned, g < k_sidearm_reach_end ? hold.grip : HandGrip::k_fist,
                                   sidearmDrawOpenShare(g));
    } else if (swinging) {
        arms.left = solved_toward(arc_target(meleeArcProgress(*swing)));
    } else if (*stow < k_melee_stow_return_end) {
        arms.left = solved_toward(detail::blendedHand(
            arc_target(1.0), grab, armReadyEase(*stow / k_melee_stow_return_end), chest.right));
    } else if (*stow < k_melee_stow_slide_end) {
        arms.left = on_hold_joints(grab, HandGrip::k_fist, meleeStowOpenShare(*stow));
    } else {
        HandTarget const back = detail::slerpedHand(
            grab, hold_hand,
            armReadyEase((*stow - k_melee_stow_slide_end) / (1.0 - k_melee_stow_slide_end)),
            chest.right);
        arms.left = on_hold_joints(back, hold.grip, meleeStowOpenShare(*stow));
    }
    return arms;
}

WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                            BodyMotion const& motion, AgentPresentation const& presentation) {
    return wristLaserBox(state.spawn.suit_type,
                         humanArmPoses(state, aim, now, motion, presentation).left);
}

WeaponBoxPose wristLaserBox(suit::SuitType suit, HumanArmPose const& left) {
    HandGeometry const& hand = suitHand(suit);
    Vec3<double> const forward = left.hand_forward;
    Vec3<double> const up = left.hand_up;
    Vec3<Length> const h = k_wrist_laser_half_extents;
    Length const palm_top = MilliMeterF64{hand.palm_half.up};
    Length const front = MilliMeterF64{hand.palm_half.forward +
                                       hand.digits[toUnderlying(Digit::k_index)].half_thickness};
    return WeaponBoxPose{
        .center = palmCenter(suit, left) + up * (palm_top + h.y) + forward * (front - h.z),
        .forward = forward,
        .right = cross(forward, up),
        .up = up,
        .half_extents = h};
}

Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                             BodyMotion const& motion, AgentPresentation const& presentation) {
    WeaponBoxPose const box = wristLaserBox(state, aim, now, motion, presentation);
    return box.center + box.forward * box.half_extents.z;
}

}  // namespace unbound
