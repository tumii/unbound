# Live profile publishing: first paused publish, profiler cost inside scopes

Area: app, profiling
Where: `session/local_session.cpp` `runPhysicsThread` paused branch (`paused_published_profile`), `app/main.cpp` and the session mains (`LiveProfilePublisher::refresh` inside `main.scene` / `session.publish`)

- [ ] (a) The first paused iteration of a pause republishes the view once even when `refresh` returns the pointer the last unpaused tick already published (`paused_published_profile` starts null), while `session/local_session.hpp` says the view is republished only for a newly taken live profile.
- [ ] (b) `refresh` copies and sorts 2 s of frames every 500 ms inside `main.scene` and `session.publish`, so those scopes' max/p99 carry the profiler's own periodic cost. Either time it in its own scope or note it in the scope list.
