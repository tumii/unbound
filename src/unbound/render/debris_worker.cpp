/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/debris_worker.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace unbound::render {

namespace {

/// \brief Removes from `pieces` every piece with `pose_ns - born_ns >= k_debris_life_ns`, then the
///   piece with the smallest `born_ns` (the first of equals) while more than
///   `k_debris_max_pieces` remain, keeping the order of the rest.
void expireAndCap(std::vector<DebrisPiece>& pieces, std::int64_t pose_ns) {
    std::erase_if(pieces, [pose_ns](DebrisPiece const& piece) {
        return pose_ns - piece.born_ns >= k_debris_life_ns;
    });
    if (pieces.size() <= k_debris_max_pieces) return;
    std::vector<std::size_t> order(pieces.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::stable_sort(order, [&pieces](std::size_t lhs, std::size_t rhs) {
        return pieces[lhs].born_ns < pieces[rhs].born_ns;
    });
    std::vector<bool> removed(pieces.size(), false);
    std::size_t const excess = pieces.size() - k_debris_max_pieces;
    for (std::size_t i = 0; i < excess; ++i) removed[order[i]] = true;
    std::vector<DebrisPiece> kept;
    kept.reserve(k_debris_max_pieces);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (!removed[i]) kept.push_back(std::move(pieces[i]));
    }
    pieces = std::move(kept);
}

}  // namespace

DebrisWorker::JobWork::JobWork(GameMap const* map, profile::ThreadProfile* profile)
    : m_map(map), m_profile(profile) {}

DebrisResult DebrisWorker::JobWork::operator()(DebrisJob&& job) {
    std::vector<DebrisPiece> pieces = std::move(job.base);
    {
        profile::ThreadProfile* const previous = profile::install(m_profile);
        {
            profile::FrameScope const frame;
            profile::Scope const scope("debris.step");
            stepDebris(pieces, *m_map, job.target_pose_ns - job.base_pose_ns);
            std::size_t begin = 0;
            while (begin < job.fresh.size()) {
                std::size_t end = begin + 1;
                while (end < job.fresh.size() &&
                       job.fresh[end].born_ns == job.fresh[begin].born_ns) {
                    ++end;
                }
                std::vector<DebrisPiece> run(job.fresh.begin() + static_cast<std::ptrdiff_t>(begin),
                                             job.fresh.begin() + static_cast<std::ptrdiff_t>(end));
                stepDebris(run, *m_map, job.target_pose_ns - job.fresh[begin].born_ns);
                pieces.insert(pieces.end(), run.begin(), run.end());
                begin = end;
            }
            expireAndCap(pieces, job.target_pose_ns);
        }
        profile::install(previous);
    }
    std::int64_t const now_ns = profile::nowNs();
    if (!m_last_take_ns.has_value() ||
        now_ns - *m_last_take_ns >= profile::k_live_publish_period_ns) {
        m_live = std::make_shared<profile::LiveProfile const>(
            m_profile->live(profile::k_live_window_ns, profile::k_live_history_frames));
        m_last_take_ns = now_ns;
    }
    return DebrisResult{std::move(pieces), job.target_pose_ns, job.epoch, job.serial, m_live};
}

DebrisWorker::DebrisWorker(GameMap const& map, profile::ThreadProfileSettings profile_settings)
    : m_profile(std::move(profile_settings)), m_worker(JobWork(&map, &m_profile)) {}

DebrisWorker::~DebrisWorker() = default;

void DebrisWorker::resetAt(std::int64_t pose_ns) {
    ++m_epoch;
    m_awaiting = false;
    m_stepped.clear();
    m_stepped_pose_ns = pose_ns;
    m_in_flight.clear();
    m_pending.clear();
    m_drawn.clear();
}

std::vector<DebrisPiece> const& DebrisWorker::update(std::span<DebrisSuit const> suits,
                                                     std::span<Explosion const> explosions,
                                                     std::int64_t pose_ns,
                                                     std::uint64_t round_epoch) {
    auto const remember = [&](std::int64_t stored_pose_ns) {
        m_seen.clear();
        for (DebrisSuit const& suit : suits)
            m_seen.insert_or_assign(suit.state.spawn.agent_id, suit);
        m_last_pose_ns = stored_pose_ns;
        m_round_epoch = round_epoch;
    };
    if (debrisFieldResets(m_primed, m_round_epoch, m_last_pose_ns, round_epoch, pose_ns)) {
        resetAt(pose_ns);
        remember(pose_ns);
        m_primed = true;
        return m_drawn;
    }
    pose_ns = std::max(pose_ns, m_last_pose_ns);
    for (auto const& [agent_id, suit] : m_seen) {
        bool const still_drawn = std::ranges::any_of(
            suits, [id = agent_id](DebrisSuit const& s) { return s.state.spawn.agent_id == id; });
        if (still_drawn) continue;
        std::vector<DebrisPiece> spawned = spawnDebris(suit, explosions, pose_ns);
        m_pending.insert(m_pending.end(), spawned.begin(), spawned.end());
    }
    if (m_awaiting) {
        std::shared_ptr<DebrisResult const> const latest = m_worker.latest();
        if (latest != nullptr && latest->epoch == m_epoch && latest->serial == m_submitted) {
            m_stepped = latest->pieces;
            m_stepped_pose_ns = latest->target_pose_ns;
            m_in_flight.clear();
            m_awaiting = false;
            ++m_collected;
            m_live_profile = latest->live_profile;
        }
    }
    if (!m_awaiting &&
        (!m_pending.empty() || (!m_stepped.empty() && m_stepped_pose_ns != pose_ns))) {
        ++m_submitted;
        m_awaiting = true;
        m_in_flight = m_pending;
        m_pending.clear();
        m_worker.submit(
            DebrisJob{m_stepped, m_stepped_pose_ns, m_in_flight, pose_ns, m_epoch, m_submitted});
    }
    m_drawn.clear();
    m_drawn.reserve(m_stepped.size() + m_in_flight.size() + m_pending.size());
    for (DebrisPiece const& piece : m_stepped) {
        m_drawn.push_back(debrisAt(piece, pose_ns - m_stepped_pose_ns));
    }
    for (DebrisPiece const& piece : m_in_flight) {
        m_drawn.push_back(debrisAt(piece, pose_ns - piece.born_ns));
    }
    for (DebrisPiece const& piece : m_pending) {
        m_drawn.push_back(debrisAt(piece, pose_ns - piece.born_ns));
    }
    expireAndCap(m_drawn, pose_ns);
    remember(pose_ns);
    return m_drawn;
}

void DebrisWorker::forget(std::span<std::uint64_t const> agent_ids) {
    for (std::uint64_t const agent_id : agent_ids) m_seen.erase(agent_id);
}

void DebrisWorker::waitIdle() { m_worker.waitIdle(); }

std::uint64_t DebrisWorker::collected() const { return m_collected; }

std::shared_ptr<profile::LiveProfile const> DebrisWorker::liveProfile() const {
    return m_live_profile;
}

profile::ThreadCapture DebrisWorker::capture() {
    m_worker.waitIdle();
    return m_profile.capture();
}

}  // namespace unbound::render
