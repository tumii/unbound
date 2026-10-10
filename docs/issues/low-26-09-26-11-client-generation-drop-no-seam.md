# Client generation-drop and duplicate-Welcome logic untestable

Area: netcode
Where: runClientThread; StressClient

The client-side generation drop rule and duplicate-Welcome idempotence live in `runClientThread` and private `StressClient` members with no public seam, so only the host side is tested. Add a seam and tests.
