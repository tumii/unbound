# Field-residual coding tests that may not exercise what they name

Area: sync
Where: `src/unbound/sync/record_delta_test.cc` (`AgentEntryCodingTest.FieldResidualsWrapAroundTheFieldWidth`, the prediction tests), `src/unbound/sync/record_delta.hpp` (`AgentEntryCoding::k_fields`)

Done when each item has a test that fails under the defect it guards against.

- [ ] (a) The wrap test checks only the round trip. Its target is one tick later at the same position with a nonzero velocity, so the position residuals are nonzero and the encoder may pick the byte body; a broken wrap in the residual image would then still pass. The target should move by the predicted travel and the test should assert the field-body cost, as the exactness test does.
- [ ] (b) Every prediction case has equal base and target velocity, so the documented weights `(k - 1)·B.vel + (k + 1)·T.vel` are never checked with B.vel ≠ T.vel; swapped or equal weights pass. A hand-built case with velocity changing linearly over k ticks closes it.
- [ ] (c) `decodeRecordDelta` promises only "throws or returns some records" for a delta decoded with the other coding; the grammar implies the first changed agent record then throws or comes back one byte short, so the result is never the target. One sentence in the header makes the "throws or differs" tests rest on the contract.
