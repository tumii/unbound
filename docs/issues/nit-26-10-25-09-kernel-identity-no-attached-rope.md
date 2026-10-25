# The kernel identity scenario never pulls on an attached rope

Area: tests/determinism
Where: src/unbound/physics/kernel_identity_test.cc scenario

Changing how the band measures its length left `k_kernel_identity_hash` unchanged, so the identity scenario never runs an attached rope; only `replay_test` covers rope pulls. Done when the scenario includes a grapple that attaches and pulls (and wraps), so a band or pivot change moves the hash.
