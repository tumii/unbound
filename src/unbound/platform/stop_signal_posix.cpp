/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <signal.h>

#include <atomic>

#include "src/unbound/platform/stop_signal.hpp"

namespace unbound::platform {

namespace {

std::atomic<bool> g_stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

void onStopSignal(int /*signal_number*/) { requestStop(); }

}  // namespace

void installStopHandlers() {
    struct sigaction action{};
    action.sa_handler = &onStopSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

bool stopRequested() { return g_stop_requested.load(std::memory_order_relaxed); }

void requestStop() { g_stop_requested.store(true, std::memory_order_relaxed); }

}  // namespace unbound::platform
