#pragma once

#include <cstddef>
#include <vector>

#include "src/fpsz/physics/world_state.hpp"

namespace fpsz {

// Versioned, little-endian, endian-explicit binary encoding of the
// authoritative sim state: WorldState is the snapshot channel, WorldInput the
// input channel. Deterministic (fixed field order, fixed widths) so the same
// value always yields the same bytes and decodes identically -- the foundation
// the netcode's snapshot + input transport is built on.
//
// Only *authoritative* state is encoded. PlayerState::debug is render-side and
// recomputed by step(), so it is intentionally omitted; a decoded WorldState
// carries default (zeroed) debug info.
//
// Netcode identity: ids are encoded as-is. The local-ego (0) <-> server-
// assigned-id remap is a caller concern at this boundary, not baked in here.
std::vector<std::byte> serializeWorldState(WorldState const& state);
std::vector<std::byte> serializeWorldInput(WorldInput const& input);

// A single agent's input -- the per-connection input channel message (the
// server maps the connection to an agent id, so the id isn't on the wire).
std::vector<std::byte> serializePlayerInput(PlayerInputState const& input);

// A batch of one client's recent inputs (ordered, oldest first) -- the
// redundant input stream: sending the last N each packet lets the server
// reconstruct every input despite loss, so single-tick events (a disc click's
// fire edge) aren't dropped the way a latest-wins single input is.
std::vector<std::byte> serializePlayerInputs(std::vector<PlayerInputState> const& inputs);

// The session's movement constraint -- the server's clamp announcement (its
// own message on the wire, never part of a snapshot; a snapshot deliberately
// omits it, see WorldState::constraint). Present plane => clamped to it;
// absent => unclamped / free heading.
std::vector<std::byte> serializeMovementConstraint(MovementConstraint const& constraint);
MovementConstraint deserializeMovementConstraint(std::vector<std::byte> const& bytes);

// Decode. Throws std::runtime_error on a bad magic/version or a truncated
// buffer (any read past the end).
WorldState deserializeWorldState(std::vector<std::byte> const& bytes);
WorldInput deserializeWorldInput(std::vector<std::byte> const& bytes);
PlayerInputState deserializePlayerInput(std::vector<std::byte> const& bytes);
std::vector<PlayerInputState> deserializePlayerInputs(std::vector<std::byte> const& bytes);

}  // namespace fpsz
