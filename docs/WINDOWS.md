# PSP for xeRAbora on Windows, step by step

This page walks through the first setup on Windows from zero. It takes
about five minutes; after that, playing is one double-click.

You need: a PSP with custom firmware, its USB cable, a Windows 10 or 11
PC and a [RetroAchievements](https://retroachievements.org) account.

## 1. Download

1. From the [latest release](../../../releases/latest), download
   **`PSP-for-xeRAbora-<version>-Windows.zip`**. It already holds
   **`xerabora.exe`** 2.5.0, the xeRAbora client for Windows by hacan359.
2. Unzip it somewhere you will find it again, for example in
   `Documents`.

A newer `xerabora.exe` from the
[xeRAbora releases](https://github.com/hacan359/xerabora/releases) (2.5.0) can
simply replace the one in the `windows` folder.

The `windows` folder now holds `PSP for xeRAbora.exe`,
`usbhostfs_pc.exe`, `cygwin1.dll`, `app.ico` and `xerabora.exe`. Keep them
together.

## 2. Sign in to the xeRAbora client

1. Double-click `xerabora.exe`. Windows may ask whether to allow it
   through the firewall: you can allow it. The PSP talks to it inside your
   PC, so it works either way.
2. Its page opens in the browser (or open http://127.0.0.1:18280). On
   the **SETTINGS** page, sign in with your RetroAchievements login.
3. Close the client window. From now on, PSP for xeRAbora starts it for
   you.

## 3. Install the plugin on the PSP

1. Double-click **`PSP for xeRAbora.exe`** in the `windows` folder. If
   Windows says it protected your PC, press **More info → Run anyway**
   (the app is new and not code-signed).
2. Connect the PSP with the cable and open **Settings → USB Connection**
   on the PSP. Its memory stick shows up in Windows as a drive.
3. In the app, press **Install on PSP**. Your PSP is in the list (its
   drive letter and size): pick it and press **Install**. The app copies
   the plugin to `SEPLUGINS\pspforxerabora\` and adds its lines to
   `SEPLUGINS\PLUGINS.TXT` (a backup `PLUGINS.TXT.bak` is kept, and lines
   of the old plugin are removed).
4. When it says *Installed*, eject the PSP in Windows (the USB icon by
   the clock), leave USB mode on the PSP and restart the PSP.

## 4. The PSP's USB driver

Nothing to do. The first time a game runs with the plugin and the cable
is in, Windows sets up its own WinUSB driver for the PSP by itself
("Setting up a device"), which takes a few seconds. If the app never finds
the PSP, see [Troubleshooting](TROUBLESHOOTING.md).

## 5. Play

1. Double-click **`PSP for xeRAbora.exe`** (if it is not running yet).
2. Connect the PSP and start a game. The first time, wait a few seconds
   while Windows sets up the PSP's driver.
3. When the game is found, the window says so. **Test notification**
   shows a banner on the PSP, so you can see that everything works.
4. Play. Each achievement shows on the PSP and on your RetroAchievements
   profile.
5. When you are done, press **Stop** or close the window.

## Offline play

Play a game once with the cable, and you can then play it anywhere. The
PSP records while unplugged and shows *Recording for RetroAchievements*.
The next time you connect it and start a game, the recordings go to the
PC and the achievements unlock. Details in the
[README](../README.md#playing-offline).

## If something goes wrong

See [Before you report a problem](TROUBLESHOOTING.md). The logs are in
the `logs` folder next to `PSP for xeRAbora.exe`; the **Log** button
opens the main one.
