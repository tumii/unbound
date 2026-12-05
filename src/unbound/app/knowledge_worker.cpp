/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/knowledge_worker.hpp"

#include <utility>

namespace unbound::app {

KnowledgeWorker::StepWork::StepWork(profile::ThreadProfile* profile) : m_profile(profile) {}

KnowledgeResult KnowledgeWorker::StepWork::operator()(KnowledgeJob&& job) {
    if (m_last_epoch.has_value() && *m_last_epoch != job.epoch) m_tracker.reset();
    m_last_epoch = job.epoch;
    TeamKnowledge knowledge;
    {
        ProfileInstall const install(m_profile);
        profile::FrameScope const frame;
        profile::Scope const scope("knowledge.step");
        knowledge = m_tracker.update(job.world, *job.map, job.side);
    }
    std::shared_ptr<profile::LiveProfile const> live =
        m_publisher.refresh(m_profile, profile::nowNs());
    return KnowledgeResult{std::move(knowledge), job.epoch, job.serial, m_tracker.steps(),
                           std::move(live)};
}

KnowledgeWorker::KnowledgeWorker(profile::ThreadProfileSettings profile_settings)
    : m_profile(std::move(profile_settings)), m_worker(StepWork(&m_profile)) {}

KnowledgeWorker::~KnowledgeWorker() = default;

void KnowledgeWorker::collect() {
    std::shared_ptr<KnowledgeResult const> latest = m_worker.latest();
    if (latest == nullptr || latest->epoch != m_epoch) return;
    if (latest->serial == m_submitted) m_awaiting = false;
    m_steps = latest->steps;
    m_live_profile = latest->live_profile;
    m_collected = std::move(latest);
}

TeamKnowledge const* KnowledgeWorker::held() const {
    return m_collected != nullptr ? &m_collected->knowledge : nullptr;
}

TeamKnowledge const& KnowledgeWorker::knowledgeFor(KnowledgeSide side, TickPoint tick) {
    TeamKnowledge const* const knowledge = held();
    if (knowledge != nullptr && knowledge->side == side && knowledge->updated_at <= tick) {
        return *knowledge;
    }
    m_empty = TeamKnowledge{side, tick, {}, 0};
    return m_empty;
}

bool KnowledgeWorker::wants(TickPoint tick, KnowledgeSide side) const {
    return !m_awaiting && visibility::knowledgeDue(held(), tick, side);
}

void KnowledgeWorker::submit(WorldState world, std::shared_ptr<GameMap const> map,
                             KnowledgeSide side) {
    ++m_submitted;
    m_awaiting = true;
    m_worker.submit(KnowledgeJob{std::move(world), std::move(map), side, m_epoch, m_submitted});
}

void KnowledgeWorker::reset() {
    ++m_epoch;
    m_collected.reset();
    m_awaiting = false;
}

void KnowledgeWorker::waitIdle() { m_worker.waitIdle(); }

std::uint64_t KnowledgeWorker::steps() const { return m_steps; }

std::shared_ptr<profile::LiveProfile const> KnowledgeWorker::liveProfile() const {
    return m_live_profile;
}

profile::ThreadCapture KnowledgeWorker::capture() {
    m_worker.waitIdle();
    return m_profile.capture();
}

}  // namespace unbound::app
