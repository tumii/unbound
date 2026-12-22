# A joiner's respawn may empty the information bars

Area: visibility, session
Where: `src/unbound/visibility/knowledge.cpp` (`KnowledgeTracker::startsOver`), `src/unbound/session/client_session.cpp` (a later Welcome)

Agent knowledge starts over when the world tick goes back. A Welcome carries the server's tick, which may lie before the tick the client had predicted, so a joiner may lose every information bar at each respawn, while the host keeps them. Not measured.
Done when it is measured on a joiner with latency and, if it happens, knowledge survives a respawn as round knowledge does.
