# Route viewer: a late rollout answer can replace a newer one

Area: config
Where: `src/unbound/serve/config_page/config_page.html` (`rolloutRoute`)

`rolloutRoute` drops an answer only when the map filter changed while the request was in flight. Pressing rollout on route A and then on route B of the same map before A's answer arrives can show A after B, although only the last requested rollout should be shown. Cosmetic: the info line names the route actually shown.

Done when the answer is also dropped when another rollout was requested after it (file or request counter), and P-CFG-49 shows the last requested route.
