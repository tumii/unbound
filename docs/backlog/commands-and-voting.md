 * host tab should give dropdown for maps
    * maps should get tagged as internal_testing_only -> these are not reachable via the dropdown or the /map command, only via server config or the secret /dev_test_map command that is not documented => do we have a documentation for the user-facing server commands anyway? if not, let's add it.
  * add /mode command to switch game mode (restarts map)
  * add logic to keep warmup mode until READY
    - everyone can click READY in M panel or type /ready
    - /force ready forces all to state ready
  * all current hard flags shall be under /force (e.g., /force map, /force mode,...)
  * new /vote <map> <mode> shall lead to a VOTE prompt (only one vote at once)
    - during vote, everyone can do /y /n (or /yes /no) to vote 
  * also /vote <playernamesubstring> <kick/spec/core/deep/merc> to kick a player or force him to go to spec/core/deep/merc team
  * /force <platernamesubstring> <kick/spec/core/deep/merc> is the force variant
  * in general, allow / and \ slashes or ! for all commands as prefix