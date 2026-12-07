# matchBannerFor's Doxygen does not say the feed kinds raise no banner

Area: render
Where: `src/unbound/render/visuals.hpp` (`matchBannerFor` brief)

The brief describes `k_none` only as "not this viewer's business (someone else's promotion or elimination)". The feed kinds (`k_flag_dropped`, `k_player_left`, `k_team_joined`, `k_flag_denial`) always return `k_none` through a case group in the switch, and tests pin that, but the header does not promise it.
Done when the Doxygen lists the kinds that always give `k_none`.
