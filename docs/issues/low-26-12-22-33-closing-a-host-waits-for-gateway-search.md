# Closing a host can wait 8 s for a gateway search

Area: network
Where: `src/unbound/session/host_port_mapping.hpp`, `src/unbound/net/port_mapping.hpp`

miniupnpc searches four device types one after another, each for the whole discovery timeout. With the host's 2 s and no gateway that answers, the "no gateway answered" line comes after about 8 s, and closing the host in that time waits for the call to return. A host that mapped its port and lost the gateway waits as long for the release. By reading, and by the cloud gate's test (4.0 s for the smallest timeout).
Done when closing a host does not wait for a search, or the search has one bound in total.
