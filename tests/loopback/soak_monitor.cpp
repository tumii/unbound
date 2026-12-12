/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/loopback/soak_monitor.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::loopback {
namespace {

double lengthMm(double x, double y, double z) { return std::sqrt(x * x + y * y + z * z); }

/// \brief Velocity component `axis` (0 x, 1 y, 2 z) of `state` in mm/s.
double velocityMmS(PlayerState const& state, int axis) {
    using namespace mp_units::si::unit_symbols;
    auto const& v = state.live.body.velocity;
    auto const c = axis == 0 ? v.x : axis == 1 ? v.y : v.z;
    return static_cast<double>(c.numerical_value_in(mm / s));
}

double speedMmS(PlayerState const& state) {
    return lengthMm(velocityMmS(state, 0), velocityMmS(state, 1), velocityMmS(state, 2));
}

std::int64_t moveMm(PlayerState const& before, PlayerState const& after) {
    auto const& a = after.live.body.position;
    auto const& b = before.live.body.position;
    return std::llround(lengthMm(static_cast<double>(toMillimeters(a.x) - toMillimeters(b.x)),
                                 static_cast<double>(toMillimeters(a.y) - toMillimeters(b.y)),
                                 static_cast<double>(toMillimeters(a.z) - toMillimeters(b.z))));
}

PlayerState const* findAgent(SessionView const& view, std::uint64_t id) {
    for (PlayerState const& p : *view.others) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

bool held(PlayerState const& s) {
    return s.live.vitals.spawn_hold_remaining_ns.numerical_value_in(
               mp_units::si::nano<mp_units::si::second>) > 0;
}

void addSample(StepHistogram& h, std::int64_t mm) {
    ++h.samples;
    h.max_mm = std::max(h.max_mm, mm);
    for (std::size_t i = 0; i < k_step_buckets.size(); ++i) {
        if (mm > k_step_buckets[i]) ++h.over[i];
    }
}

}  // namespace

std::int64_t excessStepMm(PlayerState const& state) {
    auto const& p = state.live.body.position;
    auto const& q = state.live.body.prev_position;
    double const dt = static_cast<double>(k_physics_tick_ns) / 1e9;
    double const ex =
        static_cast<double>(toMillimeters(p.x) - toMillimeters(q.x)) - velocityMmS(state, 0) * dt;
    double const ey =
        static_cast<double>(toMillimeters(p.y) - toMillimeters(q.y)) - velocityMmS(state, 1) * dt;
    double const ez =
        static_cast<double>(toMillimeters(p.z) - toMillimeters(q.z)) - velocityMmS(state, 2) * dt;
    return std::llround(lengthMm(ex, ey, ez));
}

SoakTally::SoakTally(SoakBounds bounds) : m_bounds(bounds) {}

SoakCounts const& SoakTally::counts() const { return m_counts; }

std::vector<std::string> const& SoakTally::log() const { return m_log; }

void SoakTally::note(std::string line) {
    if (m_log.size() < m_bounds.max_log_lines) m_log.push_back(std::move(line));
}

void SoakTally::add(SessionView const& view, std::chrono::steady_clock::time_point now) {
    std::int64_t const tick = toNanos(view.local.world_tick);
    if (!m_last) {
        m_last = view;
        m_counts.first_tick_ns = tick;
        m_counts.last_tick_ns = tick;
        m_counts.ticks_seen = 1;
        m_first_time = now;
        m_last_advance = now;
        return;
    }
    std::int64_t const last_tick = toNanos(m_last->local.world_tick);
    if (tick == last_tick) return;
    auto const gap_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - m_last_advance).count();
    m_counts.longest_gap_ms = std::max<std::int64_t>(m_counts.longest_gap_ms, gap_ms);
    if (gap_ms > m_bounds.freeze.count()) {
        ++m_counts.freezes;
        std::ostringstream line;
        line << "FREEZE gap_ms=" << gap_ms << " tick_ns=" << tick;
        note(line.str());
    }
    m_last_advance = now;
    ++m_counts.ticks_seen;
    m_counts.last_tick_ns = tick;
    m_counts.wall_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(now - m_first_time).count();
    if (view.local.has_body && !held(view.local.state)) {
        std::int64_t const ex = excessStepMm(view.local.state);
        addSample(m_counts.ego_excess, ex);
        if (ex > m_bounds.log_mm) {
            std::ostringstream line;
            line << "EXCESS ego mm=" << ex
                 << " speed_mm_s=" << std::llround(speedMmS(view.local.state))
                 << " tick_ns=" << tick;
            note(line.str());
        }
    }
    for (PlayerState const& other : *view.others) {
        if (held(other)) continue;
        std::int64_t const ex = excessStepMm(other);
        addSample(m_counts.remote_excess, ex);
        if (ex > m_bounds.log_mm) {
            std::ostringstream line;
            line << "EXCESS remote id=" << other.spawn.agent_id << " mm=" << ex
                 << " speed_mm_s=" << std::llround(speedMmS(other)) << " tick_ns=" << tick;
            note(line.str());
        }
    }
    if (tick < last_tick) {
        ++m_counts.restarts;
        m_stall_run.clear();
        m_last = view;
        return;
    }
    std::int64_t const advance = (tick - last_tick) / k_physics_tick_ns;
    if (advance != 1) {
        m_counts.missed_ticks += advance - 1;
        m_stall_run.clear();
        m_last = view;
        return;
    }
    ++m_counts.pairs;
    SessionView const& before = *m_last;
    std::map<std::uint64_t, std::int64_t> runs;
    for (PlayerState const& after : *view.others) {
        std::uint64_t const id = after.spawn.agent_id;
        PlayerState const* prior = findAgent(before, id);
        if (prior == nullptr || held(*prior) || held(after)) continue;
        std::int64_t run = 0;
        if (auto const it = m_stall_run.find(id); it != m_stall_run.end()) run = it->second;
        bool const stalled = moveMm(*prior, after) < 1 &&
                             speedMmS(after) > static_cast<double>(m_bounds.stall_speed_mm_s);
        if (stalled) {
            ++run;
        } else {
            if (run >= m_bounds.stall_ticks) {
                ++m_counts.remote_stalls;
                std::ostringstream line;
                line << "STALL remote id=" << id << " ticks=" << run << " tick_ns=" << tick;
                note(line.str());
            }
            m_counts.longest_remote_stall_ticks =
                std::max(m_counts.longest_remote_stall_ticks, run);
            run = 0;
        }
        runs[id] = run;
    }
    m_stall_run = std::move(runs);
    m_last = view;
}

std::string formatSoakCounts(std::string_view label, SoakCounts const& counts) {
    double ticks_per_s = 0.0;
    if (counts.wall_ns > 0) {
        double const ticks = static_cast<double>(counts.last_tick_ns - counts.first_tick_ns) /
                             static_cast<double>(k_physics_tick_ns);
        ticks_per_s = ticks / (static_cast<double>(counts.wall_ns) / 1e9);
    }
    std::ostringstream out;
    out << "SOAK " << label << " ticks_per_s=" << std::fixed << std::setprecision(2) << ticks_per_s
        << " ticks=" << counts.ticks_seen << " pairs=" << counts.pairs
        << " missed=" << counts.missed_ticks << " restarts=" << counts.restarts
        << " ego_max_mm=" << counts.ego_excess.max_mm
        << " ego_over300=" << counts.ego_excess.over[3]
        << " remote_max_mm=" << counts.remote_excess.max_mm
        << " remote_over300=" << counts.remote_excess.over[3]
        << " remote_over100=" << counts.remote_excess.over[2] << " stalls=" << counts.remote_stalls
        << " freezes=" << counts.freezes << " longest_gap_ms=" << counts.longest_gap_ms;
    return out.str();
}

SoakMonitor::SoakMonitor(LoopbackHarness const& harness, std::size_t who, SoakBounds bounds)
    : m_harness(harness), m_who(who), m_tally(bounds) {
    m_thread = std::jthread([this](std::stop_token const& stop) {
        while (!stop.stop_requested()) {
            SessionView const view = m_harness.view(m_who);
            {
                std::lock_guard const lock(m_mutex);
                m_tally.add(view, std::chrono::steady_clock::now());
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
}

SoakMonitor::~SoakMonitor() {
    m_thread.request_stop();
    if (m_thread.joinable()) m_thread.join();
}

SoakCounts SoakMonitor::counts() const {
    std::lock_guard const lock(m_mutex);
    return m_tally.counts();
}

std::vector<std::string> SoakMonitor::log() const {
    std::lock_guard const lock(m_mutex);
    return m_tally.log();
}

}  // namespace unbound::loopback
