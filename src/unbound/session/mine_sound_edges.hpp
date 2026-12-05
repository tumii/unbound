/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/deployable.hpp"

// A rising-edge detector over mine deployables: turns a mine's own
// authoritative `mine_armed`/`mine_alert` flags into the two sound cues the session threads'
// producers (session_sounds.hpp's pushMineSoundCues) push, without ever re-playing them for a state
// that merely holds. Pure leaf (no SDL, no audio device) so it works identically whether fed from
// the host/local authoritative world each tick or from a joined client's own applied snapshots.
namespace unbound {

/// \brief Which beep a mine just earned.
enum class MineSoundCue : std::uint8_t {
    k_armed,  // the mine's own arm timer just reached 0
    k_alert,  // an agent just entered the mine's capture radius
};

/// \brief One cue `MineSoundEdges::update` reports: which mine, where it is, and why.
struct MineSoundCueOut {
    std::uint64_t id = 0;
    Vec3Point<ExactLength> position;
    MineSoundCue cue = MineSoundCue::k_armed;
};

/// \brief Rising-edge detector over mine deployables.
/// \detail `update` returns one `k_armed` cue per mine whose `mine_armed` went false -> true
///   since the previous call (or, for a mine ID never seen before, that is ALREADY `mine_armed`
///   with `mine_armed_at == now` -- so a mine that armed on the exact tick this detector first
///   observed it still beeps once) and one `k_alert` cue per mine whose `mine_alert` went
///   false -> true since the previous call (or, for a never-seen id, that is already
///   `mine_alert`, unconditionally -- a joined client that first sees a mine already mid-alert
///   still gets the double beep). A mine ID never seen before that is `mine_armed` with
///   `mine_armed_at != now` (armed long before this detector started watching) yields no
///   `k_armed` cue -- this is what keeps a client that joins mid-match from replaying every
///   already-armed mine's beep the instant it first sees the roster. A held state (no flag rose)
///   yields nothing. An id absent from `deployables` this call is forgotten; if it reappears
///   later it is treated as never seen before (first sight), not as a held state. Every
///   non-`k_mine` deployable is ignored.
/// \pre None.
class MineSoundEdges {
   public:
    [[nodiscard]] std::vector<MineSoundCueOut> update(
        std::vector<DeployableState> const& deployables, TickPoint now) {
        std::vector<MineSoundCueOut> cues;
        std::unordered_map<std::uint64_t, Seen> next_seen;
        next_seen.reserve(deployables.size());
        for (DeployableState const& d : deployables) {
            if (d.spawn.kind != DeployableKind::k_mine) continue;
            auto const it = m_seen.find(d.spawn.id);
            bool const first_sight = it == m_seen.end();
            bool const was_armed = first_sight ? false : it->second.armed;
            bool const was_alert = first_sight ? false : it->second.alert;

            bool const armed_rose = first_sight ? (d.live.mine_armed && d.live.mine_armed_at == now)
                                                : (d.live.mine_armed && !was_armed);
            bool const alert_rose = d.live.mine_alert && !was_alert;

            if (armed_rose)
                cues.push_back(MineSoundCueOut{d.spawn.id, d.live.center, MineSoundCue::k_armed});
            if (alert_rose)
                cues.push_back(MineSoundCueOut{d.spawn.id, d.live.center, MineSoundCue::k_alert});

            next_seen[d.spawn.id] = Seen{d.live.mine_armed, d.live.mine_alert};
        }
        m_seen = std::move(next_seen);
        return cues;
    }

    /// \brief Forgets every tracked mine, as if `update` had never been called -- a (re)join or
    ///   world reset, so the next `update` treats every mine as first sight again.
    void reset() { m_seen.clear(); }

   private:
    struct Seen {
        bool armed = false;
        bool alert = false;
    };
    std::unordered_map<std::uint64_t, Seen> m_seen;
};

}  // namespace unbound
