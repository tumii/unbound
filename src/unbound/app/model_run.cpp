/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/model_run.hpp"

#include <algorithm>
#include <numbers>
#include <utility>

#include "src/unbound/app/model_shot.hpp"
#include "src/unbound/world/viewer_stage.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound::app {

namespace {

constexpr std::int64_t k_ns_per_ms = 1'000'000;
constexpr double k_radians_per_degree = std::numbers::pi / 180.0;

/// \brief Whether the two specs are drawn from one world: same suit, loadout tokens, team and flag.
bool sameWorld(ModelShotSpec const& a, ModelShotSpec const& b) {
    return a.suit == b.suit && a.loadout_tokens == b.loadout_tokens && a.team == b.team &&
           a.flag_team == b.flag_team;
}

/// \brief The inventory slot `spec` wants in `agent`'s hand.
std::uint8_t wantedSlot(ModelShotSpec const& spec, PlayerState const& agent) {
    if (spec.in_hand == ModelInHand::k_default) {
        return defaultSpawnSlot(agent.spawn.loadout.weapons);
    }
    return static_cast<std::uint8_t>(static_cast<std::uint8_t>(spec.in_hand) - 1);
}

/// \brief The input that holds `spec`'s look and asks for its in-hand slot while another is
///   current.
PlayerInputState inputFor(ModelShotSpec const& spec, PlayerState const& agent) {
    PlayerState looking = agent;
    looking.live.look.view_yaw = yawToQuantum(spec.look_yaw_deg * k_radians_per_degree);
    looking.live.look.view_pitch = pitchToQuantum(spec.look_pitch_deg * k_radians_per_degree);
    PlayerInputState input = modelShotHoldInput(looking);
    std::uint8_t const slot = wantedSlot(spec, agent);
    if (agent.live.slots.current != slot) input.intents.select_slot = slot;
    return input;
}

}  // namespace

ModelRun::ModelRun() : m_map(viewerStageMap()) {}

std::string ModelRun::update(ModelShotSpec const& spec, std::int64_t elapsed_ns) {
    if (std::string conflict = modelShotSpecError(spec); !conflict.empty()) return conflict;
    bool const new_world = !m_spec || !sameWorld(*m_spec, spec);
    m_spec = spec;
    if (new_world) {
        m_world = buildModelShotWorld(spec, ++m_last_agent_id);
        m_presentation = WorldPresentation{};
        m_remainder_ns = 0;
        stepTicks(spec.settle_ms * k_ns_per_ms / k_physics_tick_ns);
    } else {
        m_remainder_ns += std::clamp<std::int64_t>(elapsed_ns, 0, k_model_run_max_step_ns);
        stepTicks(m_remainder_ns / k_physics_tick_ns);
        m_remainder_ns %= k_physics_tick_ns;
    }
    m_camera = modelShotCameraIfDefined(spec, m_world.agents.front());
    return m_camera ? std::string{} : std::string{"camera_at and look_at coincide"};
}

void ModelRun::stepTicks(std::int64_t ticks) {
    for (std::int64_t tick = 0; tick < ticks; ++tick) {
        WorldInput input;
        input.agent_inputs.emplace_back(inputFor(*m_spec, m_world.agents.front()));
        WorldStepEvents events;
        WorldState next = stepWorld(m_world, input, m_map, nullptr, &events);
        m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
        m_world = std::move(next);
    }
}

FrameScene ModelRun::scene(ColorPalette const& palette) const {
    return modelShotScene(*m_spec, m_world, m_presentation, toNanos(m_world.tick) + m_remainder_ns,
                          *m_camera, palette);
}

WorldState const& ModelRun::world() const { return m_world; }

}  // namespace unbound::app
