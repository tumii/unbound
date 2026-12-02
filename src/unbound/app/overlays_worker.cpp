/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/overlays_worker.hpp"

#include <utility>

namespace unbound::app {

OverlaysWorker::JobWork::JobWork(profile::ThreadProfile* profile) : m_profile(profile) {}

OverlaysResult OverlaysWorker::JobWork::operator()(OverlaysJob&& job) {
    if (m_last_epoch.has_value() && *m_last_epoch != job.epoch) {
        m_tilts.reset();
        m_paths.reset();
    }
    m_last_epoch = job.epoch;
    WorldOverlayParts parts;
    {
        ProfileInstall const install(m_profile);
        profile::FrameScope const frame;
        {
            profile::Scope const scope("overlays.parts");
            WorldOverlayInputs inputs;
            inputs.world = &job.world;
            inputs.map = job.map.get();
            inputs.constraint = job.constraint;
            inputs.ego_has_body = job.ego_has_body;
            inputs.ego_id = job.ego_id;
            inputs.presentation = job.presentation.get();
            inputs.knowledge = job.knowledge.has_value() ? &*job.knowledge : nullptr;
            inputs.lasered_agent = job.lasered_agent;
            parts = buildWorldOverlayParts(inputs, &m_paths);
        }
        {
            profile::Scope const scope("overlays.tilts");
            parts.tilts =
                m_tilts.update(job.world.tick, job.world.agents, *job.map, job.constraint);
        }
    }
    ++m_jobs;
    std::shared_ptr<profile::LiveProfile const> live =
        m_publisher.refresh(m_profile, profile::nowNs());
    return OverlaysResult{std::move(parts), job.epoch, job.serial, m_jobs, std::move(live)};
}

OverlaysWorker::OverlaysWorker(profile::ThreadProfileSettings profile_settings)
    : m_profile(std::move(profile_settings)), m_worker(JobWork(&m_profile)) {}

OverlaysWorker::~OverlaysWorker() = default;

void OverlaysWorker::collect() {
    std::shared_ptr<OverlaysResult const> latest = m_worker.latest();
    if (latest == nullptr || latest->epoch != m_epoch) return;
    if (latest->serial == m_submitted) m_awaiting = false;
    m_jobs = latest->jobs;
    m_live_profile = latest->live_profile;
    m_collected = std::move(latest);
}

WorldOverlayParts const* OverlaysWorker::held() const {
    return m_collected != nullptr ? &m_collected->parts : nullptr;
}

bool OverlaysWorker::wants(TickPoint tick) const {
    WorldOverlayParts const* const parts = held();
    return !m_awaiting && (parts == nullptr || parts->tick != tick);
}

void OverlaysWorker::submit(WorldState world, std::shared_ptr<GameMap const> map,
                            MovementConstraint constraint, bool ego_has_body, std::uint64_t ego_id,
                            std::shared_ptr<WorldPresentation const> presentation,
                            std::optional<TeamKnowledge> knowledge,
                            std::optional<std::uint64_t> lasered_agent) {
    ++m_submitted;
    m_awaiting = true;
    m_worker.submit(OverlaysJob{std::move(world), std::move(map), constraint, ego_has_body, ego_id,
                                std::move(presentation), std::move(knowledge), lasered_agent,
                                m_epoch, m_submitted});
}

void OverlaysWorker::reset() {
    ++m_epoch;
    m_collected.reset();
    m_awaiting = false;
}

void OverlaysWorker::waitIdle() { m_worker.waitIdle(); }

std::uint64_t OverlaysWorker::jobs() const { return m_jobs; }

std::shared_ptr<profile::LiveProfile const> OverlaysWorker::liveProfile() const {
    return m_live_profile;
}

profile::ThreadCapture OverlaysWorker::capture() {
    m_worker.waitIdle();
    return m_profile.capture();
}

}  // namespace unbound::app
