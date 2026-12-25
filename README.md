<p align="center">
  <img src="docs/banner.png" alt="PSP for xeRAbora" width="720">
</p>

<p align="center">
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/releases"><img src="https://img.shields.io/github/v/release/avetis-dev/PSPAchievementsSystem?label=release" alt="Latest release"></a>
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml"><img src="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <img src="https://img.shields.io/badge/runs%20on-PSP%20%C2%B7%20Windows%20%C2%B7%20macOS%20%C2%B7%20Linux-555" alt="Runs on PSP, Windows, macOS and Linux">
  <img src="https://img.shields.io/badge/mode-softcore-4c8f2f" alt="Softcore">
  <a href="https://github.com/hacan359/xerabora"><img src="https://img.shields.io/badge/built%20on-xeRAbora-8a2be2" alt="Built on xeRAbora"></a>
</p>

<p align="center">
  <b><a href="../../releases/latest">⬇️ Download</a></b> ·
  <a href="#setup">Setup</a> ·
  <a href="#playing-offline">Offline play</a> ·
  <a href="#ps1-games">PS1 games</a> ·
  <a href="#tested-games">Tested games</a> ·
  <a href="docs/TROUBLESHOOTING.md">Help</a> ·
  <a href="https://discord.gg/tntaqBRgf">Discord</a>
</p>

# PSP for xeRAbora

**RetroAchievements on a real PSP.** You play on the console and earn
achievements on your RetroAchievements profile. A gold banner slides in
on the PSP screen at each unlock. No emulator.

<p align="center">
  <img src="docs/unlock.gif" alt="The unlock banner slides in on the PSP screen" width="640">
  <br><sub>The unlock banner, drawn by the plugin over the game (animated example).</sub>
</p>

## New: your achievements in the XMB

<p align="center">
  <img src="docs/xmb.webp" alt="Opening the achievements from the Game column of the XMB on a real PSP-3000" width="640">
  <br><sub>Filmed on a real PSP-3000. The screen opens over the XMB, with no app to start.</sub>
</p>

A new **Achievements** item in the Game column shows all your games, your
progress, and every achievement with its description and points. It works
without a cable or a computer.

<p align="center">
  <img src="docs/xmb-photo.jpg" alt="The Achievements item with a trophy icon in the Game column of the XMB" width="560">
</p>

> [!NOTE]
> **New in 1.3, for ARK firmware.** Install on PSP asks if you want it. So far it
> was tested on a PSP-3000 with ARK-5. Does it work on your PSP? Tell us on
> [Discord](https://discord.gg/tntaqBRgf). If the PSP does not start normally
> with it, see [Help](docs/TROUBLESHOOTING.md#achievements-in-the-xmb).

## At home or on the metro

<p align="center">
  <img src="docs/how-it-works.png" alt="Play plugged in, play anywhere, then plug in and sync" width="820">
</p>

1. **Play plugged in.** Achievements reach your profile the moment you earn them.
2. **Play anywhere.** No cable, no internet: the PSP records your game and still
   shows the banner.
3. **Plug in and sync.** The recording is replayed on your computer, and what you
   earned unlocks on your profile.

> [!IMPORTANT]
> **Half of this is [xeRAbora](https://github.com/hacan359/xerabora) by
> hacan359.** xeRAbora brings RetroAchievements to a real PlayStation 2;
> its client talks to RetroAchievements, loads the achievement sets and
> decides every unlock. PSP for xeRAbora teaches a PSP to speak the
> xeRAbora protocol, so that same client works for PSP games too.
> Please support the original project.

<details>
<summary><b>Coming from the old PSP Achievements System plugin? Read this first.</b></summary>

This repository used to hold **PSP Achievements System / PSPAchievementsNG**.
That plugin is retired: it could not use real RetroAchievements sets.
PSP for xeRAbora replaces it and earns real achievements on your profile.

Before you install, open `ms0:/SEPLUGINS/PLUGINS.TXT` and **delete** any
line with `PSPAchievementsNG.prx` or `PspAchievements.prx`. Two achievement
plugins at once will fight over the game.

</details>

## What you get

| | |
|---|---|
| 🏆 **Real achievements** | In PSP and PS1 games, on your own RetroAchievements profile |
| 🔔 **A banner on the PSP** | Badge, title and points at each unlock, with a short chime in PSP games |
| 📋 **Achievements in the XMB** | All your games, progress and achievements in the PSP's own menu, without a cable |
| 🎒 **Offline play** | The PSP records while unplugged; your achievements unlock at the next sync |
| 🎮 **Your status** | Rich Presence on your profile and in Discord while you play plugged in |
| 🖱️ **One app** | Windows, Mac or Linux. On Windows the xeRAbora client is in the same zip |
| ⚡ **Light** | 59–60 fps in the games tested so far; the plugin reads only what the set needs |

**Softcore only.** Hardcore needs approval from RetroAchievements and is
not part of this release.

## What you need

- A PSP with custom firmware (tested: PSP-3000 with ARK-5). The PSP Go works
  too, with the plugin set up by hand: see [PSP Go](#psp-go) below.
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

About five minutes, once. Each step has a check, so you know it worked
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

### 2. Sign in to the xeRAbora client

1. Start the client: `xerabora.exe` in the `windows` folder,
   `xerabora-macos` in the `mac` folder, or `xerabora-linux-x86_64` in the
   `linux` folder. Its page opens in the browser (or open
   http://127.0.0.1:18280).
2. On its **SETTINGS** page, sign in with your
   [RetroAchievements](https://retroachievements.org) login.
3. Close the client. From now on the app starts it for you.

**Check:** the client's page shows your RetroAchievements name.

### 3. Start the app

- **Windows:** **`PSP for xeRAbora.exe`** in the `windows` folder. The
  first time, Windows may say it protected your PC: press **More info →
  Run anyway** (the app is new and not code-signed).
- **Mac:** **`PSP for xeRAbora`** in the `mac` folder. The first start
  takes a minute or two while it builds the USB link. If macOS offers to
  install the Command Line Tools, accept, then start the app again.
- **Linux:** in a terminal, `bash linux/psp-for-xerabora.sh`. You need
  `python3`, a C compiler and `make`. The first start builds the USB link
  and asks to install a udev rule with `sudo` so the PSP works without
  root: say yes. The log shows in the terminal; Ctrl+C stops it.

### 4. Install the plugin on the PSP: one button

1. Connect the PSP with the USB cable and open **Settings → USB
   Connection** on the PSP.
2. In the app, press **Install on PSP**, pick your PSP from the list and
   press **Install** (on Linux, in a second terminal:
   `bash linux/psp-for-xerabora.sh install`).
   It copies the plugin to `SEPLUGINS/pspforxerabora/` in the root of the
   memory stick and adds its lines to `SEPLUGINS/PLUGINS.TXT` (a backup of
   the file is kept; lines of the old plugin are removed).
   Then it asks if you also want **your achievements in the XMB**. You can
   change your mind later: press Install on PSP again and give the other answer.
3. Eject the PSP safely on the computer, leave USB mode and restart the PSP.

**Check:** the app says *Installed*. On the memory stick,
`SEPLUGINS/pspforxerabora/` holds `pspforxerabora.prx` and
`usbhostfs.prx`.

<details>
<summary>Prefer to do it by hand?</summary>

1. With the PSP in USB mode, copy the **`SEPLUGINS`** folder from the zip
   to the **root** of the memory stick, next to the `PSP` folder (not
   inside it). If there is a `SEPLUGINS` folder there already, merge them.
2. Open `SEPLUGINS/PLUGINS.TXT` (create it if it is not there) and add:
   ```
   game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   pops, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
   (`ms0:/` is the root of the memory stick; the `pops` line is for PS1
   games.) For your achievements in the XMB (ARK only), add this line too:
   ```
   vsh, ms0:/SEPLUGINS/pspforxerabora/xmb.prx, on
   ```
   Delete any line with `PSPAchievementsNG.prx` or
   `PspAchievements.prx` from the old plugin. If an older version of this
   guide made you put the plugin in `PSP/SEPLUGINS/`, move the
   `pspforxerabora` folder to `SEPLUGINS/` in the root.
3. Leave USB mode and restart the PSP.

</details>

#### PSP Go

The PSP Go keeps its games in internal storage, which the PSP calls `ef0:`
instead of `ms0:`. The **Install on PSP** button writes `ms0:` for now, so on
a PSP Go set the plugin up by hand:

1. With the PSP Go in USB mode, copy the **`SEPLUGINS`** folder from the zip
   to the root of the internal storage.
2. In `SEPLUGINS/PLUGINS.TXT`, write `ef0:` where the lines above say `ms0:`:
   ```
   game, ef0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   pops, ef0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
3. Leave USB mode and restart the PSP.

**Turn Bluetooth off** (Settings → Bluetooth Device Settings) before you
start a game. A tester got a black screen in PSP games with Bluetooth on;
with it off the games started. We are looking into it.

Testers confirmed on a PSP Go with ARK-5: live and offline play, without a
memory stick too, and a PS1 game (Crash Bandicoot) with its offline sync.
One known problem: in Star Ocean, skipping a video while playing offline
froze the game once.
The PSP log is in `ef0:/SEPLUGINS/pspforxerabora/log.txt`.

### 5. Play

1. With the app running, plug in the PSP and start a game.
   - **Windows:** the first time, Windows sets up the PSP's USB driver by
     itself ("Setting up a device"), which takes a few seconds. Nothing to
     install, no Zadig.
2. The app finds the game, loads its achievements and tells you
   *achievements are on*.

**Check:** press **Test notification** in the app's window (on Linux:
`touch linux/logs/.test`). A test banner with a chime shows on the PSP.
Achievements now unlock on your profile and on the PSP screen. **Stop**
turns everything off.

### Your achievements in the XMB

Open **Game → Achievements**. ✕ opens a game or an achievement (○ on Japanese
consoles), ○ goes back, □ switches between all, unlocked and locked, and
left and right jump by five.

A game appears after you have started it once with the plugin and the cable,
and is brought up to date each time you do that again. What you earned offline
is marked *waiting for sync* until then. The pictures of games stay, also when
you delete the game.

### Updating from an older version

1. Replace the `windows`, `mac` or `linux` folder with the new one. Your
   xeRAbora sign-in is kept: the client stores it outside the folder. On
   the Mac and Linux, move your xeRAbora client into the new folder.
   If a sync was interrupted, move the `host0` folder over too.
2. Start the app, put the PSP in USB mode and press **Install on PSP**.
   It replaces the plugin and keeps the rest of the folder (your offline
   recordings and saved sets), and copies recordings that are not synced
   yet to the computer. Never delete the folder on the PSP to update.
   Restart the PSP.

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
play. After the sync the computer keeps them in `host0/recordings/done`
(next to the app), and the PSP keeps its last 20 as `rec/*.sent`.

> **Don't delete the `pspforxerabora` folder on the PSP before a sync.**
> Achievements you earned offline are in its `rec` folder until then.

## PS1 games

PS1 games run on the PSP's own PS1 emulator (POPS) as an `EBOOT.PBP` in
`PSP/GAME/<folder>/`. With the `pops` line in `PLUGINS.TXT` (Install on PSP adds it)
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
| Toy Story 3 | ULES01406 | Achievements, online and offline; 9 of 97 cannot unlock yet | avetis-dev |
| The 3rd Birthday | ULES01513 | Achievements, offline | avetis-dev |
| Spider-Man (PS1) | SLUS-00875 | Achievements, online and offline; the banner blinks | avetis-dev |

Tried a game that is not here? Tell us on my Discord server,
[PSP Achievement System](https://discord.gg/tntaqBRgf), and it goes on
the list.

A game works when RetroAchievements supports your exact version of it.
The bridge says so in its log right after the game starts.

## Something does not work?

Read [Before you report a problem](docs/TROUBLESHOOTING.md) first: it has the fixes
for the common problems and the two logs that make a report useful. Questions and
ideas are welcome in the [issues](../../issues).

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
