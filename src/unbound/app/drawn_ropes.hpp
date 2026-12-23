/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::app {

/// \brief Gives every grapple rope `scene` draws the bends it has from the launcher.
/// \detail Replaces `live.grapple` of `scene->ego`, of `scene->follow_state` while `follow_active`,
///   and of every `scene->agents` entry by `launcherGrapple(state, scene->aim_clamp, map)`
///   (physics/grapple_step.hpp), solved from the state's own (interpolated) position and look. An
///   inactive `follow_state` and `withheld_agents` stay as they are, and so does everything else of
///   `scene`. The result is for drawing only: a scene changed by this must not feed a prediction, a
///   preview or a recording, so call it last, right before the scene is drawn.
/// \pre `scene` non-null; `map` is the map the scene's world runs on.
void drawRopesFromLaunchers(FrameScene* scene, GameMap const& map);

}  // namespace unbound::app
