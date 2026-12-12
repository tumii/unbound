# Host joiner stream never leaves its initial timeout without snapshot acks

Severity: low. Area: network (reliable stream, host).

The host takes a joiner's round-trip sample only from the joiner's `k_snapshot_ack` (`hostJoinerStreamConfig`: initial timeout 5 ticks). A joiner that never acks snapshots keeps the timeout at 5 forever: every seq is resent before its ack on a round trip above 5 ticks, Karn's rule then takes no sample from the stream, and each retiring ack resets the backoff. Its reliable traffic is doubled. No production client behaves like that (the session and the stress client ack every snapshot).
