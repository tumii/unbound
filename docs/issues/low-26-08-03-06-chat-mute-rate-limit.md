# Chat rate limit and mute/backlog

Area: server/modes
Where: chat send path (server authority + client UI); chat, GameHost joiner Hello

Chat rate limit and mute/backlog. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Chat rate limit with escalating cooldown: Sender-side, doubling on repeat: after a line is sent the sender is silent for a cooldown C (starting at 1 s); once C expires a window of the same length opens; sending again inside the window doubles C (2 s silence, then a 2 s window, ...); letting the window pass resets C to 1 s. Enforce on the server as the authority (a sender-side-only limit is bypassable), with the client copy as UI affordance that greys the input and shows the remaining cooldown. Put the cooldown state machine in a pure, unit-testable function.
- [ ] (b) Chat has no mute; early joiner gets only the all-scope backlog: There is no chat mute, and a joiner that Hellos before it has an id receives the all-scope backlog only (its team is unknown at that moment).
