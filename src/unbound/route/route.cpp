/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/route/route.hpp"

#include <cstdint>

#include "unbound/game/loadout.hpp"

namespace unbound::route {

bool routeShapeValid(Route const& route) {
    if (route.approach.size() > k_max_waypoints || route.ret.size() > k_max_waypoints) return false;
    if (route.policies.size() != route.approach.size() + route.ret.size() + 2) return false;
    if (route.team != 1 && route.team != 2) return false;
    if (!validateLoadout(Loadout{route.suit, route.weapons})) return false;
    for (LegPolicy const& p : route.policies) {
        if (p.jet_off_pct < 0 || p.jet_off_pct >= p.jet_on_pct || p.jet_on_pct > 100) return false;
        if (static_cast<std::uint8_t>(p.mode) > static_cast<std::uint8_t>(LegMode::k_high) ||
            static_cast<std::uint8_t>(p.jump) >
                static_cast<std::uint8_t>(LegJump::k_disc_45_behind))
            return false;
    }
    return true;
}

}  // namespace unbound::route
