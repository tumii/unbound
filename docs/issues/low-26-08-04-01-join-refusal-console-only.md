# Join refusal (server full) is console-only

Area: hud/ui
Where: k_join_refused (client net thread), server browser

`k_join_refused` (server full) is printed by the client's net thread and ends the connect attempt; no UI surface tells the player and the server browser cannot grey out a full server. Add a connect-failure screen / Play-tab message.
