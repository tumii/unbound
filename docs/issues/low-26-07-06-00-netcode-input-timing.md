# Sub-tick fire offsets and late-input client lead

Area: netcode
Where: fire input wire layout; client input lead

Sub-tick fire offsets and late-input client lead. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Sub-tick fire offsets for hit registration: Carry a sub-tick time offset inside the fire input (wire-layout change); do when hit-reg matters competitively. It also closes the residue where several click cycles inside one tick collapse to one.
- [ ] (b) Steer the client lead by the server's late-input counter: Steer the client lead by the server's late-input counter in addition to the measured RTT.
