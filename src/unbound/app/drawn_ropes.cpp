/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/drawn_ropes.hpp"

#include "src/unbound/physics/grapple_step.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::app {

void drawRopesFromLaunchers(FrameScene* scene, GameMap const& map) {
    auto const bend = [&](PlayerState& state) {
        state.live.grapple = launcherGrapple(state, scene->aim_clamp, map);
    };
    bend(scene->ego);
    if (scene->follow_active) bend(scene->follow_state);
    for (RenderAgent& agent : scene->agents) bend(agent.state);
}

}  // namespace unbound::app
