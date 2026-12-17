Bugs:
* First time joining results in external camera (even if 1st should be default) => needs to press C
* Spawn funnel bug confirmed: if you do something wrong after you died (I think clicking during the zoomout phase triggers it, but it might not be the only condition, multiple people had it) you get stuck at some camera position (on dangerous crossing it is under the map, on arx it is inside some box,...) and cannot spawn; going via M resolves it. Scrutinize the spawn funnel!
* On Spawn screen, the mouse escaped a full-screen window (leading to clicking on other desktop rather than to respawn)
* a user used an old build, should be in the server logs of arx, first third somewhere. I got a lot of "first datagram", seems to not block repeat wrong messages. User did not get a good error message, I did not get a good error message. We found it when he tried to host and the server version was not shown. (current build seems to be smart enough not to try to connect to wrong version, but I think we need protection against repeat connect requests (ddos))
* fov scaling: the promise is broken, the cm on 360 seem to scale with the default fov => that is partly correct, since in that fov, with fov-scaling enabled, you 360 depends on the fov, but it seemed bugged. double check the math. Also make sure the gui does not let you set the min/max/default values in an invalid manner (default > max etc.). Is there a way to have a slider with 3 bars? Else a good error message would already help a lot
* sound locality: if you jet to the side, the sound seems to first come from that side and then move over, user was very confused (it feels like if my jets point right, the sound should come from the right, not the other way around)
* double check vsync vs max fps setting => user with 360Hz monitor had 100 fps cap if he did not unlock it manually. (On a side note, he had roughly 340 unlocked but the F3 screen told us the graphics card is sleeping for most of the time => is this an imprecise sleep that does not take the target wakeup time but an estimate duration instead? Feels strange to not get the max fps if the pc is capable)

Balancing:
* Flag needs to be more throwable (less drag, I guess)

Tutorial:
* Overhaul amount of information
* detection of wall-run still buggy (user said he needed to wallrun again inside the blue box to be detected)
* detection of dashing seems to not always work (should be more forgiving, if they do dash at some point inside the tunnel => fine)
