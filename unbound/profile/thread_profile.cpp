/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/thread_profile.hpp"

#include <algorithm>
#include <chrono>
#include <span>
#include <utility>

#include "unbound/profile/summary.hpp"

namespace unbound::profile {

namespace {

thread_local ThreadProfile* t_current_profile = nullptr;

/// \brief The end of `frame`: start + duration.
std::int64_t frameEnd(FrameRecord const& frame) { return frame.start_ns + frame.duration_ns; }

}  // namespace

ThreadProfile::ThreadProfile(ThreadProfileSettings settings) : m_settings(std::move(settings)) {}

void ThreadProfile::beginFrame(std::int64_t now_ns) {
    if (m_frame_open) {
        endFrame(now_ns);
    }
    m_open_frame = FrameRecord{.start_ns = now_ns, .duration_ns = 0, .scopes = {}};
    m_open_frame.scopes.reserve(m_last_frame_scopes);
    m_open_scopes.clear();
    m_frame_open = true;
    ++m_frame_serial;
    if (!m_first_frame_start_ns.has_value()) {
        m_first_frame_start_ns = now_ns;
    }
}

void ThreadProfile::endFrame(std::int64_t now_ns) {
    if (!m_frame_open) {
        return;
    }
    for (std::size_t const index : m_open_scopes) {
        ScopeEvent& event = m_open_frame.scopes[index];
        event.duration_ns = std::max<std::int64_t>(0, now_ns - event.start_ns);
    }
    m_open_scopes.clear();
    m_open_frame.duration_ns = std::max<std::int64_t>(0, now_ns - m_open_frame.start_ns);
    m_frame_open = false;
    std::int64_t const latest_end = frameEnd(m_open_frame);
    if (!m_retained.empty() && frameEnd(m_retained.back()) > latest_end) {
        m_ends_monotonic = false;
    }
    m_last_frame_scopes = m_open_frame.scopes.size();
    m_retained.push_back(std::move(m_open_frame));
    m_open_frame = FrameRecord{};
    if (!m_settings.retain_ns.has_value()) {
        return;
    }
    std::int64_t const cutoff = latest_end - *m_settings.retain_ns;
    if (m_ends_monotonic) {
        while (!m_retained.empty() && frameEnd(m_retained.front()) < cutoff) {
            m_retained.pop_front();
        }
        return;
    }
    std::erase_if(m_retained,
                  [cutoff](FrameRecord const& frame) { return frameEnd(frame) < cutoff; });
    m_ends_monotonic = std::ranges::is_sorted(
        m_retained, {}, [](FrameRecord const& frame) { return frameEnd(frame); });
}

bool ThreadProfile::frameOpen() const { return m_frame_open; }

ScopeToken ThreadProfile::open(std::string_view name, std::int64_t now_ns) {
    if (!m_frame_open || m_open_scopes.size() >= k_max_depth) {
        return ScopeToken{};
    }
    auto const depth = static_cast<std::uint8_t>(m_open_scopes.size());
    std::size_t const index = m_open_frame.scopes.size();
    m_open_frame.scopes.push_back(
        ScopeEvent{.name = name, .start_ns = now_ns, .duration_ns = 0, .depth = depth});
    m_open_scopes.push_back(index);
    return ScopeToken{
        .frame_serial = m_frame_serial, .depth = depth, .recorded = true, .event_index = index};
}

void ThreadProfile::close(ScopeToken token, std::int64_t now_ns) {
    if (!token.recorded || !m_frame_open || token.frame_serial != m_frame_serial) {
        return;
    }
    if (token.depth >= m_open_scopes.size() || m_open_scopes[token.depth] != token.event_index) {
        return;
    }
    for (std::size_t position = token.depth; position < m_open_scopes.size(); ++position) {
        ScopeEvent& event = m_open_frame.scopes[m_open_scopes[position]];
        event.duration_ns = std::max<std::int64_t>(0, now_ns - event.start_ns);
    }
    m_open_scopes.resize(token.depth);
}

void ThreadProfile::addScope(std::string_view name, std::int64_t start_ns,
                             std::int64_t duration_ns) {
    if (!m_frame_open || m_open_scopes.size() >= k_max_depth) {
        return;
    }
    m_open_frame.scopes.push_back(
        ScopeEvent{.name = name,
                   .start_ns = start_ns,
                   .duration_ns = std::max<std::int64_t>(0, duration_ns),
                   .depth = static_cast<std::uint8_t>(m_open_scopes.size())});
}

std::size_t ThreadProfile::retainedFrames() const { return m_retained.size(); }

ThreadCapture ThreadProfile::capture() const {
    ThreadCapture result{
        .thread_name = m_settings.thread_name, .budget_ns = m_settings.budget_ns, .frames = {}};
    if (!m_first_frame_start_ns.has_value()) {
        return result;
    }
    std::int64_t const first_kept_start = *m_first_frame_start_ns + m_settings.capture_warmup_ns;
    for (FrameRecord const& frame : m_retained) {
        if (frame.start_ns >= first_kept_start) {
            result.frames.push_back(frame);
        }
    }
    return result;
}

LiveProfile ThreadProfile::live(std::int64_t window_ns, std::size_t history) const {
    LiveProfile result;
    if (m_retained.empty()) {
        result.summary =
            summarize(m_settings.thread_name, std::span<FrameRecord const>{}, m_settings.budget_ns);
        return result;
    }
    std::int64_t const cutoff = frameEnd(m_retained.back()) - window_ns;
    std::vector<FrameRecord const*> window;
    window.reserve(m_retained.size());
    for (FrameRecord const& frame : m_retained) {
        if (frameEnd(frame) >= cutoff) {
            window.push_back(&frame);
        }
    }
    result.summary = summarize(m_settings.thread_name, std::span<FrameRecord const* const>(window),
                               m_settings.budget_ns);
    std::size_t const count = std::min(history, m_retained.size());
    result.recent_frame_ms.reserve(count);
    for (auto frame = m_retained.end() - static_cast<std::ptrdiff_t>(count);
         frame != m_retained.end(); ++frame) {
        result.recent_frame_ms.push_back(
            static_cast<float>(static_cast<double>(frame->duration_ns) / 1'000'000.0));
    }
    return result;
}

ThreadProfile* install(ThreadProfile* profile) { return std::exchange(t_current_profile, profile); }

ThreadProfile* current() { return t_current_profile; }

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

Scope::Scope(std::string_view name) : m_profile(current()) {
    if (m_profile != nullptr) {
        m_token = m_profile->open(name, nowNs());
    }
}

Scope::~Scope() {
    if (m_profile != nullptr) {
        m_profile->close(m_token, nowNs());
    }
}

FrameScope::FrameScope() : m_profile(current()) {
    if (m_profile != nullptr) {
        m_profile->beginFrame(nowNs());
    }
}

FrameScope::~FrameScope() {
    if (m_profile != nullptr) {
        m_profile->endFrame(nowNs());
    }
}

}  // namespace unbound::profile
