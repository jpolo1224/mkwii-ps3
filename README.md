<h1 align="center">Mario Kart Wii for PlayStation 3</h1>

<p align="center">
  <a href="https://discord.gg/RJD3N5F3x9"><b>Join our Discord</b></a> for help, news and feedback
</p>

> **This is a beta.** Found a problem? [Tell me here](https://github.com/jpolo1224/mkwii-ps3/issues) or on Discord, and add `log.txt` from the game's folder if you can.

Mario Kart Wii on the PlayStation 3, with **Retro Rewind**. It isn't an emulator: the Wii and the PS3 both have PowerPC processors, so the game's own code runs directly on the console.

> **US version only, in English only.** You need the US disc of Mario Kart Wii (RMCE01), **revision 0**. Other regions will not work. Dolphin shows both in the game's properties.

## What's in it

- **Two games in one package.** Pick Mario Kart Wii or Retro Rewind when you start.
- **Retro Rewind 6.14.3,** with its retro and custom tracks and its battle arenas. The PS3 can download it for you.
- **Grand Prix, Time Trials, VS races and battles,** alone or in split screen with up to four controllers.
- **720p widescreen,** with a 60 FPS target. Three and four players run at 30 FPS.
- **My Stuff** in Retro Rewind, for your own files.
- **A settings menu.** Press Select + Start to change the volume, buttons, steering and vibration.

**Online coming soon.** This version is offline.

## What you need

- A PlayStation 3 that can run homebrew, or [ARMSX3](https://github.com/ARMSX2/ARMSX3) on Android.
- Your own copy of Mario Kart Wii, **US version, revision 0**. The game is not included.
- [Dolphin](https://dolphin-emu.org) on a computer, to extract the disc.
- A USB drive formatted as FAT32, 4 GB or bigger. No USB drive? [Use FTP](#no-usb-drive-use-ftp).
- About 3 GB of free space on the console, or about 6 GB with Retro Rewind.
- For Retro Rewind: an internet connection on the console, or your own download of version **6.14.3** from the [Retro Rewind team](https://rwfc.net).

## Set up the game

1. Install `mkwii-ps3.pkg` like any other package.
2. In Dolphin, right-click the game and choose **Properties**. In the **Filesystem** tab, right-click the disc and extract all of it.
3. Copy the extracted folder to the USB drive. It has the folders `sys` and `files` in it, and its name doesn't matter.
4. Plug the drive in and start the game. It copies everything to the console, so you only need the drive once.

**Why not the ISO itself?** Wii discs are encrypted, and the port doesn't include Nintendo's keys. Dolphin extracts the disc for you, and you only have to do it once.

### No USB drive? Use FTP

1. Install `mkwii-ps3.pkg` and extract the disc with Dolphin, as above.
2. Start an FTP server on the PS3. multiMAN and webMAN both have one.
3. From your computer, copy the `sys` and `files` folders into `/dev_hdd0/game/BTSTPS401/USRDIR/disc/`. Create the `disc` folder if it isn't there.
4. Start the game. It checks the files once, then you can play.

## Add Retro Rewind

Set up the game first. Retro Rewind uses the same disc files.

**Download it on the PS3.** Choose **Retro Rewind** in the start menu. The console downloads the official 6.14.3 release, about 2 GB. You can stop and go on later.

**Or copy it from USB.**

1. Unzip your Retro Rewind 6.14.3 download.
2. Copy the folder named `RetroRewind6` to the USB drive. Leave everything inside it as it is.
3. Plug the drive in and start the game. It asks whether to copy Retro Rewind. Choose **Yes**.

The port needs exactly version 6.14.3.

## Controls

| Button | What it does |
| --- | --- |
| Left stick | Steer |
| Cross | Go, OK |
| Circle or R1 or R2 | Brake, reverse, drift |
| Square, L1 or L2 | Use an item |
| Triangle | Look back |
| D-pad | Tricks and wheelies |
| Start | Pause |
| Select + Start | Settings |
| L1 or R1 on the character screen | Another outfit (Retro Rewind) |

To steer with the D-pad, set **Steer with** to **D-pad, swapped** in the settings.

## How you can help

Play a few races, then [open an issue](https://github.com/jpolo1224/mkwii-ps3/issues) with:

- **Your console:** model, and whether it runs CFW or HEN.
- **What you saw:** which game, which track, how many players, and whether it was smooth. Crashes, freezes, wrong colors and sound problems are all worth reporting.
- **The log file:** `dev_hdd0/game/BTSTPS401/USRDIR/log.txt`. Copy it before you start the game again, because every start writes a new one.

"It worked fine" is useful too!

## About the code

No game file is in this repository. The game's code, and Retro Rewind's, is translated on your own computer from your own files.

`ps3/gx` is the renderer of [mkwps3](https://github.com/rooklz/mkwps3) by rooklz, with changes. What the port knows about the game's layout comes from [WiiCompiled](https://github.com/patchzyy/wiicompiled) by patchzyy. Licence: GPL-3.0 or later (LICENSE), other notices are next to the files they are about.

Retro Rewind's code is GPL-3.0; its source is at [https://github.com/Retro-Rewind-Team/rr-pulsar](https://github.com/Retro-Rewind-Team/rr-pulsar). The port uses the version in the 6.14.3 release, unchanged.

## Thank you

To the Retro Rewind team and every track maker in it, to patchzyy for WiiCompiled, to rooklz for the renderer of mkwps3, to the Pulsar and Dolphin teams, and to the PS3 homebrew community behind PSL1GHT. None of this would exist without them.

This is a free fan project, not affiliated with or endorsed by Nintendo, Sony or the Retro Rewind team.
