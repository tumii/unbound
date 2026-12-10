/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <windows.h>

#include <atomic>

#include "src/unbound/platform/stop_signal.hpp"

namespace unbound::platform {

namespace {

std::atomic<bool> g_stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

BOOL WINAPI onConsoleControl(DWORD control_type) {
    switch (control_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
            requestStop();
            return TRUE;
        default:
            return FALSE;
    }
}

}  // namespace

void installStopHandlers() { ::SetConsoleCtrlHandler(&onConsoleControl, TRUE); }

bool stopRequested() { return g_stop_requested.load(std::memory_order_relaxed); }

void requestStop() { g_stop_requested.store(true, std::memory_order_relaxed); }

}  // namespace unbound::platform
