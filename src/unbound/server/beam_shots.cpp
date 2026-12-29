/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/beam_shots.hpp"

#include <algorithm>
#include <iterator>

namespace unbound {

namespace {

/// \brief What the line calls the ping range of BeamTally::bins[`bin`]: "<50ms" for the first,
///   ">=200ms" for the last, "50-99ms" for one between, with the limits of k_beam_ping_edges_ms.
/// \pre `bin` is an index of BeamTally::bins.
std::string pingRangeName(std::size_t bin) {
    auto const edge = [](std::size_t i) {
        return static_cast<std::int64_t>(k_beam_ping_edges_ms.at(i));
    };
    if (bin == 0) return "<" + std::to_string(edge(0)) + "ms";
    std::string const lower = std::to_string(edge(bin - 1));
    if (bin == k_beam_ping_edges_ms.size()) return ">=" + lower + "ms";
    return lower + "-" + std::to_string(edge(bin) - 1) + "ms";
}

}  // namespace

std::string beamTallyLine(BeamTally const& tally) {
    std::string line = "beam shots by ping, both/client only/server only/neither: ";
    for (std::size_t i = 0; i < tally.bins.size(); ++i) {
        BeamBin const& bin = tally.bins[i];
        if (i > 0) line += ", ";
        line += pingRangeName(i);
        line += " " + std::to_string(bin.both) + "/" + std::to_string(bin.client_only) + "/" +
                std::to_string(bin.server_only) + "/" + std::to_string(bin.neither);
    }
    return line + "; refused " + std::to_string(tally.refused);
}

void BeamShotLedger::fired(std::uint64_t owner, std::uint64_t projectile_id,
                           std::optional<double> ping_ms, std::int64_t now) {
    OpenShot& shot = m_open[{owner, projectile_id}];
    if (shot.fired) return;
    shot.fired = true;
    shot.since = now;
    shot.ping_ms = ping_ms;
}

void BeamShotLedger::serverHit(std::uint64_t owner, std::uint64_t projectile_id) {
    auto const it = m_open.find({owner, projectile_id});
    if (it != m_open.end() && it->second.fired) it->second.server_hit = true;
}

void BeamShotLedger::clientHit(std::uint64_t owner, std::uint64_t projectile_id, std::int64_t now) {
    if (auto const it = m_open.find({owner, projectile_id}); it != m_open.end()) {
        it->second.client_hit = true;
        return;
    }
    auto const unfired = std::ranges::count_if(m_open, [owner](auto const& entry) {
        return entry.first.first == owner && !entry.second.fired;
    });
    if (static_cast<std::size_t>(unfired) >= k_beam_unfired_reports_per_owner) return;
    OpenShot report;
    report.client_hit = true;
    report.since = now;
    m_open.emplace(std::pair{owner, projectile_id}, report);
}

void BeamShotLedger::settle(std::int64_t now) {
    std::erase_if(m_open, [this, now](auto const& entry) {
        if (now - entry.second.since < k_beam_settle_ticks) return false;
        count(entry.second);
        return true;
    });
}

void BeamShotLedger::count(OpenShot const& shot) {
    if (!shot.fired) {
        ++m_tally.refused;
        return;
    }
    if (!shot.ping_ms) return;
    auto const edge = std::ranges::upper_bound(k_beam_ping_edges_ms, *shot.ping_ms);
    BeamBin& bin =
        m_tally.bins[static_cast<std::size_t>(std::distance(k_beam_ping_edges_ms.begin(), edge))];
    if (shot.client_hit) {
        ++(shot.server_hit ? bin.both : bin.client_only);
    } else {
        ++(shot.server_hit ? bin.server_only : bin.neither);
    }
}

void BeamShotLedger::forget(std::uint64_t owner) {
    std::erase_if(m_open, [owner](auto const& entry) { return entry.first.first == owner; });
}

void BeamShotLedger::clearOpen() { m_open.clear(); }

BeamTally const& BeamShotLedger::tally() const { return m_tally; }

}  // namespace unbound
