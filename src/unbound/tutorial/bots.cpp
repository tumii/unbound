/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/bots.hpp"

#include <cmath>
#include <numbers>
#include <vector>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::tutorial {
namespace {

/// \brief Whether every roster loadout passes validateLoadout.
consteval bool everyRosterLoadoutValid() {
    for (ScriptedAgent const& agent : k_scripted_agents) {
        if (!validateLoadout(agent.loadout)) return false;
    }
    return true;
}
static_assert(everyRosterLoadoutValid(), "every scripted agent's loadout is valid");

/// \brief The horizontal distance from `from` to `to`, mm.
double horizontalMm(Vec3Point<ExactLength> from, Vec3Point<ExactLength> to) {
    Vec3<ExactLength> const d = to - from;
    return std::hypot(static_cast<double>(toMillimeters(d.x)),
                      static_cast<double>(toMillimeters(d.y)));
}

/// \brief The view yaw from `from` looking horizontally at `to`.
std::uint16_t yawToward(Vec3Point<ExactLength> from, Vec3Point<ExactLength> to) {
    Vec3<ExactLength> const d = to - from;
    return yawToQuantum(std::atan2(static_cast<double>(toMillimeters(d.y)),
                                   static_cast<double>(toMillimeters(d.x))));
}

/// \brief An input for `bot` at `now` with no keys, looking where it looks.
PlayerInputState idleInput(PlayerState const& bot, TickPoint now) {
    PlayerInputState input;
    input.controls.tick = now;
    input.controls.view_yaw = bot.live.look.view_yaw;
    return input;
}

/// \brief Turns `input` into a walk from `bot` toward `to`.
void walkToward(PlayerState const& bot, Vec3Point<ExactLength> to, PlayerInputState* input) {
    input->controls.view_yaw = yawToward(bot.live.body.position, to);
    input->controls.move_forward = true;
}

/// \brief Whether `bot` stands on the ground farther than k_bot_home_radius_mm from `anchor`.
bool needsHomeWalk(PlayerState const& bot, Vec3Point<ExactLength> anchor) {
    return bot.live.body.grounded &&
           horizontalMm(bot.live.body.position, anchor) > static_cast<double>(k_bot_home_radius_mm);
}

/// \brief Whether `bot`'s energy is at or below `fraction` of its suit's.
bool energyAtOrBelow(PlayerState const& bot, double fraction) {
    double const max = static_cast<double>(suit::describe(bot.spawn.suit_type).energy);
    return static_cast<double>(bot.live.vitals.energy) <= fraction * max;
}

/// \brief Whether `bot`'s energy is at or below k_bot_empty_fraction of its suit's.
bool energyEmpty(PlayerState const& bot) { return energyAtOrBelow(bot, k_bot_empty_fraction); }

/// \brief Sets `input`'s jet with vertical thrust `z`.
void jet(PlayerInputState* input, std::int8_t z) {
    input->controls.jet_held = true;
    input->controls.thrust_z = z;
}

/// \brief A draw uniform in [k_dash_min_ticks, k_dash_max_ticks].
std::int32_t drawDashTicks(std::uint32_t* seed) {
    std::uint32_t const span = k_dash_max_ticks - k_dash_min_ticks + 1;
    return k_dash_min_ticks + static_cast<std::int32_t>(nextRingDraw(seed) % span);
}

}  // namespace

Vec3Point<ExactLength> ringPoint(Vec3Point<ExactLength> ring_centre, std::uint8_t k) {
    double const a = static_cast<double>(k % k_ring_points) * 2.0 * std::numbers::pi /
                     static_cast<double>(k_ring_points);
    double const r = static_cast<double>(k_ring_radius_mm);
    return ring_centre + Vec3<ExactLength>{exactLengthFromMm(std::llround(r * std::cos(a))),
                                           exactLengthFromMm(std::llround(r * std::sin(a))),
                                           exactLengthFromMm(0)};
}

PlayerInputState hoverInput(PlayerState const& bot, Vec3Point<ExactLength> anchor,
                            Vec3Point<ExactLength> protector_target, TickPoint now,
                            HoverScript* script) {
    PlayerInputState input = idleInput(bot, now);
    if (script->stage == HoverStage::k_fall && bot.live.body.grounded) {
        script->stage = HoverStage::k_rest;
        script->stage_ticks = 0;
    }
    if (script->stage == HoverStage::k_rest) {
        if (!bot.live.body.grounded) return input;
        if (needsHomeWalk(bot, anchor)) {
            walkToward(bot, anchor, &input);
            return input;
        }
        if (script->protector_pending) {
            input.controls.view_yaw = yawToward(bot.live.body.position, protector_target);
            input.controls.aim_target = protector_target;
            input.intents.throw_held = true;
            script->protector_pending = false;
            return input;
        }
        if (bot.live.vitals.energy < suit::describe(bot.spawn.suit_type).energy) return input;
        script->stage = HoverStage::k_launch;
        script->stage_ticks = 0;
    }
    if (script->stage == HoverStage::k_launch) {
        if (script->stage_ticks == 0) input.intents.jump_pressed = true;
        jet(&input, 1);
        script->stage_ticks += 1;
        if (script->stage_ticks >= k_hover_climb_ticks) {
            script->stage = HoverStage::k_hover;
            script->stage_ticks = 0;
        }
        return input;
    }
    if (script->stage == HoverStage::k_hover) {
        if (energyEmpty(bot)) {
            script->stage = HoverStage::k_fall;
            script->stage_ticks = 0;
            return input;
        }
        if (bot.live.body.velocity.z.numerical_value_in(mm / s) <= 0) jet(&input, 0);
        script->stage_ticks += 1;
    }
    return input;
}

std::array<PlayerInputState, 2> pairInputs(PlayerState const* a, PlayerState const* b,
                                           Vec3Point<ExactLength> anchor_a,
                                           Vec3Point<ExactLength> anchor_b, TickPoint now,
                                           PairScript* script) {
    std::array<PlayerState const*, 2> const bots = {a, b};
    std::array<Vec3Point<ExactLength>, 2> const anchors = {anchor_a, anchor_b};
    std::array<PlayerInputState, 2> out;
    for (std::size_t i = 0; i < 2; ++i) {
        out[i].controls.tick = now;
        if (bots[i] != nullptr) out[i] = idleInput(*bots[i], now);
    }
    if (bots[script->active] == nullptr && bots[1 - script->active] != nullptr) {
        script->active = static_cast<std::uint8_t>(1 - script->active);
        script->stage = PairStage::k_home;
        script->stage_ticks = 0;
    }
    std::size_t const idle = 1 - script->active;
    if (bots[idle] != nullptr && needsHomeWalk(*bots[idle], anchors[idle]))
        walkToward(*bots[idle], anchors[idle], &out[idle]);

    PlayerState const* const bot = bots[script->active];
    if (bot == nullptr) return out;
    Vec3Point<ExactLength> const anchor = anchors[script->active];
    PlayerInputState& input = out[script->active];
    if (script->stage == PairStage::k_home) {
        if (!bot->live.body.grounded) return out;
        if (needsHomeWalk(*bot, anchor)) {
            walkToward(*bot, anchor, &input);
            return out;
        }
        script->stage = PairStage::k_launch;
        script->stage_ticks = 0;
    }
    if (script->stage == PairStage::k_launch) {
        if (script->stage_ticks == 0 || !energyAtOrBelow(*bot, k_pair_climb_reserve_fraction)) {
            if (script->stage_ticks == 0) input.intents.jump_pressed = true;
            jet(&input, 1);
            script->stage_ticks += 1;
            return out;
        }
        script->stage = PairStage::k_fall;
        script->stage_ticks = 0;
    }
    if (bot->live.body.grounded) {
        script->active = static_cast<std::uint8_t>(1 - script->active);
        script->stage = PairStage::k_home;
        script->stage_ticks = 0;
        return out;
    }
    std::int64_t const height = toMillimeters(bot->live.body.position.z - anchor.z);
    std::int64_t const vz = bot->live.body.velocity.z.numerical_value_in(mm / s);
    if (height < k_brake_height_mm && vz <= -k_brake_speed_mm_s) jet(&input, 1);
    script->stage_ticks += 1;
    return out;
}

std::uint32_t nextRingDraw(std::uint32_t* seed) {
    std::uint64_t const next =
        (1103515245ULL * static_cast<std::uint64_t>(*seed) + 12345ULL) % (1ULL << 31);
    *seed = static_cast<std::uint32_t>(next);
    return *seed >> 16;
}

RingScript makeRingScript() {
    RingScript script;
    script.targets = {0, 2, 4};
    script.seed = k_ring_seed;
    script.next_dash_ticks = drawDashTicks(&script.seed);
    return script;
}

std::array<PlayerInputState, 3> ringInputs(std::array<PlayerState const*, 3> lights,
                                           Vec3Point<ExactLength> ring_centre, TickPoint now,
                                           RingScript* script) {
    std::array<PlayerInputState, 3> out;
    for (std::size_t i = 0; i < lights.size(); ++i) {
        out[i].controls.tick = now;
        if (lights[i] == nullptr) continue;
        PlayerState const& light = *lights[i];
        out[i] = idleInput(light, now);
        if (horizontalMm(light.live.body.position, ringPoint(ring_centre, script->targets[i])) <=
            static_cast<double>(k_ring_reach_mm))
            script->targets[i] =
                static_cast<std::uint8_t>((script->targets[i] + 1) % k_ring_points);
        walkToward(light, ringPoint(ring_centre, script->targets[i]), &out[i]);
    }
    script->next_dash_ticks -= 1;
    if (script->next_dash_ticks > 0) return out;

    std::vector<std::size_t> dashers;
    for (std::size_t i = 0; i < lights.size(); ++i)
        if (lights[i] != nullptr && static_cast<std::int8_t>(i) != script->last_dasher)
            dashers.push_back(i);
    if (!dashers.empty()) {
        std::size_t const dasher = dashers[nextRingDraw(&script->seed) % dashers.size()];
        std::vector<std::uint8_t> directions;
        for (std::uint8_t d = 0; d < k_dash_directions; ++d)
            if (static_cast<std::int8_t>(d) != script->last_direction) directions.push_back(d);
        std::uint8_t const direction = directions[nextRingDraw(&script->seed) % directions.size()];
        PlayerInputState& input = out[dasher];
        input.intents.dash_pressed = true;
        input.controls.move_forward = true;
        std::uint8_t const side = direction % 3;
        if (side == 1) input.controls.move_left = true;
        if (side == 2) input.controls.move_right = true;
        if (direction >= 3) jet(&input, 1);
        script->last_dasher = static_cast<std::int8_t>(dasher);
        script->last_direction = static_cast<std::int8_t>(direction);
    }
    script->next_dash_ticks = drawDashTicks(&script->seed);
    return out;
}

}  // namespace unbound::tutorial
