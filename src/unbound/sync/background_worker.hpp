/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>

namespace unbound {

/// \brief One background thread that runs `Work` on the latest submitted job and publishes the
///   last finished result.
/// \tparam Job a movable job type.
/// \tparam Work a movable callable `R(Job&&)`, with R not void.
/// \detail The thread starts in the constructor and sleeps while there is nothing to do.
///   - Jobs: there is at most one queued job. `submit` queues a job. A job still queued (not
///     started) is replaced by a newer `submit` and never runs. A running job always runs to its
///     end.
///   - `Work` runs only on the worker thread, never concurrently with itself, and at most once
///     per job, in submission order among the jobs that run, so it may keep state across jobs.
///     `Work` must not throw: an exception on the worker thread ends the program
///     (`std::terminate`).
///   - Results: when a job finishes, its result becomes `latest()` and `finished()` grows by one,
///     both visible to any thread after `waitIdle()` returns.
///   Every public member is safe to call from any thread. The type is neither copyable nor
///   movable.
template <typename Job, typename Work>
class BackgroundWorker {
   public:
    using Result = std::invoke_result_t<Work&, Job&&>;
    static_assert(!std::is_void_v<Result>, "Work must return a result");

    /// \brief Starts the worker thread with `work`.
    explicit BackgroundWorker(Work work)
        : m_work(std::move(work)), m_thread([this](std::stop_token stop) { run(stop); }) {}

    /// \brief Stops the thread: a running job finishes, a queued job never runs, then it joins.
    /// \todo ISSUE 26-10-21-10 BackgroundWorker: dropping a queued job on destruction is unpinned
    ~BackgroundWorker() {
        m_thread.request_stop();
        m_thread.join();
    }

    BackgroundWorker(BackgroundWorker const&) = delete;
    BackgroundWorker& operator=(BackgroundWorker const&) = delete;
    BackgroundWorker(BackgroundWorker&&) = delete;
    BackgroundWorker& operator=(BackgroundWorker&&) = delete;

    /// \brief Queues `job`, replacing a queued job that has not started. Never waits for a
    ///   running job.
    void submit(Job job) {
        {
            std::lock_guard<std::mutex> const lock(m_mutex);
            m_queued.emplace(std::move(job));
        }
        m_wake.notify_one();
    }

    /// \brief The result of the last finished job, or null before the first one finished.
    [[nodiscard]] std::shared_ptr<Result const> latest() const {
        std::lock_guard<std::mutex> const lock(m_mutex);
        return m_latest;
    }

    /// \brief How many jobs finished since construction.
    [[nodiscard]] std::uint64_t finished() const {
        std::lock_guard<std::mutex> const lock(m_mutex);
        return m_finished;
    }

    /// \brief Whether no job is queued or running.
    [[nodiscard]] bool idle() const {
        std::lock_guard<std::mutex> const lock(m_mutex);
        return !m_queued.has_value() && !m_running;
    }

    /// \brief Blocks until `idle()`. Returns at once when already idle.
    void waitIdle() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_idle.wait(lock, [this] { return !m_queued.has_value() && !m_running; });
    }

   private:
    /// \brief The worker thread's loop: takes the queued job, runs it, publishes its result.
    /// \detail On a stop request it drops a queued job and returns; a running job is never
    ///   interrupted because the stop is checked only between jobs.
    void run(std::stop_token const& stop) {
        while (true) {
            std::optional<Job> job;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_wake.wait(lock, stop, [this] { return m_queued.has_value(); });
                if (stop.stop_requested()) {
                    m_queued.reset();
                    lock.unlock();
                    m_idle.notify_all();
                    return;
                }
                job.emplace(std::move(*m_queued));
                m_queued.reset();
                m_running = true;
            }
            auto result = std::make_shared<Result const>(m_work(std::move(*job)));
            {
                std::lock_guard<std::mutex> const lock(m_mutex);
                m_latest = std::move(result);
                ++m_finished;
                m_running = false;
            }
            m_idle.notify_all();
        }
    }

    Work m_work;
    mutable std::mutex m_mutex;
    std::condition_variable_any m_wake;
    std::condition_variable m_idle;
    std::optional<Job> m_queued;
    bool m_running = false;
    std::shared_ptr<Result const> m_latest;
    std::uint64_t m_finished = 0;
    std::jthread m_thread;
};

}  // namespace unbound
