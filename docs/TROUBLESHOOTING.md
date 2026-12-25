# Before you report a problem

Most problems have a quick fix below. If yours does not, open an
[issue](../../../issues) and attach the two logs: with them we can see
what happened instead of guessing.

## The two logs

- **On the computer:** `bridge.log` in `windows\logs` or `mac/logs`. The
  **Log** button in the app's window opens it. `xerabora.log` and
  `usbhostfs.log` sit next to it.
- **On the PSP:** `ms0:/SEPLUGINS/pspforxerabora/log.txt`. Connect the PSP
  over USB to copy it. On a PSP Go it is in `ef0:` (internal storage).

Please also say which PSP and custom firmware you have, the game and its
serial (for example ULUS10285), and the version of PSP for xeRAbora and of
the xeRAbora client.

## A clean start

Many odd states go away with a clean start of both sides:

1. Press **Stop** in the app's window.
2. On the PSP, quit the game with HOME → Exit.
3. Start the app again, then start the game.

## Common problems: Windows

**Windows says it protected your PC.**
The app is new and not code-signed, so SmartScreen does not know it yet.
Press **More info → Run anyway**.

**The app runs but the PSP is never found.**
Since 1.2.1 Windows installs the PSP's driver (WinUSB) by itself the first
time a game runs with the plugin and the cable is in. In Device Manager
the PSP then shows up as **PSP Type B** under *Universal Serial Bus
devices*. If it shows up with a yellow sign under *Other devices*
instead, install the driver by hand once with [Zadig](https://zadig.akeo.ie):
start a game, turn on **Options → List All Devices**, pick **PSP Type B**,
choose **WinUSB** and press **Install Driver**. A driver installed earlier
with Zadig keeps working.

**"xerabora.exe was not found".**
Put `xerabora.exe` (2.5.0) from the
[xeRAbora releases](https://github.com/hacan359/xerabora/releases) next to
`PSP for xeRAbora.exe` (or into Downloads) and start the app again.

**"The USB link stopped".**
Read `windows\logs\usbhostfs.log`. Another program may hold the PSP
(for example a second copy of this app, or PSPLINK); close it and start
the app again.

## Common problems: Mac and both

**The app says it must be in the `mac` folder.**
macOS ran the downloaded app from a hidden quarantine copy. The app removes
the quarantine mark from its folder by itself; close the message and start
it again. If it still complains, open Terminal, type `xattr -cr ` (with the
space), drag the `mac` folder into the window and press Enter.

**"Could not prepare the USB link" on the first start.**
The first start builds the USB part and needs Apple's Command Line Tools.
If macOS offers to install them, accept, wait for the install, and start
the app again. The details are in `mac/logs/setup.log`.

**The xeRAbora client is not found (Mac).**
Put `xerabora-macos` (2.5.0) from the
[xeRAbora releases](https://github.com/hacan359/xerabora/releases) into the
`mac` folder (or into Downloads) and start the app again.

**The game is not found on RetroAchievements.**
RetroAchievements supports specific versions of each game. Open the game's
page on retroachievements.org and compare the supported versions with
yours: region and serial matter.

**No banner on the PSP.**
Press **Test notification** in the app's window while a game runs. If the
test banner shows, the link works: the game simply has not unlocked
anything yet. If it does not show, check that the line in
`ms0:/SEPLUGINS/PLUGINS.TXT` reads exactly
`game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on`
and that the PSP was restarted after you added it.

**After plugging in, the client loads a different game first.**
That is the sync of your offline play: the client loads the game you played
unplugged, replays the recording, then loads the game you are playing now.
It happens once per recording. If the PSP is plugged in more than five
seconds after the game starts, the PSP has already started recording that
game, and the short recording is synced first; plug in before you start
the game to avoid it.

**The banner blinks for a moment in some scenes.**
The plugin draws the banner into each frame the game shows. Some games swap
frames in certain scenes (videos, menus) in a way the plugin cannot see in
advance, and the banner is put back a moment later. After each banner,
`log.txt` gets a line starting with `card:`; send it with your report.

**I do not want the chime.**
Put an empty file named `nosound.txt` in
`ms0:/SEPLUGINS/pspforxerabora/` and restart the game.

**"Recording" never appears offline.**
A game records offline only after you have played it once plugged in: that
session saves the game's watch list on the memory stick. Play it plugged
in for a minute, then try again.

**No banner when I earn an achievement offline.**
The PSP needs the game's achievement set first: play the game once plugged
in, until the log says *Offline
cards: the PSP saved the set*. With a very big set the banners start a few
seconds into the game. If the game leaves too little memory, or the set is
too big for it, the PSP says "No banners". Older clients cannot hand the set out; offline play still works,
the achievements just show after the sync.

**An achievement you earned offline did not unlock.**
Recordings are sent when the PSP next connects, before the live game
starts. Check `bridge.log` for the lines that start with 📼. If the client
changed the set in the meantime, the bridge puts the recording in
`host0/recordings/mismatch/` (next to the app) instead of guessing.

**I used the old PSP Achievements System.**
Remove the lines with `PSPAchievementsNG.prx` or `PspAchievements.prx` from
`PLUGINS.TXT`. Two achievement plugins at once fight over the game.

## Some achievements of a game never unlock

- **ARK's extra memory option is on.** With it, a game can put its data
  above the PSP's normal 32 MB, where neither the plugin nor
  RetroAchievements can read it. The bridge log then says *Pointer chains
  lead where the plugin reads zeros ... (past the end of memory)*. Turn the
  option off for that game.

## The banner blinks

In most games the banner is drawn into each frame and stays steady. A few
games redraw one screen buffer all the time instead of flipping between
two. PS1 games are like that, and GTA: Vice City Stories too. For PS1
games there is an experimental fix: an empty `copy.txt` in
`ms0:/SEPLUGINS/pspforxerabora/` makes the plugin show its own copy of the
screen while the banner is up, so it stays steady, but in 1.2.1 it can
still freeze some games (Spyro 2 after a few banners), so it is off by
default. Among PSP games, GTA:
Vice City Stories is like that and leaves no memory for such a copy, so
the banner blinks there. The achievement still unlocks normally.

To send the developer details about how a game draws, put an empty
`diag.txt` into `ms0:/SEPLUGINS/pspforxerabora/`: the log then gets
`diag:` lines 20 seconds after the game starts (a few dots flash on the
screen for half a second while it measures).

## Achievements in the XMB

This part (`xmb.prx`) starts together with the XMB. It writes only to the
memory stick, never to the PSP's internal memory, so taking it away always
brings the old XMB back.

- **The PSP hangs at startup.** Turn it off and on again: after a failed start
  the plugin leaves its trophy icon out, and after three it stays off once. Or
  hold **START** while the PSP turns on: ARK then loads no plugins. To remove
  it, press Install on PSP again and answer No, or delete the line with
  `xmb.prx` from `SEPLUGINS/PLUGINS.TXT` (a card reader works too).
- **There is no Achievements item.** It needs ARK. Check that the `vsh` line in
  `PLUGINS.TXT` stands on a line of its own, then turn the PSP fully off (hold
  the power switch) and on. In some regions ARK's items are in the Extras column.
- **The list is empty, or a game is missing.** Start that game once with the
  plugin and the cable.
- **Some achievements show a trophy instead of their picture.** Start the game
  once with the cable and the app from 1.3 or newer.
- **Other icons look wrong, or USB mode does not work.** Delete `cup.rco` in
  `SEPLUGINS/pspforxerabora/` and make an empty file named `cup.bad` there, then
  restart the PSP. The item stays, with another icon. Please tell us about it.
- **The screen hangs.** Wait 20 seconds: it closes by itself.
- **PSP Go without a memory stick:** add the line by hand with `ef0:`. The item
  has another icon there. Not tested yet.

When you report a problem, attach `SEPLUGINS/pspforxerabora/xmb.log` and say
which PSP and firmware you have (press SELECT in the XMB to see it).
