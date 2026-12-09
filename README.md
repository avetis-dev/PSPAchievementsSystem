<p align="center">
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/releases"><img src="https://img.shields.io/github/v/release/avetis-dev/PSPAchievementsSystem?label=release" alt="Latest release"></a>
  <a href="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml"><img src="https://github.com/avetis-dev/PSPAchievementsSystem/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <img src="https://img.shields.io/badge/runs%20on-PSP%20%C2%B7%20macOS-555" alt="Runs on PSP and macOS">
  <img src="https://img.shields.io/badge/mode-softcore-4c8f2f" alt="Softcore">
  <a href="https://github.com/hacan359/xerabora"><img src="https://img.shields.io/badge/built%20on-xeRAbora-8a2be2" alt="Built on xeRAbora"></a>
</p>

# PSP for xeRAbora

**RetroAchievements on a real PSP.** You play on the console and earn
achievements on your RetroAchievements profile. A gold banner slides in
on the PSP screen at each unlock. No emulator.

No signal on the metro? Play anyway: the PSP records your run, and the
achievements unlock the next time you plug it into your computer.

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
- A banner on the PSP at each unlock, with the badge, title and points.
- **Offline play:** the PSP records while unplugged; the achievements
  unlock when you plug it back in.
- The game's Rich Presence on your profile while you play.
- One app on the Mac: double-click to start, one button to stop.
- 59–60 fps in the games tested so far; the plugin reads only the
  memory the achievement set needs.

**Softcore only.** Hardcore needs approval from RetroAchievements and is
not part of this release.

## What you need

- A PSP with custom firmware (tested: PSP-3000 with ARK-5).
- Your games as `.iso`, `.cso` or the original UMD.
- A USB cable for the PSP.
- A Mac (tested: Intel MacBook Pro with macOS Tahoe). Windows is in
  the works.
- The **xeRAbora client for macOS**, from the
  [xeRAbora releases](https://github.com/hacan359/xerabora/releases)
  (tested with 2.4.0).
- A [RetroAchievements](https://retroachievements.org) account.

## Setup

1. **Download** `PSP-for-xeRAbora-<version>.zip` from the
   [latest release](../../releases/latest) and unzip it.
2. **On the PSP,** connect it over USB and copy the `PSP` folder from the
   zip to the root of the memory stick. You get
   `ms0:/SEPLUGINS/pspforxerabora/` with two files in it.
3. **Turn the plugin on:** add this line to `ms0:/SEPLUGINS/PLUGINS.TXT`
   (create the file if it does not exist), then restart the PSP:
   ```
   game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
4. **On the Mac,** put `xerabora-macos` into the `mac` folder of the zip.
   Run it once and sign in with your RetroAchievements login on its
   **SETTINGS** page.
5. **Double-click `PSP for xeRAbora`** in the `mac` folder. The first
   start takes a minute or two: it builds the USB link. If macOS offers
   to install the Command Line Tools, accept and start the app again.
6. **Plug in the PSP and start a game.** A notification tells you when
   the game is found. Achievements unlock on your profile and on the PSP
   screen.

Use **Test notification** in the app's window to check the banner on
the PSP. **Stop** turns everything off.

## Playing offline

1. **Once per game, play it plugged in.** The PSP keeps that game's
   watch list on the memory stick.
2. **Unplug and play.** About five seconds after the game starts you see
   *Recording for RetroAchievements*. Quit with HOME → Exit when you are
   done.
3. **Plug in and start any game.** The PSP sends its recordings to the
   Mac first. The client replays them, about ten times faster than you
   played, and unlocks what you earned.

Good to know: the unlock date on your profile is the moment of the sync,
not the moment you played. Recordings take a few megabytes per hour of
play and are deleted from the PSP once they reach the Mac.

## Tested games

| Game | Serial | Result |
|---|---|---|
| LittleBigPlanet | UCUS98744 | Achievements and Rich Presence |
| Silent Hill: Origins | ULUS10285 | Achievements, online and offline |
| God of War: Chains of Olympus | UCES00842 | Achievements, including the pointer-based ones |

A game works when RetroAchievements supports your exact version of it.
The bridge says so in its log right after the game starts.

## Something does not work?

The app keeps its logs in `mac/logs`: `bridge.log` is the one to read
first, and the PSP writes `ms0:/SEPLUGINS/pspforxerabora/log.txt`.
Send both with your report.

- **The app says it must be in the `mac` folder.** macOS ran it from a
  quarantine copy. The app tries to fix this itself; start it again.
- **The game is not found.** RetroAchievements does not know this
  version of the game. Check the game's page on RetroAchievements for
  the supported versions.
- **No banner on the PSP.** Press **Test notification** in the app.
  If the test banner shows, the link works and the game simply has not
  unlocked anything yet.

## How it works

```
PSP plugin --USB--> usbhostfs_pc --> bridge --UDP--> xeRAbora client --> RetroAchievements
```

The plugin identifies the game the way RetroAchievements does, reads the
addresses the client asks for once per frame and sends them over USB.
The bridge on the Mac turns them into the xeRAbora protocol, so the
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
