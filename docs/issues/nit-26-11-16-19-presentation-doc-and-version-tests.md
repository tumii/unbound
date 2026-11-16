# Presentation header says "never in a network snapshot"; the version tests duplicate the literal

Area: state, sync, tests
Where: `unbound/state/agent_presentation.hpp` (file comment, `AgentPresentation` brief), `src/unbound/sync/hand_slot_codec_test.cc` (`TheFormatVersionNamesTheHandSlotLayout`), `src/unbound/sync/slot_path_codec_test.cc`, `src/unbound/animation/slot_path_progress_test.cc`

(a) The file comment and the `AgentPresentation` brief say the presentation is never part of a network snapshot. In fact the `k_presentation` section carries it, `slot_paths` included. (b) Two tests assert the same `k_snapshot_format_version` literal, so both break on every bump; the test named after the hand-slot layout now names the slot-path one. (c) `slot_path_progress_test.cc` scans to a fixed 500 ms rather than to the longest switch duration, so a duration tuned above 500 ms would leave the end of that path untested without any failure.
