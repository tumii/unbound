/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"

namespace unbound::app {

/// \brief Installs a profile on the calling thread for this object's lifetime.
/// \detail Construction calls `profile::install(profile)` (nullptr installs none) and keeps the
///   profile it replaced; destruction reinstalls that one.
class ProfileInstall {
   public:
    /// \brief Makes `profile` the calling thread's current profile.
    explicit ProfileInstall(profile::ThreadProfile* profile);
    /// \brief Restores the profile current before construction.
    ~ProfileInstall();
    ProfileInstall(ProfileInstall const&) = delete;
    ProfileInstall& operator=(ProfileInstall const&) = delete;
    ProfileInstall(ProfileInstall&&) = delete;
    ProfileInstall& operator=(ProfileInstall&&) = delete;

   private:
    profile::ThreadProfile* m_previous = nullptr;
};

/// \brief Rate-limits a thread's live summary to one snapshot per k_live_publish_period_ns.
class LiveProfilePublisher {
   public:
    /// \brief The live summary to show at `now_ns`.
    /// \detail Null `profile` gives null. Otherwise, when `profile` has at least one retained frame
    ///   and either nothing was taken yet or `now_ns` - (the time of the last take) >=
    ///   k_live_publish_period_ns, takes a new snapshot `profile->live(k_live_window_ns,
    ///   k_live_history_frames)` at `now_ns`. Returns the latest snapshot taken (null before the
    ///   first); repeated calls between takes return the same pointer. A null `profile` changes
    ///   nothing (the latest snapshot and the time of the last take stay as they were). A profile
    ///   without retained frames takes nothing and does not start the period. Each publisher keeps
    ///   its own state; a take is a new object (a different pointer) even when the summary equals
    ///   the previous one.
    [[nodiscard]] std::shared_ptr<profile::LiveProfile const> refresh(
        profile::ThreadProfile const* profile, std::int64_t now_ns);

   private:
    std::shared_ptr<profile::LiveProfile const> m_latest;
    std::optional<std::int64_t> m_last_take_ns;
};

}  // namespace unbound::app
