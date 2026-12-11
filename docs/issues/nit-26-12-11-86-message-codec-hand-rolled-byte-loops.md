# The message codec hand-rolls its byte loops and truncation messages

Area: network (message encoding)
Code: `src/unbound/net/messages.cpp`

`messages.cpp` writes and reads little-endian integers with about 36 hand-rolled loops, and several decoders throw the same generic "truncated" text, so a malformed datagram names no message type in the log. Diagnostics and drift only; no wire effect.

Fix candidates: at least give every truncation the message's name; better, one `ByteWriter`/`ByteReader` pair that produces the same bytes.
