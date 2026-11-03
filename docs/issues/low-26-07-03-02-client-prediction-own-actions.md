# Roll back rejected predicted placements

Area: netcode
Where: client prediction of placements

Roll back rejected predicted placements. Done when the item below is fixed.

- [ ] (b) Rejected predicted placement stays on client until next snapshot: A rejected predicted placement stays on the client until the next snapshot (`GameClient::applyVerdicts`). Roll it back on rejection.
