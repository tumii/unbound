# The recorded stats cut a top speed beyond int32 instead of refusing it

Area: net
Where: `src/unbound/net/messages.cpp`, `decodeStats`

`decodeStats` reads `top_speed_mm_s` as 64 bits and cuts it to int32, while `decodeStatsBatch` refuses a value outside int32. Our own encoder never writes such a value, so only a damaged or forged recording shows a wrong top speed. The header of `decodeStats` does not name the difference.
Done when both decoders treat the value alike and the header says how.
