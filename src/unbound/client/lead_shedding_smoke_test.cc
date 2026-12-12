/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A closed-loop link model in integer nanoseconds: a host producing ticks and reporting the
// uplink slack of the datagrams it reads, and a joined client applying snapshots, anchoring its
// target and stretching its loop exactly as the joined session does with LeadShedder.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/client/lead_shedding.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;
constexpr std::int64_t k_stamp = 8;

std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        --q;
    }
    return q;
}

struct LinkModel {
    /// Uplink delay of the k-th datagram sent at time t.
    std::function<std::int64_t(std::int64_t k, std::int64_t t)> up;
    std::int64_t down = 30 * k_ms;
    /// Whether the snapshot built at host tick n reaches the client.
    std::function<bool(std::int64_t n)> delivered = [](std::int64_t) { return true; };
    std::int64_t duration = 30 * k_s;
};

struct LoopRecord {
    std::int64_t t = 0;
    std::int64_t lead = 0;
    bool shedding = false;
    std::optional<std::int64_t> applied_headroom;
    std::optional<std::int64_t> applied_report;
};

struct ModelResult {
    std::vector<LoopRecord> loops;
    std::vector<std::int64_t> datagram_samples;
    std::optional<std::size_t> first_applied_loop;
};

ModelResult runModel(LinkModel const& link) {
    struct Datagram {
        std::int64_t arrival;
        std::int64_t tag;
    };
    struct HostSample {
        std::int64_t host_tick;
        std::int64_t value;
    };
    struct Snapshot {
        std::int64_t tick;
        std::int64_t arrival;
        std::optional<std::int8_t> report;
    };

    ModelResult out;
    LeadShedder shedder;
    std::vector<Datagram> in_flight;
    std::vector<HostSample> host_samples;
    std::vector<Snapshot> snapshots;
    std::int64_t produced = -1;  // newest host tick produced
    std::int64_t last_applied = -1;
    std::int64_t target = 15;  // ticks
    std::int64_t t = 0;
    std::int64_t sent = 0;

    while (t < link.duration) {
        // The host produces every tick due by now.
        while ((produced + 1) * k_tick <= t) {
            std::int64_t const n = produced + 1;
            for (auto it = in_flight.begin(); it != in_flight.end();) {
                if (it->arrival >= (n - 1) * k_tick && it->arrival < n * k_tick) {
                    std::int64_t const h = floorDiv(it->arrival, k_tick);
                    std::int64_t const v = std::clamp<std::int64_t>(it->tag - (h + 1), -127, 127);
                    host_samples.push_back({h, v});
                    out.datagram_samples.push_back(v);
                    it = in_flight.erase(it);
                } else {
                    ++it;
                }
            }
            if (n % 5 == 0) {
                std::optional<std::int8_t> report;
                for (HostSample const& s : host_samples) {
                    if (n - s.host_tick < 100) {
                        auto const v = static_cast<std::int8_t>(s.value);
                        report = report ? std::min(*report, v) : v;
                    }
                }
                if (link.delivered(n)) {
                    snapshots.push_back({n, n * k_tick + link.down, report});
                }
            }
            produced = n;
        }

        LoopRecord rec;
        rec.t = t;
        // 1. Apply the newest arrived snapshot newer than the last applied one.
        Snapshot const* newest = nullptr;
        for (Snapshot const& s : snapshots) {
            if (s.arrival <= t && s.tick > last_applied && (!newest || s.tick > newest->tick)) {
                newest = &s;
            }
        }
        if (newest) {
            TickPoint const snap = tickFromNanos(newest->tick * k_tick);
            std::int64_t const headroom =
                leadHeadroomTicks(tickFromNanos(target * k_tick), snap, k_stamp);
            shedder.observe(snap, headroom, newest->report);
            target = std::clamp(target, newest->tick + k_stamp,
                                newest->tick + std::max<std::int64_t>(k_stamp, 30));
            last_applied = newest->tick;
            rec.applied_headroom = headroom;
            if (newest->report) {
                rec.applied_report = *newest->report;
            }
            if (!out.first_applied_loop) {
                out.first_applied_loop = out.loops.size();
            }
        }
        // 2.
        target += 1;
        rec.lead = target - produced;
        // 3.
        in_flight.push_back({t + link.up(sent, t), target});
        ++sent;
        // 4.
        rec.shedding = shedder.sheds();
        out.loops.push_back(rec);
        t += k_tick + (rec.shedding ? k_lead_shed_stretch_ns : 0);
        shedder.advanceLoop();
    }
    return out;
}

LinkModel steadyLink() {
    LinkModel m;
    m.up = [](std::int64_t, std::int64_t) { return 30 * k_ms; };
    return m;
}

std::size_t firstLoopAtOrAfter(ModelResult const& r, std::int64_t t) {
    for (std::size_t i = 0; i < r.loops.size(); ++i) {
        if (r.loops[i].t >= t) {
            return i;
        }
    }
    return r.loops.size();
}

TEST(LeadSheddingSmoke, SteadyLinkShedsToTheFloor) {
    ModelResult const r = runModel(steadyLink());
    ASSERT_FALSE(r.datagram_samples.empty());
    EXPECT_GE(*std::min_element(r.datagram_samples.begin(), r.datagram_samples.end()), 0);
    for (LoopRecord const& l : r.loops) {
        if (l.applied_headroom) {
            EXPECT_GE(*l.applied_headroom, 0) << "t " << l.t;
        }
    }
    ASSERT_TRUE(r.first_applied_loop);
    std::size_t const mid = firstLoopAtOrAfter(r, 15 * k_s);
    ASSERT_LT(mid, r.loops.size());
    EXPECT_GE(r.loops[*r.first_applied_loop].lead - r.loops[mid].lead, 9);
    for (std::size_t i = mid; i < r.loops.size(); ++i) {
        if (r.loops[i].applied_headroom) {
            EXPECT_GE(*r.loops[i].applied_headroom, 0) << "t " << r.loops[i].t;
            EXPECT_LE(*r.loops[i].applied_headroom, 1) << "t " << r.loops[i].t;
        }
    }
}

TEST(LeadSheddingSmoke, JitteryUplinkStopsAtTheSlackGate) {
    LinkModel m;
    m.up = [](std::int64_t k, std::int64_t) { return (k % 2 == 0 ? 30 : 60) * k_ms; };
    ModelResult const r = runModel(m);
    ASSERT_FALSE(r.datagram_samples.empty());
    EXPECT_GE(*std::min_element(r.datagram_samples.begin(), r.datagram_samples.end()), 0);
    ASSERT_TRUE(r.first_applied_loop);
    std::size_t const mid = firstLoopAtOrAfter(r, 15 * k_s);
    ASSERT_LT(mid, r.loops.size());
    EXPECT_GE(r.loops[*r.first_applied_loop].lead - r.loops[mid].lead, 7);
    for (std::size_t i = mid; i < r.loops.size(); ++i) {
        if (r.loops[i].applied_headroom) {
            EXPECT_GE(*r.loops[i].applied_headroom, 1) << "t " << r.loops[i].t;
        }
    }
}

TEST(LeadSheddingSmoke, SnapshotOutageStopsSheddingAfterTheStaleLoops) {
    LinkModel m = steadyLink();
    m.delivered = [](std::int64_t n) { return n * k_tick < 4970 * k_ms; };
    m.duration = 10 * k_s;
    ModelResult const r = runModel(m);
    std::optional<std::size_t> last;
    for (std::size_t i = 0; i < r.loops.size(); ++i) {
        if (r.loops[i].applied_headroom) {
            last = i;
        }
    }
    ASSERT_TRUE(last);
    ASSERT_TRUE(r.loops[*last].shedding) << "the last applied snapshot finds the client shedding";
    std::size_t const stale = *last + static_cast<std::size_t>(k_lead_shed_stale_loops);
    ASSERT_LT(stale + 1, r.loops.size());
    EXPECT_TRUE(r.loops[stale].shedding);
    for (std::size_t i = stale + 1; i < r.loops.size(); ++i) {
        EXPECT_FALSE(r.loops[i].shedding) << "loop " << i;
    }
}

TEST(LeadSheddingSmoke, OneLateDatagramPausesSheddingForAboutTwoWindows) {
    LinkModel m;
    auto late_index = std::make_shared<std::optional<std::int64_t>>();
    m.up = [late_index](std::int64_t k, std::int64_t t) {
        if (!*late_index && t >= 4 * k_s) {
            *late_index = k;
        }
        return (*late_index && **late_index == k) ? 200 * k_ms : 30 * k_ms;
    };
    ModelResult const r = runModel(m);
    std::optional<std::size_t> f;
    for (std::size_t i = 0; i < r.loops.size(); ++i) {
        if (r.loops[i].applied_report && *r.loops[i].applied_report < k_lead_shed_min_slack_ticks &&
            r.loops[i].t >= 4 * k_s) {
            f = i;
            break;
        }
    }
    ASSERT_TRUE(f) << "the late datagram shows in a report";
    ASSERT_GT(*f, 0U);
    EXPECT_TRUE(r.loops[*f - 1].shedding);
    auto const window = static_cast<std::size_t>(k_lead_shed_window_ticks);
    ASSERT_LT(*f + 2 * window, r.loops.size());
    for (std::size_t i = *f; i < *f + window; ++i) {
        EXPECT_FALSE(r.loops[i].shedding) << "loop " << i - *f << " after";
    }
    bool resumed = false;
    for (std::size_t i = *f + window; i <= *f + 2 * window; ++i) {
        resumed = resumed || r.loops[i].shedding;
    }
    EXPECT_TRUE(resumed);
}

}  // namespace
}  // namespace unbound
