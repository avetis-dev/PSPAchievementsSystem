<p align="center">
  <img src="docs/banner.png" alt="PSP for xeRAbora" width="720">
</p>

<p align="center">
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/releases"><img src="https://img.shields.io/github/v/release/avetis-dev/PSPAchievementsSystem?label=release" alt="Latest release"></a>
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml"><img src="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <img src="https://img.shields.io/badge/runs%20on-PSP%20%C2%B7%20Windows%20%C2%B7%20macOS-555" alt="Runs on PSP, Windows and macOS">
  <img src="https://img.shields.io/badge/mode-softcore-4c8f2f" alt="Softcore">
  <a href="https://github.com/hacan359/xerabora"><img src="https://img.shields.io/badge/built%20on-xeRAbora-8a2be2" alt="Built on xeRAbora"></a>
</p>

> **Something does not work?** Read [Before you report a problem](docs/TROUBLESHOOTING.md)
> first: the two logs that make a report useful, and the fixes for the
> common problems.

# PSP for xeRAbora

**RetroAchievements on a real PSP.** You play on the console and earn
achievements on your RetroAchievements profile. A gold banner slides in
on the PSP screen at each unlock. No emulator.

No signal on the metro? Play anyway: the PSP records your run, and the
achievements unlock the next time you plug it into your computer.

<p align="center">
  <img src="docs/unlock.png" alt="The unlock banner on the PSP screen" width="640">
  <br><sub>The unlock banner, drawn by the plugin over the game (example text).</sub>
</p>

> [!IMPORTANT]
> **Half of this is [xeRAbora](https://github.com/hacan359/xerabora) by
> hacan359.** xeRAbora brings RetroAchievements to a real PlayStation 2;
> its client talks to RetroAchievements, loads the achievement sets and
> decides every unlock. PSP for xeRAbora teaches a PSP to speak the
> xeRAbora protocol, so that same client works for PSP games too.
> Please support the original project.

## Coming from PSP Achievements System?

This repository used to hold **PSP Achievements System / PSPAchievementsNG**.
That plugin is retired: it could not use real RetroAchievements sets.
PSP for xeRAbora replaces it and earns real achievements on your profile.

Before you install, open `ms0:/SEPLUGINS/PLUGINS.TXT` and **delete** any
line with `PSPAchievementsNG.prx` or `PspAchievements.prx`. Two achievement
plugins at once will fight over the game.

## What you get

- Real RetroAchievements in PSP games, on your own profile.
- A banner on the PSP at each unlock, with the badge, title and points,
  and a short chime.
- **Offline play:** the PSP records while unplugged, shows the unlock
  banner right away, and the achievements reach your profile when you plug
  it back in.
- The game's Rich Presence on your profile while you play.
- One app on Windows or the Mac: double-click to start, one button to stop.
  On Windows the xeRAbora client comes in the same zip.
- 59–60 fps in the games tested so far; the plugin reads only the
  memory the achievement set needs.

**Softcore only.** Hardcore needs approval from RetroAchievements and is
not part of this release.

## What you need

- A PSP with custom firmware (tested: PSP-3000 with ARK-5).
- Your games as `.iso`, `.cso` or the original UMD.
- A USB cable for the PSP.
- A Windows PC (tested: Windows 10), a Mac (tested: Intel MacBook Pro
  with macOS Tahoe) or a Linux PC (new in 1.2.0).
- The **xeRAbora client 2.5.0**, the version this release is tested with
  (older ones do not work): on Windows, `xerabora.exe` 2.5.0 is already in the zip.
  On the Mac or Linux, get the client for your system from the
  [xeRAbora releases](https://github.com/hacan359/xerabora/releases).
- A [RetroAchievements](https://retroachievements.org) account.

## Setup

About ten minutes, once. Each step has a check, so you know it worked
before you go on. New to this on Windows?
[docs/WINDOWS.md](docs/WINDOWS.md) walks through every click.

### 1. Download

From the [latest release](../../releases/latest), download the zip for
your computer and unzip it somewhere you will find it again (for example
in Documents):

| Your computer | File | What is inside |
|---|---|---|
| Windows | `PSP-for-xeRAbora-<version>-Windows.zip` | `SEPLUGINS` folder, `windows` folder with the app **and the xeRAbora client** (`xerabora.exe`) |
| Mac | `PSP-for-xeRAbora-<version>-Mac.zip` | `SEPLUGINS` folder, `mac` folder with the app |
| Linux | `PSP-for-xeRAbora-<version>-Linux.zip` | `SEPLUGINS` folder, `linux` folder with the start script |

On the Mac, also download `xerabora-macos` from the
[xeRAbora releases](https://github.com/hacan359/xerabora/releases)
(version **2.5.0**, the one this release is tested with) and put it into the
`mac` folder. On Linux, download `xerabora-linux-x86_64` (or
`xerabora-linux-aarch64` on ARM) from the same page and put it into the
`linux` folder.

### 2. Put the plugin on the PSP

**The easy way (new in 1.2.1):** do step 3 first, start the app, put the
PSP in USB mode (**Settings → USB Connection**) and press **Install on
PSP** (on Linux: `bash linux/psp-for-xerabora.sh install`). It copies the
plugin to the right folder and adds the lines to `PLUGINS.TXT` for you
(a backup of the file is kept). Then eject the PSP safely, leave USB mode
and restart the PSP.

**By hand:**

1. Connect the PSP with the USB cable and open **Settings → USB
   Connection** on the PSP. The memory stick shows up on the computer.
2. Copy the **`SEPLUGINS`** folder from the zip to the **root** of the
   memory stick, next to the `PSP` folder (not inside it). If there is a
   `SEPLUGINS` folder there already, merge them.
3. Open `SEPLUGINS/PLUGINS.TXT` in the root of the memory stick in a text
   editor (create it if it is not there) and add this line:
   ```
   game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
   (`ms0:/` is the root of the memory stick.) If an older version of this
   guide made you put the plugin in `PSP/SEPLUGINS/`, move the
   `pspforxerabora` folder to `SEPLUGINS/` in the root.
   Delete any line with `PSPAchievementsNG.prx` or `PspAchievements.prx`
   from the old plugin.

   For **PS1 games** (played as `EBOOT.PBP` in `PSP/GAME`), add a second line:
   ```
   pops, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
4. Leave USB mode and restart the PSP.

**Check:** `SEPLUGINS/pspforxerabora/` in the root of the memory stick
(that is `ms0:/SEPLUGINS/pspforxerabora/`) holds `pspforxerabora.prx`
and `usbhostfs.prx`. After you start a game once, a `log.txt` appears
next to them.

### 3. Sign in to the xeRAbora client

1. Start the client: `xerabora.exe` in the `windows` folder, or
   `xerabora-macos` in the `mac` folder. Its page opens in the browser
   (or open http://127.0.0.1:18280).
2. On its **SETTINGS** page, sign in with your
   [RetroAchievements](https://retroachievements.org) login.
3. Close the client. From now on the app starts it for you.

**Check:** the client's page shows your RetroAchievements name.

### 4. Set up the computer

**Windows:** nothing to install (new in 1.2.1). The first time a game
runs with the plugin and the cable is in, Windows sets up its own WinUSB
driver for the PSP by itself ("Setting up a device"), which takes a few
seconds. No Zadig.

**Mac:** nothing to install by hand. The first start of the app takes a
minute or two while it builds the USB link. If macOS offers to install
the Command Line Tools, accept, then start the app again.

**Linux:** you need `python3`, a C compiler and `make` (and, if you have
it, your distribution's libusb-1.0 development package; otherwise a
bundled copy is built). The first start of `linux/psp-for-xerabora.sh`
builds the USB link and asks to install a udev rule with `sudo`, so the
PSP works without root. Say yes, then unplug and plug in the PSP.

### 5. Play

1. Start the app: **`PSP for xeRAbora.exe`** in the `windows` folder,
   **`PSP for xeRAbora`** in the `mac` folder, or on Linux, in a terminal:
   `bash linux/psp-for-xerabora.sh` (the log shows there; Ctrl+C stops it). The first time, Windows may
   say it protected your PC: press **More info → Run anyway** (the app is
   new and not code-signed).
2. Plug in the PSP and start a game. The app finds the game, loads its
   achievements and tells you *achievements are on*.

**Check:** press **Test notification** in the app's window (on Linux:
`touch linux/logs/.test`). A test
banner with a chime shows on the PSP. Achievements now unlock on your
profile and on the PSP screen. **Stop** turns everything off.

### Updating from an older version

1. Replace `ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx` with the
   new one and restart the PSP. Keep the rest of that folder: it holds
   your offline recordings and saved sets.
2. Replace the `windows` or `mac` folder with the new one. Your xeRAbora
   sign-in is kept: the client stores it outside the folder. On the Mac,
   move your `xerabora-macos` into the new `mac` folder.

### Options

- **No chime:** put an empty file named `nosound.txt` into
  `ms0:/SEPLUGINS/pspforxerabora/`.
- **Newer xeRAbora client:** this release is tested with 2.5.0. A newer
  client may work: put it into the `windows`, `mac` or `linux` folder over
  the old one, and if something breaks, go back to 2.5.0. Each release of
  this plugin names the client version it was tested with.
- **Discord status:** while a game plays over the cable, your Discord
  status shows *Playing PSP for xeRAbora* with the game, your achievement
  count and the badge of your latest achievement (the Discord app must run
  on the same computer).
  Don't want it? Put an empty file named `no_discord.txt` into the
  `windows`, `mac` or `linux` folder.

## Playing offline

1. **Once per game, play it plugged in.** The PSP keeps that game's
   watch list on the memory stick.
2. **Unplug and play.** About five seconds after the game starts you see
   *Recording for RetroAchievements*. The
   usual unlock banner shows the moment you earn an achievement, just as
   when you play plugged in. Quit with HOME → Exit when you are done.
3. **Plug in and start any game.** The PSP sends its recordings to the
   computer first. The client loads the game you played offline, replays
   the recording about ten times faster than you played, and unlocks what
   you earned; then it loads the game you are playing now. The app tells
   you which game it is syncing.

Good to know: the banner on the go comes from the PSP itself; the real
unlock still happens at the sync, so that is the date on your profile.
For the banner, the PSP keeps the game's achievement set on the memory
stick: it gets it each time you play the game plugged in. Recordings take a few megabytes per hour of
play and are deleted from the PSP once they reach the computer.

## PS1 games

PS1 games run on the PSP's own PS1 emulator (POPS) as an `EBOOT.PBP` in
`PSP/GAME/<folder>/`. With the `pops` line in `PLUGINS.TXT` (setup step 2)
they work like PSP games: online, offline and with the unlock banner.

- The plugin waits for the game to start, so the computer sees the PSP
  about 12 seconds after the game boots. That is normal.
- RetroAchievements recognises the disc inside the `EBOOT.PBP`, so your
  copy must be a version RetroAchievements supports, like any game.
- No chime with PS1 games: the PS1 emulator does not load the sound
  driver the chime needs.
- The banner blinks in PS1 games: the PS1 emulator redraws its screen all
  the time. The achievement still unlocks normally.

## Tested games

| Game | Serial | Result | Tested by |
|---|---|---|---|
| LittleBigPlanet | UCUS98744 | Achievements and Rich Presence | avetis-dev |
| Silent Hill: Origins | ULUS10285 | Achievements, online and offline | avetis-dev |
| God of War: Chains of Olympus | UCES00842 | Achievements, including the pointer-based ones | avetis-dev |
| Grand Theft Auto: Liberty City Stories | ULES00151 | Achievements, online and offline | avetis-dev |
| Kingdom Hearts: Birth by Sleep -Final Mix- (English patch) | ULJM05775 | Achievements | igor ven |
| Grand Theft Auto: Vice City Stories (Russian fan translation, RetroAchievements patch) | ULES00502 | Achievements, online and offline; the banner blinks in this game | avetis-dev |
| Spyro 2: Ripto's Rage (PS1, Russian fan translation) | SCUS-94425 | Achievements, online and offline; the banner blinks | avetis-dev |

Tried a game that is not here? Tell us on my Discord server,
[PSP Achievement System](https://discord.gg/tntaqBRgf), and it goes on
the list.

A game works when RetroAchievements supports your exact version of it.
The bridge says so in its log right after the game starts.

## Something does not work?

See [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md). Questions and ideas
are welcome in the [issues](../../issues).

## How it works

```
PSP plugin --USB--> usbhostfs_pc --> bridge --UDP--> xeRAbora client --> RetroAchievements
```

The plugin identifies the game the way RetroAchievements does, reads the
addresses the client asks for once per frame and sends them over USB.
The bridge on the computer turns them into the xeRAbora protocol, so the
client sees a console like any other. Details:
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Credits and licenses

- **[xeRAbora](https://github.com/hacan359/xerabora)** by hacan359 — the
  client and the protocol this project is built for.
  [xeRAbora Discord](https://discord.gg/JZVNPF7cS2).
- **[RetroAchievements](https://retroachievements.org)** — the sets,
  titles and badges, loaded by the xeRAbora client. This repository
  contains no achievement data.
- PSPLINK, rcheevos, libusb and the Inter typeface: see
  [THIRD_PARTY.md](THIRD_PARTY.md).

PSP for xeRAbora is MIT-licensed ([LICENSE](LICENSE)). It is a fan
project, not affiliated with RetroAchievements or Sony.
