unbound -- portable Linux build
===============================

1. Start
   Unpack the archive somewhere you can write to (not /opt):
       tar -xzf unbound-linux-x64.tar.gz
   then run ./unbound from a terminal in the unbound folder. A browser
   tab opens with the configure / play / host / connect front door. If
   none opens (no xdg-open), copy the address from the terminal line
   "[config] launcher at http://127.0.0.1:..." into your browser.

2. Requirements
   - x86-64 with glibc 2.43 or newer (Ubuntu 26.04, Fedora 44, current
     Arch/Manjaro or newer).
   - A Vulkan driver (Mesa or NVIDIA). Without Vulkan there is no game.
   - The window uses Wayland or X11, whichever the desktop offers. On
     GNOME install libdecor (libdecor-0-0 on Debian/Ubuntu) if the
     window has no title bar.
   - Sound uses PipeWire, PulseAudio or ALSA. To force one, start with
     SDL_VIDEO_DRIVER=x11 ./unbound or SDL_AUDIO_DRIVER=alsa ./unbound.

3. Firewall
   Hosting needs UDP 7777 open, for example:
       ufw allow 7777/udp
   or
       firewall-cmd --add-port=7777/udp

4. Joining a game
   You need the host's public IPv4 address and port (the default
   port is 7777).

5. Hosting a game
   The terminal prints whether your router's port was opened
   automatically (UPnP) and the address to share with friends.
   If it was not, forward UDP 7777 on your router by hand. You
   cannot test your own public address from inside your own network
   -- ask a friend to try connecting.

6. Playing together
   Everyone needs the build from the same commit, tarball or Windows
   zip -- there is no version check yet, so a mismatched build may
   behave unpredictably.

7. Settings and uninstalling
   Settings are saved in the configs/ folder inside this unpacked
   folder, so the whole thing is portable. To uninstall, just delete
   the folder.

Classic maps (Tribes 1, 2 and Ascend ports) are separate downloads,
unbound-classic-t1.zip, -t2.zip, -ta.zip. Unzip one into this folder; its
maps then appear in the map list.

Map editor. The map icon in the browser page opens it. You can start a new
map right away. To edit the shipped maps, get their sources: they are
separate downloads, unbound-maps-raw-ubd.zip (the maps in this package) and
-t1.zip, -t2.zip, -ta.zip (the classic maps). Unzip one into this folder.
"Save" writes the source in maps/<name>_source, "Bake" turns it into the map
the game loads. Baking replaces that map in this folder.

Classic voices (optional). The game ships a generated stand-in voice per
faction. If you have Tribes 2 installed (free from tribesnext.com), you can
use its original voice lines locally: with Python 3 installed, run
  python3 tools/import_t2_voices.py "<your Tribes 2 folder>/GameData/base"
then set voice_pack_deep, voice_pack_core or voice_pack_merc = t2_male1 in the
sound settings (one faction or all three) and restart. Other voice sets: add
--set Fem1 (see --list-sets). The converted files stay on your machine; do
not share them.

Licences. LICENSE.md is the game's licence. THIRD-PARTY-NOTICES.txt names
the libraries and other works in this package and their terms.
