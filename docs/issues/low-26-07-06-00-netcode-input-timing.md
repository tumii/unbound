# Sub-tick fire offsets and late-input client lead

Area: netcode
Where: fire input wire layout; client input lead

Sub-tick fire offsets and late-input client lead. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Sub-tick fire offsets for hit registration: Carry a sub-tick time offset inside the fire input (wire-layout change); do when hit-reg matters competitively. It also closes the residue where several click cycles inside one tick collapse to one.
- [x] (b) Decision: the client does not raise its lead on reported late input. The round-trip floor follows every delay the pings see, and `LeadShedder` (`client/lead_shedding.hpp`) gives no lead back while a report is below 2 ticks. Not covered: an uplink that stalls at least once a second for longer than the spare ticks. Reopen when the server log shows `coast` of 10 or more (1 % of a 10 s window) in several `[serve] input agent=` lines in a row for a player whose ping is steady. Code that raises the lead, without tests of its own, is kept for that case on the remote branch `nr-2c-input-lead-raise`.
