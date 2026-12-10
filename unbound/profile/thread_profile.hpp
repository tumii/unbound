/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/profile/profile_data.hpp"

namespace unbound::profile {

/// \brief How a ThreadProfile keeps its frames. `retain_ns` empty keeps every frame.
struct ThreadProfileSettings {
    std::string thread_name;
    std::optional<std::int64_t> retain_ns;
    std::int64_t capture_warmup_ns = 0;
    std::optional<std::int64_t> budget_ns;
};

/// \brief What `open` hands back so `close` closes exactly that scope.
/// \detail `event_index` is the scope's position in its frame's events; together with
///   `frame_serial` it names one scope of one frame.
struct ScopeToken {
    std::uint64_t frame_serial = 0;
    std::uint8_t depth = 0;
    bool recorded = false;
    std::size_t event_index = 0;
};

/// \brief One thread's frame and scope recorder; every time is a caller-given steady clock ns.
/// \detail Not thread-safe: one thread records, and another may read only after the recording
///   thread has stopped. Every duration is max(0, end - start). Names must outlive the profile and
///   everything made from it (string literals).
class ThreadProfile {
   public:
    /// \brief An empty profile with `settings`; no frame open, none retained.
    explicit ThreadProfile(ThreadProfileSettings settings);

    /// \brief Opens a frame at `now_ns`; an open frame is first ended at `now_ns` (endFrame).
    void beginFrame(std::int64_t now_ns);
    /// \brief Ends the open frame at `now_ns`, first closing every scope still open at `now_ns`,
    ///   and applies retention: afterwards the retained frames are exactly the completed frames
    ///   whose end is >= (end of the latest frame) - retain_ns (all of them without retain_ns).
    ///   No-op without an open frame.
    /// \detail "End" is start + duration; "the latest frame" is the frame this call ends.
    void endFrame(std::int64_t now_ns);
    /// \brief Whether a frame is open.
    [[nodiscard]] bool frameOpen() const;
    /// \brief Opens scope `name` at `now_ns` at depth = number of open scopes.
    /// \detail Recorded (token.recorded true, event appended) only with a frame open and fewer than
    ///   k_max_depth scopes open; otherwise nothing changes and the token is unrecorded.
    [[nodiscard]] ScopeToken open(std::string_view name, std::int64_t now_ns);
    /// \brief Closes `token`'s scope and every scope opened after it at `now_ns`.
    /// \detail No-op when the token is unrecorded, its frame is not the open frame (ended, or no
    ///   frame open), or its scope is already closed.
    void close(ScopeToken token, std::int64_t now_ns);
    /// \brief Appends an already closed scope (start, duration) at depth = number of open scopes,
    ///   after the events recorded so far. No-op without an open frame or with k_max_depth open.
    /// \detail A negative `duration_ns` is stored as 0.
    void addScope(std::string_view name, std::int64_t start_ns, std::int64_t duration_ns);
    /// \brief How many completed frames are retained.
    [[nodiscard]] std::size_t retainedFrames() const;
    /// \brief The thread name, the budget and the retained frames whose start is >= (start of the
    ///   first frame ever begun) + capture_warmup_ns, oldest first.
    [[nodiscard]] ThreadCapture capture() const;
    /// \brief `summarize(thread_name, W, budget_ns)` over the retained frames W whose end is >=
    ///   (end of the latest retained frame) - window_ns, plus the durations in ms of the last
    ///   min(history, retained) retained frames, oldest first. No frames: frames 0, empty history.
    /// \pre `window_ns > 0`.
    [[nodiscard]] LiveProfile live(std::int64_t window_ns, std::size_t history) const;

   private:
    ThreadProfileSettings m_settings;
    std::deque<FrameRecord> m_retained;
    FrameRecord m_open_frame;
    bool m_frame_open = false;
    std::uint64_t m_frame_serial = 0;
    std::vector<std::size_t> m_open_scopes;
    std::optional<std::int64_t> m_first_frame_start_ns;
    bool m_ends_monotonic = true;
    /// Scope events the last ended frame recorded; a new frame reserves that many.
    std::size_t m_last_frame_scopes = 0;
};

/// \brief Makes `profile` the calling thread's current profile (nullptr: none); returns the one it
///   replaces. Other threads are unaffected.
ThreadProfile* install(ThreadProfile* profile);
/// \brief The calling thread's current profile, nullptr when none is installed.
[[nodiscard]] ThreadProfile* current();
/// \brief std::chrono::steady_clock::now() since its epoch, in ns.
[[nodiscard]] std::int64_t nowNs();

/// \brief RAII scope on the profile current at construction: opens at construction and closes
///   its own token at destruction (nowNs), on that same profile even if `install` changed since.
///   Does nothing when no profile is installed.
class Scope {
   public:
    /// \brief Opens `name` (a string literal) on the current profile at nowNs().
    explicit Scope(std::string_view name);
    /// \brief Closes the scope opened at construction at nowNs().
    ~Scope();
    Scope(Scope const&) = delete;
    Scope& operator=(Scope const&) = delete;
    Scope(Scope&&) = delete;
    Scope& operator=(Scope&&) = delete;

   private:
    ThreadProfile* m_profile = nullptr;
    ScopeToken m_token;
};

/// \brief RAII frame on the profile current at construction: beginFrame at construction, endFrame
///   at destruction (nowNs), on that same profile. Does nothing when no profile is installed.
class FrameScope {
   public:
    /// \brief Begins a frame on the current profile at nowNs().
    FrameScope();
    /// \brief Ends the frame on the profile current at construction at nowNs().
    ~FrameScope();
    FrameScope(FrameScope const&) = delete;
    FrameScope& operator=(FrameScope const&) = delete;
    FrameScope(FrameScope&&) = delete;
    FrameScope& operator=(FrameScope&&) = delete;

   private:
    ThreadProfile* m_profile = nullptr;
};

}  // namespace unbound::profile
