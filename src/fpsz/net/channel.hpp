#pragma once

#include <cstddef>
#include <vector>

namespace fpsz {

// Datagram-oriented transport seam (UDP-like: unreliable, unordered,
// message-framed) between one server and one client. Both directions carry
// nothing but byte blobs -- exactly what sync/serialization produces (a
// serialized WorldState is the snapshot channel, a serialized PlayerInputState
// the input channel) -- so any Channel implementation (the in-process
// LoopbackLink here, a real UDP/WebSocket socket later) is a drop-in behind the
// same interface. The netcode above never knows which it is talking to.
class Channel {
   public:
    virtual ~Channel() = default;

    // Queue one datagram for delivery to the peer. Whole-message: the link may
    // drop, delay, or reorder it, but never split or corrupt it (same guarantee
    // a single UDP datagram gives).
    virtual void send(std::vector<std::byte> payload) = 0;

    // Take every datagram that has become deliverable to THIS endpoint since the
    // last call, in delivery order, and remove them from the inbox.
    virtual std::vector<std::vector<std::byte>> receive() = 0;
};

}  // namespace fpsz
