unbound -- portable Windows build
==================================

1. Start
   Unzip this folder anywhere you can write to (not "Program Files"),
   then double-click unbound.exe. A browser tab opens with the
   configure / play / host / connect front door. The black console
   window that opens alongside it is normal -- that is where network
   messages are printed. Closing it quits the game.

2. Windows SmartScreen
   This build is not signed, so Windows may warn you before it runs.
   Choose "More info", then "Run anyway". Tip: right-click the zip
   file itself, open Properties, and click "Unblock" BEFORE you
   extract it -- this avoids the warning for every file inside.

3. Firewall prompt
   The first time you host or join, Windows may ask to allow unbound
   through the firewall. Tick both "Private" and "Public" networks
   and click Allow. Denying this silently breaks hosting -- nobody
   will be able to reach you.

4. Joining a game
   You need the host's public IPv4 address and port (the default
   port is 7777).

5. Hosting a game
   The console prints whether your router's port was opened
   automatically (UPnP) and the address to share with friends.
   If it was not, forward UDP 7777 on your router by hand. You
   cannot test your own public address from inside your own network
   -- ask a friend to try connecting.

6. Playing together
   Everyone needs to run the same zip -- there is no version check
   yet, so a mismatched build may behave unpredictably.

7. Settings and uninstalling
   Settings are saved in the configs\ folder inside this unzipped
   folder, so the whole thing is portable (move it, copy it to a USB
   stick). To uninstall, just delete the folder.

Classic maps (Tribes 1, 2 and Ascend ports) are separate downloads,
unbound-classic-t1.zip, -t2.zip, -ta.zip. Unzip one into this folder; its
maps then appear in the map list.

Map editor. The map icon in the browser page opens it. You can start a new
map right away. To edit the shipped maps, get their sources: they are
separate downloads, unbound-maps-raw-ubd.zip (the maps in this package) and
-t1.zip, -t2.zip, -ta.zip (the classic maps). Unzip one into this folder.
"Save" writes the source in maps\<name>_source, "Bake" turns it into the map
the game loads. Baking replaces that map in this folder.

Classic voices (optional). The game ships a generated stand-in voice per
faction. If you have Tribes 2 installed (free from tribesnext.com), you can
use its original voice lines locally: with Python 3 installed, run
  py tools\import_t2_voices.py "<your Tribes 2 folder>\GameData\base"
then set voice_pack_deep, voice_pack_core or voice_pack_merc = t2_male1 in the
sound settings (one faction or all three) and restart. Other voice sets: add
--set Fem1 (see --list-sets). The converted files stay on your machine; do
not share them.

Licences. LICENSE.md is the game's licence. THIRD-PARTY-NOTICES.txt names
the libraries and other works in this package and their terms.
