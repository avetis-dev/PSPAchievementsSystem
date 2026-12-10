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
  and a short chime (an empty `nosound.txt` in the plugin folder turns it off).
- **Offline play:** the PSP records while unplugged, shows the unlock
  banner right away, and the achievements reach your profile when you plug
  it back in. (The instant banner needs the xeRAbora client 2.5.0 or newer.)
- The game's Rich Presence on your profile while you play.
- One app on Windows or the Mac: double-click to start, one button to stop.
- 59–60 fps in the games tested so far; the plugin reads only the
  memory the achievement set needs.

**Softcore only.** Hardcore needs approval from RetroAchievements and is
not part of this release.

## What you need

- A PSP with custom firmware (tested: PSP-3000 with ARK-5).
- Your games as `.iso`, `.cso` or the original UMD.
- A USB cable for the PSP.
- A Windows PC (tested: Windows 10) or a Mac (tested: Intel MacBook Pro
  with macOS Tahoe).
- The **xeRAbora client**: on Windows, `xerabora.exe` 2.5.0 is already in
  the zip. On the Mac, get `xerabora-macos` from the
  [xeRAbora releases](https://github.com/hacan359/xerabora/releases)
  (2.5.0 or newer for the offline banner).
- A [RetroAchievements](https://retroachievements.org) account.

## Setup

1. **Download** the zip for your computer from the
   [latest release](../../releases/latest),
   `PSP-for-xeRAbora-<version>-Windows.zip` or
   `PSP-for-xeRAbora-<version>-Mac.zip`, and unzip it.
2. **On the PSP,** connect it over USB and copy the `PSP` folder from the
   zip to the root of the memory stick. You get
   `ms0:/SEPLUGINS/pspforxerabora/` with two files in it.
3. **Turn the plugin on:** add this line to `ms0:/SEPLUGINS/PLUGINS.TXT`
   (create the file if it does not exist), then restart the PSP:
   ```
   game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   ```
4. **On the computer,** follow the part for your system below.
5. **Plug in the PSP and start a game.** The app tells you when the game
   is found. Achievements unlock on your profile and on the PSP screen.

Use **Test notification** in the app's window to check the banner on
the PSP. **Stop** turns everything off.

### Windows

New to this? [docs/WINDOWS.md](docs/WINDOWS.md) walks through every step.

1. `xerabora.exe` (the xeRAbora client) is already in the `windows`
   folder of the zip. Run it once and sign in with your RetroAchievements login on its **SETTINGS** page
   (the app's **xeRAbora page** button opens it later).
2. **Install the PSP's USB driver, once.** Download
   [Zadig](https://zadig.akeo.ie). Plug in the PSP and start a game: the
   plugin shows up on USB only while a game runs. In Zadig, turn on
   **Options → List All Devices**, pick **PSP Type B**, choose **WinUSB**
   and press **Install Driver**.
3. Start **`PSP for xeRAbora.exe`** in the `windows` folder. The first
   time, Windows may say it protected your PC: press **More info → Run
   anyway**. The app is new and not code-signed.

### Mac

1. Put `xerabora-macos` into the `mac` folder of the zip. Run it once and
   sign in with your RetroAchievements login on its **SETTINGS** page.
2. Double-click **`PSP for xeRAbora`** in the `mac` folder. The first
   start takes a minute or two: it builds the USB link. If macOS offers
   to install the Command Line Tools, accept and start the app again.

## Playing offline

1. **Once per game, play it plugged in.** The PSP keeps that game's
   watch list on the memory stick.
2. **Unplug and play.** About five seconds after the game starts you see
   *Recording for RetroAchievements*. With xeRAbora 2.5.0 or newer, the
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

## Tested games

| Game | Serial | Result |
|---|---|---|
| LittleBigPlanet | UCUS98744 | Achievements and Rich Presence |
| Silent Hill: Origins | ULUS10285 | Achievements, online and offline |
| God of War: Chains of Olympus | UCES00842 | Achievements, including the pointer-based ones |
| Grand Theft Auto: Liberty City Stories | ULES00151 | Achievements, online and offline |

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
