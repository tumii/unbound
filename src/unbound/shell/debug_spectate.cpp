/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/debug_spectate.hpp"

namespace unbound::app {

PlayerControls routedBodyControls(BodyInputRoute route, PlayerControls const& live,
                                  PlayerControls const& held) {
    switch (route) {
        case BodyInputRoute::k_full:
            return live;
        case BodyInputRoute::k_keys: {
            PlayerControls out = live;
            out.view_yaw = held.view_yaw;
            out.view_pitch = held.view_pitch;
            out.aim_target = held.aim_target;
            return out;
        }
        case BodyInputRoute::k_none: {
            PlayerControls out;
            out.tick = live.tick;
            out.view_yaw = held.view_yaw;
            out.view_pitch = held.view_pitch;
            out.aim_target = held.aim_target;
            return out;
        }
    }
    return live;
}

PlayerIntents routedBodyIntents(BodyInputRoute route, PlayerIntents const& live) {
    return route == BodyInputRoute::k_none ? PlayerIntents{} : live;
}

}  // namespace unbound::app
