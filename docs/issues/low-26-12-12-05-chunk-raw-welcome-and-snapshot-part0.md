# Chunk the raw Welcome and snapshot part 0

Severity: low. Area: network (wire transport).

The reliable stream chunks payloads above `k_reliable_chunk_bytes`, but the raw Welcome and snapshot part 0 travel outside it and still rely on `UdpChannel` fragmentation above 1200 bytes, where one lost fragment loses the whole datagram. Chunking or splitting them is left out of the reliable-bundle transport.
