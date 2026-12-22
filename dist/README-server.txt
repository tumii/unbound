unbound -- dedicated server for Linux
=====================================

1. Start
   tar -xzf unbound-server-linux-x64.tar.gz
   ./unbound-server/unbound-server
   Run it from any working directory; it reads and writes only inside
   its own folder, which must be writable. It runs in the foreground
   and prints "[serve] '<name>' on udp/<port>"; Ctrl-C stops it. To
   keep it running, use tmux or a service of your own.

2. Requirements
   x86-64; glibc 2.43 or newer (Ubuntu 26.04, Fedora 44, current
   Arch); no GPU, display or sound. On an older distro run it in a
   container:
   docker run --rm -it --network host -v "$PWD/unbound-server:/srv/unbound-server" ubuntu:26.04 /srv/unbound-server/unbound-server

3. Network
   UDP 7777 must reach the machine (ufw allow 7777/udp,
   firewall-cmd --add-port=7777/udp, or the provider's firewall).
   --port N picks another port. At home the server asks the router to
   open the port (UPnP) and prints whether that worked.

4. Settings
   configs/default.server.cfg lists every key (map, mode, player
   limit, bots, limits). To change them, copy it to
   configs/<name>.server.cfg, edit the copy and start once with
   --config <name>; the choice is remembered in configs/active.cfg,
   and --config default goes back. Shipped presets: --config rabbit,
   --config ftdm, --config competitive.

5. Replays
   Every match is recorded into replays/. Set record_replays = false
   to stop that, and delete old files when the folder grows.

6. Playing together
   Players need the client build from the same commit; there is no
   version check.

7. Uninstall
   Delete the folder.

Classic maps (Tribes 1, 2 and Ascend ports) are separate downloads,
unbound-classic-t1.zip, -t2.zip, -ta.zip. Unzip one into this folder; its
maps then appear in the map list.

Licences. LICENSE.md is the game's licence. THIRD-PARTY-NOTICES.txt names
the libraries and other works in this package and their terms.
