/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound {

/// \brief Remembers the last request id a session thread took from one request channel, and
///   hands out a request only when it is new.
/// \detail A request is new when its `request_id` is neither 0 ("never requested": the shell
///   issues every kind's ids from 1, shell/requests.hpp) nor the id this cursor took last. Only
///   equality with the last id is checked, so a lower non-zero id counts as new.
///   SnapshotBuffer is latest-wins: requests published between two takes are never seen, only
///   the newest. A fresh cursor has taken nothing (lastId() == 0). One cursor per channel; a
///   cursor used on two channels compares their ids with each other.
class RequestCursor {
   public:
    /// \brief The newest request on `buffer` if it is new (see the class), recording its id;
    ///   nullopt otherwise, the last id unchanged.
    /// \detail A null `buffer` (an optional channel the thread was not given) gives nullopt.
    ///   Reads the buffer once (`SnapshotBuffer::read`). `Request` is any type with a
    ///   `std::uint64_t request_id` member.
    template <class Request>
    [[nodiscard]] std::optional<Request> take(SnapshotBuffer<Request> const* buffer) {
        if (buffer == nullptr) {
            return std::nullopt;
        }
        Request const latest = buffer->read();
        if (latest.request_id == 0 || latest.request_id == m_last_id) {
            return std::nullopt;
        }
        m_last_id = latest.request_id;
        return latest;
    }

    /// \brief The id of the last request take() returned, 0 before the first.
    [[nodiscard]] std::uint64_t lastId() const { return m_last_id; }

   private:
    std::uint64_t m_last_id = 0;
};

}  // namespace unbound
