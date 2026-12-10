/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The OS's request to stop a headless process (Ctrl-C, a terminate signal, a closed console),
// turned into a flag the process's own loop polls, so the loop can return and every destructor
// runs.
namespace unbound::platform {

/// \brief Installs the stop handlers: POSIX SIGINT and SIGTERM; on Windows a console control
///   handler for Ctrl-C, Ctrl-Break and a closed console window. Each sets the flag
///   `stopRequested` reads.
/// \detail POSIX: the handlers are one-shot (SA_RESETHAND), so a second Ctrl-C while the process
///   is stopping takes the default action and ends it at once. Windows: the handler answers it
///   handled the event; for a closed console the OS ends the process as soon as the handler
///   returns, so that path sets the flag but the loop may not get to stop cleanly.
///   Safe to call more than once.
void installStopHandlers();

/// \brief Whether a stop was requested since the process started (by a handled signal or
///   console event, or by `requestStop`). Async-signal-safe.
[[nodiscard]] bool stopRequested();

/// \brief Sets the stop flag as a handled signal would.
void requestStop();

}  // namespace unbound::platform
