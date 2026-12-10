# Before you report a problem

Most problems have a quick fix below. If yours does not, open an
[issue](../../../issues) and attach the two logs: with them we can see
what happened instead of guessing.

## The two logs

- **On the computer:** `bridge.log` in `windows\logs` or `mac/logs`. The
  **Log** button in the app's window opens it. `xerabora.log` and
  `usbhostfs.log` sit next to it.
- **On the PSP:** `ms0:/SEPLUGINS/pspforxerabora/log.txt`. Connect the PSP
  over USB to copy it.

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
The PSP needs its USB driver, once: see *Windows* in the
[setup](../README.md#windows). Zadig lists the PSP only while a game runs
with the plugin on, and only with **Options → List All Devices** ticked.
If WinUSB does not work for you, try **libusbK** in Zadig the same way.

**"xerabora.exe was not found".**
Put `xerabora.exe` from the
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
Put `xerabora-macos` from the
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

**"Recording" never appears offline.**
A game records offline only after you have played it once plugged in: that
session saves the game's watch list on the memory stick. Play it plugged
in for a minute, then try again.

**No banner when I earn an achievement offline.**
The PSP needs the game's achievement set first: play the game once plugged
in with the xeRAbora client 2.5.0 or newer, until the log says *Offline
cards: the PSP saved the set*. The *Recording* banner then says "Cards show
now". Older clients cannot hand the set out; offline play still works,
the achievements just show after the sync.

**An achievement you earned offline did not unlock.**
Recordings are sent when the PSP next connects, before the live game
starts. Check `bridge.log` for the lines that start with 📼. If the client
changed the set in the meantime, the bridge puts the recording in
`host0/recordings/mismatch/` (next to the app) instead of guessing.

**I used the old PSP Achievements System.**
Remove the lines with `PSPAchievementsNG.prx` or `PspAchievements.prx` from
`PLUGINS.TXT`. Two achievement plugins at once fight over the game.
