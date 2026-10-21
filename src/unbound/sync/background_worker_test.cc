#include "src/unbound/sync/background_worker.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

// BackgroundWorker's contract: one queued job at most (a newer submit replaces a queued one), a
// running job always finishes, Work keeps its state across jobs, and results are visible after
// waitIdle. The tests synchronise only through waitIdle and their own gates.
namespace unbound {
namespace {

// A one-shot latch: wait() blocks until open().
class Gate {
   public:
    void open() {
        {
            std::lock_guard<std::mutex> const lock(m_mutex);
            m_open = true;
        }
        m_cv.notify_all();
    }
    void wait() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait(lock, [this] { return m_open; });
    }

   private:
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_open = false;
};

// What the test observes from the worker thread.
struct Shared {
    Gate entered_first;  // opened when the job that blocks has started
    Gate release_first;  // the blocking job waits on this
    std::mutex mutex;
    std::vector<int> started;
    std::vector<int> completed;
};

struct Result {
    int job = 0;
    int jobs_seen = 0;  // Work's own counter, kept across jobs
};

// A job's value; `blocks` makes Work wait on the shared gate.
struct Job {
    int value = 0;
    bool blocks = false;
};

class CountingWork {
   public:
    explicit CountingWork(std::shared_ptr<Shared> shared) : m_shared(std::move(shared)) {}

    Result operator()(Job&& job) {
        {
            std::lock_guard<std::mutex> const lock(m_shared->mutex);
            m_shared->started.push_back(job.value);
        }
        if (job.blocks) {
            m_shared->entered_first.open();
            m_shared->release_first.wait();
        }
        ++m_seen;
        {
            std::lock_guard<std::mutex> const lock(m_shared->mutex);
            m_shared->completed.push_back(job.value);
        }
        return Result{job.value, m_seen};
    }

   private:
    std::shared_ptr<Shared> m_shared;
    int m_seen = 0;
};

using Worker = BackgroundWorker<Job, CountingWork>;

std::vector<int> startedOf(Shared& shared) {
    std::lock_guard<std::mutex> const lock(shared.mutex);
    return shared.started;
}

std::vector<int> completedOf(Shared& shared) {
    std::lock_guard<std::mutex> const lock(shared.mutex);
    return shared.completed;
}

}  // namespace

TEST(BackgroundWorkerTest, AFreshWorkerHasNoResultAndIsIdle) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    EXPECT_EQ(worker.latest(), nullptr);
    EXPECT_EQ(worker.finished(), 0u);
    EXPECT_TRUE(worker.idle());
}

TEST(BackgroundWorkerTest, WaitIdleOnAnIdleWorkerReturns) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    worker.waitIdle();
    worker.waitIdle();
    EXPECT_TRUE(worker.idle());
    EXPECT_EQ(worker.finished(), 0u);
}

TEST(BackgroundWorkerTest, OneSubmitPublishesItsResult) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    worker.submit(Job{7, false});
    worker.waitIdle();
    EXPECT_TRUE(worker.idle());
    EXPECT_EQ(worker.finished(), 1u);
    ASSERT_NE(worker.latest(), nullptr);
    EXPECT_EQ(worker.latest()->job, 7);
}

TEST(BackgroundWorkerTest, ANewerSubmitReplacesAQueuedJob) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    worker.submit(Job{1, true});
    shared->entered_first.wait();  // job 1 is running, so job 2 can only be queued
    EXPECT_FALSE(worker.idle());
    worker.submit(Job{2, false});
    worker.submit(Job{3, false});
    shared->release_first.open();
    worker.waitIdle();
    EXPECT_EQ(worker.finished(), 2u);
    ASSERT_NE(worker.latest(), nullptr);
    EXPECT_EQ(worker.latest()->job, 3);
    EXPECT_EQ(startedOf(*shared), (std::vector<int>{1, 3}));
    EXPECT_EQ(completedOf(*shared), (std::vector<int>{1, 3}));
}

TEST(BackgroundWorkerTest, WorkKeepsItsStateAcrossJobs) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    for (int i = 1; i <= 4; ++i) {
        worker.submit(Job{i, false});
        worker.waitIdle();
        ASSERT_NE(worker.latest(), nullptr);
        EXPECT_EQ(worker.latest()->job, i);
        EXPECT_EQ(worker.latest()->jobs_seen, i);
        EXPECT_EQ(worker.finished(), static_cast<std::uint64_t>(i));
    }
}

TEST(BackgroundWorkerTest, AnEarlierResultStaysValidAfterALaterJob) {
    auto shared = std::make_shared<Shared>();
    Worker worker(CountingWork{shared});
    worker.submit(Job{1, false});
    worker.waitIdle();
    std::shared_ptr<Result const> const first = worker.latest();
    worker.submit(Job{2, false});
    worker.waitIdle();
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->job, 1);
    EXPECT_EQ(worker.latest()->job, 2);
}

TEST(BackgroundWorkerTest, DestructionLetsTheRunningJobFinishAndDropsTheQueuedOne) {
    auto shared = std::make_shared<Shared>();
    auto worker = std::make_unique<Worker>(CountingWork{shared});
    worker->submit(Job{1, true});
    shared->entered_first.wait();
    worker->submit(Job{2, false});
    std::atomic<bool> destroying{false};
    std::thread destroyer([&] {
        destroying = true;
        worker.reset();
    });
    while (!destroying) {
        std::this_thread::yield();
    }
    // The header gives no observable for the stop request itself; give the destroyer thread a
    // chance to reach it before the running job is let go.
    for (int i = 0; i < 100'000; ++i) {
        std::this_thread::yield();
    }
    shared->release_first.open();
    destroyer.join();
    EXPECT_EQ(completedOf(*shared), (std::vector<int>{1}));
    EXPECT_EQ(startedOf(*shared), (std::vector<int>{1}));
}

}  // namespace unbound
