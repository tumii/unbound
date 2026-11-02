# Decide: thruster trunks narrow toward the root

Area: render-3d, suits
Where: `src/unbound/render/thruster_stalk.hpp` `k_thruster_root_share`, `src/unbound/render/thruster_root.hpp`

`k_thruster_root_share` is 0.75: a trunk is thinner at the body than at the nozzle, because at the planned 1.3 five trunks per side on the heavy cut each other's bands. It looks tidy and not pinched, but at close range CORE's trunks read as clubs or commas, against `docs/background/core.md` "short, thick trunks" and a kraken arm's thick base. Heavy pods 2/10 and 3/11 still overlap by 11 mm near the root at rest, under the surface by estimate.

Done when the developer accepts the share, or a layout gives trunks at least as thick at the body as at the nozzle without the rows colliding.
