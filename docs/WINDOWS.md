# PSP for xeRAbora on Windows, step by step

This page walks through the first setup on Windows from zero. It takes
about fifteen minutes; after that, playing is one double-click.

You need: a PSP with custom firmware, its USB cable, a Windows 10 or 11
PC and a [RetroAchievements](https://retroachievements.org) account.

## 1. Download

1. From the [latest release](../../../releases/latest), download
   **`PSP-for-xeRAbora-<version>-Windows.zip`**. It already holds
   **`xerabora.exe`** 2.5.0, the xeRAbora client for Windows by hacan359.
2. Unzip it somewhere you will find it again, for example in
   `Documents`.

A newer `xerabora.exe` from the
[xeRAbora releases](https://github.com/hacan359/xerabora/releases) (2.5.0 or newer) can
simply replace the one in the `windows` folder.

The `windows` folder now holds `PSP for xeRAbora.exe`,
`usbhostfs_pc.exe`, `cygwin1.dll`, `app.ico` and `xerabora.exe`. Keep them
together.

## 2. Put the plugin on the PSP

1. Connect the PSP to the PC with the cable and open **Settings → USB
   Connection** on the PSP. The memory stick shows up in Windows as a
   drive.
2. Copy the **`SEPLUGINS`** folder from the zip onto that drive, into its
   root, next to the `PSP` folder (not inside it). If Windows asks to
   merge it with a `SEPLUGINS` folder that is already there, say yes. You
   now have `SEPLUGINS\pspforxerabora\` in the root of the drive, with
   `pspforxerabora.prx` and `usbhostfs.prx` in it.
3. Open `SEPLUGINS\PLUGINS.TXT` (in the root of the drive) in Notepad (create it if it is not
   there) and add this line:
   ```
   game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
   If the file has lines with `PSPAchievementsNG.prx` or
   `PspAchievements.prx` from the old plugin, delete them.
4. Save, leave USB mode on the PSP and restart it.

## 3. Sign in to the xeRAbora client

1. Double-click `xerabora.exe`. Windows may ask whether to allow it
   through the firewall: you can allow it. The PSP talks to it inside your
   PC, so it works either way.
2. Its page opens in the browser (or open http://127.0.0.1:18280). On
   the **SETTINGS** page, sign in with your RetroAchievements login.
3. Close the client window. From now on, PSP for xeRAbora starts it for
   you.

## 4. Install the PSP's USB driver (once)

Windows has no driver for the plugin's USB link, so the PSP needs one.
You install it once with Zadig, a small free tool.

1. Download Zadig from [zadig.akeo.ie](https://zadig.akeo.ie).
2. Connect the PSP with the cable and **start a game**. The plugin only
   appears on USB while a game runs.
3. Start Zadig and turn on **Options → List All Devices**.
4. In the list, pick **PSP Type B**. Take care not to pick another device
   (a keyboard or a mouse, for example).
5. Next to the green arrow, choose **WinUSB**, then press
   **Install Driver** (or **Replace Driver**). Wait for it to finish.

That is all. You do not need Zadig again on this PC.

## 5. Play

1. Double-click **`PSP for xeRAbora.exe`**. The first time, Windows may
   show a blue window saying it protected your PC: press **More info →
   Run anyway**. The app is new and not code-signed, so Windows does not
   know it yet.
2. A small window opens. Connect the PSP and start a game.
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
