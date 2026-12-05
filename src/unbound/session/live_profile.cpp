/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/live_profile.hpp"

namespace unbound::app {

ProfileInstall::ProfileInstall(profile::ThreadProfile* profile)
    : m_previous(profile::install(profile)) {}

ProfileInstall::~ProfileInstall() { profile::install(m_previous); }

std::shared_ptr<profile::LiveProfile const> LiveProfilePublisher::refresh(
    profile::ThreadProfile const* profile, std::int64_t now_ns) {
    if (profile == nullptr) {
        return nullptr;
    }
    bool const due = !m_last_take_ns.has_value() ||
                     now_ns - *m_last_take_ns >= profile::k_live_publish_period_ns;
    if (profile->retainedFrames() > 0 && due) {
        m_latest = std::make_shared<profile::LiveProfile const>(
            profile->live(profile::k_live_window_ns, profile::k_live_history_frames));
        m_last_take_ns = now_ns;
    }
    return m_latest;
}

}  // namespace unbound::app
