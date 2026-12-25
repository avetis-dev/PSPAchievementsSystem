ACHIEVEMENTS IN THE XMB   (PSP for xeRAbora 1.3.0-beta1)
========================================================

A new "Achievements" item in the Game column of the XMB. It shows your
games, your progress and every achievement, without a cable or a computer.

THIS IS A TEST VERSION. So far it has run on ONE console: a PSP-3000 with
ARK-5 on firmware 6.60. It starts together with the XMB. If something goes
wrong, read "IF THE PSP HANGS" below. It never writes to the PSP's internal
memory, only to the memory stick, so removing it always brings the old XMB
back.

YOU NEED
  - A PSP with ARK-5 or ARK-4 (only ARK-5 is tested).
  - PSP for xeRAbora 1.2.3 already installed. This does not replace it.
  - At least one game that you have started once with the plugin and the USB
    cable. Until then the list is empty.
  - A way to reach the memory stick without the PSP (a card reader), just in
    case.

INSTALL
  1. Copy the SEPLUGINS folder from this zip to the memory stick. It adds one
     file: SEPLUGINS/pspforxerabora/xmb.prx
  2. Open SEPLUGINS/PLUGINS.TXT and add this line. Keep the lines you have:

     vsh, ms0:/SEPLUGINS/pspforxerabora/xmb.prx, on

  3. Turn the PSP fully off (hold the power switch), then on again.
     The first start takes a little longer.
  4. Open Game > Achievements.

  PSP Go without a memory stick: use the ef0: folder and write ef0: in the
  line. The item then has another icon instead of the trophy. Not tested yet.

BUTTONS
  X       open a game / an achievement     (O on Japanese consoles)
  O       back
  Square  all / unlocked / locked
  Left, Right  jump by five

IF THE PSP HANGS
  - At startup: turn it off and on again. After a failed start the plugin
    leaves the trophy icon out, and after three it stays off once.
  - You can also hold START while the PSP turns on: ARK then loads no plugins.
  - On the achievements screen: wait 20 seconds, it closes by itself.
  - To remove it: delete the vsh line from PLUGINS.TXT and delete xmb.prx.
  - Only the icons look wrong, or USB mode does not work: delete cup.rco and
    make an empty file named cup.bad in the same folder, then restart.

GOOD TO KNOW
  - Achievements you had before the last sync have a trophy instead of their
    picture. This will change in 1.3.
  - "Waiting for sync" means that you earned it offline. Connect the PSP to
    the computer and it goes to your profile.

PLEASE TELL US HOW IT WENT, also when everything works:
  Discord  https://discord.gg/tntaqBRgf
  GitHub   https://github.com/avetis-dev/PSPAchievementsSystem/issues

  1. PSP model (1000, 2000, 3000, Go, Street) and firmware (press SELECT in
     the XMB to see your ARK version)
  2. Does the item appear, with the trophy? Are all other icons right?
  3. Does it open, and does it go back to the XMB?
  4. Do USB mode, sleep and turning off work, also while the screen is open?
  5. Do games start as before?
  6. If anything is wrong, attach SEPLUGINS/pspforxerabora/xmb.log
